#pragma once

namespace tr
{
class WarmthStage
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    float process (float x, float warmthNorm) noexcept;

private:
    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;
        void reset() noexcept { z1 = z2 = 0.0f; }
        float process (float x) noexcept;
    };

    void updatePeak (float warmthNorm) noexcept;

    double sr = 48000.0;
    Biquad peak;
    float x1 = 0.0f;
    float y1 = 0.0f;
    float dcR = 0.995f;
    float cachedW = -1.0f;
};
} // namespace tr
