#pragma once

namespace tr
{
class GlideProcessor
{
public:
    void prepare (double sampleRate) noexcept;
    void reset (float note) noexcept;
    void snap (float note) noexcept;
    void setTarget (float note) noexcept;

    float process (float glideNorm) noexcept;
    float getCurrent() const noexcept { return current; }
    float getTarget() const noexcept { return target; }

private:
    double sr = 48000.0;
    float current = 36.0f;
    float target = 36.0f;
    float cachedGlide = -1.0f;
    float coeff = 1.0f;
};
} // namespace tr
