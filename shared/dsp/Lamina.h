#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include "Oversampler.h"
#include "Plate.h"

/** LAMINA PL-1 engine (double, JUCE-free): everything around the plate model (Plate.h).

    send   = mono(dry) * SEND * throw gate                 THROW ONLY: gate = THROW, SEND + THROW: 1 + THROW (+6 dB)
    DRIVE  driver coil: asymmetric tanh, slope 1 at rest, first-order ADAA, 4x oversampled (sdsp::Oversampler4x, mono),
           then a 5 Hz DC blocker. The coil's inductance is modelled as a de-emphasis (high shelf -18 dB at 5 kHz)
           before the curve and its exact inverse after it: the linear path stays flat, but high frequencies drive the
           curve less (that is what keeps the alias floor below -90 dB with 17 kHz sines). Runs always (constant wet
           onset); at DRIVE 0 the curve is nearly linear. Skipped (state cleared) after 50 ms of digital silence.
    CUTS   LOW CUT 40-400 Hz and HIGH CUT 2-20 kHz, 12 dB/oct TPT SVFs
    PRE-DELAY 0-1000 ms (Hermite read, smoothed time)
    PLATE  one PlateReverb per material x quality, all prepared and calibrated in prepare(). Switching material or
           quality hands the send to the new plate; the old one rings out with no input (natural, no crossfade) and is
           stopped when quiet or after 3 s (faded over the last 0.3 s).
           The plate sleeps while the send is silent and its output is below -150 dB (CPU ~0).
    UNMASK 12 bells (half-octave, 200 Hz - 9 kHz) on the wet signal. Key = dry mono or the external sidechain. Per band:
           envelope (5 ms / 150 ms) relative to its own slow peak (2 s) -> cut up to 12 dB x amount where the key is
           active. Control rate 16 samples.
    TONE   BASS low shelf 200 Hz, TREBLE high shelf 4 kHz (+-12 dB) on the wet signal
    STEREO BASS MONO (side below 120 Hz removed, complementary LR4) and WIDTH 0-150 % on the wet signal
    MIX    linear dry/wet, OUTPUT on the sum. Bypass crossfades against the dry input (no latency anywhere on the dry
           path, so bypass and MIX 0 null exactly). */
