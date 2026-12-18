#pragma once
#include <algorithm>
#include <array>
#include <cmath>

/** KERF K-808 soft clipper core (double, JUCE-free). Runs at the oversampled rate, one stereo frame per call.

    Signal path per channel (u = input after INPUT DRIVE):
      808 SPLIT  lo = LR4 lowpass(u) (two Butterworth TPT SVFs), hi = u - lo  (complementary: hi + lo == u, sample-exact)
                 lo' = (T / ld) * hardKnee(lo * ld / T)   the low band's own, harder clip, level-neutral below it
                 s   = u + split * (lo' - lo)             (split crossfades 0..1, so the switch never clicks)
      PRE-EMPH   p = P(s), 6-tap linear-phase FIR that pre-compensates the ADAA's 2-tap average:
                 |P * A| = 1 - (1 - cos^2(w/2))^3  (-0.016 dB at 20 kHz with 44.1 kHz x 4, -0.01 dB at 48 kHz x 4)
      CLIP       y = T * ADAA1[f](p / T)   f = CIRCUIT curve shaped by KNEE, |f| <= 1, slope 1 at 0
                 first-order antiderivative anti-aliasing for every curve (closed-form antiderivatives)
      DC         wet = lin + HPF5Hz(y - lin), lin = A(p) = the linear part of y. Only the clipper's residual is
                 high-passed: asymmetric curves leave no DC, and nothing below the knee is touched (no LF phase shift).
      CEILING    wet = clamp(wet, -T, T)  (only catches the residual's DC shift; the curves already stop at T)
    ref = A(P(u)) is the linear reference with exactly the same filtering and delay: the dry path for MIX / DELTA.
    Total linear delay: 3 oversampled samples + padding to a whole host sample (latencyOs()). */
namespace sdsp
{
namespace clipcurve
{
inline double logCosh (double z) noexcept
{
    z = std::abs (z);
    return z + std::log1p (std::exp (-2.0 * z)) - 0.69314718055994531;
}

/** Soft side (x >= 0): linear up to a, then a tanh approach to 1. */
inline double softF (double x, double a) noexcept
{
    if (x <= a) return x;
    const double w = 1.0 - a;
    return a + w * std::tanh ((x - a) / w);
}
inline double softG (double x, double a) noexcept
{
    if (x <= a) return 0.5 * x * x;
    const double w = 1.0 - a;
    return 0.5 * a * a + a * (x - a) + w * w * logCosh ((x - a) / w);
}

/** Hard side (x >= 0): clamp at 1 with a quadratic knee of half width k (C1 continuous). */
inline double hardF (double x, double k) noexcept
{
    if (x <= 1.0 - k) return x;
    if (x >= 1.0 + k) return 1.0;
    const double d = x - (1.0 - k);
    return x - d * d / (4.0 * k);
}
inline double hardG (double x, double k) noexcept
{
    if (x <= 1.0 - k) return 0.5 * x * x;
    if (x < 1.0 + k)
    {
        const double d = x - (1.0 - k);
        return 0.5 * x * x - d * d * d / (12.0 * k);
    }
    return 0.5 * (1.0 + k) * (1.0 + k) - 2.0 * k * k / 3.0 + (x - (1.0 + k));
}

/** One clip curve: each half has its own knee (asymmetric knees give even harmonics without DC at rest). */
struct Shape
{
    bool hard = false;
    double pos = 0.5, neg = 0.5;   // soft: linear range a (0..0.98); hard: knee half width k (> 0)

    double f (double x) const noexcept
    {
        if (hard) return x >= 0.0 ? hardF (x, pos) : -hardF (-x, neg);
        return x >= 0.0 ? softF (x, pos) : -softF (-x, neg);
    }
    double G (double x) const noexcept
    {
        if (hard) return x >= 0.0 ? hardG (x, pos) : hardG (-x, neg);
        return x >= 0.0 ? softG (x, pos) : softG (-x, neg);
    }
    bool operator== (const Shape& o) const noexcept { return hard == o.hard && pos == o.pos && neg == o.neg; }
    bool operator!= (const Shape& o) const noexcept { return ! (*this == o); }
};
} // namespace clipcurve

class Clipper
{
public:
    enum Circuit { diode = 0, tape, tube, hard, numCircuits };

    /** Curve for a circuit at KNEE k (0 = hard, 1 = soft). */
    static clipcurve::Shape shapeFor (int circuit, double k) noexcept
    {
        k = std::clamp (k, 0.0, 1.0);
        clipcurve::Shape s;
        switch (circuit)
        {
            case tape:  s.pos = 0.62 - 0.50 * k; s.neg = 0.72 * s.pos; break;          // soft, slightly asymmetric
            case tube:  s.pos = 0.35 - 0.30 * k; s.neg = 0.90 - 0.30 * k; break;       // early soft top, late bottom: even harmonics
            case hard:  s.hard = true; s.pos = s.neg = 0.01 + 0.30 * k; break;         // digital clamp, knee 0.01..0.31
            default:    s.pos = s.neg = 0.90 - 0.70 * k; break;                         // diode: symmetric, clean below the knee
        }
        return s;
    }

