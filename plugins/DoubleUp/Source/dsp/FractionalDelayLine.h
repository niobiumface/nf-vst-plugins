#pragma once

#include "FastMath.h"

#include <vector>

namespace du
{
class FractionalDelayLine
{
public:
    void prepare (double sampleRate, float maxDelayMs);
    void reset() noexcept;

    DU_INLINE void push (float x) noexcept
    {
        buf[(size_t) write] = x;
        write = (write + 1) & mask;
    }

    DU_INLINE float read (float delaySamples) const noexcept
    {
        const float maxD = (float) (mask - 4);
        if (delaySamples < 2.0f)
            delaySamples = 2.0f;
        else if (delaySamples > maxD)
            delaySamples = maxD;

        const int di = (int) delaySamples;
        const float f = delaySamples - (float) di;
        const int i = (write - di) & mask;
        const float* s = buf.data();
        const float ym1 = s[(size_t) ((i - 1) & mask)];
        const float y0 = s[(size_t) i];
        const float y1 = s[(size_t) ((i + 1) & mask)];
        const float y2 = s[(size_t) ((i + 2) & mask)];
        const float c0 = y0;
        const float c1 = 0.5f * (y1 - ym1);
        const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * f + c2) * f + c1) * f + c0;
    }

    DU_INLINE float readLinearFast (float delaySamples) const noexcept
    {
        const int di = (int) delaySamples;
        const float f = delaySamples - (float) di;
        const int i = (write - di) & mask;
        const float* s = buf.data();
        const float y0 = s[(size_t) i];
        const float y1 = s[(size_t) ((i + 1) & mask)];
        return y0 + (y1 - y0) * f;
    }

    DU_INLINE float readLinear (float delaySamples) const noexcept
    {
        const float maxD = (float) (mask - 2);
        if (delaySamples < 1.0f)
            delaySamples = 1.0f;
        else if (delaySamples > maxD)
            delaySamples = maxD;

        const int di = (int) delaySamples;
        const float f = delaySamples - (float) di;
        const int i = (write - di) & mask;
        const float* s = buf.data();
        const float y0 = s[(size_t) i];
        const float y1 = s[(size_t) ((i + 1) & mask)];
        return y0 + (y1 - y0) * f;
    }

    int write = 0;
    int mask = 0;

private:
    std::vector<float> buf;
};
} // namespace du
