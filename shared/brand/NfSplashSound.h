#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>
#include "NfTimeline.h"

namespace nf
{
/** The n-f.pro splash sound: synthesised once in prepare() (no sample files), played by the processor
    on top of its output while the editor shows the splash.

    Events follow nf::timeline: dark drone -> falling whistle -> impact (thud + iron clang) -> crack + creak
    while the top bends into the "f" -> four 8-bit blips for ".pro" -> reverse whoosh on the zoom out.

    Thread use: trigger()/stop() from the message thread, mixInto() from the audio thread (lock- and allocation-free).
    The sound is muted while the host transport plays or records, so it can never end up in a mix or a bounce. */
class SplashSound
{
public:
    /** Not real-time safe (allocates and synthesises ~3.7 s). Call from prepareToPlay. */
    void prepare (double sampleRate)
    {
        if (sampleRate == fs && ! buf[0].empty()) return;
        fs = sampleRate;
        render();
        pos = (int) buf[0].size(); // idle
    }

    void trigger() noexcept { startReq.store (true); }
    void stop() noexcept    { stopReq.store (true); }

    /** Adds the sound to the first two channels. `allowed` = false (transport running) fades it out quickly. */
    void mixInto (float* const* ch, int numCh, int numSamples, bool allowed) noexcept
    {
        if (startReq.exchange (false)) { pos = 0; gain = allowed ? 1.0f : 0.0f; }
        if (stopReq.exchange (false))  pos = (int) buf[0].size();
        const int len = (int) buf[0].size();
        if (pos >= len || numCh == 0) return;

        const float target = allowed ? 1.0f : 0.0f;
        const float step = 1.0f / (0.02f * (float) fs);
        for (int i = 0; i < numSamples && pos < len; ++i, ++pos)
        {
            gain = target > gain ? std::min (target, gain + step) : std::max (target, gain - step);
            if (gain <= 0.0f) continue;
            ch[0][i] += buf[0][(size_t) pos] * gain;
            if (numCh > 1) ch[1][i] += buf[1][(size_t) pos] * gain;
        }
    }

    const std::vector<float>& channel (int c) const noexcept { return buf[c & 1]; }
    double sampleRate() const noexcept { return fs; }

