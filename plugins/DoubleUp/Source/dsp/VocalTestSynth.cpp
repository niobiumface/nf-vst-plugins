#include "VocalTestSynth.h"

namespace du
{
void VocalTestSynth::prepare (double sampleRate)
{
    sr = (float) sampleRate;
    len = std::max (1, (int) std::lround (sampleRate * 0.9));
    setBandpass (f1, sr, 650.0f, 8.0f);
    setBandpass (f2, sr, 1200.0f, 10.0f);
    setBandpass (f3, sr, 2550.0f, 12.0f);
    setHighpass (sHp, sr, 4000.0f, 0.707f);
    reset();
}

void VocalTestSynth::reset() noexcept
{
    active = false;
    pos = 0;
    phase = 0.0f;
    f1.reset(); f2.reset(); f3.reset(); sHp.reset();
}

void VocalTestSynth::trigger() noexcept
{
    f1.reset(); f2.reset(); f3.reset(); sHp.reset();
    pos = 0;
    phase = 0.0f;
    active = true;
}

float VocalTestSynth::noise() noexcept
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return (float) (rng & 0xFFFFFFu) * (1.0f / 16777215.0f) * 2.0f - 1.0f;
}

float VocalTestSynth::next() noexcept
{
    if (! active)
        return 0.0f;

    const float t = (float) pos / (float) len;
    const float freq = (t < 0.40f) ? lerpf (130.0f, 165.0f, t / 0.40f)
                                    : lerpf (165.0f, 122.0f, (t - 0.40f) / 0.60f);
    phase += freq / sr;
    if (phase >= 1.0f)
        phase -= 1.0f;
    const float glottal = std::exp (-phase * 9.0f);
    float s = 0.0f;
    const int sLen = (int) (sr * 0.045f);
    if (pos < sLen)
    {
        const float envS = 1.0f - (float) pos / (float) sLen;
        s = sHp.process (noise()) * envS * 0.55f;
    }
    const float exc = glottal + s;
    float y = f1.process (exc) * 0.85f + f2.process (exc) * 0.42f + f3.process (exc) * 0.22f;
    float env = 1.0f;
    if (t < 0.02f) env = t / 0.02f;
    else if (t > 0.86f) env = (1.0f - t) / 0.14f;
    y *= env * 0.55f;
    if (++pos >= len)
        active = false;
    if (! std::isfinite (y))
        y = 0.0f;
    return y;
}
} // namespace du
