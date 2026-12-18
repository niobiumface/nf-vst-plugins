#pragma once

#include "FastMath.h"

#include <array>

namespace boilin
{

class HeatDrive
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    void process (float& x, int channel, float driveGain, float bias, float color) noexcept
    {
        const float shaped = fastTanh (driveGain * x + bias) - fastTanh (bias);
        const float limited = std::clamp (shaped, -1.0f, 1.0f);
        const float cubic = limited - (limited * limited * limited) * (1.0f / 3.0f);
        const float mixed = shaped + color * (cubic - shaped);

        auto& s = state[(size_t) channel];
        const float y = mixed - s.x1 + dcR * s.y1;
        s.x1 = mixed;
        s.y1 = (std::abs (y) < 1.0e-20f) ? 0.0f : y;
        x = s.y1;
    }

    void applyDc (float& x, int channel) noexcept
    {
        auto& s = state[(size_t) channel];
        const float y = x - s.x1 + dcR * s.y1;
        s.x1 = x;
        s.y1 = (std::abs (y) < 1.0e-20f) ? 0.0f : y;
        x = s.y1;
    }

    void processDcBlock (float* x0, float* x1, int n) noexcept
    {
        float px0 = state[0].x1;
        float py0 = state[0].y1;
        float px1 = state[1].x1;
        float py1 = state[1].y1;
        const float r = dcR;

        for (int i = 0; i < n; ++i)
        {
            const float in0 = x0[i];
            const float y0 = in0 - px0 + r * py0;
            px0 = in0;
            py0 = y0;
            x0[i] = y0;

            const float in1 = x1[i];
            const float y1 = in1 - px1 + r * py1;
            px1 = in1;
            py1 = y1;
            x1[i] = y1;
        }

        state[0].x1 = px0;
        state[0].y1 = std::abs (py0) < 1.0e-20f ? 0.0f : py0;
        state[1].x1 = px1;
        state[1].y1 = std::abs (py1) < 1.0e-20f ? 0.0f : py1;
    }

private:
    float dcR = 0.999f;
    struct State
    {
        float x1 = 0.0f;
        float y1 = 0.0f;
    };
    std::array<State, 2> state {};
};

} // namespace boilin
