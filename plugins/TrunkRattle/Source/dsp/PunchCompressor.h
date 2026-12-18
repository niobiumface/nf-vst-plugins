#pragma once

namespace tr
{
class PunchCompressor
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    float process (float x, float compressNorm) noexcept;

private:
    double sr = 48000.0;
    float env = 0.0f;
    float attackCoeff = 0.1f;
    float releaseCoeff = 0.01f;
    float cachedC = -1.0f;
    float threshDb = 0.0f;
    float ratio = 1.0f;
    float makeup = 1.0f;
    float reductionSlope = 0.0f;
    float threshLin = 1.0f;
    float invThresh = 1.0f;
    float logMantissa[256] {};

    float fastLog2Table (float x) const noexcept;
};
} // namespace tr
