#pragma once
#include <pixelui/Widget.h>
#include <pixelui/Palette.h>
#include <pixelui/PixelFont.h>

/** Omen's accent: storm white (the cold light of lightning and of what lies in the coffin). */
namespace omenpal
{
inline constexpr px::RGB bolt = 0xc9d6ff; // accent
inline constexpr px::RGB hot  = 0xffffff; // highlight
inline constexpr px::RGB dim  = 0x252c48; // unlit / dim accent
inline constexpr px::RGB deep = 0x0a0c17; // accent-tinted black
}

/** Invisible handle over the coffin: drag left/right = curve, up/down = range (the lid's reach). A click without
    dragging fires an event. Wheel = range, double-click = defaults. The editor draws the coffin. */
class CoffinHandle : public px::Widget
{
public:
    CoffinHandle (juce::RangedAudioParameter& curveParam, juce::RangedAudioParameter& rangeParam)
        : curve (curveParam), range (rangeParam),
          curveAtt (curveParam, [this] (float v) { curveNorm = curve.convertTo0to1 (v); }),
          rangeAtt (rangeParam, [this] (float v) { rangeNorm = range.convertTo0to1 (v); })
    {
        curveAtt.sendInitialUpdate();
        rangeAtt.sendInitialUpdate();
    }

    std::function<void()> onClick;

    void update (float dt) override { glow += ((hovered || dragging ? 1.0f : 0.0f) - glow) * px::ease (dt, 10.0f); }
    void paint (px::Canvas&) override {}

    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override
    {
        dragging = true; moved = false; start = p; startCurve = curveNorm; startRange = rangeNorm;
        curveAtt.beginGesture(); rangeAtt.beginGesture();
    }

    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys& m) override
    {
        if (! moved && p.getDistanceFrom (start) < 2.5f) return;
        moved = true;
        const float sens = m.isShiftDown() ? 0.0012f : 0.0065f;
        curveAtt.setValueAsPartOfGesture (curve.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startCurve + (p.x - start.x) * sens)));
        rangeAtt.setValueAsPartOfGesture (range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startRange + (start.y - p.y) * sens)));
    }

    void mouseUp (juce::Point<float>) override
    {
        dragging = false;
        curveAtt.endGesture(); rangeAtt.endGesture();
        if (! moved && onClick) onClick();
    }

    void mouseDoubleClick (juce::Point<float>) override
    {
        curveAtt.setValueAsCompleteGesture (curve.convertFrom0to1 (curve.getDefaultValue()));
        rangeAtt.setValueAsCompleteGesture (range.convertFrom0to1 (range.getDefaultValue()));
    }

    void mouseWheel (float dy, const juce::ModifierKeys& m) override
    {
        const float n = juce::jlimit (0.0f, 1.0f, rangeNorm + dy * (m.isShiftDown() ? 0.01f : 0.05f));
        rangeAtt.setValueAsCompleteGesture (range.convertFrom0to1 (n));
    }

    juce::MouseCursor getCursor() const override { return juce::MouseCursor::PointingHandCursor; }
    juce::String getReadout() const override
    {
        if (dragging && moved) return "RANGE " + range.getCurrentValueAsText() + " ST  CURVE " + curve.getCurrentValueAsText();
        return "CLICK = FIRE  DRAG: X CURVE  Y RANGE";
    }

    bool isDragging() const noexcept { return dragging && moved; }
    float getGlow() const noexcept { return glow; }

private:
    juce::RangedAudioParameter& curve;
    juce::RangedAudioParameter& range;
    juce::ParameterAttachment curveAtt, rangeAtt;
    float curveNorm = 0.0f, rangeNorm = 0.0f, glow = 0.0f, startCurve = 0.0f, startRange = 0.0f;
    juce::Point<float> start;
    bool dragging = false, moved = false;
};

/** A small nailed plate button with a 4x5 glyph and a label. onPress fires on mouse down (FIRE, ROLL); with
    onDragOut set, dragging the plate out calls onDragOut once (DRAG: render + external file drag) and a plain
    click calls onClick. flashNow() lights it. */
class PlateButton : public px::Widget
{
public:
    PlateButton (juce::String text, const char* const* glyphRows, juce::String readoutText)
        : label (std::move (text)), glyph (glyphRows), readout (std::move (readoutText)) {}

    std::function<void()> onPress, onClick, onDragOut;
    bool busy = false; // drawn dimmed with a spinner dot (rendering)

    void flashNow() noexcept { flash = 1.0f; }

    void update (float dt) override
    {
        flash = std::max (0.0f, flash - dt * 2.2f);
        glow += ((hovered ? 1.0f : 0.0f) - glow) * px::ease (dt, 12.0f);
        t += dt;
    }

    void paint (px::Canvas& c) override
    {
        using namespace px;
        const int x = bounds.getX(), y = bounds.getY(), w = bounds.getWidth(), h = bounds.getHeight();
        const int press = pressed ? 1 : 0;
        c.fillRect (x + 1, y + 1, w - 2, h - 2, mix (pal::ink, omenpal::dim, 0.2f + 0.35f * glow + 0.6f * flash));
        const RGB edge = mix (pal::iron, omenpal::bolt, 0.2f + 0.3f * glow + 0.8f * flash);
        c.hline (x + 1, x + w - 2, y, edge);
        c.hline (x + 1, x + w - 2, y + h - 1, mix (edge, pal::voidC, 0.5f));
        c.vline (x, y + 1, y + h - 2, edge);
        c.vline (x + w - 1, y + 1, y + h - 2, mix (edge, pal::voidC, 0.5f));
        for (auto [nx, ny] : { std::pair { x + 2, y + 2 }, { x + w - 3, y + 2 }, { x + 2, y + h - 3 }, { x + w - 3, y + h - 3 } })
            c.set (nx, ny, pal::smoke);
        const auto txt = label.toStdString();
        const int tw = font::textWidth (txt);
        const int gx = bounds.getCentreX() - (tw + 6) / 2;
        const int ty = y + (h - 5) / 2 + press;
        const RGB col = busy ? pal::smoke : mix (mix (pal::smoke, pal::bone, glow), omenpal::hot, flash);
        c.glyph (gx, ty, glyph, 5, busy ? pal::ash : mix (omenpal::bolt, omenpal::hot, flash));
        font::drawText (c, gx + 6, ty, txt, col);
        if (busy) c.set (x + w - 4 - (int) (t * 8.0f) % 3, y + h - 3, omenpal::bolt);
    }

    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override
    {
        pressed = true; dragged = false; start = p;
        if (onPress) onPress();
    }

    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys&) override
    {
        if (onDragOut && ! dragged && p.getDistanceFrom (start) > 3.0f)
        {
            dragged = true;
            pressed = false;
            onDragOut();
        }
    }

    void mouseUp (juce::Point<float>) override
    {
        if (pressed && ! dragged && onClick) onClick();
        pressed = false;
    }

    juce::MouseCursor getCursor() const override
    {
        return onDragOut ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::PointingHandCursor;
    }
    juce::String getReadout() const override { return readout; }

private:
    juce::String label;
    const char* const* glyph;
    juce::String readout;
    float flash = 0.0f, glow = 0.0f, t = 0.0f;
    bool pressed = false, dragged = false;
    juce::Point<float> start;
};
