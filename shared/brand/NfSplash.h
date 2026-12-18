#pragma once
#include <array>
#include <functional>
#include <pixelui/PixelEditor.h>
#include "NfTimeline.h"

namespace nf
{
/** The animated n-f.pro splash screen, drawn on any px::Canvas (centred, sized to fit).

    "n" and "-" are already standing. An inverted cross falls out of the sky and sticks in the ground so its visible
    bottom sits on the baseline of the "n". The top cracks and snaps over to the right: the cross is now an "f"
    (its crossbar is the f's bar). ".pro" glitches in, then everything zooms and dithers away into the editor.

    Usage in a px::PixelEditor (see plugins/Rot):
        nf::Splash splash;                              // member
        splash.onSkip = [&] { proc.splashSound.stop(); };
        setModalLayer (&splash);
        splash.start(); proc.splashSound.trigger();     // e.g. the first time an instance opens its editor
    Click skips to the fade-out. Timing lives in NfTimeline.h, shared with NfSplashSound.h. */
class Splash : public px::ModalLayer
{
public:
    explicit Splash (px::RGB crossColour = px::pal::blood, px::RGB letterColour = px::pal::bone)
        : accent (crossColour), letters (letterColour) {}

    std::function<void()> onSkip;

    void start() noexcept
    {
        t = 0.0f;
        active = true;
        impactDone = crackDone = settleDone = false;
        for (auto& p : parts) p.life = 0.0f;
        for (int i = 0; i < (int) motes.size(); ++i)
            motes[(size_t) i] = { rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f, rnd() * 6.28f };
    }

    bool isActive() const override { return active; }
    float elapsed() const noexcept { return t; }

    void clicked() override
    {
        if (t < timeline::zoomStart)
        {
            t = timeline::zoomStart;
            impactDone = crackDone = settleDone = true;
            if (onSkip) onSkip();
        }
    }

    void update (float dt) override
    {
        using namespace timeline;
        if (! active) return;
        const float prev = t;
        t += dt;
        if (t >= end) { active = false; return; }

        if (! impactDone && prev < impact && t >= impact)
        {
            impactDone = true;
            for (int i = 0; i < 26; ++i) // dirt thrown up on both sides
            {
                const float side = (i & 1) ? 1.0f : -1.0f;
                spawn ((float) stemX + 1.0f + side * (1.0f + rnd() * 2.0f), 0.2f,
                       side * (4.0f + rnd() * 14.0f), 8.0f + rnd() * 18.0f, 0.5f + rnd() * 0.6f, 0);
            }
        }
        if (! crackDone && prev < crack && t >= crack)
        {
            crackDone = true;
            for (int i = 0; i < 12; ++i) // splinters off the crack
                spawn ((float) stemX + 1.5f + rnd(), (float) breakY + rnd() * 0.5f,
                       2.0f + rnd() * 12.0f, 2.0f + rnd() * 10.0f, 0.4f + rnd() * 0.5f, 1);
        }
        if (! settleDone && prev < bendEnd && t >= bendEnd)
        {
            settleDone = true;
            for (int i = 0; i < 6; ++i)
                spawn ((float) stemX + 4.0f + rnd() * 2.0f, (float) breakY - 1.0f, rnd() * 6.0f, -2.0f - rnd() * 4.0f, 0.5f, 1);
        }

        for (auto& p : parts)
            if (p.life > 0.0f)
            {
                p.life -= dt;
                p.vy -= 40.0f * dt; // logo units, y up
                p.x += p.vx * dt;
                p.y += p.vy * dt;
                if (p.kind == 0 && p.y < 0.0f) { p.y = 0.0f; p.vx *= 0.3f; p.vy = 0.0f; }
            }
    }

