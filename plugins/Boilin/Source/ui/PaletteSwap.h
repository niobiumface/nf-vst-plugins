#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>

namespace boilin
{

struct Rgb
{
    uint8_t r = 0, g = 0, b = 0;
};

struct Palette4
{
    Rgb c[4] {};

    juce::uint32 argb (int index) const noexcept
    {
        const auto& p = c[(size_t) juce::jlimit (0, 3, index)];
        return 0xff000000u | ((juce::uint32) p.r << 16) | ((juce::uint32) p.g << 8) | (juce::uint32) p.b;
    }
};

class PaletteSwap
{
public:
    PaletteSwap();

    const Palette4& at (int percent) const noexcept { return palettes[(size_t) juce::jlimit (0, 100, percent)]; }
    static int stepFor (float colorPercent) noexcept;

    static bool parseHex (const juce::String& text, Rgb& out) noexcept;

private:
    Palette4 palettes[101] {};
};

} // namespace boilin
