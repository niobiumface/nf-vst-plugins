#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace params
{
// IDs are permanent once released - never rename.
inline constexpr auto drive  = "drive";
inline constexpr auto bits   = "bits";
inline constexpr auto rate   = "rate";
inline constexpr auto jitter = "jitter";
inline constexpr auto tone   = "tone";
inline constexpr auto mode   = "mode";   // 0 linear, 1 mu-law
inline constexpr auto mix    = "mix";
inline constexpr auto output = "output";
inline constexpr auto bypass = "bypass";

inline constexpr float rateMin = 200.0f, rateMax = 48000.0f; // rateMax = decimation off
inline constexpr float toneMin = 500.0f, toneMax = 20000.0f; // toneMax = filter off

inline bool rateOff (float hz) noexcept { return hz >= rateMax - 1.0f; }
inline bool toneOff (float hz) noexcept { return hz >= toneMax - 1.0f; }

inline juce::NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi,
             [] (float a, float b, float x) { return a * std::pow (b / a, x); },
             [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
             [] (float, float, float v) { return v; } };
}

inline juce::String hzText (float v)
{
    return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + "K" : juce::String (juce::roundToInt (v));
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    using P = AudioParameterFloat;
    using A = AudioParameterFloatAttributes;

    auto db   = A().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1); });
    auto pct  = A().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); });
    auto bitT = A().withLabel ("bit").withStringFromValueFunction ([] (float v, int) { return String (v, 1); });
    auto rateT = A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return rateOff (v) ? String ("OFF") : hzText (v); })
                    .withValueFromStringFunction ([] (const String& s) { return s.trim().equalsIgnoreCase ("off") ? rateMax : s.getFloatValue(); });
    auto toneT = A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return toneOff (v) ? String ("OPEN") : hzText (v); })
                    .withValueFromStringFunction ([] (const String& s) { return s.trim().equalsIgnoreCase ("open") ? toneMax : s.getFloatValue(); });

    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<P> (ParameterID { drive, 1 },  "Drive",  NormalisableRange<float> (0.0f, 24.0f, 0.1f), 0.0f, db));
    l.add (std::make_unique<P> (ParameterID { bits, 1 },   "Bits",   NormalisableRange<float> (1.0f, 16.0f, 0.01f), 8.0f, bitT));
    l.add (std::make_unique<P> (ParameterID { rate, 1 },   "Rate",   logRange (rateMin, rateMax), 22050.0f, rateT));
    l.add (std::make_unique<P> (ParameterID { jitter, 1 }, "Jitter", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { tone, 1 },   "Tone",   logRange (toneMin, toneMax), toneMax, toneT));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { mode, 1 }, "Quantiser", StringArray { "Linear", "Mu-Law" }, 0));
    l.add (std::make_unique<P> (ParameterID { mix, 1 },    "Mix",    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, pct));
    l.add (std::make_unique<P> (ParameterID { output, 1 }, "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, db));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { bypass, 1 }, "Bypass", false));
    return l;
}
} // namespace params
