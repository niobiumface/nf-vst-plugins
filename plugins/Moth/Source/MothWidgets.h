#pragma once
#include <pixelui/Widget.h>
#include <pixelui/Palette.h>
#include <pixelui/PixelFont.h>

/** Moth's accent: pale lantern cyan (cold light through old glass). Everything else comes from the shared palette. */
namespace mothpal
{
inline constexpr px::RGB glow = 0x9fe3dc; // accent
inline constexpr px::RGB hot  = 0xe6fffb; // highlight, flame core
inline constexpr px::RGB dim  = 0x1c3a38; // unlit / dim accent
inline constexpr px::RGB deep = 0x081414; // accent-tinted black
}

/** Moth sprites (7 x 5, '#' wing, 'b' body), three wing positions. */
namespace mothsprite
{
inline const char* const frames[3][5] = {
    { "#.....#", "##.b.##", ".##b##.", "...b...", "......." },
    { ".......", "###b###", ".##b##.", "...b...", "......." },
    { ".......", "...b...", ".##b##.", "##.b.##", "#.....#" },
};
}

/** Invisible handle over the lantern: drag left/right = rate, up/down = depth. Wheel = depth, double-click = defaults.
    Accumulates the mouse movement so the editor can make the lantern swing. */
class LanternHandle : public px::Widget
{
public:
    LanternHandle (juce::RangedAudioParameter& rateParam, juce::RangedAudioParameter& depthParam)
        : rate (rateParam), depth (depthParam),
          rateAtt (rateParam, [this] (float v) { rateNorm = rate.convertTo0to1 (v); }),
          depthAtt (depthParam, [this] (float v) { depthNorm = depth.convertTo0to1 (v); })
    {
        rateAtt.sendInitialUpdate();
        depthAtt.sendInitialUpdate();
    }

    void update (float dt) override { glow += ((hovered || dragging ? 1.0f : 0.0f) - glow) * px::ease (dt, 10.0f); }
    void paint (px::Canvas&) override {}

    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override
    {
        dragging = true; start = last = p; startRate = rateNorm; startDepth = depthNorm;
        rateAtt.beginGesture(); depthAtt.beginGesture();
    }

    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys& m) override
    {
        const float sens = m.isShiftDown() ? 0.0012f : 0.0065f;
        rateAtt.setValueAsPartOfGesture (rate.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startRate + (p.x - start.x) * sens)));
        depthAtt.setValueAsPartOfGesture (depth.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startDepth + (start.y - p.y) * sens)));
        push += p.x - last.x;
        last = p;
    }

    void mouseUp (juce::Point<float>) override { dragging = false; rateAtt.endGesture(); depthAtt.endGesture(); }

    void mouseDoubleClick (juce::Point<float>) override
    {
        rateAtt.setValueAsCompleteGesture (rate.convertFrom0to1 (rate.getDefaultValue()));
        depthAtt.setValueAsCompleteGesture (depth.convertFrom0to1 (depth.getDefaultValue()));
    }

    void mouseWheel (float dy, const juce::ModifierKeys& m) override
    {
        const float n = juce::jlimit (0.0f, 1.0f, depthNorm + dy * (m.isShiftDown() ? 0.01f : 0.05f));
        depthAtt.setValueAsCompleteGesture (depth.convertFrom0to1 (n));
    }

    juce::MouseCursor getCursor() const override { return juce::MouseCursor::UpDownLeftRightResizeCursor; }
    juce::String getReadout() const override
    {
        return "RATE " + rate.getCurrentValueAsText() + " HZ  DEPTH " + depth.getCurrentValueAsText() + "%";
    }

    bool isDragging() const noexcept { return dragging; }
    float getGlow() const noexcept { return glow; }
    /** Horizontal mouse movement since the last call (logical px). */
    float takePush() noexcept { const float p = push; push = 0.0f; return p; }

private:
    juce::RangedAudioParameter& rate;
    juce::RangedAudioParameter& depth;
    juce::ParameterAttachment rateAtt, depthAtt;
    float rateNorm = 0.0f, depthNorm = 0.0f, glow = 0.0f, startRate = 0.0f, startDepth = 0.0f, push = 0.0f;
    juce::Point<float> start, last;
    bool dragging = false;
};

/** "MOTHS" + six moth icons: the lit ones are the active voices. Click a moth to set the voice count, wheel steps. */
class VoiceRow : public px::Widget
{
public:
    static constexpr int labelW = 24, cell = 11;

    explicit VoiceRow (juce::RangedAudioParameter& p)
        : param (p), att (p, [this] (float v) { count = juce::jlimit (1, 6, juce::roundToInt (v)); })
    {
        att.sendInitialUpdate();
        for (int i = 0; i < 6; ++i) lit[(size_t) i] = i < count ? 1.0f : 0.0f;
    }

    void update (float dt) override
    {
        t += dt;
        for (int i = 0; i < 6; ++i) lit[(size_t) i] += ((i < count ? 1.0f : 0.0f) - lit[(size_t) i]) * px::ease (dt, 12.0f);
    }

    void paint (px::Canvas& c) override
    {
        using namespace px;
        const int x0 = bounds.getX(), y0 = bounds.getY();
        font::drawText (c, x0, y0 + 1, "MOTHS", hovered && hoverIdx < 0 ? pal::bone : pal::smoke);
        for (int i = 0; i < 6; ++i)
        {
            const float l = lit[(size_t) i];
            const bool hov = hovered && hoverIdx >= 0 && i <= hoverIdx;
            // lit moths flap (slowly, out of step), dead ones hang still with closed wings
            const int frame = l > 0.5f ? (int) std::floor (t * 5.0f + (float) i * 0.7f) % 3 : 2;
            const auto* rows = mothsprite::frames[frame == 2 ? 2 : frame];
            for (int j = 0; j < 5; ++j)
                for (int k = 0; rows[j][k] != 0; ++k)
                {
                    const char ch = rows[j][k];
                    if (ch == '.') continue;
                    RGB col = ch == 'b' ? mix (pal::ash, mothpal::hot, l) : mix (0x1a191f, mothpal::glow, l * 0.85f);
                    if (hov && l < 0.5f) col = mix (col, pal::smoke, 0.6f);
                    c.set (x0 + labelW + i * cell + k, y0 + j, col);
                }
        }
        font::drawRight (c, bounds.getRight(), y0 + 1, std::to_string (count), pal::bone);
    }

    void mouseMove (juce::Point<float> p) override { hoverIdx = indexAt (p); }

    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override
    {
        const int i = indexAt (p);
        att.setValueAsCompleteGesture ((float) (i >= 0 ? i + 1 : count % 6 + 1));
    }

    void mouseWheel (float dy, const juce::ModifierKeys&) override
    {
        att.setValueAsCompleteGesture ((float) juce::jlimit (1, 6, count + (dy > 0.0f ? 1 : -1)));
    }

    juce::MouseCursor getCursor() const override { return juce::MouseCursor::PointingHandCursor; }
    juce::String getReadout() const override { return "VOICES " + juce::String (count); }

private:
    int indexAt (juce::Point<float> p) const
    {
        const int rel = (int) std::floor (p.x) - bounds.getX() - labelW;
        if (rel < -2) return -1;
        return juce::jlimit (0, 5, (rel + 2) / cell);
    }

    juce::RangedAudioParameter& param;
    juce::ParameterAttachment att;
    int count = 3, hoverIdx = -1;
    float t = 0.0f;
    std::array<float, 6> lit {};
};
