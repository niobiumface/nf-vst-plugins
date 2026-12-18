#pragma once
#include <pixelui/Widget.h>
#include <pixelui/Widgets.h>
#include <pixelui/Palette.h>
#include <pixelui/PixelFont.h>
#include <juce_audio_basics/juce_audio_basics.h>

/** Lich's accent: frost violet-blue (the book's light, the eyes, the crown's gems, the soul thread). */
namespace lichpal
{
inline constexpr px::RGB frost = 0x7f86ff; // accent
inline constexpr px::RGB hot   = 0xd6dbff; // highlight
inline constexpr px::RGB dim   = 0x1e2152; // unlit / dim accent
inline constexpr px::RGB deep  = 0x07081a; // accent-tinted black

// scene materials (desaturated, derived from the accent)
inline constexpr px::RGB boneHi   = 0xc3c1d2;
inline constexpr px::RGB boneMid  = 0x8d8aa2;
inline constexpr px::RGB boneDark = 0x4b4862;
inline constexpr px::RGB robeHi   = 0x2d2950;
inline constexpr px::RGB robeMid  = 0x1b1834;
inline constexpr px::RGB robeDark = 0x0e0c1d;
inline constexpr px::RGB vellum   = 0x9c98b6;
inline constexpr px::RGB vellumLo = 0x5f5b7c;
inline constexpr px::RGB inkC     = 0x23203c;
inline constexpr px::RGB leather  = 0x1f1a3a;
inline constexpr px::RGB gold     = 0x8c86b8; // the crown is cold silver-violet, not gold
}

/** Page tabs (not a parameter). */
class TabBar : public px::Widget
{
public:
    juce::StringArray tabs;
    int index = 0;
    int gap = 8;
    std::function<void (int)> onChange;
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
            if (l > 0.03f) c.fillRect (x - 2, y - 1, w + 4, 7, mix (pal::ink, lichpal::dim, l));
            const RGB off = hovered && hoverTab == i ? pal::bone : pal::smoke;
            font::drawText (c, x, y, txt, mix (off, lichpal::hot, l));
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
            if (p.x >= x - 3.0f && p.x < x + (float) px::font::textWidth (tabs[i].toStdString()) + 3.0f) return i;
        }
        return -1;
    }
    std::vector<float> lit;
    int hoverTab = -1;
};

/** A rune LED + label bound to a bool parameter. */
class RuneToggle : public px::Widget
{
public:
    RuneToggle (juce::RangedAudioParameter& p, juce::String text, juce::String readoutName)
        : param (p), label (std::move (text)), name (std::move (readoutName)),
          attachment (p, [this] (float v) { on = v > 0.5f; })
    {
        attachment.sendInitialUpdate();
        level = on ? 1.0f : 0.0f;
    }

    bool isOn() const noexcept { return on; }

    void update (float dt) override { level += ((on ? 1.0f : 0.0f) - level) * px::ease (dt, 14.0f); }

    void paint (px::Canvas& c) override
    {
        using namespace px;
        const int x = bounds.getX(), y = bounds.getY();
        const RGB col = mix (lichpal::dim, lichpal::frost, level);
        // a small diamond rune
        c.set (x + 1, y, col); c.fillRect (x, y + 1, 3, 3, col); c.set (x + 1, y + 4, col);
        c.set (x + 1, y + 2, level > 0.5f ? lichpal::hot : lichpal::deep);
        for (int j = -1; j <= 5; ++j)
            for (int i = -1; i <= 3; ++i) c.add (x + i, y + j, lichpal::frost, 0.05f * level);
        font::drawText (c, x + 6, y, label.toStdString(), mix (pal::smoke, pal::bone, level * 0.85f + (hovered ? 0.15f : 0.0f)));
    }

    void mouseDown (juce::Point<float>, const juce::ModifierKeys&) override { attachment.setValueAsCompleteGesture (on ? 0.0f : 1.0f); }
    juce::MouseCursor getCursor() const override { return juce::MouseCursor::PointingHandCursor; }
    juce::String getReadout() const override { return name + (on ? " ON" : " OFF"); }

private:
    juce::RangedAudioParameter& param;
    juce::String label, name;
    bool on = false;
    float level = 0.0f;
    juce::ParameterAttachment attachment;
};

