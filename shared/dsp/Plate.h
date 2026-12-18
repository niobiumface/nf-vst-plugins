#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

/** LAMINA PL-1 plate reverb core (double, JUCE-free). Phase-1 prototype: plate model only (no drive, UNMASK, THROW).

    Hybrid model of a suspended metal plate, mono driver in, two pickups out:

      LOW BAND   modal synthesis of a thin rectangular plate (Kirchhoff bending + membrane tension), simply supported:
                   w_mn^2 = kappa^2 k^4 + c_T^2 k^2,   k^2 = (m pi / Lx)^2 + (n pi / Ly)^2
                 every mode is a 2-pole resonator y = a1 y1 + a2 y2 + sin(w) x (impulse response r^n sin((n+1) w)),
                 weighted by the mode shape at the driver and at each pickup:
                   phi_mn(u, v) = sin(m pi u) sin(n pi v)       (u, v = position across the plate, 0..1)
                 The bank runs at a reduced rate fs / D (ModalRate: D = floor(fs / (4 fTop))), between a Kaiser
                 polyphase decimator and interpolator. Modes only exist up to fTop, so the decimator may alias
                 anything that folds above fTop (stop band from fs/D - fTop): short filters, no audible effect.
                 Modes whose driver x pickup weight is below -66 dB are skipped (they are not excited / not heard).
      HIGH BAND  8-line FDN (Householder feedback, an allpass inside every line for echo density, one-pole damping per
                 line matched to the plate's T60(f)) fed through an LR4 high-pass at fTop and 4 input diffusers.
                 Delayed by the resampler latency so both bands start together.

    Decay per mode: T60(f) = DECAY * shape(f), shape from the material (high frequencies die faster, a little less
    at the very bottom where the damper couples). Mode frequencies get a fixed +-0.15 % tolerance (hash of m, n) so
    degenerate modes do not ring as one.

    Everything is double. The modal inner loop is branch-free structure-of-arrays so compilers vectorise it. */
namespace sdsp
{
inline constexpr double platePi = 3.14159265358979323846;

struct PlateMaterial
{
    const char* name;
    double lx, ly;     // plate size in m
    double kappa;      // sqrt(D / (rho h)) in m^2/s
    double tensionC;   // membrane wave speed in m/s (0 = pure bending)
    double hfCorner;   // Hz where T60 has dropped to 1/sqrt(2)
    double hfSlope;    // exponent of the high-frequency T60 roll-off
    double lfCorner;   // Hz below which T60 shortens a little
    double decayScale; // material-specific T60 multiplier
    double fdnLevel;   // high band level relative to the modal band (calibrated in lamina_proto)
};

inline const PlateMaterial& plateMaterial (int index) noexcept
{
    // STEEL: 2.0 x 1.0 m, 0.5 mm steel (E 200 GPa, rho 7850, nu 0.3): kappa = sqrt(E h^2 / (12 rho (1 - nu^2))) = 0.764
    // GOLD:  small thin foil character: short, soft top, denser low end
    // ALU:   1.5 x 0.75 m, 1 mm aluminium: sparse modes, longer bright ring
    static const PlateMaterial materials[3] = {
        { "STEEL", 2.0, 1.0, 0.764, 18.0, 5200.0, 1.6, 70.0, 1.0, 1.0 },
        { "GOLD", 0.9, 0.62, 0.300, 6.0, 3400.0, 2.0, 110.0, 0.55, 0.7 },
        { "ALU", 1.5, 0.75, 1.557, 25.0, 7000.0, 1.3, 50.0, 1.15, 1.15 },
    };
    return materials[std::clamp (index, 0, 2)];
}

inline double plateT60Shape (const PlateMaterial& m, double f) noexcept
{
    const double hi = 1.0 / std::sqrt (1.0 + std::pow (f / m.hfCorner, 2.0 * m.hfSlope));
    const double lo = 1.0 / std::sqrt (std::sqrt (1.0 + (m.lfCorner / std::max (f, 1.0)) * (m.lfCorner / std::max (f, 1.0))));
    return m.decayScale * hi * lo;
}

/** Kaiser-windowed lowpass FIR (linear phase, odd length) used as decimator and interpolator for one integer factor. */
struct KaiserLowpass
{
    std::vector<double> h;

