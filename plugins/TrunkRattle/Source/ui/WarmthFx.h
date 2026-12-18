#pragma once

#include <cmath>
#include <juce_core/juce_core.h>

inline int rattleToLevel (float rattlePercent) noexcept
{
    const int tenths = (int) std::lround (juce::jlimit (0.0f, 100.0f, rattlePercent) * 10.0f);
    return juce::jlimit (0, 10, (tenths + 50) / 100);
}

inline int warmthStageFor (float warmth) noexcept
{
    const int stage = (int) ((std::lround (warmth) * 3 + 50) / 100);
    return juce::jlimit (0, 3, stage);
}

// Palette indices: M1=7 M2=8 V3=5 V4=6 G1=10 G2=11 G3=12 R1=16 R2=17 C2=19
inline int warmthRemapIndex (int index, int stage) noexcept
{
    if (index < 0 || index > 19)
        return index;

    switch (stage)
    {
        case 0:
            if (index == 8) return 19;
            if (index == 7) return 5;
            break;
        case 2:
            if (index == 6) return 8;
            if (index == 7) return 10;
            if (index == 8) return 12;
            break;
        case 3:
            if (index == 7) return 16;
            if (index == 8) return 17;
            if (index == 5) return 7;
            if (index == 6) return 11;
            break;
        default:
            break;
    }

    return index;
}
