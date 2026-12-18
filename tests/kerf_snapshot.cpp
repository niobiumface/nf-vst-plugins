// KERF K-808 dev tool: renders the photoreal faceplate to PNG and measures the real processor.
// Usage: kerf_snapshot <outDir>             -> kerf_<shot>.png at 1x and 2x physical scale (after a drum loop)
//        kerf_snapshot <outDir> --measure   -> alias floor, nulls, split / delta transparency, ceiling, latency, CPU
//        kerf_snapshot <outDir> --audit     -> release checks (PASS / FAIL, exit code = failures)
//        kerf_snapshot <outDir> --wav       -> A/B WAVs: 808 loop + drum bus, dry vs clipped, RMS-matched
//        kerf_snapshot <outDir> --presets   -> every factory program on the drum loop: dB cut and level change
//        kerf_snapshot <outDir> --splash    -> splash_NNN.png (20 fps) + splash.wav
#include "../plugins/Kerf/Source/PluginProcessor.h"
#include "../plugins/Kerf/Source/PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <chrono>

namespace
{
double sr = 48000.0;
constexpr int block = 800; // 1/60 s at 48 kHz
constexpr double twoPi = 6.283185307179586;

void writePng (const juce::Image& img, const juce::File& f)
{
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("%s\n", f.getFullPathName().toRawUTF8());
}

void writeWav (const juce::AudioBuffer<float>& b, const juce::File& f, double rate)
{
    f.deleteFile();
    juce::WavAudioFormat fmt;
    std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (f), rate, (unsigned) b.getNumChannels(), 24, {}, 0));
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    std::printf ("%s\n", f.getFullPathName().toRawUTF8());
}

/** Drum bus: kick, snare, hats, saw bass, pad (same material as the VMC-1 tool). */
struct DrumLoop
{
    juce::Random rng { 7 };
    double t = 0.0;
    float next()
    {
        const double beat = 0.5, tb = std::fmod (t, beat), te = std::fmod (t, beat * 0.5);
        const int beatIdx = (int) (std::fmod (t, beat * 4.0) / beat);
        t += 1.0 / sr;
        const float kick  = 0.55f * (float) std::exp (-tb * 16.0) * (float) std::sin (twoPi * (48.0 + 110.0 * std::exp (-tb * 35.0)) * tb);
        const float snare = (beatIdx == 1 || beatIdx == 3) ? 0.3f * (float) std::exp (-tb * 22.0) * (rng.nextFloat() * 2.0f - 1.0f) : 0.0f;
        const float hat   = 0.06f * (float) std::exp (-te * 60.0) * (rng.nextFloat() * 2.0f - 1.0f);
        const double f = beatIdx == 2 ? 49.0 : 55.0;
        const float bass  = 0.18f * (float) (2.0 * std::fmod (t * f, 1.0) - 1.0) * (float) std::min (1.0, te * 200.0) * (float) std::exp (-te * 3.0);
        const float pad   = 0.08f * (float) (std::sin (twoPi * 220.0 * t) + 0.5 * std::sin (twoPi * 277.2 * t));
        return kick + snare + hat + bass + pad;
    }
};

/** Trap-style 808 loop at 140 BPM: long sine 808 (phase-continuous, with a glide on the last note of the bar),
    clap on 2 and 4, 16th hats. Peaks around -1 dBFS. */
struct Loop808
{
    juce::Random rng { 13 };
    double t = 0.0, ph = 0.0, noteStart = -10.0, f0 = 49.0, f1 = 49.0;
    int lastStep = -1;
    float next()
    {
        const double step = 60.0 / 140.0 / 4.0;                       // 16th
        const int s = (int) std::floor (t / step) % 32;
        if (s != lastStep)
        {
            lastStep = s;
            static const int notes[32] = { 0, -1, -1, -1, -1, -1, 3, -1, -1, -1, 0, -1, -1, -1, -1, -1,
                                           0, -1, -1, -1, -1, -1, 5, -1, -1, -1, -1, -1, 7, -1, -1, -1 };
            if (notes[s] >= 0)
            {
                f1 = 49.0 * std::pow (2.0, notes[s] / 12.0);
                f0 = s == 28 ? 49.0 * std::pow (2.0, 5.0 / 12.0) : f1;  // slide into the last note
                noteStart = t;
            }
        }
        const double tn = t - noteStart;
        const double f = f1 + (f0 - f1) * std::exp (-tn * 9.0);
        ph += f / sr;
        const double env = std::min (1.0, tn * 400.0) * std::exp (-tn * 1.6);
        const double click = std::exp (-tn * 90.0) * 0.4;
        const float b808 = (float) (0.78 * env * std::sin (twoPi * ph) + click * std::sin (twoPi * ph * 3.0) * env);
        const double tc = std::fmod (t, step * 8.0);
        const bool clapBar = ((int) std::floor (t / (step * 8.0)) % 2) == 1;
        const float clap = clapBar ? 0.35f * (float) std::exp (-tc * 28.0) * (rng.nextFloat() * 2.0f - 1.0f) : 0.0f;
        const double th = std::fmod (t, step);
        const float hat = 0.07f * (float) std::exp (-th * 90.0) * (rng.nextFloat() * 2.0f - 1.0f);
        t += 1.0 / sr;
        return b808 + clap + hat;
    }
};

