#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "dsp/FastMath.h"
#include "ui/HeatMapping.h"
#include "ui/PaletteSwap.h"
#include "ui/SpriteBank.h"

#include <BinaryData.h>

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <new>
#include <string>
#include <vector>

#define NOMINMAX
#include <windows.h>
#include <psapi.h>

namespace
{

std::atomic<int> gAllocs { 0 };
std::atomic<bool> gArm { false };
std::atomic<int> gDepth { 0 };
thread_local bool gCountAlloc = false;

void noteAlloc() noexcept
{
    if (gDepth.fetch_add (1, std::memory_order_relaxed) > 0)
    {
        gDepth.fetch_sub (1, std::memory_order_relaxed);
        return;
    }

    if (gArm.load (std::memory_order_relaxed) && gCountAlloc)
        gAllocs.fetch_add (1, std::memory_order_relaxed);

    gDepth.fetch_sub (1, std::memory_order_relaxed);
}

int gFails = 0;

void fail (const std::string& message)
{
    std::cout << "FAIL " << message << "\n";
    ++gFails;
}

void check (bool ok, const std::string& message)
{
    if (! ok)
        fail (message);
}

bool envExists (const char* name)
{
    char* value = nullptr;
    size_t length = 0;
    if (_dupenv_s (&value, &length, name) != 0 || value == nullptr)
        return false;
    std::free (value);
    return true;
}

float paramOf (BoilinAudioProcessor& proc, const char* id)
{
    if (auto* raw = proc.apvts.getRawParameterValue (id))
        return raw->load();
    return -999.0f;
}

void setParam (BoilinAudioProcessor& proc, const char* id, float value)
{
    proc.setPlainParam (id, value);
}

struct Rig
{
    BoilinAudioProcessor proc;

    void prepare (double sampleRate, int block, int channels)
    {
        proc.setPlayConfigDetails (channels, channels, sampleRate, block);
        proc.prepareToPlay (sampleRate, block);
    }

    void process (juce::AudioBuffer<float>& buffer)
    {
        juce::MidiBuffer midi;
        proc.processBlock (buffer, midi);
    }
};

void fillSine (juce::AudioBuffer<float>& buffer, double sampleRate, float amplitude, float freq, float phaseRight)
{
    constexpr float pi = 3.14159265358979323846f;
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const float t = (float) i / (float) sampleRate;
        buffer.setSample (0, i, amplitude * std::sin (2.0f * pi * freq * t));
        if (buffer.getNumChannels() > 1)
            buffer.setSample (1, i, amplitude * std::sin (2.0f * pi * freq * t + phaseRight));
    }
}

void fillPink (juce::AudioBuffer<float>& buffer, uint32_t seed, float peak)
{
    float b0 = 0.0f, b1 = 0.0f, b2 = 0.0f;
    uint32_t state = seed;
    std::vector<float> mono ((size_t) buffer.getNumSamples());
    float found = 1.0e-8f;
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        state = state * 1664525u + 1013904223u;
        const float white = ((int) (state & 0x00FFFFFFu) / 8388608.0f) - 1.0f;
        b0 = 0.99765f * b0 + white * 0.0990460f;
        b1 = 0.96300f * b1 + white * 0.2965164f;
        b2 = 0.57000f * b2 + white * 1.0526913f;
        mono[(size_t) i] = b0 + b1 + b2 + white * 0.1848f;
        found = std::max (found, std::abs (mono[(size_t) i]));
    }

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        const float sign = ch == 0 ? 1.0f : -1.0f;
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            buffer.setSample (ch, i, sign * mono[(size_t) i] / found * peak);
    }
}

void fillWhite (juce::AudioBuffer<float>& buffer, uint32_t seed, float rmsTarget)
{
    uint32_t state = seed;
    double energy = 0.0;
    const int n = buffer.getNumSamples();
    std::vector<float> mono ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        state = state * 1664525u + 1013904223u;
        const float white = ((int) (state & 0x00FFFFFFu) / 8388608.0f) - 1.0f;
        mono[(size_t) i] = white;
        energy += (double) white * (double) white;
    }

    const float current = (float) std::sqrt (energy / (double) n);
    const float gain = rmsTarget / std::max (current, 1.0e-12f);
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        const float sign = ch == 0 ? 1.0f : -1.0f;
        for (int i = 0; i < n; ++i)
            buffer.setSample (ch, i, sign * mono[(size_t) i] * gain);
    }
}

double rmsDiff (const juce::AudioBuffer<float>& out, const juce::AudioBuffer<float>& in, int delay)
{
    double energy = 0.0;
    int count = 0;
    const int n = out.getNumSamples();
    for (int ch = 0; ch < out.getNumChannels(); ++ch)
    {
        for (int i = 0; i < n; ++i)
        {
            const int src = i - delay;
            const float expected = src >= 0 ? in.getSample (ch, src) : 0.0f;
            const double d = (double) out.getSample (ch, i) - (double) expected;
            energy += d * d;
            ++count;
        }
    }
    return count > 0 ? std::sqrt (energy / (double) count) : 0.0;
}

