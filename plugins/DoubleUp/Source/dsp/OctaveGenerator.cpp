#include "OctaveGenerator.h"

namespace du
{
void OctaveGenerator::prepare (double sampleRateIn)
{
    sampleRate = (float) sampleRateIn;
    window = std::max (64.0f, sampleRate * 0.028f);
    invWindow = 1.0f / window;
    upBase = window + 8.0f;
    ampCoef = 1.0f - std::exp (-1.0f / (0.012f * sampleRate));
    for (int i = 0; i < 1024; ++i)
        hann[(size_t) i] = 0.5f * (1.0f - std::cos (6.28318530718f * ((float) i / 1024.0f)));
    setHighpass (upHpf, sampleRate, 300.0f, 0.707f);
    // 5.5 kHz lowpass via a high-cut peaking stack: use a 2-pole LPF built as inverted highpass residual? 
    // Dedicated lowpass coefficients:
    {
        const float freq = 5500.0f;
        const float Q = 0.707f;
        const float w0 = 6.28318530718f * freq / sampleRate;
        const float cosw = std::cos (w0);
        const float sinw = std::sin (w0);
        const float alpha = sinw / (2.0f * Q);
        const float inv = 1.0f / (1.0f + alpha);
        const float b0 = (1.0f - cosw) * 0.5f;
        upLpf.set (b0 * inv, (1.0f - cosw) * inv, b0 * inv, (-2.0f * cosw) * inv, (1.0f - alpha) * inv);
    }
    {
        const float freq = 900.0f;
        const float Q = 0.707f;
        const float w0 = 6.28318530718f * freq / sampleRate;
        const float cosw = std::cos (w0);
        const float sinw = std::sin (w0);
        const float alpha = sinw / (2.0f * Q);
        const float inv = 1.0f / (1.0f + alpha);
        const float b0 = (1.0f - cosw) * 0.5f;
        subLpf.set (b0 * inv, (1.0f - cosw) * inv, b0 * inv, (-2.0f * cosw) * inv, (1.0f - alpha) * inv);
    }
    reset();
}

void OctaveGenerator::reset() noexcept
{
    phaseA = 0.0f;
    phaseB = 0.5f;
    offA = 0.0f;
    offB = -0.5f * window;
    gate = prevGate = 0.0f;
    sign = 1.0f;
    amp = 0.0f;
    subLpf.reset();
    upHpf.reset();
    upLpf.reset();
}
} // namespace du
