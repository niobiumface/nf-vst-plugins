#pragma once
#include <pixelui/PixelEditor.h>
#include <pixelui/Widgets.h>
#include <brand/NfSplash.h>
#include "PluginProcessor.h"
#include "MothWidgets.h"

/** Moth: moths circle a lantern hanging from a dead branch. Every voice is a moth; its angle on the orbit is the
    voice's LFO phase (read from the DSP), so its horizontal offset is the actual modulation. Rate = flight speed,
    depth = orbit radius, spread = how far the orbits open (and tilt) in depth. High feedback pulls the moths into a
    spiral towards the flame; above ~55 % they dive in and burn up, sparks fly, ash falls to the ground and a new moth
    comes back out of the dark. CHORUS: free, detuned orbits; FLANGE: an even formation with jet trails;
    PHASE: a close chain, the allpass frequencies shown as rings of light. Input = flame height, wet = light radius.
    Drag the lantern: x = rate, y = depth (it swings). The response panel shows the live transfer function. */
class MothEditor : public px::PixelEditor
{
public:
    explicit MothEditor (MothProcessor&);
    ~MothEditor() override;

    static constexpr int W = 320, H = 184;
    static constexpr int stageW = 152;

    /** Test hooks for the snapshot tool: advance widgets and animation without vsync. */
    void advanceForTest (float seconds);
    nf::Splash& getSplash() noexcept { return splash; }

private:
    void tick (float dt) override;
    void paintScene (px::Canvas&) override;
    void paintOverlay (px::Canvas&) override;
    void showPresetMenu();
    std::array<px::Widget*, 11> allWidgets();

    void drawBackdrop (px::Canvas&);
    void drawRings (px::Canvas&);
    void drawMoths (px::Canvas&, bool behind);
    void drawLantern (px::Canvas&);
    void drawParticles (px::Canvas&);
    void drawTitle (px::Canvas&);
    void drawPanel (px::Canvas&);
    void drawResponse (px::Canvas&);
    void drawMeters (px::Canvas&);
    void drawMoth (px::Canvas&, int cx, int cy, int frame, px::RGB wing, px::RGB body, float alpha, bool mirror = false);

    void updateMoths (float dt);
    void burst (float x, float y);
    float rnd() noexcept;

    static constexpr int pivotX = 92, pivotY = 17, chainLen = 50;
    static constexpr int groundY = 160;

    MothProcessor& proc;
    nf::Splash splash;

    LanternHandle lanternHandle;
    px::Selector presetSel;
    px::Choice cMode;
    px::LedToggle bypass;
    VoiceRow voiceRow;
    px::Knob kRate, kDepth, kFb, kSpread, kMix, kOut;

    // eased state
    float rateHz = 0.6f, depth = 0.5f, fbk = 0.0f, spread = 0.6f, mixAmt = 0.5f;
    float inLevel = 0.0f, wetLevel = 0.0f, outLevel = 0.0f, loop = 0.0f, flare = 0.0f;

    // lantern pendulum
    float swing = 0.0f, swingVel = 0.0f;
    float flameX = (float) pivotX, flameY = (float) (pivotY + chainLen + 17);

    struct Meter
    {
        float shown = 0.0f, peak = 0.0f, hold = 0.0f, value = -100.0f;
        void feed (float norm, float v, float dt, float attack, float release) noexcept;
    };
    Meter mIn, mWet, mOut;

    enum class Fate { orbit, diving, dead, returning };
    struct Moth
    {
        float phase = 0.0f, lastDsp = -1.0f, stale = 0.0f, alpha = 0.0f;
        float x = 0.0f, y = 0.0f, z = 0.0f;      // drawn position, z > 0 = in front of the lantern
        Fate fate = Fate::orbit;
        float t = 0.0f;                           // time in the current fate
        float fromX = 0.0f, fromY = 0.0f;
        float flap = 0.0f;
        std::array<juce::Point<float>, 12> trail {};
        int trailPos = 0;
    };
    std::array<Moth, MothMeters::voices> moths {};

    struct Particle { float x = 0, y = 0, vx = 0, vy = 0, life = 0, maxLife = 1; int kind = 0; }; // 0 spark, 1 dust
    std::array<Particle, 96> particles {};
    struct Ash { float x = 0, y = 0, vy = 0, sway = 0, life = 0; bool landed = false; };
    std::array<Ash, 24> ash {};
    float dustAcc = 0.0f;

    // response (computed each frame)
    static constexpr int respW = 158;
    std::array<float, respW> respDb {};

    uint32_t rngState = 0x2c1b3c6du;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MothEditor)
};
