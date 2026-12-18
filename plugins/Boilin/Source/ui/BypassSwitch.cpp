#include "BypassSwitch.h"

namespace boilin
{

BypassSwitch::BypassSwitch()
    : juce::Button ("Bypass")
{
    setClickingTogglesState (true);
    setTitle ("Bypass");
    setName ("Bypass");
    setDescription ("Bypass");
    setWantsKeyboardFocus (true);
    setOpaque (false);
}

void BypassSwitch::mouseDown (const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
    {
        if (onRightClick != nullptr)
            onRightClick();
        return;
    }

    juce::Button::mouseDown (event);
}

} // namespace boilin
