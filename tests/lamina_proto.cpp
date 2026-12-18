// LAMINA PL-1 phase-1 prototype: plate model only (shared/dsp/Plate.h), no JUCE.
//   lamina_proto <outDir>            -> calibration, measurements, CPU, listening WAVs
//   lamina_proto <outDir> --cpu      -> CPU only
// Listening files: IRs per material / quality, snare + vocal phrase dry and wet, pickup positions compared.
#include "../shared/dsp/Plate.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

using sdsp::PlateReverb;
using Pos = sdsp::ModalBank::Pos;

namespace
{
struct Stereo { std::vector<double> l, r; };

void writeWav (const std::string& path, const Stereo& s, double rate)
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
        const double w = 2 * sdsp::platePi * f / fs, al = std::sin (w) / (2 * q), a0 = 1 + al;
        b0 = al / a0; b1 = 0; b2 = -al / a0; a1 = -2 * std::cos (w) / a0; a2 = (1 - al) / a0;
    }
    void lowpass (double f, double q, double fs)
    {
        const double w = 2 * sdsp::platePi * f / fs, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
        b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    double p (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};

/** Snare-like hits every 0.75 s: noise burst through a bandpass + a short 190 Hz body. */
std::vector<double> snareLoop (double fs, double seconds)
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
        const double body = std::sin (2 * sdsp::platePi * 190 * tt) * std::exp (-tt * 30.0) * 0.6;
        x[i] = 0.5 * (noise + body);
    }
    return x;
}

/** Synthetic sung/rapped phrase: glottal pulses (pitch contour) through 3 formant filters, syllables gated. */
std::vector<double> vocalPhrase (double fs, double seconds)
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
                f0 = s.f0 * (1.0 + 0.012 * std::sin (2 * sdsp::platePi * 5.5 * t));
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

Stereo render (PlateReverb& p, const std::vector<double>& in)
{
    Stereo s { std::vector<double> (in.size()), std::vector<double> (in.size()) };
    const int block = 256;
    for (size_t pos = 0; pos < in.size(); pos += block)
    {
        const int n = (int) std::min<size_t> (block, in.size() - pos);
        p.process (in.data() + pos, s.l.data() + pos, s.r.data() + pos, n);
    }
    return s;
}

std::vector<double> impulse (double fs, double seconds)
{
    std::vector<double> x ((size_t) (fs * seconds), 0.0);
    x[0] = 1.0;
    return x;
}

double bandEnergy (const std::vector<double>& x, double f, double fs)
{
    Biquad a, b; a.bandpass (f, 1.4, fs); b.bandpass (f, 1.4, fs);
    double e = 0;
    for (double v : x) { const double y = b.p (a.p (v)); e += y * y; }
    return e;
}

/** T60 of an octave band from the Schroeder curve, fitted between -5 and -25 dB. */
double t60Band (const std::vector<double>& x, double f, double fs)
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
double echoDensity (const std::vector<double>& x, double t, double fs)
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
std::vector<double> thirdOctaves (const std::vector<double>& x, double fs)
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
double colourDistance (const std::vector<double>& a, const std::vector<double>& b, double fs)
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

double correlation (const Stereo& s, size_t from)
{
    double lr = 0, ll = 0, rr = 0;
    for (size_t i = from; i < s.l.size(); ++i) { lr += s.l[i] * s.r[i]; ll += s.l[i] * s.l[i]; rr += s.r[i] * s.r[i]; }
    return lr / std::sqrt (ll * rr + 1e-30);
}

double energy (const Stereo& s) { double e = 0; for (size_t i = 0; i < s.l.size(); ++i) e += 0.5 * (s.l[i] * s.l[i] + s.r[i] * s.r[i]); return e; }

