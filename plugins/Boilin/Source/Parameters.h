#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace boilin
{

struct ParamIDs
{
    static constexpr const char* heat = "heat";
    static constexpr const char* color = "color";
    static constexpr const char* inGain = "inGain";
    static constexpr const char* outGain = "outGain";
    static constexpr const char* mix = "mix";
    static constexpr const char* ceiling = "ceiling";
    static constexpr const char* autoGain = "autoGain";
    static constexpr const char* os = "os";
    static constexpr const char* bypass = "bypass";
};

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

juce::String formatPercent (float value);
juce::String formatDecibels (float value);
juce::String formatCeiling (float value);

} // namespace boilin
