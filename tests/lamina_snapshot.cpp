// LAMINA PL-1 dev tool (runs the real AudioProcessor):
//   lamina_snapshot <outDir> --measure   decay per octave, density, nulls, drive aliasing, UNMASK, CPU, sleep
//   lamina_snapshot <outDir> --audit     release-gate checks (pass/fail)
//   lamina_snapshot <outDir> --presets   wet level, T60 and UNMASK cut of every factory program
//   lamina_snapshot <outDir> --wav       vocal phrase + snare loop, dry vs every program (A/B WAVs)
#include <juce_audio_processors/juce_audio_processors.h>
#include "../plugins/Lamina/Source/PluginProcessor.h"
#include "../plugins/Lamina/Source/PluginEditor.h"
#include "lamina_signals.h"
#include <chrono>
#include <complex>

using namespace lam;

namespace
{
double sr = 48000.0;

void set (LaminaProcessor& p, const char* id, float value)
{
    if (auto* prm = p.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

std::unique_ptr<LaminaProcessor> makeProc (double rate, int block, std::function<void (LaminaProcessor&)> setup = {}, bool sidechain = false)
{
    auto p = std::make_unique<LaminaProcessor>();
    if (sidechain)
    {
        auto layout = p->getBusesLayout();
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        p->setBusesLayout (layout);
    }
    if (setup) setup (*p);
    p->setRateAndBufferSizeDetails (rate, block);
    p->prepareToPlay (rate, block);
    return p;
}

/** Runs a stereo signal (and an optional key) through the processor, block by block, float path. */
Stereo run (LaminaProcessor& p, const std::vector<double>& l, const std::vector<double>& r, int block = 256,
            const std::vector<double>* key = nullptr, std::function<void (LaminaProcessor&, size_t)> onBlock = {})
{
    const int chans = key != nullptr ? 4 : 2;
    juce::AudioBuffer<float> buf (chans, block);
    juce::MidiBuffer midi;
    Stereo out { std::vector<double> (l.size()), std::vector<double> (l.size()) };
    for (size_t pos = 0; pos < l.size(); pos += (size_t) block)
    {
        const int n = (int) std::min<size_t> ((size_t) block, l.size() - pos);
        if (onBlock) onBlock (p, pos);
        juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), chans, 0, n);
        for (int i = 0; i < n; ++i)
        {
            view.setSample (0, i, (float) l[pos + (size_t) i]);
            view.setSample (1, i, (float) r[pos + (size_t) i]);
            if (key != nullptr) { view.setSample (2, i, (float) (*key)[pos + (size_t) i]); view.setSample (3, i, (float) (*key)[pos + (size_t) i]); }
        }
        p.processBlock (view, midi);
        for (int i = 0; i < n; ++i) { out.l[pos + (size_t) i] = view.getSample (0, i); out.r[pos + (size_t) i] = view.getSample (1, i); }
    }
    return out;
}

Stereo runMono (LaminaProcessor& p, const std::vector<double>& x, int block = 256) { return run (p, x, x, block); }

void wetOnly (LaminaProcessor& q)
{
    set (q, params::mix, 100.0f);
    set (q, params::unmask, 0.0f);
    set (q, params::drive, 0.0f);
    set (q, params::lowCut, 40.0f);
    set (q, params::highCut, 20000.0f);
    set (q, params::preDelay, 0.0f);
    set (q, params::bass, 0.0f);
    set (q, params::treble, 0.0f);
}

/** Largest non-harmonic component (dB re the fundamental) of a steady sine, Blackman-Harris window, scan 20 Hz-20 kHz. */
double aliasFloor (const std::vector<double>& x, size_t from, double f0, double rate)
{
    const size_t N = 65536;
    std::vector<double> w (N);
    for (size_t i = 0; i < N; ++i)
    {
        const double t = 2 * pi * (double) i / (double) (N - 1);
        w[i] = (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t)) * x[from + i];
    }
    auto mag = [&] (double f) {
        const double c = std::cos (2 * pi * f / rate), s = std::sin (2 * pi * f / rate);
        double re = 1, im = 0, ar = 0, ai = 0;
        for (size_t i = 0; i < N; ++i) { ar += w[i] * re; ai += w[i] * im; const double nr = re * c - im * s; im = re * s + im * c; re = nr; }
        return std::sqrt (ar * ar + ai * ai);
    };
    const double ref = mag (f0);
    double worst = -300;
    const double bin = rate / N;
    for (double f = 20; f < 20000; f += bin * 2)
    {
        bool harmonic = false;
        for (int h = 1; h * f0 < rate / 2; ++h) if (std::abs (f - h * f0) < 6 * bin) harmonic = true;
        if (harmonic) continue;
        worst = std::max (worst, 20 * std::log10 (mag (f) / ref + 1e-30));
    }
    return worst;
}

