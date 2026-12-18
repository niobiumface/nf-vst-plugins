#include "PunchCompressor.h"
#include "FastMath.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace tr
{
void PunchCompressor::prepare (double sampleRate) noexcept
{
    sr = sampleRate > 1.0 ? sampleRate : 48000.0;
    attackCoeff = 1.0f - std::exp (-1.0f / (0.012f * (float) sr));
    releaseCoeff = 1.0f - std::exp (-1.0f / (0.090f * (float) sr));
    cachedC = -1.0f;

    for (int i = 0; i < 256; ++i)
    {
        const float mantissa = 1.0f + ((float) i + 0.5f) / 256.0f;
        logMantissa[i] = std::log2 (mantissa);
    }

    reset();
}

void PunchCompressor::reset() noexcept
{
    env = 0.0f;
}

float PunchCompressor::process (float x, float compressNorm) noexcept
{
    const float c = std::clamp (compressNorm, 0.0f, 1.0f);

    if (c <= 1.0e-6f)
    {
        env = 0.0f;
        cachedC = 0.0f;
        return x;
    }

    if (std::fabs (c - cachedC) > 0.001f)
    {
        cachedC = c;
        threshDb = lerp (0.0f, -18.0f, c);
        ratio = lerp (1.0f, 4.0f, c);
        reductionSlope = (1.0f / ratio) - 1.0f;
        threshLin = dbToGain (threshDb);
        invThresh = 1.0f / std::max (threshLin, 1.0e-6f);
        makeup = dbToGain (lerp (0.0f, 5.5f, c));
    }

    const float ax = std::fabs (x);
    const float coeff = (ax > env) ? attackCoeff : releaseCoeff;
    env = env + coeff * (ax - env);

    const float norm = env * invThresh;
    if (norm <= 1.0f)
        return x * makeup;

    const float amount = -reductionSlope;
    const float denominator = 1.0f + (norm - 1.0f) * amount * 1.8f;
    const float estimate = _mm_cvtss_f32 (_mm_rcp_ss (_mm_set_ss (denominator)));
    const float gain = estimate * (2.0f - denominator * estimate);
    return x * gain * makeup;
}

float PunchCompressor::fastLog2Table (float x) const noexcept
{
    x = std::max (x, 1.0e-8f);
    std::uint32_t bits = 0;
    std::memcpy (&bits, &x, sizeof (bits));
    const int exponent = (int) (bits >> 23) - 127;
    return (float) exponent + logMantissa[(bits >> 15) & 255u];
}
} // namespace tr
