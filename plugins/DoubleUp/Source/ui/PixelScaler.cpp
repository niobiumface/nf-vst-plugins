#include "PixelScaler.h"

namespace du
{
void PixelScaler::writePixel (juce::Image::BitmapData& bmp, int x, int y, uint32_t argb) noexcept
{
    if (x < 0 || y < 0 || x >= bmp.width || y >= bmp.height)
        return;
    *reinterpret_cast<uint32_t*> (bmp.getPixelPointer (x, y)) = argb;
}

void PixelScaler::fill (juce::Image::BitmapData& bmp, uint32_t argb) noexcept
{
    for (int y = 0; y < bmp.height; ++y)
        for (int x = 0; x < bmp.width; ++x)
            writePixel (bmp, x, y, argb);
}

void PixelScaler::blit (juce::Image::BitmapData& dst, int dx, int dy, const IndexedImage& src,
                        int sx, int sy, int sw, int sh, const uint8_t* lut) noexcept
{
    for (int y = 0; y < sh; ++y)
    {
        for (int x = 0; x < sw; ++x)
        {
            uint8_t ix = src.at (sx + x, sy + y);
            if (ix == 255 || ix > 17)
                continue;
            if (lut != nullptr)
                ix = lut[ix];
            writePixel (dst, dx + x, dy + y, kArgb[ix]);
        }
    }
}

void PixelScaler::scaleNearest (const juce::Image& src, juce::Image& dst, int scale)
{
    if (scale < 1) scale = 1;
    const int w = src.getWidth();
    const int h = src.getHeight();
    if (dst.getWidth() != w * scale || dst.getHeight() != h * scale || ! dst.isValid())
        dst = juce::Image (juce::Image::ARGB, w * scale, h * scale, false);

    juce::Image::BitmapData s (src, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData d (dst, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < h; ++y)
    {
        for (int sy = 0; sy < scale; ++sy)
        {
            for (int x = 0; x < w; ++x)
            {
                const uint32_t p = *reinterpret_cast<const uint32_t*> (s.getPixelPointer (x, y));
                const int dy = y * scale + sy;
                for (int sx = 0; sx < scale; ++sx)
                    *reinterpret_cast<uint32_t*> (d.getPixelPointer (x * scale + sx, dy)) = p;
            }
        }
    }
}
} // namespace du