    static constexpr float peakLevel = 0.35f; // ~ -9 dBFS

private:
    struct Rng
    {
        uint32_t s = 0x9e3779b9u;
        float next() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s >> 8) * (2.0f / 16777216.0f) - 1.0f; }
    };

    /** Two-pole state-variable filter (TPT) for shaping noise. */
    struct Svf
    {
        float s1 = 0.0f, s2 = 0.0f, g = 0.0f, k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
        void set (float hz, float q, float sr) noexcept
        {
            g = std::tan (3.14159265f * std::clamp (hz, 10.0f, 0.45f * sr) / sr);
            k = 1.0f / q;
            a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        }
        // returns { low, band, high }
        void tick (float x, float& lo, float& bp, float& hi) noexcept
        {
            const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
            lo = v2; bp = v1; hi = x - k * v1 - v2;
        }
    };

    static float env (float t, float attack, float decay) noexcept // attack ramp, then exponential decay
    {
        if (t < 0.0f) return 0.0f;
        if (t < attack) return t / attack;
        return std::exp (-(t - attack) / decay);
    }

    static float crush (float x, float steps) noexcept { return std::round (x * steps) / steps; }

    void render()
    {
        using namespace timeline;
        const float sr = (float) fs;
        const int n = (int) std::ceil ((end + 0.15f) * sr);
        for (auto& b : buf) b.assign ((size_t) n, 0.0f);

        constexpr float twoPi = 6.28318531f;
        Rng rng;
        Svf windF, whooshF, dirtF, crackF[2], creakF, outroF;
        float phDrone[3] {}, phWhistle = 0.0f, phKick = 0.0f, phCreak = 0.0f, phBlip = 0.0f;
        float clangPh[5] {};
        constexpr float clangHz[5] = { 311.0f, 742.0f, 1187.0f, 1733.0f, 2390.0f };
        constexpr float clangAmp[5] = { 0.5f, 0.35f, 0.25f, 0.16f, 0.1f };
        constexpr float blipHz[4] = { 220.0f, 261.63f, 329.63f, 440.0f }; // A minor, low and dark
        dirtF.set (900.0f, 0.7f, sr);
        creakF.set (650.0f, 6.0f, sr);

        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / sr;
            float l = 0.0f, r = 0.0f;
            const float noise = rng.next();

            // --- drone: low fifth + octave, swelling in, gone with the zoom
            {
                const float a = std::min (1.0f, t / 0.5f) * (t < zoomStart ? 1.0f : std::max (0.0f, 1.0f - (t - zoomStart) / (end - zoomStart)));
                constexpr float hz[3] = { 41.2f, 61.7f, 82.6f };
                float d = 0.0f;
                for (int k = 0; k < 3; ++k)
                {
                    phDrone[k] += hz[k] * (1.0f + 0.002f * std::sin (t * (1.3f + (float) k))) / sr;
                    d += std::sin (twoPi * phDrone[k]) * (k == 0 ? 0.5f : 0.22f);
                }
                windF.set (300.0f + 200.0f * std::sin (t * 0.9f), 1.5f, sr);
                float lo, bp, hi; windF.tick (noise, lo, bp, hi);
                l += (d + bp * 0.15f) * 0.28f * a;
                r += (d - bp * 0.15f) * 0.28f * a;
            }

            // --- falling whistle: pitch dives as it nears the ground, air noise swells
            if (t >= fallStart && t < impact)
            {
                const float u = (t - fallStart) / (impact - fallStart);
                const float hz = 2200.0f * std::pow (0.16f, u);
                phWhistle += hz / sr;
                whooshF.set (500.0f + 3000.0f * u, 2.0f, sr);
                float lo, bp, hi; whooshF.tick (noise, lo, bp, hi);
                const float a = u * u;
                const float w = std::sin (twoPi * phWhistle) * 0.12f * a + bp * 0.35f * a;
                l += w * (1.0f - 0.3f * u); r += w * (0.7f + 0.3f * u);
            }

            // --- impact: pitch-dropping thud, dirt crunch, iron clang (8-bit crushed)
            {
                const float ti = t - impact;
                if (ti >= 0.0f && ti < 1.6f)
                {
                    const float hz = 38.0f + 140.0f * std::exp (-ti * 30.0f);
                    phKick += hz / sr;
                    const float thud = std::sin (twoPi * phKick) * env (ti, 0.002f, 0.28f) * 0.95f;
                    float lo, bp, hi; dirtF.tick (noise, lo, bp, hi);
                    const float dirt = (lo + bp) * env (ti, 0.001f, 0.06f) * 0.7f;
                    float clang = 0.0f;
                    for (int k = 0; k < 5; ++k)
                    {
                        clangPh[k] += clangHz[k] / sr;
                        clang += std::sin (twoPi * clangPh[k]) * clangAmp[k] * env (ti, 0.001f, 0.5f / (1.0f + (float) k * 0.6f));
                    }
                    clang = crush (clang * 0.35f, 24.0f);
                    l += thud + dirt + clang * 0.9f;
                    r += thud + dirt * 0.8f + clang;
                }
            }

            // --- crack: a cluster of sharp snaps, then a creak while the top bends, a small knock when it settles
            {
                const float tc = t - crack;
                if (tc >= 0.0f && tc < 0.12f)
                {
                    static constexpr float snapAt[4] = { 0.0f, 0.018f, 0.031f, 0.07f };
                    float s = 0.0f;
                    for (float sa : snapAt) s += env (tc - sa, 0.0005f, 0.006f);
                    crackF[0].set (2500.0f, 0.8f, sr); crackF[1].set (4200.0f, 0.8f, sr);
                    float lo, bp, hi, lo2, bp2, hi2;
                    crackF[0].tick (noise, lo, bp, hi); crackF[1].tick (rng.next(), lo2, bp2, hi2);
                    l += hi * s * 0.9f; r += hi2 * s * 0.9f;
                }
                if (t >= bendStart && t < bendEnd + 0.05f)
                {
                    const float u = (t - bendStart) / (bendEnd + 0.05f - bendStart);
                    phCreak += (25.0f + 70.0f * u) / sr;        // pulse train speeding up
                    const float pulse = (phCreak - std::floor (phCreak)) < 0.08f ? 1.0f : 0.0f;
                    float lo, bp, hi; creakF.tick (pulse + noise * 0.1f, lo, bp, hi);
                    const float a = std::sin (3.14159265f * u) * 0.55f;
                    l += bp * a * 0.7f; r += bp * a;
                }
                const float tk = t - bendEnd;
                if (tk >= 0.0f && tk < 0.25f)
                {
                    const float k = std::sin (twoPi * 120.0f * tk) * env (tk, 0.001f, 0.04f) * 0.4f;
                    l += k; r += k;
                }
            }

            // --- ".pro": four 8-bit square blips
            for (int b = 0; b < 4; ++b)
            {
                const float tb = t - (proStart + proStep * (float) b);
                if (tb < 0.0f || tb > 0.35f) continue;
                phBlip = blipHz[b] * 2.0f * tb;
                const float sq = (phBlip - std::floor (phBlip)) < 0.5f ? 1.0f : -1.0f;
                const float sub = (phBlip * 0.5f - std::floor (phBlip * 0.5f)) < 0.5f ? 0.5f : -0.5f;
                const float v = crush ((sq * 0.6f + sub * 0.4f) * env (tb, 0.002f, 0.07f), 6.0f) * 0.4f;
                const float pan = -0.6f + 0.4f * (float) b;
                l += v * (1.0f - std::max (0.0f, pan)); r += v * (1.0f + std::min (0.0f, pan));
            }

            // --- zoom out: reverse whoosh rising into the cut
            if (t >= zoomStart - 0.3f && t < end)
            {
                const float u = (t - (zoomStart - 0.3f)) / (end - zoomStart + 0.3f);
                outroF.set (200.0f + 5000.0f * u * u, 1.2f, sr);
                float lo, bp, hi; outroF.tick (noise, lo, bp, hi);
                const float a = u * u * u * (t > end - 0.03f ? (end - t) / 0.03f : 1.0f) * 0.6f;
                l += bp * a; r += bp * a * 0.9f;
            }

            buf[0][(size_t) i] = l;
            buf[1][(size_t) i] = r;
        }

        // normalise, 5 ms fade in/out
        float peak = 1.0e-6f;
        for (auto& b : buf) for (float v : b) peak = std::max (peak, std::abs (v));
        const float g = peakLevel / peak;
        const int fade = (int) (0.005f * sr);
        for (auto& b : buf)
            for (int i = 0; i < n; ++i)
            {
                float f = g;
                if (i < fade) f *= (float) i / (float) fade;
                if (i > n - fade) f *= (float) (n - i) / (float) fade;
                b[(size_t) i] *= f;
            }
    }

    double fs = 0.0;
    std::vector<float> buf[2];
    int pos = 0;      // audio thread only
    float gain = 0.0f;
    std::atomic<bool> startReq { false }, stopReq { false };
};
} // namespace nf
