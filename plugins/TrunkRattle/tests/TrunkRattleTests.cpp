#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "dsp/FastMath.h"
#include "presets/PresetManager.h"
#include "ui/SpriteBank.h"
#include "ui/WarmthFx.h"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <new>
#include <vector>
#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>

namespace
{
std::atomic<long long> gAllocs { 0 };
std::atomic<int> gCountAllocs { 0 };
std::atomic<unsigned long> gAudioThread { 0 };

void* countedMalloc (std::size_t size, std::size_t align)
{
    if (gCountAllocs.load() != 0 && GetCurrentThreadId() == gAudioThread.load())
        gAllocs.fetch_add (1, std::memory_order_relaxed);

    if (align < alignof (void*))
        align = alignof (void*);

    if (void* pointer = _aligned_malloc (size, align))
        return pointer;

    throw std::bad_alloc();
}
} // namespace

void* operator new (std::size_t size)
{
    return countedMalloc (size, alignof (std::max_align_t));
}

void* operator new[] (std::size_t size)
{
    return countedMalloc (size, alignof (std::max_align_t));
}

void* operator new (std::size_t size, std::align_val_t align)
{
    return countedMalloc (size, (std::size_t) align);
}

void* operator new[] (std::size_t size, std::align_val_t align)
{
    return countedMalloc (size, (std::size_t) align);
}

void operator delete (void* pointer) noexcept { _aligned_free (pointer); }
void operator delete[] (void* pointer) noexcept { _aligned_free (pointer); }
void operator delete (void* pointer, std::size_t) noexcept { _aligned_free (pointer); }
void operator delete[] (void* pointer, std::size_t) noexcept { _aligned_free (pointer); }
void operator delete (void* pointer, std::align_val_t) noexcept { _aligned_free (pointer); }
void operator delete[] (void* pointer, std::align_val_t) noexcept { _aligned_free (pointer); }

namespace
{
int gFailed = 0;

void expect (bool condition, const char* name, const std::string& detail = {})
{
    if (condition)
    {
        std::cout << "PASS  " << name << "\n";
        return;
    }

    std::cout << "FAIL  " << name;
    if (! detail.empty())
        std::cout << "  " << detail;
    std::cout << "\n";
    ++gFailed;
}

void measure (const char* name, double value)
{
    std::cout << "MEASURE  " << name << " = " << value << "\n";
}

void setParam (TrunkRattleAudioProcessor& proc, const char* id, float value)
{
    auto& param = *dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (id));
    param.setValueNotifyingHost (param.convertTo0to1 (value));
}

float getParam (TrunkRattleAudioProcessor& proc, const char* id)
{
    return proc.apvts.getRawParameterValue (id)->load();
}

void silence (TrunkRattleAudioProcessor& proc, int blocks = 8)
{
    juce::AudioBuffer<float> buffer (2, 128);
    juce::MidiBuffer midi;
    for (int i = 0; i < blocks; ++i)
    {
        buffer.clear();
        midi.clear();
        proc.processBlock (buffer, midi);
    }
}

void renderNote (TrunkRattleAudioProcessor& proc, std::vector<float>& dest, int midiNote, int velocity, int totalSamples, int noteOffAt = -1)
{
    dest.assign ((size_t) totalSamples, 0.0f);
    const int block = 128;
    int rendered = 0;
    bool noteSent = false;
    bool offSent = false;

    while (rendered < totalSamples)
    {
        const int n = std::min (block, totalSamples - rendered);
        juce::AudioBuffer<float> buffer (2, n);
        juce::MidiBuffer midi;
        buffer.clear();

        if (! noteSent)
        {
            midi.addEvent (juce::MidiMessage::noteOn (1, midiNote, (juce::uint8) velocity), 0);
            noteSent = true;
        }

        if (noteOffAt >= 0 && ! offSent && rendered + n > noteOffAt)
        {
            const int at = std::max (0, noteOffAt - rendered);
            midi.addEvent (juce::MidiMessage::noteOff (1, midiNote), at);
            offSent = true;
        }

        proc.processBlock (buffer, midi);
        for (int i = 0; i < n; ++i)
            dest[(size_t) rendered + (size_t) i] = buffer.getSample (0, i);
        rendered += n;
    }
}

bool isExactZero (const std::vector<float>& data)
{
    for (float sample : data)
        if (sample != 0.0f)
            return false;
    return true;
}

