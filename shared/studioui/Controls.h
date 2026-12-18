#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parts.h"

/** Interactive Studio controls. Each control owns a parameter attachment and a cache of ray-marched sprites
    (one per visual state, rendered on demand at the editor's render scale). */
namespace sui
{
class Control
{
public:
    virtual ~Control() = default;

    juce::Rectangle<float> hitArea;   // logical
    bool hovered = false, dragging = false;

    virtual void mouseDown (juce::Point<float>, const juce::ModifierKeys&) {}
    virtual void mouseDrag (juce::Point<float>, const juce::ModifierKeys&) {}
    virtual void mouseUp() {}
    virtual void mouseDoubleClick() {}
    virtual void mouseWheel (float, const juce::ModifierKeys&) {}
    virtual juce::String readout() const { return {}; }
    /** Advances animation; returns the logical area to repaint (empty = nothing changed). */
    virtual juce::Rectangle<float> update (float) { return {}; }
    virtual void paint (juce::Graphics&, float zoom) = 0;
    virtual void setRenderScale (float rs, V3 cam) { scale = rs; camera = cam; }
    virtual juce::MouseCursor cursor() const { return juce::MouseCursor::UpDownResizeCursor; }
    /** Area covered by the sprite (incl. shadow) in logical px. */
    virtual juce::Rectangle<float> visualArea() const { return hitArea; }

protected:
    float scale = 1.0f;
    V3 camera { 640, 177, 2600 };
};

/** Keeps one sprite per quantised state key; rendered lazily. */
class SpriteCache
{
public:
    template <typename RenderFn>
    const Sprite& get (int key, float scale, RenderFn&& render)
    {
        if (scale != cacheScale) { sprites.clear(); cacheScale = scale; }
        auto it = sprites.find (key);
        if (it != sprites.end()) return it->second;
        if (sprites.size() > 64) sprites.clear();
        return sprites[key] = render();
    }
    void clear() { sprites.clear(); }

private:
    std::map<int, Sprite> sprites;
    float cacheScale = 0.0f;
};

/** Rotary pointer knob: continuous pot or detented switch (choice / stepped parameters). */
class RotaryKnob : public Control
{
public:
    /** angles in degrees (0 = up, clockwise). Continuous: [minDeg, maxDeg]; stepped: one angle per position. */
    RotaryKnob (juce::RangedAudioParameter& p, float cx, float cy, float radius, std::vector<float> stepAnglesDeg,
                float minDeg = -135.0f, float maxDeg = 135.0f)
        : param (p), x (cx), y (cy), steps (std::move (stepAnglesDeg)), minA (minDeg), maxA (maxDeg),
          attachment (p, [this] (float) { changed = true; }, nullptr)
    {
        knob.R = radius;
        hitArea = { cx - radius * 1.25f, cy - radius * 1.25f, radius * 2.5f, radius * 2.5f };
        attachment.sendInitialUpdate();
    }

    std::function<juce::String()> format;
    float tipLen = 1.32f, finHeight = 1.05f;

    int numPositions() const noexcept { return (int) steps.size(); }
    int index() const noexcept
    {
        const int n = numPositions();
        return n > 1 ? juce::jlimit (0, n - 1, juce::roundToInt (param.getValue() * (float) (n - 1))) : 0;
    }
    float angleDeg() const noexcept
    {
        if (numPositions() > 0) return steps[(size_t) index()];
        return minA + (maxA - minA) * param.getValue();
    }

    juce::Rectangle<float> visualArea() const override
    {
        const float R = knob.R, e = R * std::max (1.2f, tipLen + 0.2f);
        return { x - e, y - e, 2.0f * e + R * 0.6f, 2.0f * e + R * 1.0f };
    }

    juce::Rectangle<float> update (float) override
    {
        bool dirty = changed;
        changed = false;
        if (! dragging && lastWasFast) { lastWasFast = false; dirty = true; }
        const float a = angleDeg();
        if (std::abs (a - shownAngle) > 0.01f) { shownAngle = a; dirty = true; }
        return dirty ? visualArea() : juce::Rectangle<float>();
    }

