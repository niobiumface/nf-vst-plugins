#include "AmpEnvelope.h"
#include "FastMath.h"

#include <cmath>

namespace tr
{
void AmpEnvelope::prepare (double sampleRate) noexcept
{
    sr = sampleRate > 1.0 ? sampleRate : 48000.0;
    attackSamples = std::max (1, (int) std::lround (0.0015 * sr));
    releaseCoeff = std::exp (-1.0f / (0.018f * (float) sr));
    cachedDecay = -1.0f;
    reset();
}

void AmpEnvelope::reset() noexcept
{
    stage = Stage::idle;
    env = 0.0f;
    attackPos = 0;
}

void AmpEnvelope::triggerHard() noexcept
{
    stage = Stage::attack;
    attackPos = 0;
    env = 0.0f;
}

void AmpEnvelope::triggerLegato() noexcept
{
    if (env < 0.25f)
        env = std::max (env, 0.35f);

    if (stage == Stage::idle || stage == Stage::release)
        stage = Stage::decay;
}

void AmpEnvelope::startRelease() noexcept
{
    if (stage == Stage::idle)
        return;

    stage = Stage::release;
}

float AmpEnvelope::process (float decayNorm) noexcept
{
    if (stage == Stage::idle)
        return 0.0f;

    if (stage == Stage::attack)
    {
        ++attackPos;
        const float lin = std::clamp ((float) attackPos / (float) attackSamples, 0.0f, 1.0f);
        env = 1.0f - (1.0f - lin) * (1.0f - lin);

        if (attackPos >= attackSamples)
        {
            env = 1.0f;
            stage = Stage::decay;
        }

        return env;
    }

    if (stage == Stage::release)
    {
        env = flushDenormal (env * releaseCoeff);

        if (env < 1.0e-5f)
        {
            env = 0.0f;
            stage = Stage::idle;
        }

        return env;
    }

    const float d = std::clamp (decayNorm, 0.0f, 1.0f);

    if (std::fabs (d - cachedDecay) > 0.0005f)
    {
        cachedDecay = d;
        const float decayMs = 80.0f * std::pow (50.0f, d);
        decayCoeff = std::exp (-4.605f / (0.001f * decayMs * (float) sr));
    }

    env = flushDenormal (env * decayCoeff);

    if (env < 1.0e-5f)
    {
        env = 0.0f;
        stage = Stage::idle;
    }

    return env;
}
} // namespace tr
