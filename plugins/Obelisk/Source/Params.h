#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace params
{
// IDs are permanent once released - never rename.
// layers
inline constexpr auto core    = "core";    // %, the root tone
inline constexpr auto sub     = "sub";     // %
inline constexpr auto fifth   = "fifth";   // %
inline constexpr auto swarm   = "swarm";   // %, overtone swarm
inline constexpr auto wind    = "wind";    // %, noise wind
inline constexpr auto choir   = "choir";   // %, formant voices
inline constexpr auto bells   = "bells";   // %, struck modal bells
inline constexpr auto shimmer = "shimmer"; // %, high glassy partials
// voice
inline constexpr auto mode    = "mode";    // 0 drone, 1 play, 2 latch
inline constexpr auto chord   = "chord";   // chord built on every note
inline constexpr auto root    = "root";    // MIDI note 24 .. 60 (C1 .. C4), drone mode
inline constexpr auto tune    = "tune";    // cents
inline constexpr auto glide   = "glide";   // s
inline constexpr auto attack  = "attack";  // s
inline constexpr auto release = "release"; // s
inline constexpr auto width   = "width";   // %
// filter
inline constexpr auto ftype   = "ftype";
inline constexpr auto cutoff  = "cutoff";  // Hz
inline constexpr auto reso    = "reso";    // %
inline constexpr auto drive   = "drive";   // %
inline constexpr auto fenv    = "fenv";    // %, -100 .. 100
// motion
inline constexpr auto mshape  = "mshape";
inline constexpr auto msync   = "msync";
inline constexpr auto mrate   = "mrate";   // Hz (free)
inline constexpr auto mcut    = "mcut";    // %, -100 .. 100
inline constexpr auto mpan    = "mpan";    // %
inline constexpr auto mlevel  = "mlevel";  // %
inline constexpr auto mpitch  = "mpitch";  // %
inline constexpr auto orbit   = "orbit";   // %
// global
inline constexpr auto depth   = "depth";   // %, darkness + sub + reverb length
inline constexpr auto unrest  = "unrest";  // %, chaos speed / amount
inline constexpr auto space   = "space";   // %, reverb level
inline constexpr auto surge   = "surge";   // %, dynamics: breathing depth + surges
inline constexpr auto output  = "output";  // dB
inline constexpr auto bypass  = "bypass";

inline constexpr int rootMin = 24, rootMax = 60;

inline const juce::StringArray modeNames { "DRONE", "PLAY", "LATCH" };
inline const juce::StringArray chordNames { "UNISON", "OCTAVES", "FIFTH", "POWER", "MINOR", "MAJOR", "SUS2", "SUS4",
                                            "MINOR 7", "MAJOR 7", "MINOR 9", "ADD 9", "DIMINISHED", "PHRYGIAN", "CLUSTER", "OPEN FIFTHS" };
inline const juce::StringArray filterNames { "LP12", "LP24", "BP", "HP", "NOTCH" };
inline const juce::StringArray shapeNames { "SIN", "TRI", "SAW", "SQR", "S+H", "CHAOS" };
inline const juce::StringArray syncNames { "FREE", "4 BARS", "2 BARS", "1 BAR", "1/2", "1/4", "1/8", "1/16",
                                           "1/2T", "1/4T", "1/8T", "1/4D", "1/8D" };
/** Length of one LFO cycle in quarter notes for every sync option (index 0 = free). */
inline constexpr double syncBeats[] = { 0.0, 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 4.0 / 3.0, 2.0 / 3.0, 1.0 / 3.0, 1.5, 0.75 };

/** "C2" style note name (middle C = C4). */
inline juce::String noteName (int note) { return juce::MidiMessage::getMidiNoteName (note, true, true, 4); }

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

    auto db  = A().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1); });
    auto pct = A().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); });
    auto sec = A().withLabel ("s").withStringFromValueFunction ([] (float v, int) { return v < 1.0f ? String (v, 2) : String (v, 1); });
    auto hz  = A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int)
                                                                 { return v >= 1000.0f ? String (v / 1000.0f, 1) + "K" : String (roundToInt (v)); });
    auto lfo = A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return String (v, v < 1.0f ? 2 : 1); });
    auto ct  = A().withLabel ("ct").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); });
    auto pr  = NormalisableRange<float> (0.0f, 100.0f, 0.1f);
    auto bi  = NormalisableRange<float> (-100.0f, 100.0f, 0.1f);

    AudioProcessorValueTreeState::ParameterLayout l;
    // layers
    l.add (std::make_unique<P> (ParameterID { core, 1 },    "Core",    pr, 70.0f, pct));
    l.add (std::make_unique<P> (ParameterID { sub, 1 },     "Sub",     pr, 50.0f, pct));
    l.add (std::make_unique<P> (ParameterID { fifth, 1 },   "Fifth",   pr, 35.0f, pct));
    l.add (std::make_unique<P> (ParameterID { swarm, 1 },   "Swarm",   pr, 30.0f, pct));
    l.add (std::make_unique<P> (ParameterID { wind, 1 },    "Wind",    pr, 20.0f, pct));
    l.add (std::make_unique<P> (ParameterID { choir, 1 },   "Choir",   pr, 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { bells, 1 },   "Bells",   pr, 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { shimmer, 1 }, "Shimmer", pr, 0.0f, pct));
    // voice
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { mode, 1 }, "Mode", StringArray { "Drone", "Play", "Latch" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { chord, 1 }, "Chord", chordNames, 0));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { root, 1 }, "Root", rootMin, rootMax, 36,
                                                AudioParameterIntAttributes()
                                                    .withStringFromValueFunction ([] (int v, int) { return noteName (v); })
                                                    .withValueFromStringFunction ([] (const String& s)
                                                    {
                                                        for (int n = rootMin; n <= rootMax; ++n)
                                                            if (noteName (n).equalsIgnoreCase (s.trim())) return n;
                                                        return s.getIntValue();
                                                    })));
    l.add (std::make_unique<P> (ParameterID { tune, 1 },    "Tune",    NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, ct));
    l.add (std::make_unique<P> (ParameterID { glide, 1 },   "Glide",   NormalisableRange<float> (0.0f, 8.0f, 0.001f, 0.4f), 0.6f, sec));
    l.add (std::make_unique<P> (ParameterID { attack, 1 },  "Attack",  NormalisableRange<float> (0.005f, 20.0f, 0.001f, 0.3f), 2.0f, sec));
    l.add (std::make_unique<P> (ParameterID { release, 1 }, "Release", NormalisableRange<float> (0.02f, 30.0f, 0.001f, 0.3f), 4.0f, sec));
    l.add (std::make_unique<P> (ParameterID { width, 1 },   "Width",   pr, 60.0f, pct));
    // filter
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ftype, 1 }, "Filter Type", StringArray { "LP 12", "LP 24", "Bandpass", "Highpass", "Notch" }, 0));
    l.add (std::make_unique<P> (ParameterID { cutoff, 1 },  "Cutoff",  logRange (20.0f, 20000.0f), 20000.0f, hz));
    l.add (std::make_unique<P> (ParameterID { reso, 1 },    "Resonance", pr, 10.0f, pct));
    l.add (std::make_unique<P> (ParameterID { drive, 1 },   "Drive",   pr, 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { fenv, 1 },    "Filter Env", bi, 0.0f, pct));
    // motion
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { mshape, 1 }, "Motion Shape", StringArray { "Sine", "Triangle", "Saw", "Square", "S&H", "Chaos" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { msync, 1 }, "Motion Sync", syncNames, 0));
    l.add (std::make_unique<P> (ParameterID { mrate, 1 },   "Motion Rate", logRange (0.01f, 20.0f), 0.1f, lfo));
    l.add (std::make_unique<P> (ParameterID { mcut, 1 },    "Motion > Cutoff", bi, 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { mpan, 1 },    "Motion > Pan",    pr, 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { mlevel, 1 },  "Motion > Level",  pr, 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { mpitch, 1 },  "Motion > Pitch",  pr, 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { orbit, 1 },   "Orbit",   pr, 20.0f, pct));
    // global
    l.add (std::make_unique<P> (ParameterID { depth, 1 },   "Depth",   pr, 40.0f, pct));
    l.add (std::make_unique<P> (ParameterID { unrest, 1 },  "Unrest",  pr, 30.0f, pct));
    l.add (std::make_unique<P> (ParameterID { space, 1 },   "Space",   pr, 35.0f, pct));
    l.add (std::make_unique<P> (ParameterID { surge, 1 },   "Surge",   pr, 25.0f, pct));
    l.add (std::make_unique<P> (ParameterID { output, 1 },  "Output",  NormalisableRange<float> (-36.0f, 6.0f, 0.1f), 0.0f, db));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { bypass, 1 }, "Bypass", false));
    return l;
}
} // namespace params
