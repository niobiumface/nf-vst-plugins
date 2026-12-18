#pragma once

#include <array>
#include <cmath>

namespace boilin
{

class ColorTilt
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void update (float tiltDb) noexcept;
    bool isNeutral() const noexcept { return neutral; }

    void processPre (float& x, int channel) noexcept
    {
        x = preLow[(size_t) channel].process (x);
        x = preHigh[(size_t) channel].process (x);
    }

    void processPost (float& x, int channel) noexcept
    {
        x = postLow[(size_t) channel].process (x);
        x = postHigh[(size_t) channel].process (x);
    }

private:
    struct Shelf
    {
        float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
        float m0 = 1.0f, m1 = 0.0f, m2 = 0.0f;
        float ic1 = 0.0f, ic2 = 0.0f;

        void set (float a1In, float a2In, float a3In, float m0In, float m1In, float m2In) noexcept
        {
            a1 = a1In;
            a2 = a2In;
            a3 = a3In;
            m0 = m0In;
            m1 = m1In;
            m2 = m2In;
        }

        float process (float x) noexcept
        {
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;

            if (std::abs (ic1) < 1.0e-20f)
                ic1 = 0.0f;
            if (std::abs (ic2) < 1.0e-20f)
                ic2 = 0.0f;

            return m0 * x + m1 * v1 + m2 * v2;
        }

        void clear() noexcept { ic1 = ic2 = 0.0f; }
    };

    void setLowShelf (Shelf& s, float gainDb) noexcept;
    void setHighShelf (Shelf& s, float gainDb) noexcept;

    double sampleRate = 48000.0;
    bool neutral = true;
    std::array<Shelf, 2> preLow {}, preHigh {}, postLow {}, postHigh {};
};

} // namespace boilin
