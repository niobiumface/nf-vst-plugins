#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include "Oversampler.h"

/** KERF K-808 soft clipper core (double, JUCE-free). process() takes one stereo frame at the oversampled rate
    (176-192 kHz); the curve itself runs another 2x higher (352-384 kHz, one more Kaiser half-band stage), so the
    clipper works at 8x the host rate.

    Signal path per channel (u = input after INPUT DRIVE):
      808 SPLIT  lo = LR4 lowpass(u) (two Butterworth TPT SVFs), hi = u - lo  (complementary: hi + lo == u, sample-exact)
                 lo' = (T / ld) * hardKnee(lo * ld / T)   the low band's own, harder clip, level-neutral below it
                 s   = u + split * (lo' - lo)             (split crossfades 0..1, so the switch never clicks)
      2x UP      half-band, passband to 0.25 x the oversampled rate, -140 dB
      PRE-EMPH   p = P(s), 6-tap linear-phase FIR that pre-compensates the ADAA's 2-tap average:
                 |P * A| = 1 - (1 - cos^2(w/2))^3  (-0.0002 dB at 20 kHz at the clip rate)
      CLIP       y = T * ADAA1[f](p / T)   f = CIRCUIT curve shaped by KNEE, |f| <= 1, slope 1 at 0
                 first-order antiderivative anti-aliasing for every curve (closed-form antiderivatives)
      DC         wet = lin + HPF5Hz(y - lin), lin = A(p) = the linear part of y. Only the clipper's residual is
                 high-passed: asymmetric curves leave no DC, and nothing below the knee is touched (no LF phase shift).
      CEILING    wet = clamp(wet, -T, T)
      2x DOWN    the same half-band
    ref = u delayed by exactly the wet path's linear delay (latencyOs(), padded to whole host samples): the dry path
    for MIX / DELTA. The band-limiting filters after the clip can ring past the ceiling; CeilingLimiter (below) runs
    after the final downsampling at the host rate and makes the sample peak hold. */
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

    /** osRate = the oversampled rate, factor = oversampling factor (the delay is padded to whole host samples).
        Allocates (half-band filter), call off the audio thread. */
    void prepare (double osRate, int factor)
    {
        fs = osRate;
        clipFs = 2.0 * osRate;
        hb.design (sdsp::Oversampler4x::tapsFor (0.25 * osRate, clipFs));
        // clip-rate path: FIR 2.5 + ADAA 0.5 + 1 pad = 4 samples (2 at the oversampled rate); half-band round trip = centre()
        const int core = 2 + hb.centre();
        osPad = (factor - core % factor) % factor;
        delayOs = core + osPad;
        xfStep = 1.0 / (0.02 * clipFs);
        ctlCoef = std::exp (-1.0 / (0.02 * fs / (double) ctlRate));
        splitCoef = std::exp (-1.0 / (0.02 * fs));
        hpG = std::tan (3.14159265358979 * 5.0 / clipFs);
        hpG = hpG / (1.0 + hpG);
        kneeCur = kneeTarget;
        freqCur = freqTarget;
        ldCur = ldTarget;
        splitCur = splitTarget;
        cur = shapeFor (circuit, kneeCur);
        prev = cur;
        xf = 1.0;
        updateSvf();
        for (auto& c : ch) { c.refLine.assign ((size_t) delayOs + 1, 0.0); c.padLine.assign ((size_t) osPad + 1, 0.0); }
        reset();
    }

    void reset()
    {
        for (int i = 0; i < 2; ++i)
        {
            auto& c = ch[(size_t) i];
            c.hs.fill (0.0);
            c.pPrev = c.hpZ = 0.0;
            c.z.fill (0.0);
            c.svfActive = false;
            c.corePad = 0.0;
            std::fill (c.refLine.begin(), c.refLine.end(), 0.0);
            std::fill (c.padLine.begin(), c.padLine.end(), 0.0);
            c.refPos = c.padPos = 0;
            c.cacheValid = { false, false };
            hb.reset (i);
        }
        ctlCount = 0;
    }

    /** Delay of wet / ref in oversampled samples (a multiple of the factor). */
    int latencyOs() const noexcept { return delayOs; }

    void setCircuit (int c) noexcept
    {
        c = std::clamp (c, 0, numCircuits - 1);
        if (c == circuit) return;
        // crossfade from whatever is audible now to the new curve
        prev = xf < 0.5 ? prev : cur;
        circuit = c;
        cur = shapeFor (circuit, kneeCur);
        xf = 0.0;
        for (auto& s : ch) { s.cacheValid[1] = s.cacheValid[0]; s.cacheG[1] = s.cacheG[0]; s.cacheT[1] = s.cacheT[0]; s.cacheQ[1] = s.cacheQ[0]; s.cacheValid[0] = false; }
    }
    void setKnee (double k01) noexcept { kneeTarget = std::clamp (k01, 0.0, 1.0); }
    void setSplit (bool on, double freqHz, double lowDriveGain) noexcept
    {
        splitTarget = on ? 1.0 : 0.0;
        freqTarget = std::clamp (freqHz, 20.0, 400.0);
        ldTarget = std::clamp (lowDriveGain, 0.05, 20.0);
    }
    int getCircuit() const noexcept { return circuit; }

    /** u: driven input (numCh <= 2), T: ceiling (linear, > 0). Writes wet (clipped) and ref (u, delayed alike). */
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
        const double xf0 = xf;
        if (fading) xf = std::min (1.0, xf + 2.0 * xfStep);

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
                if (! s.svfActive) s.z.fill (0.0);
            }

            // ---- reference: pure delay
            const size_t rl = s.refLine.size();
            s.refLine[(size_t) s.refPos] = x;
            s.refPos = (s.refPos + 1) % (int) rl;
            ref[c] = s.refLine[(size_t) s.refPos];   // delayOs samples back

            // ---- clip at 2x the oversampled rate
            double a, b;
            hb.up (c, sIn, a, b);
            a = core (s, a, T, xf0 + xfStep, fading);
            b = core (s, b, T, xf, fading);
            double w = hb.down (c, a, b);

            // ---- pad to whole host samples
            if (osPad > 0)
            {
                const size_t pl = s.padLine.size();
                s.padLine[(size_t) s.padPos] = w;
                s.padPos = (s.padPos + 1) % (int) pl;
                w = s.padLine[(size_t) s.padPos];
            }
            wet[c] = w;
        }
        if (! fading) prev = cur;
    }

    /** The FIR (exposed for tests). */
    static constexpr std::array<double, 6> preTaps { 1.0 / 32.0, -7.0 / 32.0, 22.0 / 32.0, 22.0 / 32.0, -7.0 / 32.0, 1.0 / 32.0 };

