#include "PresetManager.h"

#include <BinaryData.h>

namespace boilin
{
namespace
{

const FactoryPreset kFactory[] = {
    { "Cold Water", 0.0f, 50.0f, "cold_water_xml" },
    { "Pilot Light", 10.0f, 50.0f, "pilot_light_xml" },
    { "Simmer", 30.0f, 40.0f, "simmer_xml" },
    { "Half Boil", 50.0f, 50.0f, "half_boil_xml" },
    { "Rolling Boil", 70.0f, 55.0f, "rolling_boil_xml" },
    { "Pasta Night", 80.0f, 35.0f, "pasta_night_xml" },
    { "Overcooked", 90.0f, 65.0f, "overcooked_xml" },
    { "Kitchen Fire", 100.0f, 100.0f, "kitchen_fire_xml" },
    { "Steam Clean", 45.0f, 90.0f, "steam_clean_xml" },
    { "Grandma's Soup", 35.0f, 20.0f, "grandmas_soup_xml" },
};

} // namespace

const FactoryPreset& PresetManager::factory (int index) noexcept
{
    return kFactory[juce::jlimit (0, numFactory - 1, index)];
}

int PresetManager::indexOfName (const juce::String& name) noexcept
{
    for (int i = 0; i < numFactory; ++i)
        if (name == kFactory[i].name)
            return i;
    return -1;
}

juce::File PresetManager::userDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("n-f.pro")
        .getChildFile ("Boilin")
        .getChildFile ("Presets");
}

juce::Array<juce::File> PresetManager::userPresets()
{
    juce::Array<juce::File> files;
    userDirectory().findChildFiles (files, juce::File::findFiles, false, "*.boilin");
    return files;
}

bool PresetManager::readFactory (int index, float& heat, float& color)
{
    const auto& preset = factory (index);
    int size = 0;
    const auto* data = BoilinData::getNamedResource (preset.resource, size);
    if (data == nullptr || size <= 0)
    {
        heat = preset.heat;
        color = preset.color;
        return false;
    }

    const auto xml = juce::XmlDocument::parse (juce::String::fromUTF8 (data, size));
    if (xml == nullptr)
    {
        heat = preset.heat;
        color = preset.color;
        return false;
    }

    heat = (float) xml->getDoubleAttribute ("heat", preset.heat);
    color = (float) xml->getDoubleAttribute ("color", preset.color);
    return true;
}

bool PresetManager::saveState (const juce::File& file, const juce::XmlElement& xml)
{
    auto dir = file.getParentDirectory();
    if (! dir.createDirectory())
        return false;
    return xml.writeTo (file);
}

std::unique_ptr<juce::XmlElement> PresetManager::loadState (const juce::File& file)
{
    return juce::XmlDocument::parse (file);
}

} // namespace boilin