namespace sdsp
{
struct LaminaSettings
{
    double send = 1.0;         // linear
    bool throwOn = false;
    int throwMode = 1;         // 0 THROW ONLY, 1 SEND + THROW
    double drive = 0.2;        // 0..1
    double lowCut = 100.0, highCut = 9000.0;
    double preDelayMs = 10.0;
    double decay = 2.2;        // s
    int material = 0, quality = 0;
    ModalBank::Pos driver { 0.37, 0.43 }, left { 0.71, 0.29 }, right { 0.83, 0.68 };
    double unmask = 0.4;       // 0..1
    bool extSidechain = false;
    double bassDb = 0.0, trebleDb = 0.0;
    double width = 1.0;
    bool bassMono = true;
    double mix = 0.3, output = 1.0;
    bool engaged = true;
};

struct LaminaMeters
{
    std::atomic<float> wetMs { 0.0f };       // sum of wet mean squares
    std::atomic<float> unmaskDb { 0.0f };    // largest UNMASK cut since the last read
    std::atomic<int> blocks { 0 };
    /** Schauglas: envelope of mode (m, n), m 1..12, n 1..8, at index (m - 1) * 8 + n - 1 (max since the last read;
        the UI exchanges them with 0). Written at most every 1/60 s. */
    static constexpr int visM = 12, visN = 8;
    std::array<std::atomic<float>, 96> modes {};
};

namespace lamina
{
struct Svf
{
    double g = 0, k = 1.4142135623730951, a1 = 0, a2 = 0, a3 = 0, s1 = 0, s2 = 0;
    void set (double fc, double fs) noexcept
    {
        g = std::tan (platePi * std::min (fc, 0.49 * fs) / fs);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() noexcept { s1 = s2 = 0.0; }
    /** returns low; high via hp */
    double process (double x, double& hp) noexcept
    {
        const double v3 = x - s2;
        const double v1 = a1 * s1 + a2 * v3;
        const double v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0 * v1 - s1;
        s2 = 2.0 * v2 - s2;
        hp = x - k * v1 - v2;
        return v2;
    }
};

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    void peak (double cw, double sw, double q, double gainDb) noexcept
    {
        const double A = std::exp (gainDb * 0.057564627324851145); // 10^(g/40)
        const double al = sw / (2.0 * q), a0 = 1.0 + al / A;
        b0 = (1.0 + al * A) / a0; b1 = -2.0 * cw / a0; b2 = (1.0 - al * A) / a0;
        a1 = b1; a2 = (1.0 - al / A) / a0;
    }
    void shelf (bool high, double f, double fs, double gainDb) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * platePi * f / fs, cw = std::cos (w), sw = std::sin (w);
        const double al = sw / 2.0 * std::sqrt (2.0), sa = 2.0 * std::sqrt (A) * al;
        double B0, B1, B2, A0, A1, A2;
        if (! high)
        {
            B0 = A * ((A + 1) - (A - 1) * cw + sa); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - sa);
            A0 = (A + 1) + (A - 1) * cw + sa; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - sa;
        }
        else
        {
            B0 = A * ((A + 1) + (A - 1) * cw + sa); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - sa);
            A0 = (A + 1) - (A - 1) * cw + sa; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - sa;
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
};

struct BiquadState
{
    double z1 = 0, z2 = 0;
    double process (const Biquad& c, double x) noexcept
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
};

inline double logCosh (double z) noexcept
{
    z = std::abs (z);
    return z + std::log1p (std::exp (-2.0 * z)) - 0.69314718055994531;
}
} // namespace lamina

class Lamina
{
public:
    static constexpr int numBands = 12;

    void prepare (double sampleRate, int maxBlock)
    {
        fs = sampleRate;
        maxN = std::max (1, maxBlock);
        os.prepare (fs, maxN);
        osBuf.assign ((size_t) maxN, 0.0);
        send.assign ((size_t) maxN, 0.0);
        key.assign ((size_t) maxN, 0.0);
        wetL.assign ((size_t) maxN, 0.0);
        wetR.assign ((size_t) maxN, 0.0);
        tmpL.assign ((size_t) maxN, 0.0);
        tmpR.assign ((size_t) maxN, 0.0);
        for (int m = 0; m < 3; ++m)
            for (int q = 0; q < 2; ++q)
            {
                auto& p = plates[(size_t) (m * 2 + q)];
                p.plate.prepare (fs, q, m);
                p.plate.setDecay (2.2);
                p.plate.calibrate (PlateReverb::defaultFdnShare (m, q));
                p.decay = 2.2;
            }
        preLen = (int) std::ceil (1.05 * fs) + 4;
        preLine.assign ((size_t) preLen, 0.0);
        dcHp.set (5.0, fs);
        bmLo1.set (120.0, fs);
        bmLo2.set (120.0, fs);
        for (int b = 0; b < numBands; ++b)
        {
            const double f = 200.0 * std::pow (2.0, b * 0.5);
            const double w = 2.0 * platePi * f / fs;
            bandCos[b] = std::cos (w);
            bandSin[b] = std::sin (w);
            detect[b].peak (bandCos[b], bandSin[b], 2.0, 0.0);
            // detector: constant-skirt bandpass (RBJ, Q 2)
            const double al = bandSin[b] / 4.0, a0 = 1.0 + al;
            detect[b].b0 = al / a0; detect[b].b1 = 0.0; detect[b].b2 = -al / a0;
            detect[b].a1 = -2.0 * bandCos[b] / a0; detect[b].a2 = (1.0 - al) / a0;
        }
        mixA = std::exp (-1.0 / (0.02 * fs));
        // -12 dB @ 6 kHz leaves 17 kHz aliases at -72 dB, -18 dB @ 5 kHz reaches the -90 dB bar. Side effect: at DRIVE 100
        // the clipped harmonics come out brighter (wet +2 dB on loud noise instead of -1.4 dB); HIGH CUT tames that.
        emphPre.shelf (true, 5000.0, fs, -18.0);
        emphPost.b0 = 1.0 / emphPre.b0; // exact inverse: swap numerator and denominator, renormalise
        emphPost.b1 = emphPre.a1 / emphPre.b0; emphPost.b2 = emphPre.a2 / emphPre.b0;
        emphPost.a1 = emphPre.b1 / emphPre.b0; emphPost.a2 = emphPre.b2 / emphPre.b0;
        envAtt = std::exp (-1.0 / (0.005 * fs));
        envRel = std::exp (-1.0 / (0.150 * fs));
        slowRel16 = std::exp (-16.0 / (2.0 * fs));
        cutSmooth = std::exp (-16.0 / (0.010 * fs));
        reset();
        applySettings (next, true);
    }

