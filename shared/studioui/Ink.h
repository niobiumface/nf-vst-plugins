#pragma once
#include <juce_graphics/juce_graphics.h>

/** Silkscreen / print typography for the Studio Series. Bahnschrift (DIN-like, ships with Windows 10+) is a variable
    font and the renderer only gets its default (Regular) instance, so weight is added geometrically: the glyph outlines
    are filled and stroked with `weight` (in px). That also gives the slightly swollen edge of real screen printing. */
namespace sui
{
inline juce::Font studioFont (float height, float kerning = 0.06f)
{
    juce::Font f (juce::FontOptions ("Bahnschrift", height, juce::Font::plain).withFallbacks ({ "DIN Alternate", "Arial" }));
    f.setExtraKerningFactor (kerning);
    return f;
}

/** Draws text centred in `area` (or justified), emboldened by `weight` px. */
inline void inkText (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> area, const juce::Font& f,
                     juce::Colour c, float weight, juce::Justification just = juce::Justification::centred)
{
    juce::GlyphArrangement ga;
    ga.addFittedText (f, s, area.getX(), area.getY(), area.getWidth(), area.getHeight(), just, 1, 1.0f);
    juce::Path p;
    ga.createPath (p);
    g.setColour (c);
    g.fillPath (p);
    if (weight > 0.0f) g.strokePath (p, juce::PathStrokeType (weight, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

inline void inkTextAt (juce::Graphics& g, const juce::String& s, float cx, float cy, const juce::Font& f, juce::Colour c, float weight)
{
    inkText (g, s, juce::Rectangle<float> (400.0f, f.getHeight() + 6.0f).withCentre ({ cx, cy }), f, c, weight);
}
} // namespace sui
