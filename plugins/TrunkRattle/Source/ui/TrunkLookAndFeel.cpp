#include "TrunkLookAndFeel.h"

TrunkLookAndFeel::TrunkLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xFF120E1C));
    setColour (juce::PopupMenu::textColourId, juce::Colour (0xFFF5C84C));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xFF3B2863));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colour (0xFF3CE2F2));
    setColour (juce::PopupMenu::headerTextColourId, juce::Colour (0xFFD442B5));
}
