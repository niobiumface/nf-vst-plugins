#pragma once

#include "../JucePreamble.h"

#include <functional>

namespace du
{
class BoothSceneComponent : public juce::Component
{
public:
    std::function<void()> onTrigger;
    std::function<void()> onPopup;
    void mouseDown (const juce::MouseEvent&) override;
};
} // namespace du
