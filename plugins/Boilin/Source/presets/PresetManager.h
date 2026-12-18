#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace boilin
{

struct FactoryPreset
{
    const char* name;
    float heat;
    float color;
    const char* resource;
};

class PresetManager
{
public:
    static constexpr int numFactory = 10;

    static const FactoryPreset& factory (int index) noexcept;
    static int indexOfName (const juce::String& name) noexcept;

    static juce::File userDirectory();
    static juce::Array<juce::File> userPresets();

    static bool readFactory (int index, float& heat, float& color);
    static bool saveState (const juce::File& file, const juce::XmlElement& xml);
    static std::unique_ptr<juce::XmlElement> loadState (const juce::File& file);
};

} // namespace boilin
