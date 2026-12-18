#pragma once

#include "PluginProcessor.h"
#include <JuceHeader.h>

// --- Custom LookAndFeel for LofiMaker ---
class LofiLookAndFeel : public juce::LookAndFeel_V4 {
public:
  LofiLookAndFeel() {
    // Set some default colors
    setColour(juce::Slider::thumbColourId,
              juce::Colour::fromString("FFD4A373")); // Amber
    setColour(juce::Slider::rotarySliderFillColourId,
              juce::Colour::fromString("FFCCD5AE")); // Soft Green/Cream
    setColour(juce::Slider::rotarySliderOutlineColourId,
              juce::Colour::fromString("FF333333")); // Charcoal
    setColour(juce::Slider::textBoxTextColourId,
              juce::Colour::fromString("FF333333")); // Dark text
    setColour(juce::Label::textColourId,
              juce::Colour::fromString("FF333333")); // Dark text
  }

  void drawRotarySlider(juce::Graphics &g, int x, int y, int width, int height,
                        float sliderPos, const float rotaryStartAngle,
                        const float rotaryEndAngle,
                        juce::Slider &slider) override {
    auto outline = slider.findColour(juce::Slider::rotarySliderOutlineColourId);
    auto fill = slider.findColour(juce::Slider::rotarySliderFillColourId);

    auto bounds =
        juce::Rectangle<int>(x, y, width, height).toFloat().reduced(10);
    auto radius = std::min(bounds.getWidth(), bounds.getHeight()) / 2.0f;
    auto toAngle =
        rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    auto lineW = 4.5f;
    auto arcRadius = radius - lineW * 0.5f;

    // Outer Glow / Shadow
    g.setColour(juce::Colours::black.withAlpha(0.2f));
    g.fillEllipse(bounds.getCentreX() - radius + 2,
                  bounds.getCentreY() - radius + 4, radius * 2, radius * 2);

    // Track Background
    juce::Path backgroundArc;
    backgroundArc.addCentredArc(bounds.getCentreX(), bounds.getCentreY(),
                                arcRadius, arcRadius, 0.0f, rotaryStartAngle,
                                rotaryEndAngle, true);
    g.setColour(outline.withAlpha(0.12f));
    g.strokePath(backgroundArc,
                 juce::PathStrokeType(lineW, juce::PathStrokeType::curved,
                                      juce::PathStrokeType::rounded));

    if (slider.isEnabled()) {
      // Progress Arc with double-layer gradient
      juce::Path valueArc;
      valueArc.addCentredArc(bounds.getCentreX(), bounds.getCentreY(),
                             arcRadius, arcRadius, 0.0f, rotaryStartAngle,
                             toAngle, true);

      juce::ColourGradient cg(fill.darker(0.3f), bounds.getX(), bounds.getY(),
                              fill.brighter(0.4f), bounds.getRight(),
                              bounds.getBottom(), false);
      g.setGradientFill(cg);
      g.strokePath(valueArc,
                   juce::PathStrokeType(lineW, juce::PathStrokeType::curved,
                                        juce::PathStrokeType::rounded));
    }

    // Main Knob Body - Dual Gradient for 3D look
    auto knobRadius = radius - 6.5f;
    juce::ColourGradient knobGrad(outline.brighter(0.05f), 0, bounds.getY(),
                                  outline.darker(0.1f), 0, bounds.getBottom(),
                                  false);
    g.setGradientFill(knobGrad);
    g.fillEllipse(bounds.getCentreX() - knobRadius,
                  bounds.getCentreY() - knobRadius, knobRadius * 2,
                  knobRadius * 2);

    // Inner bevel
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.drawEllipse(bounds.getCentreX() - knobRadius + 1,
                  bounds.getCentreY() - knobRadius + 1, knobRadius * 2 - 2,
                  knobRadius * 2 - 2, 1.5f);

    // Modern Dot Indicator
    g.setColour(juce::Colours::white.withAlpha(0.95f));
    auto dotSize = 3.2f;
    auto dotX = bounds.getCentreX() + (knobRadius - 7.5f) * std::sin(toAngle);
    auto dotY = bounds.getCentreY() - (knobRadius - 7.5f) * std::cos(toAngle);
    g.fillEllipse(dotX - dotSize / 2, dotY - dotSize / 2, dotSize, dotSize);

    // Center point (Screw/Cap detail)
    g.setColour(outline.darker(0.4f));
    g.fillEllipse(bounds.getCentreX() - 2, bounds.getCentreY() - 2, 4, 4);
  }
};

class LofiMakerAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      private juce::Timer {
public:
  LofiMakerAudioProcessorEditor(LofiMakerAudioProcessor &);
  ~LofiMakerAudioProcessorEditor() override;

  void paint(juce::Graphics &) override;
  void resized() override;
  void timerCallback() override;

private:
  LofiMakerAudioProcessor &audioProcessor;
  LofiLookAndFeel lofiLookAndFeel;

  // Sliders & Labels
  struct ParameterControl {
    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>
        attachment;
  };

  ParameterControl driveCtrl, punchCtrl, auraCtrl, widthCtrl;
  ParameterControl lpfCutoffCtrl, lpfResoCtrl, hpfCutoffCtrl, hpfResoCtrl;
  ParameterControl hissCtrl, crackleCtrl, flutterRateCtrl, flutterDepthCtrl;
  ParameterControl bitDepthCtrl, srReduceCtrl;

  // Selection
  juce::ComboBox presetSelector;

  // Visuals
  float lastLevelLeft = 0.0f, lastLevelRight = 0.0f;
  float reelRotation = 0.0f;

  // Waveform visualization data
  juce::AudioBuffer<float> vizBuffer;
  int vizBufferWritePos = 0;

  void setupControl(ParameterControl &ctrl, const juce::String &name,
                    const juce::String &paramId);

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LofiMakerAudioProcessorEditor)
};
