#pragma once
#include "Shade.h"

/** Signed-distance primitives and the sprite ray-marcher used for every 3D part of the Studio Series
    (knobs, screws, toggles, lamps, meter bezels). A part is a distance function in object-local panel
    coordinates (logical px, y down, z up out of the panel) plus a shading function. The marcher uses a real
    perspective camera in front of the panel centre, so parts on the left show their right flank and vice versa,
    computes soft key-light shadows and ambient occlusion from the SDF, and writes a premultiplied ARGB sprite:
    the part itself (opaque) and its shadow / contact occlusion on the panel (black with alpha). */
namespace sui
{
// ---- 2D
inline float sdCircle (float x, float y, float r) noexcept { return len2 (x, y) - r; }
inline float sdRoundRect (float x, float y, float hw, float hh, float r) noexcept
{
    const float qx = std::abs (x) - hw + r, qy = std::abs (y) - hh + r;
    return std::min (std::max (qx, qy), 0.0f) + len2 (std::max (qx, 0.0f), std::max (qy, 0.0f)) - r;
}
/** Capsule along -y from (0,0) radius r1 to (0,-h) radius r2 (iq's uneven capsule). */
inline float sdUnevenCapsule (float x, float y, float r1, float r2, float h) noexcept
{
    x = std::abs (x);
    y = -y;
    const float b = (r1 - r2) / h, a = std::sqrt (1.0f - b * b);
    const float k = x * (-b) + y * a;
    if (k < 0.0f) return len2 (x, y) - r1;
    if (k > a * h) return len2 (x, y - h) - r2;
    return x * a + y * b - r1;
}
inline float sdHexagon (float x, float y, float r) noexcept
{
    constexpr float kx = -0.866025404f, ky = 0.5f, kz = 0.577350269f;
    x = std::abs (x); y = std::abs (y);
    const float d = 2.0f * std::min (kx * x + ky * y, 0.0f);
    x -= d * kx; y -= d * ky;
    x -= std::clamp (x, -kz * r, kz * r);
    y -= r;
    return len2 (x, y) * (y > 0.0f ? 1.0f : -1.0f);
}

// ---- 3D
inline float smin (float a, float b, float k) noexcept
{
    const float h = clamp01 (0.5f + 0.5f * (b - a) / k);
    return mixf (b, a, h) - k * h * (1.0f - h);
}
inline float smax (float a, float b, float k) noexcept { return -smin (-a, -b, k); }

/** Extrudes a 2D distance d2 from z = 0 up to z = h with a rounded top edge of radius rb. */
inline float extrude (float d2, float z, float h, float rb) noexcept
{
    const float wx = d2 + rb, wy = z - h + rb;
    return std::min (std::max (wx, wy), 0.0f) + len2 (std::max (wx, 0.0f), std::max (wy, 0.0f)) - rb;
}
inline float sdSphere (V3 p, float r) noexcept { return length (p) - r; }
inline float sdCapsule (V3 p, V3 a, V3 b, float r) noexcept
{
    const V3 pa = p - a, ba = b - a;
    const float h = clamp01 (dot (pa, ba) / dot (ba, ba));
    return length (pa - ba * h) - r;
}
/** Cone with rounded ends between a (radius r1) and b (radius r2). */
inline float sdRoundCone (V3 p, V3 a, V3 b, float r1, float r2) noexcept
{
    const V3 ba = b - a;
    const float l2 = dot (ba, ba), rr = r1 - r2, a2 = l2 - rr * rr, il2 = 1.0f / l2;
    const V3 pa = p - a;
    const float y = dot (pa, ba), z = y - l2;
    const V3 xv = pa * l2 - ba * y;
    const float x2 = dot (xv, xv), y2 = y * y * l2, z2 = z * z * l2;
    const float k = (rr > 0.0f ? 1.0f : -1.0f) * rr * rr * x2;
    if ((z > 0.0f ? 1.0f : -1.0f) * a2 * z2 > k) return std::sqrt (x2 + z2) * il2 - r2;
    if ((y > 0.0f ? 1.0f : -1.0f) * a2 * y2 < k) return std::sqrt (x2 + y2) * il2 - r1;
    return (std::sqrt (x2 * a2 * il2) + y * rr) * il2 - r1;
}
inline V3 rotZ (V3 p, float ang) noexcept
{
    const float c = std::cos (ang), s = std::sin (ang);
    return { c * p.x - s * p.y, s * p.x + c * p.y, p.z };
}

//==============================================================================
/** Result of a part's shading function. `shadowOnly` turns the hit into a shadow catcher
    (e.g. a recessed meter face that is drawn separately but must receive the bezel's shadow). */
struct ShadeOut
{
    V3 c {};
    bool shadowOnly = false;
};

struct SpriteSpec
{
    float objX = 0, objY = 0;                     // part centre in panel coordinates (logical px)
    float left = 40, top = 40, right = 40, bottom = 40; // sprite extents around the centre
    float maxZ = 30;                              // top of the bounding slab
    float scale = 1;                              // render px per logical px
    V3 camera { 640, 177, 2600 };                 // camera in panel coordinates
    bool fast = false;                            // no AA / AO, coarser shadows (used while dragging)
    float shadowStrength = 0.78f;
    float floorZ = 0.0f;                          // panel plane height
};

struct Sprite
{
    juce::Image img;
    float x = 0, y = 0;    // logical top-left (aligned to the render pixel grid)
    float scale = 1;
    bool valid() const noexcept { return img.isValid(); }
};

/** Ray-marches a part. dist(V3 local) -> float, shadeFn(V3 local, V3 n, V3 v, float shadow, float ao) -> ShadeOut.
    hole(x, y) -> true where the panel plane is cut away (the ray continues below z = floorZ). */
template <typename Dist, typename ShadeFn, typename Hole>
Sprite renderSdf (const SpriteSpec& s, const Dist& dist, const ShadeFn& shadeFn, const Hole& hole)
{
    Sprite out;
    out.scale = s.scale;
    const int x0 = (int) std::floor ((s.objX - s.left) * s.scale), y0 = (int) std::floor ((s.objY - s.top) * s.scale);
    const int x1 = (int) std::ceil ((s.objX + s.right) * s.scale), y1 = (int) std::ceil ((s.objY + s.bottom) * s.scale);
    const int w = std::max (1, x1 - x0), h = std::max (1, y1 - y0);
    out.x = (float) x0 / s.scale;
    out.y = (float) y0 / s.scale;
    out.img = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());

