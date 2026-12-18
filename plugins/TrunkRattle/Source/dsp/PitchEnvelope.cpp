#include "PitchEnvelope.h"
#include "FastMath.h"

#include <cmath>

namespace tr
{
void PitchEnvelope::prepare (double sampleRate) noexcept
{
    sr = sampleRate > 1.0 ? sampleRate : 48000.0;
    clickCoeff = std::exp (-1.0f / (0.0008f * (float) sr));
    cachedPunch = -1.0f;
    reset();
}

void PitchEnvelope::reset() noexcept
{
    env = 0.0f;
    clickEnv = 0.0f;
    clickPhase = 0.0f;
    clickAge = 100000;
}

void PitchEnvelope::trigger() noexcept
{
    env = 1.0f;
    clickEnv = 1.0f;
    clickPhase = 0.0f;
    clickAge = 0;
}

float PitchEnvelope::processSemi (float punchNorm) noexcept
{
    const float p = std::clamp (punchNorm, 0.0f, 1.0f);

    if (std::fabs (p - cachedPunch) > 0.0005f)
    {
        cachedPunch = p;
        const float tau = lerp (0.012f, 0.042f, p);
        pitchCoeff = std::exp (-1.0f / (tau * (float) sr));
    }

    const float semiDrop = (p <= 0.0f) ? 0.0f : lerp (2.0f, 36.0f, p * p);
    const float semi = semiDrop * env;
    env = flushDenormal (env * pitchCoeff);
    return semi;
}

float PitchEnvelope::processClick (float punchNorm) noexcept
{
    const float p = std::clamp (punchNorm, 0.0f, 1.0f);
    const int limit = (int) std::lround (0.0025 * sr);

    if (p <= 0.0f || clickAge >= limit || clickEnv <= 1.0e-5f)
    {
        clickEnv = 0.0f;
        return 0.0f;
    }

    const float y = 0.35f * p * clickEnv * fastSin01 (clickPhase);
    clickPhase += 900.0f / (float) sr;
    if (clickPhase >= 1.0f)
        clickPhase -= 1.0f;

    clickEnv = flushDenormal (clickEnv * clickCoeff);
    ++clickAge;
    return y;
}
} // namespace tr
