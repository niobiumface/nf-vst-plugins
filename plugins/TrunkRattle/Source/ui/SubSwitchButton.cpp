#include "SubSwitchButton.h"

SubSwitchButton::SubSwitchButton (juce::RangedAudioParameter& parameterIn)
    : parameter (parameterIn)
{
    setInterceptsMouseClicks (true, false);
}

void SubSwitchButton::mouseDown (const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
        return;

    const float next = parameter.getValue() >= 0.5f ? 0.0f : 1.0f;
    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost (next);
    parameter.endChangeGesture();
    if (onChanged)
        onChanged();
}
