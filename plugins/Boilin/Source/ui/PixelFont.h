#pragma once

#include <juce_graphics/juce_graphics.h>

namespace boilin
{

class PixelFont
{
public:
    static constexpr int height = 7;

    static int textWidth (int numChars) noexcept { return numChars <= 0 ? 0 : numChars * 6 - 1; }
    static void draw (juce::Image::BitmapData& dest, const juce::String& text, int x, int y, juce::uint32 argb) noexcept;

private:
    static const char* rows (juce::juce_wchar character) noexcept;
};

} // namespace boilin
