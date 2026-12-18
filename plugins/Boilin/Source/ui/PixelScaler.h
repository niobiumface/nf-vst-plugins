#pragma once

#include <juce_graphics/juce_graphics.h>

namespace boilin
{

class PixelScaler
{
public:
    static juce::Image scale (const juce::Image& source, int factor);
    static void blit (juce::Graphics& g, const juce::Image& image, int x, int y);
};

} // namespace boilin
