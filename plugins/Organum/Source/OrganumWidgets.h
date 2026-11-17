#pragma once
#include <pixelui/Widget.h>
#include <pixelui/Widgets.h>
#include <pixelui/Palette.h>
#include <pixelui/PixelFont.h>
#include <juce_audio_basics/juce_audio_basics.h>

/** Organum's accent: lapis blue, the light of a stained-glass rose window. Everything else comes from the shared palette. */
namespace organpal
{
inline constexpr px::RGB glow = 0x4f7dff; // accent
inline constexpr px::RGB hot  = 0xcad8ff; // highlight
inline constexpr px::RGB dim  = 0x16204a; // unlit / dim accent
inline constexpr px::RGB deep = 0x070a18; // accent-tinted black

// bone shades of the levers and pipes (not accents: aged bone, from the shared bone colour)
inline constexpr px::RGB boneHi   = 0xe9e0cf;
inline constexpr px::RGB boneMid  = 0xa59b89;
inline constexpr px::RGB boneDark = 0x6b6356;
inline constexpr px::RGB boneOld  = 0x8c7658; // brown: sub drawbars (16', 5 1/3')
inline constexpr px::RGB boneOldD = 0x4e3f2e;
inline constexpr px::RGB charred  = 0x3b3631; // black: non-octave drawbars (2 2/3', 1 3/5', 1 1/3')
inline constexpr px::RGB charHi   = 0x6a625a;
}

/** Page tabs (not a parameter). */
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
            if (l > 0.03f) c.fillRect (x - 2, y - 1, w + 4, 7, mix (pal::ink, organpal::dim, l));
            const RGB off = hovered && hoverTab == i ? pal::bone : pal::smoke;
            font::drawText (c, x, y, txt, mix (off, organpal::hot, l));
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
    static constexpr int gap = 10;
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

/** "< VALUE >" stepper bound to a choice parameter. Arrows / wheel step, the name opens a menu (owned by the editor). */
class ParamStepper : public px::Selector
{
public:
    ParamStepper (juce::RangedAudioParameter& p, juce::StringArray names)
        : param (p), items (std::move (names)), att (p, [this] (float v) { index = juce::jlimit (0, items.size() - 1, juce::roundToInt (v)); })
    {
        att.sendInitialUpdate();
        accent = organpal::glow;
        getText = [this] { return items[index]; };
        onStep = [this] (int dir) { att.setValueAsCompleteGesture ((float) ((index + dir + items.size()) % items.size())); };
    }

    void choose (int i) { att.setValueAsCompleteGesture ((float) juce::jlimit (0, items.size() - 1, i)); flashNow(); }
    const juce::StringArray& getItems() const noexcept { return items; }

    void mouseWheel (float dy, const juce::ModifierKeys&) override { onStep (dy > 0.0f ? -1 : 1); flashNow(); }
    juce::String getReadout() const override { return param.getName (32) + " " + param.getCurrentValueAsText(); }
    int getIndex() const noexcept { return index; }

private:
    juce::RangedAudioParameter& param;
    juce::StringArray items;
    juce::ParameterAttachment att;
    int index = 0;
};

/** A drawbar as a bone lever hanging out of the console: the further it is pulled out (down), the louder its rank.
    Drag (snaps to the 9 positions, shift = continuous and fine), wheel = one step, double-click = default, a click on
    the footage label below toggles the rank fully in / fully out. While hovered or dragged a plate shows the value.
    Sub drawbars are old brown bone, octaves white bone, the non-octave ranks charred bone (the classic colours). */
class BoneDrawbar : public px::Widget
{
public:
    enum Kind { white, brown, black };

    BoneDrawbar (juce::RangedAudioParameter& p, Kind k, juce::String footage, juce::String role, juce::String top, juce::String bottom)
        : param (p), kind (k), feet (std::move (footage)), roleName (std::move (role)), labelTop (std::move (top)), labelBot (std::move (bottom)),
          att (p, [this] (float v) { value = v; })
    {
        att.sendInitialUpdate();
        shown = value;
    }

    static constexpr int maxLen = 40;  // px at 8
    static constexpr int labelDy = 52; // footage label below the rail

    float lit = 0.0f;  // set by the editor: how loud this rank sounds (0..1)

    float getShown() const noexcept { return shown; }
    float getValue() const noexcept { return value; }
    int tipY() const noexcept { return bounds.getY() + 3 + (int) std::lround (shown / 8.0f * (float) maxLen); }