    void reset() noexcept
    {
        os.reset();
        for (auto& p : plates) { p.plate.reset(); p.ringing = false; p.sleeping = true; p.quiet = 0; }
        std::fill (preLine.begin(), preLine.end(), 0.0);
        prePos = 0;
        x0 = 0.0; F0 = curveF (0.0);
        emphPreS = emphPostS = {};
        driveQuiet = 0;
        wetIdle = false;
        clock = 0;
        ctl = 0;
        for (auto& v : env) v = 0.0;
        for (auto& v : slow) v = 0.0;
        for (auto& c : cut) c = 0.0;
        for (auto& c : cutSet) c = 0.0;
        dcHp.reset(); lowCutF.reset(); highCutF.reset(); bmLo1.reset(); bmLo2.reset();
        for (auto& s : detState) s = {};
        for (auto& s : bellL) s = {};
        for (auto& s : bellR) s = {};
        bassL = bassR = trebL = trebR = {};
        for (int b = 0; b < numBands; ++b) { env[b] = slow[b] = cut[b] = 0.0; bell[b].peak (bandCos[b], bandSin[b], 1.4, 0.0); }
        ctl = 0;
    }

    void setSettings (const LaminaSettings& s) noexcept { next = s; }

    /** Plate driver / pickup weights changed often while dragging: smoothed here (per block, 30 ms). */
    void process (const double* const* in, const double* const* sc, int numCh, double* const* out, int n, LaminaMeters* meters) noexcept
    {
        applySettings (next, false);
        const int chunks = (n + maxN - 1) / maxN;
        for (int c = 0; c < chunks; ++c)
        {
            const int off = c * maxN, m = std::min (maxN, n - off);
            const double* i2[2] = { in[0] + off, in[numCh > 1 ? 1 : 0] + off };
            const double* s2[2] = { sc != nullptr ? sc[0] + off : nullptr, sc != nullptr ? sc[1] + off : nullptr };
            double* o2[2] = { out[0] + off, out[numCh > 1 ? 1 : 0] + off };
            processChunk (i2, sc != nullptr ? s2 : nullptr, numCh, o2, m, meters);
        }
    }

    double tailSeconds() const noexcept { return std::min (12.0, 1.6 * cur.decay + 1.1); }
    int activeModes() const noexcept { return plates[(size_t) activeIndex].plate.activeModes(); }
    bool plateSleeping() const noexcept { return plates[(size_t) activeIndex].sleeping; }

private:
    struct Slot
    {
        PlateReverb plate;
        bool ringing = false, sleeping = true;
        int quiet = 0;             // samples the output has been below the sleep threshold
        double ringLeft = 0.0;     // seconds until a ringing (inactive) plate is stopped
        double decay = 2.2;
        ModalBank::Pos d { 0.37, 0.43 }, l { 0.71, 0.29 }, r { 0.83, 0.68 };
    };

