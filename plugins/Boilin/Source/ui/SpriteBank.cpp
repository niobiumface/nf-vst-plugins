#include "SpriteBank.h"

#include <BinaryData.h>

#include <algorithm>

namespace boilin
{

int SpriteBank::quantise (uint8_t r, uint8_t g, uint8_t b, uint8_t a, bool& known) noexcept
{
    if (a == 0)
        return 255;

    const juce::uint32 rgb = ((juce::uint32) r << 16) | ((juce::uint32) g << 8) | (juce::uint32) b;
    switch (rgb)
    {
        case 0x0F380F: return 0;
        case 0x306230: return 1;
        case 0x8BAC0F: return 2;
        case 0x9BBC0F: return 3;
        default:
            known = false;
            return 0;
    }
}

IndexImage SpriteBank::load (const char* resource, int wantW, int wantH)
{
    IndexImage image;
    int size = 0;
    const auto* data = BoilinData::getNamedResource (resource, size);
    if (data == nullptr || size <= 0)
    {
        valid = false;
        errorText = juce::String ("missing ") + resource;
        return image;
    }

    auto decoded = juce::ImageFileFormat::loadFrom (data, (size_t) size);
    if (! decoded.isValid() || decoded.getWidth() != wantW || decoded.getHeight() != wantH)
    {
        valid = false;
        errorText = juce::String ("bad image ") + resource;
        return image;
    }

    image.width = wantW;
    image.height = wantH;
    image.index.resize ((size_t) wantW * (size_t) wantH);

    juce::Image::BitmapData bits (decoded, juce::Image::BitmapData::readOnly);
    bool known = true;
    for (int y = 0; y < wantH; ++y)
    {
        for (int x = 0; x < wantW; ++x)
        {
            const auto c = bits.getPixelColour (x, y);
            const int index = quantise ((uint8_t) c.getRed(), (uint8_t) c.getGreen(), (uint8_t) c.getBlue(), (uint8_t) c.getAlpha(), known);
            image.index[(size_t) y * (size_t) wantW + (size_t) x] = (uint8_t) index;
        }
    }

    if (! known)
    {
        valid = false;
        errorText = juce::String ("unknown colour in ") + resource;
    }

    return image;
}

SpriteBank::SpriteBank()
{
    valid = true;
    for (int level = 0; level <= 10; ++level)
    {
        for (int frame = 0; frame < 3; ++frame)
        {
            const auto name = juce::String::formatted ("heat_%03d_f%d_png", level * 10, frame);
            scenes[level][frame] = load (name.toRawUTF8(), 240, 124);
        }
    }

    frameImage = load ("ui_frame_png", 240, 186);
    heatKnobs = load ("knob_heat_strip_png", 24, 1536);
    colorKnobs = load ("knob_color_strip_png", 24, 1536);
    smallKnobs = load ("knob_small_strip_png", 12, 384);
    bypassOffImage = load ("bypass_off_png", 18, 10);
    bypassOnImage = load ("bypass_on_png", 18, 10);
    buildDirtyRects();
}

const IndexImage& SpriteBank::scene (int level, int frame) const noexcept
{
    return scenes[juce::jlimit (0, 10, level)][juce::jlimit (0, 2, frame)];
}

void SpriteBank::buildDirtyRects()
{
    for (int level = 0; level <= 10; ++level)
    {
        const auto& a = scenes[level][0];
        const auto& b = scenes[level][1];
        const auto& c = scenes[level][2];
        if (a.index.empty() || a.index.size() != b.index.size() || a.index.size() != c.index.size())
        {
            differ[level] = false;
            continue;
        }

        int minX = a.width, minY = a.height, maxX = -1, maxY = -1;
        for (int y = 0; y < a.height; ++y)
        {
            for (int x = 0; x < a.width; ++x)
            {
                const auto i0 = a.at (x, y);
                const auto i1 = b.at (x, y);
                const auto i2 = c.at (x, y);
                if (i0 != i1 || i1 != i2)
                {
                    minX = std::min (minX, x);
                    minY = std::min (minY, y);
                    maxX = std::max (maxX, x);
                    maxY = std::max (maxY, y);
                }
            }
        }

        differ[level] = maxX >= 0;
        if (differ[level])
            dirty[level] = { minX, minY, maxX - minX + 1, maxY - minY + 1 };
    }
}

bool SpriteBank::framesDiffer (int level) const noexcept
{
    return differ[juce::jlimit (0, 10, level)];
}

juce::Rectangle<int> SpriteBank::dirtyRect (int level) const noexcept
{
    return dirty[juce::jlimit (0, 10, level)];
}

} // namespace boilin
