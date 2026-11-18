#pragma once
#include <pixelui/Widget.h>
#include <pixelui/Widgets.h>
#include <pixelui/Palette.h>
#include <pixelui/PixelFont.h>
#include <juce_audio_basics/juce_audio_basics.h>

/** Hydra's accent: poison chartreuse (venom, the eyes, the light of the cave mouth). */
namespace hydrapal
{
inline constexpr px::RGB venom = 0xb4e61e; // accent
inline constexpr px::RGB hot   = 0xeeff8a; // highlight
inline constexpr px::RGB dim   = 0x27350b; // unlit / dim accent
inline constexpr px::RGB deep  = 0x0a0f05; // accent-tinted black

// the serpent (not accents: dark olive scales derived from the accent)
inline constexpr px::RGB scaleHi   = 0x56653a;
inline constexpr px::RGB scaleMid  = 0x34401f;
inline constexpr px::RGB scaleDark = 0x1c2412;
inline constexpr px::RGB belly     = 0x6e6a48;
inline constexpr px::RGB gum       = 0x3a0d14;
}

/** Page tabs (not a parameter). */
class TabBar : public px::Widget
{
public:
    juce::StringArray tabs;
    int index = 0;
    int gap = 10;
    std::function<void (int)> onChange;
    std::function<bool (int)> isMarked; // optional: tab drawn struck through (a severed head)
    juce::String readout = "PAGE";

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
            if (l > 0.03f) c.fillRect (x - 2, y - 1, w + 4, 7, mix (pal::ink, hydrapal::dim, l));
            const RGB off = hovered && hoverTab == i ? pal::bone : pal::smoke;
            font::drawText (c, x, y, txt, mix (off, hydrapal::hot, l));
            if (isMarked && isMarked (i)) c.hline (x - 1, x + w, y + 2, pal::blood);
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
    juce::String getReadout() const override { return readout + " " + (hoverTab >= 0 ? tabs[hoverTab] : tabs[index]); }

    int preferredWidth() const
    {
        int w = 4;
        for (auto& t : tabs) w += px::font::textWidth (t.toStdString()) + gap;
        return w - gap;
    }

private:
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

/** A venom drop LED + label bound to a bool parameter. */
class VenomToggle : public px::Widget
{
public:
    VenomToggle (juce::RangedAudioParameter& p, juce::String text, juce::String readoutName)
        : param (p), label (std::move (text)), name (std::move (readoutName)),
          attachment (p, [this] (float v) { on = v > 0.5f; })
    {
        attachment.sendInitialUpdate();
        level = on ? 1.0f : 0.0f;
    }

    bool isOn() const noexcept { return on; }
    px::RGB onColour = hydrapal::venom;

    void update (float dt) override
    {
        level += ((on ? 1.0f : 0.0f) - level) * px::ease (dt, 14.0f);
        t += dt;
    }

    void paint (px::Canvas& c) override
    {
        using namespace px;
        const int x = bounds.getX(), y = bounds.getY() + 1;
        // drop: 3 wide, 4 high
        const RGB col = mix (hydrapal::dim, onColour, level);
        c.set (x + 1, y, col);
        c.fillRect (x, y + 1, 3, 2, col);
        c.set (x + 1, y + 3, col);
        if (level > 0.5f) c.set (x, y + 1, mix (onColour, pal::bone, 0.6f));
        for (int j = -1; j <= 4; ++j)
            for (int i = -1; i <= 3; ++i)
                c.add (x + i, y + j, onColour, 0.06f * level);
        font::drawText (c, x + 6, y - 1, label.toStdString(), mix (pal::smoke, pal::bone, level * (hovered ? 1.0f : 0.85f) + (hovered ? 0.2f : 0.0f)));
    }

    void mouseDown (juce::Point<float>, const juce::ModifierKeys&) override { attachment.setValueAsCompleteGesture (on ? 0.0f : 1.0f); }
    juce::MouseCursor getCursor() const override { return juce::MouseCursor::PointingHandCursor; }
    juce::String getReadout() const override { return name + (on ? " ON" : " OFF"); }

private:
    juce::RangedAudioParameter& param;
    juce::String label, name;
    bool on = false;
    float level = 0.0f, t = 0.0f;
    juce::ParameterAttachment attachment;
};

/** A small plate button with a label. */
class PlateButton : public px::Widget
{
public:
    PlateButton (juce::String text, juce::String readoutText) : label (std::move (text)), readout (std::move (readoutText)) {}

    std::function<void()> onPress;
    std::function<juce::String()> getLabel; // optional dynamic label
    px::RGB accent = hydrapal::venom;

    void flashNow() noexcept { flash = 1.0f; }