/** A small plate button with a label. */
class PlateButton : public px::Widget
{
public:
    PlateButton (juce::String text, juce::String readoutText) : label (std::move (text)), readout (std::move (readoutText)) {}

    std::function<void()> onPress;
    std::function<juce::String()> getLabel;
    std::function<bool()> isLit; // optional latched look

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
        const float lit = isLit && isLit() ? 0.5f : 0.0f;
        c.fillRect (x + 1, y + 1, w - 2, h - 2, mix (pal::ink, lichpal::dim, 0.15f + 0.35f * glow + 0.6f * flash + lit));
        const RGB edge = mix (pal::iron, lichpal::frost, 0.2f + 0.3f * glow + 0.8f * flash + lit);
        c.hline (x + 1, x + w - 2, y, edge);
        c.hline (x + 1, x + w - 2, y + h - 1, mix (edge, pal::voidC, 0.5f));
        c.vline (x, y + 1, y + h - 2, edge);
        c.vline (x + w - 1, y + 1, y + h - 2, mix (edge, pal::voidC, 0.5f));
        const auto txt = (getLabel ? getLabel() : label).toStdString();
        font::drawCentred (c, bounds.getCentreX(), y + (h - 5) / 2 + (pressed ? 1 : 0), txt, mix (mix (pal::smoke, pal::bone, glow + lit), lichpal::hot, flash));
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

/** "LABEL VALUE" bound to a choice parameter; click = popup menu at the mouse, wheel = step. */
class MenuChoice : public px::Widget
{
public:
    MenuChoice (juce::RangedAudioParameter& p, juce::String labelText, juce::StringArray optionTexts)
        : param (p), label (std::move (labelText)), options (std::move (optionTexts)),
          attachment (p, [this] (float v) { index = juce::jlimit (0, options.size() - 1, juce::roundToInt (v)); })
    {
        attachment.sendInitialUpdate();
    }

    int getIndex() const noexcept { return index; }

    void update (float dt) override { glow += ((hovered ? 1.0f : 0.0f) - glow) * px::ease (dt, 12.0f); }

    void paint (px::Canvas& c) override
    {
        using namespace px;
        const int x = bounds.getX(), y = bounds.getY();
        const int lw = label.isNotEmpty() ? font::textWidth (label.toStdString()) + 4 : 0;
        if (label.isNotEmpty()) font::drawText (c, x, y + 1, label.toStdString(), pal::smoke);
        const int bx = x + lw, bw = bounds.getWidth() - lw;
        c.fillRect (bx, y, bw, 7, mix (pal::ink, lichpal::dim, 0.25f + 0.4f * glow));
        c.hline (bx, bx + bw - 1, y + 7, mix (pal::iron, lichpal::frost, 0.2f + 0.5f * glow));
        const RGB tc = index == 0 ? pal::smoke : mix (pal::bone, lichpal::hot, glow);
        font::drawText (c, bx + 2, y + 1, options[index].toUpperCase().toStdString(), tc);
        // little arrow
        c.set (bx + bw - 4, y + 3, pal::smoke); c.set (bx + bw - 3, y + 4, pal::smoke); c.set (bx + bw - 2, y + 3, pal::smoke);
    }

    void mouseDown (juce::Point<float>, const juce::ModifierKeys&) override
    {
        juce::PopupMenu m;
        for (int i = 0; i < options.size(); ++i) m.addItem (i + 1, options[i], true, i == index);
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [this] (int r)
        {
            if (r > 0) attachment.setValueAsCompleteGesture ((float) (r - 1));
        });
    }

    void mouseWheel (float dy, const juce::ModifierKeys&) override
    {
        attachment.setValueAsCompleteGesture ((float) juce::jlimit (0, options.size() - 1, index + (dy > 0.0f ? -1 : 1)));
    }

    juce::MouseCursor getCursor() const override { return juce::MouseCursor::PointingHandCursor; }
    juce::String getReadout() const override { return param.getName (40) + " " + param.getCurrentValueAsText(); }

private:
    juce::RangedAudioParameter& param;
    juce::String label;
    juce::StringArray options;
    int index = 0;
    float glow = 0.0f;
    juce::ParameterAttachment attachment;
};

/** Invisible handle over the book. Drag through the pages: x = wavetable position, y = warp 1 amount.
    Double-click = both back to their defaults. */
