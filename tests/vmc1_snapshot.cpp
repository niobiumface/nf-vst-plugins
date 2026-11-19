// VMC-1 dev tool: renders the photoreal editor to PNG and measures the real processor.
// Usage: vmc1_snapshot <outDir>             -> vmc1_<shot>.png at 1x and 2x physical scale (after a drum loop)
//        vmc1_snapshot <outDir> --measure   -> static curve, THD, aliasing, thump and CPU (printed)
//        vmc1_snapshot <outDir> --wav       -> ab_dry.wav / ab_wet.wav (drum + bass loop, default settings, input 7)
//        vmc1_snapshot <outDir> --splash    -> splash_NNN.png (20 fps)
#include "../plugins/VMC1/Source/PluginProcessor.h"
#include "../plugins/VMC1/Source/PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <chrono>

namespace
{
double sr = 48000.0;
constexpr int block = 800; // 1/60 s at 48 kHz

void writePng (const juce::Image& img, const juce::File& f)
{
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("%s\n", f.getFullPathName().toRawUTF8());
}

struct Loop
{
    juce::Random rng { 7 };
    double t = 0.0;
    float next()
    {
        const double beat = 0.5, tb = std::fmod (t, beat), te = std::fmod (t, beat * 0.5);
        const int beatIdx = (int) (std::fmod (t, beat * 4.0) / beat);
        t += 1.0 / sr;
        const float kick  = 0.55f * (float) std::exp (-tb * 16.0) * (float) std::sin (6.283185307 * (48.0 + 110.0 * std::exp (-tb * 35.0)) * tb);
        const float snare = (beatIdx == 1 || beatIdx == 3) ? 0.3f * (float) std::exp (-tb * 22.0) * (rng.nextFloat() * 2.0f - 1.0f) : 0.0f;
        const float hat   = 0.06f * (float) std::exp (-te * 60.0) * (rng.nextFloat() * 2.0f - 1.0f);
        const double f = beatIdx == 2 ? 49.0 : 55.0;
        const float bass  = 0.18f * (float) (2.0 * std::fmod (t * f, 1.0) - 1.0) * (float) std::min (1.0, te * 200.0) * (float) std::exp (-te * 3.0);
        const float pad   = 0.08f * (float) (std::sin (6.283185307 * 220.0 * t) + 0.5 * std::sin (6.283185307 * 277.2 * t));
        return kick + snare + hat + bass + pad;
    }
};

void set (VMC1Processor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

void play (VMC1Processor& proc, VMC1Editor* ed, Loop& loop, double seconds)
{
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    for (int b = 0; b < (int) (seconds * 60.0); ++b)
    {
        for (int i = 0; i < block; ++i) { const float s = loop.next(); buf.setSample (0, i, s); buf.setSample (1, i, s * 0.97f); }
        proc.processBlock (buf, midi);
        if (ed != nullptr) ed->advanceForTest (1.0f / 60.0f);
    }
}

double goertzel (const std::vector<float>& x, double f, double fs)
{
    const double w = 6.283185307179586 * f / fs, c = 2.0 * std::cos (w);
    double s1 = 0, s2 = 0;
    for (float v : x) { const double s = v + c * s1 - s2; s2 = s1; s1 = s; }
    const double re = s1 - s2 * std::cos (w), im = s2 * std::sin (w);
    return 2.0 * std::sqrt (re * re + im * im) / (double) x.size();
}

/** Plays a sine through a fresh processor; returns the last 0.5 s of the left output (Hann-windowed copy in `win`). */
std::vector<float> runSine (double fs, double freq, double peakDb, std::function<void (VMC1Processor&)> setup, double seconds = 2.0)
{
    VMC1Processor p;
    p.splashPending = false;
    p.setPlayConfigDetails (2, 2, fs, 512);
    setup (p);
    p.prepareToPlay (fs, 512);
    const double A = std::pow (10.0, peakDb / 20.0);
    const int N = (int) (fs * seconds), keep = (int) (fs * 0.5);
    std::vector<float> out;
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < N; pos += 512)
    {
        for (int i = 0; i < 512; ++i)
        {
            const float s = (float) (A * std::sin (6.283185307179586 * freq * (double) (pos + i) / fs));
            buf.setSample (0, i, s); buf.setSample (1, i, s);
        }
        p.processBlock (buf, midi);
        if (pos + 512 > N - keep)
            for (int i = 0; i < 512; ++i) out.push_back (buf.getSample (0, i));
    }
    // Blackman-Harris window
    const size_t n = out.size();
    for (size_t i = 0; i < n; ++i)
    {
        const double x = 6.283185307179586 * (double) i / (double) (n - 1);
        out[i] *= (float) ((0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2 * x) - 0.01168 * std::cos (3 * x)) / 0.35875);
    }
    return out;
}

