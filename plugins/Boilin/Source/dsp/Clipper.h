#pragma once

#include "FastMath.h"

#include <algorithm>
#include <cmath>

namespace boilin
{

class Clipper
{
public:
    void setCeilingDb (float ceilingDb) noexcept
    {
        ceiling = dbToGain (ceilingDb);
        knee = ceiling * dbToGain (-3.0f);
        if (knee > ceiling)
            knee = ceiling;
        range = std::max (ceiling - knee, 1.0e-12f);
    }

    void processBuffer (float* data, int n) const noexcept
    {
        const __m128 k = _mm_set1_ps (knee);
        const __m128 c = _mm_set1_ps (ceiling);
        const __m128 r = _mm_set1_ps (range);
        const __m128 inv = _mm_set1_ps (1.0f / range);
        const __m128 signMask = _mm_set1_ps (-0.0f);
        const __m128 one = _mm_set1_ps (1.0f);
        const __m128 two = _mm_set1_ps (2.0f);
        const __m128 three = _mm_set1_ps (3.0f);
        const __m128 negTwo = _mm_set1_ps (-2.0f);
        int i = 0;

        for (; i + 3 < n; i += 4)
        {
            const __m128 x = _mm_loadu_ps (data + i);
            const __m128 ax = _mm_andnot_ps (signMask, x);
            const __m128 sign = _mm_or_ps (_mm_and_ps (x, signMask), one);
            const __m128 t = _mm_mul_ps (_mm_sub_ps (ax, k), inv);
            const __m128 t2 = _mm_mul_ps (t, t);
            const __m128 t3 = _mm_mul_ps (t2, t);
            const __m128 h00 = _mm_add_ps (_mm_sub_ps (_mm_mul_ps (two, t3), _mm_mul_ps (three, t2)), one);
            const __m128 h10 = _mm_add_ps (_mm_sub_ps (t3, _mm_mul_ps (two, t2)), t);
            const __m128 h01 = _mm_add_ps (_mm_mul_ps (negTwo, t3), _mm_mul_ps (three, t2));
            __m128 y = _mm_add_ps (_mm_mul_ps (h00, k), _mm_add_ps (_mm_mul_ps (h10, r), _mm_mul_ps (h01, c)));
            y = _mm_min_ps (y, c);
            y = _mm_mul_ps (sign, y);
            const __m128 below = _mm_cmple_ps (ax, k);
            const __m128 above = _mm_cmpge_ps (ax, c);
            const __m128 hard = _mm_mul_ps (sign, c);
            y = _mm_or_ps (_mm_and_ps (above, hard), _mm_andnot_ps (above, y));
            y = _mm_or_ps (_mm_and_ps (below, x), _mm_andnot_ps (below, y));
            _mm_storeu_ps (data + i, y);
        }

        for (; i < n; ++i)
            data[i] = process (data[i]);
    }

    float process (float x) const noexcept
    {
        const float ax = std::abs (x);
        if (ax <= knee)
            return x;

        const float sign = std::copysign (1.0f, x);
        if (ax >= ceiling)
            return sign * ceiling;

        const float t = (ax - knee) / range;
        const float t2 = t * t;
        const float t3 = t2 * t;
        const float h00 = 2.0f * t3 - 3.0f * t2 + 1.0f;
        const float h10 = t3 - 2.0f * t2 + t;
        const float h01 = -2.0f * t3 + 3.0f * t2;
        const float y = h00 * knee + h10 * range + h01 * ceiling;
        return sign * std::min (y, ceiling);
    }

    float getCeiling() const noexcept { return ceiling; }

private:
    float ceiling = 1.0f;
    float knee = 0.7f;
    float range = 0.3f;
};

} // namespace boilin
