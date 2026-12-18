#include "PixelFont.h"

#include "PixelFontData.h"
#include "PixelScaler.h"

namespace du
{
int PixelFont::textWidth (const juce::String& text) noexcept
{
    const int n = text.length();
    return n <= 0 ? 0 : n * 6 - 1;
}

void PixelFont::draw (juce::Image::BitmapData& bmp, int x, int y, const juce::String& text, uint32_t argb) noexcept
{
    const auto raw = text.toRawUTF8();
    int cx = x;
    for (int i = 0; raw[i] != 0; ++i)
    {
        const auto* rows = duGlyphRows (raw[i]);
        if (rows != nullptr)
        {
            for (int row = 0; row < 7; ++row)
                for (int col = 0; col < 5; ++col)
                    if ((rows[row] & (1u << (4 - col))) != 0)
                        PixelScaler::writePixel (bmp, cx + col, y + row, argb);
        }
        cx += 6;
    }
}
} // namespace du