/** Runs any stereo-identical signal gen(n) through a fresh processor, returns the last `keep` seconds (left). */
std::vector<double> runSignal (double fs, std::function<double (int)> gen, std::function<void (VMC1Processor&)> setup,
                               double seconds, double keep, std::vector<double>* inputOut = nullptr)
{
    VMC1Processor p;
    p.splashPending = false;
    p.setPlayConfigDetails (2, 2, fs, 512);
    setup (p);
    p.prepareToPlay (fs, 512);
    const int N = (int) (fs * seconds), K = (int) (fs * keep);
    std::vector<double> out, in;
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    for (int pos = 0; pos + 512 <= N; pos += 512)
    {
        for (int i = 0; i < 512; ++i) { const float s = (float) gen (pos + i); buf.setSample (0, i, s); buf.setSample (1, i, s); in.push_back (s); }
        p.processBlock (buf, midi);
        for (int i = 0; i < 512; ++i) out.push_back (buf.getSample (0, i));
    }
    if (inputOut != nullptr)
    {
        // input aligned to the output (latency compensated)
        const int lat = p.getLatencySamples();
        inputOut->assign (in.end() - K - lat, in.end() - lat);
    }
    return { out.end() - K, out.end() };
}

/** Power spectrum (Blackman-Harris, zero padded to 2^17). */
std::vector<double> powerSpectrum (const std::vector<double>& y)
{
    constexpr int order = 17, n = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> data (2 * n, 0.0f);
    const size_t len = std::min ((size_t) n, y.size());
    for (size_t i = 0; i < len; ++i)
    {
        const double x = 6.283185307179586 * (double) i / (double) (len - 1);
        const double w = 0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2 * x) - 0.01168 * std::cos (3 * x);
        data[i] = (float) (y[i] * w);
    }
    fft.performFrequencyOnlyForwardTransform (data.data());
    std::vector<double> p (n / 2);
    for (int i = 0; i < n / 2; ++i) p[(size_t) i] = (double) data[(size_t) i] * data[(size_t) i];
    return p;
}

/** Everything that is neither DC, the fundamental nor one of its harmonics, re the fundamental (dB): total and worst bin. */
std::pair<double, double> residual (const std::vector<double>& y, double f0, double fs)
{
    const auto p = powerSpectrum (y);
    const double binHz = fs / (double) (2 * p.size());
    auto bin = [&] (double f) { return (int) std::lround (f / binHz); };
    double fund = 0.0;
    for (int b = bin (f0) - 8; b <= bin (f0) + 8; ++b) fund += p[(size_t) b];
    double rest = 0.0, worst = 0.0;
    for (int b = 16; b < (int) p.size() - 8; ++b)
    {
        bool skip = false;
        for (int h = 1; h * f0 < fs * 0.5; ++h) if (std::abs (b - bin (h * f0)) <= 8) { skip = true; break; }
        if (skip) continue;
        rest += p[(size_t) b];
        worst = std::max (worst, p[(size_t) b]);
    }
    return { 10.0 * std::log10 (rest / fund + 1e-30), 10.0 * std::log10 (worst / fund + 1e-30) };
}

