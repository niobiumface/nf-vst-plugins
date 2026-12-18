#pragma once
#include <studioui/StudioEditor.h>
#include <studioui/Panel.h>
#include <studioui/Ink.h>
#include <dsp/Plate.h>
#include "PluginProcessor.h"

/** LAMINA PL-1: a 3U plate-reverb faceplate (slate powder coat, warm white silkscreen). Same parts and light rig as
    the VMC-1 and KERF. The centre is the SCHAUGLAS: a window into the cabinet where the plate hangs in its frame and
    moves with the modes the DSP is actually ringing (slow motion: every mode keeps its shape, its phase turns at a
    visual rate). Driver and pickups sit on the plate and can be dragged. SAND sprinkles sand on the plate: it drifts
    to the nodal lines while the plate rings (Chladni figures) and stays there when it stops. */
class LaminaEditor : public sui::StudioEditor
{
public:
    explicit LaminaEditor (LaminaProcessor&);
    ~LaminaEditor() override;

    static constexpr int W = 1280, H = 354;
    studio::Splash& getSplash() noexcept { return splash; }
    /** Snapshot hook: run the UI clock without a display. */
    void settleForTest (float seconds);
    void setSandForTest (bool on);

    /** The plate behind the glass (logical px, z = 0 at the plate). */
    struct PlateView
    {
        static constexpr int GW = 97, GH = 61, MM = sdsp::LaminaMeters::visM, NN = sdsp::LaminaMeters::visN;
        juce::Rectangle<float> win;     // inner window (logical)
        juce::Rectangle<float> plate;   // plate rectangle for the current material (logical)
        int material = -1;
        std::array<float, MM * NN> amp {}, phase {}, fvis {}, coef {};
        std::array<float, (size_t) MM * GW> sx {};
        std::array<float, (size_t) NN * GH> sy {}, syd {};
        std::array<float, (size_t) MM * GW> sxd {};
        std::vector<float> gx, gy, sand, rms;
        float agc = 1.0e-6f, level = 0.0f, slopeNorm = 1.0f;
        bool moving = false;

        void setMaterial (int m);
        juce::Point<float> toScreen (float u, float v) const noexcept { return { plate.getX() + u * plate.getWidth(), plate.getY() + v * plate.getHeight() }; }
        juce::Point<float> toPlate (juce::Point<float> p) const noexcept { return { (p.x - plate.getX()) / plate.getWidth(), (p.y - plate.getY()) / plate.getHeight() }; }
        /** Advances the motion from the latest mode envelopes. Returns true when the picture changed. */
        bool step (const float* raw, float dt, bool sandOn);
    };

private:
    /** The inner window: drag the driver or a pickup. */
    class PlateControl : public sui::Control
    {
    public:
        PlateControl (LaminaEditor& e, juce::Rectangle<float> r) : ed (e) { hitArea = r; }
        void paint (juce::Graphics&, float) override {}
        void mouseDown (juce::Point<float>, const juce::ModifierKeys&) override;
        void mouseDrag (juce::Point<float>, const juce::ModifierKeys&) override;
        void mouseUp() override;
        void mouseDoubleClick() override;
        juce::String readout() const override;
        juce::MouseCursor cursor() const override { return juce::MouseCursor::DraggingHandCursor; }
        int grabbed = -1;     // 0 driver, 1 pickup L, 2 pickup R
    private:
        LaminaEditor& ed;
        juce::Point<float> offset;
    };

    /** THROW: momentary push button (parameter on while held). */
    class ThrowButton : public sui::PushButton
    {
    public:
        ThrowButton (juce::RangedAudioParameter& p, float cx, float cy, float u) : PushButton (cx, cy, u), param (p) {}
        void mouseDown (juce::Point<float> pos, const juce::ModifierKeys& m) override
        {
            PushButton::mouseDown (pos, m);
            param.beginChangeGesture();
            param.setValueNotifyingHost (1.0f);
        }
        void mouseUp() override
        {
            PushButton::mouseUp();
            param.setValueNotifyingHost (0.0f);
            param.endChangeGesture();
        }
    private:
        juce::RangedAudioParameter& param;
    };

    void renderStatic (juce::Image& bg, float rs) override;
    void renderScaleChanged (float rs) override;
    void paintLive (juce::Graphics&, float zoom) override;
    void tick (float dt) override;

    void paintSilkscreen (juce::Graphics&);
    void renderPlateImage();
    void paintPlate (juce::Graphics&, float zoom);
    void showPresetMenu();
    void savePresetDialog();
    juce::Point<float> markerPos (int i) const;
    void setMarker (int i, juce::Point<float> plateUV, bool begin, bool end);

    LaminaProcessor& proc;
    studio::Splash splash;
    std::unique_ptr<juce::FileChooser> chooser;

    sui::RotaryKnob kSend, kDrive, kLow, kHigh, kPre, kNote, kDecay, kMaterial, kUnmask, kWidth, kBass, kTreble, kMix, kOutput;
    sui::ToggleSwitch tSync, tQuality, tExt, tMono, tThrowMode, tPower;
    ThrowButton bThrow;
    sui::PushButton bSand, bPrev, bNext;
    sui::VfdDisplay vfd;
    PlateControl plateCtl;
    juce::String programText;
    float programClock = 1.0f;

    PlateView view;
    juce::Image cabinet, glassImg, plateImg;
    std::vector<float> brush;          // brushed-metal texture at render scale (window pixels)
    juce::Rectangle<int> winPx;        // window in render pixels
    bool plateDirty = true, sandOn = false, plateFrame = false;
    float plateScale = 1.0f;
    float lamp = 0.0f, shownLamp = -1.0f, pilot = 0.0f, shownPilot = -1.0f, throwLamp = 0.0f, shownThrow = -1.0f;
    float sandLamp = 0.0f, shownSand = -1.0f, markerSig = 0.0f;
    sui::Sprite pilotOn, throwOn, sandOnSprite;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LaminaEditor)
};