    /** osRate = the oversampled rate, factor = oversampling factor (the linear delay is padded to whole host samples). */
    void prepare (double osRate, int factor)
    {
        fs = osRate;
        pad = (factor - (3 % factor)) % factor;
        xfStep = 1.0 / (0.02 * fs);
        ctlCoef = std::exp (-1.0 / (0.02 * fs / (double) ctlRate));
        splitCoef = std::exp (-1.0 / (0.02 * fs));
        hpG = std::tan (3.14159265358979 * 5.0 / fs);
        hpG = hpG / (1.0 + hpG);
        kneeCur = kneeTarget;
        freqCur = freqTarget;
        ldCur = ldTarget;
        splitCur = splitTarget;
        cur = shapeFor (circuit, kneeCur);
        prev = cur;
        xf = 1.0;
        updateSvf();
        reset();
    }

    void reset() noexcept
    {
        for (auto& c : ch) c = Channel();
        ctlCount = 0;
    }

    /** Linear delay of wet / ref in oversampled samples (a multiple of the factor). */
    int latencyOs() const noexcept { return 3 + pad; }

    void setCircuit (int c) noexcept
    {
        c = std::clamp (c, 0, numCircuits - 1);
        if (c == circuit) return;
        // crossfade from whatever is audible now to the new curve
        prev = xf < 1.0 ? mixedFrom() : cur;
        circuit = c;
        cur = shapeFor (circuit, kneeCur);
        xf = 0.0;
        for (auto& s : ch) { s.cacheValid[1] = s.cacheValid[0]; s.cacheG[1] = s.cacheG[0]; s.cacheT[1] = s.cacheT[0]; s.cacheValid[0] = false; }
    }
    void setKnee (double k01) noexcept { kneeTarget = std::clamp (k01, 0.0, 1.0); }
    void setSplit (bool on, double freqHz, double lowDriveGain) noexcept
    {
        splitTarget = on ? 1.0 : 0.0;
        freqTarget = std::clamp (freqHz, 20.0, 400.0);
        ldTarget = std::clamp (lowDriveGain, 0.05, 20.0);
    }
    int getCircuit() const noexcept { return circuit; }

    /** u: driven input (numCh <= 2), T: ceiling (linear, > 0). Writes wet (clipped) and ref (linear reference). */
    void process (const double* u, int numCh, double T, double* wet, double* ref) noexcept
    {
        if (++ctlCount >= ctlRate)
        {
            ctlCount = 0;
            control();
        }
        splitCur = splitTarget + splitCoef * (splitCur - splitTarget);
        if (std::abs (splitCur - splitTarget) < 1.0e-9) splitCur = splitTarget;
        const bool fading = xf < 1.0;
        if (fading) xf = std::min (1.0, xf + xfStep);

        for (int c = 0; c < numCh; ++c)
        {
            auto& s = ch[(size_t) c];
            const double x = u[c];

            // ---- 808 split (complementary LR4)
            double sIn = x;
            if (splitCur > 0.0 || s.svfActive)
            {
                s.svfActive = splitCur > 0.0;
                const double lo = svf (s.z[2], s.z[3], svf (s.z[0], s.z[1], x));
                const double t = T / ldCur;
                const double ql = lo / t;
                const double clipped = t * (ql >= 0.0 ? clipcurve::hardF (ql, lowKnee) : -clipcurve::hardF (-ql, lowKnee));
                sIn = x + splitCur * (clipped - lo);
                if (! s.svfActive) { s.z.fill (0.0); }
            }

            // ---- pre-emphasis FIR on the clipper input and on the reference
            const double p = fir (s.hs, sIn);
            const double q = fir (s.hu, x);
            const double lin = 0.5 * (p + s.pPrev);
            const double r = 0.5 * (q + s.qPrev);

            // ---- clip (ADAA1)
            const double invT = 1.0 / T;
            const double q1 = p * invT, q0 = s.pPrev * invT;
            double y = adaa (cur, q1, q0, T, s, 0);
            if (fading || xf < 1.0)
            {
                const double yo = adaa (prev, q1, q0, T, s, 1);
                y = yo + xf * (y - yo);
            }
            y *= T;
            s.pPrev = p;
            s.qPrev = q;

            // ---- DC: high-pass only the clipper's residual
            const double res = y - lin;
            const double v = (res - s.hpZ) * hpG;
            const double lp = v + s.hpZ;
            s.hpZ = lp + v;
            double w = lin + (res - lp);
            w = std::clamp (w, -T, T);

            // ---- pad to whole host samples
            if (pad > 0)
            {
                const int rd = (s.dpos + 4 - pad) & 3;
                const double dw = s.dW[(size_t) rd], dr = s.dR[(size_t) rd];
                s.dW[(size_t) s.dpos] = w;
                s.dR[(size_t) s.dpos] = r;
                s.dpos = (s.dpos + 1) & 3;
                w = dw;
                ref[c] = dr;
            }
            else
                ref[c] = r;
            wet[c] = w;
        }
        if (! fading && xf >= 1.0) prev = cur;
    }

