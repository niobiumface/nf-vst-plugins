#include "KnobStrip.h"

namespace du
{
void KnobStrip::bind (juce::RangedAudioParameter& parameter, int hitRadius)
{
    param = &parameter;
    radius = hitRadius;
    setInterceptsMouseClicks (true, false);
}

bool KnobStrip::inside (juce::Point<float> p) const noexcept
{
    const float cx = (float) getWidth() * 0.5f;
    const float cy = (float) getHeight() * 0.5f;
    const float r = (float) radius * ((float) getWidth() / (float) (radius * 2));
    const float dx = p.x - cx;
    const float dy = p.y - cy;
    return (dx * dx + dy * dy) <= r * r;
}

void KnobStrip::mouseDown (const juce::MouseEvent& e)
{
    if (param == nullptr || e.mods.isPopupMenu() || ! inside (e.position))
        return;
    gesture = true;
    param->beginChangeGesture();
    startNorm = param->getValue();
    if (onDrag) onDrag (true);
    if (onEdit) onEdit();
}

void KnobStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (param == nullptr || e.mods.isPopupMenu())
        return;
    const float sens = e.mods.isShiftDown() ? 520.0f : 140.0f;
    const float norm = juce::jlimit (0.0f, 1.0f, startNorm - (float) e.getDistanceFromDragStartY() / sens);
    param->setValueNotifyingHost (norm);
    if (onEdit) onEdit();
}

void KnobStrip::mouseUp (const juce::MouseEvent& e)
{
    juce::ignoreUnused (e);
    if (param != nullptr && gesture)
        param->endChangeGesture();
    gesture = false;
    if (onDrag) onDrag (false);
}

void KnobStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (param == nullptr || e.mods.isPopupMenu())
        return;
    param->beginChangeGesture();
    param->setValueNotifyingHost (param->getDefaultValue());
    param->endChangeGesture();
    if (onEdit) onEdit();
}
} // namespace du
