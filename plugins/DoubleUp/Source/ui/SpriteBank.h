#pragma once

#include "IndexedImage.h"

namespace du
{
class SpriteBank
{
public:
    SpriteBank();
    const IndexedImage& scene (int level, int frame) const noexcept;
    const IndexedImage& uiFrame() const noexcept { return frameImg; }
    const IndexedImage& knobMain() const noexcept { return mainKnob; }
    const IndexedImage& knobSmall() const noexcept { return smallKnob; }
    const IndexedImage& modeRap() const noexcept { return rap; }
    const IndexedImage& modeRnb() const noexcept { return rnb; }
    const IndexedImage& bypassOff() const noexcept { return bypOff; }
    const IndexedImage& bypassOn() const noexcept { return bypOn; }

private:
    IndexedImage scenes[11][3];
    IndexedImage frameImg, mainKnob, smallKnob, rap, rnb, bypOff, bypOn;
};
} // namespace du
