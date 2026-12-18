#pragma once

#include "../JucePreamble.h"

#include <functional>

namespace du
{
class SpriteToggleButton : public juce::Component
{
public:
    void bind (juce::RangedAudioParameter& parameter);
    std::function<void()> onEdit;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::RangedAudioParameter* param = nullptr;
};
} // namespace du
