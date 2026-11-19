#pragma once
#include "Parts.h"
#include "Ink.h"

/** Studio VU meter: physically modelled needle (2nd-order moving coil, VU ballistics), backlit paper face with a
    printed VU scale and a gain-reduction scale, needle shadow, glass reflections. The bezel/hood is a MeterBezel part. */
namespace sui
{
/** IEC 60268-17 style VU ballistics: 300 ms to 99 %, ~1.5 % overshoot. Driven by the average-rectified level. */
struct NeedlePhysics
{
    float pos = 0.0f, vel = 0.0f;
    float omega = 13.5f, zeta = 0.78f;
    void step (float target, float dt) noexcept
    {
        const int sub = std::max (1, (int) std::ceil (dt / 0.002f));
        const float h = dt / (float) sub;
        for (int i = 0; i < sub; ++i)
        {
            const float acc = omega * omega * (target - pos) - 2.0f * zeta * omega * vel;
            vel += acc * h;
            pos += vel * h;
            // end stops (with a little bounce)
            if (pos < -0.02f) { pos = -0.02f; vel = -vel * 0.25f; }
            if (pos > 1.06f)  { pos = 1.06f;  vel = -vel * 0.25f; }
        }
    }
};

struct VuGeometry
{
    juce::Rectangle<float> win;      // window (logical)
    juce::Point<float> pivot;
    float radius = 170.0f;           // scale arc radius
    float halfAngle = 0.82f;         // radians either side of vertical
    float zeroVu = 0.7079f;          // deflection of 0 VU (+3 VU = full scale)

