#include "PaletteSwap.h"

#include <BinaryData.h>

#include <cmath>

namespace boilin
{
namespace
{

Palette4 fallback0() noexcept
{
    return { { { 0x2B, 0x1A, 0x10 }, { 0x7A, 0x3E, 0x1E }, { 0xD8, 0x8A, 0x3A }, { 0xF8, 0xD8, 0xA0 } } };
}

Palette4 fallback50() noexcept
{
    return { { { 0x0F, 0x38, 0x0F }, { 0x30, 0x62, 0x30 }, { 0x8B, 0xAC, 0x0F }, { 0x9B, 0xBC, 0x0F } } };
}

Palette4 fallback100() noexcept
{
    return { { { 0x0E, 0x1A, 0x3A }, { 0x2E, 0x5A, 0x9A }, { 0x7E, 0xB6, 0xE8 }, { 0xE0, 0xF4, 0xFF } } };
}

Rgb lerpChannel (Rgb a, Rgb b, float t) noexcept
{
    const auto ch = [t] (int from, int to)
    {
        return (uint8_t) std::lround ((float) from + ((float) to - (float) from) * t);
    };
    return { ch (a.r, b.r), ch (a.g, b.g), ch (a.b, b.b) };
}

Palette4 lerpPalette (const Palette4& a, const Palette4& b, float t) noexcept
{
    Palette4 out;
    for (int i = 0; i < 4; ++i)
        out.c[i] = lerpChannel (a.c[i], b.c[i], t);
    return out;
}

Palette4 readPalette (const juce::var& value, const Palette4& fallback)
{
    if (! value.isArray() || value.size() < 4)
        return fallback;

    Palette4 out = fallback;
    for (int i = 0; i < 4; ++i)
    {
        Rgb rgb;
        if (PaletteSwap::parseHex (value[i].toString(), rgb))
            out.c[i] = rgb;
    }
    return out;
}

} // namespace

bool PaletteSwap::parseHex (const juce::String& text, Rgb& out) noexcept
{
    auto s = text.trim();
    if (s.startsWithChar ('#'))
        s = s.substring (1);
    if (s.length() != 6)
        return false;

    const auto value = s.getHexValue32();
    out.r = (uint8_t) ((value >> 16) & 0xff);
    out.g = (uint8_t) ((value >> 8) & 0xff);
    out.b = (uint8_t) (value & 0xff);
    return true;
}

int PaletteSwap::stepFor (float colorPercent) noexcept
{
    return juce::jlimit (0, 100, (int) std::lround (colorPercent));
}

PaletteSwap::PaletteSwap()
{
    auto p0 = fallback0();
    auto p50 = fallback50();
    auto p100 = fallback100();

    int size = 0;
    if (const auto* data = BoilinData::getNamedResource ("palette_json", size))
    {
        const auto parsed = juce::JSON::parse (juce::String::fromUTF8 (data, size));
        if (auto* obj = parsed.getDynamicObject())
        {
            const auto palettesVar = obj->getProperty ("color_palettes");
            if (auto* palObj = palettesVar.getDynamicObject())
            {
                p0 = readPalette (palObj->getProperty ("0"), p0);
                p50 = readPalette (palObj->getProperty ("50"), p50);
                p100 = readPalette (palObj->getProperty ("100"), p100);
            }
        }
    }

    for (int i = 0; i <= 100; ++i)
    {
        if (i == 0)
            palettes[i] = p0;
        else if (i == 50)
            palettes[i] = p50;
        else if (i == 100)
            palettes[i] = p100;
        else if (i < 50)
            palettes[i] = lerpPalette (p0, p50, (float) i / 50.0f);
        else
            palettes[i] = lerpPalette (p50, p100, (float) (i - 50) / 50.0f);
    }
}

} // namespace boilin