double cpuPercent (double rate, int quality, bool silent, bool sidechain, int block = 256, std::function<void (LaminaProcessor&)> extra = {})
{
    auto p = makeProc (rate, block, [quality, extra] (LaminaProcessor& q) { set (q, params::quality, (float) quality); if (extra) extra (q); }, sidechain);
    const auto voc = vocalPhrase (rate, 6.0), sn = snareLoop (rate, 6.0);
    const int chans = sidechain ? 4 : 2;
    juce::AudioBuffer<float> buf (chans, block);
    juce::MidiBuffer midi;
    const double seconds = 20.0;
    const int blocks = (int) (rate * seconds / block);
    double total = 0;
    for (int b = 0; b < blocks; ++b)
    {
        const size_t off = ((size_t) b * (size_t) block) % (voc.size() - (size_t) block);
        for (int i = 0; i < block; ++i)
        {
            const float x = silent ? 0.0f : (float) (voc[off + (size_t) i] + sn[off + (size_t) i]);
            for (int c = 0; c < chans; ++c) buf.setSample (c, i, x);
        }
        const auto t0 = std::chrono::high_resolution_clock::now();
        p->processBlock (buf, midi);
        total += std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
    }
    return 100.0 * total / seconds;
}

void measure()
{
    std::printf ("== Latency and nulls (48 kHz) ==\n");
    {
        Rng rng;
        std::vector<double> l ((size_t) sr * 2), r (l.size());
        for (size_t i = 0; i < l.size(); ++i) { l[i] = 0.3 * rng.next(); r[i] = 0.3 * rng.next(); }
        auto nullDb = [&] (std::function<void (LaminaProcessor&)> setup) {
            auto p = makeProc (sr, 256, setup);
            const auto o = run (*p, l, r);
            double e = 0, ref = 0;
            for (size_t i = (size_t) sr; i < l.size(); ++i) { e += (o.l[i] - (float) l[i]) * (o.l[i] - (float) l[i]) + (o.r[i] - (float) r[i]) * (o.r[i] - (float) r[i]); ref += l[i] * l[i] + r[i] * r[i]; }
            return 10 * std::log10 (e / ref + 1e-40);
        };
        auto p = makeProc (sr, 256);
        std::printf ("reported latency %d samples\n", p->getLatencySamples());
        std::printf ("bypass null:  %.1f dB\n", nullDb ([] (LaminaProcessor& q) { set (q, params::bypass, 1.0f); }));
        std::printf ("MIX 0 null:   %.1f dB\n", nullDb ([] (LaminaProcessor& q) { set (q, params::mix, 0.0f); }));
    }

    std::printf ("\n== Decay per octave (wet only, impulse, STEEL HQ) ==\n");
    for (float decay : { 0.4f, 1.0f, 2.2f, 6.0f })
    {
        auto p = makeProc (sr, 256, [decay] (LaminaProcessor& q) { wetOnly (q); set (q, params::decay, decay); });
        auto x = impulse (sr, decay * 2.5 + 1.0);
        x[0] = 0; x[1000] = 1.0;
        const auto o = runMono (*p, x);
        std::printf ("DECAY %.1f s  T60 125: %.2f  250: %.2f  500: %.2f  1k: %.2f  2k: %.2f  4k: %.2f  8k: %.2f   density 50 ms %.2f, L/R corr %+.2f\n", decay,
                     t60Band (o.l, 125, sr), t60Band (o.l, 250, sr), t60Band (o.l, 500, sr), t60Band (o.l, 1000, sr), t60Band (o.l, 2000, sr),
                     t60Band (o.l, 4000, sr), t60Band (o.l, 8000, sr), echoDensity (o.l, 0.05 + 1000 / sr, sr), correlation (o, 1000 + (size_t) (0.02 * sr)));
    }

    std::printf ("\n== Material and quality (wet IR energy re STEEL HQ, T60 at 1 kHz, onset of the wet signal) ==\n");
    {
        double ref = 0;
        for (int mat : { 0, 1, 2 })
            for (int q : { 1, 0 })
            {
                auto p = makeProc (sr, 256, [mat, q] (LaminaProcessor& pr) { wetOnly (pr); set (pr, params::material, (float) mat); set (pr, params::quality, (float) q); });
                auto x = impulse (sr, 6.0);
                x[0] = 0; x[1000] = 1.0;
                const auto o = runMono (*p, x);
                const double e = energy (o);
                if (ref == 0) ref = e;
                size_t on = 0;
                double pk = 0;
                for (double v : o.l) pk = std::max (pk, std::abs (v));
                for (size_t i = 0; i < o.l.size(); ++i) if (std::abs (o.l[i]) > 0.01 * pk) { on = i; break; }
                std::printf ("%-5s %-3s energy %+.2f dB, T60 1k %.2f s, onset %.2f ms\n", params::materialNames[mat].toUpperCase().toRawUTF8(),
                             params::qualityNames[q].toUpperCase().toRawUTF8(), 10 * std::log10 (e / ref), t60Band (o.l, 1000, sr), (double) ((int) on - 1000) / sr * 1000.0);
            }
    }

    std::printf ("\n== DRIVE aliasing (steady sine into the send, wet only, DECAY 0.4 s; the plate is linear, so every\n   non-harmonic component comes from the driver stage) ==\n");
    for (float drv : { 20.0f, 100.0f })
        for (double f0 : { 8000.0, 12000.0, 17000.0 })
        {
            auto p = makeProc (sr, 256, [drv] (LaminaProcessor& q) { wetOnly (q); set (q, params::drive, drv); set (q, params::decay, 0.4f); set (q, params::send, 6.0f); });
            std::vector<double> x ((size_t) (sr * 3.5));
            for (size_t i = 0; i < x.size(); ++i) x[i] = 0.9 * std::sin (2 * pi * f0 * i / sr);
            const auto o = runMono (*p, x);
            std::printf ("DRIVE %3.0f %%, %5.0f Hz sine at -1 dBFS +6 dB send: worst non-harmonic %.1f dB\n", drv, f0, aliasFloor (o.l, (size_t) (sr * 2.0), f0, sr));
        }

    std::printf ("\n== Pickups (STEEL HQ, wet IR): onset colour vs default, 1/12-octave RMS difference ==\n");
    {
        struct V { const char* name; float d[2], l[2], r[2]; };
        const V vs[] = { { "default", { 0.37f, 0.43f }, { 0.71f, 0.29f }, { 0.83f, 0.68f } },
                         { "edge", { 0.37f, 0.43f }, { 0.05f, 0.08f }, { 0.95f, 0.92f } },
                         { "centre", { 0.37f, 0.43f }, { 0.50f, 0.48f }, { 0.53f, 0.52f } },
                         { "near driver", { 0.37f, 0.43f }, { 0.40f, 0.46f }, { 0.34f, 0.40f } } };
        Stereo base;
        for (const auto& v : vs)
        {
            auto p = makeProc (sr, 256, [v] (LaminaProcessor& q) {
                wetOnly (q);
                set (q, params::driverX, v.d[0]); set (q, params::driverY, v.d[1]);
                set (q, params::pickLX, v.l[0]); set (q, params::pickLY, v.l[1]);
                set (q, params::pickRX, v.r[0]); set (q, params::pickRY, v.r[1]);
            });
            auto x = impulse (sr, 3.0);
            const auto o = runMono (*p, x);
            if (base.l.empty()) base = o;
            std::printf ("%-12s L %.1f dB  R %.1f dB   energy %+.2f dB   L/R corr %+.2f\n", v.name, colourDistance (o.l, base.l, sr), colourDistance (o.r, base.r, sr),
                         10 * std::log10 (energy (o) / energy (base)), correlation (o, (size_t) (0.02 * sr)));
        }
    }

    std::printf ("\n== UNMASK (vocal phrase, wet only): wet level while the voice sings vs between phrases, re UNMASK 0 ==\n");
    {
        const auto voc = vocalPhrase (sr, 6.0);
        // voice-active mask from the dry envelope
        std::vector<char> active (voc.size(), 0);
        double env = 0;
        for (size_t i = 0; i < voc.size(); ++i) { env = std::max (std::abs (voc[i]), env * 0.9995); active[i] = env > 0.02; }
        auto levels = [&] (float amount, bool ext) {
            auto p = makeProc (sr, 256, [amount, ext] (LaminaProcessor& q) { wetOnly (q); set (q, params::unmask, amount); set (q, params::extSc, ext ? 1.0f : 0.0f); }, ext);
            std::vector<double> silence (voc.size(), 0.0);
            // external key: the voice comes in on the sidechain, a steady pad (the same voice) feeds the plate
            const auto o = ext ? run (*p, voc, voc, 256, &voc) : runMono (*p, voc);
            double a = 0, b = 0; size_t na = 0, nb = 0;
            for (size_t i = (size_t) (0.1 * sr); i < voc.size(); ++i)
            {
                const double e = 0.5 * (o.l[i] * o.l[i] + o.r[i] * o.r[i]);
                if (active[i]) { a += e; ++na; } else { b += e; ++nb; }
            }
            return std::make_pair (10 * std::log10 (a / std::max<size_t> (na, 1) + 1e-30), 10 * std::log10 (b / std::max<size_t> (nb, 1) + 1e-30));
        };
        const auto off = levels (0.0f, false);
        for (float amount : { 40.0f, 100.0f })
        {
            const auto on = levels (amount, false);
            std::printf ("UNMASK %3.0f %%: while singing %+.1f dB, between phrases %+.1f dB\n", amount, on.first - off.first, on.second - off.second);
        }
        const auto ext = levels (100.0f, true);
        std::printf ("UNMASK 100 %% from the external sidechain (same voice as key): while singing %+.1f dB, between %+.1f dB\n", ext.first - off.first, ext.second - off.second);
    }

    std::printf ("\n== THROW ==\n");
    {
        const auto voc = vocalPhrase (sr, 4.0);
        auto wetEnergy = [&] (int mode, bool pressed) {
            auto p = makeProc (sr, 256, [mode, pressed] (LaminaProcessor& q) { wetOnly (q); set (q, params::throwMode, (float) mode); set (q, params::throwOn, pressed ? 1.0f : 0.0f); });
            return energy (runMono (*p, voc));
        };
        const double ref = wetEnergy (1, false);
        std::printf ("THROW ONLY  released: %s, pressed: %+.1f dB\n", wetEnergy (0, false) < 1e-12 ? "silent" : "NOT SILENT", 10 * std::log10 (wetEnergy (0, true) / ref));
        std::printf ("SEND+THROW  pressed: %+.1f dB re released\n", 10 * std::log10 (wetEnergy (1, true) / ref));
    }

    std::printf ("\n== CPU per instance (stereo, block 256, vocal + snare) ==\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int q : { 0, 1 })
            std::printf ("%6.0f Hz %-3s: %.2f %% of one core, with sidechain %.2f %%, silence (plate asleep) %.2f %%\n", rate, q ? "HQ" : "ECO", cpuPercent (rate, q, false, false),
                         cpuPercent (rate, q, false, true), cpuPercent (rate, q, true, false));
}

int audit()
{
    int fails = 0;
    auto check = [&] (const char* name, bool ok, const juce::String& info) {
        std::printf ("[%s] %-48s %s\n", ok ? "PASS" : "FAIL", name, info.toRawUTF8());
        if (! ok) ++fails;
    };
    Rng rng;
    std::vector<double> noise ((size_t) sr * 3);
    for (auto& v : noise) v = 0.25 * rng.next();

    {
        auto p = makeProc (sr, 256);
        check ("latency 0", p->getLatencySamples() == 0, juce::String (p->getLatencySamples()));
    }
    {
        auto a = makeProc (sr, 512);
        auto b = makeProc (sr, 512);
        const auto oa = runMono (*a, noise, 512);
        const auto ob = runMono (*b, noise, 37);
        double d = 0;
        for (size_t i = 0; i < oa.l.size(); ++i) d = std::max (d, std::abs (oa.l[i] - ob.l[i]));
        check ("block size independent (512 vs 37)", d < 1e-6, "max diff " + juce::String (d, 9));
    }
    for (double rate : { 44100.0, 88200.0, 96000.0, 192000.0 })
    {
        auto p = makeProc (rate, 256, [] (LaminaProcessor& q) { wetOnly (q); });
        auto x = impulse (rate, 4.0);
        const auto o = runMono (*p, x);
        const double t = t60Band (o.l, 1000, rate);
        check (("T60 at 1 kHz independent of rate (" + juce::String (rate / 1000.0, 1) + " kHz)").toRawUTF8(), std::abs (t - 2.2) < 0.25, juce::String (t, 2) + " s");
    }
    {
        auto p = makeProc (sr, 256, [] (LaminaProcessor& q) { set (q, params::bypass, 1.0f); });
        const auto o = runMono (*p, noise);
        double d = 0;
        for (size_t i = 0; i < o.l.size(); ++i) d = std::max (d, std::abs (o.l[i] - (float) noise[i]));
        check ("bypass is the dry input, bit for bit (float path)", d == 0.0, juce::String (d, 12));
    }
    {
        // automation of every continuous parameter at once, plus material / quality flips
        auto p = makeProc (sr, 128);
        double pk = 0;
        bool finite = true;
        const auto o = run (*p, noise, noise, 128, nullptr, [&] (LaminaProcessor& q, size_t pos) {
            const double t = pos / sr;
            set (q, params::decay, (float) (0.4 + 5.6 * (0.5 + 0.5 * std::sin (t * 3.0))));
            set (q, params::pickLX, (float) (0.5 + 0.45 * std::sin (t * 5.0)));
            set (q, params::pickRY, (float) (0.5 + 0.45 * std::cos (t * 4.0)));
            set (q, params::driverX, (float) (0.5 + 0.4 * std::sin (t * 2.0)));
            set (q, params::preDelay, (float) (125 + 120 * std::sin (t * 7.0)));
            set (q, params::drive, (float) (50 + 50 * std::sin (t * 9.0)));
            set (q, params::material, (float) ((int) (t * 2.0) % 3));
            set (q, params::quality, (float) ((int) (t * 3.0) % 2));
            set (q, params::throwOn, std::fmod (t, 0.5) < 0.25 ? 1.0f : 0.0f);
        });
        for (size_t i = 0; i < o.l.size(); ++i) { pk = std::max (pk, std::abs (o.l[i])); finite &= std::isfinite (o.l[i]); }
        check ("automation storm stays finite and bounded", finite && pk < 4.0, "peak " + juce::String (pk, 3));
    }
    {
        // switching factory programs while audio plays (vocal + snare, quiet passages included): no burst may come out.
        // Reference = the loudest steady program on the same material; a switch may not exceed it by more than 3 dB.
        const auto voc = vocalPhrase (sr, 8.0), sn = snareLoop (sr, 8.0);
        std::vector<double> x (voc.size());
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.5 * voc[i] + 0.3 * sn[i] * (std::fmod (i / sr, 2.0) < 1.0 ? 1.0 : 0.02);
        double steady = 0;
        for (int i = 0; i < presets::count; ++i)
        {
            auto q = makeProc (sr, 256, [i] (LaminaProcessor& r) { r.loadFactoryProgram (i); });
            const auto o = runMono (*q, x);
            for (size_t k = 0; k < o.l.size(); ++k) steady = std::max ({ steady, std::abs (o.l[k]), std::abs (o.r[k]) });
        }
        double worst = 0;
        bool finite = true;
        for (int block : { 64, 256, 1024 })
            for (double every : { 0.05, 0.13, 0.31 })
            {
                auto p = makeProc (sr, block);
                juce::Random rnd (block * 1000 + (int) (every * 100));
                double nextSwitch = 0.0;
                const auto o = run (*p, x, x, block, nullptr, [&] (LaminaProcessor& q, size_t pos) {
                    if (pos / sr >= nextSwitch) { q.loadFactoryProgram (rnd.nextInt (presets::count)); nextSwitch += every; }
                });
                for (size_t k = 0; k < o.l.size(); ++k)
                {
                    worst = std::max ({ worst, std::abs (o.l[k]), std::abs (o.r[k]) });
                    finite &= std::isfinite (o.l[k]) && std::isfinite (o.r[k]);
                }
            }
        check ("program changes while playing: no burst", finite && worst < steady * 1.4125,
               "peak " + juce::String (20 * std::log10 (worst + 1e-30), 1) + " dBFS, loudest steady program " + juce::String (20 * std::log10 (steady), 1) + " dBFS");
    }
    {
        // DRIVE turned fast on a quiet, slow signal (tiny steps between samples: the ADAA quotient is most sensitive)
        auto p = makeProc (sr, 128, [] (LaminaProcessor& q) { set (q, params::mix, 100.0f); });
        std::vector<double> lo (sr * 3);
        for (size_t i = 0; i < lo.size(); ++i) lo[i] = 0.01 * std::sin (2 * juce::MathConstants<double>::pi * 40.0 * i / sr);
        double pk = 0;
        const auto o = run (*p, lo, lo, 128, nullptr, [&] (LaminaProcessor& q, size_t pos) {
            set (q, params::drive, (float) (50 + 50 * std::sin (pos / sr * 11.0)));
        });
        for (size_t k = 0; k < o.l.size(); ++k) pk = std::max (pk, std::abs (o.l[k]));
        check ("DRIVE automation on a quiet signal stays quiet", pk < 0.05, "peak " + juce::String (20 * std::log10 (pk + 1e-30), 1) + " dBFS");
    }
    {
        auto p = makeProc (sr, 256);
        std::vector<double> bad (4096, 0.0);
        bad[100] = std::numeric_limits<double>::quiet_NaN();
        bad[200] = std::numeric_limits<double>::infinity();
        runMono (*p, bad);
        const auto o = runMono (*p, noise);
        bool finite = true;
        for (double v : o.l) finite &= std::isfinite (v);
        check ("NaN / inf input does not poison the state", finite, "");
    }
    {
        auto a = makeProc (sr, 256, [] (LaminaProcessor& q) { q.loadFactoryProgram (7); set (q, params::pickLX, 0.2f); });
        juce::MemoryBlock mb;
        a->getStateInformation (mb);
        auto b = makeProc (sr, 256);
        b->setStateInformation (mb.getData(), (int) mb.getSize());
        bool same = true;
        for (auto* ap : a->getParameters())
            if (auto* pa = dynamic_cast<juce::RangedAudioParameter*> (ap))
                same &= std::abs (pa->getValue() - b->apvts.getParameter (pa->getParameterID())->getValue()) < 1e-6f;
        check ("state round trip", same && b->getCurrentProgram() == 7, b->getProgramName (b->getCurrentProgram()));
    }
    {
        auto p = makeProc (sr, 256);
        std::vector<double> sil ((size_t) sr * 2, 0.0);
        const auto o = runMono (*p, sil);
        double pk = 0;
        for (double v : o.l) pk = std::max (pk, std::abs (v));
        check ("silence in = silence out, plate asleep", pk == 0.0 && p->plateSleeping(), "peak " + juce::String (pk));
    }
    {
        auto p = makeProc (sr, 256, [] (LaminaProcessor& q) { wetOnly (q); set (q, params::decay, 6.0f); });
        const double tail = p->getTailLengthSeconds();
        check ("tail length covers DECAY 6 s", tail >= 6.0, juce::String (tail, 2) + " s");
    }
    std::printf ("\n%s (%d failed)\n", fails == 0 ? "AUDIT PASSED" : "AUDIT FAILED", fails);
    return fails;
}

void presetsReport()
{
    std::printf ("== Factory programs (vocal + snare loop, 48 kHz) ==\n");
    const auto voc = vocalPhrase (sr, 6.0), sn = snareLoop (sr, 6.0);
    std::vector<double> x (voc.size());
    for (size_t i = 0; i < x.size(); ++i) x[i] = voc[i] + 0.5 * sn[i];
    double dryE = 0;
    for (double v : x) dryE += v * v;
    for (int i = 0; i < presets::count; ++i)
    {
        auto p = makeProc (sr, 256, [i] (LaminaProcessor& q) { q.loadFactoryProgram (i); });
        const auto o = runMono (*p, x);
        p->meters.unmaskDb.store (0.0f);
        double e = 0;
        for (size_t k = 0; k < x.size(); ++k) e += 0.5 * (o.l[k] * o.l[k] + o.r[k] * o.r[k]);
        auto w = makeProc (sr, 256, [i] (LaminaProcessor& q) { q.loadFactoryProgram (i); set (q, params::mix, 100.0f); set (q, params::unmask, 0.0f); });
        auto imp = impulse (sr, 6.0);
        const auto ir = runMono (*w, imp);
        std::printf ("%2d %-18s output %+5.1f dB re dry, T60 1k %.2f s, active modes %d\n", i, presets::factory[i].name, 10 * std::log10 (e / dryE),
                     t60Band (ir.l, 1000, sr), p->activeModes());
    }
}

void wavs (const std::string& out)
{
    if (std::system (("mkdir -p '" + out + "'").c_str()) != 0) return;
    const auto voc = vocalPhrase (sr, 6.0), sn = snareLoop (sr, 6.0);
    writeWav (out + "/00_dry_vocal.wav", { voc, voc }, sr);
    writeWav (out + "/00_dry_snare.wav", { sn, sn }, sr);
    for (int i = 0; i < presets::count; ++i)
    {
        auto p = makeProc (sr, 256, [i] (LaminaProcessor& q) { q.loadFactoryProgram (i); });
        auto name = juce::String (presets::factory[i].name).replace (" ", "_").replace ("&", "and").replace (".", "_");
        const bool drums = i >= 5 && i <= 8;
        const auto& src = drums ? sn : voc;
        // AD-LIB THROW only sends while THROW is held: press it twice, like on the last word of a line
        const bool throwDemo = juce::String (presets::factory[i].name) == "AD-LIB THROW";
        auto onBlock = [throwDemo] (LaminaProcessor& q, size_t pos) {
            if (! throwDemo) return;
            const double t = (double) pos / sr;
            set (q, params::throwOn, (t > 1.4 && t < 2.0) || (t > 4.2 && t < 4.8) ? 1.0f : 0.0f);
        };
        writeWav (out + "/" + juce::String (i).paddedLeft ('0', 2).toStdString() + "_" + name.toStdString() + ".wav", run (*p, src, src, 256, nullptr, onBlock), sr);
    }
}
void cpuParts()
{
    std::printf ("CPU breakdown at 48 kHz (stereo, block 256, vocal + snare)\n");
    for (int q : { 0, 1 })
    {
        const char* qn = q ? "HQ " : "ECO";
        std::printf ("%s default          %.2f %%\n", qn, cpuPercent (48000, q, false, false));
        std::printf ("%s UNMASK 0         %.2f %%\n", qn, cpuPercent (48000, q, false, false, 256, [] (LaminaProcessor& p) { set (p, params::unmask, 0.0f); }));
        std::printf ("%s DRIVE 0          %.2f %%\n", qn, cpuPercent (48000, q, false, false, 256, [] (LaminaProcessor& p) { set (p, params::drive, 0.0f); }));
        std::printf ("%s UNMASK 0 DRIVE 0 %.2f %%\n", qn, cpuPercent (48000, q, false, false, 256, [] (LaminaProcessor& p) { set (p, params::drive, 0.0f); set (p, params::unmask, 0.0f); }));
        std::printf ("%s silence          %.2f %%\n", qn, cpuPercent (48000, q, true, false));
    }
}
void writePng (const juce::Image& img, const juce::File& f)
{
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("%s\n", f.getFullPathName().toRawUTF8());
}

/** UI shots after running audio through the real processor: lamina_<shot>.png at 1x and 2x, plus splash frames. */
int uiShots (const std::string& outPath, bool splashOnly)
{
    const juce::File outDir (juce::File::getCurrentWorkingDirectory().getChildFile (outPath));
    outDir.createDirectory();
    const int block = 800; // one block per 60 Hz frame at 48 kHz
    if (splashOnly)
    {
        auto p = makeProc (sr, block);
        p->splashPending = true;
        std::unique_ptr<LaminaEditor> ed (static_cast<LaminaEditor*> (p->createEditor()));
        ed->prepareForSnapshot (1.0f);
        juce::MidiBuffer midi;
        const int frames = (int) (studio::timeline::end * 60.0f) + 6;
        for (int b = 0, frame = 0; b < frames; ++b)
        {
            juce::AudioBuffer<float> buf (2, block);
            buf.clear();
            p->processBlock (buf, midi);
            ed->advanceForTest (1.0f / 60.0f);
            if (b % 6 == 0) writePng (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), outDir.getChildFile (juce::String::formatted ("splash_%03d.png", frame++)));
        }
        return 0;
    }
    const auto voc = vocalPhrase (sr, 6.0), sn = snareLoop (sr, 6.0);
    struct Shot { const char* name; int program; int material; bool sand; bool off; float seconds; };
    const Shot shots[] = { { "steel", 1, 0, false, false, 2.3f }, { "gold", 9, 1, false, false, 2.0f }, { "sand", 11, 0, true, false, 6.0f },
                           { "off", 0, 0, false, true, 1.0f } };
    for (auto& s : shots)
    {
        auto p = makeProc (sr, block);
        p->splashPending = false;
        p->loadFactoryProgram (s.program);
        set (*p, params::material, (float) s.material);
        set (*p, params::bypass, s.off ? 1.0f : 0.0f);
        std::unique_ptr<LaminaEditor> ed (static_cast<LaminaEditor*> (p->createEditor()));
        for (float ps : { 1.0f, 2.0f })
        {
            if ((s.off || s.sand) && ps > 1.0f) continue;
            const auto t0 = std::chrono::high_resolution_clock::now();
            ed->prepareForSnapshot (ps);
            const double ms = std::chrono::duration<double, std::milli> (std::chrono::high_resolution_clock::now() - t0).count();
            ed->setSandForTest (s.sand);
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            double frameMs = 0.0;
            int frames = 0;
            const int n = (int) (s.seconds * 60.0f);
            for (int b = 0; b < n; ++b)
            {
                for (int i = 0; i < block; ++i)
                {
                    const size_t k = ((size_t) b * block + (size_t) i) % voc.size();
                    const float v = (float) (s.program >= 5 && s.program <= 8 ? sn[k] : voc[k] + 0.6 * sn[k]);
                    buf.setSample (0, i, v);
                    buf.setSample (1, i, v);
                }
                p->processBlock (buf, midi);
                const auto f0 = std::chrono::high_resolution_clock::now();
                ed->advanceForTest (1.0f / 60.0f);
                frameMs += std::chrono::duration<double, std::milli> (std::chrono::high_resolution_clock::now() - f0).count();
                ++frames;
            }
            writePng (ed->createComponentSnapshot (ed->getLocalBounds(), true, ps), outDir.getChildFile (juce::String ("lamina_") + s.name + (ps > 1.0f ? "_2x" : "") + ".png"));
            std::printf ("  static render at %.0fx: %.0f ms, UI tick + plate render %.2f ms per frame\n", ps, ms, frameMs / std::max (1, frames));
        }
    }
    return 0;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const std::string out = argc > 1 ? argv[1] : ".";
    const std::string mode = argc > 2 ? argv[2] : "--measure";
    if (mode == "--measure") measure();
    else if (mode == "--audit") return audit();
    else if (mode == "--presets") presetsReport();
    else if (mode == "--wav") wavs (out);
    else if (mode == "--cpu") cpuParts();
    else if (mode == "--ui") return uiShots (out, false);
    else if (mode == "--splash") return uiShots (out, true);
    return 0;
}
