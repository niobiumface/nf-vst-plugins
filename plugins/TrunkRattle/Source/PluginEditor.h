#pragma once

#include "PluginProcessor.h"
#include "ui/KnobStrip.h"
#include "ui/PixelFont.h"
#include "ui/SpriteBank.h"
#include "ui/SubSwitchButton.h"
#include "ui/TrunkLookAndFeel.h"
#include "ui/TrunkSceneComponent.h"

#include <juce_audio_processors/juce_audio_processors.h>

class TrunkRattleAudioProcessorEditor : public juce::AudioProcessorEditor,
                                        private juce::Timer
{
public:
    explicit TrunkRattleAudioProcessorEditor (TrunkRattleAudioProcessor&);
    ~TrunkRattleAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

    void advanceAnimation();
    void ensureAnimating();
    void pressNative (int x, int y, bool popup);
    bool isAnimating() const noexcept { return isTimerRunning(); }
    juce::String getPlaqueText() const { return plaque; }

private:
    void timerCallback() override;
    void layoutChildren();
    void compose (juce::Image& native) const;
    void showContextMenu();
    void showPresetMenu();
    void applyScale (int newScale);
    void onControlMoved (const char* id);
    void triggerPreviewNote (int midiNote);
    juce::String formatPlaque() const;
    float rawValue (const char* id) const;

    TrunkRattleAudioProcessor& proc;
    TrunkLookAndFeel lookAndFeel;
    SpriteBank bank;
    TrunkSceneComponent scene;
    KnobStrip punchKnob;
    KnobStrip decayKnob;
    KnobStrip driveKnob;
    KnobStrip warmthKnob;
    KnobStrip toneKnob;
    KnobStrip glideKnob;
    KnobStrip compressKnob;
    KnobStrip outKnob;
    SubSwitchButton subButton;

    int scale = 3;
    int level = 0;
    int animFrame = 0;
    int sequencePos = 0;
    int previewHold = 0;
    int noteLatch = 0;
    float previewIntensity = 0.0f;
    juce::String previewId;
    juce::String plaque { "CLICK TRUNK = C1" };
    juce::ValueTree stateA;
    juce::ValueTree stateB;
    bool activeIsA = true;
};
