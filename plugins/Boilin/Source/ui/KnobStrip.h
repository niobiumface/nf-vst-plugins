#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

namespace boilin
{

class KnobStrip : public juce::Slider
{
public:
    explicit KnobStrip (const juce::String& title);

    std::function<void (KnobStrip&)> onTextEntry;

    bool hitTest (int x, int y) override;
    void paint (juce::Graphics&) override {}

private:
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

    int normalSensitivity = 200;
};

} // namespace boilin
