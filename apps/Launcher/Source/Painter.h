#pragma once
#include "Model.h"
#include <pixelui/PixelFont.h>

namespace nfl
{
using Rect = juce::Rectangle<float>;

enum class Theme { glass, pixel, rack };
enum class Role { logo, title, heading, body, small, label };
enum class Btn { primary, quiet, danger, disabled };
enum class Icon { grid, flame, rack, box, refresh, search, close, download, check, trash };

/** The part of a plugin render shown in a slot. Pixel slots stay 1:1 with the canvas, so the art is never resampled. */
inline juce::Rectangle<int> heroCrop (const Plugin& plugin, Rect r, Theme theme)
{
    const int W = plugin.hero.getWidth(), H = plugin.hero.getHeight();
    if (W <= 0 || H <= 0 || r.isEmpty()) return {};
    int sw, sh;
    if (theme == Theme::pixel && W < 600)
    {
        sw = juce::jmin (W, juce::roundToInt (r.getWidth() / 2));
        sh = juce::jmin (H, juce::roundToInt (r.getHeight() / 2));
    }
    else
    {
        const float aspect = r.getWidth() / r.getHeight();
        if ((float) W / (float) H > aspect) { sh = H; sw = juce::jmax (1, juce::roundToInt ((float) H * aspect)); }
        else                                { sw = W; sh = juce::jmax (1, juce::roundToInt ((float) W / aspect)); }
    }
    return { (int) ((float) (W - sw) * plugin.focusX), (int) ((float) (H - sh) * plugin.focusY), sw, sh };
}

/** Cached full-window material for one theme: sharp background and its frosted copy. */
struct Backdrop
{
    juce::Image sharp, frosted;

    void build (int w, int h, Theme theme, bool dark)
    {
        sharp = juce::Image (juce::Image::RGB, w, h, true, juce::SoftwareImageType());
        if (theme == Theme::glass) paintGlass (w, h, dark);
        else if (theme == Theme::rack) paintRack (w, h, dark);
        else { juce::Graphics g (sharp); g.fillAll (juce::Colour (0xff060608)); }
        auto small = sharp.rescaled (juce::jmax (8, w / 16), juce::jmax (8, h / 16), juce::Graphics::highResamplingQuality);
        frosted = small.rescaled (w, h, juce::Graphics::highResamplingQuality);
    }

private:
    void orb (juce::Graphics& g, float x, float y, float r, juce::Colour c)
    {
        g.setGradientFill ({ c, x, y, c.withAlpha (0.0f), x + r, y, true });
        g.fillEllipse (x - r, y - r, r * 2, r * 2);
    }

    void paintGlass (int w, int h, bool dark)
    {
        const float W = (float) w, H = (float) h, m = (float) juce::jmax (w, h);
        {
            juce::Graphics g (sharp);
            g.setGradientFill ({ juce::Colour (dark ? 0xff090a10 : 0xfff5f6fa), 0, 0,
                                 juce::Colour (dark ? 0xff0e1018 : 0xffe6e9f2), W, H, false });
            g.fillAll();
            const float a = dark ? 0.40f : 0.62f;
            orb (g, W * 0.10f, H * 0.06f, m * 0.40f, juce::Colour (dark ? 0xff3b3fd8 : 0xffb9c3ff).withAlpha (a));
            orb (g, W * 0.92f, H * 0.04f, m * 0.34f, juce::Colour (dark ? 0xff0b8f92 : 0xffb5efe6).withAlpha (a * 0.85f));
            orb (g, W * 0.74f, H * 1.02f, m * 0.42f, juce::Colour (dark ? 0xff8f2bb0 : 0xfff6d5ea).withAlpha (a * 0.8f));
            orb (g, W * 0.06f, H * 1.00f, m * 0.28f, juce::Colour (dark ? 0xff1d4fc4 : 0xffcfe0ff).withAlpha (a * 0.8f));
        }
        // Fine grain keeps the long gradients from banding.
        juce::Image::BitmapData data (sharp, juce::Image::BitmapData::readWrite);
        juce::Random rng (7);
        for (int y = 0; y < h; ++y)
        {
            auto* row = data.getLinePointer (y);
            for (int x = 0; x < w; ++x, row += data.pixelStride)
            {
                const int n = rng.nextInt (5) - 2;
                for (int c = 0; c < 3; ++c) row[c] = (juce::uint8) juce::jlimit (0, 255, row[c] + n);
            }
        }
    }

    void paintRack (int w, int h, bool dark)
    {
        juce::Image::BitmapData data (sharp, juce::Image::BitmapData::writeOnly);
        juce::Random rng (19);
        const int base = dark ? 25 : 204;
        std::vector<int> brushed ((size_t) w);
        int walk = 0;
        for (auto& b : brushed) { walk = juce::jlimit (-4, 4, walk + rng.nextInt (3) - 1); b = walk; }
        for (int y = 0; y < h; ++y)
        {
            auto* row = data.getLinePointer (y);
            for (int x = 0; x < w; ++x, row += data.pixelStride)
            {
                const int v = base + brushed[(size_t) x] / 2 + rng.nextInt (5) - 2 - (int) (9.0f * (float) y / (float) h);
                row[2] = (juce::uint8) juce::jlimit (0, 255, v + (dark ? 0 : 3));
                row[1] = (juce::uint8) juce::jlimit (0, 255, v + (dark ? 0 : 1));
                row[0] = (juce::uint8) juce::jlimit (0, 255, v + (dark ? 2 : -8));
            }
        }
    }
};

/** Keeps every theme's material ready, so a morph never rebuilds a background, plus one nine-slice soft shadow. */
class Materials
{
public:
    const Backdrop& get (int w, int h, Theme theme, bool dark)
    {
        if (w != width || h != height)
        {
            width = w; height = h;
            for (auto& b : entries) b = {};
        }
        auto& entry = entries[theme == Theme::pixel ? 4 : (theme == Theme::rack ? 2 : 0) + (dark ? 1 : 0)];
        if (! entry.sharp.isValid()) entry.build (w, h, theme, dark);
        return entry;
    }

    const juce::Image& shadow()
    {
        if (! softShadow.isValid())
        {
            softShadow = juce::Image (juce::Image::ARGB, 96, 96, true, juce::SoftwareImageType());
            juce::Graphics g (softShadow);
            juce::Path path;
            path.addRoundedRectangle (24.0f, 24.0f, 48.0f, 48.0f, 14.0f);
            juce::DropShadow (juce::Colours::black, 24, {}).drawForPath (g, path);
        }
        return softShadow;
    }

private:
    Backdrop entries[5];
    juce::Image softShadow;
    int width = 0, height = 0;
};

/** One drawing vocabulary, three materials. */
class Painter
{
public:
    Painter (juce::Graphics& graphics, Materials& materialSet, Theme t, bool isDark, int width, int height, double seconds)
        : g (graphics), materials (materialSet), bd (materialSet.get (width, height, t, isDark)), theme (t), dark (isDark),
          w (width), h (height), time (seconds),
          canvas (t == Theme::pixel ? juce::jmax (1, width / 2) : 1, t == Theme::pixel ? juce::jmax (1, height / 2) : 1) {}