    void paint (juce::Graphics& g, float zoom) override
    {
        const int key = juce::roundToInt (shownAngle * 10.0f);
        const bool fast = dragging && numPositions() == 0;
        const Sprite* sp = nullptr;
        if (fast && ! cache.has (key))
        {
            // while dragging: half resolution, no AA / AO (about 4 ms at 2x); the full sprite follows on release
            fastSprite = render (true);
            sp = &fastSprite;
            lastWasFast = true;
            juce::Graphics::ScopedSaveState s (g);
            g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
            drawSprite (g, *sp, zoom, 1.0f);
            return;
        }
        sp = &cache.get (key, scale, [&] { return render (false); });
        drawSprite (g, *sp, zoom, 1.0f);
    }

    void setRenderScale (float rs, V3 cam) override { Control::setRenderScale (rs, cam); cache.clear(); changed = true; }

    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override
    {
        dragging = true;
        startY = p.y;
        startNorm = param.getValue();
        startIndex = index();
        attachment.beginGesture();
    }

    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys& m) override
    {
        const float dy = startY - p.y;
        if (numPositions() > 1)
        {
            const int idx = juce::jlimit (0, numPositions() - 1, startIndex + juce::roundToInt (dy / 14.0f));
            setNorm ((float) idx / (float) (numPositions() - 1));
        }
        else
            setNorm (juce::jlimit (0.0f, 1.0f, startNorm + dy / (m.isShiftDown() ? 1400.0f : 240.0f)));
    }

    void mouseUp() override { dragging = false; attachment.endGesture(); changed = true; }

    void mouseDoubleClick() override
    {
        attachment.beginGesture();
        setNorm (param.getDefaultValue());
        attachment.endGesture();
    }

    void mouseWheel (float dy, const juce::ModifierKeys& m) override
    {
        attachment.beginGesture();
        if (numPositions() > 1)
        {
            const int idx = juce::jlimit (0, numPositions() - 1, index() + (dy > 0 ? 1 : -1));
            setNorm ((float) idx / (float) (numPositions() - 1));
        }
        else
            setNorm (juce::jlimit (0.0f, 1.0f, param.getValue() + dy * (m.isShiftDown() ? 0.01f : 0.06f)));
        attachment.endGesture();
    }

    juce::String readout() const override { return format ? format() : param.getName (32) + "  " + param.getCurrentValueAsText(); }

private:
    void setNorm (float n)
    {
        attachment.setValueAsPartOfGesture (param.convertFrom0to1 (n));
        changed = true;
    }

    Sprite render (bool fast)
    {
        PointerKnob k = knob;
        k.angle = juce::degreesToRadians (shownAngle);
        k.tipLen = tipLen;
        k.finHeight = finHeight;
        return renderPart (k, x, y, k.reach() + 2.0f, fast ? scale * 0.5f : scale, camera, fast);
    }

    class Cache
    {
    public:
        bool has (int key) const { return sprites.count (key) > 0; }
        template <typename Fn>
        const Sprite& get (int key, float s, Fn&& fn)
        {
            if (s != sc) { sprites.clear(); sc = s; }
            auto it = sprites.find (key);
            if (it != sprites.end()) return it->second;
            if (sprites.size() > 48) sprites.clear();
            return sprites[key] = fn();
        }
        void clear() { sprites.clear(); }
    private:
        std::map<int, Sprite> sprites;
        float sc = 0.0f;
    };

    juce::RangedAudioParameter& param;
    float x, y;
    std::vector<float> steps;
    float minA, maxA;
    juce::ParameterAttachment attachment;
    PointerKnob knob;
    Cache cache;
    Sprite fastSprite;
    float shownAngle = -1000.0f, startY = 0.0f, startNorm = 0.0f;
    int startIndex = 0;
    bool changed = true, lastWasFast = false;
};

/** Bat-handle toggle for a two-state parameter. Click flips; the lever swings over 70 ms. */
class ToggleSwitch : public Control
{
public:
    ToggleSwitch (juce::RangedAudioParameter& p, float cx, float cy, float u, bool upIsOn = true)
        : param (p), x (cx), y (cy), up (upIsOn), attachment (p, [this] (float) { changed = true; }, nullptr)
    {
        part.u = u;
        hitArea = { cx - u * 1.4f, cy - u * 2.8f, u * 2.8f, u * 5.6f };
        attachment.sendInitialUpdate();
        tilt = target();
    }

    std::function<juce::String()> format;

    float target() const noexcept { const bool on = param.getValue() > 0.5f; return (on == up) ? 1.0f : -1.0f; }

    juce::Rectangle<float> visualArea() const override { return { x - part.u * 3.0f, y - part.u * 3.0f, part.u * 6.5f, part.u * 7.5f }; }
    juce::MouseCursor cursor() const override { return juce::MouseCursor::PointingHandCursor; }