double rmsOf (const juce::AudioBuffer<float>& buffer, int start, int end)
{
    double energy = 0.0;
    int count = 0;
    start = std::max (0, start);
    end = std::min (buffer.getNumSamples(), end);
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        for (int i = start; i < end; ++i)
        {
            const double s = buffer.getSample (ch, i);
            energy += s * s;
            ++count;
        }
    return count > 0 ? std::sqrt (energy / (double) count) : 0.0;
}

double toDb (double amplitude)
{
    if (amplitude <= 1.0e-20)
        return -400.0;
    return 20.0 * std::log10 (amplitude);
}

float peakOf (const juce::AudioBuffer<float>& buffer)
{
    float peak = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        peak = std::max (peak, buffer.getMagnitude (ch, 0, buffer.getNumSamples()));
    return peak;
}

bool finiteAndNoDenormals (const juce::AudioBuffer<float>& buffer)
{
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        const auto* data = buffer.getReadPointer (ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float y = data[i];
            if (! std::isfinite (y))
                return false;
            if (y != 0.0f && std::abs (y) < 1.0e-30f)
                return false;
        }
    }
    return true;
}

int impulsePeak (const juce::AudioBuffer<float>& buffer)
{
    int index = 0;
    float best = 0.0f;
    const auto* data = buffer.getReadPointer (0);
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const float a = std::abs (data[i]);
        if (a > best)
        {
            best = a;
            index = i;
        }
    }
    return index;
}

void neutral (BoilinAudioProcessor& proc)
{
    setParam (proc, "heat", 0.0f);
    setParam (proc, "color", 50.0f);
    setParam (proc, "inGain", 0.0f);
    setParam (proc, "outGain", 0.0f);
    setParam (proc, "mix", 100.0f);
    setParam (proc, "ceiling", -0.3f);
    setParam (proc, "autoGain", 1.0f);
    setParam (proc, "bypass", 0.0f);
}

void testFastTanh()
{
    std::cout << "fastTanh\n";
    float previous = boilin::fastTanh (-3.0f);
    float worst = 0.0f;
    for (int i = 0; i <= 6000; ++i)
    {
        const float x = -3.0f + (6.0f * (float) i / 6000.0f);
        const float y = boilin::fastTanh (x);
        worst = std::max (worst, std::abs (y - std::tanh (x)));
        if (y + 1.0e-6f < previous)
            fail ("fastTanh not monotonic at " + std::to_string (x));
        previous = y;
    }
    std::cout << "  max error " << worst << "\n";
    check (worst < 1.0e-3f, "fastTanh error " + std::to_string (worst));
}

void testHeatMap()
{
    std::cout << "heatToLevel\n";
    const std::pair<float, int> extra[] = {
        { 0.0f, 0 }, { 4.9f, 0 }, { 5.0f, 1 }, { 14.9f, 1 }, { 15.0f, 2 },
        { 25.0f, 3 }, { 49.9f, 5 }, { 50.0f, 5 }, { 94.9f, 9 }, { 95.0f, 10 }, { 100.0f, 10 }
    };
    for (auto [heat, level] : extra)
        check (heatToLevel (heat) == level, "heatToLevel " + std::to_string (heat));

    for (int heat = 0; heat <= 100; heat += 5)
    {
        const int rounded = (int) std::floor ((float) heat / 10.0f + 0.5f);
        check (heatToLevel ((float) heat) == rounded, "heatToLevel step " + std::to_string (heat));
    }
}

void testParameterText()
{
    std::cout << "parameter text\n";
    BoilinAudioProcessor proc;
    auto expect = [&] (const char* id, float plain, const juce::String& text)
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (id));
        check (ranged != nullptr, std::string ("missing ") + id);
        if (ranged == nullptr)
            return;
        ranged->setValueNotifyingHost (ranged->convertTo0to1 (plain));
        check (ranged->getCurrentValueAsText() == text, std::string (id) + " text " + ranged->getCurrentValueAsText().toStdString());
        const float back = ranged->convertFrom0to1 (ranged->getValueForText (text));
        check (std::abs (back - plain) < 0.05f, std::string (id) + " parse");
    };

    expect ("heat", 63.0f, "63.0 %");
    expect ("inGain", 3.5f, "+3.5 dB");
    expect ("inGain", -3.5f, "-3.5 dB");
    expect ("outGain", 0.0f, "0.0 dB");
    expect ("ceiling", -0.3f, "-0.3 dBFS");
    auto* os = proc.apvts.getParameter ("os");
    check (os != nullptr && os->getCurrentValueAsText() == "2x", "default OS text");
    check (proc.getName() == "Boilin'", "plugin name");
}

