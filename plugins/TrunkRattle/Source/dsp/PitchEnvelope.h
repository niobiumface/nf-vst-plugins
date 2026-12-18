#pragma once

namespace tr
{
class PitchEnvelope
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void trigger() noexcept;

    float processSemi (float punchNorm) noexcept;
    float processClick (float punchNorm) noexcept;

private:
    double sr = 48000.0;
    float env = 0.0f;
    float clickEnv = 0.0f;
    float clickPhase = 0.0f;
    int clickAge = 100000;
    float cachedPunch = -1.0f;
    float pitchCoeff = 0.0f;
    float clickCoeff = 0.0f;
};
} // namespace tr
