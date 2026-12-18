#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace params
{
// IDs are permanent once released - never rename.
inline constexpr auto send      = "send";       // SEND, -60 (off) .. +6 dB
inline constexpr auto lowCut    = "lowcut";     // 40..400 Hz
inline constexpr auto highCut   = "highcut";    // 2..20 kHz
inline constexpr auto preDelay  = "predelay";   // 0..250 ms
inline constexpr auto sync      = "sync";       // pre-delay in note values
inline constexpr auto preNote   = "prenote";    // note value when SYNC is on
inline constexpr auto drive     = "drive";      // driver saturation 0..100 %
inline constexpr auto decay     = "decay";      // damper: 0.4..6 s
inline constexpr auto material  = "material";   // STEEL, GOLD, ALU
inline constexpr auto quality   = "quality";    // ECO, HQ
inline constexpr auto driverX   = "driverx";    // positions on the plate, 0..1 across / down
inline constexpr auto driverY   = "drivery";
inline constexpr auto pickLX    = "picklx";
inline constexpr auto pickLY    = "pickly";
inline constexpr auto pickRX    = "pickrx";
inline constexpr auto pickRY    = "pickry";
inline constexpr auto unmask    = "unmask";     // 0..100 %
inline constexpr auto extSc     = "extsc";      // UNMASK listens to the sidechain input
inline constexpr auto bass      = "bass";       // wet low shelf, +-12 dB
inline constexpr auto treble    = "treble";     // wet high shelf, +-12 dB
inline constexpr auto width     = "width";      // 0..150 %
inline constexpr auto bassMono  = "bassmono";   // side below 120 Hz removed
inline constexpr auto mix       = "mix";        // 0..100 %
inline constexpr auto output    = "output";     // +-12 dB
inline constexpr auto throwOn   = "throw";      // THROW button (momentary in the UI, automatable)
inline constexpr auto throwMode = "throwmode";  // THROW ONLY, SEND + THROW
inline constexpr auto meter     = "meter";      // needle: wet level / UNMASK cut
inline constexpr auto bypass    = "bypass";     // POWER (on = not bypassed)

inline constexpr float posMin = 0.03f, posMax = 0.97f;

inline const juce::StringArray materialNames { "Steel", "Gold", "Alu" };
inline const juce::StringArray qualityNames { "Eco", "HQ" };
inline const juce::StringArray noteNames { "1/64", "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4" };
inline constexpr double noteBeats[] = { 1.0 / 16, 1.0 / 8, 1.0 / 6, 1.0 / 4, 1.0 / 3, 3.0 / 8, 1.0 / 2, 2.0 / 3, 3.0 / 4, 1.0 };

inline juce::String signedDb (float v, int decimals = 1) { return (v > 0.0f ? "+" : "") + juce::String (v, decimals); }

inline juce::NormalisableRange<float> logRange (float a, float b, float step = 0.0f)
{
    juce::ignoreUnused (step);
    return { a, b,
             [] (float lo, float hi, float x) { return lo * std::pow (hi / lo, x); },
             [] (float lo, float hi, float v) { return std::log (v / lo) / std::log (hi / lo); },
             [] (float, float, float v) { return v; } };
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    using P = AudioParameterFloat;
    using A = AudioParameterFloatAttributes;

    auto dbT = A().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return signedDb (v); });
    auto pctT = A().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); });
    auto hzT = A().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, 1) + "k" : String (roundToInt (v)); });
    auto posT = A().withStringFromValueFunction ([] (float v, int) { return String (v, 2); });

    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<P> (ParameterID { send, 1 }, "Send", NormalisableRange<float> (-60.0f, 6.0f, 0.1f, 2.0f), 0.0f,
                                A().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return v <= -59.9f ? String ("Off") : signedDb (v); })));
    l.add (std::make_unique<P> (ParameterID { lowCut, 1 }, "Low Cut", logRange (40.0f, 400.0f), 120.0f, hzT));
    l.add (std::make_unique<P> (ParameterID { highCut, 1 }, "High Cut", logRange (2000.0f, 20000.0f), 9000.0f, hzT));
    l.add (std::make_unique<P> (ParameterID { preDelay, 1 }, "Pre-Delay", NormalisableRange<float> (0.0f, 250.0f, 0.1f, 0.5f), 12.0f,
                                A().withLabel ("ms").withStringFromValueFunction ([] (float v, int) { return String (v, v < 10.0f ? 1 : 0); })));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { sync, 1 }, "Pre-Delay Sync", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { preNote, 1 }, "Pre-Delay Note", noteNames, 3));
    l.add (std::make_unique<P> (ParameterID { drive, 1 }, "Drive", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 20.0f, pctT));
    l.add (std::make_unique<P> (ParameterID { decay, 1 }, "Decay", logRange (0.4f, 6.0f), 2.2f,
                                A().withLabel ("s").withStringFromValueFunction ([] (float v, int) { return String (v, 2); })));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { material, 1 }, "Material", materialNames, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { quality, 1 }, "Quality", qualityNames, 1));
    const NormalisableRange<float> pos (posMin, posMax, 0.0001f);
    l.add (std::make_unique<P> (ParameterID { driverX, 1 }, "Driver X", pos, 0.37f, posT));
    l.add (std::make_unique<P> (ParameterID { driverY, 1 }, "Driver Y", pos, 0.43f, posT));
    l.add (std::make_unique<P> (ParameterID { pickLX, 1 }, "Pickup L X", pos, 0.71f, posT));
    l.add (std::make_unique<P> (ParameterID { pickLY, 1 }, "Pickup L Y", pos, 0.29f, posT));
    l.add (std::make_unique<P> (ParameterID { pickRX, 1 }, "Pickup R X", pos, 0.83f, posT));
    l.add (std::make_unique<P> (ParameterID { pickRY, 1 }, "Pickup R Y", pos, 0.68f, posT));
    l.add (std::make_unique<P> (ParameterID { unmask, 1 }, "Unmask", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 40.0f, pctT));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { extSc, 1 }, "Unmask Ext SC", false));
    l.add (std::make_unique<P> (ParameterID { bass, 1 }, "Bass", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, dbT));
    l.add (std::make_unique<P> (ParameterID { treble, 1 }, "Treble", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, dbT));
    l.add (std::make_unique<P> (ParameterID { width, 1 }, "Width", NormalisableRange<float> (0.0f, 150.0f, 0.1f), 100.0f, pctT));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { bassMono, 1 }, "Bass Mono", true));
    l.add (std::make_unique<P> (ParameterID { mix, 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 25.0f, pctT));
    l.add (std::make_unique<P> (ParameterID { output, 1 }, "Output", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, dbT));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { throwOn, 1 }, "Throw", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { throwMode, 1 }, "Throw Mode", StringArray { "Throw Only", "Send + Throw" }, 1));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { meter, 1 }, "Meter", StringArray { "Plate", "Unmask" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { bypass, 1 }, "Bypass", false));
    return l;
}
} // namespace params