private:
    static constexpr int ctlRate = 16;
    static constexpr double lowKnee = 0.08;   // the 808 band's clip: hard, small quadratic knee (C1)

    struct Channel
    {
        std::array<double, 6> hs {};
        double pPrev = 0.0, hpZ = 0.0, corePad = 0.0;
        std::array<double, 4> z {};          // two SVFs x two states
        bool svfActive = false;
        std::vector<double> refLine, padLine;
        int refPos = 0, padPos = 0;
        std::array<double, 2> cacheG {}, cacheT {}, cacheQ {};
        std::array<bool, 2> cacheValid { false, false };
    };

    /** One clip-rate sample: FIR, ADAA clip (crossfaded while the circuit changes), residual DC blocker, clamp, 1-sample pad. */
    double core (Channel& s, double in, double T, double fade, bool fading) noexcept
    {
        const double p = fir (s.hs, in);
        const double lin = 0.5 * (p + s.pPrev);
        const double invT = 1.0 / T;
        const double q1 = p * invT, q0 = s.pPrev * invT;
        double y = adaa (cur, q1, q0, T, s, 0);
        if (fading)
        {
            const double yo = adaa (prev, q1, q0, T, s, 1);
            y = yo + std::min (1.0, fade) * (y - yo);
        }
        y *= T;
        s.pPrev = p;

        const double res = y - lin;
        const double v = (res - s.hpZ) * hpG;
        const double lp = v + s.hpZ;
        s.hpZ = lp + v;
        const double w = std::clamp (lin + (res - lp), -T, T);
        const double out = s.corePad;
        s.corePad = w;
        return out;
    }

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
        const bool hit = s.cacheValid[i] && s.cacheT[i] == T && s.cacheQ[i] == q0 && (slot == 0 ? ! shapeMoved : true);
        const double g0 = hit ? s.cacheG[i] : sh.G (q0);
        s.cacheG[i] = g1; s.cacheT[i] = T; s.cacheQ[i] = q1; s.cacheValid[i] = true;
        const double d = q1 - q0;
        if (std::abs (d) > 1.0e-7) return (g1 - g0) / d;
        return sh.f (0.5 * (q0 + q1));
    }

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
        shapeMoved = false;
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

    double fs = 192000.0, clipFs = 384000.0;
    int osPad = 0, delayOs = 4;
    sdsp::Oversampler4x::HalfBand hb;
    std::array<Channel, 2> ch;
    int circuit = diode;
    clipcurve::Shape cur = shapeFor (diode, 0.5), prev = cur;
    double xf = 1.0, xfStep = 0.0003;
    bool shapeMoved = false;
    double kneeTarget = 0.5, kneeCur = 0.5;
    double freqTarget = 100.0, freqCur = 100.0, ldTarget = 1.0, ldCur = 1.0;
    double splitTarget = 0.0, splitCur = 0.0, splitCoef = 0.999;
    double ctlCoef = 0.9, hpG = 0.0;
    double a1 = 1.0, a2 = 0.0, a3 = 0.0;
    int ctlCount = 0;
};