    static double besselI0 (double x) noexcept
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 64; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
            if (term < 1e-20 * sum) break;
        }
        return sum;
    }

    /** Passband to fp, stopband from fs (Hz) at sample rate rate, attenuation in dB. */
    void design (double fp, double fstop, double rate, double attenDb)
    {
        const double dw = 2.0 * sdsp::platePi * (fstop - fp) / rate;
        int n = (int) std::ceil ((attenDb - 7.95) / (2.285 * dw)) + 1;
        n |= 1;
        const double beta = attenDb > 50.0 ? 0.1102 * (attenDb - 8.7) : 0.5842 * std::pow (attenDb - 21.0, 0.4) + 0.07886 * (attenDb - 21.0);
        const double fc = 0.5 * (fp + fstop) / rate;
        h.assign ((size_t) n, 0.0);
        const int c = n / 2;
        const double i0b = besselI0 (beta);
        double sum = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const int k = i - c;
            const double sinc = k == 0 ? 2.0 * fc : std::sin (2.0 * sdsp::platePi * fc * k) / (sdsp::platePi * k);
            const double t = (double) k / c;
            const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - t * t))) / i0b;
            h[(size_t) i] = sinc * w;
            sum += h[(size_t) i];
        }
        for (auto& v : h) v /= sum; // unity DC gain
    }
};

/** Integer-factor decimator + interpolator pair around a reduced-rate process. */
class ModalRate
{
public:
    void prepare (int factor, double fp, double hostRate)
    {
        d = std::max (1, factor);
        const double low = hostRate / d;
        lp.design (fp, std::max (fp * 1.2, low - fp), hostRate, 110.0);
        n = (int) lp.h.size();
        // polyphase split for the interpolator: phase p uses taps p, p + D, p + 2D ...
        taps = (n + d - 1) / d;
        poly.assign ((size_t) (d * taps), 0.0);
        for (int p = 0; p < d; ++p)
            for (int j = 0; j < taps; ++j)
            {
                const int idx = p + j * d;
                poly[(size_t) (p * taps + j)] = idx < n ? lp.h[(size_t) idx] * d : 0.0;
            }
        inHist.assign ((size_t) n * 2, 0.0);
        lowHist[0].assign ((size_t) taps * 2, 0.0);
        lowHist[1].assign ((size_t) taps * 2, 0.0);
        reset();
    }

    void reset()
    {
        std::fill (inHist.begin(), inHist.end(), 0.0);
        for (auto& v : lowHist) std::fill (v.begin(), v.end(), 0.0);
        inPos = 0;
        lowPos = 0;
        phase = 0;
    }

    int factor() const noexcept { return d; }
    /** After reset(): put the decimator on the phase it would have if it had run since absolute sample 0, so a plate
        that wakes up mid-stream decimates on the same grid whatever the host block size is. */
    void alignTo (long long clock) noexcept { phase = (int) (clock % d); }
    /** Delay of decimate + interpolate in host samples (both filters are linear phase, length n). */
    int latency() const noexcept { return n - 1; }

    /** Pushes one host-rate sample; returns true when a reduced-rate sample is ready in `out`. */
    bool push (double x, double& out) noexcept
    {
        inHist[(size_t) inPos] = x;
        inHist[(size_t) (inPos + n)] = x;
        inPos = inPos + 1 == n ? 0 : inPos + 1;
        if (++phase < d) return false;
        phase = 0;
        // newest sample is at inPos - 1; the doubled buffer lets us read n contiguous samples
        const double* hist = inHist.data() + inPos; // oldest .. newest
        double acc = 0.0;
        for (int i = 0; i < n; ++i) acc += lp.h[(size_t) (n - 1 - i)] * hist[i];
        out = acc;
        return true;
    }

