#pragma once

#include "PluginProcessor.h"
#include "ui/BoilinLookAndFeel.h"
#include "ui/BypassSwitch.h"
#include "ui/KnobStrip.h"
#include "ui/PaletteSwap.h"
#include "ui/SceneComponent.h"
#include "ui/SpriteBank.h"

#include <juce_audio_processors/juce_audio_processors.h>

class BoilinAudioProcessorEditor : public juce::AudioProcessorEditor,
                                   private juce::Timer,
                                   private juce::AudioProcessorValueTreeState::Listener,
                                   private juce::AsyncUpdater
{
public:
    explicit BoilinAudioProcessorEditor (BoilinAudioProcessor&);
    ~BoilinAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void visibilityChanged() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isAnimationTimerRunning() const noexcept { return isTimerRunning(); }
    void tickAnimationForTest();
    int getAnimationFrameIndex() const noexcept { return scene.getFrame(); }

private:
    void timerCallback() override;
    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override;

    void updateAnimationTimer();
    void ensureCache();
    void showPresetMenu();
    void showContextMenu();
    void editKnobValue (boilin::KnobStrip& knob);
    void setPlain (const juce::String& id, float value);
    int currentScale() const noexcept;

    BoilinAudioProcessor& audioProcessor;
    boilin::BoilinLookAndFeel lookAndFeel;
    boilin::SpriteBank sprites;
    boilin::PaletteSwap palettes;
    boilin::SceneComponent scene;

    boilin::KnobStrip heatKnob { "HEAT" };
    boilin::KnobStrip colorKnob { "COLOR" };
    boilin::KnobStrip inKnob { "Input" };
    boilin::KnobStrip outKnob { "Output" };
    boilin::BypassSwitch bypassButton;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> heatAtt, colorAtt, inAtt, outAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Image native;
    juce::Image cache;
    int cacheScale = 0;
    int cacheLevel = -1;
    int cacheFrame = -1;
    int cacheColor = -1;
    int cacheBypass = -1;
    int cacheHeatShown = -1;
    int cacheColorShown = -1;
    bool cacheSmooth = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BoilinAudioProcessorEditor)
};