    void paint (px::Canvas& c) override
    {
        using namespace timeline;
        if (! active) return;
        const int W = c.width(), H = c.height();

        // logo scale: logo units -> canvas pixels
        const float s = (float) std::clamp ((W - 40) / logoW, 2, 5);
        const float zu = t > zoomStart ? std::clamp ((t - zoomStart) / (end - zoomStart), 0.0f, 1.0f) : 0.0f;
        const float zoom = 1.0f + 2.2f * zu * zu;
        const float fade = 1.0f - zu;                 // dithered, never alpha
        float shakeX = 0.0f, shakeY = 0.0f;
        if (t > impact && t < impact + 0.35f)
        {
            const float a = 3.0f * (1.0f - (t - impact) / 0.35f);
            shakeX = std::round (std::sin (t * 91.0f) * a);
            shakeY = std::round (std::cos (t * 73.0f) * a * 0.6f);
        }

        const float cx = (float) W * 0.5f + shakeX, cy = (float) H * 0.52f + shakeY;
        const float centreX = (float) logoW * 0.5f, centreY = 5.0f;
        // logo cell (x, y-up) -> canvas rect
        auto cell = [&] (float lx, float ly, px::RGB col)
        {
            const int x0 = (int) std::floor (cx + (lx - centreX) * s * zoom);
            const int x1 = (int) std::floor (cx + (lx + 1.0f - centreX) * s * zoom);
            const int y0 = (int) std::floor (cy - (ly + 1.0f - centreY) * s * zoom);
            const int y1 = (int) std::floor (cy - (ly - centreY) * s * zoom);
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x)
                    if (px::Canvas::bayer (x, y, fade)) c.set (x, y, col);
        };
        auto groundPx = [&] { return (int) std::floor (cy - (0.0f - centreY) * s * zoom); };

        // --- backdrop: covers the editor, dithers away while zooming
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                if (! px::Canvas::bayer (x, y, 1.0f - zu * zu * 0.4f - zu * 0.6f)) continue;
                const float dx = ((float) x - (float) W * 0.5f) / (float) W, dy = ((float) y - cy) / (float) H;
                const float v = dx * dx * 1.6f + dy * dy;
                c.set (x, y, px::Canvas::bayer (x, y, v * 2.2f) ? (px::RGB) 0x030304 : px::pal::voidC);
            }

        // ambient motes
        for (auto& m : motes)
        {
            const float mx = (float) W * (0.5f + 0.48f * m.x) + std::sin (t * 0.7f + m.ph) * 4.0f;
            float my = (float) H * (0.5f + 0.48f * m.y) - t * 6.0f;
            my = std::fmod (my + (float) H * 2.0f, (float) H);
            if (px::Canvas::bayer ((int) mx, (int) my, fade)) c.set ((int) mx, (int) my, px::pal::ash);
        }

        // ground: a dark seam the cross bites into
        {
            const int gy = groundPx();
            const int gx0 = (int) (cx - (centreX + 6.0f) * s * zoom), gx1 = (int) (cx + (centreX + 6.0f) * s * zoom);
            const float glow = t > impact ? std::exp (-(t - impact) * 3.0f) : 0.0f;
            for (int x = gx0; x <= gx1; ++x)
            {
                const float e = std::abs ((float) (x - (gx0 + gx1) / 2)) / (float) std::max (1, (gx1 - gx0) / 2);
                if (px::Canvas::bayer (x, gy, fade * (1.0f - e * e)))
                    c.set (x, gy, px::mix (px::pal::iron, px::pal::rust, glow));
                if (px::Canvas::bayer (x, gy + 1, fade * 0.5f * (1.0f - e)))
                    c.set (x, gy + 1, 0x0b0a0e);
            }
        }

        const float appear = std::clamp (t / appearEnd, 0.0f, 1.0f);

        // --- "n" and "-"
        drawGlyph (cell, glyphN, 7, nX, 0, appear);
        drawGlyph (cell, glyphDash, 7, dashX, 0, appear);

        // --- the cross / f
        drawCross (cell);

        // --- ".pro"
        for (int g = 0; g < 4; ++g)
        {
            const float tg = t - (proStart + proStep * (float) g);
            if (tg < 0.0f) continue;
            if (tg < 0.08f)
            {
                // glitching in: shifted, accent-coloured, half there
                const float off = (rnd() - 0.5f) * 2.0f;
                drawGlyph (cell, proGlyphs[g].rows, proGlyphs[g].numRows, proGlyphs[g].x + (int) std::round (off),
                           proGlyphs[g].bottom, 1.0f, rnd() < 0.5f ? px::pal::ember : accent, 0.6f);
            }
            else drawGlyph (cell, proGlyphs[g].rows, proGlyphs[g].numRows, proGlyphs[g].x, proGlyphs[g].bottom, 1.0f);
        }