    Theme getTheme() const { return theme; }
    bool isDark() const { return dark; }

    juce::Colour fg() const
    {
        if (theme == Theme::pixel) return juce::Colour (0xffd8cfbd);
        if (theme == Theme::rack) return juce::Colour (dark ? 0xffece6d8 : 0xff1f1d19);
        return juce::Colour (dark ? 0xfff5f6fa : 0xff10131c);
    }

    juce::Colour muted() const
    {
        if (theme == Theme::pixel) return juce::Colour (0xff8f8a9a);
        if (theme == Theme::rack) return juce::Colour (dark ? 0xff9a9485 : 0xff5a5448);
        return juce::Colour (dark ? 0xff9aa2b4 : 0xff5a6374);
    }

    juce::Colour accent() const
    {
        if (theme == Theme::pixel) return juce::Colour (0xffe0202f);
        if (theme == Theme::rack) return juce::Colour (dark ? 0xffffb238 : 0xffb5400c);
        return juce::Colour (dark ? 0xff7c88ff : 0xff4353e6);
    }

    void background()
    {
        if (theme != Theme::pixel) { g.drawImageAt (bd.sharp, 0, 0); return; }
        pixelBackground (0, 0, canvas.width(), canvas.height());
    }

    void beginClip (Rect r)
    {
        if (theme != Theme::pixel) { g.saveState(); g.reduceClipRegion (r.getSmallestIntegerContainer()); }
    }

    void endClip (Rect r)
    {
        if (theme != Theme::pixel) { g.restoreState(); return; }
        const auto c = r.getSmallestIntegerContainer();
        const int x = c.getX() / 2, y = c.getY() / 2, right = c.getRight() / 2, bottom = c.getBottom() / 2;
        pixelBackground (0, 0, canvas.width(), y);
        pixelBackground (0, bottom, canvas.width(), canvas.height() - bottom);
        pixelBackground (0, y, x, bottom - y);
        pixelBackground (right, y, canvas.width() - right, bottom - y);
    }

    void scrim (float amount)
    {
        if (amount <= 0.001f) return;
        if (theme == Theme::pixel)
        {
            canvas.ditherRect (0, 0, canvas.width(), canvas.height(), px::pal::voidC, amount * 0.74f);
            return;
        }
        g.setColour (juce::Colours::black.withAlpha ((dark || theme == Theme::rack ? 0.52f : 0.22f) * amount));
        g.fillAll();
    }

    void panel (Rect r, float radius = 16.0f, bool raised = false)
    {
        if (theme == Theme::pixel) { pixelPanel (r, raised); return; }
        if (theme == Theme::rack)  { rackPanel (r, raised); return; }

        softShadow (r, dark ? (raised ? 0.52f : 0.30f) : (raised ? 0.20f : 0.09f), raised ? 12.0f : 5.0f);
        juce::Path path;
        path.addRoundedRectangle (r, radius);
        {
            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (path);
            g.setOpacity (1.0f); // images inherit the alpha of the last colour
            g.drawImageAt (bd.frosted, 0, 0);
            if (raised) // overlays sit on busy content and need a denser pane to stay readable
            {
                g.setColour (juce::Colour (dark ? 0xe8101219 : 0xecf4f6fb));
                g.fillPath (path);
            }
            g.setGradientFill ({ juce::Colours::white.withAlpha (dark ? 0.105f : 0.74f), r.getX(), r.getY(),
                                 juce::Colours::white.withAlpha (dark ? 0.035f : 0.48f), r.getRight(), r.getBottom(), false });
            g.fillPath (path);
            // Light caught along the top of the pane.
            g.setGradientFill ({ juce::Colours::white.withAlpha (dark ? 0.07f : 0.40f), 0, r.getY(),
                                 juce::Colours::transparentWhite, 0, r.getY() + 46.0f, false });
            g.fillRect (r.withHeight (46.0f));
        }
        g.setGradientFill ({ juce::Colours::white.withAlpha (dark ? 0.30f : 1.0f), r.getX(), r.getY(),
                             juce::Colours::white.withAlpha (dark ? 0.045f : 0.42f), r.getRight(), r.getBottom(), false });
        g.strokePath (path, juce::PathStrokeType (1.0f));
        if (! dark)
        {
            g.setColour (juce::Colour (0x12101828));
            g.drawRoundedRectangle (r.expanded (0.75f), radius + 0.75f, 0.75f);
        }
    }

    void text (const juce::String& s, Rect r, Role role, juce::Justification j, juce::Colour c, int maxLines = 1)
    {
        if (theme == Theme::pixel) { pixelText (s, r, role, j, c, maxLines); return; }
        g.setColour (c);
        g.setFont (fontFor (role));
        const bool caps = theme == Theme::rack && (role == Role::title || role == Role::label || role == Role::heading);
        const auto shown = caps ? s.toUpperCase() : s;
        if (maxLines > 1) g.drawFittedText (shown, r.getSmallestIntegerContainer(), j, maxLines, 1.0f);
        else g.drawText (shown, r, j, true);
    }

    void button (Rect r, const juce::String& label, Btn kind, float hover, juce::Colour tint)
    {
        if (theme == Theme::pixel) { pixelButton (r, label, kind, hover, tint); return; }
        if (theme == Theme::rack)  { rackButton (r, label, kind, hover, tint); return; }

        const float radius = 9.0f;
        juce::Colour ink;
        if (kind == Btn::primary)
        {
            const auto top = tint.brighter (0.16f + hover * 0.16f), bottom = tint.darker (0.08f - hover * 0.08f);
            g.setColour (tint.withAlpha (0.28f + hover * 0.18f));
            g.fillRoundedRectangle (r.translated (0, 3.0f).reduced (2.0f, 0), radius);
            g.setGradientFill ({ top, 0, r.getY(), bottom, 0, r.getBottom(), false });
            g.fillRoundedRectangle (r, radius);
            g.setColour (juce::Colours::white.withAlpha (0.28f));
            g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
            ink = tint.getPerceivedBrightness() > 0.62f ? juce::Colour (0xff0e1016) : juce::Colours::white;
        }
        else if (kind == Btn::danger)
        {
            g.setColour (juce::Colour (0xffe5484d).withAlpha (0.12f + hover * 0.14f));
            g.fillRoundedRectangle (r, radius);
            g.setColour (juce::Colour (0xffe5484d).withAlpha (0.34f));
            g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
            ink = juce::Colour (dark ? 0xffff8589 : 0xffc62a2f);
        }
        else
        {
            g.setColour (fg().withAlpha ((kind == Btn::disabled ? 0.045f : 0.075f) + hover * 0.07f));
            g.fillRoundedRectangle (r, radius);
            g.setColour (fg().withAlpha (0.09f));
            g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
            ink = kind == Btn::disabled ? muted() : fg();
        }
        text (label, r, Role::small, juce::Justification::centred, ink);
    }

