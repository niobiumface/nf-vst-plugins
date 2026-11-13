#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <vector>

namespace sdsp
{
/** Stereo chorus / flanger / phaser with 1-6 voices (Moth).

    Every voice has its own LFO (a "moth"). What a voice does depends on the mode:
      CHORUS  a modulated delay tap, 7..23 ms, own detuned rate, panned across the stereo field with spread.
      FLANGE  a modulated delay tap, 0.3..6 ms; the LFOs are pulled into an even formation (k / voices of a cycle),
              so several voices sweep interleaved combs.
      PHASE   two first-order allpass stages swept 160 Hz .. ~13 kHz; the LFOs fly in a close chain (small offsets),
              so 1..6 voices = 2..12 stages of a classic phaser.

    Feedback (-0.95..0.95) goes from the wet output back into the input of the delay line / allpass chain through a
    soft saturator and a DC blocker, so it can ring but never blow up. Spread offsets the right channel's LFOs by up
    to a quarter cycle (and pans the chorus voices). Voice count, depth, feedback and spread glide; a mode change
    fades the wet signal out and in (12 ms) and clears the state in between.

    The transfer function (ignoring saturation / DC blocker) is  wet = W / (1 - fb W)  with
      W = sum_v w_v e^{-j w d_v}          (chorus, flange; w_v = voice weight incl. normalisation)
      W = prod_v A_v(e^{jw})^2            (phase; A_v = first-order allpass at the voice's frequency)
    The UI reads the per-voice taps (phase, delay / frequency, weight) to draw the live response. */
class ModFx
{
public:
    enum Mode { chorus = 0, flange = 1, phase = 2 };
    static constexpr int maxVoices = 6;

    struct Params
    {
        int mode = chorus;
        int voices = 3;          // 1 .. 6
        float rateHz = 0.6f;
        float depth = 0.5f;      // 0 .. 1
        float feedback = 0.0f;   // -0.95 .. 0.95
        float spread = 0.6f;     // 0 .. 1
    };

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        const int need = (int) std::ceil (0.04 * sampleRate) + 8;
        int size = 1;
        while (size < need) size <<= 1;
        mask = size - 1;
        for (auto& l : line) l.assign ((size_t) size, 0.0f);
        smooth = 1.0f - std::exp (-1.0f / (0.03f * fs));
        fadeStep = 1.0f / (0.012f * fs);
        pull = 1.5f / fs;
        dcCoef = std::exp (-2.0f * 3.14159265f * 8.0f / fs);
        reset();
    }

