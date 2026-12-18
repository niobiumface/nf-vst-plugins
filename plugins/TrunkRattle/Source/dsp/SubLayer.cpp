#include "SubLayer.h"
#include "FastMath.h"

#include <cmath>

namespace tr
{
float SubLayer::Biquad::process (float x) noexcept
{
    const float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
}

void SubLayer::prepare (double sampleRate) noexcept
{
    const float sr = (float) (sampleRate > 1.0 ? sampleRate : 48000.0);
    const float gainDb = 3.5f;
    const float A = std::pow (10.0f, gainDb / 40.0f);
    const float w0 = kTwoPi * 75.0f / sr;
    const float cw = std::cos (w0);
    const float sw = std::sin (w0);
    const float alpha = sw / (2.0f * 0.707f);
    const float sqrtA = std::sqrt (A);
    const float twoSqrtAAlpha = 2.0f * sqrtA * alpha;

    const float b0 = A * ((A + 1.0f) - (A - 1.0f) * cw + twoSqrtAAlpha);
    const float b1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * cw);
    const float b2 = A * ((A + 1.0f) - (A - 1.0f) * cw - twoSqrtAAlpha);
    const float a0 = (A + 1.0f) + (A - 1.0f) * cw + twoSqrtAAlpha;
    const float a1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * cw);
    const float a2 = (A + 1.0f) + (A - 1.0f) * cw - twoSqrtAAlpha;

    shelf.b0 = b0 / a0;
    shelf.b1 = b1 / a0;
    shelf.b2 = b2 / a0;
    shelf.a1 = a1 / a0;
    shelf.a2 = a2 / a0;
    reset();
}

void SubLayer::reset() noexcept
{
    shelf.reset();
}

float SubLayer::process (float main, float subOsc, float subMix) noexcept
{
    const float mix = std::clamp (subMix, 0.0f, 1.0f);

    if (mix <= 1.0e-5f)
    {
        shelf.reset();
        return main;
    }

    const float wet = shelf.process (0.82f * main + 0.42f * subOsc);

    if (mix >= 0.99999f)
        return wet;

    return lerp (main, wet, mix);
}
} // namespace tr