    void update (float dt) override
    {
        // drawbars move with a little mechanical overshoot
        const float acc = (value - shown) * 260.0f - vel * 22.0f;
        vel += acc * dt;
        shown += vel * dt;
        if (std::abs (value - shown) < 0.002f && std::abs (vel) < 0.01f) { shown = value; vel = 0.0f; }
        glow += ((hovered || dragging ? 1.0f : 0.0f) - glow) * px::ease (dt, 10.0f);
        litS += (lit - litS) * px::ease (dt, lit > litS ? 20.0f : 5.0f);
    }

    void paint (px::Canvas& c) override
    {
        using namespace px;
        const int cx = bounds.getCentreX(), y0 = bounds.getY() + 2;
        RGB hi, mid, dk;
        switch (kind)
        {
            case brown: hi = organpal::boneOld; mid = mix (organpal::boneOld, organpal::boneOldD, 0.45f); dk = organpal::boneOldD; break;
            case black: hi = organpal::charHi;  mid = organpal::charred; dk = 0x1e1b19; break;
            default:    hi = organpal::boneHi;  mid = organpal::boneMid; dk = organpal::boneDark; break;
        }
        const float shine = 0.18f * glow + 0.3f * litS;
        hi = mix (hi, organpal::hot, shine * 0.6f);
        mid = mix (mid, organpal::glow, shine * 0.2f);

        // slot in the console rail
        c.fillRect (cx - 3, y0 - 2, 7, 3, 0x050506);
        c.hline (cx - 3, cx + 3, y0 - 3, pal::ash);
        c.set (cx - 3, y0 - 2, pal::iron); c.set (cx + 3, y0 - 2, pal::iron);

        const int tip = tipY();
        // shaft: a long bone with a notch at every step (the drawbar numbers)
        for (int y = y0; y < tip - 3; ++y)
        {
            const int d = y - y0;
            const bool notch = (d % 5) == 4;
            c.set (cx - 1, y, notch ? mid : hi);
            c.set (cx, y, notch ? dk : mid);
            c.set (cx + 1, y, dk);
            if (notch) c.set (cx - 2, y, mix (dk, pal::voidC, 0.4f));
        }
        // knob end: the head of a femur (two condyles)
        const int ky = tip - 4;
        static const char* const head[] = { ".##.##.", "#######", "#######", ".#####.", "..###.." };
        for (int j = 0; j < 5; ++j)
            for (int i = 0; i < 7; ++i)
                if (head[j][i] == '#')
                {
                    RGB col = mid;
                    if (j == 0 || i <= 1) col = hi;
                    if (i >= 5 || j == 4) col = dk;
                    if (j == 1 && (i == 2 || i == 4)) col = mix (hi, pal::bone, 0.5f);
                    c.set (cx - 3 + i, ky + j, col);
                }
        if (litS > 0.05f)
        {
            c.add (cx - 1, ky + 2, organpal::glow, 0.45f * litS);
            c.add (cx, ky + 2, organpal::glow, 0.55f * litS);
            c.add (cx + 1, ky + 2, organpal::glow, 0.45f * litS);
            c.add (cx, ky + 3, organpal::glow, 0.3f * litS);
        }
        // shadow under the knob
        for (int i = -2; i <= 2; ++i) c.dither (cx + i, ky + 5, 0x000000, 0.5f);

        // value plate while hovered / dragged
        if (glow > 0.05f)
        {
            const juce::String v = std::abs (value - std::round (value)) < 0.05f ? juce::String (juce::roundToInt (value)) : juce::String (value, 1);
            const int w = font::textWidth (v.toStdString()) + 4;
            const int px0 = cx + 5, py0 = ky - 1;
            c.fillRect (px0, py0, w, 7, mix (pal::voidC, organpal::deep, glow));
            c.rect (px0, py0, w, 7, mix (pal::voidC, organpal::dim, glow));
            font::drawText (c, px0 + 2, py0 + 1, v.toStdString(), mix (pal::voidC, organpal::hot, glow));
        }

        // footage
        const RGB col = mix (pal::smoke, pal::bone, std::max (glow, labelHover ? 1.0f : 0.0f));
        const int ly = bounds.getY() + labelDy;
        font::drawCentred (c, cx + (labelBot.isEmpty() ? 1 : 0), ly, labelTop.toStdString(), col);
        if (labelBot.isNotEmpty()) font::drawCentred (c, cx, ly + 6, labelBot.toStdString(), mix (pal::ash, col, 0.6f));
    }

