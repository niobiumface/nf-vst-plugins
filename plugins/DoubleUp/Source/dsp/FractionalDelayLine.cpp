#include "FractionalDelayLine.h"

#include <algorithm>
#include <cmath>

namespace du
{
void FractionalDelayLine::prepare (double sampleRate, float maxDelayMs)
{
    const int need = (int) std::ceil (sampleRate * (double) maxDelayMs * 0.001) + 16;
    int size = 1;
    while (size < need)
        size <<= 1;
    buf.assign ((size_t) size, 0.0f);
    mask = size - 1;
    write = 0;
}

void FractionalDelayLine::reset() noexcept
{
    std::fill (buf.begin(), buf.end(), 0.0f);
    write = 0;
}
} // namespace du