    /** The FIR (exposed for tests). */
    static constexpr std::array<double, 6> preTaps { 1.0 / 32.0, -7.0 / 32.0, 22.0 / 32.0, 22.0 / 32.0, -7.0 / 32.0, 1.0 / 32.0 };

private:
    static constexpr int ctlRate = 16;
    static constexpr double lowKnee = 0.08;   // the 808 band's clip: hard, small quadratic knee (C1, no ADAA needed at 4x)

    struct Channel
    {
        std::array<double, 6> hs {}, hu {};
        double pPrev = 0.0, qPrev = 0.0, hpZ = 0.0;
        std::array<double, 4> z {};          // two SVFs x two states
        bool svfActive = false;
        std::array<double, 4> dW {}, dR {};
        int dpos = 0;
        std::array<double, 2> cacheG {}, cacheT {}, cacheQ {};
        std::array<bool, 2> cacheValid { false, false };
    };


    static double fir (std::array<double, 6>& h, double x) noexcept
    {
        h[5] = h[4]; h[4] = h[3]; h[3] = h[2]; h[2] = h[1]; h[1] = h[0]; h[0] = x;
        return preTaps[0] * (h[0] + h[5]) + preTaps[1] * (h[1] + h[4]) + preTaps[2] * (h[2] + h[3]);
    }

    /** First-order ADAA in normalised units; the antiderivative of the previous input is cached while T and the
        curve stay the same (one transcendental evaluation per sample in the clipping region, none below the knee). */
    double adaa (const clipcurve::Shape& sh, double q1, double q0, double T, Channel& s, int slot) const noexcept
    {
        const auto i = (size_t) slot;
        const double g1 = sh.G (q1);
        const bool hit = s.cacheValid[i] && s.cacheT[i] == T && s.cacheQ[i] == q0 && (slot == 0 ? ! shapeMoved : ! prevMoved);
        const double g0 = hit ? s.cacheG[i] : sh.G (q0);
        s.cacheG[i] = g1; s.cacheT[i] = T; s.cacheQ[i] = q1; s.cacheValid[i] = true;
        const double d = q1 - q0;
        if (std::abs (d) > 1.0e-7) return (g1 - g0) / d;
        return sh.f (0.5 * (q0 + q1));
    }

    clipcurve::Shape mixedFrom() const noexcept { return xf < 0.5 ? prev : cur; }

    double svf (double& ic1, double& ic2, double x) const noexcept
    {
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return v2;
    }

    void updateSvf() noexcept
    {
        const double g = std::tan (3.14159265358979 * freqCur / fs), k = 1.4142135623730951; // Butterworth, Q = 0.7071
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    void control() noexcept
    {
        shapeMoved = prevMoved = false;
        if (kneeCur != kneeTarget)
        {
            kneeCur = kneeTarget + ctlCoef * (kneeCur - kneeTarget);
            if (std::abs (kneeCur - kneeTarget) < 1.0e-4) kneeCur = kneeTarget;
            const auto s = shapeFor (circuit, kneeCur);
            if (s != cur) { cur = s; shapeMoved = true; }
        }
        if (freqCur != freqTarget)
        {
            freqCur = freqTarget + ctlCoef * (freqCur - freqTarget);
            if (std::abs (freqCur - freqTarget) < 0.01) freqCur = freqTarget;
            updateSvf();
        }
        if (ldCur != ldTarget)
        {
            ldCur = ldTarget + ctlCoef * (ldCur - ldTarget);
            if (std::abs (ldCur - ldTarget) < 1.0e-6) ldCur = ldTarget;
        }
    }

    double fs = 192000.0;
    int pad = 1;
    std::array<Channel, 2> ch;
    int circuit = diode;
    clipcurve::Shape cur = shapeFor (diode, 0.5), prev = cur;
    double xf = 1.0, xfStep = 0.0003;
    bool shapeMoved = false, prevMoved = false;
    double kneeTarget = 0.5, kneeCur = 0.5;
    double freqTarget = 100.0, freqCur = 100.0, ldTarget = 1.0, ldCur = 1.0;
    double splitTarget = 0.0, splitCur = 0.0, splitCoef = 0.999;
    double ctlCoef = 0.9, hpG = 0.0;
    double a1 = 1.0, a2 = 0.0, a3 = 0.0;
    int ctlCount = 0;
};
} // namespace sdsp