float rmsOf (const float* data, int n)
{
    double acc = 0.0;
    for (int i = 0; i < n; ++i)
        acc += (double) data[i] * (double) data[i];
    return (float) std::sqrt (acc / (double) std::max (1, n));
}

float peakOf (const float* data, int n)
{
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
        peak = std::max (peak, std::abs (data[i]));
    return peak;
}

float frequencyOf (const float* data, int n, double sr)
{
    int previous = -1;
    double periods = 0.0;
    int count = 0;

    for (int i = 1; i < n; ++i)
    {
        if (data[i - 1] <= 0.0f && data[i] > 0.0f)
        {
            if (previous >= 0)
            {
                periods += (double) (i - previous);
                ++count;
            }
            previous = i;
        }
    }

    if (count == 0)
        return 0.0f;

    return (float) (sr / (periods / (double) count));
}

float goertzel (const float* data, int n, float freq, double sr)
{
    const float omega = tr::kTwoPi * freq / (float) sr;
    const float coeff = 2.0f * std::cos (omega);
    float s1 = 0.0f;
    float s2 = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        const float s0 = data[i] + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }

    const float real = s1 - s2 * std::cos (omega);
    const float imag = s2 * std::sin (omega);
    return std::sqrt (real * real + imag * imag) * 2.0f / (float) n;
}

float bandEnergy1to8k (const float* data, int n, double sr)
{
    const float hpCoeff = std::exp (-tr::kTwoPi * 1000.0f / (float) sr);
    const float lpCoeff = std::exp (-tr::kTwoPi * 8000.0f / (float) sr);
    float highState[4] = {};
    float lowState[2] = {};
    const int skip = (int) std::lround (0.030 * sr);
    double acc = 0.0;
    int kept = 0;

    for (int i = 0; i < n; ++i)
    {
        float sample = data[i];
        for (float& state : highState)
        {
            state = hpCoeff * state + (1.0f - hpCoeff) * sample;
            sample -= state;
        }
        for (float& state : lowState)
        {
            state = lpCoeff * state + (1.0f - lpCoeff) * sample;
            sample = state;
        }
        if (i >= skip)
        {
            acc += (double) sample * (double) sample;
            ++kept;
        }
    }

    return kept > 0 ? (float) (acc / (double) kept) : 0.0f;
}

float thdOf (const float* data, int n, float fundamental, double sr)
{
    const float h1 = goertzel (data, n, fundamental, sr);
    double harm = 0.0;
    for (int k = 2; k <= 8; ++k)
    {
        const float mag = goertzel (data, n, fundamental * (float) k, sr);
        harm += (double) mag * (double) mag;
    }
    return h1 > 1.0e-8f ? (float) (std::sqrt (harm) / (double) h1) : 0.0f;
}

int timeToMinus40 (const std::vector<float>& data, double sr)
{
    const int hop = std::max (1, (int) std::lround (0.005 * sr));
    const int attack = (int) std::lround (0.030 * sr);
    float peak = 0.0f;
    for (int i = 0; i < std::min ((int) data.size(), attack); ++i)
        peak = std::max (peak, std::abs (data[(size_t) i]));

    if (peak < 1.0e-6f)
        return 0;

    const float thresh = peak * 0.01f;
    for (int i = 0; i + hop < (int) data.size(); i += hop)
    {
        float window = 0.0f;
        for (int j = 0; j < hop; ++j)
            window = std::max (window, std::abs (data[(size_t) i + (size_t) j]));
        if (window < thresh)
            return i;
    }

    return (int) data.size();
}

void prepareClean (TrunkRattleAudioProcessor& proc)
{
    proc.prepareToPlay (48000.0, 128);
    setParam (proc, "punch", 0.0f);
    setParam (proc, "decay", 100.0f);
    setParam (proc, "drive", 0.0f);
    setParam (proc, "warmth", 0.0f);
    setParam (proc, "tone", 100.0f);
    setParam (proc, "glide", 0.0f);
    setParam (proc, "sub", 0.0f);
    setParam (proc, "compress", 0.0f);
    setParam (proc, "out", 0.0f);
    setParam (proc, "os", 0.0f);
    silence (proc, 4);
}

