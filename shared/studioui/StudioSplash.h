#pragma once
#include <functional>
#include <brand/StudioTimeline.h>
#include "Parts.h"
#include "Ink.h"

/** The n-f.pro STUDIO SERIES splash: photoreal, shaded per pixel every frame (all cores, ~1-3 ms).

    A brushed-aluminium nameplate on a black anodised rack panel in a dark studio. The mains relay clacks, the overhead
    light strikes with a few flickers, a light glint travels across the brushing (anisotropic Kajiya-Kay highlight, so
    it is a vertical streak like on real brushed metal), the engraved "n-f.pro" catches the light on its chamfers, the
    inverted-cross "f" (red enamel inlay) ignites like a valve heater and blooms, "STUDIO SERIES" sits in black paint
    fill below. Then the plate pushes in slightly and dissolves into the unit. Click skips to the dissolve.
    Sound: studio::SplashSound (shared/brand/StudioSplashSound.h), same timeline. */
namespace studio
{
class Splash
{
public:
    std::function<void()> onSkip;

    void start() noexcept { t = 0.0f; active = true; }
    bool isActive() const noexcept { return active; }
    float elapsed() const noexcept { return t; }

    void clicked()
    {
        if (t < timeline::fadeStart)
        {
            t = timeline::fadeStart;
            if (onSkip) onSkip();
        }
    }

    void update (float dt) noexcept
    {
        if (! active) return;
        t += dt;
        if (t >= timeline::end) active = false;
    }

    /** Draws over the whole editor. W, H logical size, zoom = component px per logical px,
        rs = render px per logical px (zoom x display scale). */
    void paint (juce::Graphics& g, int W, int H, float zoom, float rs)
    {
        if (! active) return;
        rs = std::min (rs, 2.0f);
        if (W != builtW || H != builtH || std::abs (rs - builtRs) > 1.0e-3f) build (W, H, rs);
        shadeFrame();

        using namespace timeline;
        const float fu = t > fadeStart ? std::clamp ((t - fadeStart) / (end - fadeStart), 0.0f, 1.0f) : 0.0f;
        const float alpha = 1.0f - fu * fu * (3.0f - 2.0f * fu);
        const float push = 1.0f + 0.04f * fu * fu;
        const float cx = (float) W * 0.5f * zoom, cy = (float) H * 0.5f * zoom;
        const auto tr = juce::AffineTransform::scale (zoom / rs).translated (-cx, -cy).scaled (push).translated (cx, cy);

        juce::Graphics::ScopedSaveState ss (g);
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.setOpacity (alpha);
        g.drawImageTransformed (frame, tr);
        const float e = ignition();
        if (e > 0.001f)
        {
            g.setOpacity (alpha * std::min (1.0f, e));
            g.drawImageTransformed (glow, tr);
        }
        if (screwLight > 0.01f)
        {
            g.setOpacity (alpha * screwLight);
            for (auto& s : screws)
                g.drawImageTransformed (s.img, juce::AffineTransform::scale (zoom / s.scale).translated (s.x * zoom, s.y * zoom)
                                                   .translated (-cx, -cy).scaled (push).translated (cx, cy));
        }
    }

private:
    enum : uint8_t { matPanel = 0, matAlu = 1, matCut = 2, matPaint = 3, matEnamel = 4 };
    struct Px { float nx, ny, nz; float alb; float tx, ty; float ao; uint8_t mat; };

    float lightLevel() const noexcept
    {
        using namespace timeline;
        float on = 0.0f;
        for (int i = 0; i < 3; ++i)
            if (t >= flicker[i] && (flickerLen[i] == 0.0f || t < flicker[i] + flickerLen[i])) on = 1.0f;
        if (t >= flicker[2]) on = 0.35f + 0.65f * std::clamp ((t - flicker[2]) / (lightFull - flicker[2]), 0.0f, 1.0f);
        else on *= 0.55f;
        return on;
    }
    float ignition() const noexcept
    {
        using namespace timeline;
        if (t < ignite) return 0.0f;
        const float u = std::clamp ((t - ignite) / (igniteFull - ignite), 0.0f, 1.0f);
        return u * u * (3.0f - 2.0f * u) * (1.0f + 0.03f * std::sin (t * 23.0f) * u);
    }

