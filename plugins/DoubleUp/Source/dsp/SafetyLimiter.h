#pragma once

#include <cmath>

namespace du
{
class SafetyLimiter
{
public:
    static constexpr float ceiling = 0.9885530947f;

    inline float process (float x) const noexcept
    {
        if (x > ceiling) return ceiling;
        if (x < -ceiling) return -ceiling;
        if (x != x) return 0.0f;
        return x;
    }
};
} // namespace du
