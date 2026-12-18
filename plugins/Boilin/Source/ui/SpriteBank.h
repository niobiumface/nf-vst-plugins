#pragma once

#include <juce_graphics/juce_graphics.h>

#include <cstdint>
#include <vector>

namespace boilin
{

struct IndexImage
{
    int width = 0;
    int height = 0;
    std::vector<uint8_t> index;

    uint8_t at (int x, int y) const noexcept
    {
        return index[(size_t) y * (size_t) width + (size_t) x];
    }
};

class SpriteBank
{
public:
    SpriteBank();

    bool isValid() const noexcept { return valid; }
    const juce::String& error() const noexcept { return errorText; }

    const IndexImage& scene (int level, int frame) const noexcept;
    const IndexImage& uiFrame() const noexcept { return frameImage; }
    const IndexImage& heatStrip() const noexcept { return heatKnobs; }
    const IndexImage& colorStrip() const noexcept { return colorKnobs; }
    const IndexImage& smallStrip() const noexcept { return smallKnobs; }
    const IndexImage& bypassOff() const noexcept { return bypassOffImage; }
    const IndexImage& bypassOn() const noexcept { return bypassOnImage; }

    bool framesDiffer (int level) const noexcept;
    juce::Rectangle<int> dirtyRect (int level) const noexcept;

    static int quantise (uint8_t r, uint8_t g, uint8_t b, uint8_t a, bool& known) noexcept;

private:
    IndexImage load (const char* resource, int wantW, int wantH);
    void buildDirtyRects();

    bool valid = false;
    juce::String errorText;
    IndexImage scenes[11][3];
    IndexImage frameImage, heatKnobs, colorKnobs, smallKnobs, bypassOffImage, bypassOnImage;
    juce::Rectangle<int> dirty[11];
    bool differ[11] {};
};

} // namespace boilin