    static std::vector<float> alphaOf (const juce::Image& img)
    {
        std::vector<float> a ((size_t) (img.getWidth() * img.getHeight()));
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < img.getHeight(); ++y)
            for (int x = 0; x < img.getWidth(); ++x)
                a[(size_t) (y * img.getWidth() + x)] = reinterpret_cast<const juce::PixelARGB*> (bd.getPixelPointer (x, y))->getAlpha() / 255.0f;
        return a;
    }

    static void blur (std::vector<float>& v, int w, int h, int r)
    {
        if (r <= 0) return;
        std::vector<float> tmp (v.size());
        const float inv = 1.0f / (float) (2 * r + 1);
        for (int pass = 0; pass < 2; ++pass)
        {
            for (int y = 0; y < h; ++y)
            {
                float acc = 0.0f;
                auto at = [&] (int x) { return v[(size_t) (y * w + std::clamp (x, 0, w - 1))]; };
                for (int x = -r; x <= r; ++x) acc += at (x);
                for (int x = 0; x < w; ++x) { tmp[(size_t) (y * w + x)] = acc * inv; acc += at (x + r + 1) - at (x - r); }
            }
            for (int x = 0; x < w; ++x)
            {
                float acc = 0.0f;
                auto at = [&] (int y) { return tmp[(size_t) (std::clamp (y, 0, h - 1) * w + x)]; };
                for (int y = -r; y <= r; ++y) acc += at (y);
                for (int y = 0; y < h; ++y) { v[(size_t) (y * w + x)] = acc * inv; acc += at (y + r + 1) - at (y - r); }
            }
        }
    }

    /** The inverted cross that is the "f": stem from the baseline to the ascender, crossbar low (inverted cross),
        the top bent over to the right like an f's hook. */
    static juce::Path crossGlyph (float x, float baseline, float height, float stroke)
    {
        juce::Path p;
        const float top = baseline - height;
        const float hookR = stroke * 1.6f;
        p.addRectangle (x, top + hookR, stroke, height - hookR);
        // hook: quarter ring from the stem top curving right
        juce::Path hook;
        const float cx = x + hookR + stroke * 0.5f, cy = top + hookR + stroke * 0.5f;
        hook.addCentredArc (cx, cy, hookR, hookR, 0.0f, -juce::MathConstants<float>::halfPi * 1.0f - 0.0f,
                            -juce::MathConstants<float>::halfPi * 0.0f - juce::MathConstants<float>::pi * 0.5f, true);
        juce::Path arc;
        arc.addCentredArc (cx, cy, hookR, hookR, 0.0f, -juce::MathConstants<float>::halfPi, 0.35f, true);
        juce::PathStrokeType (stroke, juce::PathStrokeType::mitered, juce::PathStrokeType::butt).createStrokedPath (hook, arc);
        p.addPath (hook);
        // crossbar at 62 % from the top (inverted cross)
        const float barY = top + height * 0.62f;
        p.addRectangle (x - stroke * 1.55f, barY, stroke * 4.1f, stroke * 0.95f);
        return p;
    }

