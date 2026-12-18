#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace params
{
// IDs are permanent once released - never rename.
inline constexpr auto mode     = "mode";     // 0 chorus, 1 flange, 2 phase
inline constexpr auto voices   = "voices";   // 1 .. 6
inline constexpr auto rate     = "rate";     // Hz
inline constexpr auto depth    = "depth";    // %
inline constexpr auto feedback = "feedback"; // %, -95 .. 95
inline constexpr auto spread   = "spread";   // %
inline constexpr auto mix      = "mix";      // %
inline constexpr auto output   = "output";   // dB
inline constexpr auto bypass   = "bypass";

inline constexpr float rateMin = 0.02f, rateMax = 10.0f;

inline juce::NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi,
             [] (float a, float b, float x) { return a * std::pow (b / a, x); },
             [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
             [] (float, float, float v) { return v; } };
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    using P = AudioParameterFloat;
    using A = AudioParameterFloatAttributes;

    auto db    = A().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1); });
    auto pct   = A().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); });
    auto rateT = A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return String (v, v < 1.0f ? 2 : 1); });

    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { mode, 1 }, "Mode", StringArray { "Chorus", "Flange", "Phase" }, 0));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { voices, 1 }, "Voices", 1, 6, 3));
    l.add (std::make_unique<P> (ParameterID { rate, 1 },     "Rate",     logRange (rateMin, rateMax), 0.6f, rateT));
    l.add (std::make_unique<P> (ParameterID { depth, 1 },    "Depth",    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pct));
    l.add (std::make_unique<P> (ParameterID { feedback, 1 }, "Feedback", NormalisableRange<float> (-95.0f, 95.0f, 0.1f), 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { spread, 1 },   "Spread",   NormalisableRange<float> (0.0f, 100.0f, 0.1f), 60.0f, pct));
    l.add (std::make_unique<P> (ParameterID { mix, 1 },      "Mix",      NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pct));
    l.add (std::make_unique<P> (ParameterID { output, 1 },   "Output",   NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, db));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { bypass, 1 }, "Bypass", false));
    return l;
}
} // namespace params
