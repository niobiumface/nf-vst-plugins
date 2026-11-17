#pragma once
#include <array>
#include "Params.h"

namespace presets
{
/** A preset = the parameter defaults plus a drawbar registration ("888000000", 16' first) and these overrides
    (choices as index). Output and bypass are left alone. */
struct Override
{
    const char* first = nullptr;
    float second = 0.0f;
    constexpr Override() = default;
    constexpr Override (const char* id, double v) : first (id), second ((float) v) {}
};

struct Preset
{
    const char* name;
    const char* bars; // 9 digits 0..8
    std::array<Override, 20> set;
};

using namespace params;

// Factory presets. Order is permanent once released (hosts store the index).
// voicing: 0 cathedral 1 wheel 2 regal   temper: 0 equal 1 werckmeister 2 meantone 3 pythagorean   perc: 0 off 1 2nd 2 3rd
// rotor: 0 stop 1 slow 2 fast   pedalfeet: 0 16' 1 32'   pedalmode: 0 follow 1 split
inline const Preset factory[] = {
    { "INIT", "008604000", {} },
    { "BONE CHAPEL", "006800000", { { { chiff, 45 }, { wind, 30 }, { nave, 45 }, { rotormix, 0 }, { pedal, 35 } } } },
    { "FULL ORGANUM", "868868468", { { { chiff, 40 }, { spread, 80 }, { wind, 30 }, { nave, 50 }, { rotormix, 0 }, { pedal, 70 }, { pedalfeet, 1 } } } },
    { "REQUIEM", "808604002", { { { temper, 1 }, { chiff, 30 }, { wind, 40 }, { nave, 75 }, { swell, 70 }, { rotormix, 0 },
                                  { pedal, 75 }, { pedalfeet, 1 } } } },
    { "VOX CELESTE", "008400000", { { { celeste, 55 }, { spread, 90 }, { trem, 25 }, { tremrate, 5.2 }, { chiff, 20 }, { nave, 60 }, { swell, 75 },
                                      { rotormix, 0 } } } },
    { "FUNERAL TREMULANT", "408600000", { { { trem, 65 }, { tremrate, 6.2 }, { celeste, 25 }, { wind, 45 }, { nave, 65 }, { swell, 60 },
                                            { rotormix, 0 }, { pedal, 40 } } } },
    { "TOCCATA OF BONES", "808848048", { { { chiff, 65 }, { wind, 25 }, { nave, 55 }, { rotormix, 0 }, { pedal, 85 }, { pedalfeet, 1 } } } },
    { "REGAL OF TEETH", "008604000", { { { voicing, 2 }, { chiff, 55 }, { wind, 20 }, { nave, 30 }, { rotormix, 0 }, { tone, 15 } } } },
    { "MEANTONE MASS", "008806040", { { { temper, 2 }, { chiff, 40 }, { wind, 35 }, { nave, 60 }, { rotormix, 0 }, { pedal, 50 } } } },
    { "WHEEZING BELLOWS", "006604000", { { { wind, 95 }, { chiff, 80 }, { trem, 20 }, { tremrate, 3.4 }, { nave, 40 }, { rotormix, 0 },
                                           { temper, 3 }, { tune, -18 } } } },
    { "GOSPEL WHEEL", "888000000", { { { voicing, 1 }, { vibrato, 6 }, { perc, 2 }, { perclevel, 70 }, { percdecay, 0.35 }, { chiff, 40 }, { rotor, 1 },
                                       { rotormix, 85 }, { drive, 18 }, { nave, 15 } } } },
    { "SMOKE WHEEL", "888800000", { { { voicing, 1 }, { vibrato, 6 }, { rotor, 2 }, { rotormix, 90 }, { drive, 38 }, { chiff, 45 }, { nave, 12 },
                                      { tone, 10 } } } },
    { "CRYPT JAZZ", "838000000", { { { voicing, 1 }, { vibrato, 5 }, { perc, 1 }, { perclevel, 75 }, { percdecay, 0.25 }, { chiff, 50 }, { rotor, 1 },
                                     { rotormix, 75 }, { drive, 10 }, { nave, 18 }, { pedal, 45 }, { pedalmode, 1 }, { split, 48 } } } },
    { "DISTORTED SERMON", "888888888", { { { voicing, 1 }, { rotor, 2 }, { rotormix, 95 }, { drive, 80 }, { tone, 35 }, { chiff, 60 },
                                           { nave, 20 }, { swell, 85 } } } },
    { "BLACK MASS", "880800000", { { { voicing, 2 }, { drive, 45 }, { tone, -25 }, { rotor, 1 }, { rotormix, 60 }, { nave, 55 },
                                     { pedal, 80 }, { pedalfeet, 1 }, { temper, 2 } } } },
    { "PEDAL ABYSS", "004000000", { { { pedal, 100 }, { pedalfeet, 1 }, { pedalmode, 1 }, { split, 55 }, { nave, 70 }, { wind, 40 },
                                      { rotormix, 0 }, { swell, 80 } } } },
    { "SLOW CHURCH SPIN", "008808000", { { { chiff, 35 }, { rotor, 1 }, { rotormix, 70 }, { inertia, 80 }, { nave, 50 }, { pedal, 45 } } } },
    { "OSSUARY FLUTES", "080800300", { { { chiff, 70 }, { wind, 50 }, { spread, 100 }, { nave, 55 }, { rotormix, 0 }, { celeste, 15 },
                                         { swell, 80 } } } },
    { "PERCUSSIVE BONES", "800000008", { { { voicing, 1 }, { perc, 1 }, { perclevel, 90 }, { percdecay, 0.18 }, { chiff, 75 }, { wind, 40 },
                                           { rotor, 0 }, { rotormix, 60 }, { drive, 25 }, { nave, 10 } } } },
    { "SCANNER HYMN", "006806000", { { { voicing, 1 }, { vibrato, 3 }, { chiff, 20 }, { rotormix, 0 }, { nave, 45 }, { swell, 70 },
                                       { pedal, 50 } } } },
    { "LAST RITES", "768000304", { { { voicing, 2 }, { temper, 1 }, { trem, 35 }, { tremrate, 4.2 }, { wind, 60 }, { drive, 25 }, { tone, -40 },
                                     { nave, 65 }, { rotormix, 0 }, { spread, 100 }, { pedal, 65 }, { pedalfeet, 1 } } } },
};
inline constexpr int count = (int) (sizeof (factory) / sizeof (factory[0]));
} // namespace presets
