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

/** Release audit: the things a host or a mastering engineer finds out the hard way. Prints PASS / FAIL per check. */
int audit()
{
    int fails = 0;
    auto check = [&] (const char* name, bool ok, const juce::String& info)
    {
        std::printf ("[%s] %-46s %s\n", ok ? "PASS" : "FAIL", name, info.toRawUTF8());
        if (! ok) ++fails;
    };
    auto level = [] (double fs, double f, double db, std::function<void (VMC1Processor&)> setup)
    {
        const double A = std::pow (10.0, db / 20.0);
        const auto y = runSignal (fs, [=] (int n) { return A * std::sin (6.283185307179586 * f * n / fs); }, setup, 1.5, 0.5);
        double s = 0.0; for (double v : y) s += v * v;
        return 10.0 * std::log10 (s / (double) y.size() + 1e-30) + 3.0103;
    };

    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        auto byp = [] (VMC1Processor& p) { set (p, params::bypass, 1.0f); };
        const double b20 = level (fs, 20000.0, -30.0, byp) + 30.0;
        check (juce::String::formatted ("bypass flat at 20 kHz, %.1f kHz", fs / 1000.0).toRawUTF8(), std::abs (b20) < 0.01, juce::String (b20, 3) + " dB");
        const double a18 = level (fs, 18000.0, -30.0, [] (VMC1Processor&) {}) - level (fs, 1000.0, -30.0, [] (VMC1Processor&) {});
        check (juce::String::formatted ("active 18 kHz within 0.5 dB, %.1f kHz", fs / 1000.0).toRawUTF8(), std::abs (a18) < 0.5, juce::String (a18, 3) + " dB");
        const double gain = level (fs, 1000.0, -6.0, [] (VMC1Processor&) {}) + 6.0;
        const double ref = level (48000.0, 1000.0, -6.0, [] (VMC1Processor&) {}) + 6.0;
        check (juce::String::formatted ("same compression as 48 kHz, %.1f kHz", fs / 1000.0).toRawUTF8(), std::abs (gain - ref) < 0.1, juce::String (gain - ref, 3) + " dB");
    }

    // block-size independence
    {
        auto render = [] (bool varied)
        {
            VMC1Processor p; p.splashPending = false;
            p.setPlayConfigDetails (2, 2, 48000.0, 1024);
            set (p, params::input, 7.0f);
            p.prepareToPlay (48000.0, 1024);
            juce::Random sizes (11), noise (5);
            std::vector<float> out; int n = 0; juce::MidiBuffer midi;
            while (n < 48000)
            {
                const int b = varied ? 1 + sizes.nextInt (1024) : 512;
                juce::AudioBuffer<float> buf (2, b);
                for (int i = 0; i < b; ++i)
                {
                    const float s = 0.5f * (float) std::sin (0.02 * (n + i)) * (((n + i) / 6000) % 2 ? 1.0f : 0.15f);
                    buf.setSample (0, i, s); buf.setSample (1, i, s);
                }
                p.processBlock (buf, midi);
                for (int i = 0; i < b; ++i) out.push_back (buf.getSample (0, i));
                n += b;
            }
            return out;
        };
        const auto a = render (false), b = render (true);
        double d = 0.0; for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) d = std::max (d, (double) std::abs (a[i] - b[i]));
        check ("block-size independent", d < 1.0e-5, juce::String (20.0 * std::log10 (d + 1e-30), 1) + " dBFS max difference");
    }

    // NaN / inf on the input must not poison the unit or the meters
    {
        VMC1Processor p; p.splashPending = false;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
        buf.clear(); buf.setSample (0, 100, std::numeric_limits<float>::quiet_NaN()); buf.setSample (1, 200, std::numeric_limits<float>::infinity());
        p.processBlock (buf, midi);
        bool finite = true;
        for (int b = 0; b < 40; ++b)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) buf.setSample (c, i, 0.1f * (float) std::sin (0.1 * (b * 512 + i)));
            p.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) finite = finite && std::isfinite (buf.getSample (c, i));
        }
        const bool sound = buf.getMagnitude (0, 512) > 0.05f;
        check ("recovers from NaN / inf input", finite && sound, "");
        check ("meters stay finite", std::isfinite (p.meters.inAbs.load()) && std::isfinite (p.meters.outAbs.load()) && std::isfinite (p.meters.grDb.load()), "");
    }

    // state round trip incl. every parameter
    {
        VMC1Processor a, b;
        juce::Random r (9);
        for (auto* ap : a.getParameters()) ap->setValueNotifyingHost (r.nextFloat());
        juce::MemoryBlock st; a.getStateInformation (st); b.setStateInformation (st.getData(), (int) st.getSize());
        bool same = true; auto pa = a.getParameters(), pb = b.getParameters();
        for (int i = 0; i < pa.size(); ++i) same = same && pa[i]->getCurrentValueAsText() == pb[i]->getCurrentValueAsText();
        check ("state round trip", same, juce::String (pa.size()) + " parameters");
    }

    // bypass and MIX 0 are a pure delay: they must null against the input over the whole band (white noise)
    for (auto [name, id, value] : { std::tuple { "bypass nulls full band", params::bypass, 1.0f }, { "MIX 0 nulls full band", params::mix, 0.0f } })
    {
        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            juce::Random rng (21);
            std::vector<double> in;
            const auto y = runSignal (fs, [&] (int) { return 0.25 * (rng.nextDouble() * 2.0 - 1.0); },
                                      [id = id, value = value] (VMC1Processor& p) { set (p, id, value); }, 1.0, 0.5, &in);
            double e = 0.0, sg = 0.0;
            for (size_t i = 0; i < y.size(); ++i) { e += (y[i] - in[i]) * (y[i] - in[i]); sg += in[i] * in[i]; }
            const double db = 10.0 * std::log10 (e / sg + 1e-30);
            check ((juce::String (name) + ", " + juce::String (juce::roundToInt (fs / 1000.0)) + " kHz").toRawUTF8(), db < -140.0, juce::String (db, 1) + " dB");
        }
    }

    // dual mono: a loud right channel must not compress the left one; linked: it must
    {
        auto leftGain = [] (int mode)
        {
            VMC1Processor p; p.splashPending = false;
            p.setPlayConfigDetails (2, 2, 48000.0, 512);
            set (p, params::stereo, (float) mode);
            p.prepareToPlay (48000.0, 512);
            juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; double sum = 0.0; int count = 0;
            for (int b = 0; b < 200; ++b)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const double t = (b * 512 + i) / 48000.0;
                    buf.setSample (0, i, 0.01f * (float) std::sin (6.283185307 * 1000.0 * t));
                    buf.setSample (1, i, 0.8f * (float) std::sin (6.283185307 * 700.0 * t));
                }
                p.processBlock (buf, midi);
                if (b > 150) for (int i = 0; i < 512; ++i) { sum += buf.getSample (0, i) * buf.getSample (0, i); ++count; }
            }
            return 10.0 * std::log10 (sum / count / (0.5 * 0.01 * 0.01));
        };
        const double dual = leftGain (1), linked = leftGain (0);
        check ("dual mono: channels independent", std::abs (dual) < 0.1, juce::String (dual, 2) + " dB");
        check ("linked: both channels compressed", linked < -4.0, juce::String (linked, 2) + " dB");
    }

    // M/S at rest (below the knee) must be transparent to the stereo image
    {
        VMC1Processor p; p.splashPending = false;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        set (p, params::stereo, 2.0f);
        p.prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; double l = 0.0, r = 0.0;
        for (int b = 0; b < 100; ++b)
        {
            for (int i = 0; i < 512; ++i) { const float x = 0.01f * (float) std::sin (0.13 * (b * 512 + i)); buf.setSample (0, i, x); buf.setSample (1, i, 0.0f); }
            p.processBlock (buf, midi);
            if (b > 60) for (int i = 0; i < 512; ++i) { l += buf.getSample (0, i) * buf.getSample (0, i); r += buf.getSample (1, i) * buf.getSample (1, i); }
        }
        const double sep = 10.0 * std::log10 (r / l + 1e-30);
        check ("M/S keeps channel separation", sep < -60.0, juce::String (sep, 1) + " dB crosstalk");
    }

    // switches while a compressed tone plays: no step in the output (largest sample jump vs the tone itself)
    {
        auto maxJump = [] (const char* id, float a, float b, bool toggle)
        {
            VMC1Processor p; p.splashPending = false;
            p.setPlayConfigDetails (2, 2, 48000.0, 128);
            set (p, params::input, 7.0f);
            if (id != nullptr) set (p, id, a);
            p.prepareToPlay (48000.0, 128);
            juce::AudioBuffer<float> buf (2, 128); juce::MidiBuffer midi; float last = 0.0f, jump = 0.0f;
            for (int k = 0; k < 900; ++k)
            {
                if (toggle && k > 300 && k % 100 == 0) set (p, id, k % 200 == 0 ? a : b);
                for (int i = 0; i < 128; ++i)
                {
                    const float x = 0.3f * (float) std::sin (6.283185307 * 220.0 * (k * 128 + i) / 48000.0);
                    buf.setSample (0, i, x); buf.setSample (1, i, x * 0.7f);
                }
                p.processBlock (buf, midi);
                for (int i = 0; i < 128; ++i)
                {
                    const float v = buf.getSample (0, i);
                    if (k > 200) jump = std::max (jump, std::abs (v - last));
                    last = v;
                }
            }
            return jump;
        };
        for (auto [name, id, a, b] : { std::tuple { "no click: stereo mode", params::stereo, 0.0f, 2.0f }, { "no click: impedance", params::impedance, 0.0f, 1.0f },
                                       { "no click: bypass", params::bypass, 0.0f, 1.0f }, { "no click: attack", params::attack, 0.0f, 8.0f },
                                       { "no click: recovery", params::recovery, 0.0f, 5.0f }, { "no click: sidechain filter", params::sidechain, 25.0f, 400.0f },
                                       { "no click: mix", params::mix, 0.0f, 100.0f }, { "no click: output", params::output, -6.0f, 24.0f } })
        {
            // reference: the steepest steady tone at either setting (a louder setting is not a click)
            const float base = std::max (maxJump (id, a, a, false), maxJump (id, b, b, false));
            const float j = maxJump (id, a, b, true);
            check (name, j < base * 1.25f, "jump " + juce::String (j / base, 2) + " x tone slope");
        }
    }

    // automation storm: every parameter random every block, random block sizes, hot noise
    {
        VMC1Processor p; p.splashPending = false;
        p.setPlayConfigDetails (2, 2, 44100.0, 2048);
        p.prepareToPlay (44100.0, 2048);
        juce::Random r (77); juce::MidiBuffer midi; bool ok = true; float peak = 0.0f;
        for (int k = 0; k < 4000; ++k)
        {
            const int n = 1 + r.nextInt (2048);
            juce::AudioBuffer<float> buf (2, n);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) buf.setSample (c, i, 2.0f * (r.nextFloat() - 0.5f));
            for (auto* ap : p.getParameters()) if (r.nextInt (4) == 0) ap->setValue (r.nextFloat());
            p.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const float v = buf.getSample (c, i); ok = ok && std::isfinite (v); peak = std::max (peak, std::abs (v)); }
        }
        check ("automation storm stays finite and bounded", ok && peak < 32.0f, "peak " + juce::String (20.0f * std::log10 (peak), 1) + " dBFS");
    }

    // A/B
    {
        VMC1Processor p;
        set (p, params::input, 3.0f);
        p.switchAB(); set (p, params::input, 8.0f);
        p.switchAB();
        const float a = p.apvts.getRawParameterValue (params::input)->load();
        juce::MemoryBlock st; p.getStateInformation (st);
        VMC1Processor q; q.setStateInformation (st.getData(), (int) st.getSize());
        q.switchAB();
        const float b = q.apvts.getRawParameterValue (params::input)->load();
        check ("A/B keeps both settings across a session", std::abs (a - 3.0f) < 0.02f && std::abs (b - 8.0f) < 0.02f, juce::String (a, 2) + " / " + juce::String (b, 2));
    }

    // silence stays silent
    {
        const auto y = runSignal (48000.0, [] (int) { return 0.0; }, [] (VMC1Processor&) {}, 1.0, 0.5);
        double m = 0.0; for (double v : y) m = std::max (m, std::abs (v));
        check ("silence in = silence out", m == 0.0, juce::String (m));
    }
    std::printf ("\n%d check(s) failed\n", fails);
    return fails;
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
    if (opt == "--audit") return audit();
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