    void reset()
    {
        for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f);
        clearState();
        mode = target.mode;
        fade = 1.0f;
        depth = target.depth; fb = target.feedback; spread = target.spread;
        for (int v = 0; v < maxVoices; ++v)
        {
            phaseL[(size_t) v] = std::fmod (0.17f * (float) v, 1.0f);
            gain[(size_t) v] = v < target.voices ? 1.0f : 0.0f;
            pan[(size_t) v] = panTarget[(size_t) v];
        }
        coefCountdown = 0;
    }

    void setParams (const Params& p) noexcept
    {
        target = p;
        target.mode = std::clamp (p.mode, 0, 2);
        target.voices = std::clamp (p.voices, 1, maxVoices);
        target.rateHz = std::clamp (p.rateHz, 0.001f, 40.0f);
        target.depth = std::clamp (p.depth, 0.0f, 1.0f);
        target.feedback = std::clamp (p.feedback, -0.95f, 0.95f);
        target.spread = std::clamp (p.spread, 0.0f, 1.0f);
        const int n = target.voices;
        for (int v = 0; v < maxVoices; ++v)
        {
            // chorus voices spread evenly from left to right, interleaved so neighbours in time sit apart in space
            const int slot = (v % 2 == 0) ? v / 2 : n - 1 - v / 2;
            panTarget[(size_t) v] = n <= 1 || v >= n ? 0.0f : -1.0f + 2.0f * (float) slot / (float) (n - 1);
        }
    }

    /** One stereo frame in, the wet frame out (the caller mixes dry and wet). */
    void process (float inL, float inR, float& wetL, float& wetR) noexcept
    {
        depth  += (target.depth - depth) * smooth;
        fb     += (target.feedback - fb) * smooth;
        spread += (target.spread - spread) * smooth;
        float active = 0.0f;
        for (int v = 0; v < maxVoices; ++v)
        {
            gain[(size_t) v] += ((v < target.voices ? 1.0f : 0.0f) - gain[(size_t) v]) * smooth;
            pan[(size_t) v]  += (panTarget[(size_t) v] - pan[(size_t) v]) * smooth;
            active += gain[(size_t) v];
        }
        active = std::max (active, 0.05f);

        if (target.mode != mode)
        {
            fade -= fadeStep;
            if (fade <= 0.0f) { fade = 0.0f; mode = target.mode; clearState(); }
        }
        else fade = std::min (1.0f, fade + fadeStep);

        advanceLfos();
        const float rOff = spread * 0.25f;

        float in[2] = { inL, inR }, out[2] = { 0.0f, 0.0f };
        if (mode == phase)
        {
            if (--coefCountdown <= 0)
            {
                coefCountdown = 8;
                const float octs = 0.3f + 6.2f * depth, fMax = std::min (18000.0f, 0.45f * fs);
                for (int c = 0; c < 2; ++c)
                    for (int v = 0; v < maxVoices; ++v)
                    {
                        const float ph = phaseL[(size_t) v] + (c == 1 ? rOff : 0.0f);
                        const float f = std::min (fMax, fLo * std::exp2 (octs * (0.5f + 0.5f * sine (ph))));
                        const float t = std::tan (3.14159265f * f / fs);
                        apCoef[(size_t) c][(size_t) v] = (t - 1.0f) / (t + 1.0f);
                        if (c == 0) tapMod[(size_t) v] = f;
                    }
            }
            for (int c = 0; c < 2; ++c)
            {
                float x = in[c] + fb * fbState[c];
                for (int v = 0; v < maxVoices; ++v)
                {
                    const float g = gain[(size_t) v];
                    if (g < 1.0e-4f) continue;
                    const float a = apCoef[(size_t) c][(size_t) v];
                    float y = x;
                    for (int s = 0; s < 2; ++s)
                    {
                        auto& st = apState[(size_t) c][(size_t) (v * 2 + s)];
                        const float o = a * y + st;
                        st = y - a * o;
                        y = o;
                    }
                    x = g * y + (1.0f - g) * x;
                }
                out[c] = x;
            }
            for (int v = 0; v < maxVoices; ++v) tapWeight[(size_t) v] = gain[(size_t) v];
        }
        else
        {
            const bool ch = mode == chorus;
            const float norm = ch ? 1.0f / std::sqrt (active) : 1.0f / active;
            for (int c = 0; c < 2; ++c)
                line[(size_t) c][(size_t) writePos] = in[c] + fb * fbState[c];
            for (int v = 0; v < maxVoices; ++v)
            {
                const float g = gain[(size_t) v];
                if (g < 1.0e-4f) { tapWeight[(size_t) v] = 0.0f; continue; }
                const float p = std::clamp (pan[(size_t) v] * spread, -1.0f, 1.0f);
                const float a = (p + 1.0f) * 0.25f * 3.14159265f;
                const float gl = ch ? std::cos (a) * 1.41421356f : 1.0f, gr = ch ? std::sin (a) * 1.41421356f : 1.0f;
                for (int c = 0; c < 2; ++c)
                {
                    const float ph = phaseL[(size_t) v] + (c == 1 ? rOff : 0.0f);
                    const float ms = ch ? 7.0f + 3.2f * (float) v + depth * 4.5f * sine (ph)
                                        : 0.3f + 0.08f * (float) v + depth * 5.5f * (0.5f + 0.5f * sine (ph));
                    const float d = std::max (2.0f, ms * 0.001f * fs);
                    out[c] += g * (c == 0 ? gl : gr) * norm * read (c, d);
                    if (c == 0) tapMod[(size_t) v] = ms;
                }
                tapWeight[(size_t) v] = g * gl * norm;
            }
            writePos = (writePos + 1) & mask;
        }

        for (int c = 0; c < 2; ++c)
        {
            // feedback path: DC blocker + soft saturation (slope 1 at 0, bounded at +-1.5)
            const float x = out[c];
            const float hp = x - dcX[c] + dcCoef * dcY[c];
            dcX[c] = x; dcY[c] = hp;
            fbState[c] = sat (hp);
            loop = std::max (loop * 0.99995f, std::abs (fb * fbState[c]));
        }
        wetL = out[0] * fade;
        wetR = out[1] * fade;
    }

    // --- UI taps (left channel, updated every sample)
    int activeMode() const noexcept { return mode; }
    float voicePhase (int v) const noexcept { return phaseL[(size_t) v]; }
    /** Delay in ms (chorus, flange) or allpass frequency in Hz (phase). */
    float voiceMod (int v) const noexcept { return tapMod[(size_t) v]; }
    /** Weight of the voice in W (chorus/flange incl. pan and normalisation; phase: stage crossfade 0..1). */
    float voiceWeight (int v) const noexcept { return tapWeight[(size_t) v]; }
    float voiceGain (int v) const noexcept { return gain[(size_t) v]; }
    /** Envelope of the signal fed back (|fb * wet|), decays slowly. */
    float loopLevel() const noexcept { return loop; }
    float smoothedFeedback() const noexcept { return fb; }

    static constexpr float fLo = 160.0f;