void measureQuality()
{
    const double fs = 48000.0;
    std::printf ("\n== numerical floor: 997 Hz at -60 dBFS (no compression), non-harmonic residual re fundamental ==\n");
    {
        const double A = std::pow (10.0, -60.0 / 20.0);
        auto y = runSignal (fs, [&] (int n) { return A * std::sin (6.283185307179586 * 997.0 * n / fs); }, [] (VMC1Processor&) {}, 4.0, 2.5);
        const auto r = residual (y, 997.0, fs);
        std::printf ("total %.1f dB, worst bin %.1f dB  (absolute floor ~ %.1f dBFS)\n", r.first, r.second, r.first - 60.0);
    }
    std::printf ("\n== bypass null (POWER off, pink-ish noise -20 dBFS vs latency-compensated input) ==\n");
    {
        juce::Random rng (3);
        double lp = 0.0;
        std::vector<double> in;
        double lp2 = 0.0;
        // noise band-limited to ~20 kHz (2 x 2-pole lowpass at 9 kHz + bass), the oversampling passband
        auto y = runSignal (fs, [&] (int) { const double w = rng.nextDouble() * 2.0 - 1.0; lp += 0.55 * (w - lp); lp2 += 0.55 * (lp - lp2); return 0.25 * lp2; },
                            [] (VMC1Processor& p) { set (p, params::bypass, 1.0f); }, 3.0, 2.0, &in);
        double e = 0.0, s = 0.0;
        for (size_t i = 0; i < y.size(); ++i) { e += (y[i] - in[i]) * (y[i] - in[i]); s += in[i] * in[i]; }
        std::printf ("full-band residual %.1f dB (20-24 kHz transition band of the oversampler)\n", 10.0 * std::log10 (e / s + 1e-30));
        // and per band: energy of the error below 18 kHz
        const auto pe = powerSpectrum ([&] { std::vector<double> d (y.size()); for (size_t i = 0; i < y.size(); ++i) d[i] = y[i] - in[i]; return d; }());
        const auto pi = powerSpectrum (in);
        double e18 = 0, s18 = 0;
        for (size_t b = 1; b < pe.size() * 20 / 24; ++b) { e18 += pe[b]; s18 += pi[b]; }
        std::printf ("residual below 20 kHz %.1f dB\n", 10.0 * std::log10 (e18 / s18 + 1e-30));
        {
            std::vector<double> imp;
            auto ir = runSignal (fs, [] (int n) { return n == 4096 ? 0.5 : 0.0; }, [] (VMC1Processor& p) { set (p, params::bypass, 1.0f); }, 0.4, 0.4, &imp);
            size_t pk = 0; double sum = 0;
            for (size_t i = 0; i < ir.size(); ++i) { sum += ir[i]; if (std::abs (ir[i]) > std::abs (ir[pk])) pk = i; }
            size_t ipk = 0;
            for (size_t i = 0; i < imp.size(); ++i) if (imp[i] > 0.1) ipk = i;
            std::printf ("impulse: out peak %.4f at %zu, in peak at %zu, dc gain %.4f, ir[pk-1] %.4f ir[pk+1] %.4f\n", ir[pk] / 0.5, pk, ipk, sum / 0.5, ir[pk - 1] / 0.5, ir[pk + 1] / 0.5);
        }
    }
    std::printf ("\n== SMPTE IMD: 60 Hz -8 dBFS + 7 kHz -20 dBFS, input 7, attack 5 ==\n");
    {
        const double a = std::pow (10.0, -8.0 / 20.0), b = std::pow (10.0, -20.0 / 20.0);
        auto y = runSignal (fs, [&] (int n) { return a * std::sin (6.283185307179586 * 60.0 * n / fs) + b * std::sin (6.283185307179586 * 7000.0 * n / fs); },
                            [] (VMC1Processor& p) { set (p, params::input, 7.0f); }, 4.0, 2.5);
        const auto p = powerSpectrum (y);
        const double binHz = fs / (double) (2 * p.size());
        auto band = [&] (double f) { double s = 0; for (int k = -6; k <= 6; ++k) s += p[(size_t) (std::lround (f / binHz) + k)]; return s; };
        const double c = band (7000.0);
        double side = 0.0;
        for (int k = 1; k <= 4; ++k) side += band (7000.0 + 60.0 * k) + band (7000.0 - 60.0 * k);
        std::printf ("IMD %.3f %%  (%.1f dB)\n", 100.0 * std::sqrt (side / c), 10.0 * std::log10 (side / c));
    }
}

