#include "DoubleUpLookAndFeel.h"

namespace du
{
DoubleUpLookAndFeel::DoubleUpLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xFF111216));
    setColour (juce::PopupMenu::textColourId, juce::Colour (0xFFE4DFD3));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xFF4E3814));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colour (0xFFE6B450));
}
} // namespace du
