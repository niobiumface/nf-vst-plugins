#pragma once

namespace tr
{
class AmpEnvelope
{
public:
    enum class Stage
    {
        idle,
        attack,
        decay,
        release
    };

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void triggerHard() noexcept;
    void triggerLegato() noexcept;
    void startRelease() noexcept;

    float process (float decayNorm) noexcept;

    float getValue() const noexcept { return env; }
    Stage getStage() const noexcept { return stage; }
    bool isIdle() const noexcept { return stage == Stage::idle; }

private:
    double sr = 48000.0;
    Stage stage = Stage::idle;
    float env = 0.0f;
    int attackSamples = 72;
    int attackPos = 0;
    float cachedDecay = -1.0f;
    float decayCoeff = 0.0f;
    float releaseCoeff = 0.0f;
};
} // namespace tr
