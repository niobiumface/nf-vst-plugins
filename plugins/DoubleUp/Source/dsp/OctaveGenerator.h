#pragma once

#include "Biquad.h"
#include "FractionalDelayLine.h"

#include <array>

namespace du
{
class OctaveGenerator
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    bool isIdle (float octVal) const noexcept { return std::abs (octVal) < 0.03f; }

    DU_INLINE float process (float mono, float octVal, const FractionalDelayLine& line) noexcept
    {
        if (std::abs (octVal) < 0.03f)
            return 0.0f;
        if (octVal < 0.0f)
            return processSub (mono) * (-octVal) * 0.45f;
        return processUp (line) * octVal * 0.35f;
    }

private:
    DU_INLINE float hannAt (float phase) const noexcept
    {
        int i = (int) (phase * 1024.0f);
        if (i < 0) i = 0;
        if (i > 1023) i = 1023;
        return hann[(size_t) i];
    }

    DU_INLINE float processSub (float x) noexcept
    {
        const float a = std::abs (x);
        amp += ampCoef * (a - amp);
        if (x > 0.012f) gate = 1.0f;
        else if (x < -0.012f) gate = 0.0f;
        if (gate > 0.5f && prevGate <= 0.5f)
            sign = -sign;
        prevGate = gate;
        return subLpf.process (sign * amp);
    }

    DU_INLINE float processUp (const FractionalDelayLine& line) noexcept
    {
        offA -= 1.0f;
        if (offA <= -window)
            offA += window;
        return line.readLinear (upBase + offA);
    }

    float sampleRate = 48000.0f;
    float window = 1344.0f;
    float invWindow = 1.0f / 1344.0f;
    float upBase = 1400.0f;
    float phaseA = 0.0f;
    float phaseB = 0.5f;
    float offA = 0.0f;
    float offB = 0.0f;
    std::array<float, 1024> hann {};

    float gate = 0.0f;
    float prevGate = 0.0f;
    float sign = 1.0f;
    float amp = 0.0f;
    float ampCoef = 0.01f;
    Biquad subLpf;
    Biquad upHpf;
    Biquad upLpf;
};
} // namespace du