    static double safeWet (double v) noexcept { return v == v ? std::clamp (v, -4.0, 4.0) : 0.0; }

    // ---- driver curve: f(x) = (tanh(k(x + c)) - tanh(kc)) / (k (1 - tanh^2(kc))), slope 1 at 0
    double curveF (double x) const noexcept { return (lamina::logCosh (kDrv * (x + cDrv)) / kDrv - x * tc) * invS; }
    double curveF1 (double x) const noexcept { return (std::tanh (kDrv * (x + cDrv)) - tc) * invS; }

    void setDriveCurve (double drive) noexcept
    {
        if (drive == drvSet) return;
        drvSet = drive;
        kDrv = 0.2 + 7.8 * drive * drive;
        cDrv = 0.12 * drive;
        tc = std::tanh (kDrv * cDrv);
        invS = 1.0 / (kDrv * (1.0 - tc * tc));
        // f stays inside [-(1 + tc), 1 - tc] / (k (1 - tc^2)); the ADAA quotient is a mean of f, so it must too
        fLo = -(1.0 + tc) * invS;
        fHi = (1.0 - tc) * invS;
        // the stored antiderivative belongs to the old curve: (F_new(x1) - F_old(x0)) / dx would be a huge spike
        F0 = curveF (x0);
    }

    void applySettings (const LaminaSettings& s, bool snap) noexcept
    {
        const int idx = std::clamp (s.material, 0, 2) * 2 + std::clamp (s.quality, 0, 1);
        if (snap)
        {
            activeIndex = idx;
            posD = s.driver; posL = s.left; posR = s.right;
            decayS = s.decay; driveS = s.drive; lowS = s.lowCut; highS = s.highCut;
            preS = s.preDelayMs * 1e-3 * fs; bassS = s.bassDb; trebS = s.trebleDb;
            mixS = s.mix; outS = s.output; engS = s.engaged ? 1.0 : 0.0; throwS = s.throwOn ? 1.0 : 0.0;
            for (auto& p : plates)
            {
                p.d = posD; p.l = posL; p.r = posR; p.decay = decayS;
                p.plate.setPositions (posD, posL, posR);
                p.plate.setDecay (decayS);
            }
        }
        else if (idx != activeIndex)
        {
            auto& old = plates[(size_t) activeIndex];
            old.ringing = ! old.sleeping;
            old.ringLeft = 3.0;
            activeIndex = idx;
            auto& nw = plates[(size_t) idx];
            nw.ringing = false;
            nw.plate.reset();
            nw.sleeping = true;
            nw.quiet = 0;
        }
        cur = s;
        // per-block smoothing (30 ms) of the controls whose change costs a recompute
        const double a = snap ? 0.0 : std::exp (-(double) maxN / (0.03 * fs));
        auto sm = [a] (double& v, double t) { v = t + a * (v - t); if (std::abs (v - t) < 1e-6 * (1.0 + std::abs (t))) v = t; };
        sm (posD.u, s.driver.u); sm (posD.v, s.driver.v);
        sm (posL.u, s.left.u); sm (posL.v, s.left.v);
        sm (posR.u, s.right.u); sm (posR.v, s.right.v);
        sm (decayS, s.decay); sm (driveS, s.drive); sm (lowS, s.lowCut); sm (highS, s.highCut);
        sm (bassS, s.bassDb); sm (trebS, s.trebleDb);
        auto& p = plates[(size_t) activeIndex];
        auto same = [] (ModalBank::Pos x, ModalBank::Pos y) { return x.u == y.u && x.v == y.v; };
        if (! same (p.d, posD) || ! same (p.l, posL) || ! same (p.r, posR))
        {
            p.d = posD; p.l = posL; p.r = posR;
            p.plate.setPositions (posD, posL, posR);
        }
        if (p.decay != decayS) { p.decay = decayS; p.plate.setDecay (decayS); }
        setDriveCurve (driveS);
        lowCutF.set (lowS, fs);
        highCutF.set (highS, fs);
        bassC.shelf (false, 200.0, fs, bassS);
        trebC.shelf (true, 4000.0, fs, trebS);
    }

