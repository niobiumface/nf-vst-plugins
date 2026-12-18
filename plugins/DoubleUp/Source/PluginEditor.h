#pragma once

#include "PluginProcessor.h"
#include "ui/BoothSceneComponent.h"
#include "ui/DoubleUpLookAndFeel.h"
#include "ui/KnobStrip.h"
#include "ui/SpriteBank.h"
#include "ui/SpriteToggleButton.h"

class DoubleUpAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     private juce::Timer
{
public:
    explicit DoubleUpAudioProcessorEditor (DoubleUpAudioProcessor&);
    ~DoubleUpAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

    int displayedLevel() const;
    int displayedFrame() const;
    float displayedPercent() const;

private:
    void timerCallback() override;
    void layoutChildren();
    void place (juce::Component&, int x, int y, int w, int h);
    int scaleOf() const;
    bool wantsFast() const;
    void armPreview (const char* controlId);
    void showPresetMenu();
    void showContextMenu();
    void compose (juce::Image::BitmapData& bmp) const;
    juce::String plateText() const;
    int knobFrame (const char* id, int frames) const;

    DoubleUpAudioProcessor& processor;
    du::DoubleUpLookAndFeel laf;
    du::SpriteBank bank;
    juce::Image native;
    juce::Image scaled;

    du::KnobStrip kIn, kOut, kDouble, kTight, kWidth, kVoices, kTone, kAir, kOct, kMix;
    du::SpriteToggleButton modeButton, bypassButton;
    du::BoothSceneComponent booth;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Array<juce::File> userFiles;

    const char* activeControl = nullptr;
    int previewHold = 0;
    int testLatch = 0;
    int animStep = 0;
    bool fast = false;
    bool dragging = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DoubleUpAudioProcessorEditor)
};