void testSilence()
{
    TrunkRattleAudioProcessor proc;
    proc.prepareToPlay (48000.0, 128);

    juce::AudioBuffer<float> buffer (2, 128);
    juce::MidiBuffer midi;
    bool zero = true;
    for (int i = 0; i < 8; ++i)
    {
        buffer.clear();
        proc.processBlock (buffer, midi);
        for (int s = 0; s < 128; ++s)
            if (buffer.getSample (0, s) != 0.0f || buffer.getSample (1, s) != 0.0f)
                zero = false;
    }
    expect (zero, "silence without MIDI");

    setParam (proc, "decay", 0.0f);
    setParam (proc, "punch", 0.0f);
    setParam (proc, "drive", 0.0f);
    setParam (proc, "warmth", 0.0f);
    silence (proc, 4);
    std::vector<float> note;
    renderNote (proc, note, 36, 100, 48000, 4000);
    const bool tail = isExactZero (std::vector<float> (note.end() - 4000, note.end()));
    expect (tail, "returns to exact zero after decay");
}

void testPitch()
{
    TrunkRattleAudioProcessor proc;
    prepareClean (proc);
    const double sr = 48000.0;

    for (const auto& spec : { std::pair<int, float> { 33, 55.0f }, std::pair<int, float> { 45, 110.0f } })
    {
        std::vector<float> note;
        renderNote (proc, note, spec.first, 127, (int) sr, -1);
        const int start = (int) std::lround (0.050 * sr);
        const int count = (int) std::lround (0.400 * sr);
        const float freq = frequencyOf (note.data() + start, count, sr);
        const float rms = rmsOf (note.data() + start, count);
        const float db = 20.0f * std::log10 (std::max (rms, 1.0e-9f));
        const float error = std::abs (freq - spec.second) / spec.second * 100.0f;
        measure (spec.first == 33 ? "freq_A1_hz" : "freq_A2_hz", freq);
        measure (spec.first == 33 ? "freq_A1_error_pct" : "freq_A2_error_pct", error);
        measure (spec.first == 33 ? "rms_A1_db" : "rms_A2_db", db);
        expect (error <= 0.5f, spec.first == 33 ? "A1 within 0.5 percent" : "A2 within 0.5 percent",
                "f=" + std::to_string (freq));
        expect (db >= -18.0f, spec.first == 33 ? "A1 RMS" : "A2 RMS", "db=" + std::to_string (db));
        proc.reset();
        silence (proc, 4);
    }
}

void testPunch()
{
    TrunkRattleAudioProcessor proc;
    prepareClean (proc);
    setParam (proc, "decay", 40.0f);
    const double sr = 48000.0;
    const int window = (int) std::lround (0.010 * sr);
    float previousZc = -1.0f;
    float previousCrest = -1.0f;

    for (float punch : { 0.0f, 50.0f, 100.0f })
    {
        setParam (proc, "punch", punch);
        silence (proc, 4);
        std::vector<float> note;
        renderNote (proc, note, 36, 127, (int) std::lround (0.080 * sr), -1);
        const float freq = frequencyOf (note.data(), window, sr);
        const float rms = std::max (rmsOf (note.data(), (int) note.size()), 1.0e-8f);
        const float crest = peakOf (note.data(), (int) note.size()) / rms;
        measure (punch == 0.0f ? "punch0_zc_hz" : punch == 50.0f ? "punch50_zc_hz" : "punch100_zc_hz", freq);
        measure (punch == 0.0f ? "punch0_crest" : punch == 50.0f ? "punch50_crest" : "punch100_crest", crest);
        if (previousZc >= 0.0f)
            expect (freq > previousZc && crest > previousCrest, "punch monotonic");
        previousZc = freq;
        previousCrest = crest;
        proc.reset();
        silence (proc, 4);
    }
}

void testDecay()
{
    TrunkRattleAudioProcessor proc;
    prepareClean (proc);
    setParam (proc, "punch", 0.0f);
    const double sr = 48000.0;
    int previous = -1;

    for (float decay : { 0.0f, 25.0f, 50.0f, 75.0f, 100.0f })
    {
        setParam (proc, "decay", decay);
        silence (proc, 4);
        const int length = decay >= 75.0f ? (int) sr * 6 : (int) sr * 2;
        std::vector<float> note;
        renderNote (proc, note, 36, 127, length, -1);
        const int t40 = timeToMinus40 (note, sr);
        const double ms = 1000.0 * (double) t40 / sr;
        measure (decay == 0.0f ? "decay0_ms" : decay == 25.0f ? "decay25_ms" : decay == 50.0f ? "decay50_ms" : decay == 75.0f ? "decay75_ms" : "decay100_ms", ms);
        if (previous >= 0)
            expect (t40 > previous, "decay T40 monotonic");
        if (decay == 0.0f)
            expect (ms < 150.0, "decay 0 under 150ms", std::to_string (ms));
        if (decay == 100.0f)
            expect (ms > 2500.0, "decay 100 over 2500ms", std::to_string (ms));
        previous = t40;
        proc.reset();
    }
}

