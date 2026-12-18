#pragma once
#include "Sdf.h"
#include <map>

/** The Studio Series parts library: every part is a distance function + material, rendered by sui::renderSdf.
    Sizes are in logical panel pixels (1280 px = 19", i.e. 2.652 px per mm). */
namespace sui
{
namespace mats
{
inline Mat bakelite (float n = 0.5f) { Mat m; m.albedo = V3 (0.020f + 0.006f * n); m.rough = 0.24f + 0.08f * n; m.f0 = 0.045f; return m; }
inline Mat ivoryPaint() { Mat m; m.albedo = hexLin (0xe8e0cc); m.rough = 0.42f; return m; }
inline Mat chrome (float n = 0.5f) { Mat m; m.albedo = V3 (0.92f, 0.92f, 0.94f); m.metal = 1.0f; m.rough = 0.07f + 0.06f * n; return m; }
inline Mat nickel (float n = 0.5f) { Mat m; m.albedo = V3 (0.78f, 0.75f, 0.70f); m.metal = 1.0f; m.rough = 0.22f + 0.08f * n; return m; }
inline Mat blackOxide (float n = 0.5f) { Mat m; m.albedo = V3 (0.055f, 0.055f, 0.06f); m.metal = 0.85f; m.rough = 0.36f + 0.1f * n; return m; }
inline Mat satinBlack (float n = 0.5f) { Mat m; m.albedo = V3 (0.028f); m.rough = 0.44f + 0.08f * n; m.f0 = 0.04f; return m; }
inline Mat nylon() { Mat m; m.albedo = hexLin (0x1a1a1c); m.rough = 0.5f; return m; }
} // namespace mats

/** Black bakelite pointer knob ("chicken head" on a ribbed skirt) with an ivory line on the fin.
    angle: radians, 0 = pointing up, clockwise positive. R = skirt radius. */
struct PointerKnob
{
    float R = 40.0f, angle = 0.0f;
    float tipLen = 1.32f;      // fin tip distance (x R)
    float finHeight = 1.05f;   // x R

    float skirtH() const noexcept { return 0.42f * R; }
    float maxZ() const noexcept { return finHeight * R + 1.0f; }
    float reach() const noexcept { return std::max (1.1f, tipLen + 0.15f) * R; }

    float dist (V3 p) const noexcept
    {
        const float rr = len2 (p.x, p.y);
        const float bound = std::max (rr - reach() - 1.0f, p.z - maxZ());
        if (bound > 0.8f * R + 6.0f) return bound; // far away: a lower bound is enough (keeps AO / shadows exact nearby)
        const V3 q = rotZ (p, -angle);
        // skirt: tapered, ribbed
        const float hs = skirtH();
        float d2 = rr - R * (1.0f - 0.06f * clamp01 (q.z / hs));
        if (rr > 0.8f * R) d2 += 0.012f * R * std::cos (std::atan2 (q.y, q.x) * 36.0f) * smooth (0.75f * hs, 0.3f * hs, q.z);
        const float skirt = extrude (d2, q.z, hs, 0.11f * R);
        const float flange = extrude (rr - 1.07f * R, q.z, 0.07f * R, 0.03f * R);
        // fin: uneven capsule from the tail (+y) to the tip (-y), drafted sides, top sloping towards the tip
        const float tailY = 0.46f * R, tipY = -tipLen * R;
        float f2 = sdUnevenCapsule (q.x, q.y - tailY, 0.36f * R, 0.12f * R, tailY - tipY) + 0.07f * q.z;
        const float tTip = clamp01 (-q.y / (tipLen * R)), tTail = clamp01 (q.y / (0.8f * R));
        const float hf = R * (finHeight - 0.32f * tTip * tTip - 0.14f * tTail);
        const float fin = extrude (f2, q.z, hf, 0.24f * R);
        return smin (std::min (skirt, flange), fin, 0.08f * R);
    }

