#include "BoilinLookAndFeel.h"

namespace boilin
{

BoilinLookAndFeel::BoilinLookAndFeel()
{
    setColour (juce::Slider::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::rotarySliderFillColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
}

} // namespace boilin
