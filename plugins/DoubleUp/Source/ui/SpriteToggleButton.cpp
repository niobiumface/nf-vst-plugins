#include "SpriteToggleButton.h"

namespace du
{
void SpriteToggleButton::bind (juce::RangedAudioParameter& parameter)
{
    param = &parameter;
}

void SpriteToggleButton::mouseDown (const juce::MouseEvent& e)
{
    if (param == nullptr || e.mods.isPopupMenu())
        return;
    const float next = param->getValue() >= 0.5f ? 0.0f : 1.0f;
    param->beginChangeGesture();
    param->setValueNotifyingHost (next);
    param->endChangeGesture();
    if (onEdit) onEdit();
}
} // namespace du
