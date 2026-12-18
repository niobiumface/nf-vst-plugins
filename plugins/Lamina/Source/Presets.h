#pragma once

/** LAMINA PL-1 factory programs. material: 0 STEEL, 1 GOLD, 2 ALU. throwMode: 0 THROW ONLY, 1 SEND + THROW.
    Positions are fractions of the plate (driver, pickup L, pickup R). lamina_snapshot --presets prints the wet level,
    T60 and UNMASK cut of every program. */
namespace presets
{
struct Pos { float x, y; };
struct Preset
{
    const char* name;
    float send, lowCut, highCut, preDelay, decay;
    int material;
    float drive, unmask, bass, treble, width, mix;
    int throwMode = 1;
    Pos driver { 0.37f, 0.43f }, left { 0.71f, 0.29f }, right { 0.83f, 0.68f };
};

inline constexpr Preset factory[] = {
    //  name                 send  lowcut  highcut  pre    decay mat  drive unmask bass  treble width  mix
    { "INIT",                0.0f, 120.0f,  9000.0f, 12.0f, 2.2f, 0, 20.0f, 40.0f,  0.0f,  0.0f, 100.0f, 25.0f },
    { "VOCAL PLATE 1.8",     0.0f, 180.0f,  8000.0f, 28.0f, 1.8f, 0, 15.0f, 55.0f, -2.0f,  1.0f, 100.0f, 22.0f },
    { "AD-LIB THROW",        0.0f, 220.0f,  7500.0f, 60.0f, 3.2f, 0, 25.0f, 30.0f, -3.0f,  0.0f, 120.0f, 35.0f, 0 },
    { "R&B SILK",            0.0f, 160.0f, 11000.0f, 35.0f, 2.6f, 1, 10.0f, 50.0f, -1.0f,  2.0f, 110.0f, 24.0f },
    { "RAP DRY UNMASK",      0.0f, 250.0f,  7000.0f, 18.0f, 1.1f, 0, 10.0f, 80.0f, -3.0f, -1.0f,  90.0f, 18.0f },
    { "SNARE PLATE",         0.0f, 200.0f, 10000.0f,  8.0f, 1.6f, 0, 30.0f,  0.0f,  0.0f,  2.0f, 100.0f, 28.0f },
    { "CLAP WASH",           0.0f, 250.0f, 12000.0f,  0.0f, 2.8f, 2, 20.0f,  0.0f, -2.0f,  3.0f, 130.0f, 35.0f },
    { "TRAP HAT AIR",       -4.0f, 400.0f, 16000.0f,  5.0f, 0.9f, 2, 10.0f,  0.0f, -6.0f,  4.0f, 140.0f, 20.0f },
    { "KICK ROOM SHORT",    -2.0f,  60.0f,  6000.0f,  0.0f, 0.5f, 1, 35.0f,  0.0f,  2.0f, -3.0f,  70.0f, 15.0f },
    { "KEYS GOLD",           0.0f, 120.0f,  9000.0f, 20.0f, 2.4f, 1, 15.0f, 20.0f,  0.0f,  0.0f, 110.0f, 25.0f },
    { "GUITAR STEEL",        0.0f, 150.0f,  8500.0f, 25.0f, 2.0f, 0, 25.0f, 25.0f, -1.0f,  1.0f, 100.0f, 22.0f },
    { "PAD LONG STEEL",      0.0f,  90.0f,  9500.0f, 40.0f, 5.5f, 0, 10.0f,  0.0f,  0.0f,  0.0f, 130.0f, 35.0f },
    { "808 SAFE",           -3.0f, 400.0f,  6000.0f, 15.0f, 1.2f, 1,  5.0f, 30.0f, -6.0f,  0.0f,  80.0f, 12.0f },
    { "EDGE PICKUPS",        0.0f, 120.0f, 12000.0f, 10.0f, 2.2f, 0, 20.0f, 20.0f,  0.0f,  0.0f, 120.0f, 28.0f, 1,
      { 0.37f, 0.43f }, { 0.05f, 0.08f }, { 0.95f, 0.92f } },
    { "WIDE PICKUPS",        0.0f, 120.0f,  9000.0f, 15.0f, 2.6f, 0, 20.0f, 30.0f,  0.0f,  0.0f, 140.0f, 26.0f, 1,
      { 0.50f, 0.50f }, { 0.12f, 0.20f }, { 0.88f, 0.80f } },
    { "DRIVEN PLATE",        2.0f, 150.0f,  8000.0f, 10.0f, 2.0f, 0, 85.0f, 20.0f,  1.0f, -2.0f, 100.0f, 30.0f },
};
inline constexpr int count = (int) (sizeof (factory) / sizeof (factory[0]));
} // namespace presets