void testNull()
{
    std::cout << "null\n";
    double worstOs = -400.0;
    const double rates[] = { 48000.0, 44100.0 };
    for (double sr : rates)
    {
        for (int ch = 1; ch <= 2; ++ch)
        {
            for (int kind = 0; kind < 2; ++kind)
            {
                for (int os = 0; os < 3; ++os)
                {
                    Rig rig;
                    neutral (rig.proc);
                    setParam (rig.proc, "os", (float) os);
                    rig.prepare (sr, 512, ch);
                    juce::AudioBuffer<float> buffer (ch, 8192);
                    if (kind == 0)
                        fillSine (buffer, sr, 0.25f, 440.0f, 0.4f);
                    else
                        fillPink (buffer, 0x4F1u + (uint32_t) (sr + ch * 17 + os), 0.5f);
                juce::AudioBuffer<float> original (buffer);
                rig.process (buffer);
                const int latency = rig.proc.getLatencySamples();
                const double diff = rmsDiff (buffer, original, latency);
                    const double db = toDb (diff);
                    if (os == 0)
                    {
                        check (diff == 0.0, "bit null sr " + std::to_string (sr) + " ch " + std::to_string (ch)
                                                 + " kind " + std::to_string (kind) + " diff " + std::to_string (diff));
                    }
                    else
                    {
                        worstOs = std::max (worstOs, db);
                        check (db < -90.0, "OS residual " + std::to_string (db) + " os " + std::to_string (os));
                    }
                }

                Rig mix;
                neutral (mix.proc);
                setParam (mix.proc, "mix", 0.0f);
                setParam (mix.proc, "heat", 100.0f);
                setParam (mix.proc, "os", 0.0f);
                mix.prepare (sr, 512, ch);
                juce::AudioBuffer<float> buffer (ch, 4096);
                fillSine (buffer, sr, 0.25f, 440.0f, 0.2f);
                juce::AudioBuffer<float> input (buffer);
                mix.process (buffer);
                const double mixDb = toDb (rmsDiff (buffer, input, mix.proc.getLatencySamples()));
                check (mixDb < -120.0, "mix 0 residual " + std::to_string (mixDb));

                for (int os = 0; os < 3; ++os)
                {
                    Rig bypass;
                    neutral (bypass.proc);
                    setParam (bypass.proc, "heat", 100.0f);
                    setParam (bypass.proc, "os", (float) os);
                    setParam (bypass.proc, "bypass", 1.0f);
                    bypass.prepare (sr, 512, ch);
                    juce::AudioBuffer<float> wet (ch, 8192);
                    fillPink (wet, 0xB155u + (uint32_t) os, 0.4f);
                    juce::AudioBuffer<float> dry (wet);
                    bypass.process (wet);
                    const double db = toDb (rmsDiff (wet, dry, bypass.proc.getLatencySamples()));
                    check (db < -120.0, "bypass residual " + std::to_string (db) + " os " + std::to_string (os));
                }
            }
        }
    }
    std::cout << "  worst OS residual dBFS " << worstOs << "\n";
}

void testLatency()
{
    std::cout << "latency\n";
    for (int os = 0; os < 3; ++os)
    {
        Rig rig;
        neutral (rig.proc);
        setParam (rig.proc, "os", (float) os);
        rig.prepare (48000.0, 512, 2);
        juce::AudioBuffer<float> buffer (2, 8192);
        buffer.clear();
        buffer.setSample (0, 0, 0.2f);
        buffer.setSample (1, 0, 0.2f);
        rig.process (buffer);
        const int reported = rig.proc.getLatencySamples();
        const int peak = impulsePeak (buffer);
        std::cout << "  os " << os << " reported " << reported << " peak " << peak << "\n";
        check (peak == reported, "impulse latency os " + std::to_string (os));
    }

    Rig rig;
    neutral (rig.proc);
    setParam (rig.proc, "os", 0.0f);
    rig.prepare (48000.0, 256, 2);
    juce::AudioBuffer<float> silence (2, 4800);
    silence.clear();
    rig.process (silence);
    setParam (rig.proc, "os", 2.0f);
    rig.process (silence);
    juce::AudioBuffer<float> impulse (2, 8192);
    impulse.clear();
    impulse.setSample (0, 0, 0.2f);
    impulse.setSample (1, 0, 0.2f);
    rig.process (impulse);
    const int reported = rig.proc.getLatencySamples();
    const int peak = impulsePeak (impulse);
    std::cout << "  after switch reported " << reported << " peak " << peak << "\n";
    check (peak == reported, "latency after OS switch");
}

void testRobust()
{
    std::cout << "robust\n";
    const float heats[] = { 0.0f, 50.0f, 100.0f };
    const float colors[] = { 0.0f, 50.0f, 100.0f };
    for (float heat : heats)
    {
        for (float color : colors)
        {
            for (int os = 0; os < 3; ++os)
            {
                auto run = [&] (auto fill, const char* name)
                {
                    Rig rig;
                    neutral (rig.proc);
                    setParam (rig.proc, "heat", heat);
                    setParam (rig.proc, "color", color);
                    setParam (rig.proc, "os", (float) os);
                    rig.prepare (48000.0, 256, 2);
                    juce::AudioBuffer<float> buffer (2, 2048);
                    fill (buffer);
                    rig.process (buffer);
                    check (finiteAndNoDenormals (buffer), std::string ("non-finite ") + name + " h " + std::to_string (heat));
                };

                run ([] (juce::AudioBuffer<float>& b) { b.clear(); }, "silence");
                run ([] (juce::AudioBuffer<float>& b) { fillWhite (b, 99u, 100.0f); }, "hot");
                run ([] (juce::AudioBuffer<float>& b)
                {
                    for (int i = 0; i < b.getNumSamples(); ++i)
                    {
                        b.setSample (0, i, 0.5f);
                        b.setSample (1, i, -0.5f);
                    }
                }, "dc");
                run ([] (juce::AudioBuffer<float>& b)
                {
                    b.clear();
                    b.setSample (0, 10, 1.0f);
                    b.setSample (1, 10, -1.0f);
                }, "impulse");
                run ([] (juce::AudioBuffer<float>& b) { fillWhite (b, 7u, 1.0e-30f); }, "tiny");
            }
        }
    }
}

