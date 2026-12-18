#pragma once

namespace tr
{
class SubLayer
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    float process (float main, float subOsc, float subMix) noexcept;

private:
    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;
        void reset() noexcept { z1 = z2 = 0.0f; }
        float process (float x) noexcept;
    };

    Biquad shelf;
};
} // namespace tr
