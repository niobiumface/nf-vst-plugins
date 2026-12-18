#pragma once

#include "IndexedImage.h"

class SpriteBank
{
public:
    bool load();

    const IndexedImage& scene (int level, int frame) const noexcept;
    const IndexedImage& frameImage() const noexcept { return uiFrame; }
    const IndexedImage& goldStrip() const noexcept { return gold; }
    const IndexedImage& smallStrip() const noexcept { return small; }
    const IndexedImage& subOff() const noexcept { return subOffImage; }
    const IndexedImage& subOn() const noexcept { return subOnImage; }

    bool loaded = false;
    IndexedImage scenes[11][3];
    IndexedImage uiFrame;
    IndexedImage gold;
    IndexedImage small;
    IndexedImage subOffImage;
    IndexedImage subOnImage;
};
