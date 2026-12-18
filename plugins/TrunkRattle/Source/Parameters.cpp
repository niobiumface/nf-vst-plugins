#include "Parameters.h"

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    const auto percent = [] (const char* id, const char* name, float def)
    {
        return std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 },
            name,
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
            def);
    };

    layout.add (percent ("punch", "PUNCH", 65.0f));
    layout.add (percent ("decay", "DECAY", 55.0f));
    layout.add (percent ("drive", "DRIVE", 25.0f));
    layout.add (percent ("warmth", "WARMTH", 40.0f));
    layout.add (percent ("tone", "TONE", 60.0f));
    layout.add (percent ("glide", "GLIDE", 20.0f));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "sub", 1 }, "SUB", true));
    layout.add (percent ("compress", "COMPRESS", 35.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "out", 1 },
        "OUT",
        juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f),
        0.0f));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "os", 1 },
        "Oversampling",
        juce::StringArray { "Off", "2x", "4x" },
        1));

    return layout;
}