/** Calibrates the high band against the modal band at the crossover and the total IR energy to 1 at DECAY 2.2 s. */
void calibrate (PlateReverb& p, double fs, int q, bool print)
{
    const double fTop = PlateReverb::topFrequency (q);
    const auto ir = impulse (fs, 4.0);
    p.modalGain = 1.0; p.fdnGain = 0.0; p.reset();
    const auto m = render (p, ir);
    p.modalGain = 0.0; p.fdnGain = 1.0; p.reset();
    const auto h = render (p, ir);
    // compare one octave below and one above the crossover (equal energy per octave)
    const double em = bandEnergy (m.l, fTop / 1.6, fs) + bandEnergy (m.r, fTop / 1.6, fs);
    const double eh = bandEnergy (h.l, fTop * 1.6, fs) + bandEnergy (h.r, fTop * 1.6, fs);
    const double fdn = std::sqrt (em / std::max (eh, 1e-30));
    p.modalGain = 1.0; p.fdnGain = fdn; p.reset();
    const double e = energy (render (p, ir));
    const double g = 1.0 / std::sqrt (e);
    p.modalGain = g; p.fdnGain = fdn * g; p.reset();
    if (print) std::printf ("  calibration: modalGain %.6g, fdnGain %.6g (high band %.2f dB re modal)\n", p.modalGain, p.fdnGain, 20 * std::log10 (fdn));
}

Stereo mix (const std::vector<double>& dry, const Stereo& wet, double amount)
{
    Stereo s { std::vector<double> (dry.size()), std::vector<double> (dry.size()) };
    for (size_t i = 0; i < dry.size(); ++i)
    {
        s.l[i] = (1 - amount) * dry[i] + amount * wet.l[i];
        s.r[i] = (1 - amount) * dry[i] + amount * wet.r[i];
    }
    return s;
}

Stereo mono (const std::vector<double>& x) { return { x, x }; }

double cpuPercent (double fs, int q, bool moving)
{
    PlateReverb p;
    p.prepare (fs, q, 0);
    calibrate (p, fs, q, false);
    p.setDecay (2.2);
    const auto voc = vocalPhrase (fs, 5.0), sn = snareLoop (fs, 5.0);
    std::vector<double> sig (voc.size());
    for (size_t i = 0; i < sig.size(); ++i) sig[i] = voc[i] + sn[i];
    std::vector<double> l (256), r (256);
    const double seconds = 20.0;
    const int blocks = (int) (fs * seconds / 256);
    double total = 0;
    for (int b = 0; b < blocks; ++b)
    {
        const size_t off = ((size_t) b * 256) % (sig.size() - 256);
        const auto t0 = std::chrono::high_resolution_clock::now();
        if (moving)
        {
            const double u = 0.5 + 0.3 * std::sin (b * 0.01);
            p.setPositions ({ 0.37, 0.43 }, { u, 0.29 }, { 0.83, 1.0 - u * 0.5 });
        }
        p.process (sig.data() + off, l.data(), r.data(), 256);
        total += std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
    }
    return 100.0 * total / seconds;
}
} // namespace

