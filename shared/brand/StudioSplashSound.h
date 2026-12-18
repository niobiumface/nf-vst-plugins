#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>
#include "StudioTimeline.h"

namespace studio
{
/** Sound of the STUDIO SERIES splash, synthesised in prepare() (no samples), mixed on top of the output while the
    editor shows the splash. Events follow studio::timeline:
      mains relay clack + transformer hum fading in -> ballast ticks and buzz with each light strike -> an airy shimmer
      that pans with the light glint -> valve warm-up: a low bloom (A1/A2/E3/A3) and a soft sub thump when the cross
      ignites -> pilot toggle click -> everything fades with the picture.
    Thread use as nf::SplashSound: trigger()/stop() on the message thread, mixInto() on the audio thread
    (lock- and allocation-free), muted while the host transport runs. */
class SplashSound
{
public:
    void prepare (double sampleRate)
    {
        if (sampleRate == fs && ! buf[0].empty()) return;
        fs = sampleRate;
        render();
        pos = (int) buf[0].size();
    }

    void trigger() noexcept { startReq.store (true); }
    void stop() noexcept    { stopReq.store (true); }

    template <typename S>
    void mixInto (S* const* ch, int numCh, int numSamples, bool allowed) noexcept
    {
        if (startReq.exchange (false)) { pos = 0; gain = allowed ? 1.0f : 0.0f; fadeOut = false; }
        if (stopReq.exchange (false))  fadeOut = true;
        const int len = (int) buf[0].size();
        if (pos >= len || numCh == 0) { fadeOut = false; return; }
        const float target = (allowed && ! fadeOut) ? 1.0f : 0.0f;
        const float step = 1.0f / (0.03f * (float) fs);
        for (int i = 0; i < numSamples && pos < len; ++i, ++pos)
        {
            gain = target > gain ? std::min (target, gain + step) : std::max (target, gain - step);
            if (gain <= 0.0f) { if (fadeOut) { pos = len; fadeOut = false; break; } continue; }
            ch[0][i] += (S) (buf[0][(size_t) pos] * gain);
            if (numCh > 1) ch[1][i] += (S) (buf[1][(size_t) pos] * gain);
        }
    }

