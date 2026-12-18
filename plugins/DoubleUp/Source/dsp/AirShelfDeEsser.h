#pragma once

#include "Biquad.h"

namespace du
{
class AirShelfDeEsser
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setControls (float air01, float mode01) noexcept;
    DU_INLINE void process (float& l, float& r) noexcept
    {
        const float midIn = 0.5f * (l + r);
        detLp += detCoef * (midIn - detLp);
        const float det = midIn - detLp;
        const float a = std::abs (det);
        env += ((a > env) ? attack : release) * (a - env);
        float gr = 0.0f;
        constexpr float thresh = 0.09f;
        if (env > thresh)
        {
            const float over = (env - thresh) / thresh;
            gr = maxDepth * std::min (1.0f, over * 1.4f);
            if (! bandHot)
            {
                bandL.reset();
                bandR.reset();
            }
            bandHot = true;
        }
        else if (env < thresh * 0.5f)
        {
            bandHot = false;
        }
        if (bandHot)
        {
            const float cutL = bandL.process (l);
            const float cutR = bandR.process (r);
            l -= cutL * gr;
            r -= cutR * gr;
        }
        shelfLpL += shelfCoef * (l - shelfLpL);
        shelfLpR += shelfCoef * (r - shelfLpR);
        l += shelfAmt * (l - shelfLpL);
        r += shelfAmt * (r - shelfLpR);
    }

private:
    float sr = 48000.0f;
    float lastAir = -1.0f;
    float lastMode = -1.0f;
    float attack = 0.1f;
    float release = 0.01f;
    float maxDepth = 0.72f;
    float detCoef = 0.5f;
    float detLp = 0.0f;
    float shelfCoef = 0.3f;
    float shelfAmt = 0.0f;
    float shelfLpL = 0.0f;
    float shelfLpR = 0.0f;
    float env = 0.0f;
    bool bandHot = false;
    Biquad detM, bandL, bandR, shelfL, shelfR;
};
} // namespace du