    ShadeOut shade (V3 p, V3 n, V3 v, float sh, float ao) const noexcept
    {
        const V3 q = rotZ (p, -angle);
        const float tTip = clamp01 (-q.y / (tipLen * R));
        const float hf = R * (finHeight - 0.32f * tTip * tTip);
        const float aaW = 0.6f;
        float line = smooth (0.05f * R + aaW, 0.05f * R - aaW, std::abs (q.x)) * smooth (0.02f * R, 0.12f * R, -q.y)
                   * smooth (hf - 0.09f * R, hf - 0.03f * R, q.z);
        // the line continues down the front of the tip
        line = std::max (line, smooth (0.05f * R + aaW, 0.05f * R - aaW, std::abs (q.x)) * smooth (-tipLen * R + 0.05f * R, -tipLen * R - 0.02f * R, q.y)
                               * smooth (0.45f * R, 0.6f * R, q.z));
        const float nz = fbm (q.x * 0.35f + 11.0f, q.y * 0.35f + q.z * 0.3f, 3, 7u);
        Mat m = mats::bakelite (nz);
        if (line > 0.0f)
        {
            const Mat w = mats::ivoryPaint();
            m.albedo = mix (m.albedo, w.albedo, line);
            m.rough = mixf (m.rough, w.rough, line);
        }
        return { sui::shade (m, n, v, sh, ao) };
    }
};

/** Phillips pan-head screw (black oxide or chrome). */
struct PanScrew
{
    float r = 6.0f, crossAngle = 0.4f;
    bool chrome = false;
    float maxZ() const noexcept { return 0.42f * r + 0.5f; }
    float dist (V3 p) const noexcept
    {
        const float rr = len2 (p.x, p.y);
        if (rr > r + 10.0f) return rr - r - 1.0f;
        const float head = extrude (rr - r, p.z, 0.40f * r, 0.36f * r);
        const V3 q = rotZ (p, -crossAngle);
        // cross recess: two slots whose width shrinks with depth (a Phillips cone)
        const float zb = 0.40f * r - 0.30f * r;
        const float depth = clamp01 ((p.z - zb) / (0.30f * r));
        auto slot = [&] (float a, float b)
        {
            const float dx = std::abs (a) - 0.60f * r * (0.55f + 0.45f * depth), dy = std::abs (b) - 0.09f * r;
            return std::min (std::max (dx, dy), 0.0f) + len2 (std::max (dx, 0.0f), std::max (dy, 0.0f));
        };
        const float cut = std::max (std::min (slot (q.x, q.y), slot (q.y, q.x)), zb - p.z);
        return std::max (head, -cut);
    }
    ShadeOut shade (V3 p, V3 n, V3 v, float sh, float ao) const noexcept
    {
        const float nz = fbm (p.x * 0.8f, p.y * 0.8f, 2, 3u);
        const Mat m = chrome ? mats::chrome (nz) : mats::blackOxide (nz);
        return { sui::shade (m, n, v, sh, ao) };
    }
};

/** Chrome oval-head rack screw on a black nylon cup washer. */
struct RackScrew
{
    float r = 7.0f;
    float maxZ() const noexcept { return 0.75f * r + 0.5f; }
    float dist (V3 p) const noexcept
    {
        const float rr = len2 (p.x, p.y);
        if (rr > 1.5f * r + 10.0f) return rr - 1.45f * r;
        const float washer = extrude (rr - 1.35f * r, p.z, 0.28f * r, 0.12f * r);
        const float head = std::max (sdSphere (p - V3 (0, 0, -0.55f * r), 1.3f * r), -p.z + 0.2f * r);
        const float slot = std::max (std::abs (p.x) - 0.75f * r, std::abs (p.y) - 0.1f * r);
        const float cutd = std::max (slot, -(p.z - 0.5f * r));
        return std::min (washer, std::max (std::min (head, 1e9f), -cutd));
    }
    ShadeOut shade (V3 p, V3 n, V3 v, float sh, float ao) const noexcept
    {
        if (p.z < 0.3f * r && len2 (p.x, p.y) > 0.95f * r) return { sui::shade (mats::nylon(), n, v, sh, ao) };
        return { sui::shade (mats::chrome (fbm (p.x, p.y, 2, 9u)), n, v, sh, ao) };
    }
};

/** Bat-handle toggle switch: hex nut, keyed washer, threaded bushing, chrome lever. tilt: -1 (down) .. +1 (up). */
struct BatToggle
{
    float u = 10.0f, tilt = 1.0f;
    float maxZ() const noexcept { return 3.2f * u; }
    V3 leverDir() const noexcept
    {
        const float a = tilt * 0.52f;
        return { 0.0f, -std::sin (a), std::cos (a) };
    }
    float dist (V3 p) const noexcept
    {
        const float rr = len2 (p.x, p.y);
        if (rr > 3.2f * u + 10.0f) return rr - 3.0f * u;
        const float washer = extrude (rr - 0.95f * u, p.z, 0.08f * u, 0.03f * u);
        const float nut = extrude (sdHexagon (p.x, p.y, 0.62f * u), p.z, 0.32f * u, 0.05f * u);
        const float bush = extrude (rr - 0.38f * u + 0.025f * u * std::sin (p.z * 9.0f / u), p.z, 0.72f * u, 0.05f * u);
        const V3 piv (0, 0, 0.62f * u);
        const V3 d = leverDir();
        const float stem = sdRoundCone (p, piv, piv + d * (1.5f * u), 0.15f * u, 0.12f * u);
        const float bat = sdRoundCone (p, piv + d * (1.4f * u), piv + d * (2.25f * u), 0.12f * u, 0.2f * u);
        return std::min ({ washer, nut, bush, smin (stem, bat, 0.05f * u) });
    }
    ShadeOut shade (V3 p, V3 n, V3 v, float sh, float ao) const noexcept
    {
        const float nz = fbm (p.x * 0.5f, p.y * 0.5f + p.z, 2, 5u);
        return { sui::shade (p.z < 0.34f * u && len2 (p.x, p.y) > 0.4f * u ? mats::nickel (nz) : mats::chrome (nz), n, v, sh, ao) };
    }
};

/** Pilot lamp: chrome bezel with a faceted jewel lens. glow 0..1 (incandescent warm-up). */
struct JewelLamp
{
    float u = 12.0f, glow = 0.0f;
    V3 tint = hexLin (0xd01818);
    float maxZ() const noexcept { return 0.95f * u; }
    float dist (V3 p) const noexcept
    {
        const float rr = len2 (p.x, p.y);
        if (rr > 1.6f * u + 10.0f) return rr - 1.5f * u;
        const float ring = extrude (std::abs (rr - 1.05f * u) - 0.28f * u, p.z, 0.45f * u, 0.16f * u);
        const float lens = std::max (sdSphere (p - V3 (0, 0, -0.3f * u), 1.12f * u), rr - 0.86f * u);
        return std::min (ring, lens);
    }
    ShadeOut shade (V3 p, V3 n, V3 v, float sh, float ao) const noexcept
    {
        const float rr = len2 (p.x, p.y);
        if (rr > 0.84f * u || p.z < 0.1f * u)
            return { sui::shade (mats::chrome (0.3f), n, v, sh, ao) };
        // facets: snap the dome normal to rings x segments
        const float th = std::atan2 (n.y, n.x), ph = std::acos (std::clamp (n.z, -1.0f, 1.0f));
        const int ring = (int) std::floor (ph / 0.2f);
        const float seg = ring == 0 ? 1.0f : (float) (6 * ring);
        const float thc = (std::floor (th / (6.2831853f / seg) + (ring & 1 ? 0.5f : 0.0f)) + 0.5f) * (6.2831853f / seg);
        const float phc = ((float) ring + 0.5f) * 0.2f;
        const V3 fn = normalize ({ std::sin (phc) * std::cos (thc), std::sin (phc) * std::sin (thc), std::cos (phc) });
        Mat m; m.albedo = tint * 0.35f; m.rough = 0.04f; m.f0 = 0.05f;
        const float sparkle = 0.55f + 0.45f * hash01 ((int) (thc * 50.0f), ring, 17u);
        const float core = std::exp (-rr * rr / (0.3f * u * u));
        m.emit = (tint * (0.25f + 2.6f * core) + V3 (1.2f, 0.55f, 0.25f) * (1.6f * core * core)) * (glow * sparkle)
               + tint * 0.035f;
        return { sui::shade (m, fn, v, sh, ao) };
    }
};

/** Black knurled fuse-holder cap on a hex nut. */
struct FuseHolder
{
    float u = 12.0f;
    float maxZ() const noexcept { return 1.15f * u; }
    float dist (V3 p) const noexcept
    {
        const float rr = len2 (p.x, p.y);
        if (rr > 1.4f * u + 10.0f) return rr - 1.3f * u;
        const float nut = extrude (sdHexagon (p.x, p.y, 1.05f * u), p.z, 0.22f * u, 0.05f * u);
        float d2 = rr - 0.82f * u;
        if (rr > 0.7f * u) d2 += 0.025f * u * std::abs (std::sin (std::atan2 (p.y, p.x) * 14.0f));
        const float cap = extrude (d2, p.z, 1.12f * u, 0.18f * u);
        return std::min (nut, cap);
    }
    ShadeOut shade (V3 p, V3 n, V3 v, float sh, float ao) const noexcept
    {
        if (p.z < 0.24f * u && len2 (p.x, p.y) > 0.86f * u) return { sui::shade (mats::nickel (0.4f), n, v, sh, ao) };
        return { sui::shade (mats::bakelite (fbm (p.x * 0.4f, p.y * 0.4f, 2, 4u)), n, v, sh, ao) };
    }
};

/** Screwdriver trim pot behind a hole in the panel (the hole itself is the sprite's `hole`). angle = slot angle. */
struct SlotTrim
{
    float u = 8.0f, angle = 0.0f;
    V3 wall = hexLin (0x7d8584);
    float holeR() const noexcept { return 1.0f * u; }
    float maxZ() const noexcept { return 1.0f; }
    bool hole (float x, float y) const noexcept { return len2 (x, y) < holeR(); }
    float dist (V3 p) const noexcept
    {
        const float rr = len2 (p.x, p.y);
        const float wallD = std::max (holeR() - rr, p.z + 0.3f);         // hole wall (its top is the panel plane, drawn by the panel)
        const V3 q = rotZ (p, -angle);
        const float headTop = -0.55f * u;
        const float head = std::max (rr - 0.78f * u, std::max (p.z - headTop, -(p.z + 3.0f * u)));
        const float slot = std::max (std::max (std::abs (q.x) - 0.9f * u, std::abs (q.y) - 0.12f * u), -(p.z - headTop + 0.3f * u));
        const float floorD = p.z + 3.2f * u;
        return std::min ({ wallD, std::max (head, -slot), floorD });
    }
    ShadeOut shade (V3 p, V3 n, V3 v, float sh, float ao) const noexcept
    {
        const float rr = len2 (p.x, p.y);
        if (rr >= holeR() - 0.05f) { Mat m; m.albedo = wall * 0.6f; m.rough = 0.6f; return { sui::shade (m, n, v, sh, ao * 0.6f) }; }
        if (p.z < -2.9f * u) { Mat m; m.albedo = V3 (0.01f); return { sui::shade (m, n, v, sh, ao) }; }
        Mat m = mats::nickel (0.6f); m.albedo = hexLin (0xb59a62); // brass
        return { sui::shade (m, n, v, sh * 0.8f, ao) };
    }
};

/** Meter bezel: a black satin frame around a recessed window, a meter-movement hood at the bottom of the window
    and a zero-adjust screw. The face inside (z = faceZ) only catches shadows; it is drawn separately. */
struct MeterBezel
{
    float hw = 170, hh = 150;       // outer half size
    float winHw = 148, winHh = 126; // window half size
    float winOffY = -8;             // window centre offset (more frame at the bottom for the zero screw)
    float height = 9.0f, faceZ = -12.0f;
    float hoodScale = 1.0f;         // size of the movement hood (1 = the 3U VMC-1 meter)
    float maxZ() const noexcept { return height + 2.5f; }
    bool hole (float x, float y) const noexcept { return sdRoundRect (x, y - winOffY, winHw, winHh, 6.0f) < 0.0f; }

