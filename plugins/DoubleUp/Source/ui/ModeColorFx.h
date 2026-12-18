#pragma once

#include <cstdint>

namespace du
{
struct ModeColorFx
{
    static void buildLut (uint8_t lut[18], bool rnb, bool darkTone, bool highAir) noexcept;
};
} // namespace du
