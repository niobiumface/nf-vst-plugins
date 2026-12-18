#include "ModeColorFx.h"

namespace du
{
void ModeColorFx::buildLut (uint8_t lut[18], bool rnb, bool darkTone, bool highAir) noexcept
{
    for (int i = 0; i < 18; ++i)
        lut[i] = (uint8_t) i;

    auto remap = [&] (uint8_t from, uint8_t to)
    {
        for (int i = 0; i < 18; ++i)
            if (lut[i] == from)
                lut[i] = to;
    };

    if (rnb)
    {
        remap (15, 8);  // A3 -> S2
        remap (14, 7);  // A2 -> S1
        remap (13, 6);  // A1 -> S0
        remap (17, 10); // R1 -> W1
    }
    if (darkTone)
    {
        remap (11, 10); // W2 -> W1
        remap (15, 14); // A3 -> A2
    }
    if (highAir)
    {
        remap (10, 11); // W1 -> W2
        remap (7, 10);  // S1 -> W1
    }
}
} // namespace du