void testGlide()
{
    TrunkRattleAudioProcessor proc;
    prepareClean (proc);
    setParam (proc, "glide", 80.0f);
    setParam (proc, "decay", 100.0f);
    silence (proc, 4);

    const double sr = 48000.0;
    const int total = (int) std::lround (2.20 * sr);
    std::vector<float> audio ((size_t) total, 0.0f);
    const int block = 128;
    int rendered = 0;
    bool second = false;

    while (rendered < total)
    {
        const int n = std::min (block, total - rendered);
        juce::AudioBuffer<float> buffer (2, n);
        juce::MidiBuffer midi;
        buffer.clear();
        if (rendered == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 127), 0);
        if (! second && rendered >= (int) std::lround (0.100 * sr))
        {
            midi.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 127), 0);
            second = true;
        }
        proc.processBlock (buffer, midi);
        for (int i = 0; i < n; ++i)
            audio[(size_t) rendered + (size_t) i] = buffer.getSample (0, i);
        rendered += n;
    }

    const int hop = (int) std::lround (0.040 * sr);
    float previous = 0.0f;
    bool rising = true;
    for (int at = (int) std::lround (0.12 * sr); at + hop < (int) std::lround (0.55 * sr); at += hop)
    {
        const float freq = frequencyOf (audio.data() + at, hop, sr);
        if (previous > 20.0f && freq + 3.0f < previous)
            rising = false;
        previous = freq;
    }

    const float startF = frequencyOf (audio.data() + (int) std::lround (0.02 * sr), (int) std::lround (0.07 * sr), sr);
    const float endF = frequencyOf (audio.data() + total - (int) std::lround (0.12 * sr), (int) std::lround (0.10 * sr), sr);
    measure ("glide_start_hz", startF);
    measure ("glide_end_hz", endF);
    expect (std::abs (startF - 65.41f) / 65.41f < 0.03f, "glide starts near C2", std::to_string (startF));
    expect (std::abs (endF - 130.81f) / 130.81f < 0.03f, "glide settles near C3", std::to_string (endF));
    expect (rising, "glide frequency rises");

    float maxDelta = 0.0f;
    const int glideStart = (int) std::lround (0.10 * sr);
    const int glideEnd = (int) std::lround (0.55 * sr);
    for (int i = glideStart + 1; i < glideEnd; ++i)
        maxDelta = std::max (maxDelta, std::abs (audio[(size_t) i] - audio[(size_t) i - 1]));

    TrunkRattleAudioProcessor steady;
    prepareClean (steady);
    setParam (steady, "glide", 0.0f);
    std::vector<float> held;
    renderNote (steady, held, 48, 127, (int) std::lround (0.30 * sr), -1);
    float steadyDelta = 0.0f;
    const int from = (int) std::lround (0.05 * sr);
    for (int i = from + 1; i < (int) held.size(); ++i)
        steadyDelta = std::max (steadyDelta, std::abs (held[(size_t) i] - held[(size_t) i - 1]));
    measure ("glide_delta", maxDelta);
    measure ("glide_steady_delta", steadyDelta);
    expect (maxDelta <= steadyDelta * 1.5f + 0.002f, "glide has no click");
}

void testSub()
{
    TrunkRattleAudioProcessor offProc;
    prepareClean (offProc);
    setParam (offProc, "sub", 0.0f);
    std::vector<float> off;
    renderNote (offProc, off, 45, 127, 48000, -1);

    TrunkRattleAudioProcessor onProc;
    prepareClean (onProc);
    setParam (onProc, "sub", 1.0f);
    silence (onProc, 4);
    std::vector<float> on;
    renderNote (onProc, on, 45, 127, 48000, -1);

    const int start = 2400;
    const int count = 24000;
    const float offMag = goertzel (off.data() + start, count, 55.0f, 48000.0);
    const float onMag = goertzel (on.data() + start, count, 55.0f, 48000.0);
    const float db = 20.0f * std::log10 (std::max (onMag, 1.0e-9f) / std::max (offMag, 1.0e-9f));
    measure ("sub_55_db", db);
    expect (db >= 12.0f, "sub boosts 55 Hz by 12 dB", std::to_string (db));
}

