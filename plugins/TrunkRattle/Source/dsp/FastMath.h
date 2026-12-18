#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <xmmintrin.h>

namespace tr
{
inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTwoPi = 6.28318530717958647692f;

inline float lerp (float a, float b, float t) noexcept
{
    return a + (b - a) * t;
}

inline float dbToGain (float db) noexcept
{
    return std::pow (10.0f, db * 0.05f);
}

inline float gainToDb (float gain) noexcept
{
    return 20.0f * std::log10 (std::max (gain, 1.0e-12f));
}

inline float smoothstep (float edge0, float edge1, float x) noexcept
{
    const float t = std::clamp ((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// 2^x for pitch. Exact at integer x, well inside 0.1 percent otherwise.
inline int fastFloor (float x) noexcept
{
    const int truncated = (int) x;
    return truncated - (int) (x < (float) truncated);
}

inline float fastExp2 (float x) noexcept
{
    x = std::clamp (x, -126.0f, 126.0f);
    const int xi = fastFloor (x);
    const float f = x - (float) xi;
    const float p = 1.0f + f * (0.6931471825f + f * (0.2402265072f + f * (0.05550410866f + f * (0.009618129107f + f * 0.001333355815f))));
    const int bits = (xi + 127) << 23;
    float scale = 0.0f;
    std::memcpy (&scale, &bits, sizeof (scale));
    return p * scale;
}

inline float fastLog2 (float x) noexcept
{
    x = std::max (x, 1.0e-20f);
    std::uint32_t bits = 0;
    std::memcpy (&bits, &x, sizeof (bits));
    const float exponent = (float) ((int) (bits >> 23) - 127);
    bits = (bits & 0x007fffffu) | 0x3f800000u;
    float mantissa = 0.0f;
    std::memcpy (&mantissa, &bits, sizeof (mantissa));
    const float f = mantissa - 1.0f;
    const float logMantissa = f * (1.4426950409f + f * (-0.7213475204f + f * (0.4808983469f + f * (-0.3606737602f + f * 0.2885390081f))));
    return exponent + logMantissa;
}

inline float fastGainToDb (float gain) noexcept
{
    return 6.020599913f * fastLog2 (gain);
}

inline float fastDbToGain (float db) noexcept
{
    return fastExp2 (db * 0.1660964047f);
}

inline float midiToHz (float note) noexcept
{
    return 440.0f * fastExp2 ((note - 69.0f) * (1.0f / 12.0f));
}

// Quadrant-folded Taylor sine. phase is already wrapped to [0, 1).
inline float fastSinUnit (float phase) noexcept
{
    const int quad = (int) (phase * 4.0f);
    const float frac = phase * 4.0f - (float) quad;
    float z = frac * 1.5707963267948966f;

    if ((quad & 1) != 0)
        z = 1.5707963267948966f - z;

    const float z2 = z * z;
    float s = z * (1.0f + z2 * (-0.1666666716f + z2 * (0.00833333377f + z2 * (-0.000198412701f + z2 * 2.75573188e-6f))));

    if (quad >= 2)
        s = -s;

    return s;
}

// Quadrant-folded Taylor sine. Exact zeros at integer and half-integer phase.
inline float fastSin01 (float phase) noexcept
{
    return fastSinUnit (phase - std::floor (phase));
}

inline float fastTanh (float x) noexcept
{
    x = std::clamp (x, -4.0f, 4.0f);
    const float x2 = x * x;
    const float numerator = x * (27.0f + x2);
    const float denominator = 27.0f + 9.0f * x2;
    const float estimate = _mm_cvtss_f32 (_mm_rcp_ss (_mm_set_ss (denominator)));
    const float inverse = estimate * (2.0f - denominator * estimate);
    return numerator * inverse;
}

inline float flushDenormal (float x) noexcept
{
    return (std::fabs (x) < 1.0e-15f) ? 0.0f : x;
}
} // namespace tr
