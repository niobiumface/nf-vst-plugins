#pragma once
#include <pixelui/PixelEditor.h>
#include <pixelui/Widgets.h>
#include <brand/NfSplash.h>
#include "PluginProcessor.h"
#include "OmenWidgets.h"

/** Omen: an upright coffin on a hill, a gallows beside it, a storm overhead. The scene reads like a meter of the
    event that is sounding: a riser / Shepard lifts the lid (angle = sweep), a reverse swell creaks it open
    exponentially, a downlifter lets it sink shut, a siren makes it flap with the LFO and swings the noose. Every impact
    (IMPACT events and slams) slams the lid - or pops it open and lets it fall - with dust, a shake and a lightning
    strike; bolts come more often and rain sets in the louder the event gets. The light inside is the level, its
    spill on the ground the stereo width, the eyes inside follow the filter. Host-locked, the last beats before the
    drop are counted down in the sky. Click the coffin = fire, drag it: x = curve, y = range.
    FIRE / ROLL (random variation) / DRAG (renders the event to a WAV and drags it into the DAW; click = save + show). */
class OmenEditor : public px::PixelEditor
{
public:
    explicit OmenEditor (OmenProcessor&);
    ~OmenEditor() override;

    static constexpr int W = 344, H = 216;
    static constexpr int stageW = 180;

    /** Test hooks for the snapshot tool: advance widgets and animation without vsync. */
    void advanceForTest (float seconds);
    nf::Splash& getSplash() noexcept { return splash; }

private:
    void tick (float dt) override;
    void paintScene (px::Canvas&) override;
    void paintOverlay (px::Canvas&) override;
    void showPresetMenu();
    void savePresetDialog();
    std::array<px::Widget*, 25> allWidgets();
    void setStatus (const juce::String& s) { status = s.toUpperCase(); statusTime = 3.5f; }
    juce::File renderNow();

    void drawSky (px::Canvas&);
    void drawBolts (px::Canvas&);
    void drawRain (px::Canvas&);
    void drawCountdown (px::Canvas&);
    void drawGround (px::Canvas&, int ox, int oy);
    void drawGallows (px::Canvas&, int ox, int oy);
    void drawCoffin (px::Canvas&, int ox, int oy);
    void drawParticles (px::Canvas&, int ox, int oy);
    void drawTitle (px::Canvas&);
    void drawPanel (px::Canvas&);
    void drawShape (px::Canvas&);
    void drawMeter (px::Canvas&);

    void spawnBolt (bool big);
    void spawnDust (int count, float x, float y, float spread);
    float rnd() noexcept;

    // coffin geometry (stage coordinates)
    static constexpr int coffinCx = 120, coffinTop = 50, coffinH = 106;
    static constexpr int groundY = 158;
    float halfWidth (float v) const noexcept; // v = row from the coffin top

    OmenProcessor& proc;
    nf::Splash splash;

    CoffinHandle coffinHandle;
    PlateButton fireBtn, rollBtn, dragBtn;
    px::Selector presetSel;
    px::Choice cType, cLen, cLoop, cGap;
    px::LedToggle bypass;
    px::Knob kPitch, kRange, kCurve, kNoise, kReso, kMotion, kRate, kGrit, kWidth, kSpace, kDecay, kLow, kHigh, kSlam, kOut;
    std::unique_ptr<juce::FileChooser> chooser;

    // eased state
    float lid = 0.0f, lidVel = 0.0f;  // degrees, deg/s
    float glow = 0.0f, eyes = 0.0f, flash = 0.0f, shake = 0.0f, noose = 0.0f, nooseVel = 0.0f;
    float env = 0.0f, sweep = 0.0f, lfo = 0.0f, phase = 0.0f, spread = 0.0f, storm = 0.0f;
    int type = 0;
    bool active = false;
    uint32_t lastHits = 0, lastTriggers = 0;
    float boltTimer = 3.0f, cloudX = 0.0f;
    float countPulse = 0.0f;
    int lastCount = -1;
    struct Meter { float shown = 0.0f, peak = 0.0f, hold = 0.0f; };
    Meter mL, mR;
    int shakeX = 0, shakeY = 0;
    juce::String status;
    float statusTime = 0.0f;

    struct Bolt
    {
        std::array<juce::Point<float>, 28> pts {};
        int n = 0, branchFrom = -1, branchN = 0;
        std::array<juce::Point<float>, 10> branch {};
        float life = 0.0f, maxLife = 0.3f;
        bool big = false;
    };
    std::array<Bolt, 4> bolts {};

    struct Particle { float x = 0, y = 0, vx = 0, vy = 0, life = 0, maxLife = 1; bool fog = false; };
    std::array<Particle, 160> parts {};
    float fogAcc = 0.0f;

    struct Drop { float x = 0, y = -1, v = 0; };
    std::array<Drop, 90> rain {};

    static constexpr int cloudW = 256, cloudH = 72;
    std::array<float, (size_t) (cloudW * cloudH)> cloud {};

    uint32_t rngState = 0x51ed2701u;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OmenEditor)
};