void set (KerfProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

std::unique_ptr<KerfProcessor> makeProc (double fs, int blockSize, std::function<void (KerfProcessor&)> setup)
{
    auto p = std::make_unique<KerfProcessor>();
    p->splashPending = false;
    p->setPlayConfigDetails (2, 2, fs, blockSize);
    if (setup) setup (*p);
    p->prepareToPlay (fs, blockSize);
    return p;
}

/** Runs gen(n) (both channels) through a fresh processor; returns the last `keep` seconds of the left output.
    inputOut: the input aligned to the output (latency compensated). */
std::vector<double> runSignal (double fs, std::function<double (int)> gen, std::function<void (KerfProcessor&)> setup,
                               double seconds, double keep, std::vector<double>* inputOut = nullptr)
{
    auto p = makeProc (fs, 512, setup);
    const int N = (int) (fs * seconds), K = (int) (fs * keep);
    std::vector<double> out, in;
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    for (int pos = 0; pos + 512 <= N; pos += 512)
    {
        for (int i = 0; i < 512; ++i) { const float s = (float) gen (pos + i); buf.setSample (0, i, s); buf.setSample (1, i, s); in.push_back (s); }
        p->processBlock (buf, midi);
        for (int i = 0; i < 512; ++i) out.push_back (buf.getSample (0, i));
    }
    const int lat = p->getLatencySamples();
    const int keepN = std::min (K, (int) out.size() - lat);   // never reach before the first processed sample
    if (inputOut != nullptr)
        inputOut->assign (in.end() - keepN - lat, in.end() - lat);
    return { out.end() - keepN, out.end() };
}

double goertzel (const std::vector<double>& x, double f, double fs)
{
    const double w = twoPi * f / fs, c = 2.0 * std::cos (w);
    double s1 = 0, s2 = 0;
    for (double v : x) { const double s = v + c * s1 - s2; s2 = s1; s1 = s; }
    const double re = s1 - s2 * std::cos (w), im = s2 * std::sin (w);
    return 2.0 * std::sqrt (re * re + im * im) / (double) x.size();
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
        const double x = twoPi * (double) i / (double) (len - 1);
        const double w = 0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2 * x) - 0.01168 * std::cos (3 * x);
        data[i] = (float) (y[i] * w);
    }
    fft.performFrequencyOnlyForwardTransform (data.data());
    std::vector<double> p (n / 2);
    for (int i = 0; i < n / 2; ++i) p[(size_t) i] = (double) data[(size_t) i] * data[(size_t) i];
    return p;
}

/** Aliasing: worst non-harmonic bin in 0..20 kHz re the fundamental, plus the sum of all non-harmonic bins. */
std::pair<double, double> aliasFloor (const std::vector<double>& y, double f0, double fs, double& worstHz)
{
    const auto p = powerSpectrum (y);
    const double binHz = fs / (double) (2 * p.size());
    auto bin = [&] (double f) { return (int) std::lround (f / binHz); };
    double fund = 0.0;
    for (int b = bin (f0) - 8; b <= bin (f0) + 8; ++b) fund += p[(size_t) b];
    double rest = 0.0, worst = 0.0;
    const int top = bin (20000.0);
    for (int b = bin (20.0); b < top; ++b)
    {
        bool skip = false;
        for (int h = 1; h * f0 < fs * 0.5; ++h) if (std::abs (b - bin (h * f0)) <= 8) { skip = true; break; }
        if (skip) continue;
        rest += p[(size_t) b];
        if (p[(size_t) b] > worst) { worst = p[(size_t) b]; worstHz = b * binHz; }
    }
    return { 10.0 * std::log10 (worst / fund + 1e-30), 10.0 * std::log10 (rest / fund + 1e-30) };
}

double nullDb (const std::vector<double>& y, const std::vector<double>& ref)
{
    double e = 0.0, s = 0.0;
    for (size_t i = 0; i < y.size(); ++i) { e += (y[i] - ref[i]) * (y[i] - ref[i]); s += ref[i] * ref[i]; }
    return 10.0 * std::log10 (e / s + 1e-30);
}

/** Error energy below `fMax` re the reference's energy below it (spectral). */
double nullBelowDb (const std::vector<double>& y, const std::vector<double>& ref, double fs, double fMax)
{
    std::vector<double> d (y.size());
    for (size_t i = 0; i < y.size(); ++i) d[i] = y[i] - ref[i];
    const auto pe = powerSpectrum (d), pr = powerSpectrum (ref);
    const size_t top = (size_t) (fMax / (fs * 0.5) * (double) pe.size());
    double e = 0.0, s = 0.0;
    for (size_t b = 1; b < top; ++b) { e += pe[b]; s += pr[b]; }
    return 10.0 * std::log10 (e / s + 1e-30);
}