    void update (float dt) override
    {
        flash = std::max (0.0f, flash - dt * 2.2f);
        glow += ((hovered ? 1.0f : 0.0f) - glow) * px::ease (dt, 12.0f);
    }

    void paint (px::Canvas& c) override
    {
        using namespace px;
        const int x = bounds.getX(), y = bounds.getY(), w = bounds.getWidth(), h = bounds.getHeight();
        c.fillRect (x + 1, y + 1, w - 2, h - 2, mix (pal::ink, hydrapal::dim, 0.15f + 0.35f * glow + 0.6f * flash));
        const RGB edge = mix (pal::iron, accent, 0.2f + 0.3f * glow + 0.8f * flash);
        c.hline (x + 1, x + w - 2, y, edge);
        c.hline (x + 1, x + w - 2, y + h - 1, mix (edge, pal::voidC, 0.5f));
        c.vline (x, y + 1, y + h - 2, edge);
        c.vline (x + w - 1, y + 1, y + h - 2, mix (edge, pal::voidC, 0.5f));
        const auto txt = (getLabel ? getLabel() : label).toStdString();
        font::drawCentred (c, bounds.getCentreX(), y + (h - 5) / 2 + (pressed ? 1 : 0), txt, mix (mix (pal::smoke, pal::bone, glow), hydrapal::hot, flash));
    }

    void mouseDown (juce::Point<float>, const juce::ModifierKeys&) override { pressed = true; if (onPress) onPress(); flashNow(); }
    void mouseUp (juce::Point<float>) override { pressed = false; }
    juce::MouseCursor getCursor() const override { return juce::MouseCursor::PointingHandCursor; }
    juce::String getReadout() const override { return readout; }

private:
    juce::String label, readout;
    float flash = 0.0f, glow = 0.0f;
    bool pressed = false;
};

/** Invisible handle over a head of the hydra (the editor moves its bounds with the head every frame).
    Drag: x = unison detune, y = level. A click without dragging selects the head. Double-click = defaults. */
class HeadHandle : public px::Widget
{
public:
    HeadHandle (int headIndex, juce::RangedAudioParameter& detuneParam, juce::RangedAudioParameter& levelParam)
        : head (headIndex), detune (detuneParam), level (levelParam),
          detAtt (detuneParam, [this] (float v) { detNorm = detune.convertTo0to1 (v); }),
          lvlAtt (levelParam, [this] (float v) { lvlNorm = level.convertTo0to1 (v); })
    {
        detAtt.sendInitialUpdate();
        lvlAtt.sendInitialUpdate();
    }

    std::function<void (int)> onSelect;

    void update (float dt) override { glow += ((hovered || dragging ? 1.0f : 0.0f) - glow) * px::ease (dt, 10.0f); }
    void paint (px::Canvas&) override {}

    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override
    {
        dragging = true; moved = false; start = p; startDet = detNorm; startLvl = lvlNorm;
        detAtt.beginGesture(); lvlAtt.beginGesture();
        if (onSelect) onSelect (head);
    }

    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys& m) override
    {
        if (! moved && p.getDistanceFrom (start) < 2.5f) return;
        moved = true;
        const float sens = m.isShiftDown() ? 0.0012f : 0.0065f;
        detAtt.setValueAsPartOfGesture (detune.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startDet + (p.x - start.x) * sens)));
        lvlAtt.setValueAsPartOfGesture (level.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startLvl + (start.y - p.y) * sens)));
    }

    void mouseUp (juce::Point<float>) override { dragging = false; detAtt.endGesture(); lvlAtt.endGesture(); }

    void mouseDoubleClick (juce::Point<float>) override
    {
        detAtt.setValueAsCompleteGesture (detune.convertFrom0to1 (detune.getDefaultValue()));
        lvlAtt.setValueAsCompleteGesture (level.convertFrom0to1 (level.getDefaultValue()));
    }

    void mouseWheel (float dy, const juce::ModifierKeys& m) override
    {
        lvlAtt.setValueAsCompleteGesture (level.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, lvlNorm + dy * (m.isShiftDown() ? 0.01f : 0.05f))));
    }

    juce::MouseCursor getCursor() const override { return juce::MouseCursor::DraggingHandCursor; }
    juce::String getReadout() const override
    {
        static const char* n[] = { "I", "II", "III" };
        if (dragging && moved) return juce::String ("HEAD ") + n[head] + "  LEVEL " + level.getCurrentValueAsText() + "  DETUNE " + detune.getCurrentValueAsText();
        return juce::String ("HEAD ") + n[head] + "  DRAG: X DETUNE  Y LEVEL";
    }

    float getGlow() const noexcept { return glow; }
    bool isDragging() const noexcept { return dragging && moved; }

