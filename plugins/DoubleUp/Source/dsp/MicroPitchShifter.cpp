#include "MicroPitchShifter.h"

#include <algorithm>

namespace du
{
void MicroPitchShifter::prepare (double sampleRate, float windowMs)
{
    window = std::max (32.0f, (float) sampleRate * windowMs * 0.001f);
    invWindow = 1.0f / window;
    fadeLen = 64;
    invFade = 1.0f / (float) fadeLen;
    reset();
}

void MicroPitchShifter::reset() noexcept
{
    phase = 0.0f;
    off = 0.0f;
    offOld = 0.0f;
    fade = 0;
}
} // namespace du
