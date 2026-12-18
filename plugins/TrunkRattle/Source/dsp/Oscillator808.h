#pragma once

namespace tr
{
class Oscillator808
{
public:
    void reset (double phaseValue = 0.0) noexcept;
    void setPhase (double phaseValue) noexcept;
    double getPhase() const noexcept { return phase; }

    float process (float frequencyHz, double sampleRate) noexcept;

private:
    double phase = 0.0;
};
} // namespace tr
