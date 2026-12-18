#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace boilin
{

class SceneComponent : public juce::Component
{
public:
    SceneComponent();

    void setLevel (int newLevel, bool framesAreDifferent);
    int getLevel() const noexcept { return level; }
    int getFrame() const noexcept { return frame; }
    void resetFrame() noexcept { frame = 0; }
    void advance() noexcept { frame = (frame + 1) % 3; }
    bool shouldAnimate() const noexcept { return framesAreDifferent; }

    void paint (juce::Graphics&) override {}

private:
    int level = 0;
    int frame = 0;
    bool framesAreDifferent = false;
};

} // namespace boilin
