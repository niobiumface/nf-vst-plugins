#include "GlideProcessor.h"
#include "FastMath.h"

#include <cmath>

namespace tr
{
void GlideProcessor::prepare (double sampleRate) noexcept
{
    sr = sampleRate > 1.0 ? sampleRate : 48000.0;
    cachedGlide = -1.0f;
}

void GlideProcessor::reset (float note) noexcept
{
    current = note;
    target = note;
}

void GlideProcessor::snap (float note) noexcept
{
    current = note;
    target = note;
}

void GlideProcessor::setTarget (float note) noexcept
{
    target = note;
}

float GlideProcessor::process (float glideNorm) noexcept
{
    const float g = std::clamp (glideNorm, 0.0f, 1.0f);

    if (std::fabs (g - cachedGlide) > 0.0005f)
    {
        cachedGlide = g;
        const float glideMs = (g <= 0.0f) ? 1.0f : (500.0f * std::pow (g, 1.6f));
        coeff = 1.0f - std::exp (-1.0f / (0.001f * glideMs * (float) sr));
    }

    current += (target - current) * coeff;

    if (std::fabs (target - current) < 1.0e-4f)
        current = target;

    return current;
}
} // namespace tr
