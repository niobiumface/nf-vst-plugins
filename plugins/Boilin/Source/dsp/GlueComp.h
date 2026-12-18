#pragma once

#include "FastMath.h"

#include <array>
#include <algorithm>

namespace boilin
{

class GlueComp
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void update (float heat01, float color01) noexcept;

    float getGrEstimateDb() const noexcept { return grEstimate; }

    void process (float& x0, float& x1, int numChannels) noexcept
    {
        auto side = [this] (int ch, float x) noexcept
        {
            const float y = hpfR * (scY1[ch] + x - scX1[ch]);
            scX1[ch] = x;
            scY1[ch] = (std::abs (y) < 1.0e-20f) ? 0.0f : y;
            return scY1[ch];
        };

        const float s0 = side (0, x0);
        const float s1 = numChannels > 1 ? side (1, x1) : s0;
        const float peak = std::max (std::abs (s0), std::abs (s1));
        const float power = numChannels > 1 ? 0.5f * (s0 * s0 + s1 * s1) : s0 * s0;
        rms += rmsCoef * (power - rms);
        if (rms < 1.0e-20f)
            rms = 0.0f;

        const float rmsV = fastSqrt (rms);
        const float det = 0.5f * (peak + rmsV);
        const float coef = det > env ? atk : rel;
        env += coef * (det - env);
        if (env < 1.0e-20f)
            env = 0.0f;

        const float g = bypassed ? 1.0f : lookup (env);
        x0 *= g;
        if (numChannels > 1)
            x1 *= g;

        const float instant = g < 0.999999f ? -fastLog2 (std::max (g, 1.0e-12f)) * 6.0205999f : 0.0f;
        grEstimate += grCoef * (instant - grEstimate);
        if (grEstimate < 1.0e-6f)
            grEstimate = 0.0f;
    }

    void processStereoBlock (float* x0, float* x1, int n, float autoDb, bool autoGain) noexcept
    {
        float envL = env;
        float rmsL = rms;
        float grL = grEstimate;
        float sx0 = scX1[0];
        float sy0 = scY1[0];
        float sx1 = scX1[1];
        float sy1 = scY1[1];
        const float hR = hpfR;
        const float a = atk;
        const float rC = rel;
        const float rmsC = rmsCoef;
        const float grC = grCoef;
        const float* table = lut.data();

        for (int i = 0; i < n; ++i)
        {
            const float in0 = x0[i];
            const float in1 = x1[i];
            const float y0 = hR * (sy0 + in0 - sx0);
            sx0 = in0;
            sy0 = y0;
            const float y1 = hR * (sy1 + in1 - sx1);
            sx1 = in1;
            sy1 = y1;

            const float a0 = std::abs (y0);
            const float a1 = std::abs (y1);
            const float peak = a0 > a1 ? a0 : a1;
            rmsL += rmsC * ((0.5f * (y0 * y0 + y1 * y1)) - rmsL);
            const float det = 0.5f * (peak + fastSqrt (rmsL));
            envL += (det > envL ? a : rC) * (det - envL);

            const float db = fastLog2 (envL) * 6.0205999f;
            const float pos = std::clamp ((db + 96.0f) * (255.0f / 144.0f), 0.0f, 255.0f);
            const int idx = (int) pos;
            const float frac = pos - (float) idx;
            const int idx2 = idx < 255 ? idx + 1 : 255;
            const float g = table[idx] + frac * (table[(size_t) idx2] - table[(size_t) idx]);
            const float instant = g < 0.999999f ? -fastLog2 (std::max (g, 1.0e-12f)) * 6.0205999f : 0.0f;
            grL += grC * (instant - grL);
            const float mk = autoGain ? dbToGainFast (autoDb + (grL > 0.0f ? grL : 0.0f)) : 1.0f;
            const float applied = g * mk;
            x0[i] = in0 * applied;
            x1[i] = in1 * applied;
        }

        env = envL > 1.0e-20f ? envL : 0.0f;
        rms = rmsL > 1.0e-20f ? rmsL : 0.0f;
        grEstimate = grL > 1.0e-6f ? grL : 0.0f;
        scX1[0] = sx0;
        scY1[0] = std::abs (sy0) < 1.0e-20f ? 0.0f : sy0;
        scX1[1] = sx1;
        scY1[1] = std::abs (sy1) < 1.0e-20f ? 0.0f : sy1;
    }

    bool isBypassed() const noexcept { return bypassed; }

private:
    float lookup (float level) const noexcept
    {
        const float db = fastLog2 (level) * 6.0205999f;
        const float pos = std::clamp ((db + 96.0f) * (255.0f / 144.0f), 0.0f, 255.0f);
        const int i = (int) pos;
        const float frac = pos - (float) i;
        const int i2 = std::min (i + 1, 255);
        return lut[(size_t) i] + frac * (lut[(size_t) i2] - lut[(size_t) i]);
    }

    std::array<float, 256> lut {};
    float atk = 0.1f;
    float rel = 0.01f;
    float rmsCoef = 0.1f;
    float grCoef = 0.01f;
    float hpfR = 0.0f;
    float env = 0.0f;
    float rms = 0.0f;
    float grEstimate = 0.0f;
    float scX1[2] { 0.0f, 0.0f };
    float scY1[2] { 0.0f, 0.0f };
    bool bypassed = true;
    double sampleRate = 48000.0;
};

} // namespace boilin