    float hoodD (V3 p) const noexcept
    {
        // half ellipsoid hood standing on the face at the bottom edge of the window
        const V3 c (0, winOffY + winHh, faceZ);
        const V3 r (58.0f * hoodScale, 36.0f * hoodScale, 15.0f * hoodScale);
        const V3 q = p - c;
        const V3 qs (q.x / r.x, q.y / r.y, q.z / r.z);
        const float k0 = length (qs), k1 = length (V3 (qs.x / r.x, qs.y / r.y, qs.z / r.z));
        return std::max (k0 * (k0 - 1.0f) / std::max (1.0e-4f, k1), q.y);
    }
    float dist (V3 p) const noexcept
    {
        const float outer = extrude (sdRoundRect (p.x, p.y, hw, hh, 9.0f), p.z, height, 3.5f);
        const float win = sdRoundRect (p.x, p.y - winOffY, winHw, winHh, 6.0f);
        float frame = smax (outer, -win - 0.0f, 2.5f);
        frame = std::max (frame, -(p.z - faceZ - 1.0f));
        // window reveal: the frame's inner wall goes down to the face
        const float reveal = std::max (-win - 0.0f, std::max (win - 5.0f, std::max (p.z - height, faceZ - p.z)));
        const float face = std::max (p.z - faceZ, win - 4.0f);
        // zero-adjust screw on the bottom rail
        const float zy = hh - (hh - winHh + winOffY) * 0.5f + 1.0f;
        const V3 zs = p - V3 (0, zy, height - 0.6f);
        const float zr = len2 (zs.x, zs.y);
        float zero = extrude (zr - 5.0f, zs.z, 1.8f, 1.2f);
        zero = std::max (zero, -std::max (std::max (std::abs (zs.x) - 4.0f, std::abs (zs.y) - 0.55f), -(zs.z - 1.0f)));
        return std::min ({ frame, reveal, face, hoodD (p), zero });
    }
    ShadeOut shade (V3 p, V3 n, V3 v, float sh, float ao) const noexcept
    {
        const float win = sdRoundRect (p.x, p.y - winOffY, winHw, winHh, 6.0f);
        if (p.z < faceZ + 0.6f && win < -0.5f && hoodD (p) > 0.3f) return { {}, true };
        if (hoodD (p) < 0.6f)
        {
            const V3 c (0, winOffY + winHh, faceZ);
            const float hs = hoodScale;
            const V3 qn ((p.x - c.x) / (58.0f * hs), (p.y - c.y) / (36.0f * hs), 0.0f);
            const float rimW = std::abs (std::sqrt (qn.x * qn.x + qn.y * qn.y) - 0.93f) < 0.05f ? 1.0f : 0.0f;
            Mat m = mats::satinBlack (fbm (p.x * 0.6f, p.y * 0.6f, 3, 2u));
            m.rough = 0.55f;
            if (rimW > 0.0f) m = mats::chrome (0.5f);
            const float pivot = len2 (p.x - c.x, p.y - (c.y - 22.0f * hs));
            if (pivot < 3.4f * hs) m = mats::chrome (0.2f);
            // the coil window: a darker slot with a copper winding
            if (std::abs (p.x - c.x) < 16.0f * hs && p.y > c.y - 17.0f * hs && p.y < c.y - 9.0f * hs)
            { m.albedo = hexLin (0x6b3a1c); m.metal = 0.7f; m.rough = 0.35f; }
            return { sui::shade (m, n, v, sh, ao) };
        }
        const float zy = hh - (hh - winHh + winOffY) * 0.5f + 1.0f;
        if (len2 (p.x, p.y - zy) < 5.3f && p.z > height - 1.0f) return { sui::shade (mats::nickel (0.5f), n, v, sh, ao) };
        Mat m = mats::satinBlack (fbm (p.x * 0.25f, p.y * 0.25f, 3, 6u));
        m.albedo = V3 (0.016f);
        m.rough = 0.62f;
        return { sui::shade (m, n, v, sh, ao) };
    }
};

/** Small display window: black satin frame around a recessed glass/face (the face only catches shadows). */
struct WindowBezel
{
    float hw = 84, hh = 18;          // outer half size
    float frame = 5.0f, height = 3.0f, faceZ = -5.0f;
    float maxZ() const noexcept { return height + 1.0f; }
    bool hole (float x, float y) const noexcept { return sdRoundRect (x, y, hw - frame, hh - frame, 2.0f) < 0.0f; }
    float dist (V3 p) const noexcept
    {
        const float outer = extrude (sdRoundRect (p.x, p.y, hw, hh, 4.0f), p.z, height, 1.4f);
        const float win = sdRoundRect (p.x, p.y, hw - frame, hh - frame, 2.0f);
        float fr = smax (outer, -win, 1.0f);
        const float reveal = std::max (-win, std::max (win - 2.0f, std::max (p.z - height, faceZ - p.z)));
        const float face = std::max (p.z - faceZ, win - 1.5f);
        return std::min ({ fr, reveal, face });
    }
    ShadeOut shade (V3 p, V3 n, V3 v, float sh, float ao) const noexcept
    {
        if (p.z < faceZ + 0.4f && sdRoundRect (p.x, p.y, hw - frame, hh - frame, 2.0f) < -0.3f) return { {}, true };
        Mat m = mats::satinBlack (fbm (p.x * 0.3f, p.y * 0.3f, 2, 12u));
        m.albedo = V3 (0.02f);
        m.rough = 0.5f;
        return { sui::shade (m, n, v, sh, ao) };
    }
};

/** Round push button: chrome bezel ring, black domed cap that sinks when pressed. */
struct PushButtonPart
{
    float u = 7.0f;
    bool pressed = false;
    float maxZ() const noexcept { return 0.9f * u + 0.5f; }
    float dist (V3 p) const noexcept
    {
        const float rr = len2 (p.x, p.y);
        if (rr > 1.5f * u + 10.0f) return rr - 1.45f * u;
        const float ring = extrude (std::abs (rr - 1.12f * u) - 0.22f * u, p.z, 0.38f * u, 0.14f * u);
        const float capTop = (pressed ? 0.42f : 0.78f) * u;
        const float cap = extrude (rr - 0.86f * u, p.z, capTop - 0.12f * u * clamp01 (rr / u) * clamp01 (rr / u), 0.22f * u);
        return std::min (ring, cap);
    }
    ShadeOut shade (V3 p, V3 n, V3 v, float sh, float ao) const noexcept
    {
        if (len2 (p.x, p.y) > 0.9f * u) return { sui::shade (mats::chrome (0.4f), n, v, sh, ao) };
        return { sui::shade (mats::bakelite (fbm (p.x * 0.6f, p.y * 0.6f, 2, 8u)), n, v, sh, ao) };
    }
};

//==============================================================================
/** Renders a part (anything with dist / shade / maxZ) at a panel position. */
template <typename Part>
Sprite renderPart (const Part& part, float x, float y, float extent, float scale, V3 camera, bool fast = false,
                   float shadowStrength = 0.78f)
{
    SpriteSpec s;
    s.objX = x; s.objY = y;
    // the key light comes from the upper left: shadows fall to the lower right
    s.left = extent; s.top = extent;
    s.right = extent + part.maxZ() * 0.35f; s.bottom = extent + part.maxZ() * 0.7f;
    s.maxZ = part.maxZ();
    s.scale = scale;
    s.camera = camera;
    s.fast = fast;
    s.shadowStrength = shadowStrength;
    return renderSdf (s, [&] (V3 p) { return part.dist (p); },
                      [&] (V3 p, V3 n, V3 v, float sh, float ao) { return part.shade (p, n, v, sh, ao); });
}

template <typename Part>
Sprite renderPartWithHole (const Part& part, float x, float y, float extent, float scale, V3 camera)
{
    SpriteSpec s;
    s.objX = x; s.objY = y;
    s.left = extent; s.top = extent; s.right = extent + part.maxZ() * 0.35f; s.bottom = extent + part.maxZ() * 0.7f;
    s.maxZ = part.maxZ();
    s.scale = scale;
    s.camera = camera;
    return renderSdf (s, [&] (V3 p) { return part.dist (p); },
                      [&] (V3 p, V3 n, V3 v, float sh, float ao) { return part.shade (p, n, v, sh, ao); },
                      [&] (float px, float py) { return part.hole (px, py); });
}

/** Draws a sprite pixel-exactly: g must be in component coordinates, physScale = physical px per component px. */
inline void drawSprite (juce::Graphics& g, const Sprite& s, float zoom, float physScale)
{
    if (! s.valid()) return;
    juce::ignoreUnused (physScale);
    g.drawImageTransformed (s.img, juce::AffineTransform::scale (zoom / s.scale).translated (s.x * zoom, s.y * zoom));
}
} // namespace sui