    void build (int W, int H, float rs)
    {
        builtW = W; builtH = H; builtRs = rs;
        bw = (int) std::ceil ((float) W * rs); bh = (int) std::ceil ((float) H * rs);
        frame = juce::Image (juce::Image::ARGB, bw, bh, false, juce::SoftwareImageType());
        glow = juce::Image (juce::Image::ARGB, bw, bh, true, juce::SoftwareImageType());

        // ---- layout (logical)
        plate = juce::Rectangle<float> ((float) W * 0.58f, (float) H * 0.70f).withCentre ({ (float) W * 0.5f, (float) H * 0.5f });
        const float logoH = plate.getHeight() * 0.42f;
        const auto logoFont = sui::studioFont (logoH, 0.0f);
        const float baseline = plate.getY() + plate.getHeight() * 0.56f;
        const float stroke = logoH * 0.12f;
        const float wN = juce::GlyphArrangement::getStringWidth (logoFont, "n-") , wP = juce::GlyphArrangement::getStringWidth (logoFont, ".pro");
        const float crossW = stroke * 3.2f;
        const float total = wN + crossW + wP;
        const float x0 = plate.getCentreX() - total * 0.5f;

        auto mask = [&] (std::function<void (juce::Graphics&)> draw)
        {
            juce::Image m (juce::Image::ARGB, bw, bh, true, juce::SoftwareImageType());
            juce::Graphics g (m);
            g.addTransform (juce::AffineTransform::scale (rs));
            g.setColour (juce::Colours::white);
            draw (g);
            return alphaOf (m);
        };
        auto mPlate = mask ([&] (juce::Graphics& g) { g.fillRoundedRectangle (plate, 7.0f); });
        auto mText = mask ([&] (juce::Graphics& g)
        {
            const float w = logoH * 0.05f;
            sui::inkText (g, "n-", { x0, baseline - logoFont.getAscent(), wN + 4.0f, logoFont.getHeight() }, logoFont, juce::Colours::white, w, juce::Justification::topLeft);
            sui::inkText (g, ".pro", { x0 + wN + crossW, baseline - logoFont.getAscent(), wP + 8.0f, logoFont.getHeight() }, logoFont, juce::Colours::white, w, juce::Justification::topLeft);
            // engraved rules around STUDIO SERIES
            const float ry = plate.getY() + plate.getHeight() * 0.70f;
            g.fillRect (juce::Rectangle<float> (plate.getX() + plate.getWidth() * 0.12f, ry, plate.getWidth() * 0.76f, 1.4f));
        });
        auto mCross = mask ([&] (juce::Graphics& g)
        {
            g.fillPath (crossGlyph (x0 + wN + (crossW - stroke) * 0.5f + stroke * 0.2f, baseline, logoFont.getAscent() * 1.02f, stroke));
        });
        auto mSeries = mask ([&] (juce::Graphics& g)
        {
            const auto f = sui::studioFont (plate.getHeight() * 0.105f, 0.55f);
            sui::inkTextAt (g, "STUDIO SERIES", plate.getCentreX(), plate.getY() + plate.getHeight() * 0.815f, f, juce::Colours::white, plate.getHeight() * 0.009f);
        });

        // glow image: blurred cross in hot red
        {
            auto gl = mCross;
            blur (gl, bw, bh, (int) std::lround (9.0f * rs));
            auto g2 = mCross;
            blur (g2, bw, bh, (int) std::lround (26.0f * rs));
            juce::Image::BitmapData bd (glow, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < bh; ++y)
                for (int x = 0; x < bw; ++x)
                {
                    const float a = std::min (1.0f, gl[(size_t) (y * bw + x)] * 0.9f + g2[(size_t) (y * bw + x)] * 0.8f);
                    sui::putPixel (bd, x, y, 1.0f, 0.22f + 0.2f * a, 0.08f, a * 0.85f);
                }
        }

        // ---- height field: plate bevel (raised 3 px), engraving (1.6 px deep with a chamfer)
        auto plateSoft = mPlate;
        blur (plateSoft, bw, bh, std::max (1, (int) std::lround (1.6f * rs)));
        std::vector<float> eng (mText.size());
        for (size_t i = 0; i < eng.size(); ++i) eng[i] = std::max ({ mText[i], mCross[i], mSeries[i] });
        auto engSoft = eng;
        blur (engSoft, bw, bh, std::max (1, (int) std::lround (0.7f * rs)));
        auto engWide = eng;
        blur (engWide, bw, bh, std::max (1, (int) std::lround (3.0f * rs)));

        std::vector<float> hgt (eng.size());
        for (size_t i = 0; i < hgt.size(); ++i) hgt[i] = 3.0f * plateSoft[i] - 1.6f * engSoft[i];

        px.assign ((size_t) (bw * bh), {});
        const float invRs = 1.0f / rs;
        sui::parallelRows (bh, [&] (int y)
        {
            for (int x = 0; x < bw; ++x)
            {
                const size_t i = (size_t) (y * bw + x);
                auto H = [&] (int xx, int yy) { return hgt[(size_t) (std::clamp (yy, 0, bh - 1) * bw + std::clamp (xx, 0, bw - 1))]; };
                const float dx = (H (x + 1, y) - H (x - 1, y)) * 0.5f * rs, dy = (H (x, y + 1) - H (x, y - 1)) * 0.5f * rs;
                const float lx = (float) x * invRs, ly = (float) y * invRs;
                Px p;
                const auto n = sui::normalize ({ -dx, -dy, 1.0f });
                p.nx = n.x; p.ny = n.y; p.nz = n.z;
                const float streak = sui::fbm (lx * 0.004f, ly * 2.4f, 3, 41u);
                const float jitter = (sui::fbm (lx * 0.01f, ly * 0.9f, 2, 43u) - 0.5f) * 0.12f;
                p.tx = 1.0f; p.ty = jitter;
                p.ao = 1.0f - 0.45f * std::max (0.0f, engWide[i] - engSoft[i] * 0.6f);
                if (mPlate[i] < 0.5f)
                {
                    p.mat = matPanel;
                    p.alb = 0.022f * (0.9f + 0.2f * sui::fbm (lx * 0.3f, ly * 0.3f, 2, 47u));
                    // the plate shades the panel a little (drop shadow down-right)
                    const int sx = x - (int) std::lround (3.0f * rs), sy = y - (int) std::lround (6.0f * rs);
                    p.ao *= 1.0f - 0.6f * plateSoft[(size_t) (std::clamp (sy, 0, bh - 1) * bw + std::clamp (sx, 0, bw - 1))];
                }
                else if (mCross[i] > 0.5f) { p.mat = matEnamel; p.alb = 0.4f; }
                else if (mSeries[i] > 0.5f) { p.mat = matPaint; p.alb = 0.025f; }
                else if (mText[i] > 0.5f) { p.mat = matPaint; p.alb = 0.03f; }   // engraved and filled with black paint
                else { p.mat = engSoft[i] > 0.02f ? matCut : matAlu; p.alb = 0.60f * (0.93f + 0.14f * streak); } // chamfers are bright cut metal
                px[i] = p;
            }
        });

        // chrome screws in the plate corners
        screws.clear();
        const float in = plate.getHeight() * 0.10f;
        int k = 0;
        for (auto pt : { plate.getTopLeft() + juce::Point<float> (in, in), plate.getTopRight() + juce::Point<float> (-in, in),
                         plate.getBottomLeft() + juce::Point<float> (in, -in), plate.getBottomRight() + juce::Point<float> (-in, -in) })
        {
            sui::PanScrew s; s.r = 6.0f; s.chrome = true; s.crossAngle = 0.3f + 0.4f * (float) k++;
            screws.push_back (sui::renderPart (s, pt.x, pt.y, s.r + 1.0f, rs, { (float) W * 0.5f, (float) H * 0.5f, (float) W * 2.0f }));
        }
    }

