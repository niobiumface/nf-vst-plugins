#pragma once

#include "Biquad.h"

#include <cstdint>

namespace du
{
class VocalTestSynth
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void trigger() noexcept;
    bool isActive() const noexcept { return active; }
    float next() noexcept;

private:
    float noise() noexcept;
    float sr = 48000.0f;
    int len = 43200;
    int pos = 0;
    bool active = false;
    float phase = 0.0f;
    uint32_t rng = 0xA341316Cu;
    Biquad f1, f2, f3, sHp;
};
} // namespace du
