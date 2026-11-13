// A/B demo for Moth: a plucked-chord + bass loop, once dry and once through the real MothProcessor
// (bars: CHORUS 3 voices, CHORUS 6 voices wide, FLANGE with feedback, PHASE 4 voices with feedback).
// Usage: moth_render <outDir>  ->  dry.wav, wet.wav
#include "../plugins/Moth/Source/PluginProcessor.h"
#include "ab_render.h"

namespace
{
juce::AudioBuffer<float> loop (double seconds)
{
    const int n = (int) (seconds * ab::sr);
    juce::AudioBuffer<float> b (2, n); b.clear();
    ab::Rng rng;
    static constexpr double chords[4][3] = { { 220.0, 261.63, 329.63 }, { 174.61, 220.0, 261.63 },
                                             { 196.0, 246.94, 293.66 }, { 164.81, 207.65, 246.94 } };
    for (int i = 0; i < n; ++i)
    {
        const double t = i / ab::sr, beat = 0.5, te = std::fmod (t, beat * 0.5), tb = std::fmod (t, beat);
        const int bar = (int) (t / (beat * 4.0)) % 4;
        float pluck = 0.0f;
        for (double f : chords[bar])
            pluck += 0.08f * (float) (2.0 * std::fmod (t * f, 1.0) - 1.0) * (float) std::exp (-te * 5.0);
        pluck += 0.015f * rng.next() * (float) std::exp (-te * 60.0);
        const float bass = 0.12f * (float) std::sin (ab::twoPi * chords[bar][0] * 0.25 * t) * (float) std::exp (-tb * 3.0);
        b.setSample (0, i, pluck + bass);
        b.setSample (1, i, pluck + bass);
    }
    return b;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();

    const double seconds = 8.0; // 4 bars at 120 bpm
    auto dry = loop (seconds);
    MothProcessor proc;
    proc.splashPending = false;
    const int total = dry.getNumSamples();
    auto wet = ab::process (proc, dry, [&] (int pos)
    {
        static constexpr int presetOfBar[4] = { 0, 2, 5, 9 };
        const int bar = std::min (3, (int) (pos / (double) total * 4.0));
        if (proc.getCurrentProgram() != presetOfBar[bar]) proc.setCurrentProgram (presetOfBar[bar]);
    });
    ab::fades (dry); ab::fades (wet);
    ab::writeWav (dry, outDir.getChildFile ("dry.wav"));
    ab::writeWav (wet, outDir.getChildFile ("wet.wav"));
    return 0;
}
