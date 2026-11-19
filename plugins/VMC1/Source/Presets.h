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
};

inline constexpr Preset factory[] = {
    { "INIT",              5.0f, 4, 2,  0.0f, 1, 0.0f },
    { "MIX BUS GLUE",      4.6f, 11, 4, 6.0f, 1, 0.0f },
    { "MIX BUS 2 DB",      4.2f, 5, 3, 8.0f, 1, 0.0f },
    { "MASTER KISS",       3.8f, 10, 4, 8.0f, 1, 0.0f },
    { "STEM WARMTH 200",   4.6f, 11, 5, 7.0f, 0, 0.0f },
    { "VOCAL SILK",        6.0f, 10, 2, 3.0f, 1, 0.0f },
    { "VOCAL UPFRONT",     7.0f, 2, 1, 2.0f, 1, 0.0f },
    { "VOCAL RIDE",        6.0f, 5, 4, 5.0f, 1, 0.0f },
    { "BASS IRON",         6.5f, 3, 2, 3.0f, 0, 0.0f },
    { "KICK PUNCH",        6.0f, 7, 0, 1.0f, 1, 0.0f },
    { "SNARE CRACK",       7.0f, 8, 1, 0.0f, 1, 0.0f },
    { "DRUM BUS SMACK",    6.5f, 6, 1, 2.0f, 1, 0.0f },
    { "DRUM SMASH",        9.0f, 9, 0, -1.0f, 1, 0.0f },
    { "ROOM PUMP",         9.5f, 1, 1, -2.0f, 0, 0.0f },
    { "ACOUSTIC GUITAR",   5.5f, 3, 3, 6.0f, 1, 0.0f },
    { "PIANO EVEN",        5.0f, 10, 4, 6.0f, 1, 0.0f },
    { "BRASS LEVELLER",    6.0f, 1, 2, 4.0f, 1, 0.0f },
    { "STRINGS FLOAT",     4.8f, 11, 5, 6.0f, 1, 0.0f },
    { "PEAK CATCHER",      5.0f, 0, 0, 5.0f, 1, 0.0f },
    { "HOLD AND FREEZE",   7.0f, 4, 6, 6.0f, 1, 0.0f },
    { "VINTAGE THUMP",     7.5f, 0, 1, 1.0f, 0, 0.7f },
    { "BROADCAST LIMIT",   8.0f, 9, 3, 2.0f, 1, 0.0f },
};
inline constexpr int count = (int) (sizeof (factory) / sizeof (factory[0]));
} // namespace presets