private:
    static float sine (float ph) noexcept { return std::sin (6.28318531f * ph); }

    static float sat (float x) noexcept
    {
        const float u = std::clamp (x * (1.0f / 1.5f), -3.0f, 3.0f);
        return 1.5f * u * (27.0f + u * u) / (27.0f + 9.0f * u * u);
    }

    static float wrapHalf (float d) noexcept { return d - std::floor (d + 0.5f); }

    void advanceLfos() noexcept
    {
        static constexpr float detune[maxVoices] = { 1.0f, 1.13f, 0.89f, 1.21f, 0.83f, 1.07f };
        const float inc = target.rateHz / fs;
        for (int v = 0; v < maxVoices; ++v)
        {
            float step = inc;
            if (mode == chorus) step *= detune[v];
            else if (v > 0)
            {
                const float off = mode == flange ? (float) v / (float) target.voices : 0.035f * (float) v;
                step += wrapHalf (phaseL[0] + off - phaseL[(size_t) v]) * std::max (pull, inc * 2.0f);
            }
            float& p = phaseL[(size_t) v];
            p += step;
            p -= std::floor (p);
        }
    }

    float read (int c, float d) const noexcept
    {
        const float pos = (float) writePos - d;
        const float fl = std::floor (pos);
        const float t = pos - fl;
        const int i = (int) fl;
        const auto& b = line[(size_t) c];
        const float y0 = b[(size_t) ((i - 1) & mask)], y1 = b[(size_t) (i & mask)];
        const float y2 = b[(size_t) ((i + 1) & mask)], y3 = b[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    void clearState() noexcept
    {
        for (auto& c : apState) c.fill (0.0f);
        for (int c = 0; c < 2; ++c) { fbState[c] = 0.0f; dcX[c] = 0.0f; dcY[c] = 0.0f; }
        for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f);
        coefCountdown = 0;
        loop = 0.0f;
    }

    float fs = 48000.0f, smooth = 0.001f, fadeStep = 0.002f, pull = 0.0f, dcCoef = 0.999f;
    Params target;
    int mode = chorus;
    float fade = 1.0f, depth = 0.5f, fb = 0.0f, spread = 0.6f, loop = 0.0f;
    std::array<float, maxVoices> phaseL {}, gain {}, pan {}, panTarget {}, tapMod {}, tapWeight {};
    std::array<std::vector<float>, 2> line;
    int writePos = 0, mask = 0, coefCountdown = 0;
    std::array<std::array<float, maxVoices>, 2> apCoef {};
    std::array<std::array<float, maxVoices * 2>, 2> apState {};
    float fbState[2] {}, dcX[2] {}, dcY[2] {};
};
} // namespace sdsp
