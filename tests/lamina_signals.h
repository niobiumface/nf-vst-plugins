#pragma once
// Shared test signals and helpers for lamina_proto.cpp and lamina_snapshot.cpp (no JUCE).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace lam
{
inline constexpr double pi = 3.14159265358979323846;
struct Stereo { std::vector<double> l, r; };

inline void writeWav (const std::string& path, const Stereo& s, double rate)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) { std::printf ("cannot write %s\n", path.c_str()); return; }
    const uint32_t n = (uint32_t) s.l.size(), bytes = n * 6;
    auto u32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16); u16 (1); u16 (2); u32 ((uint32_t) rate); u32 ((uint32_t) rate * 6); u16 (6); u16 (24);
    std::fwrite ("data", 1, 4, f); u32 (bytes);
    for (uint32_t i = 0; i < n; ++i)
        for (double v : { s.l[i], s.r[i] })
        {
            const int32_t q = (int32_t) std::lround (std::clamp (v, -1.0, 1.0 - 1.0 / 8388608.0) * 8388607.0);
            const uint8_t b[3] = { (uint8_t) (q & 0xff), (uint8_t) ((q >> 8) & 0xff), (uint8_t) ((q >> 16) & 0xff) };
            std::fwrite (b, 1, 3, f);
        }
    std::fclose (f);
    std::printf ("  wrote %s\n", path.c_str());
}

struct Rng
{
    uint32_t s = 0x9e3779b9u;
    double next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s / 4294967296.0) * 2.0 - 1.0; }
};

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void bandpass (double f, double q, double fs)
    {
        const double w = 2 * pi * f / fs, al = std::sin (w) / (2 * q), a0 = 1 + al;
        b0 = al / a0; b1 = 0; b2 = -al / a0; a1 = -2 * std::cos (w) / a0; a2 = (1 - al) / a0;
    }
    void lowpass (double f, double q, double fs)
    {
        const double w = 2 * pi * f / fs, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
        b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    double p (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};

/** Snare-like hits every 0.75 s: noise burst through a bandpass + a short 190 Hz body. */
inline std::vector<double> snareLoop (double fs, double seconds)
{
    std::vector<double> x ((size_t) (fs * seconds), 0.0);
    Rng rng;
    Biquad bp; bp.bandpass (3500, 0.7, fs);
    const int period = (int) (0.75 * fs);
    for (size_t i = 0; i < x.size(); ++i)
    {
        const int t = (int) (i % (size_t) period);
        if (i > x.size() - (size_t) (fs * 3.0)) { x[i] = 0.0; continue; } // let the tail ring at the end
        const double tt = t / fs;
        const double noise = bp.p (rng.next()) * std::exp (-tt * 22.0) * 1.6;
        const double body = std::sin (2 * pi * 190 * tt) * std::exp (-tt * 30.0) * 0.6;
        x[i] = 0.5 * (noise + body);
    }
    return x;
}

/** Synthetic sung/rapped phrase: glottal pulses (pitch contour) through 3 formant filters, syllables gated. */
inline std::vector<double> vocalPhrase (double fs, double seconds)
{
    std::vector<double> x ((size_t) (fs * seconds), 0.0);
    struct Vowel { double f1, f2, f3; };
    const Vowel vowels[5] = { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } };
    // syllables: start, length (s), vowel, pitch (Hz)
    struct Syl { double t, len; int v; double f0; };
    const Syl syl[] = { { 0.2, 0.22, 0, 196 }, { 0.48, 0.18, 1, 220 }, { 0.72, 0.4, 3, 247 }, { 1.3, 0.2, 2, 220 },
                        { 1.55, 0.2, 0, 196 }, { 1.8, 0.7, 4, 175 }, { 3.0, 0.15, 1, 262 }, { 3.2, 0.15, 0, 247 },
                        { 3.4, 0.9, 3, 220 } };
    Rng rng;
    double phase = 0.0;
    Biquad f1, f2, f3, tilt;
    tilt.lowpass (4000, 0.7, fs);
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = i / fs;
        double env = 0.0, f0 = 200.0;
        int v = 0;
        for (const auto& s : syl)
            if (t >= s.t && t < s.t + s.len)
            {
                const double a = std::min ({ 1.0, (t - s.t) / 0.02, (s.t + s.len - t) / 0.05 });
                env = a;
                f0 = s.f0 * (1.0 + 0.012 * std::sin (2 * pi * 5.5 * t));
                v = s.v;
            }
        if (i % 64 == 0)
        {
            f1.bandpass (vowels[v].f1, 6, fs);
            f2.bandpass (vowels[v].f2, 9, fs);
            f3.bandpass (vowels[v].f3, 12, fs);
        }
        phase += f0 / fs;
        double pulse = 0.0;
        if (phase >= 1.0) { phase -= 1.0; pulse = 1.0; }
        const double src = tilt.p (pulse * 3.0 + 0.02 * rng.next());
        x[i] = env * (f1.p (src) * 1.0 + f2.p (src) * 0.5 + f3.p (src) * 0.25) * 2.2;
    }
    return x;
}