    /** Stores one reduced-rate stereo sample for the interpolator. */
    void pushLow (double l, double r) noexcept
    {
        lowHist[0][(size_t) lowPos] = l;
        lowHist[0][(size_t) (lowPos + taps)] = l;
        lowHist[1][(size_t) lowPos] = r;
        lowHist[1][(size_t) (lowPos + taps)] = r;
        lowPos = lowPos + 1 == taps ? 0 : lowPos + 1;
    }

    /** Host-rate output for interpolation phase p (0..D-1) after the latest pushLow. */
    void interp (int p, double& l, double& r) const noexcept
    {
        const double* c = poly.data() + p * taps;
        const double* hl = lowHist[0].data() + lowPos; // oldest .. newest
        const double* hr = lowHist[1].data() + lowPos;
        double al = 0.0, ar = 0.0;
        for (int j = 0; j < taps; ++j)
        {
            al += c[j] * hl[taps - 1 - j];
            ar += c[j] * hr[taps - 1 - j];
        }
        l = al;
        r = ar;
    }

private:
    KaiserLowpass lp;
    std::vector<double> poly, inHist;
    std::array<std::vector<double>, 2> lowHist;
    int d = 1, n = 1, taps = 1, inPos = 0, lowPos = 0, phase = 0;
};

/** The modal bank at the reduced rate. */
class ModalBank
{
public:
    struct Pos { double u, v; };

    void prepare (double lowRate, int maxModes)
    {
        rate = lowRate;
        cap = maxModes;
        const size_t m = (size_t) maxModes;
        for (auto* v : { &freq, &a1, &a2, &bIn, &gL, &gR, &y1, &y2, &t60, &cosW, &shape }) v->assign (m, 0.0);
        mIdx.assign (m, 0);
        nIdx.assign (m, 0);
        act.assign (m + 4, 0);
        quads.assign (m / 4 + 1, Quad {});
    }

    /** Builds the mode list for a material up to fTop (Hz). Not real-time (message thread / prepare). */
    void build (const PlateMaterial& mat, double fTop)
    {
        material = &mat;
        count = 0;
        const double fMin = 30.0;
        const int mMax = (int) std::ceil (mat.lx / sdsp::platePi * std::sqrt (2.0 * sdsp::platePi * fTop / mat.kappa)) + 2;
        const int nMax = (int) std::ceil (mat.ly / sdsp::platePi * std::sqrt (2.0 * sdsp::platePi * fTop / mat.kappa)) + 2;
        for (int mm = 1; mm <= mMax && count < cap; ++mm)
            for (int nn = 1; nn <= nMax && count < cap; ++nn)
            {
                const double kx = mm * sdsp::platePi / mat.lx, ky = nn * sdsp::platePi / mat.ly, k2 = kx * kx + ky * ky;
                const double w = std::sqrt (mat.kappa * mat.kappa * k2 * k2 + mat.tensionC * mat.tensionC * k2);
                double f = w / (2.0 * sdsp::platePi);
                // fixed manufacturing tolerance, +-0.15 %
                uint32_t hsh = (uint32_t) mm * 2654435761u ^ (uint32_t) nn * 40503u;
                hsh ^= hsh >> 15; hsh *= 2246822519u; hsh ^= hsh >> 13;
                f *= 1.0 + 0.0015 * ((hsh & 0xffff) / 32767.5 - 1.0);
                if (f < fMin || f > fTop) continue;
                freq[(size_t) count] = f;
                cosW[(size_t) count] = std::cos (2.0 * platePi * f / rate);
                bIn[(size_t) count] = std::sin (2.0 * platePi * f / rate);
                shape[(size_t) count] = plateT60Shape (mat, f) / plateT60Shape (plateMaterial (0), 500.0);
                mIdx[(size_t) count] = mm;
                nIdx[(size_t) count] = nn;
                ++count;
            }
        std::fill (y1.begin(), y1.end(), 0.0);
        std::fill (y2.begin(), y2.end(), 0.0);
        decayValue = -1.0;
        sxD.assign ((size_t) mMax + 1, 0.0); syD.assign ((size_t) nMax + 1, 0.0);
        sxL.assign ((size_t) mMax + 1, 0.0); syL.assign ((size_t) nMax + 1, 0.0);
        sxR.assign ((size_t) mMax + 1, 0.0); syR.assign ((size_t) nMax + 1, 0.0);
        nActive = 0;
    }

