#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace params
{
// IDs are permanent once released - never rename.
// drawbars (0..8)
inline constexpr auto bar16  = "bar16";
inline constexpr auto bar513 = "bar513";
inline constexpr auto bar8   = "bar8";
inline constexpr auto bar4   = "bar4";
inline constexpr auto bar223 = "bar223";
inline constexpr auto bar2   = "bar2";
inline constexpr auto bar135 = "bar135";
inline constexpr auto bar113 = "bar113";
inline constexpr auto bar1   = "bar1";
inline constexpr const char* bars[9] = { bar16, bar513, bar8, bar4, bar223, bar2, bar135, bar113, bar1 };
// voice
inline constexpr auto voicing  = "voicing";  // 0 cathedral, 1 tonewheel, 2 regal
inline constexpr auto temper   = "temper";   // temperament
inline constexpr auto tune     = "tune";     // cents
inline constexpr auto celeste  = "celeste";  // %
inline constexpr auto chiff    = "chiff";    // %, pipe chiff / key click
inline constexpr auto wind     = "wind";     // %, breath + wind sag
inline constexpr auto trem     = "trem";     // %, tremulant depth
inline constexpr auto tremrate = "tremrate"; // Hz
inline constexpr auto velo     = "velo";     // %, velocity sensitivity
inline constexpr auto spread   = "spread";   // %, C / C# chest layout (pipe voicings)
inline constexpr auto vibrato  = "vibrato";  // 0 off, 1..3 V1..V3, 4..6 C1..C3
// percussion
inline constexpr auto perc      = "perc";      // 0 off, 1 second, 2 third
inline constexpr auto perclevel = "perclevel"; // %
inline constexpr auto percdecay = "percdecay"; // s
// pedal
inline constexpr auto pedal     = "pedal";     // %
inline constexpr auto pedalfeet = "pedalfeet"; // 0 = 16', 1 = 32'
inline constexpr auto pedalmode = "pedalmode"; // 0 follow, 1 split
inline constexpr auto split     = "split";     // MIDI note
// rotor + amp
inline constexpr auto rotor     = "rotor";     // 0 stop, 1 slow, 2 fast
inline constexpr auto rotormix  = "rotormix";  // %
inline constexpr auto rotorwide = "rotorwide"; // %
inline constexpr auto inertia   = "inertia";   // %
inline constexpr auto tone      = "tone";      // %, -100 .. 100 tilt
// global
inline constexpr auto drive  = "drive";  // %
inline constexpr auto swell  = "swell";  // %
inline constexpr auto nave   = "nave";   // %, reverb
inline constexpr auto output = "output"; // dB
inline constexpr auto bypass = "bypass";

inline constexpr int splitMin = 36, splitMax = 72;

inline const juce::StringArray voicingNames { "CATHEDRAL", "WHEEL", "REGAL" };
inline const juce::StringArray temperNames { "EQUAL", "WERCKMEISTER", "MEANTONE", "PYTHAGOREAN" };
inline const juce::StringArray percNames { "OFF", "2ND", "3RD" };
inline const juce::StringArray vibNames { "OFF", "V1", "V2", "V3", "C1", "C2", "C3" };
inline const juce::StringArray feetNames { "16'", "32'" };
inline const juce::StringArray pedalModeNames { "FOLLOW", "SPLIT" };
inline const juce::StringArray rotorNames { "STOP", "SLOW", "FAST" };

/** Footage names of the drawbars (long and as two short lines for the levers). */
inline const char* const barLong[9] = { "16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'" };
inline const char* const barRole[9] = { "SUB OCTAVE", "SUB FIFTH", "UNISON", "OCTAVE", "TWELFTH", "FIFTEENTH", "TIERCE", "LARIGOT", "TWENTY-SECOND" };

/** "C3" style note name (middle C = C4). */
inline juce::String noteName (int note) { return juce::MidiMessage::getMidiNoteName (note, true, true, 4); }

/** Inertia 0..100 % -> motor time multiplier (50 % = a real cabinet). */
inline float inertiaScale (float pct) { return std::exp2 ((pct - 50.0f) / 50.0f * 1.6f); }

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    using P = AudioParameterFloat;
    using A = AudioParameterFloatAttributes;

    auto db  = A().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1); });
    auto pct = A().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); });
    auto sec = A().withLabel ("s").withStringFromValueFunction ([] (float v, int) { return String (v, 2); });
    auto hz  = A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return String (v, 1); });
    auto ct  = A().withLabel ("ct").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); });
    auto bar = A().withStringFromValueFunction ([] (float v, int) { return String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1); });
    auto pr  = NormalisableRange<float> (0.0f, 100.0f, 0.1f);
    auto bi  = NormalisableRange<float> (-100.0f, 100.0f, 0.1f);

    AudioProcessorValueTreeState::ParameterLayout l;
    const float barDef[9] = { 0, 0, 8, 6, 0, 4, 0, 0, 0 };
    const char* barNames[9] = { "Drawbar 16'", "Drawbar 5 1/3'", "Drawbar 8'", "Drawbar 4'", "Drawbar 2 2/3'",
                                "Drawbar 2'", "Drawbar 1 3/5'", "Drawbar 1 1/3'", "Drawbar 1'" };
    for (int i = 0; i < 9; ++i)
        l.add (std::make_unique<P> (ParameterID { bars[i], 1 }, barNames[i], NormalisableRange<float> (0.0f, 8.0f, 0.01f), barDef[i], bar));

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { voicing, 1 }, "Voicing", StringArray { "Cathedral", "Tonewheel", "Regal" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { temper, 1 }, "Temperament", StringArray { "Equal", "Werckmeister III", "Meantone", "Pythagorean" }, 0));
    l.add (std::make_unique<P> (ParameterID { tune, 1 },     "Tune",     NormalisableRange<float> (-50.0f, 50.0f, 0.1f), 0.0f, ct));
    l.add (std::make_unique<P> (ParameterID { celeste, 1 },  "Celeste",  pr, 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { chiff, 1 },    "Chiff",    pr, 35.0f, pct));
    l.add (std::make_unique<P> (ParameterID { wind, 1 },     "Wind",     pr, 25.0f, pct));
    l.add (std::make_unique<P> (ParameterID { trem, 1 },     "Tremulant", pr, 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { tremrate, 1 }, "Tremulant Rate", NormalisableRange<float> (2.0f, 9.0f, 0.01f), 5.5f, hz));
    l.add (std::make_unique<P> (ParameterID { velo, 1 },     "Velocity", pr, 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { spread, 1 },   "Spread",   pr, 60.0f, pct));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { vibrato, 1 }, "Vibrato", StringArray { "Off", "V1", "V2", "V3", "C1", "C2", "C3" }, 0));

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { perc, 1 }, "Percussion", StringArray { "Off", "Second", "Third" }, 0));
    l.add (std::make_unique<P> (ParameterID { perclevel, 1 }, "Percussion Level", pr, 60.0f, pct));
    l.add (std::make_unique<P> (ParameterID { percdecay, 1 }, "Percussion Decay", NormalisableRange<float> (0.08f, 2.0f, 0.001f, 0.5f), 0.45f, sec));

    l.add (std::make_unique<P> (ParameterID { pedal, 1 }, "Pedal", pr, 0.0f, pct));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { pedalfeet, 1 }, "Pedal Footage", StringArray { "16'", "32'" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { pedalmode, 1 }, "Pedal Mode", StringArray { "Follow", "Split" }, 0));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { split, 1 }, "Split", splitMin, splitMax, 48,
                                                AudioParameterIntAttributes()
                                                    .withStringFromValueFunction ([] (int v, int) { return noteName (v); })
                                                    .withValueFromStringFunction ([] (const String& s)
                                                    {
                                                        for (int n = splitMin; n <= splitMax; ++n)
                                                            if (noteName (n).equalsIgnoreCase (s.trim())) return n;
                                                        return s.getIntValue();
                                                    })));

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { rotor, 1 }, "Rotor Speed", StringArray { "Stop", "Slow", "Fast" }, 1));
    l.add (std::make_unique<P> (ParameterID { rotormix, 1 },  "Rotor Mix",   pr, 70.0f, pct));
    l.add (std::make_unique<P> (ParameterID { rotorwide, 1 }, "Rotor Width", pr, 80.0f, pct));
    l.add (std::make_unique<P> (ParameterID { inertia, 1 },   "Rotor Inertia", pr, 50.0f, pct));
    l.add (std::make_unique<P> (ParameterID { tone, 1 },      "Tone",        bi, 0.0f, pct));

    l.add (std::make_unique<P> (ParameterID { drive, 1 },  "Drive",  pr, 0.0f, pct));
    l.add (std::make_unique<P> (ParameterID { swell, 1 },  "Swell",  pr, 100.0f, pct));
    l.add (std::make_unique<P> (ParameterID { nave, 1 },   "Nave",   pr, 30.0f, pct));
    l.add (std::make_unique<P> (ParameterID { output, 1 }, "Output", NormalisableRange<float> (-36.0f, 6.0f, 0.1f), 0.0f, db));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { bypass, 1 }, "Bypass", false));
    return l;
}
} // namespace params
