#include "PixelScaler.h"

juce::Image scaleNearest (const juce::Image& source, int factor)
{
    if (! source.isValid() || factor <= 1)
        return source;

    juce::Image dest (juce::Image::ARGB, source.getWidth() * factor, source.getHeight() * factor, true);
    const juce::Image::BitmapData src (source, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData dst (dest, juce::Image::BitmapData::writeOnly);

    for (int y = 0; y < source.getHeight(); ++y)
    {
        for (int x = 0; x < source.getWidth(); ++x)
        {
            const auto colour = src.getPixelColour (x, y);
            for (int oy = 0; oy < factor; ++oy)
                for (int ox = 0; ox < factor; ++ox)
                    dst.setPixelColour (x * factor + ox, y * factor + oy, colour);
        }
    }

    return dest;
}
