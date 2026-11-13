#pragma once
#include <pixelui/Widget.h>
#include <pixelui/Palette.h>

/** Rot's accent: grave-mould green (CRT phosphor gone bad). Everything else comes from the shared palette. */
namespace rotpal
{
inline constexpr px::RGB mould = 0x9fd02e; // accent
inline constexpr px::RGB hot   = 0xe4ffa0; // highlight
inline constexpr px::RGB dim   = 0x27360c; // unlit / dim accent
inline constexpr px::RGB deep  = 0x0d1206; // accent-tinted black
}

/** Invisible handle over the skull: drag left/right = rate, up/down = bits (down crushes, the skull crumbles).
    Wheel = bits, double-click = defaults. The editor draws the skull. */
class SkullHandle : public px::Widget
{
public:
    SkullHandle (juce::RangedAudioParameter& rateParam, juce::RangedAudioParameter& bitsParam)
        : rate (rateParam), bits (bitsParam),
          rateAtt (rateParam, [this] (float v) { rateNorm = rate.convertTo0to1 (v); }),
          bitsAtt (bitsParam, [this] (float v) { bitsNorm = bits.convertTo0to1 (v); })
    {
        rateAtt.sendInitialUpdate();
        bitsAtt.sendInitialUpdate();
    }

    std::function<void()> onPoke;

    void update (float dt) override { glow += ((hovered || dragging ? 1.0f : 0.0f) - glow) * px::ease (dt, 10.0f); }
    void paint (px::Canvas&) override {}

    void mouseDown (juce::Point<float> p, const juce::ModifierKeys&) override
    {
        dragging = true; start = p; startRate = rateNorm; startBits = bitsNorm;
        rateAtt.beginGesture(); bitsAtt.beginGesture();
        if (onPoke) onPoke();
    }

    void mouseDrag (juce::Point<float> p, const juce::ModifierKeys& m) override
    {
        const float sens = m.isShiftDown() ? 0.0012f : 0.0065f;
        rateAtt.setValueAsPartOfGesture (rate.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startRate + (p.x - start.x) * sens)));
        bitsAtt.setValueAsPartOfGesture (bits.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startBits + (start.y - p.y) * sens)));
    }

    void mouseUp (juce::Point<float>) override { dragging = false; rateAtt.endGesture(); bitsAtt.endGesture(); }

    void mouseDoubleClick (juce::Point<float>) override
    {
        rateAtt.setValueAsCompleteGesture (rate.convertFrom0to1 (rate.getDefaultValue()));
        bitsAtt.setValueAsCompleteGesture (bits.convertFrom0to1 (bits.getDefaultValue()));
    }

    void mouseWheel (float dy, const juce::ModifierKeys& m) override
    {
        const float n = juce::jlimit (0.0f, 1.0f, bitsNorm + dy * (m.isShiftDown() ? 0.01f : 0.05f));
        bitsAtt.setValueAsCompleteGesture (bits.convertFrom0to1 (n));
    }

    juce::MouseCursor getCursor() const override { return juce::MouseCursor::UpDownLeftRightResizeCursor; }
    juce::String getReadout() const override
    {
        return "BITS " + bits.getCurrentValueAsText() + "  RATE " + rate.getCurrentValueAsText();
    }

    bool isDragging() const noexcept { return dragging; }
    float getGlow() const noexcept { return glow; }

private:
    juce::RangedAudioParameter& rate;
    juce::RangedAudioParameter& bits;
    juce::ParameterAttachment rateAtt, bitsAtt;
    float rateNorm = 0.0f, bitsNorm = 0.0f, glow = 0.0f, startRate = 0.0f, startBits = 0.0f;
    juce::Point<float> start;
    bool dragging = false;
};
