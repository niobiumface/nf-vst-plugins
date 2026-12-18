#include "Parameters.h"

namespace boilin
{
namespace
{

juce::String trimNumber (float value, int decimals)
{
    return juce::String (value, decimals);
}

float parseFloat (const juce::String& text, float fallback)
{
    auto t = text.trim().toLowerCase();
    t = t.replace ("%", "").replace ("dbfs", "").replace ("db", "").trim();
    if (t.isEmpty())
        return fallback;
    return t.getFloatValue();
}

} // namespace

juce::String formatPercent (float value)
{
    return trimNumber (value, 1) + " %";
}

juce::String formatDecibels (float value)
{
    const auto body = trimNumber (std::abs (value), 1) + " dB";
    if (value > 0.0f)
        return "+" + body;
    if (value < 0.0f)
        return "-" + body;
    return "0.0 dB";
}

juce::String formatCeiling (float value)
{
    const auto body = trimNumber (std::abs (value), 1) + " dBFS";
    if (value > 0.0f)
        return "+" + body;
    if (value < 0.0f)
        return "-" + body;
    return "0.0 dBFS";
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::heat, 1 },
        "HEAT",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        0.0f,
        AudioParameterFloatAttributes()
            .withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return formatPercent (v); })
            .withValueFromStringFunction ([] (const String& text) { return parseFloat (text, 0.0f); })));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::color, 1 },
        "COLOR",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        50.0f,
        AudioParameterFloatAttributes()
            .withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return formatPercent (v); })
            .withValueFromStringFunction ([] (const String& text) { return parseFloat (text, 50.0f); })));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::inGain, 1 },
        "Input",
        NormalisableRange<float> (-24.0f, 24.0f, 0.1f),
        0.0f,
        AudioParameterFloatAttributes()
            .withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) { return formatDecibels (v); })
            .withValueFromStringFunction ([] (const String& text) { return parseFloat (text, 0.0f); })));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::outGain, 1 },
        "Output",
        NormalisableRange<float> (-24.0f, 12.0f, 0.1f),
        0.0f,
        AudioParameterFloatAttributes()
            .withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) { return formatDecibels (v); })
            .withValueFromStringFunction ([] (const String& text) { return parseFloat (text, 0.0f); })));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::mix, 1 },
        "Mix",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        100.0f,
        AudioParameterFloatAttributes()
            .withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return formatPercent (v); })
            .withValueFromStringFunction ([] (const String& text) { return parseFloat (text, 100.0f); })));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::ceiling, 1 },
        "Ceiling",
        NormalisableRange<float> (-6.0f, 0.0f, 0.1f),
        -0.3f,
        AudioParameterFloatAttributes()
            .withLabel ("dBFS")
            .withStringFromValueFunction ([] (float v, int) { return formatCeiling (v); })
            .withValueFromStringFunction ([] (const String& text) { return parseFloat (text, -0.3f); })));

    layout.add (std::make_unique<AudioParameterBool> (
        ParameterID { ParamIDs::autoGain, 1 },
        "Auto Gain",
        true));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { ParamIDs::os, 1 },
        "Oversampling",
        StringArray { "Off", "2x", "4x" },
        1));

    layout.add (std::make_unique<AudioParameterBool> (
        ParameterID { ParamIDs::bypass, 1 },
        "Bypass",
        false));

    return layout;
}

} // namespace boilin
