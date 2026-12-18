#pragma once

#include "FastMath.h"

#include <array>
#include <cstdint>

namespace du
{
class HumanizeLfo
{
public:
    void prepare (double sampleRate, float rateHz, uint32_t seed);
    void reset() noexcept;
    void setRateScale (float scale) noexcept { rateScale = scale; }

    DU_INLINE float next() noexcept
    {
        phase += inc * rateScale;
        if (phase >= 1.0f)
            phase -= 1.0f;
        const int i = (int) (phase * 1024.0f) & 1023;
        walk = walk * 0.9995f + noise() * 0.004f;
        if (walk > 1.0f) walk = 1.0f;
        if (walk < -1.0f) walk = -1.0f;
        return sine[(size_t) i] * 0.75f + walk * 0.25f;
    }

private:
    DU_INLINE float noise() noexcept
    {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return (float) (rng & 0xFFFFFFu) * (1.0f / 16777215.0f) * 2.0f - 1.0f;
    }
    float phase = 0.0f;
    float walk = 0.0f;
    float inc = 0.0f;
    float rateScale = 1.0f;
    uint32_t rng = 1u;
    std::array<float, 1024> sine {};
};
} // namespace du
