#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>
#include <string>

namespace sdsp::lich
{
/** Building blocks of the Lich wavetable synth: FFT, the wavetable (time domain + harmonic spectrum per frame),
    the spectral frame pipeline (frame interpolation, spectral filter, band limit) and the phase warps.
    No JUCE, no allocation after construction in anything the audio thread calls. */

inline constexpr int frameLen = 2048;   // samples per frame (the common wavetable format)
inline constexpr int maxFrames = 256;
inline constexpr int specLen = 1024;    // harmonic slots per frame (index = harmonic number, 0 unused)
inline constexpr int maxHarm = 1023;
inline constexpr float twoPi = 6.283185307179586f;
inline constexpr float pi = 3.14159265358979f;

//==============================================================================
/** Fast approximations used per harmonic (accurate to ~1e-4, plenty for building waveforms). */
inline float wrapPi (float x) noexcept
{
    x -= twoPi * std::floor ((x + pi) * (1.0f / twoPi));
    return x;
}

/** sin and cos of x (any range). */
inline void fastSinCos (float x, float& s, float& c) noexcept
{
    x = wrapPi (x);
    auto sinP = [] (float v) noexcept // v in [-pi, pi]
    {
        // fold to [-pi/2, pi/2]
        if (v > pi * 0.5f) v = pi - v;
        else if (v < -pi * 0.5f) v = -pi - v;
        const float v2 = v * v;
        return v * (1.0f + v2 * (-0.16666667f + v2 * (0.0083333310f + v2 * (-0.00019840874f + v2 * 2.7525562e-6f))));
    };
    s = sinP (x);
    float xc = x + pi * 0.5f;
    if (xc > pi) xc -= twoPi;
    c = sinP (xc);
}

inline float fastAtan2 (float y, float x) noexcept
{
    const float ax = std::abs (x), ay = std::abs (y);
    if (ax < 1.0e-20f && ay < 1.0e-20f) return 0.0f;
    const float a = std::min (ax, ay) / std::max (ax, ay);
    const float s = a * a;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax) r = 1.57079637f - r;
    if (x < 0.0f) r = pi - r;
    return y < 0.0f ? -r : r;
}

inline float fastExp2 (float x) noexcept
{
    x = std::clamp (x, -60.0f, 60.0f);
    const float fi = std::floor (x);
    const float f = x - fi;
    const float p = 1.0f + f * (0.69314718f + f * (0.24022650f + f * (0.05550411f + f * (0.00961813f + f * 0.00133336f))));
    return std::ldexp (p, (int) fi);
}