void testDriveAndWarmth()
{
    const double sr = 48000.0;
    float previous = -1.0f;
    for (float drive : { 0.0f, 25.0f, 50.0f, 75.0f, 100.0f })
    {
        TrunkRattleAudioProcessor proc;
        prepareClean (proc);
        setParam (proc, "drive", drive);
        setParam (proc, "os", 0.0f);
        silence (proc, 4);
        std::vector<float> note;
        renderNote (proc, note, 33, 127, (int) sr, -1);
        const int start = (int) std::lround (0.05 * sr);
        const int count = (int) std::lround (0.40 * sr);
        const float thd = thdOf (note.data() + start, count, 55.0f, sr);
        measure (drive == 0.0f ? "thd_drive0" : drive == 25.0f ? "thd_drive25" : drive == 50.0f ? "thd_drive50" : drive == 75.0f ? "thd_drive75" : "thd_drive100", thd);
        if (previous >= 0.0f)
            expect (thd > previous, "drive THD monotonic");
        previous = thd;
    }

    TrunkRattleAudioProcessor cold;
    prepareClean (cold);
    setParam (cold, "warmth", 0.0f);
    std::vector<float> coldNote;
    renderNote (cold, coldNote, 33, 127, (int) sr, -1);

    TrunkRattleAudioProcessor hot;
    prepareClean (hot);
    setParam (hot, "warmth", 100.0f);
    silence (hot, 4);
    std::vector<float> hotNote;
    renderNote (hot, hotNote, 33, 127, (int) sr, -1);

    const int start = (int) std::lround (0.08 * sr);
    const int count = (int) std::lround (0.40 * sr);
    const float h1 = goertzel (hotNote.data() + start, count, 55.0f, sr);
    const float h2 = goertzel (hotNote.data() + start, count, 110.0f, sr);
    const float dbc = 20.0f * std::log10 (std::max (h2, 1.0e-9f) / std::max (h1, 1.0e-9f));
    measure ("warmth_h2_dbc", dbc);
    expect (dbc > -30.0f, "warmth second harmonic", std::to_string (dbc));

    TrunkRattleAudioProcessor coldBody;
    prepareClean (coldBody);
    std::vector<float> coldBodyNote;
    renderNote (coldBody, coldBodyNote, 44, 127, (int) sr, -1);
    TrunkRattleAudioProcessor hotBody;
    prepareClean (hotBody);
    setParam (hotBody, "warmth", 100.0f);
    silence (hotBody, 4);
    std::vector<float> hotBodyNote;
    renderNote (hotBody, hotBodyNote, 44, 127, (int) sr, -1);
    const float cold100 = goertzel (coldBodyNote.data() + start, count, 100.0f, sr);
    const float hot100 = goertzel (hotBodyNote.data() + start, count, 100.0f, sr);
    measure ("warmth_100hz_ratio", hot100 / std::max (cold100, 1.0e-9f));
    expect (hot100 > cold100, "warmth raises energy near 100 Hz");
}

void testTone()
{
    const double sr = 48000.0;
    float previous = -1.0f;
    float low = 0.0f;
    float high = 0.0f;

    for (float tone : { 0.0f, 50.0f, 100.0f })
    {
        TrunkRattleAudioProcessor proc;
        prepareClean (proc);
        setParam (proc, "drive", 80.0f);
        setParam (proc, "tone", tone);
        setParam (proc, "os", 0.0f);
        silence (proc, 4);
        std::vector<float> note;
        renderNote (proc, note, 36, 127, (int) sr, -1);
        const int start = (int) std::lround (0.05 * sr);
        const float energy = bandEnergy1to8k (note.data() + start, (int) std::lround (0.30 * sr), sr);
        measure (tone == 0.0f ? "tone0_hf" : tone == 50.0f ? "tone50_hf" : "tone100_hf", energy);
        if (tone == 0.0f)
            low = energy;
        if (tone == 100.0f)
            high = energy;
        if (previous >= 0.0f)
            expect (energy > previous, "tone HF monotonic");
        previous = energy;
    }

    const float db = 10.0f * std::log10 (std::max (high, 1.0e-12f) / std::max (low, 1.0e-12f));
    measure ("tone_hf_db", db);
    expect (db >= 15.0f, "tone open vs dark >= 15 dB", std::to_string (db));
}

