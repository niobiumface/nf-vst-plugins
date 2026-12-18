#pragma once

#include <cstdint>
#include <vector>
#include <juce_graphics/juce_graphics.h>

inline constexpr int kTransparent = 255;

struct PaletteRgb
{
    uint8_t r, g, b;
};

inline constexpr PaletteRgb kPalette[20] = {
    { 0x07, 0x05, 0x0C }, { 0x12, 0x0E, 0x1C }, { 0x1B, 0x13, 0x30 }, { 0x29, 0x1C, 0x46 },
    { 0x3B, 0x28, 0x63 }, { 0x53, 0x38, 0x86 }, { 0x72, 0x4F, 0xB0 }, { 0x8E, 0x24, 0x7D },
    { 0xD4, 0x42, 0xB5 }, { 0x4A, 0x32, 0x0A }, { 0x87, 0x5E, 0x16 }, { 0xC8, 0x93, 0x28 },
    { 0xF5, 0xC8, 0x4C }, { 0x44, 0x48, 0x57 }, { 0x85, 0x8C, 0x9E }, { 0xDC, 0xE2, 0xF0 },
    { 0x8F, 0x16, 0x22 }, { 0xEE, 0x2C, 0x3C }, { 0x28, 0xD8, 0x64 }, { 0x3C, 0xE2, 0xF2 },
};

struct IndexedImage
{
    int width = 0;
    int height = 0;
    std::vector<uint8_t> pixels;
    int foreignColours = 0;
    int partialAlpha = 0;

    bool valid() const noexcept { return width > 0 && height > 0 && (int) pixels.size() == width * height; }
    uint8_t at (int x, int y) const noexcept { return pixels[(size_t) y * (size_t) width + (size_t) x]; }

    static IndexedImage fromMemory (const void* data, size_t size);

    int countValue (uint8_t index) const noexcept;
    int countTransparent() const noexcept;
    bool opaqueOutside (int x0, int y0, int x1, int y1) const noexcept;

    void stamp (juce::Image& dest, int dx, int dy, const int* remap) const;
    void stampRect (juce::Image& dest, int dx, int dy, int sx, int sy, int sw, int sh) const;
};

juce::Colour paletteColour (int index) noexcept;