    void shadeFrame()
    {
        using namespace timeline;
        const float L = lightLevel();
        screwLight = L;
        const float su = std::clamp ((t - sweepStart) / (sweepEnd - sweepStart), 0.0f, 1.0f);
        const float sweepEase = su * su * (3.0f - 2.0f * su);
        const float Ig = (t > sweepStart && t < sweepEnd + 0.4f) ? 1.0f * std::sin (3.14159265f * std::clamp ((t - sweepStart) / (sweepEnd - sweepStart + 0.4f), 0.0f, 1.0f)) : 0.0f;
        const float W = (float) builtW, Hh = (float) builtH;
        const sui::V3 gpos (-0.45f * W + 1.9f * W * sweepEase, -0.35f * Hh, 0.55f * W);
        const sui::V3 key = sui::normalize ({ -0.25f, -0.75f, 0.62f });
        const float E = ignition();
        const auto& lut = sui::toneLut();
        const float invRs = 1.0f / builtRs;
        const float exposure = 1.35f;

        juce::Image::BitmapData bd (frame, juce::Image::BitmapData::writeOnly);
        sui::parallelRows (bh, [&] (int y)
        {
            for (int x = 0; x < bw; ++x)
            {
                const Px& p = px[(size_t) (y * bw + x)];
                const sui::V3 n (p.nx, p.ny, p.nz);
                const float lx = (float) x * invRs, ly = (float) y * invRs;
                sui::V3 lg = gpos - sui::V3 (lx, ly, 0.0f);
                const float dist2 = sui::dot (lg, lg);
                lg = lg * (1.0f / std::sqrt (dist2));
                const float atten = Ig * (W * W * 0.32f) / dist2;

                const float ndk = std::max (0.0f, sui::dot (n, key)), ndg = std::max (0.0f, sui::dot (n, lg));
                float r = 0, g = 0, b = 0;
                const float amb = 0.03f + 0.05f * L;
                auto kk = [&] (sui::V3 l, int pw) // Kajiya-Kay anisotropic highlight along the brushing
                {
                    sui::V3 h = sui::normalize (l + sui::V3 (0, 0, 1));
                    const float th = p.tx * h.x + p.ty * h.y;
                    float s2 = std::max (0.0f, 1.0f - th * th);
                    for (int i = 0; i < pw; ++i) s2 *= s2; // ^(2^pw)
                    return s2;
                };
                auto blinn = [&] (sui::V3 l, int pw)
                {
                    sui::V3 h = sui::normalize (l + sui::V3 (0, 0, 1));
                    float s = std::max (0.0f, sui::dot (n, h));
                    for (int i = 0; i < pw; ++i) s *= s;
                    return s;
                };
                switch (p.mat)
                {
                    case matAlu:
                    case matCut:
                    {
                        const float diff = p.alb * (amb + 0.42f * L * ndk + 0.2f * atten * ndg) * p.ao;
                        const float specK = (p.mat == matAlu ? 0.75f : 1.1f);
                        const float spec = specK * (0.35f * L * kk (key, 5) * (ndk > 0 ? 1.0f : 0.0f) + 0.6f * atten * kk (lg, 6) * (ndg > 0 ? 1.0f : 0.0f))
                                         + 0.25f * L * blinn (key, 6) * ndk;
                        r = diff * 0.97f + spec; g = diff * 0.98f + spec; b = diff + spec * 1.02f;
                        break;
                    }
                    case matPaint:
                    {
                        const float d = p.alb * (amb + 0.6f * L * ndk + 0.3f * atten * ndg) * p.ao + 0.04f * (L * blinn (key, 5) + atten * blinn (lg, 5));
                        r = g = b = d;
                        break;
                    }
                    case matEnamel:
                    {
                        const float d = (amb + 0.5f * L * ndk + 0.3f * atten * ndg) * p.ao;
                        const float spec = 0.5f * (L * blinn (key, 7) + atten * blinn (lg, 7));
                        r = 0.32f * d + spec + 3.2f * E; g = 0.02f * d + spec + 0.22f * E * E; b = 0.015f * d + spec + 0.12f * E;
                        break;
                    }
                    default:
                    {
                        const float d = p.alb * (0.02f + 0.5f * L * ndk + 0.25f * atten * ndg) * p.ao + 0.03f * atten * blinn (lg, 4);
                        // the cross's light spills onto the panel around the plate a little
                        r = d + 0.0f; g = d; b = d * 1.05f;
                        break;
                    }
                }
                auto* o = reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (x, y));
                o->setARGB (255, lut (r * exposure), lut (g * exposure), lut (b * exposure));
            }
        });
    }

    float t = 0.0f;
    bool active = false;
    int builtW = 0, builtH = 0, bw = 0, bh = 0;
    float builtRs = 0.0f, screwLight = 0.0f;
    juce::Rectangle<float> plate;
    std::vector<Px> px;
    std::vector<sui::Sprite> screws;
    juce::Image frame, glow;
};
} // namespace studio
