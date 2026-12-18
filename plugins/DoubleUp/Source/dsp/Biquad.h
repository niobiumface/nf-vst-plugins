#pragma once

#include "FastMath.h"

namespace du
{
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;

    void reset() noexcept { z1 = z2 = 0.0f; }

    void set (float nb0, float nb1, float nb2, float na1, float na2) noexcept
    {
        b0 = nb0; b1 = nb1; b2 = nb2; a1 = na1; a2 = na2;
    }

    void copyCoeffsFrom (const Biquad& o) noexcept
    {
        b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2;
    }

    DU_INLINE float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

inline void setBypass (Biquad& b) noexcept { b.set (1.0f, 0.0f, 0.0f, 0.0f, 0.0f); }

inline void setHighpass (Biquad& b, float sr, float freq, float Q) noexcept
{
    const float w0 = 6.28318530718f * freq / sr;
    const float cosw = std::cos (w0);
    const float sinw = std::sin (w0);
    const float alpha = sinw / (2.0f * Q);
    const float inv = 1.0f / (1.0f + alpha);
    const float b0 = (1.0f + cosw) * 0.5f;
    b.set (b0 * inv, (-(1.0f + cosw)) * inv, b0 * inv,
           (-2.0f * cosw) * inv, (1.0f - alpha) * inv);
}

inline void setPeaking (Biquad& b, float sr, float freq, float Q, float gainDb) noexcept
{
    if (std::abs (gainDb) < 0.04f)
    {
        setBypass (b);
        return;
    }
    const float A = std::pow (10.0f, gainDb / 40.0f);
    const float w0 = 6.28318530718f * freq / sr;
    const float cosw = std::cos (w0);
    const float sinw = std::sin (w0);
    const float alpha = sinw / (2.0f * Q);
    const float inv = 1.0f / (1.0f + alpha / A);
    b.set ((1.0f + alpha * A) * inv, (-2.0f * cosw) * inv, (1.0f - alpha * A) * inv,
           (-2.0f * cosw) * inv, (1.0f - alpha / A) * inv);
}

inline void setHighShelf (Biquad& b, float sr, float freq, float gainDb) noexcept
{
    if (std::abs (gainDb) < 0.04f)
    {
        setBypass (b);
        return;
    }
    const float A = std::pow (10.0f, gainDb / 40.0f);
    const float w0 = 6.28318530718f * freq / sr;
    const float cosw = std::cos (w0);
    const float sinw = std::sin (w0);
    const float alpha = sinw * 0.5f * 1.41421356237f;
    const float two = 2.0f * std::sqrt (A) * alpha;
    const float inv = 1.0f / ((A + 1.0f) - (A - 1.0f) * cosw + two);
    b.set ((A * ((A + 1.0f) + (A - 1.0f) * cosw + two)) * inv,
           (-2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosw)) * inv,
           (A * ((A + 1.0f) + (A - 1.0f) * cosw - two)) * inv,
           (2.0f * ((A - 1.0f) - (A + 1.0f) * cosw)) * inv,
           ((A + 1.0f) - (A - 1.0f) * cosw - two) * inv);
}

inline void setLowShelf (Biquad& b, float sr, float freq, float gainDb) noexcept
{
    if (std::abs (gainDb) < 0.04f)
    {
        setBypass (b);
        return;
    }
    const float A = std::pow (10.0f, gainDb / 40.0f);
    const float w0 = 6.28318530718f * freq / sr;
    const float cosw = std::cos (w0);
    const float sinw = std::sin (w0);
    const float alpha = sinw * 0.5f * 1.41421356237f;
    const float two = 2.0f * std::sqrt (A) * alpha;
    const float inv = 1.0f / ((A + 1.0f) + (A - 1.0f) * cosw + two);
    b.set ((A * ((A + 1.0f) - (A - 1.0f) * cosw + two)) * inv,
           (2.0f * A * ((A - 1.0f) - (A + 1.0f) * cosw)) * inv,
           (A * ((A + 1.0f) - (A - 1.0f) * cosw - two)) * inv,
           (-2.0f * ((A - 1.0f) + (A + 1.0f) * cosw)) * inv,
           ((A + 1.0f) + (A - 1.0f) * cosw - two) * inv);
}

inline void setBandpass (Biquad& b, float sr, float freq, float Q) noexcept
{
    const float w0 = 6.28318530718f * freq / sr;
    const float cosw = std::cos (w0);
    const float sinw = std::sin (w0);
    const float alpha = sinw / (2.0f * Q);
    const float inv = 1.0f / (1.0f + alpha);
    b.set (alpha * inv, 0.0f, -alpha * inv, (-2.0f * cosw) * inv, (1.0f - alpha) * inv);
}

inline void setOnePoleAllpass (float& a, float sr, float freq) noexcept
{
    const float t = std::tan (3.14159265359f * freq / sr);
    a = (t - 1.0f) / (t + 1.0f);
}
} // namespace du
