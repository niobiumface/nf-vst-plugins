#pragma once
#include <studioui/StudioEditor.h>
#include <studioui/Panel.h>
#include <studioui/VuMeter.h>
#include <studioui/Ink.h>
#include "PluginProcessor.h"

/** KERF K-808: a 1U soft-clipper faceplate (ochre powder coat, black silkscreen). Same parts and light rig as the
    VMC-1: bakelite pointer knobs, a detented CIRCUIT switch, bat toggles, a DELTA push button with an amber jewel lamp,
    a small backlit needle meter (dB cut or output level) and an LED chain that flashes with every clip. */
class KerfEditor : public sui::StudioEditor
{
public:
    explicit KerfEditor (KerfProcessor&);
    ~KerfEditor() override;

    static constexpr int W = 1280, H = 118;
    studio::Splash& getSplash() noexcept { return splash; }
    /** Snapshot hook: settle needle / lamps. */
    void settleForTest (float seconds);

private:
    /** A click area without a sprite (the meter window toggles its source). */
    class ClickArea : public sui::Control
    {
    public:
        explicit ClickArea (juce::Rectangle<float> r) { hitArea = r; }
        std::function<void()> onClick;
        std::function<juce::String()> format;
        void paint (juce::Graphics&, float) override {}
        void mouseUp() override { if (onClick) onClick(); }
        juce::String readout() const override { return format ? format() : juce::String(); }
        juce::MouseCursor cursor() const override { return juce::MouseCursor::PointingHandCursor; }
    };

    void renderStatic (juce::Image& bg, float rs) override;
    void renderScaleChanged (float rs) override;
    void paintLive (juce::Graphics&, float zoom) override;
    void tick (float dt) override;

    void paintSilkscreen (juce::Graphics&);
    void printScale (juce::Image& face, float rs) const;
    void showPresetMenu();
    void savePresetDialog();
    void toggleParam (const char* id);
    juce::Rectangle<float> needleBounds (float defl) const;

    KerfProcessor& proc;
    studio::Splash splash;
    std::unique_ptr<juce::FileChooser> chooser;

    sui::RotaryKnob kDrive, kCircuit, kKnee, kFreq, kLow, kCeiling, kOutput, kMix;
    sui::ToggleSwitch tSplit, tAuto, tPower;
    sui::PushButton bDelta, bPrev, bNext;
    sui::VfdDisplay vfd;
    ClickArea meterClick;
    juce::String programText;
    float programClock = 1.0f;

    sui::VuGeometry vu;
    sui::MeterBezel bezel;
    sui::Sprite bezelSprite, pilotOn, deltaOn;
    std::array<sui::Sprite, 8> ledOn;
    juce::Image faceLit, faceUnlit, glass;
    sui::NeedlePhysics needle;
    float shownDefl = 0.0f;
    float pilot = 0.0f, backlight = 0.0f, deltaLamp = 0.0f;
    float shownPilot = -1.0f, shownBacklight = -1.0f, shownDelta = -1.0f;
    std::array<float, 8> led {}, ledHold {}, shownLed {};
    float cutHeld = 0.0f, outDb = -100.0f, idle = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KerfEditor)
};
