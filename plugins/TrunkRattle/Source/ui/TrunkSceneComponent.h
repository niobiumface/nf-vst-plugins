#pragma once

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

class TrunkSceneComponent : public juce::Component
{
public:
    TrunkSceneComponent() { setInterceptsMouseClicks (true, false); }

    void mouseDown (const juce::MouseEvent& event) override
    {
        if (event.mods.isPopupMenu())
        {
            if (onPopup)
                onPopup();
            return;
        }

        if (onClick)
            onClick();
    }

    std::function<void()> onClick;
    std::function<void()> onPopup;
};
