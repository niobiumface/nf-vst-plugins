#include "PresetManager.h"

#include "BinaryData.h"

namespace du
{
namespace
{
struct Blob { const char* data; int size; };

const Blob kBlobs[PresetManager::count] = {
    { DoubleUpData::factory_tight_rap_main_xml, DoubleUpData::factory_tight_rap_main_xmlSize },
    { DoubleUpData::factory_boom_bap_punch_in_xml, DoubleUpData::factory_boom_bap_punch_in_xmlSize },
    { DoubleUpData::factory_wide_hook_stack_xml, DoubleUpData::factory_wide_hook_stack_xmlSize },
    { DoubleUpData::factory_late_night_rnb_xml, DoubleUpData::factory_late_night_rnb_xmlSize },
    { DoubleUpData::factory_velvet_harmonies_xml, DoubleUpData::factory_velvet_harmonies_xmlSize },
    { DoubleUpData::factory_adlib_throw_xml, DoubleUpData::factory_adlib_throw_xmlSize },
    { DoubleUpData::factory_deep_oct_double_xml, DoubleUpData::factory_deep_oct_double_xmlSize },
    { DoubleUpData::factory_airy_whisper_stack_xml, DoubleUpData::factory_airy_whisper_stack_xmlSize },
    { DoubleUpData::factory_mono_thickener_xml, DoubleUpData::factory_mono_thickener_xmlSize },
    { DoubleUpData::factory_cypher_chorus_xml, DoubleUpData::factory_cypher_chorus_xmlSize },
    { DoubleUpData::factory_send_bus_wet_xml, DoubleUpData::factory_send_bus_wet_xmlSize },
    { DoubleUpData::factory_signature_vocal_xml, DoubleUpData::factory_signature_vocal_xmlSize }
};

const char* kIds[11] = { "double", "tight", "width", "voices", "tone", "air", "mode", "oct", "mix", "in", "out" };
} // namespace

PresetManager::PresetManager()
{
    for (int i = 0; i < count; ++i)
    {
        presets[(size_t) i].name = "Preset " + juce::String (i + 1);
        auto xml = juce::XmlDocument::parse (juce::String::fromUTF8 (kBlobs[i].data, kBlobs[i].size));
        if (xml == nullptr)
            continue;
        presets[(size_t) i].name = xml->getStringAttribute ("name", presets[(size_t) i].name);
        presets[(size_t) i].killDry = xml->getBoolAttribute ("killDry", false);
        for (int p = 0; p < 11; ++p)
        {
            if (auto* node = xml->getChildByAttribute ("id", kIds[p]))
                presets[(size_t) i].v[p] = (float) node->getDoubleAttribute ("value", 0.0);
        }
    }
}

juce::File PresetManager::userDirectory() const
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("n-f.pro")
                   .getChildFile ("DoubleUp")
                   .getChildFile ("Presets");
    dir.createDirectory();
    return dir;
}

juce::Array<juce::File> PresetManager::listUserPresets() const
{
    return userDirectory().findChildFiles (juce::File::findFiles, false, "*.doubleup");
}
} // namespace du
