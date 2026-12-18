#include "IndexedImage.h"

#include <cmath>

namespace
{
int matchColour (uint8_t r, uint8_t g, uint8_t b)
{
    const int key = ((int) r << 16) | ((int) g << 8) | (int) b;

    switch (key)
    {
        case 0x07050C: return 0;
        case 0x120E1C: return 1;
        case 0x1B1330: return 2;
        case 0x291C46: return 3;
        case 0x3B2863: return 4;
        case 0x533886: return 5;
        case 0x724FB0: return 6;
        case 0x8E247D: return 7;
        case 0xD442B5: return 8;
        case 0x4A320A: return 9;
        case 0x875E16: return 10;
        case 0xC89328: return 11;
        case 0xF5C84C: return 12;
        case 0x444857: return 13;
        case 0x858C9E: return 14;
        case 0xDCE2F0: return 15;
        case 0x8F1622: return 16;
        case 0xEE2C3C: return 17;
        case 0x28D864: return 18;
        case 0x3CE2F2: return 19;
        default: break;
    }

    return -1;
}
} // namespace

juce::Colour paletteColour (int index) noexcept
{
    if (index < 0 || index > 19)
        return juce::Colours::transparentBlack;

    const auto& c = kPalette[index];
    return juce::Colour (c.r, c.g, c.b);
}

IndexedImage IndexedImage::fromMemory (const void* data, size_t size)
{
    IndexedImage image;
    auto decoded = juce::ImageFileFormat::loadFrom (data, size);

    if (! decoded.isValid())
        return image;

    image.width = decoded.getWidth();
    image.height = decoded.getHeight();
    image.pixels.assign ((size_t) image.width * (size_t) image.height, (uint8_t) kTransparent);

    for (int y = 0; y < image.height; ++y)
    {
        for (int x = 0; x < image.width; ++x)
        {
            const auto c = decoded.getPixelAt (x, y);
            const int alpha = c.getAlpha();
            auto& dst = image.pixels[(size_t) y * (size_t) image.width + (size_t) x];

            if (alpha == 0)
            {
                dst = (uint8_t) kTransparent;
                continue;
            }

            if (alpha != 255)
                ++image.partialAlpha;

            const int index = matchColour (c.getRed(), c.getGreen(), c.getBlue());
            if (index < 0)
            {
                ++image.foreignColours;
                dst = 0;
            }
            else
            {
                dst = (uint8_t) index;
            }
        }
    }

    return image;
}

int IndexedImage::countValue (uint8_t index) const noexcept
{
    int n = 0;
    for (auto p : pixels)
        if (p == index)
            ++n;
    return n;
}

int IndexedImage::countTransparent() const noexcept
{
    return countValue ((uint8_t) kTransparent);
}

bool IndexedImage::opaqueOutside (int x0, int y0, int x1, int y1) const noexcept
{
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (at (x, y) == kTransparent && (x < x0 || x > x1 || y < y0 || y > y1))
                return false;
    return true;
}

void IndexedImage::stamp (juce::Image& dest, int dx, int dy, const int* remap) const
{
    stampRect (dest, dx, dy, 0, 0, width, height);
    juce::ignoreUnused (remap);

    if (remap == nullptr)
        return;

    juce::Image::BitmapData bits (dest, juce::Image::BitmapData::readWrite);

    for (int y = 0; y < height; ++y)
    {
        const int destY = y + dy;
        if (destY < 0 || destY >= dest.getHeight())
            continue;

        for (int x = 0; x < width; ++x)
        {
            const int destX = x + dx;
            if (destX < 0 || destX >= dest.getWidth())
                continue;

            const int index = pixels[(size_t) y * (size_t) width + (size_t) x];
            if (index == kTransparent)
                continue;

            const int mapped = remap[index];
            bits.setPixelColour (destX, destY, paletteColour (mapped));
        }
    }
}

void IndexedImage::stampRect (juce::Image& dest, int dx, int dy, int sx, int sy, int sw, int sh) const
{
    if (! dest.isValid() || ! valid())
        return;

    juce::Image::BitmapData bits (dest, juce::Image::BitmapData::readWrite);

    for (int y = 0; y < sh; ++y)
    {
        const int srcY = sy + y;
        const int dstY = dy + y;
        if (srcY < 0 || srcY >= height || dstY < 0 || dstY >= dest.getHeight())
            continue;

        for (int x = 0; x < sw; ++x)
        {
            const int srcX = sx + x;
            const int dstX = dx + x;
            if (srcX < 0 || srcX >= width || dstX < 0 || dstX >= dest.getWidth())
                continue;

            const int index = at (srcX, srcY);
            if (index == kTransparent)
                continue;

            bits.setPixelColour (dstX, dstY, paletteColour (index));
        }
    }
}