    void navItem (Rect r, const juce::String& label, Icon glyph, bool active, float hover, int count)
    {
        if (theme == Theme::pixel)
        {
            const auto c = pix (r);
            if (active)
            {
                canvas.fillRect (c.getX(), c.getY(), c.getWidth(), c.getHeight(), px::pal::rust);
                canvas.ditherRect (c.getX() + c.getWidth() / 2, c.getY(), c.getWidth() / 2, c.getHeight(), px::pal::ink, 0.5f);
                canvas.fillRect (c.getX(), c.getY(), 2, c.getHeight(), px::pal::ember);
            }
            else if (hover > 0.3f) canvas.fillRect (c.getX(), c.getY(), c.getWidth(), c.getHeight(), px::pal::iron);
        }
        else if (theme == Theme::rack)
        {
            g.setGradientFill ({ juce::Colours::black.withAlpha (active ? 0.50f : 0.20f + hover * 0.10f), 0, r.getY(),
                                 juce::Colours::black.withAlpha (active ? 0.28f : 0.08f), 0, r.getBottom(), false });
            g.fillRoundedRectangle (r, 2.5f);
            g.setColour (juce::Colours::white.withAlpha (dark ? 0.07f : 0.30f));
            g.drawLine (r.getX() + 2, r.getBottom() + 0.5f, r.getRight() - 2, r.getBottom() + 0.5f);
            led (r.getRight() - 15, r.getCentreY(), active, accent());
        }
        else if (active || hover > 0.01f)
        {
            g.setColour (active ? accent().withAlpha (dark ? 0.26f : 0.13f) : fg().withAlpha (hover * 0.06f));
            g.fillRoundedRectangle (r, 10.0f);
            if (active)
            {
                g.setColour (accent().withAlpha (dark ? 0.46f : 0.30f));
                g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
            }
        }

        const auto ink = active ? (theme == Theme::glass ? fg() : theme == Theme::rack ? accent() : fg()) : muted();
        icon (glyph, Rect (r.getX() + 12, r.getCentreY() - 8, 16, 16), ink);
        text (label, r.withTrimmedLeft (38).withTrimmedRight (34), Role::body, juce::Justification::centredLeft, active ? fg() : muted());
        if (count > 0)
            badge (Rect (r.getRight() - (theme == Theme::rack ? 54.0f : 34.0f), r.getCentreY() - 10, 24, 20), juce::String (count));
    }

    void badge (Rect r, const juce::String& s)
    {
        if (theme == Theme::pixel)
        {
            const auto c = pix (r);
            canvas.fillRect (c.getX(), c.getY(), c.getWidth(), c.getHeight(), px::pal::blood);
            canvas.hline (c.getX(), c.getRight() - 1, c.getY(), px::pal::ember);
            px::font::drawCentred (canvas, c.getCentreX(), c.getCentreY() - 2, s.toRawUTF8(), 0xffffff);
            return;
        }
        g.setColour (accent());
        g.fillRoundedRectangle (r, theme == Theme::glass ? r.getHeight() * 0.5f : 2.0f);
        text (s, r, Role::label, juce::Justification::centred, theme == Theme::rack && dark ? juce::Colours::black : juce::Colours::white);
    }

    void chip (Rect r, const juce::String& label, juce::Colour tint)
    {
        if (theme == Theme::pixel)
        {
            const auto c = pix (r);
            canvas.fillRect (c.getX(), c.getY(), c.getWidth(), c.getHeight(), px::pal::voidC);
            canvas.rect (c.getX(), c.getY(), c.getWidth(), c.getHeight(), rgb (tint));
            px::font::drawCentred (canvas, c.getCentreX(), c.getCentreY() - 2, ascii (label).toRawUTF8(), rgb (tint));
            return;
        }
        g.setColour (juce::Colour (dark || theme == Theme::rack ? 0xcc0b0c12 : 0xe6ffffff));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (tint.withAlpha (0.55f));
        g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() * 0.5f, 1.0f);
        g.setColour (tint);
        g.fillEllipse (r.getX() + 8, r.getCentreY() - 2.5f, 5, 5);
        g.setFont (fontFor (Role::label));
        g.setColour (dark || theme == Theme::rack ? juce::Colours::white : juce::Colour (0xff141824));
        g.drawText (label, r.withTrimmedLeft (17).withTrimmedRight (6), juce::Justification::centredLeft, false);
    }

    float chipWidth (const juce::String& label) const
    {
        if (theme == Theme::pixel) return (float) (px::font::textWidth (ascii (label).toRawUTF8()) + 8) * 2.0f;
        return juce::GlyphArrangement::getStringWidth (fontFor (Role::label), label) + 25.0f;
    }

    void bar (Rect r, float value, juce::Colour tint)
    {
        value = juce::jlimit (0.0f, 1.0f, value);
        if (theme == Theme::pixel)
        {
            const auto c = pix (r);
            canvas.fillRect (c.getX(), c.getY(), c.getWidth(), c.getHeight(), px::pal::iron);
            const int segments = juce::jmax (1, c.getWidth() / 3), lit = (int) std::round ((float) segments * value);
            for (int i = 0; i < lit; ++i)
                canvas.fillRect (c.getX() + i * 3, c.getY(), 2, c.getHeight(), i == lit - 1 ? 0xffffff : rgb (tint));
            return;
        }
        const float radius = theme == Theme::glass ? r.getHeight() * 0.5f : 0.5f;
        g.setColour (fg().withAlpha (0.12f));
        g.fillRoundedRectangle (r, radius);
        const auto filled = r.withWidth (juce::jmax (r.getHeight(), r.getWidth() * value));
        g.setGradientFill ({ tint.darker (0.2f), filled.getX(), 0, tint.brighter (0.4f), filled.getRight(), 0, false });
        g.fillRoundedRectangle (filled, radius);
        g.setColour (tint.withAlpha (0.35f));
        g.fillEllipse (filled.getRight() - 7, filled.getCentreY() - 7, 14, 14);
    }

    void divider (Rect r)
    {
        if (theme == Theme::pixel) { const auto c = pix (r); for (int x = c.getX(); x < c.getRight(); x += 2) canvas.set (x, c.getY(), px::pal::ash); return; }
        g.setColour (fg().withAlpha (0.11f));
        g.fillRect (r.withHeight (1.0f));
        if (theme == Theme::rack)
        {
            g.setColour (juce::Colours::white.withAlpha (dark ? 0.05f : 0.34f));
            g.fillRect (r.translated (0, 1.0f).withHeight (1.0f));
        }
    }

