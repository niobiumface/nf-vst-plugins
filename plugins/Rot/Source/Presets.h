#pragma once
#include <array>
#include "Params.h"

namespace presets
{
struct Preset
{
    const char* name;
    float bits, rate, jitter, drive, tone;
    int mode; // 0 linear, 1 mu-law
    float mix;
};

// Factory presets. Order is permanent once released (hosts store the index).
inline constexpr Preset factory[] = {
    //  name              bits   rate      jitter drive  tone      mode  mix
    { "INIT",             8.0f,  22050.0f,  0.0f,  0.0f, 20000.0f, 0,  100.0f },
    { "FRESH CORPSE",    12.0f,  26040.0f,  0.0f,  0.0f, 14000.0f, 0,  100.0f },
    { "ROTTING",          6.0f,   8000.0f, 10.0f,  3.0f,  9000.0f, 0,  100.0f },
    { "TELEPHONE GHOST",  8.0f,   8000.0f,  0.0f,  6.0f,  3400.0f, 1,  100.0f },
    { "GAME OVER",        4.0f,  16000.0f,  0.0f,  0.0f, 20000.0f, 0,  100.0f },
    { "DUST",            10.0f,  32000.0f, 30.0f,  0.0f, 12000.0f, 0,   50.0f },
    { "BONE DUST",        3.0f,   4000.0f, 40.0f,  6.0f,  6000.0f, 0,   60.0f },
    { "GRAVE NOISE",      2.0f,   2500.0f, 70.0f, 12.0f,  4000.0f, 0,  100.0f },
    { "ONE BIT SOUL",     1.0f,  48000.0f,  0.0f, 12.0f, 20000.0f, 0,  100.0f },
    { "PARALLEL ROT",     5.0f,   6000.0f, 20.0f,  6.0f, 10000.0f, 0,   35.0f },
    { "MU DECAY",         5.0f,  11025.0f,  0.0f,  0.0f, 16000.0f, 1,  100.0f },
};
inline constexpr int count = (int) (sizeof (factory) / sizeof (factory[0]));

/** Parameter id -> value pairs of a preset (choices as index). Output and bypass are left alone. */
inline std::array<std::pair<const char*, float>, 7> values (const Preset& p)
{
    return { { { params::bits, p.bits }, { params::rate, p.rate }, { params::jitter, p.jitter }, { params::drive, p.drive },
               { params::tone, p.tone }, { params::mode, (float) p.mode }, { params::mix, p.mix } } };
}
} // namespace presets
