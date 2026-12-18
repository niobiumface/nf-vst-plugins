#pragma once

#include "../JucePreamble.h"

#include <functional>

namespace du
{
class KnobStrip : public juce::Component
{
public:
    void bind (juce::RangedAudioParameter& parameter, int hitRadius);
    std::function<void()> onEdit;
    std::function<void(bool)> onDrag;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    bool inside (juce::Point<float> p) const noexcept;
    juce::RangedAudioParameter* param = nullptr;
    int radius = 13;
    float startNorm = 0.0f;
    bool gesture = false;
};
} // namespace du