/** Sample-peak ceiling after the final downsampling (host rate, stereo-linked, double): a short lookahead limiter
    (min-hold over the lookahead + moving-average attack ramp, one-pole release) followed by a clamp. The band-limited
    clipper output only rings a little past the ceiling, so it rarely does more than shave those ripples.
    Gain is exactly 1 when nothing exceeds the ceiling. Allocates in prepare(). */
class CeilingLimiter
{
public:
    void prepare (double sampleRate, double lookaheadMs = 0.5, double releaseMs = 10.0)
    {
        L = std::max (4, (int) std::lround (lookaheadMs * 0.001 * sampleRate));
        size = L + 1;
        for (auto& d : delay) d.assign ((size_t) size, 0.0);
        dqVal.assign ((size_t) size + 1, 1.0);
        dqIdx.assign ((size_t) size + 1, 0);
        avgRing.assign ((size_t) L, 1.0);
        rel = std::exp (-1.0 / (releaseMs * 0.001 * sampleRate));
        reset();
    }

    void reset()
    {
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0);
        std::fill (avgRing.begin(), avgRing.end(), 1.0);
        writePos = avgPos = 0;
        avgSum = (double) L;
        head = tail = counter = 0;
        smooth = gain = 1.0;
    }

    int latency() const noexcept { return L; }
    double currentGain() const noexcept { return gain; }

    /** Processes one frame in place (delayed by latency()), |out| <= T. */
    void process (double* frame, int numCh, double T) noexcept
    {
        double peak = 0.0;
        for (int c = 0; c < numCh; ++c) peak = std::max (peak, std::abs (frame[c]));
        const double req = peak > T ? T / peak : 1.0;

        const long long n = counter++;
        const long long cap = (long long) dqVal.size();
        while (tail > head && dqVal[(size_t) ((tail - 1) % cap)] >= req) --tail;
        dqVal[(size_t) (tail % cap)] = req;
        dqIdx[(size_t) (tail % cap)] = n;
        ++tail;
        while (dqIdx[(size_t) (head % cap)] <= n - size) ++head;
        const double m = dqVal[(size_t) (head % cap)];

        smooth = m < smooth ? m : m + rel * (smooth - m);
        if (smooth > 1.0 - 1.0e-9) smooth = 1.0;

        avgSum += smooth - avgRing[(size_t) avgPos];
        avgRing[(size_t) avgPos] = smooth;
        if (++avgPos == L)
        {
            avgPos = 0;
            avgSum = 0.0;                                  // re-sum once per lap: no rounding drift
            for (double v : avgRing) avgSum += v;
        }
        gain = std::min (1.0, avgSum / (double) L);
        if (gain > 1.0 - 1.0e-12) gain = 1.0;

        const int readPos = (writePos + 1) % size;
        for (int c = 0; c < numCh; ++c)
        {
            auto& d = delay[(size_t) c];
            d[(size_t) writePos] = frame[c];
            const double y = d[(size_t) readPos];
            frame[c] = gain == 1.0 ? std::clamp (y, -T, T) : std::clamp (y * gain, -T, T);
        }
        writePos = readPos;
    }

private:
    int L = 24, size = 25;
    std::array<std::vector<double>, 2> delay;
    std::vector<double> dqVal, avgRing;
    std::vector<long long> dqIdx;
    long long head = 0, tail = 0, counter = 0;
    int writePos = 0, avgPos = 0;
    double avgSum = 0.0, rel = 0.99, smooth = 1.0, gain = 1.0;
};
} // namespace sdsp
