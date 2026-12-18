#pragma once

#include "../JucePreamble.h"
#include "IndexedImage.h"

namespace du
{
class PixelScaler
{
public:
    static void writePixel (juce::Image::BitmapData& bmp, int x, int y, uint32_t argb) noexcept;
    static void fill (juce::Image::BitmapData& bmp, uint32_t argb) noexcept;
    static void blit (juce::Image::BitmapData& dst, int dx, int dy, const IndexedImage& src,
                      int sx, int sy, int sw, int sh, const uint8_t* lut) noexcept;
    static void scaleNearest (const juce::Image& src, juce::Image& dst, int scale);
};
} // namespace du
