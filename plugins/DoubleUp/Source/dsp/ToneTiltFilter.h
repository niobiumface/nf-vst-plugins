#pragma once

#include "Biquad.h"

namespace du
{
class ToneTiltFilter
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setTone (float t) noexcept;
    DU_INLINE float highpass (float x) noexcept { return hpf.process (x); }
    DU_INLINE void tilt (float& l, float& r) noexcept
    {
        tiltLpL += tiltCoef * (l - tiltLpL);
        tiltLpR += tiltCoef * (r - tiltLpR);
        l += tiltAmt * (l - tiltLpL);
        r += tiltAmt * (r - tiltLpR);
    }

private:
    float sr = 48000.0f;
    float lastT = 1000.0f;
    float tiltCoef = 0.2f;
    float tiltAmt = 0.0f;
    float tiltLpL = 0.0f;
    float tiltLpR = 0.0f;
    Biquad hpf;
    Biquad lowL, lowR, highL, highR;
};
} // namespace du
