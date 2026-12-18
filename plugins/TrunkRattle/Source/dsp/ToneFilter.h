#pragma once

namespace tr
{
class ToneFilter
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    float process (float x, float toneNorm) noexcept;

private:
    double sr = 48000.0;
    float ic1eq = 0.0f;
    float ic2eq = 0.0f;
    float g = 0.5f;
    float k = 1.0f;
    float invDenom = 0.5f;
    float cachedTone = -1.0f;
};
} // namespace tr
