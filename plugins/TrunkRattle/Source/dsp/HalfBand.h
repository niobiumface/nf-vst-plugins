#pragma once

namespace tr
{
// Two-multiply polyphase half-band. One stage is 2x. Latency of a round trip is 2 samples.
class HalfBand
{
public:
    void reset() noexcept
    {
        upDirect = upDelay = downDirect = downDelay = downHold = 0.0f;
    }

    void upsample (const float* input, float* output, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float x = input[i];
            output[(i << 1)] = allpass (upDirect, kDirect, x);
            output[(i << 1) + 1] = allpass (upDelay, kDelay, x);
        }
    }

    void downsample (const float* input, float* output, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float even = allpass (downDirect, kDirect, input[i << 1]);
            const float odd = allpass (downDelay, kDelay, input[(i << 1) + 1]);
            output[i] = 0.5f * (downHold + even);
            downHold = odd;
        }
    }

private:
    static float allpass (float& state, float alpha, float x) noexcept
    {
        const float y = alpha * x + state;
        state = x - alpha * y;
        return y;
    }

    static constexpr float kDirect = 0.0798664262f;
    static constexpr float kDelay = 0.5453236511f;

    float upDirect = 0.0f;
    float upDelay = 0.0f;
    float downDirect = 0.0f;
    float downDelay = 0.0f;
    float downHold = 0.0f;
};
} // namespace tr