    void processChunk (const double* const* in, const double* const* sc, int numCh, double* const* out, int n, LaminaMeters* meters) noexcept
    {
        const auto& s = cur;
        const double throwTarget = s.throwOn ? 1.0 : 0.0;
        const double tA = std::exp (-1.0 / (0.005 * fs));
        const double preTarget = std::clamp (s.preDelayMs * 1e-3 * fs, 0.0, (double) preLen - 4.0);
        const double pA = std::exp (-1.0 / (0.05 * fs));
        double peakSend = 0.0;

        // ---- send (mono), THROW, pre-drive
        for (int i = 0; i < n; ++i)
        {
            const double mono = numCh > 1 ? 0.5 * (in[0][i] + in[1][i]) : in[0][i];
            throwS = throwTarget + tA * (throwS - throwTarget);
            const double gate = s.throwMode == 0 ? throwS : 1.0 + throwS;
            const double g = s.send * gate;
            send[(size_t) i] = mono * g;
            key[(size_t) i] = sc != nullptr && s.extSidechain ? (numCh > 1 && sc[1] != nullptr ? 0.5 * (sc[0][i] + sc[1][i]) : sc[0][i]) : mono;
        }

        // ---- DRIVE at 4x (constant latency), ADAA1, inside the coil's de-/re-emphasis
        double sendPeak = 0.0;
        for (int i = 0; i < n; ++i) sendPeak = std::max (sendPeak, std::abs (send[(size_t) i]));
        driveQuiet = sendPeak < 1e-15 ? driveQuiet + n : 0;
        const int quietLimit = (int) (0.05 * fs);
        if (driveQuiet > quietLimit)
        {
            if (driveQuiet - n <= quietLimit) { os.reset(); emphPreS = emphPostS = {}; x0 = 0.0; F0 = curveF (0.0); }
            std::fill (send.begin(), send.begin() + n, 0.0);
        }
        else
        {
            for (int i = 0; i < n; ++i) send[(size_t) i] = emphPreS.process (emphPre, send[(size_t) i]);
            double* io[1] = { send.data() };
            os.up (io, 1, n);
            double* h = os.data (0);
            const int up = n * os.factor();
            for (int i = 0; i < up; ++i)
            {
                const double x1 = h[i];
                const double F1 = curveF (x1);
                const double dx = x1 - x0;
                h[i] = std::clamp (std::abs (dx) > 1e-9 ? (F1 - F0) / dx : curveF1 (0.5 * (x0 + x1)), fLo, fHi);
                x0 = x1;
                F0 = F1;
            }
            os.down (io, 1, n);
            for (int i = 0; i < n; ++i) send[(size_t) i] = emphPostS.process (emphPost, send[(size_t) i]);
        }

        // ---- DC, cuts, pre-delay
        for (int i = 0; i < n; ++i)
        {
            double hp;
            dcHp.process (send[(size_t) i], hp);
            double v;
            lowCutF.process (hp, v);
            double dummy;
            v = highCutF.process (v, dummy);
            preLine[(size_t) prePos] = v;
            preS = preTarget + pA * (preS - preTarget);
            double rp = prePos - preS;
            while (rp < 0) rp += preLen;
            const int i1 = (int) rp;
            const double fr = rp - i1;
            auto at = [&] (int k) { if (k < 0) k += preLen; else if (k >= preLen) k -= preLen; return preLine[(size_t) k]; };
            const double ym1 = at (i1 - 1), y0 = at (i1), y1 = at (i1 + 1), y2 = at (i1 + 2);
            const double c1 = 0.5 * (y1 - ym1), c2 = ym1 - 2.5 * y0 + 2.0 * y1 - 0.5 * y2, c3 = 0.5 * (y2 - ym1) + 1.5 * (y0 - y1);
            send[(size_t) i] = ((c3 * fr + c2) * fr + c1) * fr + y0;
            peakSend = std::max (peakSend, std::abs (send[(size_t) i]));
            prePos = prePos + 1 == preLen ? 0 : prePos + 1;
        }

        // ---- plates (active + ringing ones), with sleep
        std::fill (wetL.begin(), wetL.begin() + n, 0.0);
        std::fill (wetR.begin(), wetR.begin() + n, 0.0);
        const bool silentIn = peakSend < 1e-9;
        bool anyPlate = false;
        for (int k = 0; k < 6; ++k)
        {
            auto& p = plates[(size_t) k];
            const bool active = k == activeIndex;
            if (! active && ! p.ringing) continue;
            if (active && p.sleeping && silentIn) continue;
            anyPlate = true;
            if (active && p.sleeping) { p.plate.resetAt (clock); p.sleeping = false; p.quiet = 0; }
            if (! active)
            {
                std::fill (tmpL.begin(), tmpL.begin() + n, 0.0);
                p.plate.process (tmpL.data(), tmpL.data(), tmpR.data(), n); // in == outL is fine: input is read before output written per sample
            }
            else
                p.plate.process (send.data(), tmpL.data(), tmpR.data(), n);
            double pk = 0.0;
            double fade = 1.0, fadeStep = 0.0;
            if (! active)
            {
                p.ringLeft -= n / fs;
                if (p.ringLeft < 0.3) { fade = std::max (0.0, (p.ringLeft + n / fs) / 0.3); fadeStep = (std::max (0.0, p.ringLeft / 0.3) - fade) / n; }
            }
            for (int i = 0; i < n; ++i)
            {
                wetL[(size_t) i] += fade * tmpL[(size_t) i];
                wetR[(size_t) i] += fade * tmpR[(size_t) i];
                pk = std::max ({ pk, std::abs (tmpL[(size_t) i]), std::abs (tmpR[(size_t) i]) });
                fade += fadeStep;
            }
            const bool quietNow = pk < 3e-8 && (active ? silentIn : true); // -150 dB
            p.quiet = quietNow ? p.quiet + n : 0;
            if (active && p.quiet > (int) (0.1 * fs)) { p.sleeping = true; p.plate.reset(); }
            if (! active && (p.ringLeft <= 0.0 || p.quiet > (int) (0.1 * fs))) { p.ringing = false; p.sleeping = true; p.plate.reset(); }
        }

        // ---- UNMASK, tone, stereo, mix. While every plate sleeps the wet signal is exactly 0: the wet filters are
        //      cleared once (their tails are below -150 dB by then) and skipped; UNMASK rests too.
        if (! anyPlate)
        {
            if (! wetIdle)
            {
                wetIdle = true;
                for (auto& st : bellL) st = {};
                for (auto& st : bellR) st = {};
                bassL = bassR = trebL = trebR = {};
                bmLo1.reset(); bmLo2.reset();
            }
            // the detectors keep running (UNMASK reacts the same whatever the block size or the plate's sleep)
            const double amountI = std::clamp (s.unmask, 0.0, 1.0);
            bool onI = amountI > 0.0;
            for (int b = 0; b < numBands && ! onI; ++b) onI = cutSet[b] != 0.0;
            double maxCutI = 0.0;
            for (int i = 0; i < n; ++i)
            {
                if (onI) unmaskTick (key[(size_t) i], amountI, maxCutI);
                const double dl = in[0][i], dr = numCh > 1 ? in[1][i] : in[0][i];
                mixS = s.mix + mixA * (mixS - s.mix);
                outS = s.output + mixA * (outS - s.output);
                engS = (s.engaged ? 1.0 : 0.0) + mixA * (engS - (s.engaged ? 1.0 : 0.0));
                const double g = 1.0 + engS * ((1.0 - mixS) * outS - 1.0);
                out[0][i] = dl * g;
                if (numCh > 1) out[1][i] = dr * g;
            }
            if (meters != nullptr) meters->blocks.fetch_add (1, std::memory_order_relaxed);
            clock += n;
            return;
        }
        wetIdle = false;
        double wetMs = 0.0, maxCut = 0.0;
        const double amount = std::clamp (s.unmask, 0.0, 1.0);
        // UNMASK rests entirely while it is off and every band has recovered
        bool unmaskOn = amount > 0.0;
        for (int b = 0; b < numBands && ! unmaskOn; ++b) unmaskOn = cutSet[b] != 0.0;
        for (int i = 0; i < n; ++i)
        {
            if (unmaskOn) unmaskTick (key[(size_t) i], amount, maxCut);
            double l = wetL[(size_t) i], r = wetR[(size_t) i];
            for (int b = 0; b < numBands; ++b)
            {
                if (cutSet[b] == 0.0) continue;
                l = bellL[b].process (bell[b], l);
                r = bellR[b].process (bell[b], r);
            }
            l = trebL.process (trebC, bassL.process (bassC, l));
            r = trebR.process (trebC, bassR.process (bassC, r));
            double mid = 0.5 * (l + r), side = 0.5 * (l - r);
            if (s.bassMono)
            {
                double h1, h2;
                const double lo = bmLo2.process (bmLo1.process (side, h1), h2);
                side -= lo;
            }
            else
            {
                double h1, h2;
                bmLo2.process (bmLo1.process (side, h1), h2); // keep the filter state warm (no click on switch)
            }
            side *= s.width;
            // last-resort hearing / speaker protection: a plate never legitimately returns more than +12 dBFS wet
            l = safeWet (mid + side);
            r = safeWet (mid - side);
            wetMs += 0.5 * (l * l + r * r);
            const double dl = in[0][i], dr = numCh > 1 ? in[1][i] : in[0][i];
            mixS = s.mix + mixA * (mixS - s.mix);
            outS = s.output + mixA * (outS - s.output);
            engS = (s.engaged ? 1.0 : 0.0) + mixA * (engS - (s.engaged ? 1.0 : 0.0));
            double ol = (dl + mixS * (l - dl)) * outS, orr = (dr + mixS * (r - dr)) * outS;
            ol = dl + engS * (ol - dl);
            orr = dr + engS * (orr - dr);
            out[0][i] = ol;
            if (numCh > 1) out[1][i] = orr;
        }
        clock += n;
        if (meters != nullptr && (visClock += n) >= (int) (fs / 60.0))
        {
            visClock = 0;
            float vis[96] {};
            for (int k = 0; k < 6; ++k)
            {
                const auto& p = plates[(size_t) k];
                if (k == activeIndex ? ! p.sleeping : p.ringing) p.plate.visualAmplitudes (vis, LaminaMeters::visM, LaminaMeters::visN);
            }
            for (int k = 0; k < 96; ++k)
            {
                auto& a = meters->modes[(size_t) k];
                auto c = a.load (std::memory_order_relaxed);
                while (vis[k] > c && ! a.compare_exchange_weak (c, vis[k], std::memory_order_relaxed)) {}
            }
        }
        if (meters != nullptr)
        {
            auto add = [] (std::atomic<float>& a, float v) { auto c = a.load (std::memory_order_relaxed); while (! a.compare_exchange_weak (c, c + v, std::memory_order_relaxed)) {} };
            auto mx = [] (std::atomic<float>& a, float v) { auto c = a.load (std::memory_order_relaxed); while (v > c && ! a.compare_exchange_weak (c, v, std::memory_order_relaxed)) {} };
            add (meters->wetMs, (float) (wetMs / n));
            mx (meters->unmaskDb, (float) maxCut);
            meters->blocks.fetch_add (1, std::memory_order_relaxed);
        }
    }