void testLimiter()
{
    TrunkRattleAudioProcessor proc;
    proc.prepareToPlay (48000.0, 128);
    setParam (proc, "punch", 100.0f);
    setParam (proc, "decay", 70.0f);
    setParam (proc, "drive", 100.0f);
    setParam (proc, "warmth", 100.0f);
    setParam (proc, "tone", 100.0f);
    setParam (proc, "glide", 0.0f);
    setParam (proc, "sub", 1.0f);
    setParam (proc, "compress", 100.0f);
    setParam (proc, "out", 12.0f);
    setParam (proc, "os", 2.0f);
    silence (proc, 4);

    std::vector<float> note;
    renderNote (proc, note, 36, 127, 48000, -1);
    float peak = 0.0f;
    bool finite = true;
    for (float sample : note)
    {
        if (! std::isfinite (sample))
            finite = false;
        peak = std::max (peak, std::abs (sample));
    }
    measure ("limiter_peak", peak);
    expect (finite, "limiter output finite");
    expect (peak <= 1.0f, "no sample above 0 dBFS", std::to_string (peak));
    expect (peak <= 0.989f, "safety ceiling holds", std::to_string (peak));
}

void testStress()
{
    TrunkRattleAudioProcessor proc;
    proc.prepareToPlay (48000.0, 128);
    setParam (proc, "punch", 80.0f);
    setParam (proc, "decay", 30.0f);
    setParam (proc, "drive", 60.0f);
    setParam (proc, "warmth", 50.0f);
    setParam (proc, "sub", 1.0f);
    setParam (proc, "os", 1.0f);
    silence (proc, 4);

    juce::AudioBuffer<float> buffer (2, 128);
    juce::MidiBuffer midi;
    midi.ensureSize (2048);
    bool finite = true;
    bool denormal = false;

    gAudioThread.store (GetCurrentThreadId());
    gAllocs.store (0);

    const int blocks = (int) (48000.0 / 128.0 * 10.0);
    for (int b = 0; b < blocks; ++b)
    {
        buffer.clear();
        midi.clear();
        if ((b % 12) == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, 36 + (b % 24), (juce::uint8) (70 + (b % 50))), 0);
        if ((b % 12) == 6)
            midi.addEvent (juce::MidiMessage::noteOff (1, 36 + ((b - 6) % 24)), 10);
        if ((b % 20) == 0)
            midi.addEvent (juce::MidiMessage::pitchWheel (1, 8192 + (b % 2000) - 1000), 4);
        if ((b % 30) == 0)
            proc.apvts.getRawParameterValue ("punch")->store (20.0f + (float) (b % 70));
        gCountAllocs.store (1);
        proc.processBlock (buffer, midi);
        gCountAllocs.store (0);

        for (int i = 0; i < 128; ++i)
        {
            const float sample = buffer.getSample (0, i);
            if (! std::isfinite (sample))
                finite = false;
            if (sample != 0.0f && std::fpclassify (sample) == FP_SUBNORMAL)
                denormal = true;
        }
    }

    const auto allocs = gAllocs.load();
    gCountAllocs.store (0);
    measure ("audio_thread_allocs", (double) allocs);
    expect (finite, "stress output finite");
    expect (! denormal, "stress output has no denormals");
    expect (allocs == 0, "no allocations on the audio thread", std::to_string (allocs));
}