/** White noise band-limited to ~18 kHz at 48 kHz (two 2-pole lowpasses), -20 dBFS-ish. */
std::function<double (int)> bandNoise (uint64_t seed, double amp)
{
    auto rng = std::make_shared<juce::Random> ((juce::int64) seed);
    auto st = std::make_shared<std::array<double, 4>>();
    return [rng, st, amp] (int)
    {
        auto& s = *st;
        const double w = rng->nextDouble() * 2.0 - 1.0;
        s[0] += 0.62 * (w - s[0]); s[1] += 0.62 * (s[0] - s[1]);
        s[2] += 0.62 * (s[1] - s[2]); s[3] += 0.62 * (s[2] - s[3]);
        return amp * s[3];
    };
}

void measure()
{
    const double fs = 48000.0;
    const char* circuitName[] = { "DIODE", "TAPE", "TUBE", "HARD" };

    std::printf ("\n== alias floor: 10 kHz sine at 0 dBFS, INPUT DRIVE +6 dB, CEILING 0 dBFS (6 dB into the clipper), 48 kHz ==\n");
    std::printf ("   worst non-harmonic component and the sum of all non-harmonic components in 20 Hz - 20 kHz, re the fundamental\n");
    for (int c = 0; c < 4; ++c)
        for (float knee : { 0.0f, 50.0f, 100.0f })
        {
            const auto y = runSignal (fs, [&] (int n) { return std::sin (twoPi * 10000.0 * n / fs); },
                                      [&] (KerfProcessor& p) { set (p, params::drive, 6.0f); set (p, params::ceiling, 0.0f);
                                                               set (p, params::circuit, (float) c); set (p, params::knee, knee); }, 3.0, 2.0);
            double hz = 0.0;
            const auto a = aliasFloor (y, 10000.0, fs, hz);
            std::printf ("%-5s knee %3.0f %%: worst %6.1f dB at %5.0f Hz, sum %6.1f dB\n", circuitName[c], knee, a.first, hz, a.second);
        }
    std::printf ("   same, +20 dB drive (studio-dsp quality bar: <= -90 dB):\n");
    for (int c = 0; c < 4; ++c)
    {
        const auto y = runSignal (fs, [&] (int n) { return 0.5 * std::sin (twoPi * 10000.0 * n / fs); },
                                  [&] (KerfProcessor& p) { set (p, params::drive, 20.0f); set (p, params::ceiling, 0.0f); set (p, params::circuit, (float) c); }, 3.0, 2.0);
        double hz = 0.0;
        const auto a = aliasFloor (y, 10000.0, fs, hz);
        std::printf ("%-5s knee  50 %%: worst %6.1f dB at %5.0f Hz, sum %6.1f dB\n", circuitName[c], a.first, hz, a.second);
    }

    std::printf ("\n== bypass (POWER off) and MIX 0: white noise -12 dBFS vs the latency-compensated input, full band ==\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int which = 0; which < 2; ++which)
        {
            juce::Random rng (21);
            std::vector<double> in;
            const auto y = runSignal (rate, [&] (int) { return 0.25 * (rng.nextDouble() * 2.0 - 1.0); },
                                      [&] (KerfProcessor& p) { set (p, params::drive, 12.0f);
                                                               if (which == 0) set (p, params::bypass, 1.0f); else set (p, params::mix, 0.0f); }, 1.0, 0.5, &in);
            std::printf ("%-7s %5.1f kHz: null %.1f dB\n", which == 0 ? "bypass" : "MIX 0", rate / 1000.0, nullDb (y, in));
        }

    std::printf ("\n== linear path (drive 0, ceiling 0 dBFS, -30 dBFS: nothing clips), response re 1 kHz ==\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        auto lvl = [&] (double f)
        {
            const auto y = runSignal (rate, [&] (int n) { return 0.0316 * std::sin (twoPi * f * n / rate); }, [] (KerfProcessor& p) { set (p, params::ceiling, 0.0f); }, 1.0, 0.5);
            return 20.0 * std::log10 (goertzel (y, f, rate) / 0.0316);
        };
        const double l1 = lvl (1000.0);
        std::printf ("%5.1f kHz: 1 kHz %+.4f dB, 20 Hz %+.4f dB, 10 kHz %+.4f dB, 20 kHz %+.4f dB\n", rate / 1000.0, l1, lvl (20.0) - l1, lvl (10000.0) - l1, lvl (20000.0) - l1);
    }

    std::printf ("\n== 808 SPLIT transparency: split on, nothing clips (drive 0, ceiling 0 dBFS, LOW DRIVE 0), noise -26 dBFS ==\n");
    for (double fq : { 40.0, 100.0, 200.0 })
    {
        std::vector<double> inA, inB;
        const auto off = runSignal (fs, bandNoise (5, 0.2), [] (KerfProcessor& p) { set (p, params::ceiling, 0.0f); }, 1.5, 1.0, &inA);
        const auto on = runSignal (fs, bandNoise (5, 0.2), [fq] (KerfProcessor& p) { set (p, params::ceiling, 0.0f); set (p, params::split, 1.0f); set (p, params::splitFreq, (float) fq); }, 1.5, 1.0, &inB);
        std::printf ("crossover %3.0f Hz: split on vs split off %.1f dB, split on vs input %.1f dB (below 20 kHz %.1f dB)\n",
                     fq, nullDb (on, off), nullDb (on, inB), nullBelowDb (on, inB, fs, 20000.0));
    }

    {
        auto gen = [fs] (int n) { return 0.6 * std::sin (twoPi * 55.0 * n / fs) + 0.2 * std::sin (twoPi * 2500.0 * n / fs); };
        const auto off = runSignal (fs, gen, [] (KerfProcessor& p) { set (p, params::ceiling, 0.0f); }, 1.5, 1.0);
        const auto on = runSignal (fs, gen, [] (KerfProcessor& p) { set (p, params::ceiling, 0.0f); set (p, params::split, 1.0f); set (p, params::lowDrive, 12.0f); }, 1.5, 1.0);
        std::printf ("split working: 55 Hz -4.4 dBFS + 2.5 kHz, LOW DRIVE +12 dB, split on vs off differ by %.1f dB\n", nullDb (on, off));
    }

    std::printf ("\n== DELTA + wet = dry (MIX 100, OUTPUT 0, auto off, ceiling -0.3, drive +6 dB: DELTA is at input level) ==\n");
    for (int c = 0; c < 4; ++c)
    {
        auto loopGen = [] { auto l = std::make_shared<DrumLoop>(); return [l] (int) { return (double) l->next(); }; };
        // the wet output is at the driven level, DELTA at the input level: wet / drive + delta = input
        std::vector<double> in;
        const auto wet = runSignal (fs, loopGen(), [c] (KerfProcessor& p) { set (p, params::drive, 6.0f); set (p, params::output, -6.0f); set (p, params::circuit, (float) c); }, 3.0, 2.0, &in);
        const auto del = runSignal (fs, loopGen(), [c] (KerfProcessor& p) { set (p, params::drive, 6.0f); set (p, params::circuit, (float) c); set (p, params::delta, 1.0f); }, 3.0, 2.0);
        std::vector<double> sum (wet.size());
        double dE = 0.0, iE = 0.0;
        for (size_t i = 0; i < sum.size(); ++i) { sum[i] = wet[i] + del[i]; dE += del[i] * del[i]; iE += in[i] * in[i]; }
        std::printf ("%-5s: (wet x -6 dB) + delta vs input: %.1f dB full band, %.1f dB below 20 kHz  (delta level %.1f dB re input)\n",
                     circuitName[c], nullDb (sum, in), nullBelowDb (sum, in, fs, 20000.0), 10.0 * std::log10 (dE / iE + 1e-30));
    }

    std::printf ("\n== ceiling after downsampling + ceiling limiter: highest output sample re CEILING (drum loop + 808 loop, 48 kHz, 6 s) ==\n");
    for (int c = 0; c < 4; ++c)
        for (float drive : { 6.0f, 12.0f, 24.0f })
        {
            double worst = -200.0;
            for (int src = 0; src < 2; ++src)
            {
                auto dl = std::make_shared<DrumLoop>();
                auto l8 = std::make_shared<Loop808>();
                const auto y = runSignal (fs, [&] (int) { return src == 0 ? (double) dl->next() : (double) l8->next(); },
                                          [&] (KerfProcessor& p) { set (p, params::drive, drive); set (p, params::circuit, (float) c); set (p, params::ceiling, -0.3f); }, 6.0, 5.0);
                double pk = 0.0; for (double v : y) pk = std::max (pk, std::abs (v));
                worst = std::max (worst, 20.0 * std::log10 (pk) + 0.3);
            }
            std::printf ("%-5s drive +%2.0f dB: peak %+.2f dB re ceiling\n", circuitName[c], drive, worst);
        }

    std::printf ("\n== latency (samples at the host rate, also in bypass) ==\n");
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        auto p = makeProc (rate, 512, nullptr);
        std::vector<double> imp;
        const auto ir = runSignal (rate, [] (int n) { return n == 4096 ? 0.5 : 0.0; }, [] (KerfProcessor& q) { set (q, params::ceiling, 0.0f); }, 0.3, 0.3, &imp);
        size_t pk = 0, ipk = 0;
        for (size_t i = 0; i < ir.size(); ++i) if (std::abs (ir[i]) > std::abs (ir[pk])) pk = i;
        for (size_t i = 0; i < imp.size(); ++i) if (imp[i] > 0.1) ipk = i;
        std::printf ("%6.1f kHz: reported %d samples, impulse peak lands %+d samples off the compensated position\n", rate / 1000.0, p->getLatencySamples(), (int) pk - (int) ipk);
    }

    std::printf ("\n== CPU per instance (stereo, block 256, drum loop, drive +6 dB) ==\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int splitOn = 0; splitOn < 2; ++splitOn)
        {
            auto p = makeProc (rate, 256, [splitOn] (KerfProcessor& q) { set (q, params::drive, 6.0f); set (q, params::split, (float) splitOn); });
            sr = rate;
            DrumLoop loop;
            juce::AudioBuffer<float> buf (2, 256);
            juce::MidiBuffer midi;
            const int blocks = (int) (rate * 20.0 / 256.0);
            double total = 0.0;
            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < 256; ++i) { const float s = loop.next(); buf.setSample (0, i, s); buf.setSample (1, i, s * 0.95f); }
                const auto t0 = std::chrono::high_resolution_clock::now();
                p->processBlock (buf, midi);
                total += std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
            }
            std::printf ("%6.0f Hz, split %s: %.2f %% of one core\n", rate, splitOn ? "on " : "off", 100.0 * total / 20.0);
        }
    sr = 48000.0;
}