void testGains()
{
    std::cout << "gains\n";
    const float gains[] = { -24.0f, -12.0f, -6.0f, 0.0f, 6.0f, 12.0f, 24.0f };
    for (float inDb : gains)
    {
        for (float outDb : gains)
        {
            if (outDb > 12.0f)
                continue;
            Rig rig;
            neutral (rig.proc);
            setParam (rig.proc, "os", 0.0f);
            setParam (rig.proc, "inGain", inDb);
            setParam (rig.proc, "outGain", outDb);
            rig.prepare (48000.0, 256, 2);
            juce::AudioBuffer<float> buffer (2, 4096);
            fillSine (buffer, 48000.0, 0.001f, 1000.0f, 0.3f);
            const double inRms = rmsOf (buffer, 0, buffer.getNumSamples());
            rig.process (buffer);
            const double outRms = rmsOf (buffer, 0, buffer.getNumSamples());
            const double got = toDb (outRms / std::max (inRms, 1.0e-20));
            const double expect = (double) inDb + (double) outDb;
            check (std::abs (got - expect) <= 0.01, "gain " + std::to_string (inDb) + "/" + std::to_string (outDb)
                                                         + " got " + std::to_string (got));
        }
    }

    Rig clip;
    neutral (clip.proc);
    setParam (clip.proc, "heat", 100.0f);
    setParam (clip.proc, "os", 0.0f);
    setParam (clip.proc, "ceiling", -0.3f);
    clip.prepare (48000.0, 256, 2);
    juce::AudioBuffer<float> hot (2, 48000);
    fillWhite (hot, 1234u, 1.0f);
    clip.process (hot);
    const float limit = boilin::dbToGain (-0.3f + 0.05f);
    const float peak = peakOf (hot);
    std::cout << "  clip peak " << peak << " limit " << limit << "\n";
    check (peak <= limit + 1.0e-5f, "clipper peak");

    auto loudness = [&] (float heat, float osIndex)
    {
        Rig rig;
        neutral (rig.proc);
        setParam (rig.proc, "heat", heat);
        setParam (rig.proc, "os", osIndex);
        setParam (rig.proc, "autoGain", 1.0f);
        rig.prepare (48000.0, 256, 2);
        juce::AudioBuffer<float> buffer (2, 48000 * 2);
        fillWhite (buffer, 4321u, boilin::dbToGain (-18.0f));
        rig.process (buffer);
        return rmsOf (buffer, 48000, buffer.getNumSamples());
    };

    const double base = loudness (0.0f, 1.0f);
    const float steps[] = { 0.0f, 25.0f, 50.0f, 75.0f, 100.0f };
    double previous = -1.0;
    double delta100 = 0.0;
    for (float heat : steps)
    {
        const double level = heat == 0.0f ? base : loudness (heat, 1.0f);
        const double db = toDb (level / base);
        std::cout << "  heat " << heat << " delta dB " << db << "\n";
        if (heat > 0.0f)
            check (level > previous, "monotonic heat " + std::to_string (heat));
        previous = level;
        if (heat == 100.0f)
            delta100 = db;
    }
    check (delta100 >= 6.0 && delta100 <= 15.0, "heat 100 loudness " + std::to_string (delta100));
}

void testClicks()
{
    std::cout << "clicks\n";
    const float ceilLin = boilin::dbToGain (-0.3f);
    struct Jump
    {
        const char* id;
        float low;
        float high;
        float heat;
    };
    const Jump jumps[] = {
        { "heat", 0.0f, 100.0f, 0.0f },
        { "color", 0.0f, 100.0f, 0.0f },
        { "inGain", -12.0f, 12.0f, 0.0f },
        { "outGain", -12.0f, 12.0f, 0.0f },
        { "mix", 0.0f, 100.0f, 0.0f },
        { "bypass", 0.0f, 1.0f, 0.0f },
        { "os", 0.0f, 2.0f, 0.0f },
    };

    for (const auto& jump : jumps)
    {
        Rig rig;
        neutral (rig.proc);
        setParam (rig.proc, "os", 0.0f);
        setParam (rig.proc, "heat", jump.id == std::string ("heat") ? jump.low : jump.heat);
        setParam (rig.proc, jump.id, jump.low);
        rig.prepare (48000.0, 256, 2);

        const int total = 48000;
        const int block = 256;
        std::vector<float> output ((size_t) total);
        std::vector<float> target ((size_t) total, jump.low);
        int cursor = 0;
        bool high = false;
        while (cursor < total)
        {
            if (cursor > 0 && cursor % 2048 == 0)
            {
                high = ! high;
                setParam (rig.proc, jump.id, high ? jump.high : jump.low);
            }
            juce::AudioBuffer<float> buffer (2, block);
            fillSine (buffer, 48000.0, 0.25118864315f, 1000.0f, 0.0f);
            for (int i = 0; i < block; ++i)
            {
                const float phase = (float) (cursor + i) / 48000.0f;
                buffer.setSample (0, i, 0.25118864315f * std::sin (2.0f * 3.14159265358979323846f * 1000.0f * phase));
                buffer.setSample (1, i, buffer.getSample (0, i));
            }
            rig.process (buffer);
            for (int i = 0; i < block && cursor + i < total; ++i)
            {
                output[(size_t) (cursor + i)] = buffer.getSample (0, i);
                target[(size_t) (cursor + i)] = high ? jump.high : jump.low;
            }
            cursor += block;
        }

        const float higher = std::max (jump.low, jump.high);
        float steady = 0.0f;
        float switched = 0.0f;
        float peak = 0.0f;
        for (int i = 1; i < total; ++i)
        {
            peak = std::max (peak, std::abs (output[(size_t) i]));
            const float dy = std::abs (output[(size_t) i] - output[(size_t) (i - 1)]);
            bool settled = true;
            const int look = std::max (0, i - 1600);
            for (int k = look; k <= i; ++k)
                if (std::abs (target[(size_t) k] - higher) > 1.0e-3f)
                    settled = false;
            if (settled && i > 4096)
                steady = std::max (steady, dy);

            bool aroundSwitch = false;
            for (int k = std::max (0, i - 1600); k <= i; ++k)
                if (k > 0 && k % 2048 == 0)
                    aroundSwitch = true;
            if (aroundSwitch && i > 2048)
                switched = std::max (switched, dy);
        }

        std::cout << "  " << jump.id << " steady " << steady << " switch " << switched << " peak " << peak << "\n";
        check (steady > 0.0f && switched <= steady * 1.5f + 1.0e-6f, std::string ("click ") + jump.id);
        check (peak <= ceilLin + 1.0e-4f, std::string ("ceiling during ") + jump.id);
    }
}