void testStateAndPresets()
{
    TrunkRattleAudioProcessor proc;
    setParam (proc, "punch", 12.5f);
    setParam (proc, "decay", 88.0f);
    setParam (proc, "drive", 3.0f);
    setParam (proc, "warmth", 91.0f);
    setParam (proc, "tone", 17.0f);
    setParam (proc, "glide", 64.0f);
    setParam (proc, "sub", 0.0f);
    setParam (proc, "compress", 9.0f);
    setParam (proc, "out", -7.5f);
    setParam (proc, "os", 2.0f);
    proc.setUiScale (4);
    proc.animate.store (false);
    proc.warmthFx.store (false);

    juce::MemoryBlock block;
    proc.getStateInformation (block);

    TrunkRattleAudioProcessor restored;
    restored.setStateInformation (block.getData(), (int) block.getSize());
    expect (std::abs (getParam (restored, "punch") - 12.5f) < 0.2f, "state punch");
    expect (std::abs (getParam (restored, "out") - -7.5f) < 0.2f, "state out");
    expect (std::abs (getParam (restored, "warmth") - 91.0f) < 0.2f, "state warmth");
    expect (getParam (restored, "sub") < 0.5f, "state sub");
    expect ((int) std::lround (getParam (restored, "os")) == 2, "state oversampling");
    expect (restored.getUiScale() == 4, "state ui scale");
    expect (! restored.animate.load(), "state animate");
    expect (! restored.warmthFx.load(), "state warmth fx");

    restored.setStateInformation (nullptr, 0);
    expect (std::isfinite (getParam (restored, "punch")), "empty state stays finite");

    const char garbage[] = "this is not xml";
    restored.setStateInformation (garbage, (int) sizeof (garbage));
    expect (std::isfinite (getParam (restored, "decay")), "garbage state does not crash");

    expect (proc.getNumPrograms() == 12, "twelve programs");
    for (int i = 0; i < 12; ++i)
    {
        expect (juce::String (PresetManager::factoryName (i)).isNotEmpty(), "factory name");
        proc.setCurrentProgram (i);
        int size = 0;
        const char* xmlData = PresetManager::factoryXml (i, size);
        auto xml = juce::XmlDocument::parse (juce::String::fromUTF8 (xmlData, size));
        expect (xml != nullptr && xml->hasTagName ("TrunkRattlePreset"), "factory xml parses");
    }

    proc.setCurrentProgram (0);
    expect (std::abs (getParam (proc, "warmth") - 45.0f) < 0.2f, "Crenshaw warmth");
    proc.setCurrentProgram (3);
    expect (getParam (proc, "sub") < 0.5f, "Short Spinz sub off");
    proc.setCurrentProgram (7);
    expect (std::abs (getParam (proc, "drive") - 100.0f) < 0.2f, "Blown Speaker drive");
}

