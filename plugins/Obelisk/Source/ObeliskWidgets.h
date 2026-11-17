#pragma once
#include <pixelui/Widget.h>
#include <pixelui/Widgets.h>
#include <pixelui/Palette.h>
#include <pixelui/PixelFont.h>

/** Obelisk's accent: rune-glow turquoise (light from inside the stone). Everything else comes from the shared palette. */
namespace obeliskpal
{
inline constexpr px::RGB glow = 0x35e0c4; // accent
inline constexpr px::RGB hot  = 0xc9fff3; // highlight, crack core
inline constexpr px::RGB dim  = 0x0f3d37; // unlit / dim accent
inline constexpr px::RGB deep = 0x061513; // accent-tinted black
}

/** Page tabs (not a parameter): "LAYERS VOICE FILTER MOTION". */
class TabBar : public px::Widget
{
public:
    juce::StringArray tabs;
    int index = 0;
    std::function<void (int)> onChange;

    void update (float dt) override
    {
        if (lit.size() != (size_t) tabs.size()) lit.assign ((size_t) tabs.size(), 0.0f);
        for (int i = 0; i < tabs.size(); ++i) lit[(size_t) i] += ((i == index ? 1.0f : 0.0f) - lit[(size_t) i]) * px::ease (dt, 16.0f);
    }

    void paint (px::Canvas& c) override
    {
        using namespace px;
        if (lit.size() != (size_t) tabs.size()) lit.assign ((size_t) tabs.size(), 0.0f);
        const int y = bounds.getY() + 1;
        for (int i = 0; i < tabs.size(); ++i)
        {
            const auto txt = tabs[i].toStdString();
            const int x = tabX (i), w = font::textWidth (txt);
            const float l = lit[(size_t) i];
            if (l > 0.03f) c.fillRect (x - 2, y - 1, w + 4, 7, mix (pal::ink, obeliskpal::dim, l));
            const RGB off = hovered && hoverTab == i ? pal::bone : pal::smoke;
            font::drawText (c, x, y, txt, mix (off, obeliskpal::hot, l));
        }
    }

    void mouseMove (juce::Point<float> p) override { hoverTab = tabAt (p); }
    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override
    {
        const int t = tabAt (p);
        if (t >= 0 && t != index) { index = t; if (onChange) onChange (t); }
    }
    void mouseWheel (float dy, const juce::ModifierKeys&) override
    {
        const int t = juce::jlimit (0, tabs.size() - 1, index + (dy > 0.0f ? -1 : 1));
        if (t != index) { index = t; if (onChange) onChange (t); }
    }
    juce::MouseCursor getCursor() const override { return juce::MouseCursor::PointingHandCursor; }

private:
    static constexpr int gap = 9;
    int tabX (int i) const
    {
        int x = bounds.getX() + 2;
        for (int k = 0; k < i; ++k) x += px::font::textWidth (tabs[k].toStdString()) + gap;
        return x;
    }
    int tabAt (juce::Point<float> p) const
    {
        for (int i = 0; i < tabs.size(); ++i)
        {
            const float x = (float) tabX (i);
            if (p.x >= x - 4.0f && p.x < x + (float) px::font::textWidth (tabs[i].toStdString()) + 4.0f) return i;
        }
        return -1;
    }
    std::vector<float> lit;
    int hoverTab = -1;
};

/** "< VALUE >" stepper bound to a choice parameter (chord, sync). Arrows / wheel step, the name opens a menu. */
class ParamStepper : public px::Selector
{
public:
    ParamStepper (juce::RangedAudioParameter& p, juce::StringArray names)
        : param (p), items (std::move (names)), att (p, [this] (float v) { index = juce::jlimit (0, items.size() - 1, juce::roundToInt (v)); })
    {
        att.sendInitialUpdate();
        accent = obeliskpal::glow;
        getText = [this] { return items[index]; };
        onStep = [this] (int dir) { att.setValueAsCompleteGesture ((float) ((index + dir + items.size()) % items.size())); };
    }

    /** The editor opens the menu (it owns the lifetime) and calls choose(). */
    void choose (int i) { att.setValueAsCompleteGesture ((float) juce::jlimit (0, items.size() - 1, i)); flashNow(); }
    const juce::StringArray& getItems() const noexcept { return items; }

    void mouseWheel (float dy, const juce::ModifierKeys&) override { onStep (dy > 0.0f ? -1 : 1); flashNow(); }
    juce::String getReadout() const override { return param.getName (32) + " " + items[index]; }
    int getIndex() const noexcept { return index; }

private:
    juce::RangedAudioParameter& param;
    juce::StringArray items;
    juce::ParameterAttachment att;
    int index = 0;
};

/** Invisible handle over the monolith: drag left/right = unrest, up/down = depth (down = deeper).
    Wheel = depth, double-click = defaults. */
class ObeliskHandle : public px::Widget
{
public:
    ObeliskHandle (juce::RangedAudioParameter& unrestParam, juce::RangedAudioParameter& depthParam)
        : unrest (unrestParam), depth (depthParam),
          unrestAtt (unrestParam, [this] (float v) { unrestNorm = unrest.convertTo0to1 (v); }),
          depthAtt (depthParam, [this] (float v) { depthNorm = depth.convertTo0to1 (v); })
    {
        unrestAtt.sendInitialUpdate();
        depthAtt.sendInitialUpdate();
    }

    void update (float dt) override { glow += ((hovered || dragging ? 1.0f : 0.0f) - glow) * px::ease (dt, 10.0f); }
    void paint (px::Canvas&) override {}

    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override
    {
        dragging = true; start = p; startUnrest = unrestNorm; startDepth = depthNorm;
        unrestAtt.beginGesture(); depthAtt.beginGesture();
    }

    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys& m) override
    {
        const float sens = m.isShiftDown() ? 0.0012f : 0.0065f;
        unrestAtt.setValueAsPartOfGesture (unrest.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startUnrest + (p.x - start.x) * sens)));
        depthAtt.setValueAsPartOfGesture (depth.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startDepth + (p.y - start.y) * sens)));
    }

    void mouseUp (juce::Point<float>) override { dragging = false; unrestAtt.endGesture(); depthAtt.endGesture(); }

    void mouseDoubleClick (juce::Point<float>) override
    {
        unrestAtt.setValueAsCompleteGesture (unrest.convertFrom0to1 (unrest.getDefaultValue()));
        depthAtt.setValueAsCompleteGesture (depth.convertFrom0to1 (depth.getDefaultValue()));
    }

    void mouseWheel (float dy, const juce::ModifierKeys& m) override
    {
        const float n = juce::jlimit (0.0f, 1.0f, depthNorm - dy * (m.isShiftDown() ? 0.01f : 0.05f));
        depthAtt.setValueAsCompleteGesture (depth.convertFrom0to1 (n));
    }

    juce::MouseCursor getCursor() const override { return juce::MouseCursor::UpDownLeftRightResizeCursor; }
    juce::String getReadout() const override
    {
        return "UNREST " + unrest.getCurrentValueAsText() + "%  DEPTH " + depth.getCurrentValueAsText() + "%";
    }

    bool isDragging() const noexcept { return dragging; }
    float getGlow() const noexcept { return glow; }

private:
    juce::RangedAudioParameter& unrest;
    juce::RangedAudioParameter& depth;
    juce::ParameterAttachment unrestAtt, depthAtt;
    float unrestNorm = 0.0f, depthNorm = 0.0f, glow = 0.0f, startUnrest = 0.0f, startDepth = 0.0f;
    juce::Point<float> start;
    bool dragging = false;
};