    /** The plugin's real interface in a slot, framed for the current material. */
    void hero (const Plugin& q, Rect r, float radius, bool visible = true)
    {
        if (theme == Theme::pixel)
        {
            const auto c = pix (r);
            canvas.fillRect (c.getX(), c.getY(), c.getWidth(), c.getHeight(), px::pal::voidC);
            if (visible && q.hero.isValid())
            {
                const auto crop = heroCrop (q, r, theme);
                juce::Image::BitmapData data (q.hero, juce::Image::BitmapData::readOnly);
                const int ox = c.getX() + (c.getWidth() - crop.getWidth()) / 2, oy = c.getY() + (c.getHeight() - crop.getHeight()) / 2;
                for (int y = 0; y < crop.getHeight(); ++y)
                    for (int x = 0; x < crop.getWidth(); ++x)
                        canvas.set (ox + x, oy + y, data.getPixelColour (crop.getX() + x, crop.getY() + y).getARGB() & 0xffffffu);
            }
            canvas.rect (c.getX(), c.getY(), c.getWidth(), c.getHeight(), px::scale (rgb (q.accent), 0.62f));
            return;
        }

        juce::Path path;
        path.addRoundedRectangle (r, radius);
        g.setColour (juce::Colour (0xff08080b));
        g.fillPath (path);
        if (visible && q.hero.isValid())
        {
            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (path);
            g.setOpacity (1.0f);
            const auto crop = heroCrop (q, r, theme);
            g.setImageResamplingQuality (q.hero.getWidth() < 600 && r.getWidth() >= (float) crop.getWidth()
                                             ? juce::Graphics::lowResamplingQuality : juce::Graphics::highResamplingQuality);
            g.drawImage (q.hero, juce::roundToInt (r.getX()), juce::roundToInt (r.getY()), juce::roundToInt (r.getWidth()), juce::roundToInt (r.getHeight()),
                         crop.getX(), crop.getY(), crop.getWidth(), crop.getHeight());
        }
        if (theme == Theme::glass)
        {
            g.setColour (juce::Colours::white.withAlpha (dark ? 0.14f : 0.55f));
            g.strokePath (path, juce::PathStrokeType (1.0f));
        }
    }

    void logo (Rect r)
    {
        if (theme == Theme::pixel)
        {
            const auto c = pix (r);
            const int y = c.getCentreY() - 5;
            px::font::drawText (canvas, c.getX() + 1, y + 1, "N-F.PRO", px::pal::rust, 2);
            px::font::drawText (canvas, c.getX(), y, "N-", px::pal::bone, 2);
            px::font::drawText (canvas, c.getX() + 16, y, "F", px::pal::ember, 2);
            px::font::drawText (canvas, c.getX() + 24, y, ".PRO", px::pal::bone, 2);
            return;
        }
        juce::AttributedString s;
        const auto font = fontFor (Role::logo);
        s.append ("n-", font, fg());
        s.append ("f", font, accent());
        s.append (".pro", font, fg());
        s.setJustification (juce::Justification::centredLeft);
        s.draw (g, r);
    }