    /** One sample of the UNMASK detectors; every 16th sample the cuts and bell coefficients follow. */
    void unmaskTick (double kx, double amount, double& maxCut) noexcept
    {
        for (int b = 0; b < numBands; ++b)
        {
            const double e = std::abs (detState[b].process (detect[b], kx));
            env[b] = e > env[b] ? e + envAtt * (env[b] - e) : e + envRel * (env[b] - e);
        }
        if (++ctl < 16) return;
        ctl = 0;
        for (int b = 0; b < numBands; ++b)
        {
            slow[b] = std::max (env[b], slow[b] * slowRel16);
            double target = 0.0;
            if (amount > 0.0 && env[b] > 1e-4)
            {
                const double rel = std::min (1.0, env[b] / std::max (slow[b], 1e-9));
                target = 12.0 * amount * rel * rel * (3.0 - 2.0 * rel); // smoothstep
            }
            cut[b] = target + cutSmooth * (cut[b] - target);
            if (cut[b] < 0.005) cut[b] = 0.0;
            maxCut = std::max (maxCut, cut[b]);
            // a bell at 0 dB is the identity: it is skipped and its state cleared; coefficients are recomputed only
            // when the cut moved by more than 0.02 dB
            if (cut[b] == 0.0) { if (cutSet[b] != 0.0) { cutSet[b] = 0.0; bellL[b] = bellR[b] = {}; } }
            else if (std::abs (cut[b] - cutSet[b]) > 0.02 || (target == 0.0 && cut[b] < cutSet[b] - 0.005))
            {
                cutSet[b] = cut[b];
                bell[b].peak (bandCos[b], bandSin[b], 1.4, -cut[b]);
            }
        }
    }

