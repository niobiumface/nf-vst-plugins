#pragma once

#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

class SubSwitchButton : public juce::Component
{
public:
    explicit SubSwitchButton (juce::RangedAudioParameter& parameterIn);

    void mouseDown (const juce::MouseEvent& event) override;
    std::function<void()> onChanged;
    juce::RangedAudioParameter& parameter;
};
