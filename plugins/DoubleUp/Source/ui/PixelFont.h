#pragma once

#include "../JucePreamble.h"

namespace du
{
class PixelFont
{
public:
    static int textWidth (const juce::String& text) noexcept;
    static void draw (juce::Image::BitmapData& bmp, int x, int y, const juce::String& text, uint32_t argb) noexcept;
};
} // namespace du