inline float fastTanh (float x) noexcept
{
    x = std::clamp (x, -4.5f, 4.5f);
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

//==============================================================================
/** Iterative radix-2 complex FFT (in place, unscaled), any power-of-two size up to maxN. */
class Fft
{
public:
    explicit Fft (int maxSize = frameLen) : maxN (maxSize), cosT ((size_t) maxSize / 2), sinT ((size_t) maxSize / 2)
    {
        for (int k = 0; k < maxN / 2; ++k)
        {
            cosT[(size_t) k] = (float) std::cos (2.0 * 3.141592653589793 * k / maxN);
            sinT[(size_t) k] = (float) std::sin (2.0 * 3.141592653589793 * k / maxN);
        }
    }

    int getMaxSize() const noexcept { return maxN; }

    /** inverse = false: X[k] = sum x[n] e^{-j2pi kn/N}; inverse = true: the same with e^{+j...} (no 1/N). */
    void transform (float* re, float* im, int n, bool inverse) const noexcept
    {
        for (int i = 1, j = 0; i < n; ++i)
        {
            int bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
        }
        const float sg = inverse ? 1.0f : -1.0f;
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len >> 1, step = maxN / len;
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const float wr = cosT[(size_t) (k * step)], wi = sg * sinT[(size_t) (k * step)];
                    const int a = i + k, b = a + half;
                    const float vr = re[b] * wr - im[b] * wi;
                    const float vi = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - vr; im[b] = im[a] - vi;
                    re[a] += vr;        im[a] += vi;
                }
        }
    }

    /** out[n] = Re sum_{h=1}^{H} c_h e^{+j 2pi h n / N}, c_h = cre[h] + j cim[h], H < N/2.
        Real inverse FFT through one complex FFT of size N/2. zr / zi: scratch of N/2. */
    void synthesise (const float* cre, const float* cim, int H, float* out, int N, float* zr, float* zi) const noexcept
    {
        const int M = N / 2;
        H = std::min (H, M - 1);
        const int step = maxN / N;
        auto Xr = [&] (int k) { return k >= 1 && k <= H ? 0.5f * cre[k] : 0.0f; };
        auto Xi = [&] (int k) { return k >= 1 && k <= H ? 0.5f * cim[k] : 0.0f; };
        for (int k = 0; k < M; ++k)
        {
            const float ar = Xr (k), ai = Xi (k);
            const float br = Xr (M - k), bi = -Xi (M - k); // conj (X[M-k])
            const float dr = ar - br, di = ai - bi;
            const float er = k < maxN / 2 / step ? cosT[(size_t) (k * step)] : 0.0f;
            const float ei = k < maxN / 2 / step ? sinT[(size_t) (k * step)] : 0.0f;
            zr[k] = (ar + br) - (er * di + ei * dr);
            zi[k] = (ai + bi) + (er * dr - ei * di);
        }
        transform (zr, zi, M, true);
        for (int n = 0; n < M; ++n) { out[2 * n] = zr[n]; out[2 * n + 1] = zi[n]; }
    }

private:
    int maxN;
    std::vector<float> cosT, sinT;
};

//==============================================================================
/** A wavetable: frames x 2048 samples plus the harmonic spectrum of every frame (complex and polar). */
struct Wavetable
{
    std::string name = "SINE";
    int frames = 1;
    int topHarm = 1;                 // highest harmonic with content in any frame
    int factory = -1;                // factory table index, -1 = user table (imported, resynthesised or edited)
    float rootHz = 0.0f;             // resynthesis: detected pitch (0 = none)
    std::vector<float> wave, re, im, mag, ph;

    void resize (int numFrames)
    {
        frames = std::clamp (numFrames, 1, maxFrames);
        wave.assign ((size_t) (frames * frameLen), 0.0f);
        re.assign ((size_t) (frames * specLen), 0.0f);
        im = mag = ph = re;
    }

    float* frameWave (int f) noexcept { return wave.data() + (size_t) f * frameLen; }
    const float* frameWave (int f) const noexcept { return wave.data() + (size_t) f * frameLen; }

    /** wave -> spectrum for one frame (DC removed). */
    void analyseFrame (int f, const Fft& fft)
    {
        std::vector<float> r (frameWave (f), frameWave (f) + frameLen), i ((size_t) frameLen, 0.0f);
        fft.transform (r.data(), i.data(), frameLen, false);
        const size_t o = (size_t) f * specLen;
        re[o] = im[o] = mag[o] = ph[o] = 0.0f;
        for (int h = 1; h < specLen; ++h)
        {
            const float cr = 2.0f * r[(size_t) h] / frameLen, ci = 2.0f * i[(size_t) h] / frameLen;
            setHarm (f, h, cr, ci);
        }
    }

    void setHarm (int f, int h, float cr, float ci) noexcept
    {
        const size_t k = (size_t) f * specLen + (size_t) h;
        re[k] = cr; im[k] = ci;
        mag[k] = std::sqrt (cr * cr + ci * ci);
        ph[k] = std::atan2 (ci, cr);
    }

    void setPolar (int f, int h, float m, float p) noexcept
    {
        const size_t k = (size_t) f * specLen + (size_t) h;
        mag[k] = m; ph[k] = p;
        re[k] = m * std::cos (p); im[k] = m * std::sin (p);
    }