        // particles (logo units -> sub-cell pixels)
        for (const auto& p : parts)
        {
            if (p.life <= 0.0f) continue;
            const int x = (int) std::floor (cx + (p.x - centreX) * s * zoom);
            const int y = (int) std::floor (cy - (p.y - centreY) * s * zoom);
            const px::RGB col = p.kind == 0 ? px::mix (0x241f26, px::pal::smoke, std::min (1.0f, p.life))
                                            : px::mix (px::pal::rust, px::pal::ember, std::min (1.0f, p.life * 2.0f));
            if (px::Canvas::bayer (x, y, fade)) c.set (x, y, col);
            if (p.kind == 0 && s >= 3.0f && px::Canvas::bayer (x + 1, y, fade)) c.set (x + 1, y, col);
        }
    }

private:
    // ---- logo geometry, logo units, y up from the baseline
    static constexpr int logoW = 45;
    static constexpr int nX = 0, dashX = 8, stemX = 16;
    static constexpr int crossBottom = -1, crossTop = 15, barY = 5, breakY = 12; // bar occupies barY..barY+1
    static constexpr float finalBend = 100.0f; // degrees: a little past horizontal, so the hook droops like an f

    static constexpr const char* glyphN[7]    = { "#####.", "######", "##..##", "##..##", "##..##", "##..##", "##..##" };
    static constexpr const char* glyphDash[7] = { "....", "....", "....", "####", "####", "....", "...." };
    static constexpr const char* glyphDot[2]  = { "##", "##" };
    static constexpr const char* glyphP[9]    = { "#####.", "######", "##..##", "##..##", "##..##", "######", "#####.", "##....", "##...." };
    static constexpr const char* glyphR[7]    = { "##.###", "######", "###...", "##....", "##....", "##....", "##...." };
    static constexpr const char* glyphO[7]    = { ".####.", "######", "##..##", "##..##", "##..##", "######", ".####." };

    struct ProGlyph { const char* const* rows; int numRows, x, bottom; };
    static constexpr ProGlyph proGlyphs[4] = { { glyphDot, 2, 22, 0 }, { glyphP, 9, 25, -2 }, { glyphR, 7, 32, 0 }, { glyphO, 7, 39, 0 } };

    struct Particle { float x = 0, y = 0, vx = 0, vy = 0, life = 0; int kind = 0; }; // 0 dirt, 1 splinter
    struct Mote { float x = 0, y = 0, ph = 0; };

    float rnd() noexcept
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (float) (rng >> 8) * (1.0f / 16777216.0f);
    }

    void spawn (float x, float y, float vx, float vy, float life, int kind) noexcept
    {
        for (auto& p : parts)
            if (p.life <= 0.0f) { p = { x, y, vx, vy, life, kind }; return; }
    }

    /** Letters: bright top, darker towards the baseline, a one-pixel shadow to the lower right (in canvas pixels
        it is the cell's own bottom/right edge darkened, so it scales with the logo). */
    template <typename Cell>
    void drawGlyph (Cell& cell, const char* const* rows, int numRows, int x0, int bottom, float appear,
                    px::RGB tint = 0, float density = 1.0f)
    {
        for (int j = 0; j < numRows; ++j)
            for (int i = 0; rows[j][i] != 0; ++i)
            {
                if (rows[j][i] != '#') continue;
                const int ly = bottom + numRows - 1 - j;
                if (density < 1.0f && rnd() > density) continue;
                px::RGB col = tint != 0 ? tint : px::mix (letters, px::pal::smoke, std::clamp (0.45f - (float) ly * 0.06f, 0.0f, 0.6f));
                if (tint == 0 && (j == 0 || rows[j - 1][i] != '#')) col = px::mix (col, 0xfff4e0, 0.25f); // top edges catch light
                col = px::mix (px::pal::voidC, col, appear);
                cell ((float) (x0 + i), (float) ly, col);
            }
    }

    px::RGB crossCol (int lx, int ly, float flash) const
    {
        // left column lit, right column in shade, a breathing ember after it has become the f
        px::RGB col = lx == stemX ? px::mix (accent, px::pal::ember, 0.35f) : accent;
        if (lx == stemX + 1) col = px::mix (accent, px::pal::rust, 0.35f);
        if (ly > barY + 1 && lx < stemX) col = px::mix (accent, px::pal::ember, 0.2f);
        return px::mix (col, 0xfff1e0, flash);
    }

    template <typename Cell>
    void drawCross (Cell& cell)
    {
        using namespace timeline;
        if (t < fallStart) return;

        // fall: accelerating from far above, lands exactly at impact
        float drop = 0.0f;
        if (t < impact)
        {
            const float u = (t - fallStart) / (impact - fallStart);
            drop = 60.0f * (1.0f - u * u);
        }
        const float flash = (t >= impact && t < impact + 0.07f) ? 0.8f : 0.0f;
        const float quiver = (t > impact && t < impact + 0.3f) ? std::sin ((t - impact) * 80.0f) * 0.5f * (1.0f - (t - impact) / 0.3f) : 0.0f;

        // motion trail while falling
        if (t < impact)
            for (int k = 1; k <= 3; ++k)
                for (int ly = crossBottom; ly <= crossTop; ++ly)
                    for (int lx = stemX; lx <= stemX + 1; ++lx)
                        if (rnd() < 0.35f / (float) k)
                            cell ((float) lx, (float) ly + drop + (float) (k * 3), px::mix (px::pal::voidC, px::pal::rust, 0.8f / (float) k));

        const bool broken = t >= crack;
        float angle = 0.0f; // degrees, clockwise
        if (t >= bendStart)
        {
            const float u = std::clamp ((t - bendStart) / (bendEnd - bendStart), 0.0f, 1.0f);
            constexpr float c1 = 1.9f, c3 = c1 + 1.0f; // ease-out-back: snaps past, settles
            const float e = 1.0f + c3 * std::pow (u - 1.0f, 3.0f) + c1 * std::pow (u - 1.0f, 2.0f);
            angle = finalBend * e;
        }

        // stem + bar (below the break once it has cracked)
        const int stemTop = broken ? breakY - 1 : crossTop;
        for (int ly = crossBottom; ly <= stemTop; ++ly)
            for (int lx = stemX; lx <= stemX + 1; ++lx)
            {
                const float y = (float) ly + drop + quiver;
                if (t >= impact && ly < 0) continue; // buried
                cell ((float) lx, y, crossCol (lx, ly, flash));
            }
        for (int ly = barY; ly <= barY + 1; ++ly)
            for (int lx = stemX - 3; lx <= stemX + 4; ++lx)
                if (lx < stemX || lx > stemX + 1)
                    cell ((float) lx, (float) ly + drop + quiver, crossCol (lx, ly, flash));

        if (! broken)
            return;

        // crack glow on the right edge of the break while it still stands
        if (t < bendStart + 0.05f)
            for (int lx = stemX; lx <= stemX + 1; ++lx)
                cell ((float) lx, (float) breakY - 0.0f, rnd() < 0.6f ? px::pal::ember : accent);

        // the broken top (2 x 4 cells), rotated clockwise about the break's top-left corner (stemX, breakY).
        // Pixel-art rotation: every target cell samples the source by inverse rotation (nearest), so it stays blocky.
        const float a = juce::degreesToRadians (angle), ca = std::cos (a), sa = std::sin (a);
        const int pieceH = crossTop - breakY + 1;
        for (int ty = breakY - 4; ty <= breakY + pieceH + 1; ++ty)
            for (int tx = stemX - 2; tx <= stemX + pieceH + 1; ++tx)
            {
                const float dx = (float) tx + 0.5f - (float) stemX, dy = (float) ty + 0.5f - (float) breakY;
                // inverse of clockwise rotation = counter-clockwise
                const float sx = dx * ca - dy * sa, sy = dx * sa + dy * ca;
                if (sx < 0.0f || sx >= 2.0f || sy < 0.0f || sy >= (float) pieceH) continue;
                const int srcX = stemX + (int) sx, srcY = breakY + (int) sy;
                px::RGB col = crossCol (srcX, srcY, 0.0f);
                if ((int) sy == 0 && angle > 5.0f && angle < finalBend - 2.0f) col = px::mix (col, px::pal::ember, 0.5f); // raw break edge
                cell ((float) tx, (float) ty, col);
            }

        // once it is an f: the hinge smoulders
        if (t > bendEnd)
        {
            const float b = 0.5f + 0.5f * std::sin ((t - bendEnd) * 7.0f);
            cell ((float) stemX, (float) breakY - 1, px::mix (accent, px::pal::ember, 0.3f + 0.5f * b));
        }
    }

    px::RGB accent, letters;
    float t = 0.0f;
    bool active = false, impactDone = false, crackDone = false, settleDone = false;
    std::array<Particle, 64> parts {};
    std::array<Mote, 24> motes {};
    uint32_t rng = 0x51f15e5u;
};
} // namespace nf
