#pragma once
#include <array>
#include "Params.h"

namespace presets
{
struct Preset
{
    const char* name;
    int mode; // 0 chorus, 1 flange, 2 phase
    int voices;
    float rate, depth, feedback, spread, mix;
};

// Factory presets. Order is permanent once released (hosts store the index).
inline constexpr Preset factory[] = {
    //  name               mode voices rate   depth  fdbk   spread mix
    { "INIT",              0,   3,   0.60f,  50.0f,   0.0f,  60.0f,  50.0f },
    { "LANTERN GLOW",      0,   4,   0.35f,  40.0f,   0.0f,  80.0f,  40.0f },
    { "MOTH SWARM",        0,   6,   0.90f,  65.0f,  10.0f, 100.0f,  55.0f },
    { "WING BEAT",         0,   2,   5.50f,  25.0f,   0.0f,  50.0f,  50.0f },
    { "DUSTY WINGS",       0,   1,   0.25f,  80.0f,  20.0f,  30.0f, 100.0f },
    { "JET ASH",           1,   1,   0.15f,  80.0f,  70.0f,  40.0f,  50.0f },
    { "SINGED",            1,   3,   0.40f,  60.0f, -80.0f,  60.0f,  50.0f },
    { "INTO THE FLAME",    1,   2,   0.08f,  90.0f,  92.0f,  30.0f,  50.0f },
    { "DUSK PHASE",        2,   2,   0.30f,  70.0f,  30.0f,  50.0f,  50.0f },
    { "NIGHT CYCLE",       2,   4,   0.12f,  85.0f,  65.0f,  70.0f,  50.0f },
    { "CANDLE FLICKER",    2,   1,   3.00f,  40.0f,   0.0f,  30.0f,  50.0f },
    { "DEATHS HEAD",       2,   6,   0.05f, 100.0f, -85.0f, 100.0f,  50.0f },
};
inline constexpr int count = (int) (sizeof (factory) / sizeof (factory[0]));

/** Parameter id -> value pairs of a preset (choices as index). Output and bypass are left alone. */
inline std::array<std::pair<const char*, float>, 7> values (const Preset& p)
{
    return { { { params::mode, (float) p.mode }, { params::voices, (float) p.voices }, { params::rate, p.rate },
               { params::depth, p.depth }, { params::feedback, p.feedback }, { params::spread, p.spread }, { params::mix, p.mix } } };
}
} // namespace presets
