#pragma once

#include "Biquad.h"

#include <immintrin.h>
#include <vector>

namespace du
{
class RapRnbVoicing
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setMode (float mode01) noexcept;
    DU_INLINE void process (float& l, float& r) noexcept
    {
        const float mid = 0.5f * (std::abs (l) + std::abs (r));
        env += ((mid > env) ? att : rel) * (mid - env);
        float gr = 1.0f;
        constexpr float thresh = 0.32f;
        if (env > thresh)
        {
            const float over = env / thresh;
            float y = _mm_cvtss_f32 (_mm_rsqrt_ss (_mm_set_ss (over)));
            y *= 1.5f - 0.5f * over * y * y;
            const float extra = 1.0f + (y - 1.0f) * 0.333333f;
            gr = y * extra;
        }
        l *= gr;
        r *= gr;
        presLpL += presCoef * (l - presLpL);
        presLpR += presCoef * (r - presLpR);
        l += presAmt * (l - presLpL);
        r += presAmt * (r - presLpR);

        if (diffMix <= 1.0e-4f)
            return;

        float dL = l;
        float dR = r;
        for (int i = 0; i < 4; ++i)
        {
            dL = apL[i].process (dL);
            dR = apR[i].process (dR);
        }
        l += (dL - l) * diffMix;
        r += (dR - r) * diffMix;
    }

private:
    struct AllpassDelay
    {
        void prepare (int samples, float feedback);
        void reset() noexcept;
        DU_INLINE float process (float x) noexcept
        {
            const float d = buf[(size_t) idx];
            const float y = -g * x + d;
            buf[(size_t) idx] = x + g * y;
            if (++idx >= len)
                idx = 0;
            return y;
        }
        std::vector<float> buf;
        int idx = 0;
        int len = 1;
        float g = 0.5f;
    };

    float sr = 48000.0f;
    float mode = 0.0f;
    float env = 0.0f;
    float att = 0.2f;
    float rel = 0.05f;
    float diffMix = 0.0f;
    float presCoef = 0.2f;
    float presAmt = 0.2f;
    float presLpL = 0.0f;
    float presLpR = 0.0f;
    Biquad presL, presR;
    AllpassDelay apL[4];
    AllpassDelay apR[4];
};
} // namespace du
