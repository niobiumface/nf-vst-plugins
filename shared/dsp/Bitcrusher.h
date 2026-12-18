#pragma once
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace sdsp
{
/** Stereo bitcrusher / decimator (Rot).

    Per frame:  u = clip(drive * in)                       (hard clip at full scale: the quantiser's range)
                every 1/rate seconds (stereo-linked sample & hold, period jittered):
                    held = quantise(u, bits)               (mid-tread: silence stays silent, 1 bit = -1/0/+1)
                out = lowpass(held)  ->  dry/wet mix

    - Bits are continuous (1..16): the step is 2^-(bits-1), so the knob sweeps smoothly instead of jumping.
    - Mu-law mode compands before quantising: quiet details survive, loud parts get coarse (telephone/sampler grit).
    - The sample & hold phase accumulator runs at the host rate, so the decimation rate is exact at any sample rate,
      no resampling filters on purpose (the aliasing is the sound). Rate >= host rate (or "off") holds nothing.
    - Jitter randomises the length of each hold period (up to +-90 %): unstable-clock grit.
    - Tone is a 12 dB/oct TPT lowpass after the crusher (coefficients smoothed, recomputed every 16 samples). */
class Bitcrusher
{
public:
    enum Mode { linear = 0, muLaw = 1, numModes };
    static constexpr float minBits = 1.0f, maxBits = 16.0f;

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        cutCoef = std::exp (-1.0f / (0.02f * fs));
        reset();
    }

    void reset()
    {
        phase = 1.0f; // capture on the very first frame
        held[0] = held[1] = 0.0f;
        for (auto& s : lp) s = {};
        cut = targetCut;
        updateFilter();
        filterCount = 0;
    }

    /** Per block. rateHz <= 0 or >= host rate disables the sample & hold. */
    void setRate (float rateHz, float jitter01) noexcept
    {
        baseInc = (rateHz <= 0.0f || rateHz >= fs) ? 1.0f : rateHz / fs;
        jitter = std::clamp (jitter01, 0.0f, 1.0f);
    }

    /** cutoffHz <= 0 switches the tone filter off (fully open). */
    void setTone (float cutoffHz) noexcept
    {
        toneOn = cutoffHz > 0.0f;
        if (toneOn) targetCut = std::clamp (cutoffHz, 20.0f, 0.45f * fs);
    }
    void setMode (int m) noexcept { mode = std::clamp (m, 0, (int) numModes - 1); }

    /** Quantises u (already in -1..1) to `bits`. */
    static float quantise (float u, float bits, int mode) noexcept
    {
        const float h = std::exp2 (std::clamp (bits, minBits, maxBits) - 1.0f); // steps per polarity
        if (mode == muLaw)
        {
            constexpr float mu = 255.0f;
            static const float invLog = 1.0f / std::log1p (mu);
            const float a = std::abs (u);
            const float c = std::log1p (mu * a) * invLog;
            const float q = std::round (c * h) / h;
            return std::copysign ((std::pow (1.0f + mu, q) - 1.0f) / mu, u);
        }
        return std::round (u * h) / h;
    }

    /** Processes one stereo frame in place. `wet` 0..1 (dry/wet), drive linear. Returns the |error| of the crushed
        signal against the clean driven signal (for metering). */
    float processFrame (float& l, float& r, float drive, float bits, float wet, float* crushedMono = nullptr) noexcept
    {
        if ((filterCount++ & 15) == 0)
        {
            cut = targetCut + cutCoef * (cut - targetCut);
            updateFilter();
        }

        const float ul = std::clamp (l * drive, -1.0f, 1.0f);
        const float ur = std::clamp (r * drive, -1.0f, 1.0f);

        phase += inc;
        if (phase >= 1.0f)
        {
            phase -= std::floor (phase);
            held[0] = quantise (ul, bits, mode);
            held[1] = quantise (ur, bits, mode);
            // next period: jittered around the base length
            inc = baseInc >= 1.0f ? 1.0f : baseInc / std::max (0.1f, 1.0f + jitter * 0.9f * nextRandom());
        }

        const float fl = tick (lp[0], held[0]);
        const float fr = tick (lp[1], held[1]);
        const float cl = toneOn ? fl : held[0]; // filter keeps running so switching it back in doesn't click
        const float cr = toneOn ? fr : held[1];
        if (crushedMono != nullptr) *crushedMono = 0.5f * (cl + cr);
        const float err = std::max (std::abs (cl - ul), std::abs (cr - ur));
        l += (cl - l) * wet;
        r += (cr - r) * wet;
        return err;
    }

private:
    struct Svf { float s1 = 0.0f, s2 = 0.0f; };

    void updateFilter() noexcept
    {
        const float g = std::tan (3.14159265f * std::min (cut, 0.45f * fs) / fs);
        constexpr float k = 1.41421356f; // Butterworth
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    float tick (Svf& s, float x) noexcept
    {
        const float v3 = x - s.s2;
        const float v1 = a1 * s.s1 + a2 * v3;
        const float v2 = s.s2 + a2 * s.s1 + a3 * v3;
        s.s1 = 2.0f * v1 - s.s1;
        s.s2 = 2.0f * v2 - s.s2;
        return v2;
    }

    float nextRandom() noexcept // -1..1
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (float) (rng >> 8) * (2.0f / 16777216.0f) - 1.0f;
    }

    float fs = 44100.0f;
    float phase = 1.0f, inc = 1.0f, baseInc = 1.0f, jitter = 0.0f;
    float held[2] {};
    int mode = linear;
    Svf lp[2];
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f;
    float cut = 20000.0f, targetCut = 20000.0f, cutCoef = 0.0f;
    bool toneOn = false;
    uint32_t filterCount = 0;
    uint32_t rng = 0x1234567u;
};
} // namespace sdsp
