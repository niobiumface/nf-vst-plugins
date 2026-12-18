#pragma once

#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

class KnobStrip : public juce::Component
{
public:
    KnobStrip (juce::RangedAudioParameter& parameterIn, int nativeSizeIn, float hitRadiusIn);

    void setScale (int newScale);
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;
    void mouseUp (const juce::MouseEvent& event) override;
    void mouseDoubleClick (const juce::MouseEvent& event) override;
    bool hitTest (int x, int y) override;

    std::function<void()> onChanged;
    juce::RangedAudioParameter& parameter;

private:
    int nativeSize = 24;
    float hitRadius = 13.0f;
    int scale = 3;
    float startValue = 0.0f;
    int startY = 0;
    bool gesturing = false;
};
