#pragma once

#include <juce_core/juce_core.h>

#include <cmath>

inline int heatToLevel (float heatPercent) noexcept
{
    const int tenths = (int) std::lround (juce::jlimit (0.0f, 100.0f, heatPercent) * 10.0f);
    return juce::jlimit (0, 10, (tenths + 50) / 100);
}