    /** Needle angle (radians from vertical) for a deflection 0..1. */
    float angleFor (float defl) const noexcept { return -halfAngle + 2.0f * halfAngle * defl; }
    static float deflForVu (float vuDb) noexcept { return std::pow (10.0f, vuDb / 20.0f) * 0.7079f; }
    juce::Point<float> at (float ang, float r) const noexcept { return { pivot.x + std::sin (ang) * r, pivot.y - std::cos (ang) * r }; }
};

/** Paper face (per pixel). lit = backlight on. */
inline juce::Image renderVuFace (const VuGeometry& g, float scale, bool lit)
{
    const int w = (int) std::ceil (g.win.getWidth() * scale), h = (int) std::ceil (g.win.getHeight() * scale);
    juce::Image img (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
    const V3 paper = hexLin (0xf0e6cc);
    const V3 warm (1.0f, 0.62f, 0.30f);
    const float inv = 1.0f / scale;
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
    parallelRows (h, [&] (int py)
    {
        for (int px = 0; px < w; ++px)
        {
            const float x = ((float) px + 0.5f) * inv, y = ((float) py + 0.5f) * inv; // window-local
            const float fib = fbm (x * 0.9f, y * 0.12f, 3, 21u) * 0.6f + fbm (x * 2.5f, y * 2.5f, 2, 22u) * 0.4f;
            V3 alb = paper * (0.94f + 0.08f * fib);
            // front light (dimmer towards the bottom, the hood and frame shade it via the overlay)
            const float yy = y / g.win.getHeight();
            V3 c = alb * (0.38f - 0.06f * yy);
            if (lit)
            {
                // two lamps behind the bottom corners shine through the paper
                const float W = g.win.getWidth(), H = g.win.getHeight();
                auto bulb = [&] (float bx, float by) { const float dx = x - bx, dy = y - by; return std::exp (-(dx * dx + dy * dy) / (0.20f * W * W)); };
                const float b = bulb (W * 0.2f, H * 1.05f) + bulb (W * 0.8f, H * 1.05f);
                c += alb * warm * (0.30f + 1.35f * b) * (0.9f + 0.2f * fib);
            }
            const auto c8 = toSrgb8 (c, rig().exposure);
            putPixel (bd, px, py, c8.r / 255.0f, c8.g / 255.0f, c8.b / 255.0f, 1.0f);
        }
    });
    return img;
}

/** Prints the scales onto a face image (window-local logical coords x scale). */
inline void printVuScale (juce::Image& face, const VuGeometry& g, float scale, const juce::String& fontName,
                          const juce::String& title, const juce::String& subTitle, const juce::String& brand)
{
    juce::Graphics gr (face);
    gr.addTransform (juce::AffineTransform::translation (-g.win.getX(), -g.win.getY()).scaled (scale));
    const juce::Colour ink (0xff1b1a19), red (0xffb3261e);
    juce::ignoreUnused (fontName);
    float weight = 0.0f;
    auto font = [&] (float hgt, bool bold = false) { weight = bold ? hgt * 0.07f : hgt * 0.035f; return studioFont (hgt, 0.02f); };
    juce::Colour cur = ink;
    auto setCol = [&] (juce::Colour c) { cur = c; gr.setColour (c); };
    auto drawText = [&] (const juce::String& s, juce::Rectangle<float> r, juce::Justification j)
    {
        inkText (gr, s, r, gr.getCurrentFont(), cur, weight, j);
    };

    // main arc
    const float r = g.radius;
    juce::Path arc;
    const float a0 = g.angleFor (0.0f), a1 = g.angleFor (1.0f), aZero = g.angleFor (g.zeroVu);
    arc.addCentredArc (g.pivot.x, g.pivot.y, r, r, 0.0f, a0, aZero, true);
    setCol (ink);
    gr.strokePath (arc, juce::PathStrokeType (1.3f));
    juce::Path redArc;
    redArc.addCentredArc (g.pivot.x, g.pivot.y, r + 2.6f, r + 2.6f, 0.0f, aZero, a1, true);
    setCol (red);
    gr.strokePath (redArc, juce::PathStrokeType (5.2f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    juce::Path redLine;
    redLine.addCentredArc (g.pivot.x, g.pivot.y, r, r, 0.0f, aZero, a1, true);
    gr.strokePath (redLine, juce::PathStrokeType (1.3f));

    struct Mark { float vu; const char* label; bool major; };
    const Mark marks[] = { { -20, "20", true }, { -10, "10", true }, { -7, "7", true }, { -5, "5", true }, { -3, "3", true },
                           { -2, "2", true }, { -1, "1", true }, { 0, "0", true }, { 1, "1", true }, { 2, "2", true }, { 3, "3", true },
                           { -15, nullptr, false }, { -8.5f, nullptr, false }, { -6, nullptr, false }, { -4, nullptr, false },
                           { -2.5f, nullptr, false }, { -1.5f, nullptr, false }, { -0.5f, nullptr, false }, { 0.5f, nullptr, false },
                           { 1.5f, nullptr, false }, { 2.5f, nullptr, false } };
    for (auto& m : marks)
    {
        const float ang = g.angleFor (VuGeometry::deflForVu (m.vu));
        const auto p0 = g.at (ang, r), p1 = g.at (ang, r + (m.major ? 11.0f : 6.0f));
        setCol (m.vu > 0.01f ? red : ink);
        gr.drawLine ({ p0, p1 }, m.major ? 1.6f : 1.0f);
        if (m.label != nullptr)
        {
            const auto pt = g.at (ang, r + 21.0f);
            gr.setFont (font (m.vu >= 0 ? 15.0f : 14.0f));
            juce::String s (m.label);
            if (m.vu > 0.01f) s = "+" + s;
            drawText (s, juce::Rectangle<float> (60, 18).withCentre (pt), juce::Justification::centred);
        }
    }
    setCol (ink);

    // gain-reduction scale (inner arc): GR x dB reads like -x VU
    const float ri = r - 20.0f;
    juce::Path inner;
    inner.addCentredArc (g.pivot.x, g.pivot.y, ri, ri, 0.0f, g.angleFor (VuGeometry::deflForVu (-20.0f)), aZero, true);
    gr.strokePath (inner, juce::PathStrokeType (1.0f));
    const float grMarks[] = { 0, 1, 2, 3, 4, 5, 6, 8, 10, 14, 20 };
    for (float gm : grMarks)
    {
        const float ang = g.angleFor (VuGeometry::deflForVu (-gm));
        gr.drawLine ({ g.at (ang, ri), g.at (ang, ri - 6.0f) }, 1.1f);
        if (gm == 0 || gm == 1 || gm == 2 || gm == 3 || gm == 5 || gm == 10 || gm == 20)
        {
            gr.setFont (font (11.0f));
            drawText (juce::String ((int) gm), juce::Rectangle<float> (40, 14).withCentre (g.at (ang, ri - 15.0f)), juce::Justification::centred);
        }
    }

    // titles
    gr.setFont (font (34.0f, true));
    drawText (title, juce::Rectangle<float> (g.pivot.x - 80, g.pivot.y - r * 0.45f - 22, 160, 40), juce::Justification::centred);
    gr.setFont (font (12.5f));
    drawText (subTitle, juce::Rectangle<float> (g.pivot.x - 120, g.pivot.y - r * 0.45f + 17, 240, 16), juce::Justification::centred);
    setCol (ink.withAlpha (0.65f));
    gr.setFont (font (9.5f));
    drawText (brand, juce::Rectangle<float> (g.win.getRight() - 120, g.win.getBottom() - 22, 110, 14), juce::Justification::centredRight);
}

/** Glass reflections over the window (white with alpha, premultiplied). */
inline juce::Image renderVuGlass (const VuGeometry& g, float scale)
{
    const int w = (int) std::ceil (g.win.getWidth() * scale), h = (int) std::ceil (g.win.getHeight() * scale);
    juce::Image img (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
    const float inv = 1.0f / scale;
    const float W = g.win.getWidth(), H = g.win.getHeight();
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
    parallelRows (h, [&] (int py)
    {
        for (int px = 0; px < w; ++px)
        {
            const float x = ((float) px + 0.5f) * inv, y = ((float) py + 0.5f) * inv;
            // reflection of the overhead softbox: a soft diagonal band in the upper left
            const float u = (x / W) * 0.55f + (y / H);
            float a = 0.13f * smooth (0.05f, 0.18f, u) * smooth (0.52f, 0.30f, u);
            // sheen along the top edge and a faint second band
            a += 0.08f * std::exp (-y / 7.0f);
            const float u2 = (x / W) * 0.55f + (y / H) - 0.78f;
            a += 0.035f * smooth (0.0f, 0.06f, u2) * smooth (0.16f, 0.08f, u2);
            // smudges and dust
            a *= 0.75f + 0.5f * fbm (x * 0.03f, y * 0.05f, 3, 33u);
            if (hash01 ((int) (x * 1.3f), (int) (y * 1.3f), 77u) > 0.9993f) a += 0.25f;
            putPixel (bd, px, py, 1.0f, 1.0f, 0.98f, a);
        }
    });
    return img;
}

/** Draws the needle and its shadow (g in logical coordinates). */
inline void drawNeedle (juce::Graphics& gr, const VuGeometry& g, float defl)
{
    const float ang = g.angleFor (defl);
    auto needlePath = [&] (float dx, float dy, float widen)
    {
        juce::Path p;
        const float len = g.radius + 14.0f, back = 18.0f;
        const float c = std::cos (ang), s = std::sin (ang);
        auto pt = [&] (float along, float side) { return juce::Point<float> (g.pivot.x + s * along + c * side + dx, g.pivot.y - c * along + s * side + dy); };
        const float wBase = 1.5f + widen, wMid = 0.9f + widen, wTip = 0.45f + widen;
        p.startNewSubPath (pt (-back, -wBase));
        p.lineTo (pt (len * 0.55f, -wMid));
        p.lineTo (pt (len, -wTip));
        p.lineTo (pt (len, wTip));
        p.lineTo (pt (len * 0.55f, wMid));
        p.lineTo (pt (-back, wBase));
        p.closeSubPath();
        return p;
    };
    const auto& R = rig();
    const float hgt = 5.0f;
    const float sx = -R.key.x / R.key.z * hgt, sy = -R.key.y / R.key.z * hgt;
    for (int i = 0; i < 3; ++i)
    {
        gr.setColour (juce::Colours::black.withAlpha (0.09f));
        gr.fillPath (needlePath (sx, sy, 0.6f + (float) i * 0.9f));
    }
    gr.setColour (juce::Colour (0xff121212));
    gr.fillPath (needlePath (0, 0, 0.0f));
    // a thin highlight along the needle
    gr.setColour (juce::Colours::white.withAlpha (0.12f));
    gr.fillPath (needlePath (-0.35f, -0.35f, -0.35f));
}
} // namespace sui