inline std::vector<double> impulse (double fs, double seconds)
{
    std::vector<double> x ((size_t) (fs * seconds), 0.0);
    x[0] = 1.0;
    return x;
}

inline double bandEnergy (const std::vector<double>& x, double f, double fs)
{
    Biquad a, b; a.bandpass (f, 1.4, fs); b.bandpass (f, 1.4, fs);
    double e = 0;
    for (double v : x) { const double y = b.p (a.p (v)); e += y * y; }
    return e;
}

/** T60 of an octave band from the Schroeder curve, fitted between -5 and -25 dB. */
inline double t60Band (const std::vector<double>& x, double f, double fs)
{
    Biquad a, b; a.bandpass (f, 1.4, fs); b.bandpass (f, 1.4, fs);
    std::vector<double> e (x.size());
    for (size_t i = 0; i < x.size(); ++i) { const double y = b.p (a.p (x[i])); e[i] = y * y; }
    for (size_t i = e.size() - 1; i-- > 0;) e[i] += e[i + 1];
    const double e0 = e[0];
    if (e0 <= 0) return 0;
    double t5 = -1, t25 = -1;
    for (size_t i = 0; i < e.size(); ++i)
    {
        const double db = 10 * std::log10 (e[i] / e0 + 1e-30);
        if (t5 < 0 && db <= -5) t5 = i / fs;
        if (t25 < 0 && db <= -25) { t25 = i / fs; break; }
    }
    return t5 < 0 || t25 < 0 ? 0 : 3.0 * (t25 - t5);
}

/** Normalised echo density (Abel & Huang), 20 ms window centred at t. 1 = Gaussian-dense. */
inline double echoDensity (const std::vector<double>& x, double t, double fs)
{
    const int c = (int) (t * fs), h = (int) (0.01 * fs);
    double var = 0;
    for (int i = c - h; i < c + h; ++i) var += x[(size_t) i] * x[(size_t) i];
    const double sd = std::sqrt (var / (2 * h));
    int out = 0;
    for (int i = c - h; i < c + h; ++i) out += std::abs (x[(size_t) i]) > sd;
    return (out / (2.0 * h)) / 0.3173;
}

/** Third-octave band energies (dB re the 1 kHz band) of a signal, 63 Hz .. 10 kHz. */
inline std::vector<double> thirdOctaves (const std::vector<double>& x, double fs)
{
    std::vector<double> out;
    double ref = 0;
    std::vector<double> e;
    for (int k = -12; k <= 10; ++k)
    {
        const double f = 1000.0 * std::pow (2.0, k / 3.0);
        Biquad a, b; a.bandpass (f, 4.3, fs); b.bandpass (f, 4.3, fs);
        double s = 0;
        for (double v : x) { const double y = b.p (a.p (v)); s += y * y; }
        e.push_back (s);
        if (k == 0) ref = s;
    }
    for (double v : e) out.push_back (10 * std::log10 (v / ref + 1e-30));
    return out;
}

/** RMS difference in dB of the 1/12-octave spectra of two signals (onset 0..80 ms), 100 Hz .. 8 kHz. */
inline double colourDistance (const std::vector<double>& a, const std::vector<double>& b, double fs)
{
    const size_t n = (size_t) (0.08 * fs);
    double acc = 0;
    int cnt = 0;
    for (int k = -48; k <= 36; ++k)
    {
        const double f = 1000.0 * std::pow (2.0, k / 12.0);
        auto band = [&] (const std::vector<double>& x) {
            Biquad p, q; p.bandpass (f, 17.0, fs); q.bandpass (f, 17.0, fs);
            double s = 0;
            for (size_t i = 0; i < n; ++i) { const double y = q.p (p.p (x[i])); s += y * y; }
            return s;
        };
        const double d = 10 * std::log10 ((band (a) + 1e-30) / (band (b) + 1e-30));
        acc += d * d;
        ++cnt;
    }
    return std::sqrt (acc / cnt);
}

inline double correlation (const Stereo& s, size_t from)
{
    double lr = 0, ll = 0, rr = 0;
    for (size_t i = from; i < s.l.size(); ++i) { lr += s.l[i] * s.r[i]; ll += s.l[i] * s.l[i]; rr += s.r[i] * s.r[i]; }
    return lr / std::sqrt (ll * rr + 1e-30);
}

inline double energy (const Stereo& s) { double e = 0; for (size_t i = 0; i < s.l.size(); ++i) e += 0.5 * (s.l[i] * s.l[i] + s.r[i] * s.r[i]); return e; }

} // namespace lam