    double fs = 48000.0;
    long long clock = 0;    // absolute samples since prepare / reset
    int visClock = 0;
    int maxN = 512;
    LaminaSettings cur, next;
    Oversampler4x os;
    std::vector<double> osBuf, send, key, wetL, wetR, tmpL, tmpR, preLine;
    std::array<Slot, 6> plates;
    int activeIndex = 0, preLen = 1, prePos = 0, ctl = 0;
    ModalBank::Pos posD { 0.37, 0.43 }, posL { 0.71, 0.29 }, posR { 0.83, 0.68 };
    double decayS = 2.2, driveS = 0.2, lowS = 100.0, highS = 9000.0, preS = 0.0, bassS = 0.0, trebS = 0.0;
    double throwS = 0.0, mixS = 0.3, outS = 1.0, engS = 1.0;
    double mixA = 0.999;
    double kDrv = 1.0, cDrv = 0.0, tc = 0.0, invS = 1.0, x0 = 0.0, F0 = 0.0, drvSet = -1.0, fLo = -2.0, fHi = 2.0;
    lamina::Svf dcHp, lowCutF, highCutF, bmLo1, bmLo2;
    std::array<lamina::Biquad, numBands> detect {}, bell {};
    std::array<lamina::BiquadState, numBands> detState {}, bellL {}, bellR {};
    lamina::Biquad bassC, trebC;
    lamina::BiquadState bassL, bassR, trebL, trebR;
    double bandCos[numBands] {}, bandSin[numBands] {};
    double env[numBands] {}, slow[numBands] {}, cut[numBands] {}, cutSet[numBands] {};
    lamina::Biquad emphPre, emphPost;
    lamina::BiquadState emphPreS, emphPostS;
    int driveQuiet = 0;
    bool wetIdle = false;
    double envAtt = 0, envRel = 0, slowRel16 = 0, cutSmooth = 0;
};
} // namespace sdsp