    const V3 cam = s.camera - V3 (s.objX, s.objY, 0.0f);
    const auto& R = rig();
    const float eps = 0.18f / s.scale;
    const float slabTop = s.maxZ + 0.5f;

    auto softShadow = [&] (V3 ro, V3 rd) -> float
    {
        float res = 1.0f, t = 0.15f;
        const float tmax = (slabTop - ro.z) / std::max (0.05f, rd.z);
        const int steps = s.fast ? 18 : 40;
        for (int i = 0; i < steps && t < tmax; ++i)
        {
            const float d = dist (ro + rd * t);
            res = std::min (res, R.keySoftness * d / t);
            if (res < 0.002f) return 0.0f;
            t += std::clamp (d, 0.12f, s.maxZ * 0.2f);
        }
        return smooth (0.0f, 1.0f, res);
    };

    auto ambientOcc = [&] (V3 p, V3 n) -> float
    {
        if (s.fast) return 1.0f;
        const float step = std::max (0.6f, s.maxZ * 0.07f);
        float occ = 0.0f, wgt = 1.0f;
        for (int i = 1; i <= 5; ++i)
        {
            const float hh = step * (float) i;
            occ += (hh - dist (p + n * hh)) / hh * wgt;
            wgt *= 0.62f;
        }
        return clamp01 (1.0f - occ * 0.55f);
    };

    auto normalAt = [&] (V3 p) -> V3
    {
        const float e = 0.03f;
        const V3 k1 (1, -1, -1), k2 (-1, -1, 1), k3 (-1, 1, -1), k4 (1, 1, 1);
        return normalize (k1 * dist (p + k1 * e) + k2 * dist (p + k2 * e) + k3 * dist (p + k3 * e) + k4 * dist (p + k4 * e));
    };

    struct Px { float r = 0, g = 0, b = 0, a = 0; uint8_t kind = 0; }; // premultiplied, kind 0 floor/none, 1 part