void testAlloc()
{
    std::cout << "alloc\n";
    gCountAlloc = false;
    gAllocs.store (0);
    Rig rig;
    neutral (rig.proc);
    setParam (rig.proc, "os", 1.0f);
    rig.prepare (48000.0, 256, 2);
    juce::AudioBuffer<float> buffer (2, 256);
    fillPink (buffer, 1u, 0.4f);
    juce::AudioBuffer<float> source (buffer);

    gCountAlloc = true;
    gArm.store (true);
    gAllocs.store (0);
    const int blocks = 48000 * 10 / 256;
    for (int i = 0; i < blocks; ++i)
    {
        for (int ch = 0; ch < 2; ++ch)
            std::memcpy (buffer.getWritePointer (ch), source.getReadPointer (ch), sizeof (float) * 256);
        if (i % 40 == 0)
        {
            gArm.store (false);
            setParam (rig.proc, "heat", (i / 40) % 2 == 0 ? 100.0f : 0.0f);
            setParam (rig.proc, "color", (i / 40) % 3 == 0 ? 0.0f : 100.0f);
            setParam (rig.proc, "os", (float) ((i / 40) % 3));
            setParam (rig.proc, "mix", (i / 40) % 2 == 0 ? 100.0f : 25.0f);
            gArm.store (true);
        }
        rig.process (buffer);
    }
    gArm.store (false);
    gCountAlloc = false;
    const int count = gAllocs.load();
    std::cout << "  allocations " << count << "\n";
    check (count == 0, "allocations " + std::to_string (count));
}

