#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace boilin
{

class BypassSwitch : public juce::Button
{
public:
    BypassSwitch();

    std::function<void()> onRightClick;
    void paintButton (juce::Graphics&, bool, bool) override {}

private:
    void mouseDown (const juce::MouseEvent& event) override;
};

} // namespace boilin