    void icon (Icon id, Rect r, juce::Colour c)
    {
        if (theme == Theme::pixel) { pixelIcon (id, r, c); return; }
        const float x = r.getX(), y = r.getY(), u = r.getWidth() / 16.0f;
        const auto P = [&] (float a, float b) { return juce::Point<float> (x + a * u, y + b * u); };
        juce::Path path;
        const auto seg = [&] (float a, float b, float c2, float d) { path.startNewSubPath (P (a, b)); path.lineTo (P (c2, d)); };
        switch (id)
        {
            case Icon::grid:
                for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j)
                    path.addRoundedRectangle (x + (1.5f + (float) i * 7.5f) * u, y + (1.5f + (float) j * 7.5f) * u, 5.5f * u, 5.5f * u, 1.4f * u);
                break;
            case Icon::flame:
                path.startNewSubPath (P (8, 1));
                path.cubicTo (P (9, 5), P (13, 6), P (13, 10));
                path.cubicTo (P (13, 13), P (10.5f, 15), P (8, 15));
                path.cubicTo (P (5.5f, 15), P (3, 13), P (3, 10));
                path.cubicTo (P (3, 8), P (4.5f, 7), P (5, 5.5f));
                path.cubicTo (P (6, 6.5f), P (6.5f, 7), P (7, 7));
                path.cubicTo (P (7.5f, 5), P (7, 3), P (8, 1));
                break;
            case Icon::rack:
                path.addRoundedRectangle (x + 1.5f * u, y + 2 * u, 13 * u, 5 * u, 1 * u);
                path.addRoundedRectangle (x + 1.5f * u, y + 9 * u, 13 * u, 5 * u, 1 * u);
                seg (4, 4.5f, 4.1f, 4.5f); seg (4, 11.5f, 4.1f, 11.5f);
                seg (8, 4.5f, 12, 4.5f); seg (8, 11.5f, 12, 11.5f);
                break;
            case Icon::box:
                path.startNewSubPath (P (8, 1.5f)); path.lineTo (P (14, 4.7f)); path.lineTo (P (14, 11.3f));
                path.lineTo (P (8, 14.5f)); path.lineTo (P (2, 11.3f)); path.lineTo (P (2, 4.7f)); path.closeSubPath();
                seg (2, 4.7f, 8, 8); seg (14, 4.7f, 8, 8); seg (8, 8, 8, 14.5f);
                break;
            case Icon::refresh:
                path.addCentredArc (x + 8 * u, y + 8 * u, 5.8f * u, 5.8f * u, 0.0f, 0.5f, 5.3f, true);
                seg (12.8f, 1.8f, 12.9f, 5.2f); seg (12.9f, 5.2f, 9.6f, 5.2f);
                break;
            case Icon::search:
                path.addEllipse (x + 1.5f * u, y + 1.5f * u, 10 * u, 10 * u);
                seg (10, 10, 14.5f, 14.5f);
                break;
            case Icon::close:
                seg (3.5f, 3.5f, 12.5f, 12.5f); seg (12.5f, 3.5f, 3.5f, 12.5f);
                break;
            case Icon::download:
                seg (8, 2, 8, 10.5f); seg (4.5f, 7.2f, 8, 10.7f); seg (11.5f, 7.2f, 8, 10.7f); seg (2.5f, 14, 13.5f, 14);
                break;
            case Icon::check:
                path.startNewSubPath (P (2.5f, 8.5f)); path.lineTo (P (6.5f, 12.5f)); path.lineTo (P (13.5f, 3.5f));
                break;
            case Icon::trash:
                seg (2.5f, 4, 13.5f, 4); seg (6, 4, 6.5f, 1.8f); seg (6.5f, 1.8f, 9.5f, 1.8f); seg (9.5f, 1.8f, 10, 4);
                path.startNewSubPath (P (3.8f, 4)); path.lineTo (P (4.6f, 14.2f)); path.lineTo (P (11.4f, 14.2f)); path.lineTo (P (12.2f, 4));
                break;
        }
        g.setColour (c);
        g.strokePath (path, juce::PathStrokeType (1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    /** Small control that sits on top of artwork, so it keeps its contrast in every mode. */
    void iconButton (Rect r, Icon id, float hover)
    {
        if (theme == Theme::pixel)
        {
            const auto c = pix (r);
            canvas.fillRect (c.getX(), c.getY(), c.getWidth(), c.getHeight(), hover > 0.3f ? px::pal::blood : px::pal::voidC);
            canvas.rect (c.getX(), c.getY(), c.getWidth(), c.getHeight(), px::pal::bone);
            pixelIcon (id, r, juce::Colours::white);
            return;
        }
        const float radius = theme == Theme::glass ? 9.0f : 2.5f;
        g.setColour (juce::Colours::black.withAlpha (0.62f + hover * 0.26f));
        g.fillRoundedRectangle (r, radius);
        g.setColour (juce::Colours::white.withAlpha (0.28f + hover * 0.30f));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
        icon (id, r.withSizeKeepingCentre (14, 14), juce::Colours::white);
    }

    void caret (Rect r, juce::Colour c)
    {
        if (theme == Theme::pixel) { const auto q = pix (r); canvas.fillRect (q.getX(), q.getCentreY() - 3, 3, 6, rgb (c)); return; }
        g.setColour (c);
        g.fillRect (r);
    }

    float textWidth (const juce::String& s, Role role) const
    {
        if (theme == Theme::pixel)
            return (float) px::font::textWidth (ascii (s).toRawUTF8(), role == Role::title || role == Role::logo ? 2 : 1) * 2.0f;
        return juce::GlyphArrangement::getStringWidth (fontFor (role), theme == Theme::rack && role == Role::heading ? s.toUpperCase() : s);
    }

    // ---------------------------------------------------------------- series furniture
    /** Pixel card: a cartridge with a numbered header strip. */
    void cartridge (Rect r, int number, const juce::String& name, const juce::String& tag, juce::Colour tint, bool raised)
    {
        const auto c = pix (r);
        const int x = c.getX(), y = c.getY(), rw = c.getWidth(), rh = c.getHeight();
        canvas.ditherRect (x + 3, y + rh, rw, 3, 0x000000, 0.75f);
        canvas.fillRect (x + 1, y, rw - 2, rh, raised ? px::pal::iron : px::pal::ink);
        canvas.fillRect (x, y + 1, rw, rh - 2, raised ? px::pal::iron : px::pal::ink);
        const px::RGB edge = raised ? rgb (tint) : px::pal::ash;
        canvas.hline (x + 1, x + rw - 2, y, edge);
        canvas.hline (x + 1, x + rw - 2, y + rh - 1, edge);
        canvas.vline (x, y + 1, y + rh - 2, edge);
        canvas.vline (x + rw - 1, y + 1, y + rh - 2, edge);

        const px::RGB strip = px::scale (rgb (tint), 0.30f);
        canvas.fillRect (x + 1, y + 1, rw - 2, 13, strip);
        canvas.ditherRect (x + rw / 2, y + 1, rw / 2 - 1, 13, px::pal::ink, 0.5f);
        canvas.fillRect (x + 1, y + 14, rw - 2, 1, rgb (tint));
        const auto index = juce::String (number).paddedLeft ('0', 2);
        px::font::drawText (canvas, x + 5, y + 5, index.toRawUTF8(), rgb (tint));
        px::font::drawText (canvas, x + 17, y + 5, ascii (name).toRawUTF8(), 0xffffff);
        px::font::drawRight (canvas, x + rw - 5, y + 5, ascii (tag).toRawUTF8(), px::pal::bone);
        // Registration ticks, like a printed cartridge label.
        canvas.set (x + 2, y + rh - 3, px::pal::smoke);
        canvas.set (x + rw - 3, y + rh - 3, px::pal::smoke);
    }

    /** Pixel page furniture: a large dithered inverted cross behind the grid and a status line. */
    void pixelSigil (Rect r)
    {
        const auto c = pix (r);
        const int cx = c.getCentreX(), top = c.getY(), height = c.getHeight();
        const int beam = juce::jmax (8, height / 12), span = juce::jmax (40, height / 3);
        const int beamY = top + height * 2 / 3;
        for (int y = top; y < top + height; ++y)
            for (int x = cx - beam / 2; x < cx + beam / 2; ++x)
                if (px::Canvas::bayer (x, y, 0.20f)) canvas.set (x, y, 0x2a0a10);
        for (int y = beamY; y < beamY + beam; ++y)
            for (int x = cx - span; x < cx + span; ++x)
                if (px::Canvas::bayer (x, y, 0.20f)) canvas.set (x, y, 0x2a0a10);
    }

    void pixelStatus (Rect r, const juce::String& line)
    {
        const auto c = pix (r);
        canvas.fillRect (c.getX(), c.getY(), c.getWidth(), c.getHeight(), px::pal::ink);
        canvas.hline (c.getX(), c.getRight() - 1, c.getY(), px::pal::ash);
        px::font::drawText (canvas, c.getX() + 4, c.getCentreY() - 2, ">", px::pal::ember);
        px::font::drawText (canvas, c.getX() + 12, c.getCentreY() - 2, ascii (line).toRawUTF8(), px::pal::bone);
    }

    /** Rack rails with punched square holes and unit numbers. */
    void rackRail (Rect r, float unitHeight)
    {
        g.setGradientFill ({ juce::Colour (dark ? 0xff35363a : 0xffb9b5aa), r.getX(), 0,
                             juce::Colour (dark ? 0xff17181a : 0xff8f8b80), r.getRight(), 0, false });
        g.fillRect (r);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRect (r.withX (r.getRight() - 1).withWidth (1.0f));
        g.setColour (juce::Colours::white.withAlpha (dark ? 0.14f : 0.42f));
        g.fillRect (r.withWidth (1.0f));
        int unit = 1;
        for (float y = r.getY() + 2; y < r.getBottom() - 8; y += unitHeight, ++unit)
        {
            for (float hole : { 0.18f, 0.5f, 0.82f })
            {
                const Rect square (r.getCentreX() - 3, y + unitHeight * hole - 3, 6, 6);
                g.setColour (juce::Colour (0xff050506));
                g.fillRect (square);
                g.setColour (juce::Colours::white.withAlpha (dark ? 0.13f : 0.40f));
                g.fillRect (square.withY (square.getBottom()).withHeight (1.0f));
            }
        }
    }

    void blankPanel (Rect r, int seed)
    {
        rackPanel (r, false);
        if (r.getWidth() < 200) return;
        g.setColour (juce::Colours::black.withAlpha (0.58f));
        const int slots = (int) ((r.getWidth() - 110) / 15.0f);
        const float slotHeight = r.getHeight() * 0.42f;
        for (int i = 0; i < slots; ++i)
            if (seed % 2 == 0 || i % 2 == 0)
                g.fillRoundedRectangle (r.getX() + 55 + (float) i * 15.0f, r.getCentreY() - slotHeight * 0.5f, 8.0f, slotHeight, 3.0f);
    }

    void led (float x, float y, bool on, juce::Colour c)
    {
        if (theme == Theme::pixel)
        {
            const int px2 = (int) (x / 2), py = (int) (y / 2);
            canvas.fillRect (px2 - 1, py - 1, 3, 3, on ? rgb (c) : px::pal::ash);
            return;
        }
        if (on)
        {
            g.setGradientFill ({ c.withAlpha (0.55f), x, y, c.withAlpha (0.0f), x + 11, y, true });
            g.fillEllipse (x - 11, y - 11, 22, 22);
        }
        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.fillEllipse (x - 4.8f, y - 4.8f, 9.6f, 9.6f);
        g.setGradientFill ({ on ? c.brighter (0.8f) : c.withMultipliedBrightness (0.30f), x - 1.2f, y - 1.2f,
                             on ? c : c.withMultipliedBrightness (0.14f), x + 3.6f, y, true });
        g.fillEllipse (x - 3.6f, y - 3.6f, 7.2f, 7.2f);
    }

    /** Dot-matrix vacuum fluorescent display. */
    void vfd (Rect r, const juce::String& message, juce::Colour c)
    {
        g.setColour (juce::Colour (0xff050605));
        g.fillRoundedRectangle (r, 2.5f);
        g.setGradientFill ({ c.withAlpha (0.075f), r.getCentreX(), r.getCentreY(), c.withAlpha (0.0f), r.getRight(), r.getCentreY(), true });
        g.fillRoundedRectangle (r, 2.5f);
        g.setColour (juce::Colours::white.withAlpha (0.13f));
        g.drawLine (r.getX() + 2, r.getBottom() + 0.5f, r.getRight() - 2, r.getBottom() + 0.5f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (r, 2.5f, 1.0f);

        const float pitch = juce::jmax (1.8f, juce::jmin (2.6f, (r.getHeight() - 6.0f) / 5.0f));
        const float top = r.getCentreY() - pitch * 2.5f;
        const auto shown = ascii (message);
        const int maxChars = (int) ((r.getWidth() - 12.0f) / (pitch * 4.0f));
        for (int pass = 0; pass < 2; ++pass)
        {
            g.setColour (pass == 0 ? c.withAlpha (0.22f) : c.brighter (0.25f));
            const float dot = pass == 0 ? pitch * 1.05f : pitch * 0.72f;
            float cx = r.getX() + 7;
            for (int i = 0; i < juce::jmin (maxChars, shown.length()); ++i, cx += pitch * 4.0f)
                if (const auto* glyph = px::font::find ((char) shown[i]))
                    for (int gy = 0; gy < 5; ++gy)
                        for (int gx = 0; gx < 3; ++gx)
                            if (glyph->rows[gy][gx] == '#')
                                g.fillRect (cx + (float) gx * pitch + (pitch - dot) * 0.5f, top + (float) gy * pitch + (pitch - dot) * 0.5f, dot, dot);
        }
    }

    void finish()
    {
        if (theme != Theme::pixel) return;
        // CRT: darker alternate rows and a vignette, baked once per render.
        const int cw = canvas.width(), ch = canvas.height();
        juce::Image low (juce::Image::RGB, cw, ch, false, juce::SoftwareImageType());
        {
            juce::Image::BitmapData data (low, juce::Image::BitmapData::writeOnly);
            const auto* src = canvas.data();
            for (int y = 0; y < ch; ++y)
            {
                auto* row = data.getLinePointer (y);
                const float ny = ((float) y / (float) ch - 0.5f) * 2.0f;
                for (int x = 0; x < cw; ++x, row += data.pixelStride)
                {
                    const auto c = src[(size_t) (y * cw + x)];
                    const float nx = ((float) x / (float) cw - 0.5f) * 2.0f;
                    const float shade = (y % 2 == 0 ? 1.0f : 0.84f) * (1.0f - 0.24f * (nx * nx * nx * nx + ny * ny * ny * ny));
                    row[2] = (juce::uint8) ((float) px::r8 (c) * shade);
                    row[1] = (juce::uint8) ((float) px::g8 (c) * shade);
                    row[0] = (juce::uint8) ((float) px::b8 (c) * shade);
                }
            }
        }
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImage (low, Rect (0, 0, (float) cw * 2, (float) ch * 2));
    }

private:
    static px::RGB rgb (juce::Colour c) { return c.getARGB() & 0xffffffu; }

    static juce::Rectangle<int> pix (Rect r)
    {
        const int x = (int) std::floor (r.getX() / 2), y = (int) std::floor (r.getY() / 2);
        return { x, y, juce::roundToInt (r.getWidth() / 2), juce::roundToInt (r.getHeight() / 2) };
    }

    static juce::String ascii (const juce::String& s)
    {
        return s.replace (juce::String::fromUTF8 ("\xc3\xa9"), "e").replace (juce::String::fromUTF8 ("\xc3\x89"), "E").toUpperCase();
    }

    juce::Font fontFor (Role role) const
    {
        const bool rack = theme == Theme::rack;
        const juce::String family = rack ? "Bahnschrift" : "Segoe UI";
        float size = 13.0f;
        juce::String style = "Regular";
        switch (role)
        {
            case Role::logo:    size = 23.0f; style = rack ? "Regular" : "Semibold"; break;
            case Role::title:   size = rack ? 26.0f : 30.0f; style = rack ? "Regular" : "Semibold"; break;
            case Role::heading: size = rack ? 14.5f : 15.5f; style = rack ? "Regular" : "Semibold"; break;
            case Role::body:    size = 13.0f; break;
            case Role::small:   size = 12.0f; style = rack ? "Regular" : "Semibold"; break;
            case Role::label:   size = 11.0f; break;
        }
        auto font = juce::Font (juce::FontOptions (family, style, size));
        if (rack && (role == Role::label || role == Role::title || role == Role::heading))
            font.setExtraKerningFactor (0.07f);
        return font;
    }

    void softShadow (Rect r, float alpha, float drop)
    {
        const auto& image = materials.shadow();
        const auto o = r.expanded (24.0f).translated (0, drop).getSmallestIntegerContainer();
        const int c = 40, mid = 16;
        const int x0 = o.getX(), x1 = o.getX() + c, x2 = o.getRight() - c;
        const int y0 = o.getY(), y1 = o.getY() + c, y2 = o.getBottom() - c;
        const int mw = juce::jmax (0, x2 - x1), mh = juce::jmax (0, y2 - y1);
        juce::Graphics::ScopedSaveState state (g);
        g.setOpacity (alpha);
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImage (image, x0, y0, c, c, 0, 0, c, c);
        g.drawImage (image, x2, y0, c, c, c + mid, 0, c, c);
        g.drawImage (image, x0, y2, c, c, 0, c + mid, c, c);
        g.drawImage (image, x2, y2, c, c, c + mid, c + mid, c, c);
        g.drawImage (image, x1, y0, mw, c, c, 0, mid, c);
        g.drawImage (image, x1, y2, mw, c, c, c + mid, mid, c);
        g.drawImage (image, x0, y1, c, mh, 0, c, c, mid);
        g.drawImage (image, x2, y1, c, mh, c + mid, c, c, mid);
    }

    // ---------------------------------------------------------------- pixel material
    void pixelBackground (int x, int y, int width, int height)
    {
        for (int j = y; j < y + height; ++j)
            for (int i = x; i < x + width; ++i)
            {
                const float fade = 0.42f * juce::jlimit (0.0f, 1.0f, ((float) j / (float) canvas.height()) - 0.30f);
                px::RGB c = px::Canvas::bayer (i, j, fade) ? 0x210910 : px::pal::voidC;
                if (i % 24 == 0 && j % 24 == 0) c = px::pal::ash;
                canvas.set (i, j, c);
            }
    }

    void pixelPanel (Rect r, bool raised)
    {
        const auto c = pix (r);
        const int x = c.getX(), y = c.getY(), rw = c.getWidth(), rh = c.getHeight();
        canvas.ditherRect (x + 3, y + rh, rw, 3, 0x000000, 0.75f);
        canvas.fillRect (x + 1, y, rw - 2, rh, raised ? px::pal::iron : px::pal::ink);
        canvas.fillRect (x, y + 1, rw, rh - 2, raised ? px::pal::iron : px::pal::ink);
        const px::RGB edge = raised ? px::pal::smoke : px::pal::ash;
        canvas.hline (x + 1, x + rw - 2, y, edge);
        canvas.hline (x + 1, x + rw - 2, y + rh - 1, edge);
        canvas.vline (x, y + 1, y + rh - 2, edge);
        canvas.vline (x + rw - 1, y + 1, y + rh - 2, edge);
        // Stepped corner highlights.
        canvas.set (x + 2, y + 2, px::pal::smoke);
        canvas.set (x + rw - 3, y + 2, px::pal::smoke);
    }

    void pixelText (const juce::String& s, Rect r, Role role, juce::Justification j, juce::Colour c, int maxLines)
    {
        const int sc = role == Role::title || role == Role::logo ? 2 : 1;
        const auto q = pix (r);
        const int advance = 4 * sc, maxChars = juce::jmax (1, (q.getWidth() + sc) / advance);
        const auto words = juce::StringArray::fromTokens (ascii (s), " ", "");
        juce::StringArray lines;
        juce::String line;
        for (auto& word : words)
        {
            if (line.isNotEmpty() && line.length() + 1 + word.length() > maxChars) { lines.add (line); line = {}; }
            line += (line.isEmpty() ? "" : " ") + word;
        }
        if (line.isNotEmpty()) lines.add (line);
        if (lines.size() > maxLines)
        {
            lines.removeRange (maxLines, lines.size());
            lines.getReference (maxLines - 1) = lines[maxLines - 1].substring (0, maxChars - 2) + "..";
        }

        const int lineHeight = 7 * sc, blockHeight = lines.size() * lineHeight - 2 * sc;
        int y = j.testFlags (juce::Justification::verticallyCentred) ? q.getCentreY() - blockHeight / 2 : q.getY();
        for (auto& l : lines)
        {
            const auto shown = l.substring (0, maxChars);
            const int width = px::font::textWidth (shown.toRawUTF8(), sc);
            int x = q.getX();
            if (j.testFlags (juce::Justification::horizontallyCentred)) x = q.getCentreX() - width / 2;
            else if (j.testFlags (juce::Justification::right)) x = q.getRight() - width;
            if (role == Role::title) px::font::drawText (canvas, x + 1, y + 1, shown.toRawUTF8(), px::pal::rust, sc);
            px::font::drawText (canvas, x, y, shown.toRawUTF8(), rgb (c), sc);
            for (int k = 0; k < shown.length(); ++k) // the shared 3x5 font has no comma
                if (shown[k] == ',')
                    canvas.fillRect (x + k * advance + sc, y + 4 * sc, sc, 2 * sc, rgb (c));
            y += lineHeight;
        }
    }

    void pixelButton (Rect r, const juce::String& label, Btn kind, float hover, juce::Colour tint)
    {
        const auto c = pix (r);
        px::RGB fill = px::pal::iron, ink = px::pal::bone, edge = px::pal::smoke;
        if (kind == Btn::primary)
        {
            fill = rgb (tint);
            ink = tint.getPerceivedBrightness() > 0.55f ? px::pal::voidC : 0xffffff;
            edge = px::mix (fill, 0xffffff, 0.45f);
        }
        else if (kind == Btn::danger) { fill = px::pal::rust; ink = px::pal::ember; edge = px::pal::blood; }
        else if (kind == Btn::disabled) { fill = px::pal::ink; ink = px::pal::smoke; edge = px::pal::ash; }
        if (hover > 0.3f) fill = px::mix (fill, 0xffffff, 0.18f);

        const int x = c.getX(), rw = c.getWidth(), rh = c.getHeight();
        const int y = c.getY() + (hover > 0.3f ? 1 : 0);
        canvas.fillRect (x + 1, c.getY() + rh, rw - 2, 1, 0x000000);
        canvas.fillRect (x + 1, y, rw - 2, rh, fill);
        canvas.fillRect (x, y + 1, rw, rh - 2, fill);
        canvas.hline (x + 1, x + rw - 2, y, edge);
        canvas.fillRect (x + 1, y + rh - 1, rw - 2, 1, px::scale (fill, 0.5f));
        px::font::drawCentred (canvas, c.getCentreX(), y + rh / 2 - 2, ascii (label).toRawUTF8(), ink);
    }

    void pixelIcon (Icon id, Rect r, juce::Colour c)
    {
        static const char* const grid[]    = { "###.###", "###.###", "###.###", ".......", "###.###", "###.###", "###.###" };
        static const char* const flame[]   = { "...#...", "..##...", "..###..", ".#####.", ".##.##.", ".#...#.", "..###.." };
        static const char* const rackI[]   = { "#######", "#.#.###", "#######", ".......", "#######", "#.#.###", "#######" };
        static const char* const box[]     = { "..###..", ".#...#.", "#######", "#..#..#", "#..#..#", "#..#..#", "#######" };
        static const char* const refresh[] = { ".####.#", "#....##", "#...###", "#......", "#.....#", "#....#.", ".####.." };
        static const char* const search[]  = { ".###...", "#...#..", "#...#..", "#...#..", ".###...", "....##.", ".....##" };
        static const char* const closeI[]  = { "#.....#", ".#...#.", "..#.#..", "...#...", "..#.#..", ".#...#.", "#.....#" };
        static const char* const dl[]      = { "...#...", "...#...", "...#...", ".#.#.#.", "..###..", "...#...", "#######" };
        static const char* const check[]   = { "......#", ".....#.", "....#..", "#..#...", ".##....", ".#.....", "......." };
        static const char* const trash[]   = { "..###..", "#######", ".#.#.#.", ".#.#.#.", ".#.#.#.", ".#.#.#.", ".#####." };
        const char* const* rows = grid;
        switch (id)
        {
            case Icon::grid: rows = grid; break;       case Icon::flame: rows = flame; break;
            case Icon::rack: rows = rackI; break;      case Icon::box: rows = box; break;
            case Icon::refresh: rows = refresh; break; case Icon::search: rows = search; break;
            case Icon::close: rows = closeI; break;    case Icon::download: rows = dl; break;
            case Icon::check: rows = check; break;     case Icon::trash: rows = trash; break;
        }
        const auto q = pix (r);
        canvas.glyph (q.getCentreX() - 3, q.getCentreY() - 3, rows, 7, rgb (c));
    }

    // ---------------------------------------------------------------- rack material
    void screw (float x, float y)
    {
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (x - 5, y - 4, 10, 10);
        g.setGradientFill ({ juce::Colour (0xffe6e5e0), x - 3, y - 3.5f, juce::Colour (0xff4b4b46), x + 3, y + 3.5f, false });
        g.fillEllipse (x - 4.6f, y - 4.6f, 9.2f, 9.2f);
        g.setColour (juce::Colours::black.withAlpha (0.60f));
        g.drawEllipse (x - 4.6f, y - 4.6f, 9.2f, 9.2f, 0.7f);
        const float angle = (x * 13.0f + y * 7.0f) * 0.03f;
        const float dx = std::cos (angle) * 3.4f, dy = std::sin (angle) * 3.4f;
        g.setColour (juce::Colour (0xff1a1a18));
        g.drawLine (x - dx, y - dy, x + dx, y + dy, 1.5f);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawLine (x - dx + 0.5f, y - dy + 0.9f, x + dx + 0.5f, y + dy + 0.9f, 0.5f);
    }

    void rackPanel (Rect r, bool raised)
    {
        g.setColour (juce::Colours::black.withAlpha (raised ? 0.60f : 0.42f));
        g.fillRect (r.translated (0, raised ? 4.0f : 2.0f));
        {
            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (r.getSmallestIntegerContainer());
            g.setOpacity (1.0f); // images inherit the alpha of the last colour
            g.drawImageAt (bd.sharp, 0, 0);
            g.setGradientFill ({ juce::Colours::white.withAlpha (dark ? 0.075f : 0.30f), 0, r.getY(),
                                 juce::Colours::black.withAlpha (dark ? 0.17f : 0.06f), 0, r.getBottom(), false });
            g.fillRect (r);
        }
        g.setColour (juce::Colours::white.withAlpha (dark ? 0.22f : 0.72f));
        g.fillRect (r.withHeight (1.0f));
        g.setColour (juce::Colours::white.withAlpha (dark ? 0.06f : 0.30f));
        g.fillRect (r.withWidth (1.0f));
        g.setColour (juce::Colours::black.withAlpha (0.60f));
        g.fillRect (r.withTop (r.getBottom() - 1.0f));
        g.fillRect (r.withLeft (r.getRight() - 1.0f));
        if (r.getWidth() > 90 && r.getHeight() > 26)
        {
            const float inset = r.getHeight() < 60 ? r.getHeight() * 0.5f : 11.0f;
            screw (r.getX() + 13, r.getY() + inset);
            screw (r.getRight() - 13, r.getY() + inset);
            if (r.getHeight() >= 60)
            {
                screw (r.getX() + 13, r.getBottom() - inset);
                screw (r.getRight() - 13, r.getBottom() - inset);
            }
        }
    }

    void rackButton (Rect r, const juce::String& label, Btn kind, float hover, juce::Colour tint)
    {
        g.setColour (juce::Colours::black.withAlpha (0.72f));
        g.fillRoundedRectangle (r.expanded (1.5f), 3.5f);
        const bool lit = kind == Btn::primary;
        juce::Colour top, bottom, ink;
        if (lit)
        {
            top = tint.brighter (0.20f + hover * 0.22f);
            bottom = tint.darker (0.28f - hover * 0.14f);
            ink = tint.getPerceivedBrightness() > 0.55f ? juce::Colour (0xff17130a) : juce::Colours::white;
            g.setGradientFill ({ tint.withAlpha (0.30f), r.getCentreX(), r.getCentreY(), tint.withAlpha (0.0f), r.getRight() + 16, r.getCentreY(), true });
            g.fillRect (r.expanded (16.0f));
        }
        else
        {
            const float lift = hover * 0.07f;
            top = juce::Colour (dark ? 0xff3a3a3c : 0xffe2ded2).brighter (lift);
            bottom = juce::Colour (dark ? 0xff1e1e20 : 0xffaaa699).brighter (lift);
            ink = kind == Btn::danger ? juce::Colour (dark ? 0xffff8a70 : 0xff9d2a10) : kind == Btn::disabled ? muted() : fg();
        }
        g.setGradientFill ({ top, 0, r.getY(), bottom, 0, r.getBottom(), false });
        g.fillRoundedRectangle (r, 2.5f);
        g.setColour (juce::Colours::white.withAlpha (lit ? 0.45f : 0.20f));
        g.drawLine (r.getX() + 2, r.getY() + 0.6f, r.getRight() - 2, r.getY() + 0.6f, 1.0f);
        g.setFont (fontFor (Role::label));
        g.setColour (ink);
        g.drawText (label.toUpperCase(), r, juce::Justification::centred, false);
    }

    juce::Graphics& g;
    Materials& materials;
    const Backdrop& bd;
    Theme theme;
    bool dark;
    int w, h;
    double time;
    px::Canvas canvas;
};
} // namespace nfl
