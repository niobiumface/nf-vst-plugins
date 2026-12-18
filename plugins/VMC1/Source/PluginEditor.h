#pragma once
#include <studioui/StudioEditor.h>
#include <studioui/Panel.h>
#include <studioui/VuMeter.h>
#include <studioui/Ink.h>
#include "PluginProcessor.h"

/** VMC-1: a 3U variable-mu compressor faceplate. Photoreal: every knob, screw, toggle, the jewel lamp and the meter
    bezel are ray-marched SDF parts in one light rig; the panel is powder coat with silkscreen. The large VU shows
    input, gain reduction or output with real VU ballistics; the backlight and the pilot lamp warm up like
    incandescent bulbs when POWER is switched on. */
class VMC1Editor : public sui::StudioEditor
{
public:
    explicit VMC1Editor (VMC1Processor&);
    ~VMC1Editor() override;

    static constexpr int W = 1280, H = 354;
    studio::Splash& getSplash() noexcept { return splash; }
    /** Snapshot hook: jump the needle / lamps to their settled state. */
    void settleForTest (float seconds);

private:
    void renderStatic (juce::Image& bg, float rs) override;
    void renderScaleChanged (float rs) override;
    void paintLive (juce::Graphics&, float zoom) override;
    void tick (float dt) override;

    void paintSilkscreen (juce::Graphics&);
    void showPresetMenu();
    void savePresetDialog();
    juce::Rectangle<float> needleBounds (float defl) const;

    VMC1Processor& proc;
    studio::Splash splash;
    std::unique_ptr<juce::FileChooser> chooser;

    sui::RotaryKnob kInput, kAttack, kRecovery, kOutput, kMeter, kSidechain, kStereo, kMix;
    sui::ToggleSwitch tImpedance, tPower;
    sui::TrimPot trimBal;
    sui::VfdDisplay vfd;
    sui::PushButton bPrev, bNext, bAB;
    juce::String programText;
    float programClock = 1.0f;

    sui::VuGeometry vu;
    sui::MeterBezel bezel;
    sui::Sprite bezelSprite, lampOn;
    juce::Image faceLit, faceUnlit, glass;
    sui::NeedlePhysics needle;
    float shownDefl = 0.0f;
    float lamp = 0.0f, backlight = 0.0f;   // incandescent warm-up 0..1
    float shownLamp = -1.0f, shownBacklight = -1.0f;
    float inAvg = 0.0f, outAvg = 0.0f, grAvg = 0.0f, idle = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VMC1Editor)
};