    /** spectrum -> wave for one frame. */
    void synthFrame (int f, const Fft& fft)
    {
        std::vector<float> zr ((size_t) frameLen), zi ((size_t) frameLen);
        const size_t o = (size_t) f * specLen;
        fft.synthesise (re.data() + o, im.data() + o, maxHarm, frameWave (f), frameLen, zr.data(), zi.data());
    }

    void analyseAll (const Fft& fft)
    {
        for (int f = 0; f < frames; ++f) analyseFrame (f, fft);
        updateTopHarm();
    }

    void updateTopHarm()
    {
        float peak = 0.0f;
        for (auto m : mag) peak = std::max (peak, m);
        topHarm = 1;
        const float thr = peak * 1.0e-4f;
        for (int f = 0; f < frames; ++f)
            for (int h = maxHarm; h > topHarm; --h)
                if (mag[(size_t) f * specLen + (size_t) h] > thr) { topHarm = h; break; }
    }

    float peak() const noexcept
    {
        float p = 0.0f;
        for (auto v : wave) p = std::max (p, std::abs (v));
        return p;
    }

    /** Scales everything (wave + spectrum). */
    void scaleAll (float g) noexcept
    {
        for (auto& v : wave) v *= g;
        for (size_t k = 0; k < re.size(); ++k) { re[k] *= g; im[k] *= g; mag[k] *= g; }
    }

    void scaleFrame (int f, float g) noexcept
    {
        float* w = frameWave (f);
        for (int i = 0; i < frameLen; ++i) w[i] *= g;
        const size_t o = (size_t) f * specLen;
        for (int h = 0; h < specLen; ++h) { re[o + (size_t) h] *= g; im[o + (size_t) h] *= g; mag[o + (size_t) h] *= g; }
    }

    float framePeak (int f) const noexcept
    {
        float p = 0.0f;
        const float* w = frameWave (f);
        for (int i = 0; i < frameLen; ++i) p = std::max (p, std::abs (w[i]));
        return p;
    }

    /** Normalises the loudest frame to 1 (keeps the relation between frames). */
    void normaliseGlobal (float target = 1.0f) noexcept
    {
        const float p = peak();
        if (p > 1.0e-9f) scaleAll (target / p);
    }

    /** Normalises every frame on its own (near-silent frames are lifted at most 40 dB). */
    void normaliseFrames (float target = 1.0f) noexcept
    {
        for (int f = 0; f < frames; ++f)
        {
            const float p = framePeak (f);
            if (p > 1.0e-9f) scaleFrame (f, std::min (target / p, 100.0f));
        }
    }

    /** Linear-interpolated sample of a frame (for display). */
    float sampleAt (int f, float phase) const noexcept
    {
        const float* w = frameWave (std::clamp (f, 0, frames - 1));
        float x = (phase - std::floor (phase)) * (float) frameLen;
        const int i0 = (int) x;
        const float fr = x - (float) i0;
        const float a = w[i0 & (frameLen - 1)], b = w[(i0 + 1) & (frameLen - 1)];
        return a + (b - a) * fr;
    }
};

//==============================================================================
/** Spectral filter + interpolation settings for building one frame. */
struct FrameSpec
{
    float pos = 0.0f;       // 0..1 across the frames
    bool spectral = false;  // frame interpolation: false = linear (complex), true = spectral (magnitude + phase)
    float shift = 0.0f;     // formant shift in semitones (spectral envelope stretch)
    float comb = 0.0f;      // 0..1 comb depth
    float teeth = 2.0f;     // comb period in harmonics (1.5..24)
    float tilt = 0.0f;      // dB per octave
    float blur = 0.0f;      // 0..1 spectral blur (smoothing across harmonics)
};

/** Scratch for the frame pipeline (one per thread). */
struct FrameScratch
{
    std::array<float, specLen + 2> m {}, p {}, m2 {}, cr {}, ci {};
    std::array<double, specLen + 2> prefix {};
    std::array<float, frameLen> zr {}, zi {};
};

