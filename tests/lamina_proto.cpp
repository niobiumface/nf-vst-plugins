// LAMINA PL-1 phase-1 prototype: plate model only (shared/dsp/Plate.h), no JUCE.
//   lamina_proto <outDir>            -> calibration, measurements, CPU, listening WAVs
//   lamina_proto <outDir> --cpu      -> CPU only
// Listening files: IRs per material / quality, snare + vocal phrase dry and wet, pickup positions compared.
#include "../shared/dsp/Plate.h"
#include "lamina_signals.h"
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
using namespace lam;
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
    if (print)
    {
        // energy shares after the band match: modal = g^2 Em_raw, high band = (fdn g)^2 Ef_raw
        p.modalGain = 1.0; p.fdnGain = 0.0; p.reset();
        const double emRaw = energy (render (p, ir));
        p.modalGain = 0.0; p.fdnGain = 1.0; p.reset();
        const double efRaw = energy (render (p, ir));
        p.modalGain = g; p.fdnGain = fdn * g; p.reset();
        std::printf ("  calibration: modalGain %.6g, fdnGain %.6g, fdnShare %.4f, modal energy analytic/measured %.3f\n", g, fdn * g,
                     (fdn * fdn * efRaw) / emRaw, p.modalRawEnergy() / emRaw);
    }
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

    std::printf ("\n== Runtime calibration (PlateReverb::calibrate, analytic modal energy + rendered high band): IR energy, should be 0 dB ==\n");
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        std::printf ("%6.0f Hz:", rate);
        for (int mat = 0; mat < 3; ++mat)
            for (int q = 0; q < 2; ++q)
            {
                PlateReverb p;
                p.prepare (rate, q, mat);
                p.calibrate (PlateReverb::defaultFdnShare (mat, q));
                p.reset();
                std::printf ("  %s %s %+.2f dB", sdsp::plateMaterial (mat).name, qName[q], 10 * std::log10 (energy (render (p, impulse (rate, 5.0)))));
            }
        std::printf ("\n");
    }

    std::printf ("\n== CPU per instance (stereo out, block 256, vocal + snare, DECAY 2.2 s) ==\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int q = 0; q < 2; ++q)
            std::printf ("%6.0f Hz %-3s: %.2f %% of one core (pickups moving every block: %.2f %%)\n", rate, qName[q], cpuPercent (rate, q, false), cpuPercent (rate, q, true));
    return 0;
}
