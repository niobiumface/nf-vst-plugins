#include "Parameters.h"

namespace du
{
namespace
{
std::unique_ptr<juce::AudioParameterFloat> pct (const char* id, const char* name, float def)
{
    return std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { id, 1 }, name,
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), def,
        juce::AudioParameterFloatAttributes().withLabel ("%"));
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.push_back (pct (idDouble, "DOUBLE", 65.0f));
    params.push_back (pct (idTight, "TIGHT", 70.0f));
    params.push_back (pct (idWidth, "WIDTH", 80.0f));
    params.push_back (pct (idVoices, "VOICES", 60.0f));
    params.push_back (pct (idTone, "TONE", 55.0f));
    params.push_back (pct (idAir, "AIR", 45.0f));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { idMode, 1 }, "MODE", juce::StringArray { "RAP", "RNB" }, 0));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { idOct, 1 }, "OCT",
        juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));
    params.push_back (pct (idMix, "MIX", 100.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { idIn, 1 }, "IN",
        juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { idOut, 1 }, "OUT",
        juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { idBypass, 1 }, "BYPASS", false));
    return { params.begin(), params.end() };
}
} // namespace du