void testState()
{
    std::cout << "state\n";
    Rig rig;
    setParam (rig.proc, "heat", 63.0f);
    setParam (rig.proc, "color", 20.0f);
    setParam (rig.proc, "inGain", 3.5f);
    setParam (rig.proc, "outGain", -3.5f);
    setParam (rig.proc, "mix", 25.0f);
    setParam (rig.proc, "ceiling", -1.0f);
    setParam (rig.proc, "autoGain", 0.0f);
    setParam (rig.proc, "os", 2.0f);
    setParam (rig.proc, "bypass", 1.0f);
    rig.proc.setUiScale (4);
    rig.proc.setAnimate (false);
    rig.proc.setSmoothHeat (true);

    juce::MemoryBlock blob;
    rig.proc.getStateInformation (blob);
    BoilinAudioProcessor restored;
    restored.setStateInformation (blob.getData(), (int) blob.getSize());
    check (std::abs (paramOf (restored, "heat") - 63.0f) < 0.05f, "state heat");
    check (std::abs (paramOf (restored, "color") - 20.0f) < 0.05f, "state color");
    check (std::abs (paramOf (restored, "inGain") - 3.5f) < 0.05f, "state in");
    check (std::abs (paramOf (restored, "outGain") + 3.5f) < 0.05f, "state out");
    check (std::abs (paramOf (restored, "mix") - 25.0f) < 0.05f, "state mix");
    check (std::abs (paramOf (restored, "ceiling") + 1.0f) < 0.05f, "state ceiling");
    check (paramOf (restored, "autoGain") < 0.5f, "state auto");
    check (std::abs (paramOf (restored, "os") - 2.0f) < 0.05f, "state os");
    check (paramOf (restored, "bypass") > 0.5f, "state bypass");
    check (restored.getUiScale() == 4, "state scale");
    check (! restored.getAnimate(), "state animate");
    check (restored.getSmoothHeat(), "state smooth");

    restored.setStateInformation (nullptr, 0);
    const unsigned char garbage[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    restored.setStateInformation (garbage, (int) sizeof (garbage));
    restored.prepareToPlay (48000.0, 256);
    juce::AudioBuffer<float> buffer (2, 256);
    buffer.clear();
    juce::MidiBuffer midi;
    restored.processBlock (buffer, midi);
    check (finiteAndNoDenormals (buffer), "state still runs");

    const float heats[] = { 0, 10, 30, 50, 70, 80, 90, 100, 45, 35 };
    const float colors[] = { 50, 50, 40, 50, 55, 35, 65, 100, 90, 20 };
    check (rig.proc.getNumPrograms() == 10, "program count");
    for (int i = 0; i < 10; ++i)
    {
        rig.proc.setCurrentProgram (i);
        check (std::abs (paramOf (rig.proc, "heat") - heats[i]) < 0.05f, "preset heat " + std::to_string (i));
        check (std::abs (paramOf (rig.proc, "color") - colors[i]) < 0.05f, "preset color " + std::to_string (i));
    }
}

int countDiff (const boilin::IndexImage& image, const boilin::IndexImage& base)
{
    int count = 0;
    for (int y = 0; y < image.height; ++y)
        for (int x = 0; x < image.width; ++x)
            if (image.at (x, y) != base.at (x, y))
                ++count;
    return count;
}

bool sameImage (const boilin::IndexImage& a, const boilin::IndexImage& b)
{
    if (a.width != b.width || a.height != b.height)
        return false;
    return countDiff (a, b) == 0;
}

void testAssets()
{
    std::cout << "assets\n";
    boilin::SpriteBank bank;
    check (bank.isValid(), "sprite bank " + bank.error().toStdString());
    if (! bank.isValid())
        return;

    int previous = -1;
    for (int level = 0; level <= 10; ++level)
    {
        for (int frame = 0; frame < 3; ++frame)
        {
            const auto& image = bank.scene (level, frame);
            check (image.width == 240 && image.height == 124, "frame size");
            int size = 0;
            const auto name = juce::String::formatted ("heat_%03d_f%d_png", level * 10, frame);
            check (BoilinData::getNamedResource (name.toRawUTF8(), size) != nullptr, "binary " + name.toStdString());
        }
        const bool identical = sameImage (bank.scene (level, 0), bank.scene (level, 1))
                            && sameImage (bank.scene (level, 0), bank.scene (level, 2));
        if (level <= 2)
            check (identical, "early frames identical");
        else
            check (! identical, "later frames differ");

        const int diff = countDiff (bank.scene (level, 0), bank.scene (0, 0));
        std::cout << "  diff " << level << " " << diff << "\n";
        if (level == 0)
            check (diff == 0, "base diff");
        else
            check (diff > previous, "monotonic diff");
        previous = diff;
    }

    check (bank.uiFrame().width == 240 && bank.uiFrame().height == 186, "ui frame");
    check (bank.heatStrip().width == 24 && bank.heatStrip().height == 24 * 64, "heat strip");
    check (bank.colorStrip().width == 24 && bank.colorStrip().height == 24 * 64, "color strip");
    check (bank.smallStrip().width == 12 && bank.smallStrip().height == 12 * 32, "small strip");
    check (bank.bypassOff().width == 18 && bank.bypassOff().height == 10, "bypass off");
    check (bank.bypassOn().width == 18 && bank.bypassOn().height == 10, "bypass on");
}

juce::Image loadResource (const juce::String& name)
{
    int size = 0;
    const auto* data = BoilinData::getNamedResource (name.toRawUTF8(), size);
    if (data == nullptr)
        return {};
    return juce::ImageFileFormat::loadFrom (data, (size_t) size);
}

bool rgbEqual (juce::Colour a, juce::Colour b)
{
    return a.getARGB() == b.getARGB();
}

bool sceneMatches (const juce::Image& snapshot, const juce::Image& png)
{
    if (snapshot.getWidth() < 240 || snapshot.getHeight() < 144 || png.getWidth() != 240 || png.getHeight() != 124)
        return false;

    for (int y = 0; y < 124; ++y)
    {
        for (int x = 0; x < 240; ++x)
        {
            const int wy = y + 20;
            if (x >= 74 && x <= 166 && wy >= 136 && wy <= 142)
                continue;
            if (! rgbEqual (snapshot.getPixelAt (x, wy), png.getPixelAt (x, y)))
                return false;
        }
    }
    return true;
}

std::unique_ptr<BoilinAudioProcessorEditor> makeEditor (BoilinAudioProcessor& proc)
{
    return std::unique_ptr<BoilinAudioProcessorEditor> (static_cast<BoilinAudioProcessorEditor*> (proc.createEditor()));
}

void testRender()
{
    std::cout << "render\n";
    BoilinAudioProcessor proc;
    proc.setUiScale (1);
    proc.setAnimate (false);
    setParam (proc, "color", 50.0f);
    for (int heat = 0; heat <= 100; heat += 5)
    {
        setParam (proc, "heat", (float) heat);
        setParam (proc, "bypass", 0.0f);
        auto editor = makeEditor (proc);
        const auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds());
        const int level = heatToLevel ((float) heat);
        const auto png = loadResource (juce::String::formatted ("heat_%03d_f0_png", level * 10));
        check (png.isValid(), "png for render");
        check (sceneMatches (snapshot, png), "scene heat " + std::to_string (heat) + " level " + std::to_string (level));
    }

    setParam (proc, "heat", 80.0f);
    setParam (proc, "bypass", 1.0f);
    auto bypassed = makeEditor (proc);
    const auto snapshot = bypassed->createComponentSnapshot (bypassed->getLocalBounds());
    check (sceneMatches (snapshot, loadResource ("heat_000_f0_png")), "bypass shows level 0");
}

