#pragma once
#include "LichCore.h"
#include <memory>
#include <functional>

namespace sdsp::lich
{
/** Factory wavetables of Lich, generated (no sample assets). Function tables are rendered 8x oversampled and
    band limited through an FFT (harmonics 1..1023), additive tables are built from their spectra. Every frame is
    normalised on its own, so scanning does not change the loudness. */
namespace factory
{
inline const char* const names[] = { "BASIC SHAPES", "PULSE WIDTH", "HARMONIC SWEEP", "VOWELS", "SYNC SWEEP",
                                     "FOLDER", "BELLS", "GROWL", "DIGITAL", "CHOIR", "GRAVE", "SPECTRAL COMB", "SINE" };
inline constexpr int count = 13;

namespace detail
{
    inline float rnd (uint32_t& s) noexcept
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (float) (s >> 8) * (1.0f / 16777216.0f);
    }

    /** fn (t = frame 0..1, p = phase 0..1) -> sample. */
    inline void fromFunction (Wavetable& w, int frames, const std::function<float (float, float)>& fn)
    {
        constexpr int ovs = 8, N = frameLen * ovs;
        static const Fft big (N);
        w.resize (frames);
        std::vector<float> r ((size_t) N), i ((size_t) N);
        for (int f = 0; f < frames; ++f)
        {
            const float t = frames > 1 ? (float) f / (float) (frames - 1) : 0.0f;
            for (int n = 0; n < N; ++n) { r[(size_t) n] = fn (t, (float) n / (float) N); i[(size_t) n] = 0.0f; }
            big.transform (r.data(), i.data(), N, false);
            for (int h = 1; h <= maxHarm; ++h)
                w.setHarm (f, h, 2.0f * r[(size_t) h] / (float) N, 2.0f * i[(size_t) h] / (float) N);
        }
    }

    /** fn (t, h, &mag, &phase): sine-phase partials by default. */
    inline void fromSpectrum (Wavetable& w, int frames, const std::function<void (float, int, float&, float&)>& fn)
    {
        w.resize (frames);
        for (int f = 0; f < frames; ++f)
        {
            const float t = frames > 1 ? (float) f / (float) (frames - 1) : 0.0f;
            for (int h = 1; h <= maxHarm; ++h)
            {
                float m = 0.0f, p = -0.5f * pi;
                fn (t, h, m, p);
                w.setPolar (f, h, m, p);
            }
        }
    }

    inline void finish (Wavetable& w, const Fft& fft)
    {
        for (int f = 0; f < w.frames; ++f) w.synthFrame (f, fft);
        w.normaliseFrames (0.9f);
        w.updateTopHarm();
    }

