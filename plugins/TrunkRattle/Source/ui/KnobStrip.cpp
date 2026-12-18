#include "KnobStrip.h"

KnobStrip::KnobStrip (juce::RangedAudioParameter& parameterIn, int nativeSizeIn, float hitRadiusIn)
    : parameter (parameterIn), nativeSize (nativeSizeIn), hitRadius (hitRadiusIn)
{
    setInterceptsMouseClicks (true, false);
}

void KnobStrip::setScale (int newScale)
{
    scale = juce::jmax (1, newScale);
}

void KnobStrip::mouseDown (const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
        return;

    startValue = parameter.getValue();
    startY = event.y;
    parameter.beginChangeGesture();
    gesturing = true;
}

void KnobStrip::mouseDrag (const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
        return;

    const float speed = event.mods.isShiftDown() ? 0.35f : 1.0f;
    const float delta = (float) (startY - event.y) / (140.0f * (float) scale) * speed;
    parameter.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, startValue + delta));
    if (onChanged)
        onChanged();
}

void KnobStrip::mouseUp (const juce::MouseEvent& event)
{
    juce::ignoreUnused (event);
    if (! gesturing)
        return;
    parameter.endChangeGesture();
    gesturing = false;
}

void KnobStrip::mouseDoubleClick (const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
        return;

    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost (parameter.getDefaultValue());
    parameter.endChangeGesture();
    if (onChanged)
        onChanged();
}

bool KnobStrip::hitTest (int x, int y)
{
    const float cx = getWidth() * 0.5f;
    const float cy = getHeight() * 0.5f;
    const float r = hitRadius * (float) scale;
    const float dx = (float) x - cx;
    const float dy = (float) y - cy;
    return dx * dx + dy * dy <= r * r;
}
