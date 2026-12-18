#include "ToneFilter.h"
#include "FastMath.h"

#include <cmath>

namespace tr
{
void ToneFilter::prepare (double sampleRate) noexcept
{
    sr = sampleRate > 1.0 ? sampleRate : 48000.0;
    cachedTone = -1.0f;
    reset();
}

void ToneFilter::reset() noexcept
{
    ic1eq = 0.0f;
    ic2eq = 0.0f;
}

float ToneFilter::process (float x, float toneNorm) noexcept
{
    const float t = std::clamp (toneNorm, 0.0f, 1.0f);

    if (std::fabs (t - cachedTone) > 0.001f)
    {
        cachedTone = t;
        const float fc = 180.0f * std::pow (12000.0f / 180.0f, std::pow (t, 0.9f));
        const float limited = std::clamp (fc, 20.0f, (float) sr * 0.45f);
        const float q = lerp (0.65f, 1.05f, t);
        g = std::tan (kPi * limited / (float) sr);
        k = 1.0f / q;
        invDenom = 1.0f / (1.0f + g * (g + k));
    }

    const float v1 = (ic1eq + g * (x - ic2eq)) * invDenom;
    const float v2 = ic2eq + g * v1;
    ic1eq = 2.0f * v1 - ic1eq;
    ic2eq = 2.0f * v2 - ic2eq;
    return v2;
}
} // namespace tr
