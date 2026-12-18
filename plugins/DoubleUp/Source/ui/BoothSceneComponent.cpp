#include "BoothSceneComponent.h"

namespace du
{
void BoothSceneComponent::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        if (onPopup) onPopup();
        return;
    }
    if (onTrigger) onTrigger();
}
} // namespace du