    /** Formant gain of vowel position v (0..4 = A E I O U) at frequency hz. */
    inline float vowelGain (float v, float hz) noexcept
    {
        static constexpr float F[5][3] = { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 280, 2250, 2950 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
        static constexpr float A[5][3] = { { 1.0f, 0.5f, 0.25f }, { 1.0f, 0.45f, 0.3f }, { 1.0f, 0.3f, 0.3f }, { 1.0f, 0.55f, 0.12f }, { 1.0f, 0.4f, 0.1f } };
        const int i0 = std::min (3, (int) v);
        const float fr = v - (float) i0;
        float g = 0.02f;
        for (int b = 0; b < 3; ++b)
        {
            const float fc = F[i0][b] + (F[i0 + 1][b] - F[i0][b]) * fr;
            const float a = A[i0][b] + (A[i0 + 1][b] - A[i0][b]) * fr;
            const float d = std::log2 (hz / fc) * (b == 0 ? 3.2f : 4.5f);
            g += a * std::exp (-d * d);
        }
        return g;
    }
} // namespace detail

inline std::shared_ptr<Wavetable> make (int index)
{
    using namespace detail;
    static const Fft fft (frameLen);
    auto w = std::make_shared<Wavetable>();
    index = std::clamp (index, 0, count - 1);
    switch (index)
    {
        case 0: // sine -> triangle -> saw -> square
            fromSpectrum (*w, 64, [] (float t, int h, float& m, float& p)
            {
                const float hf = (float) h;
                const float sine = h == 1 ? 1.0f : 0.0f;
                const float tri = (h & 1) ? 8.0f / (pi * pi) / (hf * hf) * (((h - 1) / 2) & 1 ? -1.0f : 1.0f) : 0.0f;
                const float saw = 2.0f / (pi * hf);
                const float sqr = (h & 1) ? 4.0f / (pi * hf) : 0.0f;
                const float x = t * 3.0f;
                float b;
                if (x < 1.0f) b = sine + (tri - sine) * x;
                else if (x < 2.0f) b = tri + (saw - tri) * (x - 1.0f);
                else b = saw + (sqr - saw) * (x - 2.0f);
                m = std::abs (b);
                p = b < 0.0f ? 0.5f * pi : -0.5f * pi;
            });
            break;
        case 1: // pulse width 50 % -> 3 %
            fromFunction (*w, 64, [] (float t, float p) { return p < 0.5f - 0.47f * t ? 1.0f : -1.0f; });
            break;
        case 2: // harmonics enter one by one
            fromSpectrum (*w, 64, [] (float t, int h, float& m, float&)
            {
                const float n = 1.0f + t * 63.0f;
                m = std::clamp (n - (float) h + 1.0f, 0.0f, 1.0f) / std::sqrt ((float) h);
            });
            break;
        case 3: // A E I O U on a 110 Hz saw
            fromSpectrum (*w, 64, [] (float t, int h, float& m, float&)
            {
                const float hz = 110.0f * (float) h;
                m = hz < 9000.0f ? vowelGain (t * 4.0f, hz) / (float) h * 2.0f : 0.0f;
            });
            break;
        case 4: // hard sync, slave ratio 1 -> 8
            fromFunction (*w, 64, [] (float t, float p)
            {
                const float q = p * (1.0f + 7.0f * t * t);
                return (1.0f - 2.0f * (q - std::floor (q))) * (1.0f - p * 0.3f);
            });
            break;
        case 5: // sine through a wavefolder
            fromFunction (*w, 64, [] (float t, float p)
            {
                float x = std::sin (twoPi * p) * (1.0f + 6.0f * t) + 0.3f * t * std::sin (2.0f * twoPi * p);
                float u = (x + 1.0f) * 0.25f;
                u -= std::floor (u);
                return u < 0.5f ? 4.0f * u - 1.0f : 3.0f - 4.0f * u;
            });
            break;
        case 6: // struck metal: sparse partials with their own decays
            fromSpectrum (*w, 64, [] (float t, int h, float& m, float& p)
            {
                static constexpr int part[] = { 1, 3, 5, 7, 9, 12, 16, 21, 27, 33, 41, 50 };
                for (int k = 0; k < 12; ++k)
                    if (part[k] == h)
                    {
                        m = (k == 0 ? 0.6f : 1.0f / std::sqrt ((float) k + 1.0f)) * std::exp (-t * (0.3f + 0.55f * (float) k));
                        p = (float) k * 1.7f;
                    }
            });
            break;
        case 7: // resonant peak sweeping through a saw
            fromSpectrum (*w, 64, [] (float t, int h, float& m, float&)
            {
                const float r = 2.0f * std::pow (24.0f, t);
                const float d = std::log2 ((float) h / r);
                m = (1.0f + 7.0f * std::exp (-d * d * 6.0f)) / (float) h * (h < 400 ? 1.0f : 0.0f);
            });
            break;
        case 8: // eight random spectra, crossfaded
        {
            std::vector<float> key (8 * 96);
            uint32_t s = 0x51ed27u;
            for (int k = 0; k < 8; ++k)
                for (int h = 1; h < 96; ++h)
                    key[(size_t) (k * 96 + h)] = rnd (s) < 0.35f ? rnd (s) / std::pow ((float) h, 0.6f) : 0.0f;
            fromSpectrum (*w, 64, [key] (float t, int h, float& m, float&)
            {
                if (h >= 96) return;
                const float x = t * 7.0f;
                const int k = std::min (6, (int) x);
                const float f = x - (float) k;
                m = key[(size_t) (k * 96 + h)] * (1.0f - f) + key[(size_t) ((k + 1) * 96 + h)] * f;
                if (h == 1) m = std::max (m, 0.3f);
            });
            break;
        }
        case 9: // aah -> ooh choir, breathy phases
            fromSpectrum (*w, 64, [] (float t, int h, float& m, float& p)
            {
                const float hz = 196.0f * (float) h;
                const float v = t < 0.5f ? t * 2.0f * 1.0f : 1.0f + (t - 0.5f) * 2.0f * 2.0f; // A -> E -> O
                const float vv = v < 1.0f ? v : (v < 2.0f ? 1.0f + (v - 1.0f) * 2.0f : 3.0f);
                m = hz < 7000.0f ? vowelGain (vv, hz) / std::pow ((float) h, 0.7f) : 0.0f;
                uint32_t s = (uint32_t) h * 2654435761u;
                p = rnd (s) * twoPi * 0.5f;
            });
            break;
        case 10: // stepped bone: the sine loses its samples and levels
            fromFunction (*w, 64, [] (float t, float p)
            {
                const float steps = std::exp2 (6.0f - 4.5f * t);
                const float q = std::floor (p * steps) / steps;
                const float lv = std::exp2 (5.0f - 4.0f * t);
                return std::round (std::sin (twoPi * (q + 0.5f / steps)) * lv) / lv;
            });
            break;
        case 11: // a saw with moving comb teeth
            fromSpectrum (*w, 64, [] (float t, int h, float& m, float&)
            {
                const float period = 2.0f + t * 10.0f;
                m = (0.55f + 0.45f * std::cos (twoPi * (float) (h - 1) / period)) / (float) h;
            });
            break;
        default:
            fromSpectrum (*w, 1, [] (float, int h, float& m, float&) { m = h == 1 ? 1.0f : 0.0f; });
            break;
    }
    finish (*w, fft);
    w->name = names[index];
    w->factory = index;
    return w;
}
} // namespace factory
} // namespace sdsp::lich
