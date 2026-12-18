#include "IndexedImage.h"

#include "../JucePreamble.h"

namespace du
{
IndexedImage IndexedImage::decode (const void* data, int size)
{
    IndexedImage out;
    auto img = juce::ImageFileFormat::loadFrom (data, (size_t) size);
    if (! img.isValid())
        return out;
    out.w = img.getWidth();
    out.h = img.getHeight();
    out.idx.assign ((size_t) out.w * (size_t) out.h, 0);
    for (int y = 0; y < out.h; ++y)
    {
        for (int x = 0; x < out.w; ++x)
        {
            const auto c = img.getPixelAt (x, y);
            const size_t i = (size_t) (y * out.w + x);
            if (c.getAlpha() == 0)
            {
                out.idx[i] = 255;
                continue;
            }
            const int id = paletteIndex (c.getRed(), c.getGreen(), c.getBlue());
            out.idx[i] = (uint8_t) (id < 0 ? 0 : id);
        }
    }
    return out;
}
} // namespace du