    int modes() const noexcept { return count; }
    int activeModes() const noexcept { return nActive; }

    /** Sets T60 at the reference (500 Hz on STEEL). Recomputes poles; call per block only when it changed. */
    void setDecay (double seconds) noexcept
    {
        if (seconds == decayValue) return;
        decayValue = seconds;
        const double k = -6.907755278982137 / (seconds * rate); // ln(10^-3)
        for (int i = 0; i < count; ++i)
        {
            const double r = std::exp (k / shape[(size_t) i]);
            a1[(size_t) i] = 2.0 * r * cosW[(size_t) i];
            a2[(size_t) i] = -r * r;
            t60[(size_t) i] = seconds * shape[(size_t) i];
        }
        dirty = true;
    }

    /** Driver and pickups in plate coordinates (0..1). Recomputes weights and the active list. */
    void setPositions (Pos driver, Pos left, Pos right) noexcept
    {
        auto fill = [] (std::vector<double>& s, double u) {
            for (size_t k = 0; k < s.size(); ++k) s[k] = std::sin ((double) k * sdsp::platePi * u);
        };
        fill (sxD, driver.u); fill (syD, driver.v);
        fill (sxL, left.u); fill (syL, left.v);
        fill (sxR, right.u); fill (syR, right.v);
        for (int i = 0; i < count; ++i)
        {
            const size_t m = (size_t) mIdx[(size_t) i], n = (size_t) nIdx[(size_t) i];
            const double d = sxD[m] * syD[n];
            gL[(size_t) i] = d * sxL[m] * syL[n];
            gR[(size_t) i] = d * sxR[m] * syR[n];
        }
        dirty = true;
    }

    /** Rebuilds the packed active arrays (keeps the running state of modes that stay active). */
    void commit() noexcept
    {
        if (! dirty) return;
        dirty = false;
        // write running state back
        for (int j = 0; j < nActive; ++j)
        {
            const Quad& q = quads[(size_t) (j / 4)];
            if (act[(size_t) j] >= 0)
            {
                y1[(size_t) act[(size_t) j]] = q.y1[j % 4];
                y2[(size_t) act[(size_t) j]] = q.y2[j % 4];
            }
        }
        const double thr = 5e-4; // -66 dB
        nActive = 0;
        for (int i = 0; i < count; ++i)
        {
            if (std::max (std::abs (gL[(size_t) i]), std::abs (gR[(size_t) i])) < thr)
            {
                y1[(size_t) i] = y2[(size_t) i] = 0.0;
                continue;
            }
            const int j = nActive++;
            Quad& q = quads[(size_t) (j / 4)];
            const int l = j % 4;
            act[(size_t) j] = i;
            q.y1[l] = y1[(size_t) i];
            q.y2[l] = y2[(size_t) i];
            q.a1[l] = a1[(size_t) i];
            q.a2[l] = a2[(size_t) i];
            q.b[l] = bIn[(size_t) i];
            q.gl[l] = gL[(size_t) i];
            q.gr[l] = gR[(size_t) i];
        }
        // pad to a multiple of 4 with silent modes so the loop has no tail
        while (nActive % 4 != 0)
        {
            const int j = nActive++;
            Quad& q = quads[(size_t) (j / 4)];
            const int l = j % 4;
            act[(size_t) j] = -1;
            q.y1[l] = q.y2[l] = q.a1[l] = q.a2[l] = q.b[l] = q.gl[l] = q.gr[l] = 0.0;
        }
    }

