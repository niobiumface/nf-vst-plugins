#include "PixelScaler.h"

namespace boilin
{

juce::Image PixelScaler::scale (const juce::Image& source, int factor)
{
    if (! source.isValid())
        return {};

    factor = std::max (1, factor);
    if (factor == 1)
        return source.createCopy();

    const int w = source.getWidth();
    const int h = source.getHeight();
    juce::Image dest (juce::Image::ARGB, w * factor, h * factor, false);
    juce::Image::BitmapData src (source, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData dst (dest, juce::Image::BitmapData::writeOnly);

    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const auto* pixel = reinterpret_cast<const juce::PixelARGB*> (src.getPixelPointer (x, y));
            for (int dy = 0; dy < factor; ++dy)
            {
                for (int dx = 0; dx < factor; ++dx)
                {
                    auto* out = reinterpret_cast<juce::PixelARGB*> (dst.getPixelPointer (x * factor + dx, y * factor + dy));
                    *out = *pixel;
                }
            }
        }
    }

    return dest;
}

void PixelScaler::blit (juce::Graphics& g, const juce::Image& image, int x, int y)
{
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.drawImageAt (image, x, y);
}

} // namespace boilin
