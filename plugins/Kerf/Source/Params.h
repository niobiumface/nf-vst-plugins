#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace params
{
// IDs are permanent once released - never rename.
inline constexpr auto drive     = "drive";      // INPUT DRIVE, -12..+24 dB
inline constexpr auto circuit   = "circuit";    // DIODE, TAPE, TUBE, HARD
inline constexpr auto knee      = "knee";       // 0 (hard) .. 100 % (soft)
inline constexpr auto split     = "split";      // 808 SPLIT on/off
inline constexpr auto splitFreq = "splitfreq";  // crossover, 40..200 Hz
inline constexpr auto lowDrive  = "lowdrive";   // low band drive relative to the main clip, -12..+12 dB
inline constexpr auto ceiling   = "ceiling";    // clip ceiling, -12..0 dBFS
inline constexpr auto output    = "output";     // -12..+12 dB
inline constexpr auto autoGain  = "autogain";   // OUTPUT follows -INPUT DRIVE
inline constexpr auto mix       = "mix";        // 0..100 %
inline constexpr auto delta     = "delta";      // listen to what the clipper removes
inline constexpr auto meter     = "meter";      // needle: dB cut / output level
inline constexpr auto bypass    = "bypass";     // the POWER switch (on = not bypassed)

inline constexpr float freqMin = 40.0f, freqMax = 200.0f;

inline const juce::StringArray circuitNames { "Diode", "Tape", "Tube", "Hard" };

inline juce::String signedDb (float v, int decimals = 1)
{
    return (v > 0.0f ? "+" : "") + juce::String (v, decimals);
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    using P = AudioParameterFloat;
    using A = AudioParameterFloatAttributes;

    auto dbT = A().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return signedDb (v); });
    auto pctT = A().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); });

    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<P> (ParameterID { drive, 1 }, "Input Drive", NormalisableRange<float> (-12.0f, 24.0f, 0.01f), 0.0f, dbT));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { circuit, 1 }, "Circuit", circuitNames, 0));
    l.add (std::make_unique<P> (ParameterID { knee, 1 }, "Knee", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pctT));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { split, 1 }, "808 Split", false));
    l.add (std::make_unique<P> (ParameterID { splitFreq, 1 }, "Split Freq",
                                NormalisableRange<float> (freqMin, freqMax,
                                                          [] (float a, float b, float x) { return a * std::pow (b / a, x); },
                                                          [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
                                                          [] (float, float, float v) { return v; }),
                                100.0f, A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); })));
    l.add (std::make_unique<P> (ParameterID { lowDrive, 1 }, "Low Drive", NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f, dbT));
    l.add (std::make_unique<P> (ParameterID { ceiling, 1 }, "Ceiling", NormalisableRange<float> (-12.0f, 0.0f, 0.1f), -0.3f,
                                A().withLabel ("dBFS").withStringFromValueFunction ([] (float v, int) { return String (v, 1); })));
    l.add (std::make_unique<P> (ParameterID { output, 1 }, "Output", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, dbT));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { autoGain, 1 }, "Auto Gain", false));
    l.add (std::make_unique<P> (ParameterID { mix, 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, pctT));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { delta, 1 }, "Delta", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { meter, 1 }, "Meter", StringArray { "dB Cut", "Output" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { bypass, 1 }, "Bypass", false));
    return l;
}
} // namespace params
