#include "ToneTiltFilter.h"

namespace du
{
void ToneTiltFilter::prepare (double sampleRate)
{
    sr = (float) sampleRate;
    setHighpass (hpf, sr, 110.0f, 0.707f);
    lastT = 1000.0f;
    setTone (0.0f);
    reset();
}

void ToneTiltFilter::reset() noexcept
{
    hpf.reset();
    tiltLpL = tiltLpR = 0.0f;
    lowL.reset(); lowR.reset();
    highL.reset(); highR.reset();
}

void ToneTiltFilter::setTone (float t) noexcept
{
    t = clampf (t, -1.0f, 1.0f);
    if (std::abs (t - lastT) < 0.002f)
        return;
    lastT = t;
    tiltCoef = 1.0f - std::exp (-6.28318530718f * 2400.0f / sr);
    if (t < 0.0f)
        tiltAmt = -0.72f * (-t);
    else
        tiltAmt = 1.15f * t;
    Biquad low, high;
    setBypass (low);
    setBypass (high);
    lowL.copyCoeffsFrom (low);
    lowR.copyCoeffsFrom (low);
    highL.copyCoeffsFrom (high);
    highR.copyCoeffsFrom (high);
}
} // namespace du
