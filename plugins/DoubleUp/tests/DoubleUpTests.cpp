#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "dsp/AllocTrace.h"
#include "dsp/FastMath.h"
#include "ui/IndexedImage.h"
#include "ui/ModeColorFx.h"
#include "ui/PixelScaler.h"

#include "BinaryData.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <vector>

namespace
{
int gFails = 0;

void check (bool ok, const char* expr, int line)
{
    if (! ok)
    {
        std::printf ("FAIL %d: %s\n", line, expr);
        ++gFails;
    }
}

void metric (const char* name, double value)
{
    std::printf ("METRIC %s %.8g\n", name, value);
}

#define CHECK(cond) check ((cond), #cond, __LINE__)

void* countedMalloc (std::size_t n)
{
    if (du::allocDepth > 0)
        du::allocHits.fetch_add (1, std::memory_order_relaxed);
    if (n == 0) n = 1;
    if (void* p = std::malloc (n))
        return p;
    throw std::bad_alloc();
}
} // namespace

void* operator new (std::size_t n) { return countedMalloc (n); }
void* operator new[] (std::size_t n) { return countedMalloc (n); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept
{
    if (du::allocDepth > 0) du::allocHits.fetch_add (1, std::memory_order_relaxed);
    return std::malloc (n == 0 ? 1 : n);
}
void* operator new[] (std::size_t n, const std::nothrow_t&) noexcept
{
    if (du::allocDepth > 0) du::allocHits.fetch_add (1, std::memory_order_relaxed);
    return std::malloc (n == 0 ? 1 : n);
}
void operator delete (void* p, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete[] (void* p, const std::nothrow_t&) noexcept { std::free (p); }

namespace
{
struct Runner
{
    DoubleUpAudioProcessor proc;
    Runner()
    {
        proc.setPlayConfigDetails (2, 2, 48000.0, 128);
        proc.prepareToPlay (48000.0, 128);
    }

    void render (const std::vector<float>& in, std::vector<float>& outL, std::vector<float>& outR)
    {
        const int n = (int) in.size();
        outL.assign ((size_t) n, 0.0f);
        outR.assign ((size_t) n, 0.0f);
        juce::MidiBuffer midi;
        int pos = 0;
        while (pos < n)
        {
            const int count = std::min (128, n - pos);
            juce::AudioBuffer<float> buffer (2, count);
            for (int i = 0; i < count; ++i)
            {
                buffer.setSample (0, i, in[(size_t) (pos + i)]);
                buffer.setSample (1, i, in[(size_t) (pos + i)]);
            }
            proc.processBlock (buffer, midi);
            for (int i = 0; i < count; ++i)
            {
                outL[(size_t) (pos + i)] = buffer.getSample (0, i);
                outR[(size_t) (pos + i)] = buffer.getSample (1, i);
            }
            pos += count;
        }
    }
};

std::vector<float> tone (float freq, float amp, int n, int sr = 48000)
{
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i)
        v[(size_t) i] = amp * std::sin (6.28318530718f * freq * (float) i / (float) sr);
    return v;
}

std::vector<float> noise (int n, uint32_t seed, float amp)
{
    std::vector<float> v ((size_t) n);
    uint32_t s = seed;
    for (int i = 0; i < n; ++i)
    {
        s = s * 1664525u + 1013904223u;
        v[(size_t) i] = amp * (((s >> 8) & 0xFFFF) / 32768.0f - 1.0f);
    }
    return v;
}

float maxAbsDiff (const std::vector<float>& a, const std::vector<float>& b, int from)
{
    float m = 0.0f;
    for (int i = from; i < (int) a.size(); ++i)
        m = std::max (m, std::abs (a[(size_t) i] - b[(size_t) i]));
    return m;
}

float rmsRange (const std::vector<float>& x, int from, int to)
{
    double s = 0.0;
    int n = 0;
    for (int i = from; i < to; ++i)
    {
        const double v = x[(size_t) i];
        s += v * v;
        ++n;
    }
    return n > 0 ? (float) std::sqrt (s / n) : 0.0f;
}

double goertzel (const std::vector<float>& x, int from, int to, double freq, double sr)
{
    const double w = 6.283185307179586 * freq / sr;
    const double coeff = 2.0 * std::cos (w);
    double s0 = 0.0, s1 = 0.0, s2 = 0.0;
    for (int i = from; i < to; ++i)
    {
        s0 = (double) x[(size_t) i] + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return s1 * s1 + s2 * s2 - coeff * s1 * s2;
}

void settleDefaults (Runner& r)
{
    auto z = noise (12000, 1u, 0.0f);
    std::vector<float> a, b;
    r.render (z, a, b);
}

void testLatency()
{
    Runner r;
    metric ("latency_samples", r.proc.getLatencySamples());
    CHECK (r.proc.getLatencySamples() == 0);
    CHECK (r.proc.getName() == "DOUBLE UP");
    auto supports = [&] (juce::AudioChannelSet in, juce::AudioChannelSet out)
    {
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (in);
        layout.outputBuses.add (out);
        return r.proc.isBusesLayoutSupported (layout);
    };
    CHECK (supports (juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo()));
    CHECK (supports (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()));
    CHECK (supports (juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono()));
    CHECK (! supports (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono()));
}

void testNull()
{
    const auto input = tone (440.0f, 0.45f, 24000);
    const int skip = 8000;
    auto runCase = [&] (const char* name, auto setup)
    {
        Runner r;
        setup (r);
        std::vector<float> l, right;
        r.render (input, l, right);
        const float d = std::max (maxAbsDiff (l, input, skip), maxAbsDiff (right, input, skip));
        metric (name, d);
        CHECK (d < 1.0e-6f);
    };
    runCase ("null_bypass", [] (Runner& r) { r.proc.setPlain (du::idBypass, 1.0f); });
    runCase ("null_mix", [] (Runner& r) { r.proc.setPlain (du::idMix, 0.0f); });
    runCase ("null_double", [] (Runner& r) { r.proc.setPlain (du::idDouble, 0.0f); });
}

void testDoubleLevel()
{
    const auto input = noise (36000, 99u, 0.18f);
    const float settings[] = { 0, 25, 50, 75, 100 };
    float levels[5] {};
    for (int i = 0; i < 5; ++i)
    {
        Runner r;
        r.proc.setKillDry (true);
        r.proc.setPlain (du::idDouble, settings[i]);
        r.proc.setPlain (du::idMix, 100.0f);
        r.proc.setPlain (du::idVoices, 70.0f);
        r.proc.setPlain (du::idWidth, 40.0f);
        r.proc.setPlain (du::idOct, 0.0f);
        std::vector<float> l, right;
        r.render (input, l, right);
        levels[i] = rmsRange (l, 12000, 36000);
        char name[32];
        std::snprintf (name, sizeof (name), "double_rms_%d", (int) settings[i]);
        metric (name, levels[i]);
    }
    for (int i = 1; i < 5; ++i)
        CHECK (levels[i] > levels[i - 1] * 1.02f);
}

void testWidth()
{
    const auto input = noise (48000, 7u, 0.22f);
    Runner narrow;
    narrow.proc.setPlain (du::idWidth, 0.0f);
    narrow.proc.setPlain (du::idDouble, 80.0f);
    narrow.proc.setPlain (du::idMix, 100.0f);
    narrow.proc.setPlain (du::idVoices, 80.0f);
    std::vector<float> l, r;
    narrow.render (input, l, r);
    float maxDiff = 0.0f;
    for (int i = 8000; i < (int) l.size(); ++i)
        maxDiff = std::max (maxDiff, std::abs (l[(size_t) i] - r[(size_t) i]));
    metric ("width0_maxdiff", maxDiff);
    CHECK (maxDiff < 1.0e-6f);

    Runner wide;
    wide.proc.setPlain (du::idWidth, 100.0f);
    wide.proc.setPlain (du::idDouble, 80.0f);
    wide.proc.setPlain (du::idMix, 100.0f);
    wide.proc.setPlain (du::idVoices, 100.0f);
    wide.proc.setPlain (du::idMode, 0.0f);
    wide.render (input, l, r);
    double side = 0.0, ll = 0.0, rr = 0.0, lr = 0.0, mono = 0.0, dry = 0.0;
    int n = 0;
    for (int i = 12000; i < (int) l.size(); ++i)
    {
        const double a = l[(size_t) i];
        const double b = r[(size_t) i];
        side += (a - b) * (a - b);
        ll += a * a; rr += b * b; lr += a * b;
        const double m = 0.5 * (a + b);
        mono += m * m;
        const double d = input[(size_t) i];
        dry += d * d;
        ++n;
    }
    const float sideRms = (float) std::sqrt (side / n);
    const float sideDb = 20.0f * std::log10 (std::max (sideRms, 1.0e-12f));
    const double corr = lr / std::sqrt (ll * rr + 1.0e-30);
    const float monoRms = (float) std::sqrt (mono / n);
    const float dryRms = (float) std::sqrt (dry / n);
    const float lossDb = 20.0f * std::log10 (std::max (monoRms, 1.0e-12f) / std::max (dryRms, 1.0e-12f));
    metric ("width100_side_db", sideDb);
    metric ("width100_corr", corr);
    metric ("mono_loss_db", lossDb);
    CHECK (sideDb > -18.0f);
    CHECK (corr < 0.85);
    CHECK (lossDb >= -1.5f);
}

float centroidMs (Runner& r, float tight)
{
    r.proc.setKillDry (true);
    r.proc.setPlain (du::idDouble, 100.0f);
    r.proc.setPlain (du::idMix, 100.0f);
    r.proc.setPlain (du::idTight, tight);
    r.proc.setPlain (du::idVoices, 30.0f);
    r.proc.setPlain (du::idWidth, 0.0f);
    r.proc.setPlain (du::idOct, 0.0f);
    r.proc.setPlain (du::idTone, 50.0f);
    r.proc.setPlain (du::idAir, 0.0f);
    r.proc.setPlain (du::idMode, 0.0f);
    std::vector<float> warm (16000, 0.0f), l, right;
    r.render (warm, l, right);
    std::vector<float> burst (16000, 0.0f);
    for (int i = 0; i < 24; ++i)
    {
        const float w = 0.5f - 0.5f * std::cos (6.28318530718f * (float) i / 23.0f);
        burst[(size_t) i] = 0.9f * w * std::sin (6.28318530718f * 1000.0f * (float) i / 48000.0f);
    }
    r.render (burst, l, right);
    double num = 0.0, den = 0.0;
    for (int i = 0; i < (int) l.size(); ++i)
    {
        const double e = (double) l[(size_t) i] * (double) l[(size_t) i];
        num += e * (double) i;
        den += e;
    }
    CHECK (den > 1.0e-8);
    return den > 0.0 ? (float) ((num / den) / 48000.0 * 1000.0) : 0.0f;
}

void testTight()
{
    Runner a, b, c;
    const float c100 = centroidMs (a, 100.0f);
    const float c50 = centroidMs (b, 50.0f);
    const float c0 = centroidMs (c, 0.0f);
    metric ("tight_centroid_100", c100);
    metric ("tight_centroid_50", c50);
    metric ("tight_centroid_0", c0);
    CHECK (c100 < 12.0f);
    CHECK (c0 > 20.0f);
    CHECK (c100 < c50 && c50 < c0);
}

void testTone()
{
    std::vector<float> input (36000);
    for (int i = 0; i < (int) input.size(); ++i)
    {
        const float t = (float) i / 48000.0f;
        input[(size_t) i] = 0.12f * (std::sin (6.28318530718f * 250.0f * t)
                                    + std::sin (6.28318530718f * 2200.0f * t)
                                    + std::sin (6.28318530718f * 3000.0f * t)
                                    + std::sin (6.28318530718f * 4000.0f * t));
    }
    auto rel = [&] (float toneValue)
    {
        Runner r;
        r.proc.setKillDry (true);
        r.proc.setPlain (du::idDouble, 100.0f);
        r.proc.setPlain (du::idMix, 100.0f);
        r.proc.setPlain (du::idTone, toneValue);
        r.proc.setPlain (du::idAir, 0.0f);
        r.proc.setPlain (du::idWidth, 0.0f);
        r.proc.setPlain (du::idOct, 0.0f);
        r.proc.setPlain (du::idVoices, 40.0f);
        std::vector<float> l, right;
        r.render (input, l, right);
        const int a = 12000, b = 32000;
        const double low = goertzel (l, a, b, 250.0, 48000.0);
        const double high = goertzel (l, a, b, 2200.0, 48000.0)
                          + goertzel (l, a, b, 3000.0, 48000.0)
                          + goertzel (l, a, b, 4000.0, 48000.0);
        return 10.0 * std::log10 ((high + 1.0e-20) / (low + 1.0e-20));
    };
    const double dark = rel (0.0f);
    const double bright = rel (100.0f);
    metric ("tone_delta_db", bright - dark);
    CHECK (bright - dark >= 6.0);
}

float gainDb (float freq, float amp, float air)
{
    const int n = 24000;
    auto input = tone (freq, amp, n);
    Runner r;
    r.proc.setKillDry (true);
    r.proc.setPlain (du::idDouble, 100.0f);
    r.proc.setPlain (du::idMix, 100.0f);
    r.proc.setPlain (du::idAir, air);
    r.proc.setPlain (du::idTone, 50.0f);
    r.proc.setPlain (du::idWidth, 0.0f);
    r.proc.setPlain (du::idOct, 0.0f);
    r.proc.setPlain (du::idVoices, 35.0f);
    r.proc.setPlain (du::idMode, 0.0f);
    std::vector<float> l, right;
    r.render (input, l, right);
    const float out = rmsRange (l, 8000, n);
    return 20.0f * std::log10 (std::max (out, 1.0e-12f) / amp);
}

void testDeEsser()
{
    const float g7 = gainDb (7000.0f, 0.501f, 100.0f);
    const float g10 = gainDb (10000.0f, 0.02f, 100.0f);
    metric ("deess_7k_db", g7);
    metric ("deess_10k_db", g10);
    metric ("deess_delta_db", g10 - g7);
    CHECK (g10 - g7 >= 3.0f);
}

void testOctave()
{
    auto input = tone (220.0f, 0.25f, 36000);
    auto band = [&] (float oct, double freq)
    {
        Runner r;
        r.proc.setKillDry (true);
        r.proc.setPlain (du::idDouble, 100.0f);
        r.proc.setPlain (du::idMix, 100.0f);
        r.proc.setPlain (du::idOct, oct);
        r.proc.setPlain (du::idWidth, 20.0f);
        r.proc.setPlain (du::idVoices, 40.0f);
        r.proc.setPlain (du::idTone, 50.0f);
        r.proc.setPlain (du::idAir, 0.0f);
        std::vector<float> l, right;
        r.render (input, l, right);
        return goertzel (l, 16000, 32000, freq, 48000.0);
    };
    const double subOff = band (0.0f, 110.0);
    const double subOn = band (-100.0f, 110.0);
    const double upOff = band (0.0f, 440.0);
    const double upOn = band (100.0f, 440.0);
    const double subDb = 10.0 * std::log10 ((subOn + 1.0e-20) / (subOff + 1.0e-20));
    const double upDb = 10.0 * std::log10 ((upOn + 1.0e-20) / (upOff + 1.0e-20));
    metric ("oct_sub_delta_db", subDb);
    metric ("oct_up_delta_db", upDb);
    CHECK (subDb >= 10.0);
    CHECK (upDb >= 6.0);
}

void testLimiterAndAlloc()
{
    Runner r;
    r.proc.setPlain (du::idIn, 12.0f);
    r.proc.setPlain (du::idOut, 12.0f);
    r.proc.setPlain (du::idDouble, 100.0f);
    r.proc.setPlain (du::idOct, -100.0f);
    r.proc.setPlain (du::idMix, 100.0f);
    r.proc.setPlain (du::idVoices, 100.0f);
    r.proc.setPlain (du::idAir, 80.0f);
    auto input = noise (24000, 3u, 0.95f);
    std::vector<float> l, right;
    r.render (input, l, right);
    float peak = 0.0f;
    bool finite = true;
    for (float s : l)
    {
        if (! std::isfinite (s)) finite = false;
        peak = std::max (peak, std::abs (s));
    }
    for (float s : right)
    {
        if (! std::isfinite (s)) finite = false;
        peak = std::max (peak, std::abs (s));
    }
    metric ("peak_dbfs", 20.0 * std::log10 (std::max (peak, 1.0e-12f)));
    CHECK (finite);
    CHECK (peak <= 1.0f);

    du::allocHits.store (0);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer (2, 128);
    for (int i = 0; i < 128; ++i)
    {
        buffer.setSample (0, i, 0.1f);
        buffer.setSample (1, i, 0.1f);
    }
    r.proc.processBlock (buffer, midi);
    du::allocHits.store (0);
    const int blocks = 48000 * 10 / 128;
    for (int b = 0; b < blocks; ++b)
    {
        const float p = (float) (b % 100);
        r.proc.setPlain (du::idDouble, p);
        r.proc.setPlain (du::idTight, 100.0f - p);
        r.proc.setPlain (du::idWidth, (float) ((b * 3) % 100));
        r.proc.setPlain (du::idVoices, (float) ((b * 7) % 100));
        r.proc.setPlain (du::idTone, (float) ((b * 5) % 100));
        r.proc.setPlain (du::idAir, (float) ((b * 11) % 100));
        r.proc.setPlain (du::idMode, (b / 20) % 2 == 0 ? 0.0f : 1.0f);
        r.proc.setPlain (du::idOct, (float) ((b % 200) - 100));
        r.proc.setPlain (du::idMix, (float) ((b * 13) % 101));
        r.proc.processBlock (buffer, midi);
    }
    const int hits = du::allocHits.load();
    metric ("allocs", hits);
    CHECK (hits == 0);
}

void testStateAndPresets()
{
    Runner r;
    CHECK (r.proc.getNumPrograms() == 12);
    r.proc.setPlain (du::idDouble, 42.0f);
    r.proc.setPlain (du::idOct, -33.0f);
    r.proc.setPlain (du::idMode, 1.0f);
    r.proc.setKillDry (true);
    r.proc.uiScale.store (4);
    r.proc.animate.store (false);
    r.proc.modeFx.store (false);
    juce::MemoryBlock block;
    r.proc.getStateInformation (block);
    Runner r2;
    r2.proc.setStateInformation (block.getData(), (int) block.getSize());
    CHECK (std::abs (r2.proc.getPlain (du::idDouble) - 42.0f) < 0.15f);
    CHECK (std::abs (r2.proc.getPlain (du::idOct) - (-33.0f)) < 0.15f);
    CHECK (r2.proc.getPlain (du::idMode) >= 0.5f);
    CHECK (r2.proc.getKillDry());
    CHECK (r2.proc.uiScale.load() == 4);
    CHECK (! r2.proc.animate.load());
    CHECK (! r2.proc.modeFx.load());

    const char junk[] = "this is not xml";
    r2.proc.setStateInformation (junk, (int) sizeof (junk));
    r2.proc.setStateInformation (nullptr, 0);
    r2.proc.setStateInformation (junk, 0);
    std::vector<float> l, right;
    r2.render (tone (220.0f, 0.2f, 2000), l, right);
    CHECK (std::isfinite (l[100]));

    r.proc.setCurrentProgram (0);
    CHECK (std::abs (r.proc.getPlain (du::idDouble) - 65.0f) < 0.2f);
    CHECK (std::abs (r.proc.getPlain (du::idTight) - 82.0f) < 0.2f);
    r.proc.setCurrentProgram (10);
    CHECK (r.proc.getKillDry());
    CHECK (r.proc.getProgramName (10) == "Send Bus 100% Wet");
    r.proc.setCurrentProgram (11);
    CHECK (std::abs (r.proc.getPlain (du::idOut) - 0.5f) < 0.2f);
    CHECK (r.proc.getProgramName (11) == "n-f.pro Signature Vocal");
    for (int i = 0; i < 12; ++i)
        CHECK (r.proc.getProgramName (i).isNotEmpty());
}

int countHighlights (const du::IndexedImage& img)
{
    int n = 0;
    for (auto v : img.idx)
        if (v == 10 || v == 11 || v == 14 || v == 15 || v == 17)
            ++n;
    return n;
}

void testAssetsAndUi()
{
    CHECK (du::doubleToLevel (0.0f) == 0);
    CHECK (du::doubleToLevel (4.0f) == 0);
    CHECK (du::doubleToLevel (5.0f) == 1);
    CHECK (du::doubleToLevel (100.0f) == 10);
    CHECK (du::doubleToLevel (15.0f) == 2);

    uint8_t lut[18];
    du::ModeColorFx::buildLut (lut, false, false, false);
    CHECK (lut[15] == 15);
    du::ModeColorFx::buildLut (lut, true, false, false);
    CHECK (lut[15] == 8);
    CHECK (lut[14] == 7);
    CHECK (lut[13] == 6);
    CHECK (lut[17] == 10);
    du::ModeColorFx::buildLut (lut, false, true, false);
    CHECK (lut[11] == 10);
    CHECK (lut[15] == 14);
    du::ModeColorFx::buildLut (lut, false, false, true);
    CHECK (lut[10] == 11);
    CHECK (lut[7] == 10);

    struct SceneBlob { const char* data; int size; };
    const SceneBlob frames[11][3] = {
        { { DoubleUpData::double_000_f0_png, DoubleUpData::double_000_f0_pngSize }, { DoubleUpData::double_000_f1_png, DoubleUpData::double_000_f1_pngSize }, { DoubleUpData::double_000_f2_png, DoubleUpData::double_000_f2_pngSize } },
        { { DoubleUpData::double_010_f0_png, DoubleUpData::double_010_f0_pngSize }, { DoubleUpData::double_010_f1_png, DoubleUpData::double_010_f1_pngSize }, { DoubleUpData::double_010_f2_png, DoubleUpData::double_010_f2_pngSize } },
        { { DoubleUpData::double_020_f0_png, DoubleUpData::double_020_f0_pngSize }, { DoubleUpData::double_020_f1_png, DoubleUpData::double_020_f1_pngSize }, { DoubleUpData::double_020_f2_png, DoubleUpData::double_020_f2_pngSize } },
        { { DoubleUpData::double_030_f0_png, DoubleUpData::double_030_f0_pngSize }, { DoubleUpData::double_030_f1_png, DoubleUpData::double_030_f1_pngSize }, { DoubleUpData::double_030_f2_png, DoubleUpData::double_030_f2_pngSize } },
        { { DoubleUpData::double_040_f0_png, DoubleUpData::double_040_f0_pngSize }, { DoubleUpData::double_040_f1_png, DoubleUpData::double_040_f1_pngSize }, { DoubleUpData::double_040_f2_png, DoubleUpData::double_040_f2_pngSize } },
        { { DoubleUpData::double_050_f0_png, DoubleUpData::double_050_f0_pngSize }, { DoubleUpData::double_050_f1_png, DoubleUpData::double_050_f1_pngSize }, { DoubleUpData::double_050_f2_png, DoubleUpData::double_050_f2_pngSize } },
        { { DoubleUpData::double_060_f0_png, DoubleUpData::double_060_f0_pngSize }, { DoubleUpData::double_060_f1_png, DoubleUpData::double_060_f1_pngSize }, { DoubleUpData::double_060_f2_png, DoubleUpData::double_060_f2_pngSize } },
        { { DoubleUpData::double_070_f0_png, DoubleUpData::double_070_f0_pngSize }, { DoubleUpData::double_070_f1_png, DoubleUpData::double_070_f1_pngSize }, { DoubleUpData::double_070_f2_png, DoubleUpData::double_070_f2_pngSize } },
        { { DoubleUpData::double_080_f0_png, DoubleUpData::double_080_f0_pngSize }, { DoubleUpData::double_080_f1_png, DoubleUpData::double_080_f1_pngSize }, { DoubleUpData::double_080_f2_png, DoubleUpData::double_080_f2_pngSize } },
        { { DoubleUpData::double_090_f0_png, DoubleUpData::double_090_f0_pngSize }, { DoubleUpData::double_090_f1_png, DoubleUpData::double_090_f1_pngSize }, { DoubleUpData::double_090_f2_png, DoubleUpData::double_090_f2_pngSize } },
        { { DoubleUpData::double_100_f0_png, DoubleUpData::double_100_f0_pngSize }, { DoubleUpData::double_100_f1_png, DoubleUpData::double_100_f1_pngSize }, { DoubleUpData::double_100_f2_png, DoubleUpData::double_100_f2_pngSize } }
    };

    int prev[3] = { -1, -1, -1 };
    for (int level = 0; level < 11; ++level)
    {
        du::IndexedImage decoded[3];
        for (int f = 0; f < 3; ++f)
        {
            decoded[f] = du::IndexedImage::decode (frames[level][f].data, frames[level][f].size);
            CHECK (decoded[f].w == 224 && decoded[f].h == 88);
            bool opaque = true;
            bool palette = true;
            for (auto v : decoded[f].idx)
            {
                if (v == 255) opaque = false;
                if (v > 17 && v != 255) palette = false;
            }
            CHECK (opaque);
            CHECK (palette);
            const int c = countHighlights (decoded[f]);
            CHECK (c > prev[f]);
            prev[f] = c;
        }
        CHECK (decoded[0].idx != decoded[1].idx);
        CHECK (decoded[0].idx != decoded[2].idx);
        CHECK (decoded[1].idx != decoded[2].idx);
        if (level == 0) { metric ("highlight_000_f0", prev[0]); CHECK (prev[0] == 129); }
        if (level == 10) { metric ("highlight_100_f0", prev[0]); CHECK (prev[0] == 1540); }
    }

    auto frame = du::IndexedImage::decode (DoubleUpData::ui_frame_png, DoubleUpData::ui_frame_pngSize);
    CHECK (frame.w == 260 && frame.h == 200);
    int trans = 0, outside = 0;
    for (int y = 0; y < frame.h; ++y)
        for (int x = 0; x < frame.w; ++x)
        {
            const bool hole = x >= 18 && x <= 241 && y >= 28 && y <= 115;
            if (frame.at (x, y) == 255)
            {
                ++trans;
                if (! hole) ++outside;
            }
        }
    metric ("frame_transparent", trans);
    CHECK (trans == 19700);
    CHECK (outside == 0);

    juce::Image probe (juce::Image::ARGB, 1, 1, true);
    {
        juce::Image::BitmapData bmp (probe, juce::Image::BitmapData::writeOnly);
        du::PixelScaler::writePixel (bmp, 0, 0, du::kArgb[15]);
    }
    const auto probed = probe.getPixelAt (0, 0);
    CHECK (probed.getRed() == 0xE6 && probed.getGreen() == 0xB4 && probed.getBlue() == 0x50);

    Runner host;
    host.proc.uiScale.store (2);
    host.proc.setPlain (du::idDouble, 100.0f);
    host.proc.animate.store (false);
    std::unique_ptr<juce::AudioProcessorEditor> editor (host.proc.createEditor());
    CHECK (editor != nullptr);
    CHECK (editor->getWidth() == 520 && editor->getHeight() == 400);
    auto* view = dynamic_cast<DoubleUpAudioProcessorEditor*> (editor.get());
    CHECK (view != nullptr);
    const int level = view->displayedLevel();
    const int frameIndex = view->displayedFrame();
    metric ("editor_level", level);
    metric ("editor_frame", frameIndex);
    CHECK (level == du::doubleToLevel (std::round (100.0f * 0.35f)));
    CHECK (frameIndex == 0);

    const auto& scene = frames[level][frameIndex];
    auto sceneImg = du::IndexedImage::decode (scene.data, scene.size);
    int sx = -1, sy = -1;
    for (int y = 0; y < sceneImg.h && sx < 0; ++y)
        for (int x = 0; x < sceneImg.w; ++x)
            if (sceneImg.at (x, y) == 15 && frame.at (18 + x, 28 + y) == 255)
            {
                sx = x; sy = y; break;
            }
    CHECK (sx >= 0);
    auto shoot = [&]()
    {
        juce::Image snap (juce::Image::ARGB, editor->getWidth(), editor->getHeight(), true);
        juce::Graphics g (snap);
        editor->paintEntireComponent (g, false);
        return snap;
    };
    auto snap = shoot();
    const int px = (18 + sx) * 2;
    const int py = (28 + sy) * 2;
    auto c0 = snap.getPixelAt (px, py);
    CHECK (c0.getRed() == 0xE6 && c0.getGreen() == 0xB4 && c0.getBlue() == 0x50);

    host.proc.setPlain (du::idMode, 1.0f);
    editor->repaint();
    snap = shoot();
    auto c1 = snap.getPixelAt (px, py);
    CHECK (c1.getRed() == 0xBC && c1.getGreen() == 0xC2 && c1.getBlue() == 0xCE);

    auto* booth = editor->findChildWithID ("booth");
    CHECK (booth != nullptr);
    if (booth != nullptr)
    {
        juce::MouseEvent ev (juce::Desktop::getInstance().getMainMouseSource(),
                             juce::Point<float> (40.0f, 30.0f),
                             juce::ModifierKeys::leftButtonModifier,
                             1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                             booth, booth,
                             juce::Time::getCurrentTime(),
                             juce::Point<float> (40.0f, 30.0f),
                             juce::Time::getCurrentTime(),
                             1, false);
        booth->mouseDown (ev);
    }
    std::vector<float> silence (24000, 0.0f), ol, orr;
    host.render (silence, ol, orr);
    const float phrase = rmsRange (ol, 2000, 20000);
    metric ("vocal_test_rms", phrase);
    CHECK (phrase > 0.01f);
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::printf ("DOUBLE UP tests\n");
    testLatency();
    testNull();
    testDoubleLevel();
    testWidth();
    testTight();
    testTone();
    testDeEsser();
    testOctave();
    testLimiterAndAlloc();
    testStateAndPresets();
    testAssetsAndUi();
    std::printf (gFails == 0 ? "ALL TESTS PASSED\n" : "TESTS FAILED %d\n", gFails);
    return gFails == 0 ? 0 : 1;
}
