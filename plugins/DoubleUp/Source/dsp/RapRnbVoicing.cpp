#include "RapRnbVoicing.h"

namespace du
{
void RapRnbVoicing::AllpassDelay::prepare (int samples, float feedback)
{
    len = std::max (1, samples);
    buf.assign ((size_t) len, 0.0f);
    idx = 0;
    g = feedback;
}

void RapRnbVoicing::AllpassDelay::reset() noexcept
{
    std::fill (buf.begin(), buf.end(), 0.0f);
    idx = 0;
}

void RapRnbVoicing::prepare (double sampleRate)
{
    sr = (float) sampleRate;
    const float msL[4] = { 11.0f, 15.0f, 19.0f, 23.0f };
    const float msR[4] = { 13.0f, 17.0f, 21.0f, 22.0f };
    for (int i = 0; i < 4; ++i)
    {
        apL[i].prepare (std::max (1, (int) std::lround (sampleRate * (double) msL[i] * 0.001)), 0.45f);
        apR[i].prepare (std::max (1, (int) std::lround (sampleRate * (double) msR[i] * 0.001)), 0.45f);
    }
    mode = -1.0f;
    setMode (0.0f);
    reset();
}

void RapRnbVoicing::reset() noexcept
{
    env = 0.0f;
    presLpL = presLpR = 0.0f;
    presL.reset();
    presR.reset();
    for (int i = 0; i < 4; ++i)
    {
        apL[i].reset();
        apR[i].reset();
    }
}

void RapRnbVoicing::setMode (float mode01) noexcept
{
    mode01 = clampf (mode01, 0.0f, 1.0f);
    if (std::abs (mode01 - mode) < 0.002f)
        return;
    mode = mode01;
    const float attMs = lerpf (3.0f, 15.0f, mode);
    const float relMs = lerpf (45.0f, 90.0f, mode);
    att = 1.0f - std::exp (-1.0f / (0.001f * attMs * sr));
    rel = 1.0f - std::exp (-1.0f / (0.001f * relMs * sr));
    diffMix = 0.18f * mode;
    const float presHz = lerpf (1800.0f, 1200.0f, mode);
    presCoef = 1.0f - std::exp (-6.28318530718f * presHz / sr);
    presAmt = lerpf (0.26f, 0.16f, mode);
    Biquad peak;
    const float freq = lerpf (1800.0f, 1200.0f, mode);
    const float gain = lerpf (2.0f, 1.3f, mode);
    setPeaking (peak, sr, freq, 0.9f, gain);
    presL.copyCoeffsFrom (peak);
    presR.copyCoeffsFrom (peak);
}
} // namespace du
