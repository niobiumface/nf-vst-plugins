#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class PresetManager
{
public:
    static constexpr int kFactoryCount = 12;

    static const char* factoryName (int index);
    static void applyFactory (juce::AudioProcessorValueTreeState& apvts, int index);
    static bool applyXml (juce::AudioProcessorValueTreeState& apvts, const juce::XmlElement& xml);

    static juce::File userDirectory();
    static std::unique_ptr<juce::XmlElement> toXml (juce::AudioProcessorValueTreeState& apvts, const juce::String& name);
    static bool saveToFile (juce::AudioProcessorValueTreeState& apvts, const juce::File& file, const juce::String& name);
    static bool loadFromFile (juce::AudioProcessorValueTreeState& apvts, const juce::File& file);

    static const char* factoryXml (int index, int& size);
};