bool onlyPalette (const juce::Image& image, const boilin::Palette4& palette)
{
    juce::uint32 allowed[4];
    for (int i = 0; i < 4; ++i)
        allowed[i] = palette.argb (i);

    for (int y = 0; y < image.getHeight(); ++y)
    {
        for (int x = 0; x < image.getWidth(); ++x)
        {
            const auto argb = image.getPixelAt (x, y).getARGB();
            bool found = false;
            for (auto value : allowed)
                if (value == argb)
                    found = true;
            if (! found)
                return false;
        }
    }
    return true;
}

void testPaletteAndScale()
{
    std::cout << "palette and scale\n";
    boilin::PaletteSwap palettes;
    const int colors[] = { 0, 50, 100 };
    const boilin::Rgb expected0[] = { { 0x2B, 0x1A, 0x10 }, { 0x7A, 0x3E, 0x1E }, { 0xD8, 0x8A, 0x3A }, { 0xF8, 0xD8, 0xA0 } };
    const boilin::Rgb expected50[] = { { 15, 56, 15 }, { 48, 98, 48 }, { 139, 172, 15 }, { 155, 188, 15 } };
    const boilin::Rgb expected100[] = { { 0x0E, 0x1A, 0x3A }, { 0x2E, 0x5A, 0x9A }, { 0x7E, 0xB6, 0xE8 }, { 0xE0, 0xF4, 0xFF } };
    auto matches = [] (const boilin::Palette4& palette, const boilin::Rgb* rgb)
    {
        for (int i = 0; i < 4; ++i)
            if (palette.c[i].r != rgb[i].r || palette.c[i].g != rgb[i].g || palette.c[i].b != rgb[i].b)
                return false;
        return true;
    };
    check (matches (palettes.at (0), expected0), "palette 0");
    check (matches (palettes.at (50), expected50), "palette 50");
    check (matches (palettes.at (100), expected100), "palette 100");

    for (int color : colors)
    {
        BoilinAudioProcessor proc;
        proc.setUiScale (1);
        proc.setAnimate (false);
        setParam (proc, "color", (float) color);
        setParam (proc, "heat", 40.0f);
        auto editor = makeEditor (proc);
        const auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds());
        check (onlyPalette (snapshot, palettes.at (color)), "snapshot palette " + std::to_string (color));
    }

    BoilinAudioProcessor proc;
    proc.setAnimate (false);
    setParam (proc, "color", 50.0f);
    setParam (proc, "heat", 40.0f);
    juce::Image base;
    for (int scale = 1; scale <= 5; ++scale)
    {
        proc.setUiScale (scale);
        auto editor = makeEditor (proc);
        const auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds());
        check (snapshot.getWidth() == 240 * scale && snapshot.getHeight() == 186 * scale, "scale size");
        if (scale == 1)
        {
            base = snapshot;
            continue;
        }

        bool exact = true;
        for (int y = 0; exact && y < base.getHeight(); ++y)
            for (int x = 0; exact && x < base.getWidth(); ++x)
            {
                const auto colour = base.getPixelAt (x, y).getARGB();
                for (int dy = 0; dy < scale; ++dy)
                    for (int dx = 0; dx < scale; ++dx)
                        if (snapshot.getPixelAt (x * scale + dx, y * scale + dy).getARGB() != colour)
                            exact = false;
            }
        check (exact, "nearest neighbour " + std::to_string (scale));
    }
}