class BookHandle : public px::Widget
{
public:
    void bind (juce::RangedAudioParameter& posParam, juce::RangedAudioParameter& warpParam)
    {
        pos = &posParam; warp = &warpParam;
        posAtt = std::make_unique<juce::ParameterAttachment> (posParam, [this] (float v) { posNorm = pos->convertTo0to1 (v); });
        warpAtt = std::make_unique<juce::ParameterAttachment> (warpParam, [this] (float v) { warpNorm = warp->convertTo0to1 (v); });
        posAtt->sendInitialUpdate();
        warpAtt->sendInitialUpdate();
    }

    std::function<juce::String()> warpName;

    void update (float dt) override { glow += ((hovered || dragging ? 1.0f : 0.0f) - glow) * px::ease (dt, 10.0f); }
    void paint (px::Canvas&) override {}

    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override
    {
        if (posAtt == nullptr) return;
        dragging = true; start = p; startPos = posNorm; startWarp = warpNorm;
        posAtt->beginGesture(); warpAtt->beginGesture();
    }

    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys& m) override
    {
        if (! dragging) return;
        const float sens = m.isShiftDown() ? 0.0015f : 0.0085f;
        posAtt->setValueAsPartOfGesture (pos->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startPos + (p.x - start.x) * sens)));
        warpAtt->setValueAsPartOfGesture (warp->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startWarp + (start.y - p.y) * sens)));
    }

    void mouseUp (juce::Point<float>) override
    {
        if (! dragging) return;
        dragging = false; posAtt->endGesture(); warpAtt->endGesture();
    }

    void mouseDoubleClick (juce::Point<float>) override
    {
        if (posAtt == nullptr) return;
        posAtt->setValueAsCompleteGesture (pos->convertFrom0to1 (pos->getDefaultValue()));
        warpAtt->setValueAsCompleteGesture (warp->convertFrom0to1 (warp->getDefaultValue()));
    }

    void mouseWheel (float dy, const juce::ModifierKeys& m) override
    {
        if (posAtt == nullptr) return;
        posAtt->setValueAsCompleteGesture (pos->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, posNorm + dy * (m.isShiftDown() ? 0.005f : 0.03f))));
    }

    juce::MouseCursor getCursor() const override { return juce::MouseCursor::DraggingHandCursor; }
    juce::String getReadout() const override
    {
        if (pos == nullptr) return {};
        const auto wn = warpName ? warpName() : juce::String ("WARP");
        if (dragging) return "POSITION " + pos->getCurrentValueAsText() + "  " + wn + " " + warp->getCurrentValueAsText();
        return "THE BOOK: DRAG X POSITION  Y " + wn + "  DROP A SAMPLE = RESYNTH";
    }

    float getGlow() const noexcept { return glow; }
    bool isDragging() const noexcept { return dragging; }

private:
    juce::RangedAudioParameter* pos = nullptr;
    juce::RangedAudioParameter* warp = nullptr;
    std::unique_ptr<juce::ParameterAttachment> posAtt, warpAtt;
    float posNorm = 0.0f, warpNorm = 0.0f, glow = 0.0f, startPos = 0.0f, startWarp = 0.0f;
    juce::Point<float> start;
    bool dragging = false;
};

/** Draw the current frame with the mouse. The editor supplies the samples and receives the edits. */
class WaveDraw : public px::Widget
{
public:
    std::function<const float*()> getFrame;          // 2048 samples or nullptr
    std::function<void (int from, int to, float a, float b)> onDraw; // sample range + values at both ends
    std::function<void()> onEnd;

    void update (float dt) override { glow += ((hovered || drawing ? 1.0f : 0.0f) - glow) * px::ease (dt, 10.0f); }

