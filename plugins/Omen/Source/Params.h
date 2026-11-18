#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace params
{
// IDs are permanent once released - never rename.
inline constexpr auto type    = "type";    // RISER, DOWNLIFTER, IMPACT, REVERSE, SIREN, SHEPARD
inline constexpr auto length  = "length";  // note values / bars
inline constexpr auto cycle   = "cycle";   // MIDI (note / click only) or host-locked every N bars
inline constexpr auto gap     = "gap";     // silence before the drop (build-ups end early, the slam lands on time)
inline constexpr auto rate    = "rate";    // gate / LFO rate (note values)
inline constexpr auto pitch   = "pitch";
inline constexpr auto range   = "range";
inline constexpr auto curve   = "curve";
inline constexpr auto noise   = "noise";
inline constexpr auto reso    = "reso";
inline constexpr auto motion  = "motion";
inline constexpr auto grit    = "grit";
inline constexpr auto width   = "width";
inline constexpr auto space   = "space";
inline constexpr auto decay   = "decay";   // reverb T60
inline constexpr auto lowcut  = "lowcut";
inline constexpr auto highcut = "highcut";
inline constexpr auto slam    = "slam";
inline constexpr auto output  = "output";
inline constexpr auto bypass  = "bypass";

inline const juce::StringArray typeNames { "Riser", "Downlifter", "Impact", "Reverse", "Siren", "Shepard" };
inline const juce::StringArray lengthNames { "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars", "8 Bars", "16 Bars" };
inline constexpr double lengthBars[] = { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0 };
inline const juce::StringArray cycleNames { "MIDI", "4 Bars", "8 Bars", "16 Bars", "32 Bars" };
inline constexpr double cycleBars[] = { 0.0, 4.0, 8.0, 16.0, 32.0 };
inline const juce::StringArray gapNames { "Off", "1/16", "1/8", "1/4", "1/2" };
inline constexpr double gapBeats[] = { 0.0, 0.25, 0.5, 1.0, 2.0 };
inline const juce::StringArray rateNames { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32" };
inline constexpr double rateBeats[] = { 4.0, 2.0, 1.0, 0.5, 0.25, 0.125 };

inline constexpr float lowCutMin = 20.0f, lowCutMax = 2000.0f;    // lowCutMin = off
inline constexpr float highCutMin = 1000.0f, highCutMax = 20000.0f; // highCutMax = off
inline bool lowCutOff (float hz) noexcept  { return hz <= lowCutMin + 0.5f; }
inline bool highCutOff (float hz) noexcept { return hz >= highCutMax - 1.0f; }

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
    auto st   = A().withLabel ("st").withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1); });
    auto sec  = A().withLabel ("s").withStringFromValueFunction ([] (float v, int) { return String (v, v < 10.0f ? 1 : 0); });
    auto bend = A().withLabel ("%").withStringFromValueFunction ([] (float v, int)
                                                                 { return v < -0.5f ? "LOG " + String (roundToInt (-v)) : v > 0.5f ? "EXP " + String (roundToInt (v)) : String ("LIN"); });
    auto lcT = A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return lowCutOff (v) ? String ("OFF") : hzText (v); })
                  .withValueFromStringFunction ([] (const String& s) { return s.trim().equalsIgnoreCase ("off") ? lowCutMin : s.getFloatValue(); });
    auto hcT = A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return highCutOff (v) ? String ("OFF") : hzText (v); })
                  .withValueFromStringFunction ([] (const String& s) { return s.trim().equalsIgnoreCase ("off") ? highCutMax : s.getFloatValue(); });

    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { type, 1 },   "Type",   typeNames, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { length, 1 }, "Length", lengthNames, 4));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { cycle, 1 },  "Cycle",  cycleNames, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { gap, 1 },    "Gap",    gapNames, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { rate, 1 },   "Rate",   rateNames, 2));
    l.add (std::make_unique<P> (ParameterID { pitch, 1 },   "Pitch",    NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, st));
    l.add (std::make_unique<P> (ParameterID { range, 1 },   "Range",    NormalisableRange<float> (0.0f, 60.0f, 0.1f), 36.0f, st));
    l.add (std::make_unique<P> (ParameterID { curve, 1 },   "Curve",    NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, bend));
    l.add (std::make_unique<P> (ParameterID { noise, 1 },   "Noise",    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pct));
    l.add (std::make_unique<P> (ParameterID { reso, 1 },    "Reso",     NormalisableRange<float> (0.0f, 100.0f, 0.1f), 25.0f, pct));
    l.add (std::make_unique<P> (ParameterID { motion, 1 },  "Motion",   NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { grit, 1 },    "Grit",     NormalisableRange<float> (0.0f, 100.0f, 0.1f), 10.0f, pct));
    l.add (std::make_unique<P> (ParameterID { width, 1 },   "Width",    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 60.0f, pct));
    l.add (std::make_unique<P> (ParameterID { space, 1 },   "Space",    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 35.0f, pct));
    l.add (std::make_unique<P> (ParameterID { decay, 1 },   "Decay",    logRange (0.3f, 12.0f), 3.0f, sec));
    l.add (std::make_unique<P> (ParameterID { lowcut, 1 },  "Low Cut",  logRange (lowCutMin, lowCutMax), lowCutMin, lcT));
    l.add (std::make_unique<P> (ParameterID { highcut, 1 }, "High Cut", logRange (highCutMin, highCutMax), highCutMax, hcT));
    l.add (std::make_unique<P> (ParameterID { slam, 1 },    "Slam",     NormalisableRange<float> (0.0f, 100.0f, 0.1f), 60.0f, pct));
    l.add (std::make_unique<P> (ParameterID { output, 1 },  "Output",   NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, db));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { bypass, 1 }, "Bypass", false));
    return l;
}
} // namespace params