void pump (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

void testTimer()
{
    std::cout << "timer\n";
    BoilinAudioProcessor proc;
    proc.setUiScale (3);
    proc.setAnimate (true);
    setParam (proc, "heat", 50.0f);
    setParam (proc, "bypass", 0.0f);
    auto editor = makeEditor (proc);
    editor->addToDesktop (0);
    editor->setVisible (true);
    setParam (proc, "heat", 0.0f);
    pump (40);
    setParam (proc, "heat", 50.0f);
    editor->repaint();
    pump (40);
    check (editor->isAnimationTimerRunning(), "timer on at level 5");
    check (editor->getAnimationFrameIndex() == 0, "frame starts at 0");
    editor->tickAnimationForTest();
    check (editor->getAnimationFrameIndex() == 1, "frame 1");
    editor->tickAnimationForTest();
    check (editor->getAnimationFrameIndex() == 2, "frame 2");
    editor->tickAnimationForTest();
    check (editor->getAnimationFrameIndex() == 0, "frame 0 again");

    auto expectTimer = [&] (float heat, bool bypass, bool animate, bool running, const char* name)
    {
        proc.setAnimate (animate);
        setParam (proc, "heat", heat);
        setParam (proc, "bypass", bypass ? 1.0f : 0.0f);
        editor->resized();
        editor->repaint();
        pump (80);
        check (editor->isAnimationTimerRunning() == running, name);
    };

    expectTimer (0.0f, false, true, false, "timer off level 0");
    expectTimer (10.0f, false, true, false, "timer off level 1");
    expectTimer (20.0f, false, true, false, "timer off level 2");
    expectTimer (25.0f, false, true, true, "timer on level 3");
    expectTimer (50.0f, true, true, false, "timer off bypass");
    expectTimer (50.0f, false, false, false, "timer off animate");
    expectTimer (50.0f, false, true, true, "timer on again");
    editor->removeFromDesktop();
}

SIZE_T privateBytes()
{
    PROCESS_MEMORY_COUNTERS_EX counters {};
    counters.cb = sizeof (counters);
    GetProcessMemoryInfo (GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*> (&counters), sizeof (counters));
    return counters.PrivateUsage;
}

double cpuSeconds()
{
    FILETIME created {}, exited {}, kernel {}, user {};
    GetProcessTimes (GetCurrentProcess(), &created, &exited, &kernel, &user);
    ULARGE_INTEGER k {}, u {};
    k.LowPart = kernel.dwLowDateTime;
    k.HighPart = kernel.dwHighDateTime;
    u.LowPart = user.dwLowDateTime;
    u.HighPart = user.dwHighDateTime;
    return (double) (k.QuadPart + u.QuadPart) / 1.0e7;
}

void testMemoryAndEditorCpu()
{
    if (envExists ("BOILIN_QUICK"))
    {
        std::cout << "memory/editor cpu skipped\n";
        return;
    }

    if (envExists ("BOILIN_EDITOR"))
    {
        std::cout << "editor cpu only\n";
    }
    else
    {
    std::cout << "memory\n";
    SIZE_T at5 = 0;
    SIZE_T at50 = 0;
    SIZE_T peak = 0;
    for (int round = 1; round <= 50; ++round)
    {
        BoilinAudioProcessor proc;
        proc.setUiScale (round == 1 ? 5 : 3);
        proc.setAnimate (true);
        setParam (proc, "heat", 60.0f);
        auto editor = makeEditor (proc);
        editor->addToDesktop (0);
        editor->setVisible (true);
        pump (1000);
        peak = std::max (peak, privateBytes());
        editor->removeFromDesktop();
        editor.reset();
        if (round == 5)
            at5 = privateBytes();
        if (round == 50)
            at50 = privateBytes();
    }
    const double growthMb = (double) ((long long) at50 - (long long) at5) / (1024.0 * 1024.0);
    std::cout << "  private growth MB " << growthMb << " peak " << peak << "\n";
    check (growthMb < 5.0, "editor memory growth");
    pump (2000);
    }

    std::cout << "editor cpu\n";
    auto measure = [] (float heat)
    {
        BoilinAudioProcessor proc;
        proc.setUiScale (3);
        proc.setAnimate (true);
        setParam (proc, "heat", heat);
        auto editor = makeEditor (proc);
        editor->addToDesktop (0);
        editor->setVisible (true);
        pump (500);
        const double start = cpuSeconds();
        const auto wall = juce::Time::getMillisecondCounterHiRes();
        pump (10000);
        const double elapsed = (juce::Time::getMillisecondCounterHiRes() - wall) / 1000.0;
        const double used = cpuSeconds() - start;
        editor->removeFromDesktop();
        return 100.0 * used / std::max (elapsed, 0.1);
    };
    const double idle = measure (0.0f);
    const double anim = measure (50.0f);
    std::cout << "  editor idle % " << idle << " anim % " << anim << "\n";
    check (idle < 1.0, "editor idle cpu");
    check (anim < 2.0, "editor anim cpu");
}

} // namespace

void* operator new (std::size_t size)
{
    noteAlloc();
    if (size == 0)
        size = 1;
    if (void* pointer = std::malloc (size))
        return pointer;
    throw std::bad_alloc();
}

void* operator new[] (std::size_t size)
{
    noteAlloc();
    if (size == 0)
        size = 1;
    if (void* pointer = std::malloc (size))
        return pointer;
    throw std::bad_alloc();
}

void operator delete (void* pointer) noexcept
{
    noteAlloc();
    std::free (pointer);
}

void operator delete[] (void* pointer) noexcept
{
    noteAlloc();
    std::free (pointer);
}

void operator delete (void* pointer, std::size_t) noexcept
{
    noteAlloc();
    std::free (pointer);
}

void operator delete[] (void* pointer, std::size_t) noexcept
{
    noteAlloc();
    std::free (pointer);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    gCountAlloc = false;

    if (envExists ("BOILIN_EDITOR"))
    {
        testMemoryAndEditorCpu();
        std::cout << (gFails == 0 ? "ALL PASS\n" : ("FAILURES " + std::to_string (gFails) + "\n"));
        return gFails == 0 ? 0 : 1;
    }

    testFastTanh();
    testHeatMap();
    testParameterText();
    testNull();
    testLatency();
    testRobust();
    testGains();
    testClicks();
    testAlloc();
    testState();
    testAssets();
    testRender();
    testPaletteAndScale();
    testTimer();
    testMemoryAndEditorCpu();

    std::cout << (gFails == 0 ? "ALL PASS\n" : ("FAILURES " + std::to_string (gFails) + "\n"));
    return gFails == 0 ? 0 : 1;
}