inline const std::array<float, specLen>& log2Table()
{
    static const std::array<float, specLen> t = []
    {
        std::array<float, specLen> a {};
        for (int h = 1; h < specLen; ++h) a[(size_t) h] = std::log2 ((float) h);
        return a;
    }();
    return t;
}

/** Fixed random phase offsets per harmonic (SOUL DRAIN scatter). */
inline const std::array<float, specLen>& scatterTable()
{
    static const std::array<float, specLen> t = []
    {
        std::array<float, specLen> a {};
        uint32_t s = 0x9e3779b9u;
        for (int h = 0; h < specLen; ++h)
        {
            s ^= s << 13; s ^= s >> 17; s ^= s << 5;
            a[(size_t) h] = ((float) (s >> 8) * (1.0f / 16777216.0f) * 2.0f - 1.0f) * pi;
        }
        a[1] = 0.0f; // keep the fundamental
        return a;
    }();
    return t;
}

/** Interpolates the frame at spec.pos and applies the spectral filter for harmonics 1..H.
    Result in polar form (sc.m = magnitude, sc.p = phase). Returns H actually used. */
inline int buildPolarFrame (const Wavetable& t, const FrameSpec& spec, int H, FrameScratch& sc) noexcept
{
    H = std::clamp (H, 1, maxHarm);
    const float fpos = std::clamp (spec.pos, 0.0f, 1.0f) * (float) (t.frames - 1);
    const int f0 = std::min ((int) fpos, t.frames - 1);
    const int f1 = std::min (f0 + 1, t.frames - 1);
    const float w = fpos - (float) f0;
    const size_t o0 = (size_t) f0 * specLen, o1 = (size_t) f1 * specLen;

    // source range needed for the formant shift (envelope read at h / s)
    const float s = spec.shift != 0.0f ? std::exp2 (spec.shift / 12.0f) : 1.0f;
    const int Hs = std::min (maxHarm, (int) std::ceil ((float) H / s) + 2);
    const int Hm = std::max (H, Hs);

    if (spec.spectral)
    {
        for (int h = 1; h <= Hm; ++h)
        {
            const float ma = t.mag[o0 + (size_t) h], mb = t.mag[o1 + (size_t) h];
            const float pa = t.ph[o0 + (size_t) h], pb = t.ph[o1 + (size_t) h];
            sc.m[(size_t) h] = ma + (mb - ma) * w;
            // the weaker partial follows the stronger one's phase, the rest rotates the short way: no cancellation
            float d = wrapPi (pb - pa);
            sc.p[(size_t) h] = pa + d * w;
        }
    }
    else
    {
        for (int h = 1; h <= Hm; ++h)
        {
            const float r = t.re[o0 + (size_t) h] + (t.re[o1 + (size_t) h] - t.re[o0 + (size_t) h]) * w;
            const float i = t.im[o0 + (size_t) h] + (t.im[o1 + (size_t) h] - t.im[o0 + (size_t) h]) * w;
            sc.m[(size_t) h] = std::sqrt (r * r + i * i);
            sc.p[(size_t) h] = fastAtan2 (i, r);
        }
    }
    sc.m[0] = 0.0f;

    // formant shift: the spectral envelope is stretched by s, the harmonics (and their phases) stay
    if (s != 1.0f)
    {
        for (int h = 1; h <= H; ++h)
        {
            const float src = (float) h / s;
            float v = 0.0f;
            if (src >= 1.0f)
            {
                const int i0 = (int) src;
                const float fr = src - (float) i0;
                if (i0 + 1 <= Hm) v = sc.m[(size_t) i0] + (sc.m[(size_t) i0 + 1] - sc.m[(size_t) i0]) * fr;
                else if (i0 <= Hm) v = sc.m[(size_t) i0] * (1.0f - fr);
            }
            else v = sc.m[1] * src * src; // below the fundamental: fade
            sc.m2[(size_t) h] = v;
        }
        for (int h = 1; h <= H; ++h) sc.m[(size_t) h] = sc.m2[(size_t) h];
    }

    // blur: box filter whose width grows with the harmonic number (log-ish smoothing), energy kept
    if (spec.blur > 0.001f)
    {
        sc.prefix[0] = 0.0;
        for (int h = 1; h <= H; ++h) sc.prefix[(size_t) h] = sc.prefix[(size_t) h - 1] + (double) sc.m[(size_t) h];
        const float b = spec.blur * spec.blur;
        for (int h = 1; h <= H; ++h)
        {
            const int r = (int) (b * (1.0f + 0.45f * (float) h));
            const int lo = std::max (1, h - r), hi = std::min (H, h + r);
            const float avg = (float) ((sc.prefix[(size_t) hi] - sc.prefix[(size_t) lo - 1]) / (double) (hi - lo + 1));
            sc.m2[(size_t) h] = sc.m[(size_t) h] + (avg - sc.m[(size_t) h]) * std::min (1.0f, spec.blur * 2.0f);
        }
        for (int h = 1; h <= H; ++h) sc.m[(size_t) h] = sc.m2[(size_t) h];
    }

    // tilt (dB/oct around the fundamental) and comb (peaks at multiples of `teeth`)
    const bool doTilt = std::abs (spec.tilt) > 0.01f, doComb = spec.comb > 0.001f;
    if (doTilt || doComb)
    {
        const auto& lg = log2Table();
        const float tiltExp = spec.tilt / 6.0206f;
        const float cw = twoPi / std::max (1.0f, spec.teeth);
        for (int h = 1; h <= H; ++h)
        {
            float g = 1.0f;
            if (doTilt) g = fastExp2 (tiltExp * lg[(size_t) h]);
            if (doComb)
            {
                float sn, cs;
                fastSinCos (cw * (float) (h - 1), sn, cs);
                g *= 1.0f - spec.comb * 0.5f * (1.0f - cs);
            }
            sc.m[(size_t) h] *= g;
        }
        // keep the loudness roughly constant under strong tilt
        if (doTilt && spec.tilt > 0.0f) for (int h = 1; h <= H; ++h) sc.m[(size_t) h] *= fastExp2 (-tiltExp * 2.5f);
    }
    return H;
}