    void mouseMove (juce::Point<float> p) override { labelHover = p.y >= (float) (bounds.getY() + labelDy - 1); }

    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override
    {
        if (p.y >= (float) (bounds.getY() + labelDy - 1))
        {
            att.setValueAsCompleteGesture (value > 0.05f ? 0.0f : 8.0f); // label: all in / all out
            return;
        }
        dragging = true; startY = p.y; startVal = value;
        att.beginGesture();
    }

    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys& m) override
    {
        if (! dragging) return;
        float v = startVal + (p.y - startY) * (m.isShiftDown() ? 0.04f : 8.0f / (float) maxLen);
        v = juce::jlimit (0.0f, 8.0f, v);
        if (! m.isShiftDown()) v = std::round (v);
        att.setValueAsPartOfGesture (v);
    }

    void mouseUp (juce::Point<float>) override { if (dragging) { dragging = false; att.endGesture(); } }
    void mouseDoubleClick (juce::Point<float>) override { att.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue())); }
    void mouseWheel (float dy, const juce::ModifierKeys&) override
    {
        att.setValueAsCompleteGesture (juce::jlimit (0.0f, 8.0f, std::round (value) + (dy > 0.0f ? -1.0f : 1.0f)));
    }

    juce::MouseCursor getCursor() const override { return juce::MouseCursor::UpDownResizeCursor; }
    juce::String getReadout() const override
    {
        if (labelHover) return "DRAWBAR " + feet + " - CLICK: ALL IN / ALL OUT";
        return "DRAWBAR " + feet + " " + roleName + " " + param.getCurrentValueAsText();
    }
    bool isDragging() const noexcept { return dragging; }

private:
    juce::RangedAudioParameter& param;
    Kind kind;
    juce::String feet, roleName, labelTop, labelBot;
    juce::ParameterAttachment att;
    float value = 0.0f, shown = 0.0f, vel = 0.0f, glow = 0.0f, litS = 0.0f, startY = 0.0f, startVal = 0.0f;
    bool dragging = false, labelHover = false;
};

/** The manual, playable with the mouse (lower on a key = louder). Shows the keys held from MIDI too, the split point
    and the key the pedal follows. Drag across the keys for a glissando. */
class KeyboardWidget : public px::Widget
{
public:
    explicit KeyboardWidget (juce::MidiKeyboardState& s) : state (s) {}
    /** Releases only the key held with the mouse (keys held via MIDI must survive closing the editor). */
    ~KeyboardWidget() override { release(); }

    static constexpr int lo = 36, hi = 96, keyH = 12;

    std::function<bool (int)> isHeld;   // from the DSP (MIDI + mouse)
    int splitKey = -1, pedalKey = -1;   // set every frame by the editor (-1 = none)