    void paint (px::Canvas& c) override
    {
        using namespace px;
        const int x = bounds.getX(), y = bounds.getY(), w = bounds.getWidth(), h = bounds.getHeight();
        c.fillRect (x, y, w, h, 0x08091a);
        c.rect (x - 1, y - 1, w + 2, h + 2, mix (pal::iron, lichpal::frost, 0.25f * glow));
        const int cy = y + h / 2;
        for (int i = x; i < x + w; i += 2) c.set (i, cy, lichpal::dim);
        for (int k = 1; k < 4; ++k) for (int j = y; j < y + h; j += 3) c.set (x + w * k / 4, j, 0x14163a);
        const float* f = getFrame ? getFrame() : nullptr;
        if (f == nullptr) return;
        int ly = 0;
        for (int i = 0; i < w; ++i)
        {
            const float v = f[(size_t) (i * 2048 / w)];
            const int py = juce::jlimit (y, y + h - 1, cy - (int) std::lround (v * (float) (h / 2 - 2)));
            if (i > 0) c.line (x + i - 1, ly, x + i, py, lichpal::frost);
            c.add (x + i, py - 1, lichpal::frost, 0.2f);
            c.add (x + i, py + 1, lichpal::frost, 0.2f);
            ly = py;
        }
        if (hovered && ! drawing) { c.vline (hoverX, y, y + h - 1, mix (lichpal::dim, lichpal::frost, 0.4f)); }
    }

    void mouseMove (juce::Point<float> p) override { hoverX = juce::jlimit (bounds.getX(), bounds.getRight() - 1, (int) p.x); }
    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override { drawing = true; last = p; drawTo (p); }
    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys&) override { drawTo (p); last = p; }
    void mouseUp (juce::Point<float>) override { drawing = false; if (onEnd) onEnd(); }
    juce::MouseCursor getCursor() const override { return juce::MouseCursor::CrosshairCursor; }
    juce::String getReadout() const override { return "DRAW THE FRAME"; }

private:
    void drawTo (juce::Point<float> p)
    {
        auto toSample = [this] (float px) { return juce::jlimit (0, 2047, (int) ((px - (float) bounds.getX()) / (float) bounds.getWidth() * 2048.0f)); };
        auto toVal = [this] (float py) { return juce::jlimit (-1.0f, 1.0f, ((float) bounds.getY() + (float) bounds.getHeight() * 0.5f - py) / ((float) bounds.getHeight() * 0.5f - 2.0f)); };
        int a = toSample (last.x), b = toSample (p.x);
        float va = toVal (last.y), vb = toVal (p.y);
        if (a > b) { std::swap (a, b); std::swap (va, vb); }
        // one logical pixel covers ~11 samples: widen a single click
        const int span = 2048 / bounds.getWidth();
        if (a == b) { a = std::max (0, a - span / 2); b = std::min (2047, a + span); }
        if (onDraw) onDraw (a, b, va, vb);
    }

    juce::Point<float> last;
    bool drawing = false;
    int hoverX = 0;
    float glow = 0.0f;
};

/** Harmonics 1..32 as sliders (sqrt scale). Drag up / down to set a harmonic's level. */
class HarmonicBars : public px::Widget
{
public:
    static constexpr int count = 32;
    std::function<float (int)> getMag;             // harmonic -> magnitude
    std::function<void (int, float)> onSet;        // harmonic, magnitude
    std::function<void()> onEnd;

    void update (float dt) override { glow += ((hovered || dragging ? 1.0f : 0.0f) - glow) * px::ease (dt, 10.0f); }

    void paint (px::Canvas& c) override
    {
        using namespace px;
        const int x = bounds.getX(), y = bounds.getY(), w = bounds.getWidth(), h = bounds.getHeight();
        c.fillRect (x, y, w, h, 0x08091a);
        c.rect (x - 1, y - 1, w + 2, h + 2, mix (pal::iron, lichpal::frost, 0.25f * glow));
        const int bw = w / count;
        for (int k = 0; k < count; ++k)
        {
            const float m = getMag ? getMag (k + 1) : 0.0f;
            const int bh = juce::jlimit (0, h - 2, (int) std::lround (std::sqrt (std::min (1.0f, m)) * (float) (h - 2)));
            const int bx = x + k * bw + 1;
            const bool hot = hovered && hoverK == k;
            c.fillRect (bx, y + 1, bw - 2, h - 2, hot ? (RGB) 0x101230 : (RGB) 0x0b0c22);
            const RGB col = mix (lichpal::dim, hot ? lichpal::hot : lichpal::frost, 0.45f + 0.55f * std::sqrt (std::min (1.0f, m)));
            c.fillRect (bx, y + h - 1 - bh, bw - 2, bh, col);
            if (bh > 0) c.hline (bx, bx + bw - 3, y + h - 1 - bh, lichpal::hot);
        }
    }