private:
    int head;
    juce::RangedAudioParameter& detune;
    juce::RangedAudioParameter& level;
    juce::ParameterAttachment detAtt, lvlAtt;
    float detNorm = 0.0f, lvlNorm = 0.0f, glow = 0.0f, startDet = 0.0f, startLvl = 0.0f;
    juce::Point<float> start;
    bool dragging = false, moved = false;
};

/** Playable keyboard strip (mouse). Lower on the key = louder. */
class KeyboardWidget : public px::Widget
{
public:
    explicit KeyboardWidget (juce::MidiKeyboardState& s) : state (s) {}
    ~KeyboardWidget() override { release(); }

    int lo = 36, hi = 84;
    static constexpr int keyH = 11;
    std::function<bool (int)> isHeld;

    static bool black (int n) noexcept { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
    int keyX (int n) const noexcept
    {
        int x = bounds.getX() + 1;
        for (int k = lo; k < n; ++k) if (! black (k)) x += 5;
        return black (n) ? x - 2 : x;
    }
    int preferredWidth() const noexcept { int w = 0; for (int k = lo; k <= hi; ++k) w += black (k) ? 0 : 5; return w + 1; }

    void update (float dt) override
    {
        for (int k = lo; k <= hi; ++k)
        {
            const bool on = isHeld && isHeld (k);
            auto& d = down[(size_t) k];
            d += ((on ? 1.0f : 0.0f) - d) * px::ease (dt, on ? 40.0f : 12.0f);
        }
    }

    void paint (px::Canvas& c) override
    {
        using namespace px;
        const int y = bounds.getY() + 1;
        c.fillRect (bounds.getX(), y - 1, bounds.getWidth(), keyH + 2, 0x08090a);
        for (int k = lo; k <= hi; ++k)
        {
            if (black (k)) continue;
            const int x = keyX (k);
            const float d = down[(size_t) k];
            RGB base = hovered && hoverKey == k ? (RGB) 0xb8b19c : (RGB) 0x8e8877;
            const RGB col = mix (base, hydrapal::venom, d * 0.85f);
            const int sink = d > 0.5f ? 1 : 0;
            c.fillRect (x, y + sink, 4, keyH - sink, col);
            c.hline (x, x + 3, y + sink, mix (col, pal::voidC, 0.4f));
            c.hline (x, x + 3, y + keyH - 1, mix (col, pal::voidC, 0.45f));
        }
        for (int k = lo; k <= hi; ++k)
        {
            if (! black (k)) continue;
            const int x = keyX (k);
            const float d = down[(size_t) k];
            const RGB col = mix (hovered && hoverKey == k ? (RGB) 0x2a2c26 : (RGB) 0x121410, hydrapal::venom, d * 0.9f);
            c.fillRect (x, y, 3, 7, col);
            c.set (x + 1, y + 6, mix (col, pal::smoke, 0.5f));
        }
    }

    void mouseMove (juce::Point<float> p) override { hoverKey = keyAt (p); }
    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override { press (keyAt (p), p); }
    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys&) override
    {
        const int k = keyAt (p);
        hoverKey = k;
        if (k != playing) press (k, p);
    }
    void mouseUp (juce::Point<float>) override { release(); }
    juce::MouseCursor getCursor() const override { return juce::MouseCursor::PointingHandCursor; }
    juce::String getReadout() const override
    {
        return hoverKey >= 0 ? "PLAY " + juce::MidiMessage::getMidiNoteName (hoverKey, true, true, 4).toUpperCase() + " - LOWER ON THE KEY = LOUDER"
                             : juce::String ("PLAY WITH THE MOUSE");
    }

private:
    int keyAt (juce::Point<float> p) const noexcept
    {
        const int y = bounds.getY() + 1;
        if (p.y < (float) y - 1.0f || p.y > (float) (y + keyH)) return -1;
        if (p.y < (float) (y + 7))
            for (int k = lo; k <= hi; ++k)
                if (black (k) && p.x >= (float) keyX (k) && p.x < (float) (keyX (k) + 3)) return k;
        for (int k = lo; k <= hi; ++k)
            if (! black (k) && p.x >= (float) keyX (k) && p.x < (float) (keyX (k) + 5)) return k;
        return -1;
    }
    void press (int k, juce::Point<float> p)
    {
        release();
        if (k < 0) return;
        const float vel = juce::jlimit (0.3f, 1.0f, 0.35f + 0.65f * (p.y - (float) bounds.getY()) / (float) keyH);
        state.noteOn (1, k, vel);
        playing = k;
    }
    void release()
    {
        if (playing >= 0) state.noteOff (1, playing, 0.0f);
        playing = -1;
    }

    juce::MidiKeyboardState& state;
    std::array<float, 128> down {};
    int hoverKey = -1, playing = -1;
};