/** Polar spectrum -> one cycle of N samples (+4 guard samples for interpolation). */
inline void renderPolar (const float* m, const float* p, int H, float* out, int N, const Fft& fft, FrameScratch& sc) noexcept
{
    H = std::min (H, N / 2 - 1);
    for (int h = 1; h <= H; ++h)
    {
        float sn, cs;
        fastSinCos (p[h], sn, cs);
        sc.cr[(size_t) h] = m[h] * cs;
        sc.ci[(size_t) h] = m[h] * sn;
    }
    fft.synthesise (sc.cr.data(), sc.ci.data(), H, out, N, sc.zr.data(), sc.zi.data());
    for (int i = 0; i < 4; ++i) out[N + i] = out[i];
}

/** Table size for H harmonics (>= 4 samples per period of the top harmonic, 64..2048). */
inline int tableSizeFor (int H) noexcept
{
    int n = 64;
    while (n < 4 * H && n < frameLen) n <<= 1;
    return n;
}

//==============================================================================
/** Warp types (two slots per oscillator). */
enum WarpType { warpOff = 0, warpBend, warpSync, warpFold, warpFormant, warpMirror, warpQuant, warpPwm, warpFm, numWarps };

inline const char* warpName (int w) noexcept
{
    static const char* n[] = { "OFF", "BEND", "SYNC", "FOLD", "FORMANT", "MIRROR", "QUANTIZE", "PWM", "FM" };
    return n[std::clamp (w, 0, (int) numWarps - 1)];
}

