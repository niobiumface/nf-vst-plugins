#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <xmmintrin.h>

namespace boilin
{

inline float fastTanh (float x) noexcept
{
    x = std::clamp (x, -3.0f, 3.0f);
    const float x2 = x * x;
    const float num = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
    const float den = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
    return num / den;
}

inline __m128 fastTanh4 (__m128 x) noexcept
{
    x = _mm_min_ps (_mm_max_ps (x, _mm_set1_ps (-3.0f)), _mm_set1_ps (3.0f));
    const __m128 x2 = _mm_mul_ps (x, x);
    __m128 num = _mm_add_ps (_mm_set1_ps (378.0f), x2);
    num = _mm_add_ps (_mm_set1_ps (17325.0f), _mm_mul_ps (x2, num));
    num = _mm_add_ps (_mm_set1_ps (135135.0f), _mm_mul_ps (x2, num));
    num = _mm_mul_ps (x, num);
    __m128 den = _mm_add_ps (_mm_set1_ps (3150.0f), _mm_mul_ps (x2, _mm_set1_ps (28.0f)));
    den = _mm_add_ps (_mm_set1_ps (62370.0f), _mm_mul_ps (x2, den));
    den = _mm_add_ps (_mm_set1_ps (135135.0f), _mm_mul_ps (x2, den));
    return _mm_div_ps (num, den);
}

inline float fastSqrt (float x) noexcept
{
    if (! (x > 1.0e-20f))
        return 0.0f;

    const __m128 v = _mm_set_ss (x);
    return _mm_cvtss_f32 (_mm_mul_ss (v, _mm_rsqrt_ss (v)));
}

inline float fastLog2 (float x) noexcept
{
    if (! (x > 1.0e-20f))
        x = 1.0e-20f;

    union
    {
        float f;
        uint32_t i;
    } u;

    u.f = x;
    return (float) u.i * (1.0f / 8388608.0f) - 126.94269504f;
}

inline float fastExp2 (float x) noexcept
{
    if (x < -80.0f)
        return 0.0f;
    if (x > 80.0f)
        return 1.0e20f;

    union
    {
        float f;
        int32_t i;
    } u;

    u.i = (int32_t) ((x + 126.94269504f) * 8388608.0f);
    return u.f;
}

inline float dbToGain (float db) noexcept
{
    if (db == 0.0f)
        return 1.0f;
    return std::pow (10.0f, db * 0.05f);
}

inline float dbToGainFast (float db) noexcept
{
    if (db == 0.0f)
        return 1.0f;
    return fastExp2 (db * 0.16609640474436813f);
}

inline float heatCurve (float h01) noexcept
{
    if (h01 <= 0.0f)
        return 0.0f;
    if (h01 >= 1.0f)
        return 1.0f;
    return std::exp (1.6f * std::log (h01));
}

} // namespace boilin
