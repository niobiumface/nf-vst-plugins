#include "PresetManager.h"

#include <BinaryData.h>

namespace
{
struct FactoryPreset
{
    const char* name;
    float punch;
    float decay;
    float drive;
    float warmth;
    float tone;
    float glide;
    bool sub;
    float compress;
    float outDb;
};

constexpr FactoryPreset kFactory[] = {
    { "Crenshaw Sub",      65.0f, 55.0f,  25.0f, 45.0f, 55.0f, 20.0f, true,  35.0f,  0.0f },
    { "Hydraulics Bounce", 85.0f, 40.0f,  35.0f, 50.0f, 65.0f, 15.0f, true,  50.0f,  0.0f },
    { "Clipped Trunk",     80.0f, 60.0f,  85.0f, 65.0f, 80.0f, 25.0f, true,  60.0f, -1.5f },
    { "Short Spinz",       75.0f, 22.0f,  20.0f, 30.0f, 70.0f, 10.0f, false, 40.0f,  0.0f },
    { "Long Glide 808",    55.0f, 88.0f,  30.0f, 55.0f, 60.0f, 75.0f, true,  45.0f,  0.0f },
    { "Rattle & Hum",      70.0f, 70.0f,  65.0f, 75.0f, 65.0f, 35.0f, true,  55.0f, -1.0f },
    { "Clean Compton",     50.0f, 50.0f,   0.0f, 25.0f, 40.0f, 15.0f, true,  25.0f,  1.0f },
    { "Blown Speaker",     95.0f, 65.0f, 100.0f, 85.0f, 95.0f, 30.0f, true,  75.0f, -2.5f },
    { "Sub Woofer Test",   20.0f, 95.0f,  10.0f, 60.0f, 25.0f,  0.0f, true,  50.0f,  0.0f },
    { "Warm Tape 808",     60.0f, 58.0f,  18.0f, 95.0f, 48.0f, 25.0f, true,  40.0f,  0.0f },
    { "Drill Slide",       82.0f, 62.0f,  52.0f, 40.0f, 78.0f, 68.0f, false, 50.0f,  0.0f },
    { "15 Inch Slam",     100.0f, 72.0f,  75.0f, 70.0f, 72.0f, 28.0f, true,  80.0f, -1.0f },
};

void setFloat (juce::AudioProcessorValueTreeState& apvts, const char* id, float value)
{
    if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
        param->setValueNotifyingHost (param->convertTo0to1 (value));
}
} // namespace

const char* PresetManager::factoryName (int index)
{
    if (index < 0 || index >= kFactoryCount)
        return "";
    return kFactory[index].name;
}

void PresetManager::applyFactory (juce::AudioProcessorValueTreeState& apvts, int index)
{
    if (index < 0 || index >= kFactoryCount)
        return;

    const auto& p = kFactory[index];
    setFloat (apvts, "punch", p.punch);
    setFloat (apvts, "decay", p.decay);
    setFloat (apvts, "drive", p.drive);
    setFloat (apvts, "warmth", p.warmth);
    setFloat (apvts, "tone", p.tone);
    setFloat (apvts, "glide", p.glide);
    setFloat (apvts, "sub", p.sub ? 1.0f : 0.0f);
    setFloat (apvts, "compress", p.compress);
    setFloat (apvts, "out", p.outDb);
}

bool PresetManager::applyXml (juce::AudioProcessorValueTreeState& apvts, const juce::XmlElement& xml)
{
    if (! xml.hasTagName ("TrunkRattlePreset"))
        return false;

    for (auto* child = xml.getFirstChildElement(); child != nullptr; child = child->getNextElement())
    {
        if (! child->hasTagName ("param"))
            continue;

        const auto id = child->getStringAttribute ("id");
        if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
        {
            const float value = (float) child->getDoubleAttribute ("value", param->convertFrom0to1 (param->getDefaultValue()));
            param->setValueNotifyingHost (param->convertTo0to1 (value));
        }
    }

    return true;
}

juce::File PresetManager::userDirectory()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("n-f.pro")
                   .getChildFile ("TrunkRattle")
                   .getChildFile ("Presets");
    dir.createDirectory();
    return dir;
}

std::unique_ptr<juce::XmlElement> PresetManager::toXml (juce::AudioProcessorValueTreeState& apvts, const juce::String& name)
{
    auto xml = std::make_unique<juce::XmlElement> ("TrunkRattlePreset");
    xml->setAttribute ("name", name);

    const char* ids[] = { "punch", "decay", "drive", "warmth", "tone", "glide", "sub", "compress", "out", "os" };

    for (const char* id : ids)
    {
        if (auto* raw = apvts.getRawParameterValue (id))
        {
            auto* param = xml->createNewChildElement ("param");
            param->setAttribute ("id", id);
            param->setAttribute ("value", raw->load());
        }
    }

    return xml;
}

bool PresetManager::saveToFile (juce::AudioProcessorValueTreeState& apvts, const juce::File& file, const juce::String& name)
{
    auto xml = toXml (apvts, name);
    return xml != nullptr && xml->writeTo (file);
}

bool PresetManager::loadFromFile (juce::AudioProcessorValueTreeState& apvts, const juce::File& file)
{
    const auto xml = juce::XmlDocument::parse (file);
    return xml != nullptr && applyXml (apvts, *xml);
}

const char* PresetManager::factoryXml (int index, int& size)
{
    size = 0;
    const char* data = nullptr;

    switch (index)
    {
        case 0:  data = TrunkRattleData::crenshaw_sub_xml;       size = TrunkRattleData::crenshaw_sub_xmlSize; break;
        case 1:  data = TrunkRattleData::hydraulics_bounce_xml;  size = TrunkRattleData::hydraulics_bounce_xmlSize; break;
        case 2:  data = TrunkRattleData::clipped_trunk_xml;      size = TrunkRattleData::clipped_trunk_xmlSize; break;
        case 3:  data = TrunkRattleData::short_spinz_xml;        size = TrunkRattleData::short_spinz_xmlSize; break;
        case 4:  data = TrunkRattleData::long_glide_808_xml;     size = TrunkRattleData::long_glide_808_xmlSize; break;
        case 5:  data = TrunkRattleData::rattle_hum_xml;         size = TrunkRattleData::rattle_hum_xmlSize; break;
        case 6:  data = TrunkRattleData::clean_compton_xml;      size = TrunkRattleData::clean_compton_xmlSize; break;
        case 7:  data = TrunkRattleData::blown_speaker_xml;      size = TrunkRattleData::blown_speaker_xmlSize; break;
        case 8:  data = TrunkRattleData::sub_woofer_test_xml;    size = TrunkRattleData::sub_woofer_test_xmlSize; break;
        case 9:  data = TrunkRattleData::warm_tape_808_xml;      size = TrunkRattleData::warm_tape_808_xmlSize; break;
        case 10: data = TrunkRattleData::drill_slide_xml;        size = TrunkRattleData::drill_slide_xmlSize; break;
        case 11: data = TrunkRattleData::fifteen_inch_slam_xml;  size = TrunkRattleData::fifteen_inch_slam_xmlSize; break;
        default: break;
    }

    return data;
}
