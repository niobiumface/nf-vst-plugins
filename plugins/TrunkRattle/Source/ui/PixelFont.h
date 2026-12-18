#pragma once

#include <juce_graphics/juce_graphics.h>

struct PixelFont
{
    static int textWidth (int length) noexcept { return length <= 0 ? 0 : length * 6 - 1; }
    static void drawText (juce::Image& dest, int x, int y, const juce::String& text, juce::Colour colour);
    static void drawCredit (juce::Image& dest, int x, int y);
};
