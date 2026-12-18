#pragma once

/** KERF K-808 factory programs. circuit: 0 DIODE, 1 TAPE, 2 TUBE, 3 HARD. The A/B level of each program is printed by
    kerf_snapshot --presets (clippers are meant to get louder; these are starting points, not level-matched). */
namespace presets
{
struct Preset
{
    const char* name;
    float drive;
    int circuit;
    float knee;
    bool split;
    float freq, lowDrive;
    float ceiling, output;
    bool autoGain;
    float mix;
    bool delta = false;
};

inline constexpr Preset factory[] = {
    //  name                  drive circ knee  split  freq   low   ceil  out   auto   mix
    { "INIT",                  0.0f, 0, 50.0f, false, 100.0f, 0.0f, -0.3f, 0.0f, false, 100.0f },
    { "808 LOUD",              9.0f, 0, 35.0f, true,   90.0f, 4.0f, -0.3f, 0.0f, false, 100.0f },
    { "808 TUBE GROWL",       12.0f, 2, 70.0f, false, 100.0f, 0.0f, -1.0f, -2.0f, false, 100.0f },
    { "808 SPLIT CLEAN",       6.0f, 0, 40.0f, true,  110.0f, 2.0f, -0.3f, 0.0f, false, 100.0f },
    { "DRILL SLIDE CLIP",     10.0f, 3, 20.0f, true,   80.0f, 6.0f, -0.5f, 0.0f, false, 100.0f },
    { "KICK SNAP",             6.0f, 3, 10.0f, false, 100.0f, 0.0f, -0.3f, 0.0f, false, 100.0f },
    { "SNARE CRACK",           8.0f, 0, 25.0f, false, 100.0f, 0.0f, -0.3f, 0.0f, false, 100.0f },
    { "DRUM BUS +4",           4.0f, 0, 50.0f, true,  100.0f, 0.0f, -0.3f, 0.0f, false, 100.0f },
    { "HATS TAME",             0.0f, 1, 80.0f, false, 100.0f, 0.0f, -6.0f, 4.0f, false, 100.0f },
    { "MIX BUS 2 DB",          2.0f, 0, 60.0f, false, 100.0f, 0.0f, -0.3f, 0.0f, false, 100.0f },
    { "MASTER TRANSPARENT",    1.5f, 3, 40.0f, false, 100.0f, 0.0f, -0.3f, 0.0f, false, 100.0f },
    { "MASTER LOUD",           5.0f, 0, 45.0f, true,   90.0f, 0.0f, -0.3f, 0.0f, false, 100.0f },
    { "STREAMING SAFE",        0.0f, 3, 30.0f, false, 100.0f, 0.0f, -1.0f, 0.0f, false, 100.0f },
    { "TAPE CRUNCH",          10.0f, 1, 90.0f, false, 100.0f, 0.0f, -1.0f, -4.0f, false, 100.0f },
    { "PARALLEL SMASH",       18.0f, 2, 60.0f, false, 100.0f, 0.0f, -6.0f, 4.0f, false,  35.0f },
    { "DELTA CHECK",           6.0f, 0, 50.0f, false, 100.0f, 0.0f, -0.3f, 0.0f, false, 100.0f, true },
};
inline constexpr int count = (int) (sizeof (factory) / sizeof (factory[0]));
} // namespace presets