    juce::Rectangle<float> update (float dt) override
    {
        const float t = target();
        bool dirty = changed;
        changed = false;
        if (tilt != t)
        {
            tilt = t > tilt ? std::min (t, tilt + dt / 0.07f * 2.0f) : std::max (t, tilt - dt / 0.07f * 2.0f);
            dirty = true;
        }
        return dirty ? visualArea() : juce::Rectangle<float>();
    }

    void paint (juce::Graphics& g, float zoom) override
    {
        const float q = std::round (tilt * 4.0f) / 4.0f;
        const auto& sp = cache.get (juce::roundToInt (q * 4.0f), scale, [&]
        {
            BatToggle t = part;
            t.tilt = q;
            return renderPart (t, x, y, part.u * 2.6f, scale, camera);
        });
        drawSprite (g, sp, zoom, 1.0f);
    }

    void setRenderScale (float rs, V3 cam) override { Control::setRenderScale (rs, cam); cache.clear(); changed = true; }

    void mouseDown (juce::Point<float>, const juce::ModifierKeys&) override
    {
        attachment.beginGesture();
        attachment.setValueAsPartOfGesture (param.convertFrom0to1 (param.getValue() > 0.5f ? 0.0f : 1.0f));
        attachment.endGesture();
    }

    juce::String readout() const override { return format ? format() : param.getName (32) + "  " + param.getCurrentValueAsText(); }

private:
    juce::RangedAudioParameter& param;
    float x, y;
    bool up;
    juce::ParameterAttachment attachment;
    BatToggle part;
    SpriteCache cache;
    float tilt = 1.0f;
    bool changed = true;
};

/** Screwdriver trim behind a panel hole (continuous). */
class TrimPot : public Control
{
public:
    TrimPot (juce::RangedAudioParameter& p, float cx, float cy, float u, V3 wallAlbedo)
        : param (p), x (cx), y (cy), attachment (p, [this] (float) { changed = true; }, nullptr)
    {
        part.u = u;
        part.wall = wallAlbedo;
        hitArea = { cx - u * 1.6f, cy - u * 1.6f, u * 3.2f, u * 3.2f };
        attachment.sendInitialUpdate();
    }

    std::function<juce::String()> format;

    juce::Rectangle<float> visualArea() const override { return { x - part.u * 1.3f, y - part.u * 1.3f, part.u * 2.6f, part.u * 2.6f }; }

    juce::Rectangle<float> update (float) override
    {
        const bool d = changed;
        changed = false;
        return d ? visualArea() : juce::Rectangle<float>();
    }

    void paint (juce::Graphics& g, float zoom) override
    {
        const float deg = std::round ((-135.0f + 270.0f * param.getValue()) * 0.5f) * 2.0f;
        const auto& sp = cache.get (juce::roundToInt (deg), scale, [&]
        {
            SlotTrim t = part;
            t.angle = juce::degreesToRadians (deg) + 0.7854f;
            return renderPartWithHole (t, x, y, part.u * 1.15f, scale, camera);
        });
        drawSprite (g, sp, zoom, 1.0f);
    }

    void setRenderScale (float rs, V3 cam) override { Control::setRenderScale (rs, cam); cache.clear(); changed = true; }

    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override { dragging = true; startY = p.y; startNorm = param.getValue(); attachment.beginGesture(); }
    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys& m) override
    {
        const float n = juce::jlimit (0.0f, 1.0f, startNorm + (startY - p.y) / (m.isShiftDown() ? 1200.0f : 300.0f));
        attachment.setValueAsPartOfGesture (param.convertFrom0to1 (n));
    }
    void mouseUp() override { dragging = false; attachment.endGesture(); }
    void mouseDoubleClick() override { attachment.beginGesture(); attachment.setValueAsPartOfGesture (param.convertFrom0to1 (param.getDefaultValue())); attachment.endGesture(); }
    juce::String readout() const override { return format ? format() : param.getName (32) + "  " + param.getCurrentValueAsText(); }

private:
    juce::RangedAudioParameter& param;
    float x, y;
    juce::ParameterAttachment attachment;
    SlotTrim part;
    SpriteCache cache;
    float startY = 0.0f, startNorm = 0.0f;
    bool changed = true;
};
/** Momentary push button (chrome ring, black cap). onClick fires on release. */
class PushButton : public Control
{
public:
    PushButton (float cx, float cy, float u) : x (cx), y (cy) { part.u = u; hitArea = { cx - u * 1.4f, cy - u * 1.4f, u * 2.8f, u * 2.8f }; }

