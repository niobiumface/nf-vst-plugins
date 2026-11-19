#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace params
{
// IDs are permanent once released - never rename.
// Per oscillator: "a_<key>" / "b_<key>" (see oscId). Filters "f1_<key>" / "f2_<key>". Mod slots "m<n>_src/dst/amt".
inline constexpr const char* oscKeys[] = { "on", "pos", "interp", "oct", "semi", "fine", "level", "pan", "uni", "detune",
                                           "spread", "phase", "w1type", "w1amt", "w2type", "w2amt", "shift", "comb", "teeth",
                                           "tilt", "blur" };
inline constexpr int numOscKeys = 21;
inline constexpr const char* filterKeys[] = { "on", "type", "cutoff", "reso", "drive", "env", "key" };
inline constexpr int numFilterKeys = 7;

inline juce::String oscId (int o, const char* key) { return juce::String (o == 0 ? "a_" : "b_") + key; }
inline juce::String filterId (int f, const char* key) { return juce::String (f == 0 ? "f1_" : "f2_") + key; }
inline juce::String slotId (int s, const char* key) { return "m" + juce::String (s + 1) + "_" + key; }

inline constexpr auto subLevel = "sub_level", subOct = "sub_oct", subShape = "sub_shape";
inline constexpr auto noiseLevel = "noise_level", noiseColor = "noise_color";
inline constexpr auto froute = "filter_route", fbal = "filter_bal";
inline constexpr auto ampA = "amp_a", ampD = "amp_d", ampS = "amp_s", ampR = "amp_r", ampVel = "amp_vel";
inline constexpr auto fenvA = "fenv_a", fenvD = "fenv_d", fenvS = "fenv_s", fenvR = "fenv_r";
inline constexpr auto menvA = "menv_a", menvD = "menv_d", menvS = "menv_s", menvR = "menv_r";
inline constexpr auto lfo1Rate = "lfo1_rate", lfo1Shape = "lfo1_shape", lfo1Retrig = "lfo1_retrig";
inline constexpr auto lfo2Rate = "lfo2_rate", lfo2Shape = "lfo2_shape", lfo2Retrig = "lfo2_retrig";
inline constexpr auto drainFreeze = "drain_freeze", drainAmount = "drain_amount", drainScatter = "drain_scatter", drainTarget = "drain_target";
inline constexpr auto mode = "voice_mode", glide = "glide", bendRange = "bend_range", output = "output", bypass = "bypass";

inline const juce::StringArray interpNames { "Linear", "Spectral" };
inline const juce::StringArray warpNames { "Off", "Bend", "Sync", "Fold", "Formant", "Mirror", "Quantize", "PWM", "FM" };
inline const juce::StringArray filterTypeNames { "Ladder 12", "Ladder 24", "SVF LP", "SVF BP", "SVF HP", "Notch", "Peak" };
inline const juce::StringArray routeNames { "Serial", "Parallel", "Split" };
inline const juce::StringArray subOctNames { "-1 Oct", "-2 Oct" };
inline const juce::StringArray subShapeNames { "Sine", "Triangle", "Square" };
inline const juce::StringArray noiseNames { "White", "Pink", "Brown" };
inline const juce::StringArray lfoShapeNames { "Sine", "Triangle", "Saw", "Square", "S&H", "Smooth" };
inline const juce::StringArray srcNames { "Off", "LFO 1", "LFO 2", "Mod Env", "Filter Env", "Velocity", "Mod Wheel", "Key", "Random", "Pressure" };
inline const juce::StringArray dstNames { "Off", "Pos A", "Pos B", "Pos A+B", "Warp 1 A", "Warp 2 A", "Warp 1 B", "Warp 2 B", "Pitch",
                                          "Pitch A", "Pitch B", "Level A", "Level B", "Cutoff 1", "Cutoff 2", "Cutoff 1+2", "Resonance",
                                          "Shift A", "Shift B", "Tilt", "Blur", "Pan", "Sub", "Noise" };
inline const juce::StringArray drainTargetNames { "A", "B", "A+B" };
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

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    using P = AudioParameterFloat;
    using A = AudioParameterFloatAttributes;

    auto db    = A().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1); });
    auto pct   = A().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); });
    auto bip   = A().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return (v > 0.5f ? "+" : "") + String (roundToInt (v)); });
    auto st    = A().withLabel ("st").withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1); });
    auto cents = A().withLabel ("ct").withStringFromValueFunction ([] (float v, int) { return (v > 0.5f ? "+" : "") + String (roundToInt (v)); });
    auto num   = A().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); });
    auto oct   = A().withStringFromValueFunction ([] (float v, int) { const int i = roundToInt (v); return (i > 0 ? "+" : "") + String (i); });
    auto hz    = A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return hzText (v); });
    auto lfoHz = A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return String (v, v < 1.0f ? 2 : 1); });
    auto tm    = A().withStringFromValueFunction ([] (float v, int) { return timeText (v); });
    auto tilt  = A().withLabel ("dB/oct").withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1); });
    auto teeth = A().withStringFromValueFunction ([] (float v, int) { return String (v, 1); });
    auto ph    = A().withStringFromValueFunction ([] (float v, int) { return v >= 99.9f ? String ("RAND") : String (roundToInt (v * 3.6f)); });
    auto gl    = A().withStringFromValueFunction ([] (float v, int) { return v < 0.0015f ? String ("OFF") : timeText (v); });

    AudioProcessorValueTreeState::ParameterLayout l;
    for (int o = 0; o < 2; ++o)
    {
        auto id = [o] (const char* k) { return ParameterID { oscId (o, k), 1 }; };
        auto nm = [o] (const char* n) { return String ("Osc ") + (o == 0 ? "A " : "B ") + n; };
        l.add (std::make_unique<AudioParameterBool> (id ("on"), nm ("On"), true));
        l.add (std::make_unique<P> (id ("pos"),    nm ("Position"), NormalisableRange<float> (0.0f, 100.0f, 0.01f), 0.0f, pct));
        l.add (std::make_unique<AudioParameterChoice> (id ("interp"), nm ("Interpolation"), interpNames, 1));
        l.add (std::make_unique<P> (id ("oct"),    nm ("Octave"), NormalisableRange<float> (-3.0f, 3.0f, 1.0f), 0.0f, oct));
        l.add (std::make_unique<P> (id ("semi"),   nm ("Semi"), NormalisableRange<float> (-12.0f, 12.0f, 1.0f), 0.0f, st));
        l.add (std::make_unique<P> (id ("fine"),   nm ("Fine"), NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, cents));
        l.add (std::make_unique<P> (id ("level"),  nm ("Level"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), o == 0 ? 80.0f : 0.0f, pct));
        l.add (std::make_unique<P> (id ("pan"),    nm ("Pan"), NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, bip));
        l.add (std::make_unique<P> (id ("uni"),    nm ("Unison"), NormalisableRange<float> (1.0f, 8.0f, 1.0f), 1.0f, num));
        l.add (std::make_unique<P> (id ("detune"), nm ("Detune"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 25.0f, pct));
        l.add (std::make_unique<P> (id ("spread"), nm ("Spread"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 60.0f, pct));
        l.add (std::make_unique<P> (id ("phase"),  nm ("Phase"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, ph));
        l.add (std::make_unique<AudioParameterChoice> (id ("w1type"), nm ("Warp 1"), warpNames, 0));
        l.add (std::make_unique<P> (id ("w1amt"),  nm ("Warp 1 Amount"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
        l.add (std::make_unique<AudioParameterChoice> (id ("w2type"), nm ("Warp 2"), warpNames, 0));
        l.add (std::make_unique<P> (id ("w2amt"),  nm ("Warp 2 Amount"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
        l.add (std::make_unique<P> (id ("shift"),  nm ("Formant Shift"), NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, st));
        l.add (std::make_unique<P> (id ("comb"),   nm ("Comb"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
        l.add (std::make_unique<P> (id ("teeth"),  nm ("Comb Teeth"), NormalisableRange<float> (1.5f, 24.0f, 0.01f, 0.5f), 2.0f, teeth));
        l.add (std::make_unique<P> (id ("tilt"),   nm ("Tilt"), NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f, tilt));
        l.add (std::make_unique<P> (id ("blur"),   nm ("Blur"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    }

    l.add (std::make_unique<P> (ParameterID { subLevel, 1 }, "Sub Level", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { subOct, 1 }, "Sub Octave", subOctNames, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { subShape, 1 }, "Sub Shape", subShapeNames, 0));
    l.add (std::make_unique<P> (ParameterID { noiseLevel, 1 }, "Noise Level", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { noiseColor, 1 }, "Noise Color", noiseNames, 0));

    for (int f = 0; f < 2; ++f)
    {
        auto id = [f] (const char* k) { return ParameterID { filterId (f, k), 1 }; };
        auto nm = [f] (const char* n) { return String ("Filter ") + (f == 0 ? "1 " : "2 ") + n; };
        l.add (std::make_unique<AudioParameterBool> (id ("on"), nm ("On"), f == 0));
        l.add (std::make_unique<AudioParameterChoice> (id ("type"), nm ("Type"), filterTypeNames, f == 0 ? 1 : 2));
        l.add (std::make_unique<P> (id ("cutoff"), nm ("Cutoff"), logRange (20.0f, 20000.0f), f == 0 ? 6000.0f : 8000.0f, hz));
        l.add (std::make_unique<P> (id ("reso"),   nm ("Resonance"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 15.0f, pct));
        l.add (std::make_unique<P> (id ("drive"),  nm ("Drive"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
        l.add (std::make_unique<P> (id ("env"),    nm ("Env"), NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, bip));
        l.add (std::make_unique<P> (id ("key"),    nm ("Key"), NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pct));
    }
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { froute, 1 }, "Filter Routing", routeNames, 0));
    l.add (std::make_unique<P> (ParameterID { fbal, 1 }, "Filter Balance", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pct));

    auto envT = [&] (const char* id, const char* name, float def, float lo, float hi)
    { l.add (std::make_unique<P> (ParameterID { id, 1 }, name, logRange (lo, hi), def, tm)); };
    auto sus = [&] (const char* id, const char* name, float def)
    { l.add (std::make_unique<P> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 100.0f, 0.1f), def, pct)); };
    envT (ampA, "Amp Attack", 0.004f, 0.0005f, 12.0f);   envT (ampD, "Amp Decay", 0.5f, 0.002f, 20.0f);
    sus (ampS, "Amp Sustain", 80.0f);                     envT (ampR, "Amp Release", 0.3f, 0.002f, 20.0f);
    sus (ampVel, "Amp Velocity", 40.0f);
    envT (fenvA, "Filter Attack", 0.004f, 0.0005f, 12.0f); envT (fenvD, "Filter Decay", 0.5f, 0.002f, 20.0f);
    sus (fenvS, "Filter Sustain", 30.0f);                   envT (fenvR, "Filter Release", 0.4f, 0.002f, 20.0f);
    envT (menvA, "Mod Attack", 0.01f, 0.0005f, 20.0f);    envT (menvD, "Mod Decay", 1.5f, 0.002f, 30.0f);
    sus (menvS, "Mod Sustain", 0.0f);                       envT (menvR, "Mod Release", 0.8f, 0.002f, 30.0f);

    l.add (std::make_unique<P> (ParameterID { lfo1Rate, 1 }, "LFO 1 Rate", logRange (0.02f, 40.0f), 0.3f, lfoHz));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { lfo1Shape, 1 }, "LFO 1 Shape", lfoShapeNames, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { lfo1Retrig, 1 }, "LFO 1 Retrigger", false));
    l.add (std::make_unique<P> (ParameterID { lfo2Rate, 1 }, "LFO 2 Rate", logRange (0.02f, 40.0f), 5.0f, lfoHz));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { lfo2Shape, 1 }, "LFO 2 Shape", lfoShapeNames, 1));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { lfo2Retrig, 1 }, "LFO 2 Retrigger", true));

    for (int s = 0; s < 4; ++s)
    {
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { slotId (s, "src"), 1 }, "Mod " + String (s + 1) + " Source", srcNames, 0));
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { slotId (s, "dst"), 1 }, "Mod " + String (s + 1) + " Destination", dstNames, 0));
        l.add (std::make_unique<P> (ParameterID { slotId (s, "amt"), 1 }, "Mod " + String (s + 1) + " Amount", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, bip));
    }

    l.add (std::make_unique<AudioParameterBool> (ParameterID { drainFreeze, 1 }, "Soul Drain Freeze", false));
    l.add (std::make_unique<P> (ParameterID { drainAmount, 1 }, "Soul Drain", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { drainScatter, 1 }, "Soul Drain Scatter", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { drainTarget, 1 }, "Soul Drain Target", drainTargetNames, 2));

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { mode, 1 }, "Voice Mode", modeNames, 0));
    l.add (std::make_unique<P> (ParameterID { glide, 1 }, "Glide", NormalisableRange<float> (0.0f, 2.0f, 0.001f, 0.4f), 0.0f, gl));
    l.add (std::make_unique<P> (ParameterID { bendRange, 1 }, "Bend Range", NormalisableRange<float> (1.0f, 24.0f, 1.0f), 2.0f, st));
    l.add (std::make_unique<P> (ParameterID { output, 1 }, "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, db));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { bypass, 1 }, "Bypass", false));
    return l;
}
} // namespace params
