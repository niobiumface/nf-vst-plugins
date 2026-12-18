#include "KnobStrip.h"

namespace boilin
{

KnobStrip::KnobStrip (const juce::String& title)
{
    setSliderStyle (juce::Slider::RotaryVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setScrollWheelEnabled (false);
    setPopupDisplayEnabled (false, false, nullptr);
    setTitle (title);
    setName (title);
    setDescription (title);
    setWantsKeyboardFocus (true);
    setMouseDragSensitivity (normalSensitivity);
    setOpaque (false);
}

bool KnobStrip::hitTest (int x, int y)
{
    const float cx = (float) getWidth() * 0.5f;
    const float cy = (float) getHeight() * 0.5f;
    const float dx = (float) x - cx;
    const float dy = (float) y - cy;
    return dx * dx + dy * dy <= cx * cx;
}

void KnobStrip::mouseDown (const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
    {
        if (onTextEntry != nullptr)
            onTextEntry (*this);
        return;
    }

    const bool fine = event.mods.isShiftDown() || event.mods.isCtrlDown() || event.mods.isCommandDown();
    setMouseDragSensitivity (fine ? normalSensitivity * 10 : normalSensitivity);
    juce::Slider::mouseDown (event);
}

void KnobStrip::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (wheel.deltaY == 0.0f)
        return;

    const auto range = getRange();
    const float span = (float) (range.getEnd() - range.getStart());
    const float direction = wheel.deltaY > 0.0f ? 1.0f : -1.0f;
    setValue (getValue() + direction * span * 0.01, juce::sendNotificationSync);
}

} // namespace boilin