int audit()
{
    int fails = 0;
    auto check = [&] (const char* name, bool ok, const juce::String& info)
    {
        std::printf ("[%s] %-46s %s\n", ok ? "PASS" : "FAIL", name, info.toRawUTF8());
        if (! ok) ++fails;
    };

    // block-size independence
    {
        auto render = [] (bool varied)
        {
            auto p = makeProc (48000.0, 1024, [] (KerfProcessor& q) { set (q, params::drive, 9.0f); set (q, params::split, 1.0f); set (q, params::circuit, 2.0f); });
            juce::Random sizes (11);
            std::vector<float> out; int n = 0; juce::MidiBuffer midi;
            while (n < 48000)
            {
                const int b = varied ? 1 + sizes.nextInt (1024) : 512;
                juce::AudioBuffer<float> buf (2, b);
                for (int i = 0; i < b; ++i)
                {
                    const float s = 0.7f * (float) std::sin (0.02 * (n + i)) * (((n + i) / 6000) % 2 ? 1.0f : 0.15f);
                    buf.setSample (0, i, s); buf.setSample (1, i, s);
                }
                p->processBlock (buf, midi);
                for (int i = 0; i < b; ++i) out.push_back (buf.getSample (0, i));
                n += b;
            }
            return out;
        };
        const auto a = render (false), b = render (true);
        double d = 0.0; for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) d = std::max (d, (double) std::abs (a[i] - b[i]));
        check ("block-size independent", d < 1.0e-5, juce::String (20.0 * std::log10 (d + 1e-30), 1) + " dBFS max difference");
    }

    // NaN / inf on the input
    {
        auto p = makeProc (48000.0, 512, nullptr);
        juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
        buf.clear(); buf.setSample (0, 100, std::numeric_limits<float>::quiet_NaN()); buf.setSample (1, 200, std::numeric_limits<float>::infinity());
        p->processBlock (buf, midi);
        bool finite = true;
        for (int b = 0; b < 40; ++b)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) buf.setSample (c, i, 0.1f * (float) std::sin (0.1 * (b * 512 + i)));
            p->processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) finite = finite && std::isfinite (buf.getSample (c, i));
        }
        check ("recovers from NaN / inf input", finite && buf.getMagnitude (0, 512) > 0.05f, "");
        check ("meters stay finite", std::isfinite (p->meters.cutDb.load()) && std::isfinite (p->meters.outMs.load()), "");
    }

    // state round trip
    {
        KerfProcessor a, b;
        juce::Random r (9);
        for (auto* ap : a.getParameters()) ap->setValueNotifyingHost (r.nextFloat());
        juce::MemoryBlock st; a.getStateInformation (st); b.setStateInformation (st.getData(), (int) st.getSize());
        bool same = true; auto pa = a.getParameters(), pb = b.getParameters();
        for (int i = 0; i < pa.size(); ++i) same = same && pa[i]->getCurrentValueAsText() == pb[i]->getCurrentValueAsText();
        check ("state round trip", same, juce::String (pa.size()) + " parameters");
    }

    // bypass / MIX 0 null full band
    for (auto [name, id, value] : { std::tuple { "bypass nulls full band", params::bypass, 1.0f }, { "MIX 0 nulls full band", params::mix, 0.0f } })
        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            juce::Random rng (21);
            std::vector<double> in;
            const auto y = runSignal (fs, [&] (int) { return 0.25 * (rng.nextDouble() * 2.0 - 1.0); },
                                      [id = id, value = value] (KerfProcessor& p) { set (p, params::drive, 12.0f); set (p, id, value); }, 1.0, 0.5, &in);
            const double db = nullDb (y, in);
            check ((juce::String (name) + ", " + juce::String (juce::roundToInt (fs / 1000.0)) + " kHz").toRawUTF8(), db < -140.0, juce::String (db, 1) + " dB");
        }

    // below the knee the unit is level-exact
    {
        const auto y = runSignal (48000.0, [] (int n) { return 0.1 * std::sin (twoPi * 1000.0 * n / 48000.0); }, nullptr, 1.0, 0.5);
        const double g = 20.0 * std::log10 (goertzel (y, 1000.0, 48000.0) / 0.1);
        check ("unity at -20 dBFS (DIODE, knee 50)", std::abs (g) < 0.01, juce::String (g, 4) + " dB");
    }

    // ceiling holds inside the clipper: a 100 Hz sine (no downsampling overshoot) stays below the ceiling
    for (int c = 0; c < 4; ++c)
    {
        const auto y = runSignal (48000.0, [] (int n) { return 0.9 * std::sin (twoPi * 100.0 * n / 48000.0); },
                                  [c] (KerfProcessor& p) { set (p, params::drive, 18.0f); set (p, params::ceiling, -6.0f); set (p, params::circuit, (float) c); }, 1.0, 0.5);
        double pk = 0.0; for (double v : y) pk = std::max (pk, std::abs (v));
        const double db = 20.0 * std::log10 (pk);
        check ((juce::String ("ceiling -6 dBFS holds (100 Hz), ") + params::circuitNames[c]).toRawUTF8(), db <= -6.0 + 1.0e-6, juce::String (db, 4) + " dBFS");
    }

    // ceiling holds after the downsampling on real material (sample peak), every circuit, up to +24 dB drive
    {
        double worst = -200.0;
        for (int c = 0; c < 4; ++c)
            for (float drive : { 6.0f, 24.0f })
                for (int src = 0; src < 2; ++src)
                {
                    auto dl = std::make_shared<DrumLoop>();
                    auto l8 = std::make_shared<Loop808>();
                    const auto y = runSignal (48000.0, [&] (int) { return src == 0 ? (double) dl->next() : (double) l8->next(); },
                                              [&] (KerfProcessor& p) { set (p, params::drive, drive); set (p, params::circuit, (float) c); set (p, params::knee, 0.0f); }, 3.0, 2.5);
                    double pk = 0.0; for (double v : y) pk = std::max (pk, std::abs (v));
                    worst = std::max (worst, 20.0 * std::log10 (pk) + 0.3);
                }
        check ("ceiling holds after downsampling (loops, +24 dB)", worst <= 1.0e-6, juce::String (worst, 4) + " dB re ceiling");
    }

    // clicks: switch while a clipped tone plays; largest sample step vs the steady tone at either setting
    {
        auto maxJump = [] (const char* id, float a, float b, bool toggle)
        {
            auto p = makeProc (48000.0, 128, [&] (KerfProcessor& q) { set (q, params::drive, 9.0f); set (q, id, a); });
            juce::AudioBuffer<float> buf (2, 128); juce::MidiBuffer midi; float last = 0.0f, jump = 0.0f;
            for (int k = 0; k < 900; ++k)
            {
                if (toggle && k > 300 && k % 100 == 0) set (*p, id, k % 200 == 0 ? a : b);
                for (int i = 0; i < 128; ++i)
                {
                    const double t = (k * 128 + i) / 48000.0;
                    const float x = (float) (0.5 * std::sin (twoPi * 60.0 * t) + 0.2 * std::sin (twoPi * 220.0 * t));
                    buf.setSample (0, i, x); buf.setSample (1, i, x * 0.7f);
                }
                p->processBlock (buf, midi);
                for (int i = 0; i < 128; ++i)
                {
                    const float v = buf.getSample (0, i);
                    if (k > 200) jump = std::max (jump, std::abs (v - last));
                    last = v;
                }
            }
            return jump;
        };
        for (auto [name, id, a, b] : { std::tuple { "no click: circuit", params::circuit, 0.0f, 3.0f }, { "no click: split", params::split, 0.0f, 1.0f },
                                       { "no click: delta", params::delta, 0.0f, 1.0f }, { "no click: bypass", params::bypass, 0.0f, 1.0f },
                                       { "no click: knee", params::knee, 0.0f, 100.0f }, { "no click: mix", params::mix, 0.0f, 100.0f },
                                       { "no click: auto gain", params::autoGain, 0.0f, 1.0f }, { "no click: ceiling", params::ceiling, -12.0f, 0.0f },
                                       { "no click: low drive", params::lowDrive, -12.0f, 12.0f } })
        {
            const float base = std::max (maxJump (id, a, a, false), maxJump (id, b, b, false));
            const float j = maxJump (id, a, b, true);
            check (name, j < base * 1.25f, "jump " + juce::String (j / base, 2) + " x tone slope");
        }
    }

    // automation storm
    {
        auto p = makeProc (44100.0, 2048, nullptr);
        juce::Random r (77); juce::MidiBuffer midi; bool ok = true; float peak = 0.0f;
        for (int k = 0; k < 4000; ++k)
        {
            const int n = 1 + r.nextInt (2048);
            juce::AudioBuffer<float> buf (2, n);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) buf.setSample (c, i, 2.0f * (r.nextFloat() - 0.5f));
            for (auto* ap : p->getParameters()) if (r.nextInt (4) == 0) ap->setValue (r.nextFloat());
            p->processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const float v = buf.getSample (c, i); ok = ok && std::isfinite (v); peak = std::max (peak, std::abs (v)); }
        }
        check ("automation storm stays finite and bounded", ok && peak < 32.0f, "peak " + juce::String (20.0f * std::log10 (peak), 1) + " dBFS");
    }

    // mono
    {
        auto p = std::make_unique<KerfProcessor>();
        p->splashPending = false;
        p->setPlayConfigDetails (1, 1, 48000.0, 256);
        p->prepareToPlay (48000.0, 256);
        juce::AudioBuffer<float> buf (1, 256); juce::MidiBuffer midi; bool ok = true;
        for (int b = 0; b < 50; ++b)
        {
            for (int i = 0; i < 256; ++i) buf.setSample (0, i, 0.8f * (float) std::sin (0.05 * (b * 256 + i)));
            p->processBlock (buf, midi);
            for (int i = 0; i < 256; ++i) ok = ok && std::isfinite (buf.getSample (0, i));
        }
        check ("mono in / out", ok && buf.getMagnitude (0, 256) > 0.1f, "");
    }

    // silence
    {
        const auto y = runSignal (48000.0, [] (int) { return 0.0; }, [] (KerfProcessor& p) { set (p, params::drive, 24.0f); set (p, params::split, 1.0f); set (p, params::circuit, 2.0f); }, 1.0, 0.5);
        double m = 0.0; for (double v : y) m = std::max (m, std::abs (v));
        check ("silence in = silence out", m == 0.0, juce::String (m));
    }

    // A/B and presets
    {
        KerfProcessor p;
        set (p, params::drive, 3.0f);
        p.switchAB(); set (p, params::drive, 11.0f);
        p.switchAB();
        const float a = p.apvts.getRawParameterValue (params::drive)->load();
        juce::MemoryBlock st; p.getStateInformation (st);
        KerfProcessor q; q.setStateInformation (st.getData(), (int) st.getSize());
        q.switchAB();
        const float b = q.apvts.getRawParameterValue (params::drive)->load();
        check ("A/B keeps both settings across a session", std::abs (a - 3.0f) < 0.02f && std::abs (b - 11.0f) < 0.02f, juce::String (a, 2) + " / " + juce::String (b, 2));
        bool fresh = true;
        for (int i = 0; i < presets::count; ++i) { p.setCurrentProgram (i); fresh = fresh && ! p.isPresetModified() && p.getCurrentProgram() == i; }
        check ("factory programs load unmodified", fresh, juce::String (presets::count) + " programs");
    }
    std::printf ("\n%d check(s) failed\n", fails);
    return fails;
}

