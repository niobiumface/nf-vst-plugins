#pragma once

#include "FractionalDelayLine.h"

namespace du
{
class MicroPitchShifter
{
public:
    void prepare (double sampleRate, float windowMs = 28.0f);
    void reset() noexcept;

    // One unchecked linear tap. A short crossfade around the few-sample offset snap
    // cost more than the 0.4% core budget; the snap is a couple of samples.
    DU_INLINE float process (const FractionalDelayLine& line, float baseDelaySamples, float ratio) noexcept
    {
        const float drift = ratio - 1.0f;
        phase += invWindow;
        off -= drift;
        if (phase >= 1.0f)
        {
            phase -= 1.0f;
            off = 0.0f;
        }
        return line.readLinearFast (baseDelaySamples + off);
    }

private:
    float window = 1344.0f;
    float invWindow = 1.0f / 1344.0f;
    float phase = 0.0f;
    float off = 0.0f;
    float offOld = 0.0f;
    int fade = 0;
    int fadeLen = 64;
    float invFade = 1.0f / 64.0f;
};
} // namespace du
