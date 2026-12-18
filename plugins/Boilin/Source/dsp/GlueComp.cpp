#include "GlueComp.h"

#include "FastMath.h"

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <cmath>

namespace boilin
{

void GlueComp::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 1.0 ? newSampleRate : 1.0;
    const float sr = (float) sampleRate;
    atk = 1.0f - std::exp (-1.0f / (0.003f * sr));
    rel = 1.0f - std::exp (-1.0f / (0.060f * sr));
    rmsCoef = 1.0f - std::exp (-1.0f / (0.010f * sr));
    grCoef = 1.0f - std::exp (-1.0f / (0.050f * sr));
    reset();
    update (0.0f, 0.5f);
}

void GlueComp::reset() noexcept
{
    env = 0.0f;
    rms = 0.0f;
    grEstimate = 0.0f;
    scX1[0] = scX1[1] = 0.0f;
    scY1[0] = scY1[1] = 0.0f;
}

void GlueComp::update (float heat01, float color01) noexcept
{
    const float h = std::clamp (heat01, 0.0f, 1.0f);
    const float c = std::clamp (color01, 0.0f, 1.0f);
    const float threshold = -24.0f * h;
    const float ratio = 1.0f + 5.0f * h;
    const float knee = 6.0f;
    bypassed = h <= 1.0e-6f;

    const float slope = 1.0f - 1.0f / std::max (ratio, 1.0f);
    const float halfKnee = knee * 0.5f;

    for (int i = 0; i < 256; ++i)
    {
        const float db = -96.0f + 144.0f * ((float) i / 255.0f);
        const float over = db - threshold;
        float gr = 0.0f;

        if (over > -halfKnee)
        {
            if (over >= halfKnee)
                gr = slope * over;
            else
            {
                const float t = over + halfKnee;
                gr = slope * (t * t) / (2.0f * knee);
            }
        }

        lut[(size_t) i] = std::pow (10.0f, -gr / 20.0f);
    }

    const float freq = 20.0f + 130.0f * c;
    hpfR = std::exp (-juce::MathConstants<float>::twoPi * freq / (float) sampleRate);
}


} // namespace boilin