/** A/B WAVs: both sources through the clipper, the louder file of each pair turned down to the quieter one's RMS. */
void renderWav (const juce::File& outDir)
{
    struct Job { const char* name; int program; bool src808; };
    for (auto job : { Job { "808", 1, true }, Job { "drumbus", 7, false } })
    {
        auto p = makeProc (sr, block, nullptr);
        p->setCurrentProgram (job.program);
        const int total = (int) (sr * 8.0);
        juce::AudioBuffer<float> dry (2, total), wet (2, total);
        Loop808 l8; DrumLoop dl;
        for (int i = 0; i < total; ++i) { const float s = job.src808 ? l8.next() : dl.next(); dry.setSample (0, i, s); dry.setSample (1, i, s); }
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> buf (2, block);
        for (int pos = 0; pos + block <= total; pos += block)
        {
            for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, dry, c, pos, block);
            p->processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) wet.copyFrom (c, pos, buf, c, 0, block);
        }
        // align the clipped file to the dry one (plugin latency)
        const int lat = p->getLatencySamples();
        for (int c = 0; c < 2; ++c) { wet.copyFrom (c, 0, wet, c, lat, total - lat); wet.clear (c, total - lat, lat); }
        const float rd = dry.getRMSLevel (0, 0, total), rw = wet.getRMSLevel (0, 0, total);
        const float pd = dry.getMagnitude (0, 0, total), pw = wet.getMagnitude (0, 0, total);
        std::printf ("%s (program %s): dry RMS %.2f dBFS peak %.2f dBFS, clipped RMS %.2f dBFS peak %.2f dBFS, crest %.1f -> %.1f dB\n",
                     job.name, p->getProgramName (job.program).toRawUTF8(), 20 * std::log10 (rd), 20 * std::log10 (pd), 20 * std::log10 (rw), 20 * std::log10 (pw),
                     20 * std::log10 (pd / rd), 20 * std::log10 (pw / rw));
        if (rw > rd) { wet.applyGain (rd / rw); std::printf ("  clipped file turned down %.2f dB to match RMS\n", 20 * std::log10 (rd / rw)); }
        else { dry.applyGain (rw / rd); std::printf ("  dry file turned down %.2f dB to match RMS\n", 20 * std::log10 (rw / rd)); }
        writeWav (dry, outDir.getChildFile (juce::String ("kerf_") + job.name + "_dry.wav"), sr);
        writeWav (wet, outDir.getChildFile (juce::String ("kerf_") + job.name + "_clipped.wav"), sr);
    }
}
} // namespace

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();
    const juce::String opt = argc > 2 ? juce::String (argv[2]) : juce::String();

    if (opt == "--measure") { measure(); return 0; }
    if (opt == "--audit") return audit();
    if (opt == "--wav") { renderWav (outDir); return 0; }
    if (opt == "--presets")
    {
        for (int i = 0; i < presets::count; ++i)
        {
            auto p = makeProc (sr, block, nullptr);
            p->setCurrentProgram (i);
            DrumLoop loop;
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            double si = 0, so = 0, cut = 0, pk = 0;
            int n = 0;
            for (int b = 0; b < 60 * 6; ++b)
            {
                for (int k = 0; k < block; ++k) { const float s = loop.next(); buf.setSample (0, k, s); buf.setSample (1, k, s); }
                if (b >= 120) for (int k = 0; k < block; ++k) si += (double) buf.getSample (0, k) * buf.getSample (0, k);
                p->processBlock (buf, midi);
                if (b >= 120)
                {
                    for (int k = 0; k < block; ++k) { so += (double) buf.getSample (0, k) * buf.getSample (0, k); pk = std::max (pk, (double) std::abs (buf.getSample (0, k))); }
                    cut = std::max (cut, (double) p->meters.cutDb.exchange (0.0f));
                    ++n;
                }
            }
            const auto& f = presets::factory[i];
            std::printf ("%2d %-20s max cut %5.1f dB   level %+5.1f dB   peak %+6.2f dBFS = %+6.2f dB re ceiling+output   modified %d\n", i + 1, p->getProgramName (i).toRawUTF8(),
                         cut, 10.0 * std::log10 (so / si), 20.0 * std::log10 (pk), 20.0 * std::log10 (pk) - f.ceiling - f.output, (int) p->isPresetModified());
        }
        KerfProcessor p;
        p.setCurrentProgram (5);
        set (p, params::drive, 7.7f);
        const auto f = outDir.getChildFile ("roundtrip test.kerf");
        const bool saved = p.saveUserPreset (f);
        p.setCurrentProgram (0);
        const bool loaded = p.loadUserPreset (f);
        std::printf ("user preset: saved %d loaded %d name '%s' drive %.2f modified %d\n", (int) saved, (int) loaded,
                     p.getPresetDisplayName().toRawUTF8(), p.apvts.getRawParameterValue (params::drive)->load(), (int) p.isPresetModified());
        f.deleteFile();
        return 0;
    }

    KerfProcessor proc;
    proc.setPlayConfigDetails (2, 2, sr, block);
    proc.prepareToPlay (sr, block);

    if (opt == "--splash")
    {
        std::unique_ptr<KerfEditor> ed (static_cast<KerfEditor*> (proc.createEditor()));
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
        writeWav (wav, outDir.getChildFile ("splash.wav"), sr);
        return 0;
    }

    proc.splashPending = false;
    struct Shot { const char* name; int program; int meter; bool off; };
    const Shot shots[] = { { "cut", 1, 0, false }, { "out", 7, 1, false }, { "off", 0, 0, true } };
    for (auto& s : shots)
    {
        proc.setCurrentProgram (s.program);
        set (proc, params::meter, (float) s.meter);
        set (proc, params::bypass, s.off ? 1.0f : 0.0f);
        std::unique_ptr<KerfEditor> ed (static_cast<KerfEditor*> (proc.createEditor()));
        for (float ps : { 1.0f, 2.0f })
        {
            if (s.off && ps > 1.0f) continue;
            const auto t0 = std::chrono::high_resolution_clock::now();
            ed->prepareForSnapshot (ps);
            const double ms = std::chrono::duration<double, std::milli> (std::chrono::high_resolution_clock::now() - t0).count();
            Loop808 l8;
            DrumLoop dl;
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            for (int b = 0; b < (int) (2.6 * 60.0); ++b)
            {
                for (int i = 0; i < block; ++i) { const float v = s.program == 1 ? l8.next() : dl.next(); buf.setSample (0, i, v); buf.setSample (1, i, v * 0.97f); }
                proc.processBlock (buf, midi);
                ed->advanceForTest (1.0f / 60.0f);
            }
            writePng (ed->createComponentSnapshot (ed->getLocalBounds(), true, ps), outDir.getChildFile (juce::String ("kerf_") + s.name + (ps > 1.0f ? "_2x" : "") + ".png"));
            std::printf ("  static render at %.0fx: %.0f ms\n", ps, ms);
        }
    }
    return 0;
}