    static bool black (int n) noexcept { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
    static int whiteCount() noexcept { int w = 0; for (int k = lo; k <= hi; ++k) w += black (k) ? 0 : 1; return w; }
    int keyX (int n) const noexcept
    {
        int x = bounds.getX() + 2;
        for (int k = lo; k < n; ++k) if (! black (k)) x += 5;
        return black (n) ? x - 2 : x;
    }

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
        c.fillRect (bounds.getX(), y - 1, bounds.getWidth(), keyH + 3, 0x0b0b0e);
        c.hline (bounds.getX(), bounds.getRight() - 1, y - 1, pal::iron);
        auto keyGlow = [&] (int k) { return k == pedalKey ? organpal::hot : (splitKey >= 0 && k < splitKey ? mix (organpal::glow, organpal::dim, 0.35f) : organpal::glow); };
        for (int k = lo; k <= hi; ++k)
        {
            if (black (k)) continue;
            const int x = keyX (k);
            const float d = down[(size_t) k];
            const bool hov = hovered && hoverKey == k;
            RGB base = splitKey >= 0 && k < splitKey ? mix (organpal::boneMid, organpal::boneDark, 0.3f) : mix (organpal::boneMid, pal::bone, 0.65f);
            if (hov) base = mix (base, organpal::boneHi, 0.6f);
            const RGB col = mix (base, keyGlow (k), d * 0.85f);
            const int sink = d > 0.5f ? 1 : 0;
            c.fillRect (x, y + sink, 4, keyH - sink, col);
            c.hline (x, x + 3, y + sink, mix (col, pal::voidC, 0.35f));    // shadow under the key slip
            c.hline (x, x + 3, y + keyH - 1, mix (col, pal::voidC, 0.45f)); // front lip
            c.set (x, y + keyH - 2, mix (col, organpal::boneHi, 0.4f));
        }
        for (int k = lo; k <= hi; ++k)
        {
            if (! black (k)) continue;
            const int x = keyX (k);
            const float d = down[(size_t) k];
            const bool hov = hovered && hoverKey == k;
            const RGB col = mix (hov ? (RGB) 0x2a2830 : (RGB) 0x141318, keyGlow (k), d * 0.9f);
            c.fillRect (x, y, 3, 7, col);
            c.set (x, y + 6 - (d > 0.5f ? 1 : 0), mix (col, pal::smoke, 0.5f)); // highlight on the front edge
            c.set (x + 2, y, mix (col, pal::voidC, 0.5f));
        }
        if (splitKey >= lo && splitKey <= hi)
        {
            const int sx = keyX (splitKey) - 1;
            c.vline (sx, y - 4, y - 2, organpal::glow);
            c.set (sx - 1, y - 4, organpal::glow); c.set (sx + 1, y - 4, organpal::glow);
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

/** Invisible handle over the rose window: click toggles the rotor SLOW <-> FAST (like the half-moon switch). */
class RoseHandle : public px::Widget
{
public:
    explicit RoseHandle (juce::RangedAudioParameter& rotorParam)
        : param (rotorParam), att (rotorParam, [this] (float v) { speed = juce::roundToInt (v); })
    {
        att.sendInitialUpdate();
    }

    void update (float dt) override { glow += ((hovered ? 1.0f : 0.0f) - glow) * px::ease (dt, 10.0f); }
    void paint (px::Canvas&) override {}
    void mouseDown (juce::Point<float>, const juce::ModifierKeys&) override { att.setValueAsCompleteGesture (speed == 2 ? 1.0f : 2.0f); }
    void mouseWheel (float dy, const juce::ModifierKeys&) override
    {
        att.setValueAsCompleteGesture ((float) juce::jlimit (0, 2, speed + (dy > 0.0f ? 1 : -1)));
    }
    juce::MouseCursor getCursor() const override { return juce::MouseCursor::PointingHandCursor; }
    juce::String getReadout() const override { return "ROTOR " + param.getCurrentValueAsText() + " - CLICK: SLOW / FAST"; }
    float getGlow() const noexcept { return glow; }

private:
    juce::RangedAudioParameter& param;
    juce::ParameterAttachment att;
    int speed = 1;
    float glow = 0.0f;
};

/** Invisible handle over the swell box behind the pipes: drag up = open (louder, brighter), down = closed. */
class SwellHandle : public px::Widget
{
public:
    explicit SwellHandle (juce::RangedAudioParameter& swellParam)
        : param (swellParam), att (swellParam, [this] (float v) { norm = param.convertTo0to1 (v); })
    {
        att.sendInitialUpdate();
    }

    void update (float dt) override { glow += ((hovered || dragging ? 1.0f : 0.0f) - glow) * px::ease (dt, 10.0f); }
    void paint (px::Canvas&) override {}
    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override { dragging = true; startY = p.y; startN = norm; att.beginGesture(); }
    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys& m) override
    {
        const float n = juce::jlimit (0.0f, 1.0f, startN + (startY - p.y) * (m.isShiftDown() ? 0.0015f : 0.009f));
        att.setValueAsPartOfGesture (param.convertFrom0to1 (n));
    }
    void mouseUp (juce::Point<float>) override { dragging = false; att.endGesture(); }
    void mouseDoubleClick (juce::Point<float>) override { att.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue())); }
    void mouseWheel (float dy, const juce::ModifierKeys& m) override
    {
        att.setValueAsCompleteGesture (param.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, norm + dy * (m.isShiftDown() ? 0.01f : 0.05f))));
    }
    juce::MouseCursor getCursor() const override { return juce::MouseCursor::UpDownResizeCursor; }
    juce::String getReadout() const override { return "SWELL " + param.getCurrentValueAsText() + "% - DRAG THE PIPES"; }
    float getGlow() const noexcept { return glow; }

private:
    juce::RangedAudioParameter& param;
    juce::ParameterAttachment att;
    float norm = 1.0f, glow = 0.0f, startY = 0.0f, startN = 0.0f;
    bool dragging = false;
};
