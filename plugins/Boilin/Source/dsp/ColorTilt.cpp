#include "ColorTilt.h"

#include <juce_dsp/juce_dsp.h>

namespace boilin
{
namespace
{

struct Abc
{
    float a1, a2, a3;
};

Abc abcs (float g) noexcept
{
    const float k = 1.41421356237f;
    const float a1 = 1.0f / (1.0f + g * (g + k));
    const float a2 = g * a1;
    const float a3 = g * a2;
    return { a1, a2, a3 };
}

} // namespace

void ColorTilt::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 1.0 ? newSampleRate : 1.0;
    reset();
    update (0.0f);
}

void ColorTilt::reset() noexcept
{
    for (int i = 0; i < 2; ++i)
    {
        preLow[(size_t) i].clear();
        preHigh[(size_t) i].clear();
        postLow[(size_t) i].clear();
        postHigh[(size_t) i].clear();
    }
}

void ColorTilt::setLowShelf (Shelf& s, float gainDb) noexcept
{
    const float A = std::pow (10.0f, gainDb / 40.0f);
    const float g = std::tan (juce::MathConstants<float>::pi * 700.0f / (float) sampleRate) / std::sqrt (A);
    const auto c = abcs (g);
    const float k = 1.41421356237f;
    s.set (c.a1, c.a2, c.a3, 1.0f, k * (A - 1.0f), (A * A) - 1.0f);
}

void ColorTilt::setHighShelf (Shelf& s, float gainDb) noexcept
{
    const float A = std::pow (10.0f, gainDb / 40.0f);
    const float g = std::tan (juce::MathConstants<float>::pi * 700.0f / (float) sampleRate) * std::sqrt (A);
    const auto c = abcs (g);
    const float k = 1.41421356237f;
    s.set (c.a1, c.a2, c.a3, A * A, k * (1.0f - A) * A, 1.0f - (A * A));
}

void ColorTilt::update (float tiltDb) noexcept
{
    neutral = std::abs (tiltDb) < 1.0e-6f;

    for (int ch = 0; ch < 2; ++ch)
    {
        setLowShelf (preLow[(size_t) ch], -tiltDb);
        setHighShelf (preHigh[(size_t) ch], tiltDb);
        setLowShelf (postLow[(size_t) ch], 0.5f * tiltDb);
        setHighShelf (postHigh[(size_t) ch], -0.5f * tiltDb);
    }
}

} // namespace boilin
