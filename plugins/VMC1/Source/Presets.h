#pragma once

/** VMC-1 factory programs. attack: 0..8 = positions 1..9, 9..11 = M1..M3; recovery: 0..5 = 1..6, 6 = HOLD;
    impedance: 0 = 200 ohm, 1 = 600 ohm. Output is set so the programs come out at about the input level (checked with vmc1_snapshot --presets). */
namespace presets
{
struct Preset
{
    const char* name;
    float input;
    int attack, recovery;
    float output;
    int impedance;
    float balance;
    float mix = 100.0f;        // parallel blend, %
    float sidechain = 25.0f;   // sidechain high-pass, Hz (25 = stock)
    int stereo = 0;            // 0 linked, 1 dual mono, 2 mid/side
};

inline constexpr Preset factory[] = {
    { "INIT",              5.0f, 4, 2,  0.0f, 1, 0.0f },
    { "MIX BUS GLUE",      4.6f, 11, 4, 5.0f, 1, 0.0f, 100.0f, 90.0f, 0 },
    { "MIX BUS 2 DB",      4.2f, 5, 3, 7.0f, 1, 0.0f, 100.0f, 90.0f, 0 },
    { "MASTER KISS",       3.8f, 10, 4, 7.0f, 1, 0.0f, 100.0f, 120.0f, 0 },
    { "STEM WARMTH 200",   4.6f, 11, 5, 6.0f, 0, 0.0f, 100.0f, 70.0f, 0 },
    { "VOCAL SILK",        6.0f, 10, 2, 2.0f, 1, 0.0f, 100.0f, 100.0f, 0 },
    { "VOCAL UPFRONT",     7.0f, 2, 1, 1.0f, 1, 0.0f, 100.0f, 130.0f, 0 },
    { "VOCAL RIDE",        6.0f, 5, 4, 4.0f, 1, 0.0f, 100.0f, 100.0f, 0 },
    { "BASS IRON",         6.5f, 3, 2, 3.0f, 0, 0.0f, 100.0f, 25.0f, 0 },
    { "KICK PUNCH",        6.0f, 7, 0, 1.0f, 1, 0.0f, 100.0f, 25.0f, 0 },
    { "SNARE CRACK",       7.0f, 8, 1, -2.0f, 1, 0.0f, 100.0f, 120.0f, 0 },
    { "DRUM BUS SMACK",    6.5f, 6, 1, 1.0f, 1, 0.0f, 75.0f, 80.0f, 0 },
    { "DRUM SMASH",        9.0f, 9, 0, -1.0f, 1, 0.0f, 45.0f, 60.0f, 0 },
    { "ROOM PUMP",         9.5f, 1, 1, -3.0f, 0, 0.0f, 100.0f, 150.0f, 0 },
    { "ACOUSTIC GUITAR",   5.5f, 3, 3, 5.0f, 1, 0.0f, 100.0f, 120.0f, 0 },
    { "PIANO EVEN",        5.0f, 10, 4, 6.0f, 1, 0.0f, 100.0f, 60.0f, 0 },
    { "BRASS LEVELLER",    6.0f, 1, 2, 4.0f, 1, 0.0f, 100.0f, 110.0f, 0 },
    { "STRINGS FLOAT",     4.8f, 11, 5, 6.0f, 1, 0.0f, 100.0f, 60.0f, 0 },
    { "PEAK CATCHER",      5.0f, 0, 0, 5.0f, 1, 0.0f, 100.0f, 40.0f, 0 },
    { "HOLD AND FREEZE",   7.0f, 4, 6, 6.0f, 1, 0.0f, 100.0f, 25.0f, 0 },
    { "VINTAGE THUMP",     7.5f, 0, 1, 1.0f, 0, 0.7f, 100.0f, 25.0f, 0 },
    { "MASTER M/S GLUE",   3.8f, 10, 4, 8.0f, 1, 0.0f, 100.0f, 120.0f, 2 },
    { "STEREO DUAL LEVEL", 5.0f, 5, 3, 5.0f, 1, 0.0f, 100.0f, 90.0f, 1 },
    { "PARALLEL DRUMS",    9.5f, 2, 1, 0.0f, 1, 0.0f, 35.0f, 60.0f, 0 },
    { "BROADCAST LIMIT",   8.0f, 9, 3, 2.0f, 1, 0.0f, 100.0f, 80.0f, 0 },
};
inline constexpr int count = (int) (sizeof (factory) / sizeof (factory[0]));
} // namespace presets
