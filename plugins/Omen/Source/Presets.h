#pragma once
#include <array>
#include "Params.h"

namespace presets
{
struct Preset
{
    const char* name;
    int type, length, rate, gap;
    float pitch, range, curve, noise, reso, motion, grit, width, space, decay, lowcut, highcut, slam;
};

// Factory presets. Order is permanent once released (hosts store the index).
// type: 0 riser 1 downlifter 2 impact 3 reverse 4 siren 5 shepard | length: 0 1/4 .. 6 16 bars | rate: 0 1/1 .. 5 1/32
// gap: 0 off 1 1/16 2 1/8 3 1/4 4 1/2 | lowcut 20 = off, highcut 20000 = off
inline constexpr Preset factory[] = {
    //  name               type len rate gap  pitch   range  curve  noise  reso motion grit  width space decay lowcut highcut slam
    { "INIT RISER",          0,  4,  2,  0,    0.0f, 36.0f,   0.0f, 50.0f, 25.0f,  0.0f, 10.0f, 60.0f, 35.0f, 3.0f,  20.0f, 20000.0f, 60.0f },
    { "OPEN THE LID",        0,  5,  2,  0,   -5.0f, 48.0f,  40.0f, 65.0f, 45.0f, 35.0f, 15.0f, 80.0f, 45.0f, 4.0f,  60.0f, 20000.0f, 80.0f },
    { "WHITE NOISE ASCENT",  0,  4,  2,  0,    0.0f, 40.0f,  20.0f, 100.0f, 35.0f, 0.0f,  0.0f, 90.0f, 40.0f, 3.0f, 120.0f, 20000.0f, 50.0f },
    { "BUILD TO DROP",       0,  3,  3,  0,    0.0f, 30.0f,  55.0f, 40.0f, 30.0f, 80.0f, 25.0f, 70.0f, 25.0f, 2.5f,  20.0f, 20000.0f, 90.0f },
    { "FALLING ANGEL",       1,  3,  2,  0,    0.0f, 36.0f, -30.0f, 55.0f, 30.0f,  0.0f, 10.0f, 70.0f, 55.0f, 5.0f,  20.0f, 20000.0f, 50.0f },
    { "DESCENT",             1,  4,  2,  0,   -7.0f, 48.0f, -10.0f, 30.0f, 50.0f, 25.0f, 30.0f, 60.0f, 50.0f, 4.0f,  20.0f, 14000.0f, 70.0f },
    { "COFFIN SLAM",         2,  2,  3,  0,    0.0f, 36.0f,  20.0f, 45.0f, 20.0f,  0.0f, 35.0f, 60.0f, 45.0f, 3.5f,  20.0f, 20000.0f, 60.0f },
    { "THUNDER",             2,  3,  3,  0,   -3.0f, 24.0f, -40.0f, 85.0f, 10.0f,  0.0f, 20.0f, 90.0f, 75.0f, 8.0f,  20.0f, 12000.0f, 60.0f },
    { "SUB BOOM",            2,  2,  3,  0,   -5.0f, 30.0f,   0.0f, 10.0f,  0.0f,  0.0f, 45.0f, 30.0f, 20.0f, 2.0f,  20.0f,  9000.0f, 60.0f },
    { "GATED GRAVE",         2,  2,  4,  0,    0.0f, 36.0f,  30.0f, 60.0f, 30.0f, 90.0f, 25.0f, 70.0f, 60.0f, 4.0f,  20.0f, 20000.0f, 60.0f },
    { "REVERSE CYMBAL",      3,  3,  2,  0,    7.0f, 36.0f,  20.0f, 90.0f, 20.0f,  0.0f,  0.0f, 80.0f, 40.0f, 3.0f, 300.0f, 20000.0f, 40.0f },
    { "SUCKED INTO DARK",    3,  4,  3,  0,  -12.0f, 48.0f,  60.0f, 45.0f, 40.0f, 40.0f, 20.0f, 70.0f, 60.0f, 6.0f,  20.0f, 20000.0f, 85.0f },
    { "AIR RAID",            4,  5,  0,  0,    0.0f, 24.0f,  10.0f, 20.0f, 20.0f, 60.0f, 15.0f, 50.0f, 50.0f, 5.0f,  80.0f, 20000.0f,  0.0f },
    { "OMEN SIREN",          4,  4,  3,  0,    5.0f, 36.0f,  30.0f, 15.0f, 45.0f, 90.0f, 40.0f, 60.0f, 35.0f, 3.0f,  20.0f, 20000.0f, 50.0f },
    { "ENDLESS STAIRS",      5,  4,  2,  0,    0.0f, 36.0f,   0.0f, 25.0f, 20.0f,  0.0f,  5.0f, 70.0f, 45.0f, 4.0f,  40.0f, 20000.0f, 60.0f },
    { "PANIC ROOM",          5,  3,  3,  0,    5.0f, 48.0f,  45.0f, 40.0f, 35.0f, 60.0f, 25.0f, 80.0f, 35.0f, 3.0f,  60.0f, 20000.0f, 85.0f },
    { "SILENCE BEFORE",      0,  4,  3,  3,    0.0f, 40.0f,  35.0f, 55.0f, 35.0f, 50.0f, 20.0f, 80.0f, 30.0f, 2.5f,  20.0f, 20000.0f, 95.0f },
    { "TELEPHONE OMEN",      0,  3,  3,  2,    0.0f, 30.0f,  20.0f, 60.0f, 50.0f, 30.0f, 55.0f, 20.0f, 25.0f, 2.0f, 400.0f,  3500.0f, 70.0f },
};
inline constexpr int count = (int) (sizeof (factory) / sizeof (factory[0]));

/** Parameter id -> value pairs of a preset (choices as index). Cycle, output and bypass are left alone. */
inline std::array<std::pair<const char*, float>, 17> values (const Preset& p)
{
    return { { { params::type, (float) p.type }, { params::length, (float) p.length }, { params::rate, (float) p.rate },
               { params::gap, (float) p.gap }, { params::pitch, p.pitch }, { params::range, p.range }, { params::curve, p.curve },
               { params::noise, p.noise }, { params::reso, p.reso }, { params::motion, p.motion }, { params::grit, p.grit },
               { params::width, p.width }, { params::space, p.space }, { params::decay, p.decay }, { params::lowcut, p.lowcut },
               { params::highcut, p.highcut }, { params::slam, p.slam } } };
}
} // namespace presets
