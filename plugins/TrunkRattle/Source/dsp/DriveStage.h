#pragma once

namespace tr
{
class DriveStage
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void setSampleRate (double sampleRate) noexcept;
    float process (float x, float driveNorm) noexcept;

private:
    double sr = 48000.0;
    float x1 = 0.0f;
    float y1 = 0.0f;
    float dcR = 0.995f;
    float cachedDrive = -1.0f;
    float pre = 1.0f;
    float invComp = 1.0f;
    float mix = 0.0f;
};
} // namespace tr
