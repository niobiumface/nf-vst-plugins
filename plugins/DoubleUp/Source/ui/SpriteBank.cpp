#include "SpriteBank.h"
#include "BinaryData.h"

namespace du
{
namespace
{
IndexedImage load (const char* data, int size)
{
    return IndexedImage::decode (data, size);
}
}

SpriteBank::SpriteBank()
{
    scenes[0][0] = load (DoubleUpData::double_000_f0_png, DoubleUpData::double_000_f0_pngSize);
    scenes[0][1] = load (DoubleUpData::double_000_f1_png, DoubleUpData::double_000_f1_pngSize);
    scenes[0][2] = load (DoubleUpData::double_000_f2_png, DoubleUpData::double_000_f2_pngSize);
    scenes[1][0] = load (DoubleUpData::double_010_f0_png, DoubleUpData::double_010_f0_pngSize);
    scenes[1][1] = load (DoubleUpData::double_010_f1_png, DoubleUpData::double_010_f1_pngSize);
    scenes[1][2] = load (DoubleUpData::double_010_f2_png, DoubleUpData::double_010_f2_pngSize);
    scenes[2][0] = load (DoubleUpData::double_020_f0_png, DoubleUpData::double_020_f0_pngSize);
    scenes[2][1] = load (DoubleUpData::double_020_f1_png, DoubleUpData::double_020_f1_pngSize);
    scenes[2][2] = load (DoubleUpData::double_020_f2_png, DoubleUpData::double_020_f2_pngSize);
    scenes[3][0] = load (DoubleUpData::double_030_f0_png, DoubleUpData::double_030_f0_pngSize);
    scenes[3][1] = load (DoubleUpData::double_030_f1_png, DoubleUpData::double_030_f1_pngSize);
    scenes[3][2] = load (DoubleUpData::double_030_f2_png, DoubleUpData::double_030_f2_pngSize);
    scenes[4][0] = load (DoubleUpData::double_040_f0_png, DoubleUpData::double_040_f0_pngSize);
    scenes[4][1] = load (DoubleUpData::double_040_f1_png, DoubleUpData::double_040_f1_pngSize);
    scenes[4][2] = load (DoubleUpData::double_040_f2_png, DoubleUpData::double_040_f2_pngSize);
    scenes[5][0] = load (DoubleUpData::double_050_f0_png, DoubleUpData::double_050_f0_pngSize);
    scenes[5][1] = load (DoubleUpData::double_050_f1_png, DoubleUpData::double_050_f1_pngSize);
    scenes[5][2] = load (DoubleUpData::double_050_f2_png, DoubleUpData::double_050_f2_pngSize);
    scenes[6][0] = load (DoubleUpData::double_060_f0_png, DoubleUpData::double_060_f0_pngSize);
    scenes[6][1] = load (DoubleUpData::double_060_f1_png, DoubleUpData::double_060_f1_pngSize);
    scenes[6][2] = load (DoubleUpData::double_060_f2_png, DoubleUpData::double_060_f2_pngSize);
    scenes[7][0] = load (DoubleUpData::double_070_f0_png, DoubleUpData::double_070_f0_pngSize);
    scenes[7][1] = load (DoubleUpData::double_070_f1_png, DoubleUpData::double_070_f1_pngSize);
    scenes[7][2] = load (DoubleUpData::double_070_f2_png, DoubleUpData::double_070_f2_pngSize);
    scenes[8][0] = load (DoubleUpData::double_080_f0_png, DoubleUpData::double_080_f0_pngSize);
    scenes[8][1] = load (DoubleUpData::double_080_f1_png, DoubleUpData::double_080_f1_pngSize);
    scenes[8][2] = load (DoubleUpData::double_080_f2_png, DoubleUpData::double_080_f2_pngSize);
    scenes[9][0] = load (DoubleUpData::double_090_f0_png, DoubleUpData::double_090_f0_pngSize);
    scenes[9][1] = load (DoubleUpData::double_090_f1_png, DoubleUpData::double_090_f1_pngSize);
    scenes[9][2] = load (DoubleUpData::double_090_f2_png, DoubleUpData::double_090_f2_pngSize);
    scenes[10][0] = load (DoubleUpData::double_100_f0_png, DoubleUpData::double_100_f0_pngSize);
    scenes[10][1] = load (DoubleUpData::double_100_f1_png, DoubleUpData::double_100_f1_pngSize);
    scenes[10][2] = load (DoubleUpData::double_100_f2_png, DoubleUpData::double_100_f2_pngSize);
    frameImg = load (DoubleUpData::ui_frame_png, DoubleUpData::ui_frame_pngSize);
    mainKnob = load (DoubleUpData::knob_main_strip_png, DoubleUpData::knob_main_strip_pngSize);
    smallKnob = load (DoubleUpData::knob_small_strip_png, DoubleUpData::knob_small_strip_pngSize);
    rap = load (DoubleUpData::mode_rap_png, DoubleUpData::mode_rap_pngSize);
    rnb = load (DoubleUpData::mode_rnb_png, DoubleUpData::mode_rnb_pngSize);
    bypOff = load (DoubleUpData::bypass_off_png, DoubleUpData::bypass_off_pngSize);
    bypOn = load (DoubleUpData::bypass_on_png, DoubleUpData::bypass_on_pngSize);
}

const IndexedImage& SpriteBank::scene (int level, int frame) const noexcept
{
    if (level < 0) level = 0;
    if (level > 10) level = 10;
    if (frame < 0) frame = 0;
    if (frame > 2) frame = 2;
    return scenes[level][frame];
}
} // namespace du