    void mouseMove (juce::Point<float> p) override { hoverK = barAt (p); }
    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override { dragging = true; set (p); }
    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys&) override { set (p); hoverK = barAt (p); }
    void mouseUp (juce::Point<float>) override { dragging = false; if (onEnd) onEnd(); }
    void mouseDoubleClick (juce::Point<float> p) override { const int k = barAt (p); if (k >= 0 && onSet) { onSet (k + 1, 0.0f); if (onEnd) onEnd(); } }
    juce::MouseCursor getCursor() const override { return juce::MouseCursor::UpDownResizeCursor; }
    juce::String getReadout() const override
    {
        if (hoverK < 0) return "HARMONICS";
        const float m = getMag ? getMag (hoverK + 1) : 0.0f;
        return "HARMONIC " + juce::String (hoverK + 1) + "  " + juce::String (juce::Decibels::gainToDecibels (m, -96.0f), 1) + " DB  DBL-CLICK = OFF";
    }

private:
    int barAt (juce::Point<float> p) const { return juce::jlimit (0, count - 1, (int) ((p.x - (float) bounds.getX()) / (float) (bounds.getWidth() / count))); }
    void set (juce::Point<float> p)
    {
        const int k = barAt (p);
        const float v = juce::jlimit (0.0f, 1.0f, ((float) bounds.getBottom() - 1.0f - p.y) / (float) (bounds.getHeight() - 2));
        if (onSet) onSet (k + 1, v * v);
    }
    int hoverK = -1;
    bool dragging = false;
    float glow = 0.0f;
};

/** The whole table as a strip (frames left to right, brightness = waveform); click / drag = position. */
class TableStrip : public px::Widget
{
public:
    std::function<float (int frame, float phase)> sample;  // nullptr-safe
    std::function<int()> frames;
    std::function<float()> position;                       // 0..1
    std::function<void (float)> onPosition;

    void update (float dt) override { glow += ((hovered ? 1.0f : 0.0f) - glow) * px::ease (dt, 10.0f); }

    void paint (px::Canvas& c) override
    {
        using namespace px;
        const int x = bounds.getX(), y = bounds.getY(), w = bounds.getWidth(), h = bounds.getHeight();
        const int nf = frames ? std::max (1, frames()) : 1;
        for (int i = 0; i < w; ++i)
        {
            const int f = std::min (nf - 1, i * nf / w);
            for (int j = 0; j < h; ++j)
            {
                const float v = sample ? sample (f, (float) j / (float) h) : 0.0f;
                c.set (x + i, y + j, mix (lichpal::deep, v >= 0.0f ? lichpal::frost : lichpal::dim, std::min (1.0f, std::abs (v))));
            }
        }
        const float p = position ? position() : 0.0f;
        const int px_ = x + (int) std::lround (p * (float) (w - 1));
        c.vline (px_, y - 1, y + h, lichpal::hot);
        if (hovered) c.rect (x - 1, y - 1, w + 2, h + 2, mix (pal::iron, lichpal::frost, 0.4f * glow));
    }

    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override { setFrom (p); }
    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys&) override { setFrom (p); }
    juce::MouseCursor getCursor() const override { return juce::MouseCursor::LeftRightResizeCursor; }
    juce::String getReadout() const override { return "WAVETABLE: CLICK / DRAG = POSITION"; }

private:
    void setFrom (juce::Point<float> p)
    {
        if (onPosition) onPosition (juce::jlimit (0.0f, 1.0f, (p.x - (float) bounds.getX()) / (float) (bounds.getWidth() - 1)));
    }
    float glow = 0.0f;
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
        c.fillRect (bounds.getX(), y - 1, bounds.getWidth(), keyH + 2, 0x08080f);
        for (int k = lo; k <= hi; ++k)
        {
            if (black (k)) continue;
            const int x = keyX (k);
            const float d = down[(size_t) k];
            const RGB base = hovered && hoverKey == k ? (RGB) 0xb3b0c4 : (RGB) 0x8a879c;
            const RGB col = mix (base, lichpal::frost, d * 0.85f);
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
            const RGB col = mix (hovered && hoverKey == k ? (RGB) 0x2a2840 : (RGB) 0x12111c, lichpal::frost, d * 0.9f);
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
