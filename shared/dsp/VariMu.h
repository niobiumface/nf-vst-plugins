#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace sdsp
{
/** Variable-mu tube compressor, modelled after the classic broadcast feedback design
    (push-pull remote-cutoff gain stage, diode rectifier sidechain, triode output stage, transformers in and out).
    Runs at the oversampled rate (the plugin wraps it in 4x linear-phase oversampling). Internal level 1.0 = 0 dBFS.
    Everything is double precision: the 5 Hz coupling high-passes and the 90 Hz core-flux low band at 192 kHz would
    otherwise leave a float rounding floor around -150 dBFS and coefficient error in the bass.

    Signal path per channel:
      input transformer (6 Hz coupling, LF core saturation, 2-pole HF roll-off)
      -> input gain -> 6BC8 push-pull remote-cutoff stage
      -> 6CG7 triode output stage (asymmetric, 2nd harmonic)
      -> output transformer (200 / 600 ohm load: LF iron + HF corner) -> output gain
    Sidechain (feedback, stereo linked): 6CG7 output -> 25 Hz HPF -> full-wave 6AL5 rectifier with a soft diode knee
      -> RC detector (attack = charge resistor, recovery = discharge, a slow second cap for program-dependent release)
      -> ripple hold (12 ms peak hold before the discharge starts: no per-cycle ripple on bass, i.e. no LF intermodulation)
      -> grid RC network (2-pole lowpass whose corner follows the attack time) -> bias of the 6BC8.

    The 6BC8 is modelled with an exponential plate current law I = I0 exp(vg / Vk): the push-pull difference of the two
    halves is exp(-bias) * sinh(u), so the control voltage gives gain reduction that is exactly linear in dB while the
    grid signal u adds the odd-order curvature that grows with drive. Grid current limits u once it exceeds the bias.
    A half-to-half mismatch (BAL trim) leaves exp(-bias) * eps * cosh(u): even harmonics and the classic control-voltage
    "thump" when the bias moves fast. BAL = 0 nulls it. */
class VariMu
{
public:
    using T = double;

    static constexpr int numAttack = 12;   // 1..9 + three voicings M1..M3
    static constexpr int numRecovery = 7;  // 1..6 + HOLD
    static constexpr T maxGrNepers = 4.6;  // 40 dB

    static constexpr std::array<float, numAttack> attackMs { 0.2f, 0.35f, 0.6f, 1.0f, 1.8f, 3.0f, 5.0f, 9.0f, 16.0f,
                                                             0.12f, 6.0f, 30.0f };
    static constexpr std::array<float, numRecovery> recoveryS { 0.06f, 0.15f, 0.3f, 0.6f, 1.2f, 2.4f, 30.0f };

    /** Voicing of an attack position: M1 = fast and grabby, M2 = soft wide knee, M3 = slow glue with long memory. */
    struct Voicing { T sens, knee, relMul, slowShare; };
    static Voicing voicing (int attackIndex) noexcept
    {
        switch (attackIndex)
        {
            case 9:  return { 1.25, 0.6, 0.55, 0.35 };
            case 10: return { 0.85, 2.6, 1.0,  0.75 };
            case 11: return { 1.0,  1.5, 1.6,  0.85 };
            default: return { 1.0,  1.0, 1.0,  0.5 };
        }
    }

    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        for (auto& c : ch)
        {
            c.in.prepare (fs, 70000.0, 0.62, 0.06, 6.0);
            c.out600.prepare (fs, 52000.0, 0.9, 0.12, 5.0);
            c.out200.prepare (fs, 30000.0, 0.6, 0.4, 9.0);
            c.scHp.prepare (fs, 25.0);
        }
        slowCoef = coef (1.4);
        impFadeStep = 1.0 / (0.02 * fs);
        holdSamples = (int) std::lround (0.012 * fs);
        attackIdx = recoveryIdx = -1;
        setAttack (pendingAttack);
        setRecovery (pendingRecovery);
        reset();
    }

    void reset() noexcept
    {
        for (auto& c : ch) c.reset();
        cvA = cvB = g1 = cv = 0.0;
        holdCount = 0;
        impMix = impTarget;
    }

    void setAttack (int index) noexcept
    {
        index = std::clamp (index, 0, numAttack - 1);
        pendingAttack = index;
        if (index == attackIdx) return;
        attackIdx = index;
        voice = voicing (attackIdx);
        const T ta = attackMs[(size_t) attackIdx] * 0.001;
        attCoef = coef (ta);
        // grid network: corner ~0.4 / attack, 40 Hz .. 3 kHz (smooths the charge steps, adds about half the attack as delay)
        gridCoef = 1.0 - std::exp (-6.283185307179586 * std::clamp (0.4 / ta, 40.0, 3000.0) / fs);
        recoveryIdx = -1;
        setRecovery (pendingRecovery);
    }

    void setRecovery (int index) noexcept
    {
        index = std::clamp (index, 0, numRecovery - 1);
        pendingRecovery = index;
        if (index == recoveryIdx) return;
        recoveryIdx = index;
        const bool hold = recoveryIdx == numRecovery - 1;
        relCoef = coef (recoveryS[(size_t) recoveryIdx] * (hold ? 1.0 : voice.relMul));
        share = hold ? 1.0 : voice.slowShare;
    }

    /** 0 = 200 ohm, 1 = 600 ohm (crossfaded over 20 ms). */
    void setImpedance (int index) noexcept { impTarget = index > 0 ? 1.0 : 0.0; }
    /** -1..1 push-pull balance trim; 0 = nulled. */
    void setBalance (T b) noexcept { eps = std::clamp (b, (T) -1, (T) 1) * 0.008; }

    /** One stereo frame. inGain / outGain are linear and smoothed by the caller. `wet` 0..1 crossfades to the dry
        input (bypass), which still passes the same oversampling filters, so latency never changes. */
    void processFrame (T& l, T& r, T inGain, T outGain, T wet) noexcept
    {
        const T dryL = l, dryR = r;
        const T e = std::exp (-cv);
        const T invLim = 1.0 / (gridBias + cv);

        T s[2] = { l, r };
        T sc = 0.0;
        if (impMix != impTarget)
        {
            if (impMix == 0.0 || impMix == 1.0) // starting a crossfade: the idle tap picks up the live tap's state
                for (auto& c : ch) { if (impMix == 1.0) c.out200.copyStateFrom (c.out600); else c.out600.copyStateFrom (c.out200); }
            impMix += std::clamp (impTarget - impMix, -impFadeStep, impFadeStep);
        }

        for (int c = 0; c < 2; ++c)
        {
            auto& st = ch[(size_t) c];
            const T x = st.in.process (s[c]) * inGain;

            // 6BC8 push-pull remote-cutoff stage
            T u = x * gridScale;
            const T q = u * invLim, q4 = (q * q) * (q * q);
            // grid current: soft limit at the bias voltage, u / (1 + q^4)^(1/4)
            u *= q4 < 1.0e-3 ? 1.0 - 0.25 * q4 + 0.15625 * q4 * q4 : 1.0 / std::sqrt (std::sqrt (1.0 + q4));
            T sh, chm1; // sinh (u), cosh (u) - 1
            if (std::abs (u) < 0.5)
            {
                // Taylor (error < 1e-12 here): no exp, no cancellation for small signals
                const T u2 = u * u;
                sh = u * (1.0 + u2 * (1.0 / 6.0 + u2 * (1.0 / 120.0 + u2 * (1.0 / 5040.0 + u2 * (1.0 / 362880.0 + u2 * (1.0 / 39916800.0))))));
                chm1 = u2 * (0.5 + u2 * (1.0 / 24.0 + u2 * (1.0 / 720.0 + u2 * (1.0 / 40320.0 + u2 * (1.0 / 3628800.0)))));
            }
            else
            {
                const T ep = std::exp (u), em = 1.0 / ep;
                sh = 0.5 * (ep - em);
                chm1 = 0.5 * (ep + em) - 1.0;
            }
            T y = e * (sh + eps * (1.0 + chm1)) * (1.0 / gridScale);

            // 6CG7 output stage
            y = triode (y);

            sc = std::max (sc, std::abs (st.scHp.process (y)));

            // only the selected output tap runs; both only while the switch crossfades
            T o;
            if (impMix >= 1.0)      o = st.out600.process (y);
            else if (impMix <= 0.0) o = st.out200.process (y);
            else
            {
                const T o600 = st.out600.process (y), o200 = st.out200.process (y);
                o = o200 + impMix * (o600 - o200);
            }
            s[c] = o * outGain;
        }

        // 6AL5 rectifier + RC detector (feedback: uses this sample's output for the next sample's bias)
        const T knee = diodeKnee * voice.knee;
        const T over = sc - threshold;
        const T drive = over > knee ? over : (over > -knee ? (over + knee) * (over + knee) / (4.0 * knee) : 0.0);
        const T target = sensitivity * voice.sens * drive;
        if (target > cvA)
        {
            cvA += (target - cvA) * attCoef;
            holdCount = holdSamples;
        }
        else if (holdCount > 0) --holdCount;   // ripple hold: wait for the next half cycle before discharging
        else cvA -= cvA * relCoef;
        cvB += (cvA - cvB) * slowCoef;
        const T det = std::min (maxGrNepers, std::max (cvA, cvB * share));
        // grid RC network (2 poles)
        g1 += (det - g1) * gridCoef;
        cv += (g1 - cv) * gridCoef;

        l = dryL + wet * (s[0] - dryL);
        r = dryR + wet * (s[1] - dryR);
    }

    /** Current gain reduction in dB (positive). */
    T gainReductionDb() const noexcept { return cv * 8.685889638065035; }

    int getAttack() const noexcept { return attackIdx; }
    int getRecovery() const noexcept { return recoveryIdx; }

    // calibration (public for the measurement tool)
    static constexpr T gridScale   = 0.1;   // input level -> 6BC8 grid swing (in units of the exponential law's Vk)
    static constexpr T gridBias    = 1.8;   // idle bias: grid current starts when the swing exceeds it
    static constexpr T threshold   = 0.11;  // rectifier conduction (about -19 dBFS peak at the output)
    static constexpr T diodeKnee   = 0.05;
    static constexpr T sensitivity = 6.5;   // nepers of bias per unit rectified voltage above the knee

private:
    /** tanh, 7/6 Lambert continued fraction: |error| < 2e-7 for |x| < 2, monotonic, clamped beyond 4.97. */
    static T fastTanh (T x) noexcept
    {
        x = std::clamp (x, (T) -4.97, (T) 4.97);
        const T x2 = x * x;
        return x * (135135.0 + x2 * (17325.0 + x2 * (378.0 + x2))) / (135135.0 + x2 * (62370.0 + x2 * (3150.0 + 28.0 * x2)));
    }

    /** 6CG7 stage: biased tanh, slope 1 at rest (asymmetric -> 2nd harmonic). */
    static T triode (T x) noexcept
    {
        constexpr T k = 0.35, c = 0.2;
        constexpr T tc = 0.069886340; // tanh (k * c)
        constexpr T norm = 1.0 / (k * (1.0 - tc * tc));
        return (fastTanh (k * (x + c)) - tc) * norm;
    }

    T coef (T seconds) const noexcept { return 1.0 - std::exp (-1.0 / (std::max ((T) 1.0e-5, seconds) * fs)); }

    /** TPT one-pole high-pass (exact bilinear magnitude, no x[n-1] - y[n-1] precision problem). */
    struct OnePoleHp
    {
        T g = 0.0, s = 0.0;
        void prepare (T sr, T hz) noexcept { const T w = std::tan (3.141592653589793 * hz / sr); g = w / (1.0 + w); }
        T process (T x) noexcept
        {
            const T v = (x - s) * g;
            const T lp = v + s;
            s = lp + v;
            return x - lp;
        }
        void reset() noexcept { s = 0.0; }
    };

    /** Transformer: coupling HPF, low band saturates (core flux grows towards low frequencies), 2-pole TPT lowpass
        for the leakage-inductance / winding-capacitance resonance. */
    struct Transformer
    {
        OnePoleHp hp;
        T lpA = 0.0, lf = 0.0, sat = 0.0;
        T g = 0.0, k = 0.0, a1 = 0.0, a2 = 0.0, a3 = 0.0, ic1 = 0.0, ic2 = 0.0;

        void prepare (T sr, T fcHf, T q, T satAmount, T hpHz) noexcept
        {
            hp.prepare (sr, hpHz);
            lpA = 1.0 - std::exp (-6.283185307179586 * 90.0 / sr);
            sat = satAmount;
            const T fc = std::min (fcHf, 0.45 * sr);
            g = std::tan (3.141592653589793 * fc / sr);
            k = 1.0 / q;
            a1 = 1.0 / (1.0 + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
        }

        T process (T x) noexcept
        {
            x = hp.process (x);
            lf += (x - lf) * lpA;
            const T a = sat * lf * lf; // core saturation: lf / sqrt (1 + a)
            x += lf * (a < 1.0e-3 ? a * (-0.5 + a * (0.375 - 0.3125 * a)) : 1.0 / std::sqrt (1.0 + a) - 1.0);
            const T v3 = x - ic2;
            const T v1 = a1 * ic1 + a2 * v3;
            const T v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0 * v1 - ic1;
            ic2 = 2.0 * v2 - ic2;
            return v2;
        }

        void reset() noexcept { hp.reset(); lf = ic1 = ic2 = 0.0; }
        void copyStateFrom (const Transformer& o) noexcept { hp.s = o.hp.s; lf = o.lf; ic1 = o.ic1; ic2 = o.ic2; }
    };

    struct Channel
    {
        Transformer in, out600, out200;
        OnePoleHp scHp;
        void reset() noexcept { in.reset(); out600.reset(); out200.reset(); scHp.reset(); }
    };

    std::array<Channel, 2> ch {};
    T fs = 192000.0;
    T cvA = 0.0, cvB = 0.0, g1 = 0.0, cv = 0.0;
    T attCoef = 0.0, relCoef = 0.0, slowCoef = 0.0, gridCoef = 1.0, share = 0.5;
    T eps = 0.0;
    T impTarget = 1.0, impMix = 1.0, impFadeStep = 0.001;
    int holdSamples = 2304, holdCount = 0;
    int attackIdx = -1, recoveryIdx = -1, pendingAttack = 4, pendingRecovery = 2;
    Voicing voice { 1.0, 1.0, 1.0, 0.5 };
};
} // namespace sdsp
