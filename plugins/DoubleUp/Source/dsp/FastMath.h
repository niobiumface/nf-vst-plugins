#pragma once

#include <algorithm>
#include <cmath>

#if defined (_MSC_VER)
 #define DU_INLINE __forceinline
#else
 #define DU_INLINE inline
#endif

namespace du
{
inline float clampf (float x, float a, float b) noexcept
{
    return std::min (b, std::max (a, x));
}

inline float lerpf (float a, float b, float t) noexcept
{
    return a + (b - a) * t;
}

inline float smoothstep (float e0, float e1, float x) noexcept
{
    const float t = clampf ((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float dbToGain (float db) noexcept
{
    return std::pow (10.0f, db * 0.05f);
}

inline float centsToRatio (float cents) noexcept
{
    return std::exp2 (cents / 1200.0f);
}

inline int doubleToLevel (float doublePercent) noexcept
{
    const float limited = clampf (doublePercent, 0.0f, 100.0f);
    const int tenths = (int) std::lround (limited * 10.0f);
    const int level = (tenths + 50) / 100;
    return std::min (10, std::max (0, level));
}

struct ExactRamp
{
    float value = 0.0f;
    float target = 0.0f;
    float inc = 0.0f;
    int remaining = 0;
    int rampSamples = 1;

    void prepare (double sampleRate, float ms, float initial) noexcept
    {
        rampSamples = std::max (1, (int) std::lround (sampleRate * (double) ms * 0.001));
        value = target = initial;
        remaining = 0;
        inc = 0.0f;
    }

    void setTarget (float t) noexcept
    {
        if (t == target)
            return;
        target = t;
        remaining = rampSamples;
        inc = (target - value) / (float) remaining;
    }

    float next() noexcept
    {
        if (remaining <= 0)
            return value = target;
        value += inc;
        if (--remaining == 0)
            value = target;
        return value;
    }

    bool settled() const noexcept { return remaining <= 0; }
};

inline float flushTiny (float x) noexcept
{
    return (std::abs (x) < 1.0e-20f) ? 0.0f : x;
}
} // namespace du