void testAssetsAndUi()
{
    expect (rattleToLevel (0.0f) == 0, "rattle 0");
    expect (rattleToLevel (100.0f) == 10, "rattle 100");
    expect (rattleToLevel (50.0f) == 5, "rattle 50");
    expect (rattleToLevel (-20.0f) == 0, "rattle clamp low");
    expect (rattleToLevel (1000.0f) == 10, "rattle clamp high");
    expect (warmthStageFor (0.0f) == 0 && warmthStageFor (16.0f) == 0, "warmth stage 0");
    expect (warmthStageFor (17.0f) == 1 && warmthStageFor (49.0f) == 1, "warmth stage 1");
    expect (warmthStageFor (50.0f) == 2 && warmthStageFor (83.0f) == 2, "warmth stage 2");
    expect (warmthStageFor (84.0f) == 3 && warmthStageFor (100.0f) == 3, "warmth stage 3");
    expect (warmthRemapIndex (8, 0) == 19, "M2 to C2");
    expect (warmthRemapIndex (7, 3) == 16, "M1 to R1");
    expect (warmthRemapIndex (8, 1) == 8, "stage 1 identity");

    SpriteBank bank;
    expect (bank.load(), "sprite bank loads");
    static const int goldF0[] = { 1101, 1181, 1287, 1359, 1474, 1593, 1822, 1961, 2239, 2405, 2535 };
    int previousGold = -1;
    for (int level = 0; level < 11; ++level)
    {
        for (int frame = 0; frame < 3; ++frame)
        {
            const auto& image = bank.scene (level, frame);
            expect (image.width == 224 && image.height == 88, "scene size");
            expect (image.foreignColours == 0 && image.partialAlpha == 0, "scene palette");
            expect (image.countTransparent() == 0, "scene opaque");
        }
        expect (bank.scene (level, 0).pixels != bank.scene (level, 1).pixels, "f0 differs from f1");
        expect (bank.scene (level, 0).pixels != bank.scene (level, 2).pixels, "f0 differs from f2");
        expect (bank.scene (level, 1).pixels != bank.scene (level, 2).pixels, "f1 differs from f2");
        const int gold = bank.scene (level, 0).countValue (10) + bank.scene (level, 0).countValue (11) + bank.scene (level, 0).countValue (12);
        expect (gold == goldF0[level], "gold count");
        if (previousGold >= 0)
            expect (gold > previousGold, "gold monotonic");
        previousGold = gold;
    }

    expect (bank.frameImage().width == 260 && bank.frameImage().height == 200, "frame size");
    expect (bank.frameImage().countTransparent() == 19700, "frame transparent count");
    expect (bank.frameImage().opaqueOutside (18, 28, 241, 115), "transparent pixels stay in the scene");
    expect (bank.frameImage().foreignColours == 0 && bank.frameImage().partialAlpha == 0, "frame palette");
    expect (bank.goldStrip().width == 24 && bank.goldStrip().height == 1536, "gold strip");
    expect (bank.smallStrip().width == 14 && bank.smallStrip().height == 448, "small strip");

    TrunkRattleAudioProcessor proc;
    proc.prepareToPlay (48000.0, 128);
    setParam (proc, "warmth", 0.0f);
    proc.warmthFx.store (true);
    auto editor = std::unique_ptr<juce::AudioProcessorEditor> (proc.createEditor());
    auto* ui = dynamic_cast<TrunkRattleAudioProcessorEditor*> (editor.get());
    expect (ui != nullptr, "editor type");
    expect (! ui->isAnimating(), "editor idle timer stopped");

    int sx = -1;
    int sy = -1;
    const auto& base = bank.scene (0, 0);
    for (int y = 8; y < 80 && sx < 0; ++y)
        for (int x = 8; x < 216; ++x)
            if (base.at (x, y) == 8)
            {
                sx = x;
                sy = y;
                break;
            }
    expect (sx >= 0, "scene contains M2");

    auto shot = ui->createComponentSnapshot (ui->getLocalBounds());
    const int scale = 3;
    const auto cool = shot.getPixelAt ((18 + sx) * scale + 1, (28 + sy) * scale + 1);
    expect (cool.getRed() == 0x3C && cool.getGreen() == 0xE2 && cool.getBlue() == 0xF2, "warmth remap in snapshot");

    const auto credit = shot.getPixelAt (218 * scale + 1, 12 * scale + 1);
    expect (credit.getRed() == 0xF5 && credit.getGreen() == 0xC8 && credit.getBlue() == 0x4C, "by n-f.pro credit");

    setParam (proc, "punch", 100.0f);
    setParam (proc, "drive", 100.0f);
    proc.currentEnvLevel.store (1.0f);
    ui->advanceAnimation();
    expect (ui->isAnimating(), "animation timer runs");

    int dx = -1;
    int dy = -1;
    const auto& loud = bank.scene (10, 0);
    for (int y = 8; y < 80 && dx < 0; ++y)
        for (int x = 8; x < 216; ++x)
            if (base.at (x, y) != loud.at (x, y))
            {
                dx = x;
                dy = y;
                break;
            }
    auto loudShot = ui->createComponentSnapshot (ui->getLocalBounds());
    const auto got = loudShot.getPixelAt ((18 + dx) * scale + 1, (28 + dy) * scale + 1);
    const int mapped = warmthRemapIndex (loud.at (dx, dy), warmthStageFor (0.0f));
    const auto expected = paletteColour (mapped);
    expect (got.getRed() == expected.getRed() && got.getGreen() == expected.getGreen() && got.getBlue() == expected.getBlue(),
            "live level snapshot");

    proc.currentEnvLevel.store (0.0f);
    ui->advanceAnimation();
    expect (! ui->isAnimating(), "timer stops when idle");

    ui->pressNative (120, 70, false);
    expect (ui->getPlaqueText().contains ("C1"), "plaque names C1");
    expect (ui->getPlaqueText().contains ("32.7"), "plaque shows sub frequency");

    juce::AudioBuffer<float> buffer (2, 128);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    for (int i = 0; i < 20; ++i)
    {
        buffer.clear();
        proc.processBlock (buffer, midi);
        peak = std::max (peak, peakOf (buffer.getReadPointer (0), buffer.getNumSamples()));
    }
    measure ("click_peak", peak);
    expect (peak > 0.02f, "trunk click triggers a note");
    expect (proc.lastActiveMidiNote.load() == 36, "click note is 36");
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::cout << "Trunk Rattle tests\n";
    testSilence();
    testPitch();
    testPunch();
    testDecay();
    testGlide();
    testSub();
    testDriveAndWarmth();
    testTone();
    testLimiter();
    testStress();
    testStateAndPresets();
    testAssetsAndUi();
    std::cout << (gFailed == 0 ? "ALL TESTS PASSED\n" : "TESTS FAILED\n");
    std::cout << "failures " << gFailed << "\n";
    return gFailed == 0 ? 0 : 1;
}