    void clear() noexcept
    {
        std::fill (y1.begin(), y1.end(), 0.0);
        std::fill (y2.begin(), y2.end(), 0.0);
        for (auto& q : quads) for (int j = 0; j < 4; ++j) q.y1[j] = q.y2[j] = 0.0;
    }

    /** One reduced-rate sample. Four modes per step with four partial sums: the compiler maps each step onto
        SIMD lanes (SSE2: 2 x 2, AVX2: 1 x 4) without reassociating floating-point sums. */
    inline void tick (double x, double& outL, double& outR) noexcept
    {
        double l[4] = { 0, 0, 0, 0 }, r[4] = { 0, 0, 0, 0 };
        Quad* __restrict qd = quads.data();
        const int nq = nActive / 4;
        for (int k = 0; k < nq; ++k)
        {
            Quad& q = qd[k];
            for (int j = 0; j < 4; ++j)
            {
                const double y = q.a1[j] * q.y1[j] + q.a2[j] * q.y2[j] + q.b[j] * x;
                q.y2[j] = q.y1[j];
                q.y1[j] = y;
                l[j] += q.gl[j] * y;
                r[j] += q.gr[j] * y;
            }
        }
        outL = (l[0] + l[1]) + (l[2] + l[3]);
        outR = (r[0] + r[1]) + (r[2] + r[3]);
    }

    /** Sum of |state| - used to detect when the bank has rung out. */
    double energy() const noexcept
    {
        double e = 0.0;
        for (int k = 0; k < nActive / 4; ++k)
            for (int j = 0; j < 4; ++j) e += quads[(size_t) k].y1[j] * quads[(size_t) k].y1[j];
        return e;
    }

    double frequency (int i) const noexcept { return freq[(size_t) i]; }

    /** For the UI: envelope amplitude (driver-weighted displacement) of the running modes with m <= mMax, n <= nMax,
        max-ed into out[(m - 1) * nMax + (n - 1)]. Culled modes (silent at both pickups) are not simulated, so they
        read 0. ~nActive multiply-adds, called at frame rate. */
    void visualAmplitudes (float* out, int mMax, int nMax, double gain) const noexcept
    {
        for (int j = 0; j < nActive; ++j)
        {
            const int i = act[(size_t) j];
            if (i < 0) continue;
            const int m = mIdx[(size_t) i], n = nIdx[(size_t) i];
            if (m > mMax || n > nMax) continue;
            const Quad& q = quads[(size_t) (j / 4)];
            const double y1 = q.y1[j % 4], y2 = q.y2[j % 4], c = cosW[(size_t) i], sn = std::max (1e-6, bIn[(size_t) i]);
            const double a = std::sqrt (std::max (0.0, y1 * y1 + y2 * y2 - 2.0 * c * y1 * y2)) / sn;
            const float v = (float) (gain * a * std::abs (sxD[(size_t) m] * syD[(size_t) n]));
            float& o = out[(m - 1) * nMax + (n - 1)];
            o = std::max (o, v);
        }
    }

    /** Expected IR energy of the bank (host samples, before modalGain) per unit input. The decimated impulse reaches
        the bank with amplitude 1/D, every mode then rings r^n sin((n+1) w): energy 1 / (2 (1 - r^2)) ~ T60 fs_low / 27.6
        per unit amplitude; interpolation keeps the amplitude and has D host samples per reduced-rate sample.
        Matches the rendered energy within +-0.7 dB (decimator passband ripple / edge). */
    double expectedEnergy (int factor) const noexcept
    {
        double e = 0.0;
        for (int i = 0; i < count; ++i)
        {
            const double g2 = 0.5 * (gL[(size_t) i] * gL[(size_t) i] + gR[(size_t) i] * gR[(size_t) i]);
            e += g2 * t60[(size_t) i];
        }
        return e * rate / (factor * 27.631021115928547);
    }

private:
    const PlateMaterial* material = &plateMaterial (0);
    double rate = 6000.0, decayValue = -1.0;
    int cap = 0, count = 0, nActive = 0;
    bool dirty = true;
    std::vector<double> freq, a1, a2, bIn, gL, gR, y1, y2, t60, cosW, shape;
    std::vector<int> mIdx, nIdx, act;
    struct alignas (32) Quad { double y1[4], y2[4], a1[4], a2[4], b[4], gl[4], gr[4]; };
    std::vector<Quad> quads;
    std::vector<double> sxD, syD, sxL, syL, sxR, syR;
};

