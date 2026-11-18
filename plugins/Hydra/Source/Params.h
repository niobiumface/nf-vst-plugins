#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace params
{
// IDs are permanent once released - never rename.
// Per head n = 1..3: "h<n>_<name>" (see headId). Filters: "fla_..." (A) and "flb_..." (B), see filterId.
inline constexpr const char* headKeys[] = { "shape", "oct", "semi", "fine", "pw", "pwm", "uni", "detune", "curve", "spread",
                                            "blend", "level", "fm", "ring", "sync", "drift", "char", "sever", "filter" };
inline constexpr const char* filterKeys[] = { "on", "type", "cutoff", "reso", "drive", "env", "key", "vel", "fm", "fmsrc" };

inline juce::String headId (int head, const char* key) { return "h" + juce::String (head + 1) + "_" + key; }
inline juce::String filterId (int f, const char* key) { return juce::String (f == 0 ? "fla_" : "flb_") + key; }

inline constexpr auto froute    = "filter_route";
inline constexpr auto fbal      = "filter_bal";
inline constexpr auto subLevel  = "sub_level";
inline constexpr auto subOct    = "sub_oct";
inline constexpr auto subWave   = "sub_wave";
inline constexpr auto subFilter = "sub_filter";
inline constexpr auto noiseLevel  = "noise_level";
inline constexpr auto noiseColor  = "noise_color";
inline constexpr auto noiseFilter = "noise_filter";
inline constexpr auto feedback  = "feedback";
inline constexpr auto ampA = "amp_a", ampD = "amp_d", ampS = "amp_s", ampR = "amp_r", ampVel = "amp_vel";
inline constexpr auto fenvA = "fenv_a", fenvD = "fenv_d", fenvS = "fenv_s", fenvR = "fenv_r";
inline constexpr auto lfoRate  = "lfo_rate";
inline constexpr auto lfoShape = "lfo_shape";
inline constexpr auto lfoPitch = "lfo_pitch";
inline constexpr auto lfoCut   = "lfo_cut";
inline constexpr auto mode     = "voice_mode";
inline constexpr auto glide    = "glide";
inline constexpr auto bendRange = "bend_range";
inline constexpr auto output   = "output";
inline constexpr auto bypass   = "bypass";

inline const juce::StringArray octNames { "-3", "-2", "-1", "0", "+1", "+2", "+3" };
inline const juce::StringArray filterTypeNames { "Ladder 12", "Ladder 24", "SVF LP", "SVF BP", "SVF HP", "Notch", "Peak", "Comb", "Formant" };
inline const juce::StringArray routeNames { "Serial", "Parallel", "Split" };
inline const juce::StringArray abNames { "A", "B" };
inline const juce::StringArray headNames { "I", "II", "III" };
inline const juce::StringArray subOctNames { "-1 Oct", "-2 Oct" };
inline const juce::StringArray subWaveNames { "Square", "Sine" };
inline const juce::StringArray noiseNames { "White", "Pink", "Brown", "Crackle" };
inline const juce::StringArray lfoShapeNames { "Sine", "Triangle", "Saw", "Square", "S&H" };
inline const juce::StringArray modeNames { "Poly", "Mono", "Legato" };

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

inline juce::String timeText (float s)
{
    if (s < 1.0f) return juce::String (juce::roundToInt (s * 1000.0f)) + "MS";
    return juce::String (s, s < 10.0f ? 2 : 1) + "S";
}

inline juce::String shapeText (float v)
{
    static const char* n[] = { "SINE", "TRI", "SAW", "RECT", "PULSE" };
    const int i = juce::jlimit (0, 4, juce::roundToInt (v));
    if (std::abs (v - (float) i) < 0.04f) return n[i];
    const int a = (int) v;
    return juce::String (n[a]) + ">" + n[juce::jmin (4, a + 1)] + " " + juce::String (juce::roundToInt ((v - (float) a) * 100.0f));
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    using P = AudioParameterFloat;
    using A = AudioParameterFloatAttributes;

    auto db    = A().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1); });
    auto pct   = A().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); });
    auto bip   = A().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return (v > 0.5f ? "+" : "") + String (roundToInt (v)); });
    auto st    = A().withLabel ("st").withStringFromValueFunction ([] (float v, int) { return (v > 0.5f ? "+" : "") + String (roundToInt (v)); });
    auto cents = A().withLabel ("ct").withStringFromValueFunction ([] (float v, int) { return (v > 0.5f ? "+" : "") + String (roundToInt (v)); });
    auto num   = A().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); });
    auto hz    = A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return hzText (v); });
    auto lfoHz = A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return String (v, v < 1.0f ? 2 : 1); });
    auto tm    = A().withStringFromValueFunction ([] (float v, int) { return timeText (v); });
    auto shp   = A().withStringFromValueFunction ([] (float v, int) { return shapeText (v); });
    auto gl    = A().withStringFromValueFunction ([] (float v, int) { return v < 0.0015f ? String ("OFF") : timeText (v); });

    AudioProcessorValueTreeState::ParameterLayout l;
    for (int h = 0; h < 3; ++h)
    {
        auto id = [h] (const char* k) { return ParameterID { headId (h, k), 1 }; };
        auto nm = [h] (const char* n) { return "Head " + headNames[h] + " " + n; };
        l.add (std::make_unique<P> (id ("shape"),  nm ("Shape"),  NormalisableRange<float> (0.0f, 4.0f, 0.001f), 2.0f, shp));
        l.add (std::make_unique<AudioParameterChoice> (id ("oct"), nm ("Octave"), octNames, 3));
        l.add (std::make_unique<P> (id ("semi"),   nm ("Semi"),   NormalisableRange<float> (-12.0f, 12.0f, 1.0f), 0.0f, st));
        l.add (std::make_unique<P> (id ("fine"),   nm ("Fine"),   NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, cents));
        l.add (std::make_unique<P> (id ("pw"),     nm ("PW"),     NormalisableRange<float> (5.0f, 95.0f, 0.1f), 50.0f, pct));
        l.add (std::make_unique<P> (id ("pwm"),    nm ("PWM"),    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
        l.add (std::make_unique<P> (id ("uni"),    nm ("Unison"), NormalisableRange<float> (1.0f, 16.0f, 1.0f), 1.0f, num));
        l.add (std::make_unique<P> (id ("detune"), nm ("Detune"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 25.0f, pct));
        l.add (std::make_unique<P> (id ("curve"),  nm ("Detune Curve"), NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, bip));
        l.add (std::make_unique<P> (id ("spread"), nm ("Spread"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 60.0f, pct));
        l.add (std::make_unique<P> (id ("blend"),  nm ("Blend"),  NormalisableRange<float> (0.0f, 100.0f, 0.1f), 70.0f, pct));
        l.add (std::make_unique<P> (id ("level"),  nm ("Level"),  NormalisableRange<float> (0.0f, 100.0f, 0.1f), h == 0 ? 80.0f : 0.0f, pct));
        l.add (std::make_unique<P> (id ("fm"),     nm ("FM"),     NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
        l.add (std::make_unique<P> (id ("ring"),   nm ("Ring"),   NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
        l.add (std::make_unique<AudioParameterBool> (id ("sync"), nm ("Sync"), false));
        l.add (std::make_unique<P> (id ("drift"),  nm ("Drift"),  NormalisableRange<float> (0.0f, 100.0f, 0.1f), 20.0f, pct));
        l.add (std::make_unique<P> (id ("char"),   nm ("Character"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f, pct));
        l.add (std::make_unique<AudioParameterBool> (id ("sever"), nm ("Severed"), false));
        l.add (std::make_unique<AudioParameterChoice> (id ("filter"), nm ("Filter"), abNames, h == 2 ? 1 : 0));
    }

    for (int f = 0; f < 2; ++f)
    {
        auto id = [f] (const char* k) { return ParameterID { filterId (f, k), 1 }; };
        auto nm = [f] (const char* n) { return String ("Filter ") + (f == 0 ? "A " : "B ") + n; };
        l.add (std::make_unique<AudioParameterBool> (id ("on"), nm ("On"), f == 0));
        l.add (std::make_unique<AudioParameterChoice> (id ("type"), nm ("Type"), filterTypeNames, f == 0 ? 1 : 2));
        l.add (std::make_unique<P> (id ("cutoff"), nm ("Cutoff"), logRange (20.0f, 20000.0f), f == 0 ? 1800.0f : 6000.0f, hz));
        l.add (std::make_unique<P> (id ("reso"),   nm ("Resonance"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 20.0f, pct));
        l.add (std::make_unique<P> (id ("drive"),  nm ("Drive"),  NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
        l.add (std::make_unique<P> (id ("env"),    nm ("Env"),    NormalisableRange<float> (-100.0f, 100.0f, 0.1f), f == 0 ? 35.0f : 0.0f, bip));
        l.add (std::make_unique<P> (id ("key"),    nm ("Key"),    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pct));
        l.add (std::make_unique<P> (id ("vel"),    nm ("Velocity"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 20.0f, pct));
        l.add (std::make_unique<P> (id ("fm"),     nm ("FM"),     NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
        l.add (std::make_unique<AudioParameterChoice> (id ("fmsrc"), nm ("FM Source"), headNames, 0));
    }
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { froute, 1 }, "Filter Routing", routeNames, 0));
    l.add (std::make_unique<P> (ParameterID { fbal, 1 }, "Filter Balance", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pct));

    l.add (std::make_unique<P> (ParameterID { subLevel, 1 }, "Sub Level", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { subOct, 1 }, "Sub Octave", subOctNames, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { subWave, 1 }, "Sub Wave", subWaveNames, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { subFilter, 1 }, "Sub Filter", abNames, 0));
    l.add (std::make_unique<P> (ParameterID { noiseLevel, 1 }, "Noise Level", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { noiseColor, 1 }, "Noise Color", noiseNames, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { noiseFilter, 1 }, "Noise Filter", abNames, 1));
    l.add (std::make_unique<P> (ParameterID { feedback, 1 }, "Feedback", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));

    auto envT = [&] (const char* id, const char* name, float def, float lo) { l.add (std::make_unique<P> (ParameterID { id, 1 }, name, logRange (lo, 12.0f), def, tm)); };
    envT (ampA, "Amp Attack", 0.003f, 0.0005f);
    envT (ampD, "Amp Decay", 0.4f, 0.001f);
    l.add (std::make_unique<P> (ParameterID { ampS, 1 }, "Amp Sustain", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 80.0f, pct));
    envT (ampR, "Amp Release", 0.25f, 0.001f);
    l.add (std::make_unique<P> (ParameterID { ampVel, 1 }, "Amp Velocity", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 40.0f, pct));
    envT (fenvA, "Filter Attack", 0.003f, 0.0005f);
    envT (fenvD, "Filter Decay", 0.5f, 0.001f);
    l.add (std::make_unique<P> (ParameterID { fenvS, 1 }, "Filter Sustain", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f, pct));
    envT (fenvR, "Filter Release", 0.35f, 0.001f);

    l.add (std::make_unique<P> (ParameterID { lfoRate, 1 }, "LFO Rate", logRange (0.05f, 30.0f), 5.0f, lfoHz));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { lfoShape, 1 }, "LFO Shape", lfoShapeNames, 0));
    l.add (std::make_unique<P> (ParameterID { lfoPitch, 1 }, "LFO Pitch", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { lfoCut, 1 }, "LFO Cutoff", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, bip));

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { mode, 1 }, "Voice Mode", modeNames, 0));
    l.add (std::make_unique<P> (ParameterID { glide, 1 }, "Glide", NormalisableRange<float> (0.0f, 2.0f, 0.001f, 0.4f), 0.0f, gl));
    l.add (std::make_unique<P> (ParameterID { bendRange, 1 }, "Bend Range", NormalisableRange<float> (1.0f, 24.0f, 1.0f), 2.0f, st));
    l.add (std::make_unique<P> (ParameterID { output, 1 }, "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, db));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { bypass, 1 }, "Bypass", false));
    return l;
}
} // namespace params