    const std::vector<float>& channel (int c) const noexcept { return buf[c & 1]; }

private:
    struct Rng
    {
        uint32_t s = 0x2545f491u;
        float next() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s >> 8) * (1.0f / 8388608.0f) - 1.0f; }
    };
    /** TPT state-variable filter. */
    struct Svf
    {
        float g = 0, k = 1, ic1 = 0, ic2 = 0;
        void set (float hz, float q, float sr) noexcept { g = std::tan (3.14159265f * std::min (hz, 0.45f * sr) / sr); k = 1.0f / q; }
        float bp (float x) noexcept
        {
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
            return v1;
        }
        float hp (float x) noexcept
        {
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
            return x - k * v1 - v2;
        }
    };

    static float env (float t, float a, float d) noexcept { return t < 0 ? 0.0f : (t < a ? t / a : std::exp (-(t - a) / d)); }

    void render()
    {
        using namespace timeline;
        const float sr = (float) fs;
        const int n = (int) (end * sr) + 1;
        buf[0].assign ((size_t) n, 0.0f);
        buf[1].assign ((size_t) n, 0.0f);
        Rng rng;
        Svf relayBp, tickBp, shimL, shimR, clickHp, tingBp;
        relayBp.set (2600.0f, 3.0f, sr);
        tickBp.set (4200.0f, 4.0f, sr);
        clickHp.set (2500.0f, 0.7f, sr);
        tingBp.set (1850.0f, 30.0f, sr);
        const float twoPi = 6.2831853f;
        double ph[8] = {};
        float buzzPh = 0.0f;

        auto lightOn = [&] (float t)
        {
            for (int i = 0; i < 3; ++i)
                if (t >= flicker[i] && (flickerLen[i] == 0.0f || t < flicker[i] + flickerLen[i])) return 1.0f;
            return 0.0f;
        };

        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / sr;
            float l = 0.0f, r = 0.0f;
            const float noise = rng.next();
            const float master = t < fadeStart ? 1.0f : std::max (0.0f, 1.0f - (t - fadeStart) / (end - fadeStart));

            // mains relay: two contact bounces + chassis thump
            {
                const float e1 = env (t - relay, 0.0005f, 0.012f), e2 = 0.6f * env (t - relay - 0.009f, 0.0005f, 0.010f);
                const float c = relayBp.bp (noise * (e1 + e2)) * 1.6f + 0.35f * e1 * std::sin (twoPi * 120.0f * (t - relay));
                l += c * 0.8f; r += c;
            }
            // transformer hum (50 Hz series), fades in
            const float humEnv = std::min (1.0f, std::max (0.0f, t - relay) / 0.45f) * 0.010f;
            const float hum = std::sin (twoPi * 50.0f * t) * 0.5f + std::sin (twoPi * 100.0f * t) + 0.45f * std::sin (twoPi * 150.0f * t)
                            + 0.2f * std::sin (twoPi * 200.0f * t) + 0.1f * std::sin (twoPi * 300.0f * t);
            l += hum * humEnv; r += hum * humEnv;

            // light strikes: ballast tick + 100 Hz buzz while lit during the flicker phase
            {
                float e = 0.0f;
                for (int k = 0; k < 3; ++k) e += env (t - flicker[k], 0.0003f, 0.006f);
                const float tick = tickBp.bp (noise * e) * 1.2f;
                l += tick; r += tick * 0.9f;
            }
            const float buzzAmt = lightOn (t) * (t < lightFull ? 1.0f : std::max (0.0f, 1.0f - (t - lightFull) / 0.4f)) * 0.012f;
            buzzPh += 100.0f / sr;
            buzzPh -= std::floor (buzzPh);
            const float buzz = (buzzPh < 0.5f ? 1.0f : -1.0f) * buzzAmt + noise * buzzAmt * 0.3f;
            l += buzz; r += buzz;

            // glint shimmer: band-passed noise rising in pitch, panned with the light
            if (t > sweepStart - 0.1f && t < sweepEnd + 0.3f)
            {
                const float u = std::clamp ((t - sweepStart) / (sweepEnd - sweepStart), 0.0f, 1.0f);
                const float bell = std::sin (3.14159265f * std::clamp ((t - sweepStart + 0.1f) / (sweepEnd - sweepStart + 0.4f), 0.0f, 1.0f));
                const float f = 2500.0f * std::pow (3.6f, u);
                shimL.set (f, 6.0f, sr);
                shimR.set (f * 1.01f, 6.0f, sr);
                const float a = 0.05f * bell * bell;
                l += shimL.bp (noise) * a * (1.0f - u * 0.7f);
                r += shimR.bp (rng.next()) * a * (0.3f + u * 0.7f);
            }

            // valve warm-up bloom when the cross ignites
            if (t > ignite)
            {
                const float tb = t - ignite;
                const float a = std::min (1.0f, tb / 0.55f) * std::exp (-std::max (0.0f, tb - 0.8f) / 1.2f) * 0.055f;
                const float fr[] = { 55.0f, 110.0f, 164.81f, 220.0f, 329.63f };
                const float am[] = { 0.9f, 0.7f, 0.45f, 0.35f, 0.15f };
                float sL = 0.0f, sR = 0.0f;
                for (int k = 0; k < 5; ++k)
                {
                    const float drift = 1.0f + 0.0025f * std::sin (twoPi * (0.21f + 0.07f * (float) k) * tb);
                    ph[k] += (double) (fr[k] * drift / sr);
                    const float s = std::sin (twoPi * (float) (ph[k] - std::floor (ph[k])));
                    const float soft = std::tanh (1.6f * s) / std::tanh (1.6f); // tube-rounded
                    sL += soft * am[k] * (k & 1 ? 0.8f : 1.0f);
                    sR += soft * am[k] * (k & 1 ? 1.0f : 0.8f);
                }
                l += sL * a; r += sR * a;
                // sub thump with a pitch drop
                const float te = env (tb, 0.004f, 0.18f);
                ph[6] += (double) ((38.0f + 30.0f * std::exp (-tb * 25.0f)) / sr);
                const float thump = std::sin (twoPi * (float) (ph[6] - std::floor (ph[6]))) * te * 0.22f;
                l += thump; r += thump;
            }

            // pilot toggle click + spring ting
            {
                const float e = env (t - pilot, 0.0002f, 0.0025f);
                const float c = clickHp.hp (noise * e) * 0.9f;
                const float ting = tingBp.bp (noise * env (t - pilot, 0.0002f, 0.002f)) * 2.5f;
                l += c + ting * 0.6f; r += c * 0.8f + ting;
            }

            buf[0][(size_t) i] = l * master;
            buf[1][(size_t) i] = r * master;
        }

        // normalise to the series' splash level (~ -10 dBFS peak)
        float peak = 1.0e-9f;
        for (auto& b : buf) for (float v : b) peak = std::max (peak, std::abs (v));
        const float g = 0.32f / peak;
        for (auto& b : buf) for (float& v : b) v *= g;
    }

    double fs = 0.0;
    std::vector<float> buf[2];
    int pos = 0;
    float gain = 0.0f;
    bool fadeOut = false;
    std::atomic<bool> startReq { false }, stopReq { false };
};
} // namespace studio
