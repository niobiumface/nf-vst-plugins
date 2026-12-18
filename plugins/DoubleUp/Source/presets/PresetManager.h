#pragma once

#include "../JucePreamble.h"

#include <array>

namespace du
{
class PresetManager
{
public:
    static constexpr int count = 12;
    struct Preset
    {
        juce::String name;
        float v[11] {};
        bool killDry = false;
    };

    PresetManager();
    const Preset& get (int index) const noexcept { return presets[(size_t) juce::jlimit (0, count - 1, index)]; }
    juce::File userDirectory() const;
    juce::Array<juce::File> listUserPresets() const;

private:
    std::array<Preset, count> presets;
};
} // namespace du