    std::function<void()> onClick;
    std::function<juce::String()> format;

    juce::Rectangle<float> visualArea() const override { return { x - part.u * 1.7f, y - part.u * 1.7f, part.u * 3.6f, part.u * 4.0f }; }
    juce::MouseCursor cursor() const override { return juce::MouseCursor::PointingHandCursor; }
    juce::Rectangle<float> update (float) override { const bool d = changed; changed = false; return d ? visualArea() : juce::Rectangle<float>(); }

    void paint (juce::Graphics& g, float zoom) override
    {
        const auto& sp = cache.get (dragging ? 1 : 0, scale, [&]
        {
            PushButtonPart b = part;
            b.pressed = dragging;
            return renderPart (b, x, y, part.u * 1.6f, scale, camera);
        });
        drawSprite (g, sp, zoom, 1.0f);
    }

    void setRenderScale (float rs, V3 cam) override { Control::setRenderScale (rs, cam); cache.clear(); changed = true; }
    void mouseDown (juce::Point<float>, const juce::ModifierKeys&) override { dragging = true; changed = true; }
    void mouseUp() override
    {
        dragging = false;
        changed = true;
        if (onClick) onClick();
    }
    juce::String readout() const override { return format ? format() : juce::String(); }

private:
    float x, y;
    PushButtonPart part;
    SpriteCache cache;
    bool changed = true;
};

/** Vacuum-fluorescent dot-matrix display behind a window (the WindowBezel is part of the static panel).
    Text comes from `text()` every frame; the dot pattern is re-rendered only when it changes. Lit dots fade with
    `brightness` (power / warm-up). Click -> onClick. */
class VfdDisplay : public Control
{
public:
    VfdDisplay (juce::Rectangle<float> innerArea, float dotPitch = 1.25f) : area (innerArea), pitch (dotPitch)
    {
        hitArea = area.expanded (5.0f);
        cols = (int) std::floor (area.getWidth() / pitch);
        rows = (int) std::floor (area.getHeight() / pitch);
    }

    std::function<juce::String()> text;
    std::function<void()> onClick;
    std::function<juce::String()> format;
    float brightness = 1.0f;
    juce::Colour lit { 0xff8ff8e6 };

    juce::MouseCursor cursor() const override { return juce::MouseCursor::PointingHandCursor; }
    juce::Rectangle<float> visualArea() const override { return area; }

    juce::Rectangle<float> update (float) override
    {
        const auto s = text ? text() : juce::String();
        bool dirty = changed;
        changed = false;
        if (s != shown) { shown = s; litImg = {}; dirty = true; }
        if (std::abs (brightness - shownBright) > 0.004f) { shownBright = brightness; dirty = true; }
        return dirty ? area : juce::Rectangle<float>();
    }

    void setRenderScale (float rs, V3 cam) override { Control::setRenderScale (rs, cam); baseImg = {}; litImg = {}; changed = true; }

    void paint (juce::Graphics& g, float zoom) override
    {
        if (! baseImg.isValid()) renderBase();
        if (! litImg.isValid()) renderLit();
        const auto t = juce::AffineTransform::scale (zoom / scale).translated (area.getX() * zoom, area.getY() * zoom);
        g.drawImageTransformed (baseImg, t);
        if (shownBright > 0.002f)
        {
            juce::Graphics::ScopedSaveState s (g);
            g.setOpacity (std::min (1.0f, shownBright));
            g.drawImageTransformed (litImg, t);
        }
        g.drawImageTransformed (glassImg, t);
    }

    void mouseDown (juce::Point<float>, const juce::ModifierKeys&) override {}
    void mouseUp() override { if (onClick) onClick(); }
    juce::String readout() const override { return format ? format() : juce::String(); }

private:
    juce::Point<float> dotCentre (int c, int r) const noexcept
    {
        const float ox = (area.getWidth() - (float) cols * pitch) * 0.5f, oy = (area.getHeight() - (float) rows * pitch) * 0.5f;
        return { ox + ((float) c + 0.5f) * pitch, oy + ((float) r + 0.5f) * pitch };
    }