    auto sample = [&] (float lx, float ly) -> Px
    {
        const V3 P (lx, ly, s.floorZ);
        const V3 d = normalize (P - cam);
        float t = (cam.z - slabTop) / -d.z;
        const float tFloor = (cam.z - s.floorZ) / -d.z;
        const float tLimit = tFloor + (s.maxZ + 400.0f) / -d.z; // through holes, far below the panel
        bool hitPart = false;
        V3 p;
        for (int i = 0; i < 160; ++i)
        {
            p = cam + d * t;
            if (t >= tFloor && ! hole (p.x, p.y))
            {
                p = cam + d * tFloor;
                break;
            }
            const float dd = dist (p);
            if (dd < eps) { hitPart = true; break; }
            t += std::max (dd * 0.9f, eps * 0.5f);
            if (t > tLimit) return {};
        }

        if (! hitPart)
        {
            if (hole (p.x, p.y)) return {};
            const V3 n (0, 0, 1);
            const float sh = softShadow (p + n * 0.05f, R.key);
            const float ao = ambientOcc (p, n);
            const float dark = clamp01 (1.0f - (0.64f * sh + 0.36f) * (0.35f + 0.65f * ao)) * s.shadowStrength;
            return { 0, 0, 0, dark, 0 };
        }

        const V3 n = normalAt (p);
        const V3 v = -d;
        const float sh = softShadow (p + n * 0.08f, R.key);
        const float ao = ambientOcc (p, n);
        const ShadeOut so = shadeFn (p, n, v, sh, ao);
        if (so.shadowOnly)
        {
            const float dark = clamp01 (1.0f - (0.64f * sh + 0.36f) * (0.35f + 0.65f * ao)) * s.shadowStrength;
            return { 0, 0, 0, dark, 0 };
        }
        const auto c8 = toSrgb8 (so.c, R.exposure);
        return { c8.r / 255.0f, c8.g / 255.0f, c8.b / 255.0f, 1.0f, 1 };
    };

    std::vector<Px> buf ((size_t) (w * h));
    const float inv = 1.0f / s.scale;
    parallelRows (h, [&] (int y)
    {
        for (int x = 0; x < w; ++x)
            buf[(size_t) (y * w + x)] = sample (((float) (x0 + x) + 0.5f) * inv - s.objX, ((float) (y0 + y) + 0.5f) * inv - s.objY);
    });

    std::vector<Px> outPx = buf;
    if (! s.fast)
    {
        // supersample silhouettes (4 extra rotated-grid samples where a neighbour differs)
        parallelRows (h, [&] (int y)
        {
            for (int x = 0; x < w; ++x)
            {
                const auto& c = buf[(size_t) (y * w + x)];
                bool edge = false;
                for (auto [dx, dy] : { std::pair { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } })
                {
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                    if (buf[(size_t) (ny * w + nx)].kind != c.kind) { edge = true; break; }
                }
                if (! edge) continue;
                Px acc;
                constexpr float off[4][2] = { { -0.125f, -0.375f }, { 0.375f, -0.125f }, { 0.125f, 0.375f }, { -0.375f, 0.125f } };
                for (auto& o : off)
                {
                    const Px sp = sample (((float) (x0 + x) + 0.5f + o[0]) * inv - s.objX, ((float) (y0 + y) + 0.5f + o[1]) * inv - s.objY);
                    acc.r += sp.r * sp.a; acc.g += sp.g * sp.a; acc.b += sp.b * sp.a; acc.a += sp.a;
                }
                acc.r += c.r * c.a; acc.g += c.g * c.a; acc.b += c.b * c.a; acc.a += c.a;
                const float ia = acc.a > 0.0f ? 1.0f / acc.a : 0.0f;
                outPx[(size_t) (y * w + x)] = { acc.r * ia, acc.g * ia, acc.b * ia, acc.a * 0.2f, 1 };
            }
        });
    }

    juce::Image::BitmapData bd (out.img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const auto& c = outPx[(size_t) (y * w + x)];
            putPixel (bd, x, y, c.r, c.g, c.b, c.a);
        }
    return out;
}

/** Overload without panel holes. */
template <typename Dist, typename ShadeFn>
Sprite renderSdf (const SpriteSpec& s, const Dist& dist, const ShadeFn& shadeFn)
{
    return renderSdf (s, dist, shadeFn, [] (float, float) { return false; });
}
} // namespace sui
