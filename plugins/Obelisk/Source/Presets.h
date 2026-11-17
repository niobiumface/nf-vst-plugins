#pragma once
#include <array>
#include "Params.h"

namespace presets
{
/** A preset = the parameter defaults plus these overrides (choices as index). Output and bypass are left alone. */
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
    std::array<Override, 24> set;
};

using namespace params;

// Factory presets. Order is permanent once released (hosts store the index).
// chord: 0 unison 1 octaves 2 fifth 3 power 4 minor 5 major 6 sus2 7 sus4 8 min7 9 maj7 10 min9 11 add9 12 dim 13 phrygian 14 cluster 15 open fifths
// ftype: 0 LP12 1 LP24 2 BP 3 HP 4 NOTCH   mshape: 0 sin 1 tri 2 saw 3 sqr 4 s+h 5 chaos   msync: 0 free 3 1 bar 5 1/4 6 1/8   mode: 0 drone 1 play 2 latch
inline const Preset factory[] = {
    { "INIT", {} },
    { "MONOLITH", { { { root, 33 }, { core, 75 }, { sub, 65 }, { fifth, 40 }, { swarm, 25 }, { wind, 15 }, { depth, 55 }, { unrest, 20 },
                      { space, 45 }, { surge, 30 } } } },
    { "STILL STONE", { { { core, 75 }, { sub, 55 }, { fifth, 30 }, { swarm, 20 }, { wind, 10 }, { depth, 30 }, { unrest, 0 }, { surge, 0 },
                         { space, 30 }, { orbit, 0 } } } },
    { "RUNE CHOIR", { { { root, 43 }, { chord, 4 }, { core, 30 }, { sub, 25 }, { fifth, 35 }, { swarm, 60 }, { choir, 80 }, { shimmer, 30 },
                        { depth, 35 }, { unrest, 35 }, { space, 60 }, { width, 80 } } } },
    { "DESERT WIND", { { { root, 38 }, { core, 50 }, { sub, 40 }, { fifth, 25 }, { swarm, 35 }, { wind, 100 }, { depth, 45 }, { unrest, 55 },
                         { ftype, 2 }, { cutoff, 1400 }, { reso, 30 }, { mcut, 60 }, { mshape, 5 }, { mrate, 0.07f } } } },
    { "BLACK SUN", { { { root, 35 }, { core, 65 }, { sub, 85 }, { fifth, 30 }, { swarm, 15 }, { wind, 20 }, { depth, 90 }, { unrest, 25 },
                       { ftype, 1 }, { cutoff, 600 }, { reso, 30 }, { drive, 25 }, { space, 50 } } } },
    { "DEEP TIME", { { { root, 33 }, { chord, 15 }, { core, 55 }, { sub, 70 }, { fifth, 50 }, { swarm, 40 }, { wind, 30 }, { bells, 25 },
                       { depth, 100 }, { unrest, 10 }, { space, 70 }, { surge, 40 } } } },
    { "RESTLESS DEAD", { { { root, 37 }, { core, 70 }, { sub, 50 }, { fifth, 45 }, { swarm, 55 }, { wind, 50 }, { choir, 30 }, { depth, 40 },
                           { unrest, 95 }, { surge, 70 }, { mshape, 4 }, { mrate, 0.4f }, { mcut, 50 }, { mpan, 40 }, { orbit, 70 } } } },
    { "PILGRIMS", { { { root, 40 }, { chord, 7 }, { core, 65 }, { fifth, 50 }, { choir, 55 }, { swarm, 40 }, { bells, 35 }, { depth, 50 },
                      { unrest, 40 }, { space, 55 } } } },
    { "STORM ON THE PLAIN", { { { root, 34 }, { core, 50 }, { sub, 60 }, { fifth, 30 }, { swarm, 35 }, { wind, 100 }, { depth, 60 }, { unrest, 80 },
                                { surge, 80 }, { mlevel, 30 }, { mshape, 5 }, { mrate, 0.3f }, { orbit, 60 } } } },
    { "CATHEDRAL BELLS", { { { root, 38 }, { chord, 11 }, { core, 30 }, { sub, 30 }, { fifth, 20 }, { swarm, 20 }, { bells, 85 }, { shimmer, 45 },
                             { space, 80 }, { depth, 60 }, { surge, 50 }, { unrest, 25 } } } },
    { "PULSE OF THE STONE", { { { chord, 4 }, { core, 70 }, { sub, 60 }, { swarm, 30 }, { unrest, 20 }, { ftype, 1 }, { cutoff, 1200 }, { reso, 40 },
                                { msync, 6 }, { mshape, 3 }, { mlevel, 70 }, { mcut, 40 } } } },
    { "HELD BREATH", { { { mode, 1 }, { chord, 10 }, { attack, 3 }, { release, 8 }, { core, 60 }, { sub, 35 }, { fifth, 25 }, { swarm, 40 },
                         { choir, 45 }, { shimmer, 25 }, { ftype, 1 }, { cutoff, 600 }, { reso, 20 }, { fenv, 40 }, { space, 60 }, { width, 90 } } } },
    { "LATCHED RITUAL", { { { mode, 2 }, { attack, 1.5f }, { release, 6 }, { core, 70 }, { sub, 40 }, { swarm, 35 }, { choir, 50 }, { bells, 40 },
                            { shimmer, 30 }, { depth, 50 }, { surge, 45 }, { mpan, 50 }, { mshape, 1 }, { msync, 3 } } } },
    { "GLASS MONOLITH", { { { root, 45 }, { chord, 15 }, { core, 30 }, { sub, 30 }, { fifth, 20 }, { swarm, 50 }, { shimmer, 90 }, { depth, 20 },
                            { space, 70 }, { unrest, 30 }, { ftype, 3 }, { cutoff, 150 }, { mpitch, 15 }, { mrate, 4 } } } },
    { "DROWNED BELL", { { { root, 35 }, { chord, 13 }, { core, 40 }, { choir, 40 }, { bells, 70 }, { depth, 80 }, { space, 85 }, { cutoff, 900 },
                          { mcut, 70 }, { mrate, 0.05f } } } },
};
inline constexpr int count = (int) (sizeof (factory) / sizeof (factory[0]));
} // namespace presets
