#pragma once
#include <juce_graphics/juce_graphics.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

/** Studio Series render core: vector math, noise, one shared light rig, a small PBR-ish shading model,
    tone mapping and a parallel row loop. Everything photoreal in shared/studioui is shaded through here,
    so all parts of all Studio plugins sit in the same light.

    Coordinates: panel space in logical pixels, x right, y DOWN, z out of the panel towards the viewer. */
namespace sui
{
struct V3
{
    float x = 0.0f, y = 0.0f, z = 0.0f;
    constexpr V3() = default;
    constexpr V3 (float a, float b, float c) : x (a), y (b), z (c) {}
    constexpr explicit V3 (float v) : x (v), y (v), z (v) {}
    V3 operator+ (V3 o) const noexcept { return { x + o.x, y + o.y, z + o.z }; }
    V3 operator- (V3 o) const noexcept { return { x - o.x, y - o.y, z - o.z }; }
    V3 operator* (float s) const noexcept { return { x * s, y * s, z * s }; }
    V3 operator* (V3 o) const noexcept { return { x * o.x, y * o.y, z * o.z }; }
    V3 operator- () const noexcept { return { -x, -y, -z }; }
    V3& operator+= (V3 o) noexcept { x += o.x; y += o.y; z += o.z; return *this; }
    V3& operator*= (float s) noexcept { x *= s; y *= s; z *= s; return *this; }
};

inline float dot (V3 a, V3 b) noexcept { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length (V3 a) noexcept { return std::sqrt (dot (a, a)); }
inline V3 normalize (V3 a) noexcept { const float l = length (a); return l > 1.0e-12f ? a * (1.0f / l) : V3 (0, 0, 1); }
inline V3 mix (V3 a, V3 b, float t) noexcept { return a + (b - a) * t; }
inline V3 reflect (V3 i, V3 n) noexcept { return i - n * (2.0f * dot (n, i)); }
inline float clamp01 (float v) noexcept { return std::clamp (v, 0.0f, 1.0f); }
inline float mixf (float a, float b, float t) noexcept { return a + (b - a) * t; }
inline float smooth (float e0, float e1, float x) noexcept
{
    const float t = clamp01 ((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}
inline float len2 (float x, float y) noexcept { return std::sqrt (x * x + y * y); }

//==============================================================================
// noise
inline uint32_t hashU (int x, int y, uint32_t seed) noexcept
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float hash01 (int x, int y, uint32_t seed = 0) noexcept { return (float) (hashU (x, y, seed) >> 8) * (1.0f / 16777216.0f); }

/** Value noise in [0,1) with quintic interpolation. */
inline float vnoise (float x, float y, uint32_t seed = 0) noexcept
{
    const float fx = std::floor (x), fy = std::floor (y);
    const int ix = (int) fx, iy = (int) fy;
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * tx * (tx * (tx * 6.0f - 15.0f) + 10.0f);
    ty = ty * ty * ty * (ty * (ty * 6.0f - 15.0f) + 10.0f);
    const float a = hash01 (ix, iy, seed), b = hash01 (ix + 1, iy, seed);
    const float c = hash01 (ix, iy + 1, seed), d = hash01 (ix + 1, iy + 1, seed);
    return mixf (mixf (a, b, tx), mixf (c, d, tx), ty);
}

/** Fractal value noise, roughly in [0,1). */
inline float fbm (float x, float y, int octaves, uint32_t seed = 0) noexcept
{
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int o = 0; o < octaves; ++o)
    {
        sum += vnoise (x, y, seed + (uint32_t) o * 101u) * amp;
        norm += amp;
        x = x * 2.03f + 17.1f;
        y = y * 2.03f - 9.7f;
        amp *= 0.5f;
    }
    return sum / norm;
}

//==============================================================================
// colour
inline float srgbToLinear (float c) noexcept { return c <= 0.04045f ? c / 12.92f : std::pow ((c + 0.055f) / 1.055f, 2.4f); }
inline V3 hexLin (uint32_t rgb) noexcept
{
    return { srgbToLinear ((float) ((rgb >> 16) & 255) / 255.0f), srgbToLinear ((float) ((rgb >> 8) & 255) / 255.0f),
             srgbToLinear ((float) (rgb & 255) / 255.0f) };
}

/** ACES filmic fit (Narkowicz) + sRGB encode -> 0..1. */
inline float toneOut (float x) noexcept
{
    x = std::max (0.0f, x);
    x = (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f);
    x = clamp01 (x);
    return x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow (x, 1.0f / 2.4f) - 0.055f;
}

/** Linear radiance -> 8-bit sRGB (exposure applied). */
struct Rgb8 { uint8_t r, g, b; };
inline Rgb8 toSrgb8 (V3 c, float exposure = 1.0f) noexcept
{
    auto q = [] (float v) { return (uint8_t) std::lround (toneOut (v) * 255.0f); };
    return { q (c.x * exposure), q (c.y * exposure), q (c.z * exposure) };
}

/** Fast linear -> 8-bit sRGB (tone mapped) via a 4096-entry table on a sqrt axis (0..16 linear). For per-frame
    per-pixel shading (splash), where three std::pow per pixel would cost too much. */
struct ToneLut
{
    std::array<uint8_t, 4096> t {};
    ToneLut()
    {
        for (int i = 0; i < 4096; ++i)
        {
            const float u = (float) i / 4095.0f;
            t[(size_t) i] = (uint8_t) std::lround (toneOut (u * u * 16.0f) * 255.0f);
        }
    }
    uint8_t operator() (float x) const noexcept
    {
        const float u = std::sqrt (std::clamp (x * (1.0f / 16.0f), 0.0f, 1.0f));
        return t[(size_t) (u * 4095.0f + 0.5f)];
    }
};
inline const ToneLut& toneLut() { static const ToneLut l; return l; }

/** Writes a premultiplied ARGB pixel. */
inline void putPixel (juce::Image::BitmapData& bd, int x, int y, float r, float g, float b, float a) noexcept
{
    auto* p = reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (x, y));
    auto u = [] (float v) { return (juce::uint8) std::clamp ((int) std::lround (v * 255.0f), 0, 255); };
    a = clamp01 (a);
    p->setARGB (u (a), u (r * a), u (g * a), u (b * a));
}

//==============================================================================
// light rig (shared by every Studio part)
struct Rig
{
    V3 key      = normalize ({ -0.28f, -0.62f, 1.0f });   // large softbox above the rack, slightly left
    V3 keyCol   = V3 (0.80f, 0.77f, 0.71f);
    V3 fill     = normalize ({ 0.75f, -0.15f, 0.65f });   // dim cool fill from the right
    V3 fillCol  = V3 (0.10f, 0.11f, 0.13f);
    V3 ambient  = V3 (0.20f, 0.20f, 0.215f);
    float exposure = 1.25f;
    float keySoftness = 7.0f;                             // soft shadow sharpness (higher = harder)
};
inline const Rig& rig() noexcept { static const Rig r; return r; }

/** Studio environment seen in reflections: an overhead softbox, a strip light on the right, dark walls, darker floor.
    `rough` widens the light edges (cheap blurred reflection). Direction is normalised, y down. */
inline V3 environment (V3 d, float rough) noexcept
{
    const float w = 0.06f + rough * 0.5f;
    V3 c = mix (V3 (0.025f, 0.025f, 0.028f), V3 (0.12f, 0.12f, 0.13f), smooth (0.6f, -0.4f, d.y)); // floor -> walls -> ceiling
    // overhead softbox
    const float box = smooth (-0.18f + w, -0.18f - w, d.y) * smooth (0.62f + w, 0.62f - w, std::abs (d.x + 0.12f))
                    * smooth (-0.15f - w, 0.15f + w, d.z);
    c += V3 (3.4f, 3.3f, 3.1f) * box * (1.0f - rough * 0.55f);
    // vertical strip on the right
    const float strip = smooth (0.55f - w, 0.72f + w, d.x) * smooth (0.55f + w, 0.25f - w, std::abs (d.y + 0.1f));
    c += V3 (1.0f, 1.05f, 1.15f) * strip * (1.0f - rough * 0.6f);
    return c;
}

/** Surface material. Linear albedo. */
struct Mat
{
    V3 albedo { 0.5f };
    float metal = 0.0f;      // 0 dielectric .. 1 metal
    float rough = 0.5f;      // perceptual roughness 0..1
    float f0 = 0.04f;        // dielectric reflectance at normal incidence
    V3 emit {};              // emitted radiance (lamps)
    float specOcc = 1.0f;    // extra specular occlusion (grime, cavities)
};

/** Shades a surface point. n, v normalised (v = towards the viewer). shadow 0..1 (key light visibility), ao 0..1. */
inline V3 shade (const Mat& m, V3 n, V3 v, float shadow, float ao) noexcept
{
    const auto& R = rig();
    const float a = std::max (0.02f, m.rough * m.rough), a2 = a * a;
    const float nv = std::max (1.0e-3f, dot (n, v));
    const V3 F0 = mix (V3 (m.f0), m.albedo, m.metal);
    const V3 diffAlb = m.albedo * (1.0f - m.metal);

    auto direct = [&] (V3 l, V3 col, float vis) -> V3
    {
        const float nl = dot (n, l);
        if (nl <= 0.0f || vis <= 0.0f) return {};
        const V3 h = normalize (l + v);
        const float nh = std::max (0.0f, dot (n, h)), vh = std::max (0.0f, dot (v, h));
        const float dd = nh * nh * (a2 - 1.0f) + 1.0f;
        const float D = a2 / (3.14159265f * dd * dd);
        const float k = a * 0.5f;
        const float G = (nl / (nl * (1.0f - k) + k)) * (nv / (nv * (1.0f - k) + k));
        const float fw = std::pow (1.0f - vh, 5.0f);
        const V3 F = F0 + (V3 (1.0f) - F0) * fw;
        const V3 spec = F * (D * G / (4.0f * nl * nv + 1.0e-4f));
        return (diffAlb + spec * 3.14159265f) * col * (nl * vis);
    };

    V3 c = direct (R.key, R.keyCol, shadow) + direct (R.fill, R.fillCol, 1.0f);
    // hemispherical ambient (sky from above)
    const float hemi = 0.55f + 0.45f * clamp01 (-n.y * 0.7f + n.z * 0.5f);
    c += diffAlb * R.ambient * (hemi * ao);
    // environment reflection
    const V3 r = reflect (-v, n);
    const float fr = std::pow (1.0f - nv, 5.0f);
    const V3 Fe = F0 + (V3 (std::max (1.0f - m.rough, m.f0)) - F0) * fr;
    c += environment (r, m.rough) * Fe * (ao * m.specOcc * mixf (1.0f, 0.25f + 0.75f * shadow, 0.5f));
    return c + m.emit;
}

//==============================================================================
/** Runs fn(row) for rows [0, n) on all cores. */
template <typename Fn>
void parallelRows (int n, Fn&& fn)
{
    const int threads = std::clamp ((int) std::thread::hardware_concurrency() / 2, 1, 6); // leave cores to the host's audio threads
    if (n < 32 || threads == 1) { for (int y = 0; y < n; ++y) fn (y); return; }
    std::vector<std::thread> pool;
    pool.reserve ((size_t) threads);
    std::atomic<int> next { 0 };
    for (int t = 0; t < threads; ++t)
        pool.emplace_back ([&] { for (int y; (y = next.fetch_add (1)) < n;) fn (y); });
    for (auto& th : pool) th.join();
}

/** Separable box blur of an ARGB image (all channels), `passes` x radius r (3 passes ~ gaussian). */
inline void boxBlur (juce::Image& img, int r, int passes = 3)
{
    if (r <= 0) return;
    const int w = img.getWidth(), h = img.getHeight();
    std::vector<float> buf ((size_t) (w * h * 4));
    {
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const auto* p = reinterpret_cast<const juce::PixelARGB*> (bd.getPixelPointer (x, y));
                float* o = &buf[(size_t) ((y * w + x) * 4)];
                o[0] = p->getAlpha(); o[1] = p->getRed(); o[2] = p->getGreen(); o[3] = p->getBlue();
            }
    }
    std::vector<float> tmp (buf.size());
    auto pass = [&] (bool horiz)
    {
        const int n = horiz ? w : h, lines = horiz ? h : w;
        const float inv = 1.0f / (float) (2 * r + 1);
        for (int l = 0; l < lines; ++l)
            for (int c = 0; c < 4; ++c)
            {
                auto at = [&] (int i) -> float& { i = std::clamp (i, 0, n - 1); return buf[(size_t) (((horiz ? l * w + i : i * w + l) * 4) + c)]; };
                float acc = 0.0f;
                for (int i = -r; i <= r; ++i) acc += at (i);
                for (int i = 0; i < n; ++i)
                {
                    tmp[(size_t) (((horiz ? l * w + i : i * w + l) * 4) + c)] = acc * inv;
                    acc += at (i + r + 1) - at (i - r);
                }
            }
        std::swap (buf, tmp);
    };
    for (int p = 0; p < passes; ++p) { pass (true); pass (false); }
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const float* o = &buf[(size_t) ((y * w + x) * 4)];
            auto u = [] (float v) { return (juce::uint8) std::clamp ((int) std::lround (v), 0, 255); };
            reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (x, y))->setARGB (u (o[0]), u (o[1]), u (o[2]), u (o[3]));
        }
}
} // namespace sui