/** Phase multiplier a warp applies to the frame content (for the band limit). */
inline float warpStretch (int type, float amt) noexcept
{
    if (type == warpSync) return 1.0f + amt * 15.0f;
    if (type == warpFormant) return 1.0f + amt * 7.0f;
    if (type == warpPwm) return 1.0f / std::max (0.04f, 1.0f - amt * 0.96f);
    return 1.0f;
}

/** Phase-domain part of a warp. `mod` = the other oscillator (FM). Returns the warped phase in [0, 1);
    `gate` is set to 0 when the formant warp silences the rest of the cycle. */
inline float warpPhase (int type, float amt, float p, float mod, float& gate) noexcept
{
    switch (type)
    {
        case warpBend:
        {
            // symmetric skew around the centre: x(1+k)/(1+kx) on each half
            const float k = amt * 10.0f;
            if (p < 0.5f) { const float x = 2.0f * p; return 0.5f * x * (1.0f + k) / (1.0f + k * x); }
            const float x = 2.0f - 2.0f * p;
            return 1.0f - 0.5f * x * (1.0f + k) / (1.0f + k * x);
        }
        case warpSync:
        {
            const float q = p * (1.0f + amt * 15.0f);
            return q - std::floor (q);
        }
        case warpFormant:
        {
            const float q = p * (1.0f + amt * 7.0f);
            if (q >= 1.0f) { gate = 0.0f; return 0.0f; }
            return q;
        }
        case warpQuant:
        {
            if (amt < 0.001f) return p;
            const float n = std::exp2 (1.5f + 9.5f * (1.0f - amt));
            return std::floor (p * n) / n;
        }
        case warpPwm:
        {
            const float w = 0.5f - 0.48f * amt;
            return p < w ? p * 0.5f / w : 0.5f + (p - w) * 0.5f / (1.0f - w);
        }
        case warpFm:
        {
            const float q = p + amt * 1.6f * mod;
            return q - std::floor (q);
        }
        default: return p;
    }
}

/** Output-domain part of a warp (fold, quantize levels). */
inline float warpOut (int type, float amt, float y) noexcept
{
    if (type == warpFold)
    {
        float t = (y * (1.0f + amt * 7.0f) + 1.0f) * 0.25f;
        t -= std::floor (t);
        return t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t;
    }
    if (type == warpQuant && amt > 0.001f)
    {
        const float lv = std::exp2 (1.0f + 10.0f * (1.0f - amt));
        return std::round (y * lv) / lv;
    }
    return y;
}

/** Mirror phase (second half = the first half backwards). */
inline float mirrorPhase (float p) noexcept { return p < 0.5f ? 2.0f * p : 2.0f - 2.0f * p; }

/** Reads a cycle of size N (power of two, with guard samples) at phase p in [0,1). */
inline float readTable (const float* t, int N, float p) noexcept
{
    const float x = p * (float) N;
    const int i = (int) x;
    const float f = x - (float) i;
    const int a = i & (N - 1);
    return t[a] + (t[a + 1] - t[a]) * f;
}

/** Applies both warp slots to one read of table `t` (used by the voices and the display). */
inline float warpedRead (const float* t, int N, float p, const int* type, const float* amt, float mod) noexcept
{
    if (type[0] == warpOff && type[1] == warpOff) return readTable (t, N, p);
    float gate = 1.0f;
    float q = p;
    bool mirror = false;
    float mirrorAmt = 0.0f;
    for (int k = 0; k < 2; ++k)
    {
        if (type[k] == warpMirror) { mirror = true; mirrorAmt = std::max (mirrorAmt, amt[k]); }
        else if (type[k] != warpOff && type[k] != warpFold) q = warpPhase (type[k], amt[k], q, mod, gate);
    }
    float y = readTable (t, N, q);
    if (mirror) y += (readTable (t, N, mirrorPhase (q)) - y) * mirrorAmt;
    for (int k = 0; k < 2; ++k)
        if (type[k] == warpFold || type[k] == warpQuant) y = warpOut (type[k], amt[k], y);
    return y * gate;
}
} // namespace sdsp::lich