void measure()
{
    measureQuality();
    auto defaults = [] (VMC1Processor&) {};
    std::printf ("\n== static curve (1 kHz sine, input 5 = 0 dB, attack 5, recovery 3, 600 ohm) ==\n");
    for (double db = -40.0; db <= 6.01; db += 4.0)
    {
        auto y = runSine (48000.0, 1000.0, db, defaults);
        const double h1 = goertzel (y, 1000.0, 48000.0);
        double thd = 0.0;
        for (int h = 2; h <= 10; ++h) { const double a = goertzel (y, 1000.0 * h, 48000.0); thd += a * a; }
        std::printf ("in %6.1f dBFS -> out %6.1f dBFS  gain %+5.1f dB  THD %.3f %%  H2 %.3f  H3 %.3f\n", db, 20 * std::log10 (h1), 20 * std::log10 (h1) - db,
                     100 * std::sqrt (thd) / h1, 100 * goertzel (y, 2000.0, 48000.0) / h1, 100 * goertzel (y, 3000.0, 48000.0) / h1);
    }

    std::printf ("\n== aliasing: high sines driven hard (input 10 = +20 dB), worst non-harmonic component re fundamental ==\n");
    for (double f : { 7919.0, 13001.0, 17011.0 })
    {
        auto y = runSine (48000.0, f, -2.0, [] (VMC1Processor& p) { set (p, params::input, 10.0f); set (p, params::attack, 9.0f); });
        const double h1 = goertzel (y, f, 48000.0);
        double worst = 0.0, worstF = 0.0;
        for (double g = 100.0; g < 20000.0; g += 20.0) // audible band (20-24 kHz is the filters' transition band)
        {
            bool harmonic = false;
            for (int h = 1; h <= 3; ++h) if (std::abs (g - f * h) < 200.0) harmonic = true;
            if (std::abs (g) < 150.0) harmonic = true;
            if (harmonic) continue;
            const double a = goertzel (y, g, 48000.0);
            if (a > worst) { worst = a; worstF = g; }
        }
        std::printf ("%7.0f Hz: worst alias %6.1f dB at %5.0f Hz\n", f, 20 * std::log10 (worst / h1 + 1e-12), worstF);
    }

    std::printf ("\n== impedance: response at 20 kHz / 40 Hz re 1 kHz (-30 dBFS, no compression) ==\n");
    for (int imp : { 0, 1 })
    {
        auto setup = [imp] (VMC1Processor& p) { set (p, params::impedance, (float) imp); };
        const double r1 = goertzel (runSine (48000.0, 1000.0, -30.0, setup), 1000.0, 48000.0);
        const double r20 = goertzel (runSine (48000.0, 20000.0, -30.0, setup), 20000.0, 48000.0);
        const double r40 = goertzel (runSine (48000.0, 40.0, -30.0, setup, 3.0), 40.0, 48000.0);
        const auto y = runSine (48000.0, 40.0, 0.0, setup, 3.0);
        const double h1 = goertzel (y, 40.0, 48000.0), h3 = goertzel (y, 120.0, 48000.0);
        std::printf ("%s ohm: 20 kHz %+5.2f dB, 40 Hz %+5.2f dB, 40 Hz @0 dBFS H3 %.3f %%\n", imp ? "600" : "200",
                     20 * std::log10 (r20 / r1), 20 * std::log10 (r40 / r1), 100 * h3 / h1);
    }

    std::printf ("\n== CPU (stereo, block 256, loop material) ==\n");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        VMC1Processor p;
        p.splashPending = false;
        p.setPlayConfigDetails (2, 2, fs, 256);
        p.prepareToPlay (fs, 256);
        set (p, params::input, 7.0f);
        sr = fs;
        Loop loop;
        juce::AudioBuffer<float> buf (2, 256);
        juce::MidiBuffer midi;
        const int blocks = (int) (fs * 20.0 / 256.0);
        double total = 0.0;
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < 256; ++i) { const float s = loop.next(); buf.setSample (0, i, s); buf.setSample (1, i, s); }
            const auto t0 = std::chrono::high_resolution_clock::now();
            p.processBlock (buf, midi);
            total += std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
        }
        std::printf ("%6.0f Hz: %.2f %% of one core (latency %d samples)\n", fs, 100.0 * total / 20.0, p.getLatencySamples());
    }
    sr = 48000.0;
}