int main (int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : ".";
    const bool cpuOnly = argc > 2 && std::strcmp (argv[2], "--cpu") == 0;
    const double fs = 48000.0;
    const char* qName[2] = { "ECO", "HQ" };
    if (std::system (("mkdir -p '" + out + "'").c_str()) != 0) std::printf ("mkdir failed\n");

    if (! cpuOnly)
    {
        std::printf ("== Modes, calibration and decay (48 kHz, DECAY 2.2 s) ==\n");
        const auto ir = impulse (fs, 6.0);
        const auto voc = vocalPhrase (fs, 6.0), sn = snareLoop (fs, 6.0);
        writeWav (out + "/00_dry_vocal.wav", mono (voc), fs);
        writeWav (out + "/00_dry_snare.wav", mono (sn), fs);
        for (int mat = 0; mat < 3; ++mat)
            for (int q = 0; q < 2; ++q)
            {
                PlateReverb p;
                p.prepare (fs, q, mat);
                std::printf ("%s %s: %d modes up to %.0f Hz, %d active, modal rate %.0f Hz (D = %d)\n", sdsp::plateMaterial (mat).name, qName[q],
                             p.modes(), PlateReverb::topFrequency (q), p.activeModes(), fs / p.modalFactor(), p.modalFactor());
                calibrate (p, fs, q, true);
                const auto s = render (p, ir);
                std::printf ("  T60 [s]  125: %.2f  250: %.2f  500: %.2f  1k: %.2f  2k: %.2f  4k: %.2f  8k: %.2f\n", t60Band (s.l, 125, fs), t60Band (s.l, 250, fs),
                             t60Band (s.l, 500, fs), t60Band (s.l, 1000, fs), t60Band (s.l, 2000, fs), t60Band (s.l, 4000, fs), t60Band (s.l, 8000, fs));
                std::printf ("  echo density at 50 ms: %.2f, at 200 ms: %.2f   L/R correlation after 20 ms: %+.2f\n", echoDensity (s.l, 0.05, fs),
                             echoDensity (s.l, 0.2, fs), correlation (s, (size_t) (0.02 * fs)));
                {
                    const auto t = thirdOctaves (s.l, fs);
                    std::printf ("  spectrum re 1 kHz:");
                    for (size_t k = 0; k < t.size(); k += 2) std::printf (" %.0f:%+.1f", 1000.0 * std::pow (2.0, ((int) k - 12) / 3.0), t[k]);
                    std::printf ("\n");
                }
                const std::string tag = std::string (sdsp::plateMaterial (mat).name) + "_" + qName[q];
                Stereo irOut = s;
                double pk = 1e-12;
                for (size_t i = 0; i < irOut.l.size(); ++i) pk = std::max ({ pk, std::abs (irOut.l[i]), std::abs (irOut.r[i]) });
                for (auto* v : { &irOut.l, &irOut.r }) for (auto& x : *v) x *= 0.5 / pk; // -6 dBFS peak
                writeWav (out + "/ir_" + tag + ".wav", irOut, fs);
                if (q == 1 || mat == 0)
                {
                    p.reset();
                    writeWav (out + "/vocal_" + tag + ".wav", mix (voc, render (p, voc), 0.3), fs);
                    p.reset();
                    writeWav (out + "/snare_" + tag + ".wav", mix (sn, render (p, sn), 0.35), fs);
                }
            }

        std::printf ("\n== Pickup positions (STEEL HQ, snare, 35 %% wet) ==\n");
        struct Variant { const char* name; Pos d, l, r; };
        const Variant variants[] = { { "default", { 0.37, 0.43 }, { 0.71, 0.29 }, { 0.83, 0.68 } },
                                     { "edge", { 0.37, 0.43 }, { 0.04, 0.06 }, { 0.96, 0.94 } },
                                     { "centre", { 0.37, 0.43 }, { 0.5, 0.48 }, { 0.53, 0.52 } },
                                     { "close", { 0.37, 0.43 }, { 0.40, 0.46 }, { 0.34, 0.40 } } };
        Stereo base;
        for (const auto& v : variants)
        {
            PlateReverb p;
            p.prepare (fs, PlateReverb::hq, 0);
            calibrate (p, fs, PlateReverb::hq, false);
            const double mg = p.modalGain, fg = p.fdnGain;
            p.setPositions (v.d, v.l, v.r);
            p.modalGain = mg; p.fdnGain = fg;
            p.reset();
            const auto s = render (p, ir);
            if (base.l.empty()) base = s;
            std::printf ("%-8s colour vs default (onset, 1/12 oct RMS) L %.1f dB R %.1f dB, ", v.name, colourDistance (s.l, base.l, fs), colourDistance (s.r, base.r, fs));
            std::printf ("active modes %4d, IR energy %+.1f dB, low/high balance (250 Hz vs 2 kHz) %+.1f dB, L/R corr %+.2f\n", p.activeModes(),
                         10 * std::log10 (energy (s)), 10 * std::log10 (bandEnergy (s.l, 250, fs) / bandEnergy (s.l, 2000, fs)), correlation (s, (size_t) (0.02 * fs)));
            p.reset();
            writeWav (out + "/pickups_" + v.name + ".wav", mix (sn, render (p, sn), 0.35), fs);
        }
    }

    std::printf ("\n== CPU per instance (stereo out, block 256, vocal + snare, DECAY 2.2 s) ==\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int q = 0; q < 2; ++q)
            std::printf ("%6.0f Hz %-3s: %.2f %% of one core (pickups moving every block: %.2f %%)\n", rate, qName[q], cpuPercent (rate, q, false), cpuPercent (rate, q, true));
    return 0;
}