/** High band: 8-line FDN with nested allpasses, damping matched to the plate's T60(f). */
class PlateFdn
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        // line lengths in ms (mutually prime at 48 kHz), short: a plate has no early-reflection pattern, only density
        static const double ms[8] = { 9.7, 11.3, 13.1, 14.9, 16.7, 18.1, 20.3, 22.9 };
        static const double apMs[8] = { 2.3, 3.1, 1.7, 2.9, 3.7, 1.3, 2.7, 3.3 };
        static const double diffMs[4] = { 1.1, 1.9, 2.7, 3.9 };
        for (int i = 0; i < 8; ++i)
        {
            len[i] = std::max (4, (int) std::round (ms[i] * 1e-3 * fs));
            line[i].assign ((size_t) len[i], 0.0);
            apLen[i] = std::max (2, (int) std::round (apMs[i] * 1e-3 * fs));
            ap[i].assign ((size_t) apLen[i], 0.0);
        }
        for (int i = 0; i < 4; ++i)
        {
            diffLen[i] = std::max (2, (int) std::round (diffMs[i] * 1e-3 * fs));
            diff[i].assign ((size_t) diffLen[i], 0.0);
        }
        reset();
    }

    void reset()
    {
        for (int i = 0; i < 8; ++i)
        {
            std::fill (line[i].begin(), line[i].end(), 0.0);
            std::fill (ap[i].begin(), ap[i].end(), 0.0);
            pos[i] = apPos[i] = 0;
            lp[i] = 0.0;
        }
        for (int i = 0; i < 4; ++i)
        {
            std::fill (diff[i].begin(), diff[i].end(), 0.0);
            diffPos[i] = 0;
        }
    }

    /** Matches the line gains / damping to T60 at 2 kHz and 10 kHz of the material shape. */
    void setDecay (const PlateMaterial& m, double seconds) noexcept
    {
        const double ref = plateT60Shape (plateMaterial (0), 500.0);
        const double tLo = std::max (0.05, seconds * plateT60Shape (m, 2000.0) / ref);
        const double tHi = std::max (0.03, seconds * plateT60Shape (m, 10000.0) / ref);
        for (int i = 0; i < 8; ++i)
        {
            const double totalLen = len[i] + apLen[i];
            const double gLo = std::pow (10.0, -3.0 * totalLen / (tLo * fs));
            const double gHi = std::pow (10.0, -3.0 * totalLen / (tHi * fs));
            // one-pole lowpass y = (1 - p) x + p y1 has gain 1 at DC and (1 - p)/(1 + p) at Nyquist; fit 2k/10k
            // approximately: DC gain = gLo, ratio at the top = gHi / gLo
            const double ratio = std::clamp (gHi / gLo, 0.05, 1.0);
            const double p = (1.0 - ratio) / (1.0 + ratio);
            pole[i] = p;
            gain[i] = gLo;
        }
    }

    inline void tick (double x, double& outL, double& outR) noexcept
    {
        // input diffusion (series allpasses, g = 0.7)
        for (int i = 0; i < 4; ++i)
        {
            auto& b = diff[i];
            const double dl = b[(size_t) diffPos[i]];
            const double v = x + 0.7 * dl;
            b[(size_t) diffPos[i]] = v;
            x = dl - 0.7 * v;
            diffPos[i] = diffPos[i] + 1 == diffLen[i] ? 0 : diffPos[i] + 1;
        }
        double o[8];
        double sum = 0.0;
        for (int i = 0; i < 8; ++i)
        {
            o[i] = line[i][(size_t) pos[i]];
            sum += o[i];
        }
        const double hh = sum * (2.0 / 8.0);
        const double l = o[0] - o[2] + o[4] - o[6];
        const double r = o[1] - o[3] + o[5] - o[7];
        for (int i = 0; i < 8; ++i)
        {
            double fb = o[i] - hh;                          // Householder
            lp[i] = (1.0 - pole[i]) * fb + pole[i] * lp[i]; // damping
            fb = lp[i] * gain[i] + x * ((i & 1) ? -0.35 : 0.35);
            // allpass inside the line (g = 0.6) for density
            auto& a = ap[i];
            const double dl = a[(size_t) apPos[i]];
            const double v = fb + 0.6 * dl;
            a[(size_t) apPos[i]] = v;
            fb = dl - 0.6 * v;
            apPos[i] = apPos[i] + 1 == apLen[i] ? 0 : apPos[i] + 1;
            line[i][(size_t) pos[i]] = fb;
            pos[i] = pos[i] + 1 == len[i] ? 0 : pos[i] + 1;
        }
        outL = l * 0.5;
        outR = r * 0.5;
    }