void renderWav (const juce::File& outDir)
{
    VMC1Processor p;
    p.splashPending = false;
    p.setPlayConfigDetails (2, 2, sr, block);
    set (p, params::input, 7.0f);
    set (p, params::output, 5.0f);
    p.prepareToPlay (sr, block);
    const int total = (int) (sr * 8.0);
    juce::AudioBuffer<float> dry (2, total), wet (2, total);
    Loop loop;
    for (int i = 0; i < total; ++i) { const float s = loop.next(); dry.setSample (0, i, s); dry.setSample (1, i, s * 0.97f); }
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buf (2, block);
    for (int pos = 0; pos + block <= total; pos += block)
    {
        for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, dry, c, pos, block);
        p.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) wet.copyFrom (c, pos, buf, c, 0, block);
    }
    for (auto [name, b] : { std::pair { "ab_dry.wav", &dry }, { "ab_wet.wav", &wet } })
    {
        const auto f = outDir.getChildFile (name);
        f.deleteFile();
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (*b, 0, total);
        std::printf ("%s\n", f.getFullPathName().toRawUTF8());
    }
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();
    const juce::String opt = argc > 2 ? juce::String (argv[2]) : juce::String();

    if (opt == "--measure") { measure(); return 0; }
    if (opt == "--fonts")
    {
        for (auto& st : juce::Font::findAllTypefaceStyles ("Bahnschrift")) std::printf ("Bahnschrift style: %s\n", st.toRawUTF8());
        for (auto& n : juce::Font::findAllTypefaceNames()) if (n.containsIgnoreCase ("bahn")) std::printf ("family: %s\n", n.toRawUTF8());
        return 0;
    }
    if (opt == "--wav") { renderWav (outDir); return 0; }
    if (opt == "--presets")
    {
        // every factory program on the drum loop: average GR and level change (in vs out RMS), plus a user preset round trip
        for (int i = 0; i < presets::count; ++i)
        {
            VMC1Processor p;
            p.splashPending = false;
            p.setPlayConfigDetails (2, 2, sr, block);
            p.prepareToPlay (sr, block);
            p.setCurrentProgram (i);
            Loop loop;
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            double si = 0, so = 0, gr = 0;
            int grn = 0;
            for (int b = 0; b < 60 * 6; ++b)
            {
                for (int k = 0; k < block; ++k) { const float s = loop.next(); buf.setSample (0, k, s); buf.setSample (1, k, s); }
                if (b >= 120) for (int k = 0; k < block; ++k) si += (double) buf.getSample (0, k) * buf.getSample (0, k);
                p.processBlock (buf, midi);
                if (b >= 120)
                {
                    for (int k = 0; k < block; ++k) so += (double) buf.getSample (0, k) * buf.getSample (0, k);
                    gr += p.meters.grDb.exchange (0.0f) / std::max (1, p.meters.blocks.exchange (0));
                    ++grn;
                }
            }
            std::printf ("%2d %-18s GR %5.1f dB   level %+5.1f dB   modified %d\n", i + 1, p.getProgramName (i).toRawUTF8(),
                         gr / grn, 10.0 * std::log10 (so / si), (int) p.isPresetModified());
        }
        VMC1Processor p;
        p.setCurrentProgram (5);
        set (p, params::input, 6.6f);
        const auto f = outDir.getChildFile ("roundtrip test.vmc1");
        const bool saved = p.saveUserPreset (f);
        p.setCurrentProgram (0);
        const bool loaded = p.loadUserPreset (f);
        std::printf ("user preset: saved %d loaded %d name '%s' input %.2f modified %d\n", (int) saved, (int) loaded,
                     p.getPresetDisplayName().toRawUTF8(), p.apvts.getRawParameterValue (params::input)->load(), (int) p.isPresetModified());
        f.deleteFile();
        return 0;
    }
    if (opt == "--knobcost")
    {
        for (bool fast : { true, false })
            for (float sc : { 1.0f, 2.0f })
            {
                sui::PointerKnob k; k.R = 44.0f; k.angle = 0.7f;
                const auto t0 = std::chrono::high_resolution_clock::now();
                for (int i = 0; i < 10; ++i) { k.angle += 0.01f; auto sp = sui::renderPart (k, 335.0f, 190.0f, k.reach() + 2.0f, sc, { 640, 177, 2560 }, fast); }
                std::printf ("knob sprite %s at %.0fx: %.1f ms\n", fast ? "fast" : "full", sc,
                             std::chrono::duration<double, std::milli> (std::chrono::high_resolution_clock::now() - t0).count() / 10.0);
            }
        return 0;
    }

    VMC1Processor proc;
    proc.setPlayConfigDetails (2, 2, sr, block);
    proc.prepareToPlay (sr, block);

    if (opt == "--splash")
    {
        std::unique_ptr<VMC1Editor> ed (static_cast<VMC1Editor*> (proc.createEditor()));
        ed->prepareForSnapshot (1.0f);
        const int frames = (int) (studio::timeline::end * 60.0f) + 6;
        juce::AudioBuffer<float> wav (2, frames * block);
        wav.clear();
        juce::MidiBuffer midi;
        for (int b = 0, frame = 0; b < frames; ++b)
        {
            juce::AudioBuffer<float> buf (2, block);
            buf.clear();
            proc.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) wav.copyFrom (c, b * block, buf, c, 0, block);
            ed->advanceForTest (1.0f / 60.0f);
            if (b % 3 == 0)
                writePng (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), outDir.getChildFile (juce::String::formatted ("splash_%03d.png", frame++)));
        }
        const auto f = outDir.getChildFile ("splash.wav");
        f.deleteFile();
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (wav, 0, wav.getNumSamples());
        std::printf ("%s\n", f.getFullPathName().toRawUTF8());
        return 0;
    }

    proc.splashPending = false;
    struct Shot { const char* name; float input; int attack; int meter; bool off; int imp; };
    const Shot shots[] = { { "gr", 7.0f, 4, 1, false, 1 }, { "vu_out", 5.0f, 10, 2, false, 0 }, { "off", 5.0f, 4, 1, true, 1 } };
    for (auto& s : shots)
    {
        set (proc, params::input, s.input);
        set (proc, params::attack, (float) s.attack);
        set (proc, params::meter, (float) s.meter);
        set (proc, params::bypass, s.off ? 1.0f : 0.0f);
        set (proc, params::impedance, (float) s.imp);
        std::unique_ptr<VMC1Editor> ed (static_cast<VMC1Editor*> (proc.createEditor()));
        for (float ps : { 1.0f, 2.0f })
        {
            if (s.off && ps > 1.0f) continue;
            const auto t0 = std::chrono::high_resolution_clock::now();
            ed->prepareForSnapshot (ps);
            const double ms = std::chrono::duration<double, std::milli> (std::chrono::high_resolution_clock::now() - t0).count();
            Loop loop;
            play (proc, ed.get(), loop, 2.6);
            const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, ps);
            writePng (img, outDir.getChildFile (juce::String ("vmc1_") + s.name + (ps > 1.0f ? "_2x" : "") + ".png"));
            std::printf ("  static render at %.0fx: %.0f ms\n", ps, ms);
        }
    }
    return 0;
}
