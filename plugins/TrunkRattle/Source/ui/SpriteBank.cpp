#include "SpriteBank.h"

#include <BinaryData.h>

namespace
{
IndexedImage take (const char* data, int size)
{
    return IndexedImage::fromMemory (data, (size_t) size);
}
} // namespace

bool SpriteBank::load()
{
    scenes[0][0] = take (TrunkRattleData::rattle_000_f0_png, TrunkRattleData::rattle_000_f0_pngSize);
    scenes[0][1] = take (TrunkRattleData::rattle_000_f1_png, TrunkRattleData::rattle_000_f1_pngSize);
    scenes[0][2] = take (TrunkRattleData::rattle_000_f2_png, TrunkRattleData::rattle_000_f2_pngSize);
    scenes[1][0] = take (TrunkRattleData::rattle_010_f0_png, TrunkRattleData::rattle_010_f0_pngSize);
    scenes[1][1] = take (TrunkRattleData::rattle_010_f1_png, TrunkRattleData::rattle_010_f1_pngSize);
    scenes[1][2] = take (TrunkRattleData::rattle_010_f2_png, TrunkRattleData::rattle_010_f2_pngSize);
    scenes[2][0] = take (TrunkRattleData::rattle_020_f0_png, TrunkRattleData::rattle_020_f0_pngSize);
    scenes[2][1] = take (TrunkRattleData::rattle_020_f1_png, TrunkRattleData::rattle_020_f1_pngSize);
    scenes[2][2] = take (TrunkRattleData::rattle_020_f2_png, TrunkRattleData::rattle_020_f2_pngSize);
    scenes[3][0] = take (TrunkRattleData::rattle_030_f0_png, TrunkRattleData::rattle_030_f0_pngSize);
    scenes[3][1] = take (TrunkRattleData::rattle_030_f1_png, TrunkRattleData::rattle_030_f1_pngSize);
    scenes[3][2] = take (TrunkRattleData::rattle_030_f2_png, TrunkRattleData::rattle_030_f2_pngSize);
    scenes[4][0] = take (TrunkRattleData::rattle_040_f0_png, TrunkRattleData::rattle_040_f0_pngSize);
    scenes[4][1] = take (TrunkRattleData::rattle_040_f1_png, TrunkRattleData::rattle_040_f1_pngSize);
    scenes[4][2] = take (TrunkRattleData::rattle_040_f2_png, TrunkRattleData::rattle_040_f2_pngSize);
    scenes[5][0] = take (TrunkRattleData::rattle_050_f0_png, TrunkRattleData::rattle_050_f0_pngSize);
    scenes[5][1] = take (TrunkRattleData::rattle_050_f1_png, TrunkRattleData::rattle_050_f1_pngSize);
    scenes[5][2] = take (TrunkRattleData::rattle_050_f2_png, TrunkRattleData::rattle_050_f2_pngSize);
    scenes[6][0] = take (TrunkRattleData::rattle_060_f0_png, TrunkRattleData::rattle_060_f0_pngSize);
    scenes[6][1] = take (TrunkRattleData::rattle_060_f1_png, TrunkRattleData::rattle_060_f1_pngSize);
    scenes[6][2] = take (TrunkRattleData::rattle_060_f2_png, TrunkRattleData::rattle_060_f2_pngSize);
    scenes[7][0] = take (TrunkRattleData::rattle_070_f0_png, TrunkRattleData::rattle_070_f0_pngSize);
    scenes[7][1] = take (TrunkRattleData::rattle_070_f1_png, TrunkRattleData::rattle_070_f1_pngSize);
    scenes[7][2] = take (TrunkRattleData::rattle_070_f2_png, TrunkRattleData::rattle_070_f2_pngSize);
    scenes[8][0] = take (TrunkRattleData::rattle_080_f0_png, TrunkRattleData::rattle_080_f0_pngSize);
    scenes[8][1] = take (TrunkRattleData::rattle_080_f1_png, TrunkRattleData::rattle_080_f1_pngSize);
    scenes[8][2] = take (TrunkRattleData::rattle_080_f2_png, TrunkRattleData::rattle_080_f2_pngSize);
    scenes[9][0] = take (TrunkRattleData::rattle_090_f0_png, TrunkRattleData::rattle_090_f0_pngSize);
    scenes[9][1] = take (TrunkRattleData::rattle_090_f1_png, TrunkRattleData::rattle_090_f1_pngSize);
    scenes[9][2] = take (TrunkRattleData::rattle_090_f2_png, TrunkRattleData::rattle_090_f2_pngSize);
    scenes[10][0] = take (TrunkRattleData::rattle_100_f0_png, TrunkRattleData::rattle_100_f0_pngSize);
    scenes[10][1] = take (TrunkRattleData::rattle_100_f1_png, TrunkRattleData::rattle_100_f1_pngSize);
    scenes[10][2] = take (TrunkRattleData::rattle_100_f2_png, TrunkRattleData::rattle_100_f2_pngSize);

    uiFrame = take (TrunkRattleData::ui_frame_png, TrunkRattleData::ui_frame_pngSize);
    gold = take (TrunkRattleData::knob_gold_strip_png, TrunkRattleData::knob_gold_strip_pngSize);
    small = take (TrunkRattleData::knob_small_strip_png, TrunkRattleData::knob_small_strip_pngSize);
    subOffImage = take (TrunkRattleData::sub_off_png, TrunkRattleData::sub_off_pngSize);
    subOnImage = take (TrunkRattleData::sub_on_png, TrunkRattleData::sub_on_pngSize);

    loaded = uiFrame.valid() && gold.valid() && small.valid();
    return loaded;
}

const IndexedImage& SpriteBank::scene (int level, int frame) const noexcept
{
    const int L = juce::jlimit (0, 10, level);
    const int F = juce::jlimit (0, 2, frame);
    return scenes[L][F];
}
