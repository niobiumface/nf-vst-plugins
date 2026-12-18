#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <dsp/VariMu.h>

namespace params
{
// IDs are permanent once released - never rename.
inline constexpr auto input     = "input";      // 0..10 (panel scale), -20..+20 dB into the 6BC8
inline constexpr auto attack    = "attack";     // 1..9, M1..M3
inline constexpr auto recovery  = "recovery";   // 1..6, HOLD
inline constexpr auto output    = "output";     // -6..+24 dB, 1 dB detents
inline constexpr auto impedance = "impedance";  // 200 / 600 ohm
inline constexpr auto balance   = "balance";    // push-pull BAL trim
inline constexpr auto meter     = "meter";      // VU source: input, gain reduction, output
inline constexpr auto bypass    = "bypass";     // the POWER switch (on = not bypassed)
inline constexpr auto mix       = "mix";        // parallel compression, 0..100 %
inline constexpr auto sidechain = "schpf";      // sidechain high-pass, 25 (stock) .. 400 Hz
inline constexpr auto stereo    = "stereo";     // linked, dual mono, mid/side

inline constexpr float scMin = 25.0f, scMax = 400.0f;

inline float inputDb (float pos) noexcept { return -20.0f + 4.0f * pos; }

inline const juce::StringArray attackNames { "1", "2", "3", "4", "5", "6", "7", "8", "9", "M1", "M2", "M3" };
inline const juce::StringArray recoveryNames { "1", "2", "3", "4", "5", "6", "HOLD" };

inline juce::String attackText (int i)
{
    i = juce::jlimit (0, sdsp::VariMu::numAttack - 1, i);
    const float ms = sdsp::VariMu::attackMs[(size_t) i];
    const auto t = ms < 1.0f ? juce::String (ms, 2) + " ms" : juce::String (ms, 1) + " ms";
    switch (i)
    {
        case 9:  return "M1  fast, grabby  " + t;
        case 10: return "M2  soft wide knee  " + t;
        case 11: return "M3  slow glue  " + t;
        default: return attackNames[i] + "  " + t;
    }
}

inline juce::String recoveryText (int i)
{
    i = juce::jlimit (0, sdsp::VariMu::numRecovery - 1, i);
    if (i == sdsp::VariMu::numRecovery - 1) return "HOLD  30 s";
    const float s = sdsp::VariMu::recoveryS[(size_t) i];
    return recoveryNames[i] + "  " + (s < 1.0f ? juce::String (juce::roundToInt (s * 1000.0f)) + " ms" : juce::String (s, 1) + " s");
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    using P = AudioParameterFloat;
    using A = AudioParameterFloatAttributes;

    auto inT  = A().withStringFromValueFunction ([] (float v, int) { return String (v, 1); });
    auto dbT  = A().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return (v > 0.0f ? "+" : "") + String (roundToInt (v)); });
    auto balT = A().withStringFromValueFunction ([] (float v, int) { return (v > 0.0f ? "+" : "") + String (v, 2); });

    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<P> (ParameterID { input, 1 }, "Input", NormalisableRange<float> (0.0f, 10.0f, 0.01f), 5.0f, inT));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { attack, 1 }, "Attack", attackNames, 4));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { recovery, 1 }, "Recovery", recoveryNames, 2));
    l.add (std::make_unique<P> (ParameterID { output, 1 }, "Output", NormalisableRange<float> (-6.0f, 24.0f, 1.0f), 0.0f, dbT));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { impedance, 1 }, "Impedance", StringArray { "200 Ohm", "600 Ohm" }, 1));
    l.add (std::make_unique<P> (ParameterID { balance, 1 }, "Balance", NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f, balT));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { meter, 1 }, "Meter", StringArray { "Input", "Gain Reduction", "Output" }, 1));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { bypass, 1 }, "Bypass", false));
    l.add (std::make_unique<P> (ParameterID { mix, 2 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                                A().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); })));
    l.add (std::make_unique<P> (ParameterID { sidechain, 2 }, "SC High-Pass",
                                NormalisableRange<float> (scMin, scMax,
                                                          [] (float a, float b, float x) { return a * std::pow (b / a, x); },
                                                          [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
                                                          [] (float, float, float v) { return v; }),
                                scMin, A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return v < scMin + 0.5f ? String ("OFF") : String (roundToInt (v)); })));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { stereo, 2 }, "Stereo", StringArray { "Linked", "Dual Mono", "Mid/Side" }, 0));
    return l;
}
} // namespace params