private:
    double fs = 48000.0;
    std::array<std::vector<double>, 8> line, ap;
    std::array<std::vector<double>, 4> diff;
    int len[8] {}, pos[8] {}, apLen[8] {}, apPos[8] {}, diffLen[4] {}, diffPos[4] {};
    double lp[8] {}, pole[8] {}, gain[8] {};
};

/** Second-order Butterworth high-pass (TPT SVF), applied twice = LR4. */
struct SvfHighpass
{
    double g = 0.0, k = std::sqrt (2.0), a1 = 0, a2 = 0, a3 = 0, s1 = 0, s2 = 0;
    void set (double fc, double fs) noexcept
    {
        g = std::tan (sdsp::platePi * fc / fs);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() noexcept { s1 = s2 = 0.0; }
    double process (double x) noexcept
    {
        const double v3 = x - s2;
        const double v1 = a1 * s1 + a2 * v3;
        const double v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0 * v1 - s1;
        s2 = 2.0 * v2 - s2;
        return x - k * v1 - v2;
    }
};

/** The whole plate: mono in, stereo wet out at the host rate. */
class PlateReverb
{
public:
    enum Quality { eco = 0, hq = 1 };

    static double topFrequency (int quality) noexcept { return quality == hq ? 2400.0 : 1200.0; }

    void prepare (double sampleRate, int quality = eco, int materialIndex = 0)
    {
        fs = sampleRate;
        q = quality;
        mat = materialIndex;
        const double fTop = topFrequency (q);
        const int d = std::max (1, (int) std::floor (fs / (4.0 * fTop)));
        rateChange.prepare (d, fTop, fs);
        bank.prepare (fs / d, 6000);
        bank.build (plateMaterial (mat), fTop);
        fdn.prepare (fs);
        hp1.set (fTop, fs);
        hp2.set (fTop, fs);
        align.assign ((size_t) rateChange.latency() + 1, 0.0);
        alignPos = 0;
        decay = -1.0;
        setDecay (2.2);
        bank.setPositions (driverPos, leftPos, rightPos);
        bank.commit();
        reset();
    }

    void reset() noexcept
    {
        rateChange.reset();
        bank.clear();
        fdn.reset();
        hp1.reset();
        hp2.reset();
        std::fill (align.begin(), align.end(), 0.0);
        phase = 0;
        heldL = heldR = 0.0;
    }

    void setDecay (double seconds) noexcept
    {
        if (seconds == decay) return;
        decay = seconds;
        bank.setDecay (seconds);
        fdn.setDecay (plateMaterial (mat), seconds);
    }

    void setPositions (ModalBank::Pos driver, ModalBank::Pos left, ModalBank::Pos right) noexcept
    {
        driverPos = driver;
        leftPos = left;
        rightPos = right;
        bank.setPositions (driver, left, right);
    }

    int modes() const noexcept { return bank.modes(); }
    int activeModes() const noexcept { return bank.activeModes(); }

