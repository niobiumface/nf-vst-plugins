#include "HumanizeLfo.h"

#include <cmath>

namespace du
{
void HumanizeLfo::prepare (double sampleRate, float rateHz, uint32_t seed)
{
    inc = rateHz / (float) sampleRate;
    rng = seed == 0u ? 1u : seed;
    for (int i = 0; i < 1024; ++i)
        sine[(size_t) i] = std::sin (6.28318530718f * ((float) i / 1024.0f));
    reset();
}

void HumanizeLfo::reset() noexcept
{
    phase = (float) (rng & 1023u) / 1024.0f;
    walk = 0.0f;
}
} // namespace du