    void renderBase()
    {
        const int w = (int) std::ceil (area.getWidth() * scale), h = (int) std::ceil (area.getHeight() * scale);
        baseImg = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
        glassImg = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
        {
            juce::Graphics g (baseImg);
            g.addTransform (juce::AffineTransform::scale (scale));
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff071010), 0, 0, juce::Colour (0xff030707), 0, area.getHeight(), false));
            g.fillRect (juce::Rectangle<float> (area.getWidth(), area.getHeight()));
            g.setColour (juce::Colour (0xff0f2627));
            for (int r = 0; r < rows; ++r)
                for (int c = 0; c < cols; ++c)
                    g.fillEllipse (juce::Rectangle<float> (pitch * 0.70f, pitch * 0.70f).withCentre (dotCentre (c, r)));
            // filament wires
            g.setColour (juce::Colour (0x30a0a090));
            for (float fy : { 0.3f, 0.7f }) g.fillRect (juce::Rectangle<float> (0, area.getHeight() * fy, area.getWidth(), 0.25f));
        }
        {
            juce::Graphics g (glassImg);
            g.addTransform (juce::AffineTransform::scale (scale));
            // smoked glass: top sheen + a diagonal reflection
            g.setGradientFill (juce::ColourGradient (juce::Colour (0x22ffffff), 0, 0, juce::Colour (0x00ffffff), 0, area.getHeight() * 0.45f, false));
            g.fillRect (juce::Rectangle<float> (area.getWidth(), area.getHeight() * 0.45f));
            juce::Path band;
            band.startNewSubPath (area.getWidth() * 0.18f, 0);
            band.lineTo (area.getWidth() * 0.34f, 0);
            band.lineTo (area.getWidth() * 0.24f, area.getHeight());
            band.lineTo (area.getWidth() * 0.08f, area.getHeight());
            band.closeSubPath();
            g.setColour (juce::Colour (0x0dffffff));
            g.fillPath (band);
        }
    }

    void renderLit()
    {
        // text -> dot mask (one sample per dot), condensed to fit
        juce::Image m (juce::Image::ARGB, cols, rows, true, juce::SoftwareImageType());
        {
            juce::Graphics g (m);
            const float th = (float) rows * 1.2f;
            juce::Font f (juce::FontOptions ("Bahnschrift", th, juce::Font::plain));
            const float tw = juce::GlyphArrangement::getStringWidth (f, shown);
            const float sx = std::min (0.8f, ((float) cols - 2.0f) / std::max (1.0f, tw));
            juce::GlyphArrangement ga;
            ga.addLineOfText (f, shown, 0.0f, 0.0f);
            juce::Path p;
            ga.createPath (p);
            const auto pb = p.getBounds();
            p.applyTransform (juce::AffineTransform::translation (-pb.getX(), -pb.getCentreY()).scaled (sx, 1.0f)
                                  .translated (1.0f, (float) rows * 0.5f));
            g.setColour (juce::Colours::white);
            g.fillPath (p);
        }
        const int w = baseImg.getWidth(), h = baseImg.getHeight();
        litImg = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
        juce::Graphics g (litImg);
        g.addTransform (juce::AffineTransform::scale (scale));
        juce::Image::BitmapData bd (m, juce::Image::BitmapData::readOnly);
        for (int pass = 0; pass < 2; ++pass)
            for (int r = 0; r < rows; ++r)
                for (int c = 0; c < cols; ++c)
                {
                    const float a = reinterpret_cast<const juce::PixelARGB*> (bd.getPixelPointer (c, r))->getAlpha() / 255.0f;
                    if (a < 0.35f) continue;
                    const float k = std::min (1.0f, (a - 0.35f) * 2.4f + 0.5f);
                    if (pass == 0)
                    {
                        g.setColour (lit.withAlpha (0.09f * k)); // glow
                        g.fillEllipse (juce::Rectangle<float> (pitch * 2.6f, pitch * 2.6f).withCentre (dotCentre (c, r)));
                    }
                    else
                    {
                        g.setColour (lit.withAlpha (k));
                        g.fillEllipse (juce::Rectangle<float> (pitch * 0.80f, pitch * 0.80f).withCentre (dotCentre (c, r)));
                    }
                }
    }

    juce::Rectangle<float> area;
    float pitch;
    int cols = 1, rows = 1;
    juce::String shown;
    float shownBright = -1.0f;
    juce::Image baseImg, litImg, glassImg;
    bool changed = true;
};
} // namespace sui
