#include "Oscillator808.h"
#include "FastMath.h"

#include <cmath>

namespace tr
{
void Oscillator808::reset (double phaseValue) noexcept
{
    phase = phaseValue;
}

void Oscillator808::setPhase (double phaseValue) noexcept
{
    phase = phaseValue;
}

float Oscillator808::process (float frequencyHz, double sampleRate) noexcept
{
    const float s = fastSinUnit ((float) phase);
    const float y = s + 0.06f * (s * s - 0.5f);
    phase += (double) frequencyHz / sampleRate;
    if (phase >= 1.0)
        phase -= 1.0;
    return y;
}
} // namespace tr
