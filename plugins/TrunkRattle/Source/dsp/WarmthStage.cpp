#include "WarmthStage.h"
#include "FastMath.h"

#include <cmath>

namespace tr
{
float WarmthStage::Biquad::process (float x) noexcept
{
    const float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
}

void WarmthStage::prepare (double sampleRate) noexcept
{
    sr = sampleRate > 1.0 ? sampleRate : 48000.0;
    dcR = std::exp (-kTwoPi * 12.0f / (float) sr);
    cachedW = -1.0f;
    reset();
}

void WarmthStage::reset() noexcept
{
    peak.reset();
    x1 = 0.0f;
    y1 = 0.0f;
}

void WarmthStage::updatePeak (float warmthNorm) noexcept
{
    const float gainDb = lerp (0.0f, 4.5f, warmthNorm);
    const float A = std::pow (10.0f, gainDb / 40.0f);
    const float w0 = kTwoPi * 105.0f / (float) sr;
    const float cw = std::cos (w0);
    const float alpha = std::sin (w0) / (2.0f * 0.75f);
    const float b0 = 1.0f + alpha * A;
    const float b1 = -2.0f * cw;
    const float b2 = 1.0f - alpha * A;
    const float a0 = 1.0f + alpha / A;
    const float a1 = -2.0f * cw;
    const float a2 = 1.0f - alpha / A;
    peak.b0 = b0 / a0;
    peak.b1 = b1 / a0;
    peak.b2 = b2 / a0;
    peak.a1 = a1 / a0;
    peak.a2 = a2 / a0;
}

float WarmthStage::process (float x, float warmthNorm) noexcept
{
    const float w = std::clamp (warmthNorm, 0.0f, 1.0f);

    if (w <= 1.0e-6f)
    {
        reset();
        cachedW = 0.0f;
        return x;
    }

    if (std::fabs (w - cachedW) > 0.001f)
    {
        cachedW = w;
        updatePeak (w);
    }

    float y = peak.process (x);
    y = y + w * (0.28f * fastTanh (1.6f * y + 0.18f * y * y));
    const float dc = y - x1 + dcR * y1;
    x1 = y;
    y1 = dc;
    return y1;
}
} // namespace tr