    /** Raw IR energies at the current decay and positions (gains 1): modal analytic, high band rendered (cheap). */
    double modalRawEnergy() const noexcept { return bank.expectedEnergy (rateChange.factor()); }
    double fdnRawEnergy()
    {
        fdn.reset(); hp1.reset(); hp2.reset();
        double e = 0.0;
        const int n = (int) (3.0 * fs);
        for (int i = 0; i < n; ++i)
        {
            double l, r;
            fdn.tick (hp2.process (hp1.process (i == 0 ? 1.0 : 0.0)), l, r);
            e += 0.5 * (l * l + r * r);
        }
        fdn.reset(); hp1.reset(); hp2.reset();
        return e;
    }

    /** Sets modalGain / fdnGain so the IR energy is 1 at the current decay, with `fdnShare` = high band energy / modal
        energy (per material and quality, measured by lamina_proto's band match at the crossover). */
    void calibrate (double fdnShare)
    {
        const double em = std::max (1e-30, modalRawEnergy()), ef = std::max (1e-30, fdnRawEnergy());
        modalGain = std::sqrt (1.0 / (em * (1.0 + fdnShare)));
        fdnGain = std::sqrt (fdnShare / (ef * (1.0 + fdnShare))) / plateMaterial (mat).fdnLevel;
    }

    /** High band energy share per material (STEEL, GOLD, ALU) and quality (ECO, HQ), from lamina_proto. */
    static double defaultFdnShare (int material, int quality) noexcept
    {
        static const double share[3][2] = { { 5.39, 2.91 }, { 4.11, 2.96 }, { 6.71, 3.30 } };
        return share[std::clamp (material, 0, 2)][std::clamp (quality, 0, 1)];
    }
    int modalFactor() const noexcept { return rateChange.factor(); }
    /** Mode envelopes for the UI, see ModalBank::visualAmplitudes. */
    void visualAmplitudes (float* out, int mMax, int nMax) const noexcept { bank.visualAmplitudes (out, mMax, nMax, modalGain); }
    /** reset() for a plate that starts at absolute sample `clock` (see ModalRate::alignTo). */
    void resetAt (long long clock) noexcept { reset(); rateChange.alignTo (clock); }
    double modalGain = 1.0; // overall modal band gain (calibrated)
    double fdnGain = 1.0;   // overall high band gain (calibrated)

    /** n host-rate mono input samples -> stereo wet. */
    void process (const double* in, double* outL, double* outR, int n) noexcept
    {
        bank.commit();
        const double fGain = fdnGain * plateMaterial (mat).fdnLevel;
        const int d = rateChange.factor();
        for (int i = 0; i < n; ++i)
        {
            const double x = in[i];
            double low;
            if (rateChange.push (x, low))
            {
                double l, r;
                bank.tick (low, l, r);
                rateChange.pushLow (l, r);
                phase = 0;
            }
            double ml, mr;
            rateChange.interp (phase, ml, mr);
            phase = std::min (phase + 1, d - 1);

            // high band, delayed so both bands start together
            const double h = hp2.process (hp1.process (x));
            align[(size_t) alignPos] = h;
            alignPos = alignPos + 1 == (int) align.size() ? 0 : alignPos + 1;
            const double hd = align[(size_t) alignPos];
            double fl, fr;
            fdn.tick (hd, fl, fr);
            outL[i] = modalGain * ml + fGain * fl;
            outR[i] = modalGain * mr + fGain * fr;
        }
    }

private:
    ModalRate rateChange;
    ModalBank bank;
    PlateFdn fdn;
    SvfHighpass hp1, hp2;
    std::vector<double> align;
    ModalBank::Pos driverPos { 0.37, 0.43 }, leftPos { 0.71, 0.29 }, rightPos { 0.83, 0.68 };
    double fs = 48000.0, decay = -1.0, heldL = 0.0, heldR = 0.0;
    int q = eco, mat = 0, alignPos = 0, phase = 0;
};
} // namespace sdsp
