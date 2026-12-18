#pragma once
#include <pixelui/PixelEditor.h>
#include <pixelui/Widgets.h>
#include <brand/NfSplash.h>
#include "PluginProcessor.h"
#include "RotWidgets.h"

/** Rot: a pixel skull that is decimated exactly like the audio. The skull is a finely shaded picture (the "signal");
    every frame it is resampled through a sample & hold grid: the block height follows the bit depth, the block width
    the sample rate, the number of bone shades the quantiser levels. Jitter tears the rows sideways, mix dithers the
    intact skull back in. The crusher's error (GRIT) makes pieces crumble off and pile up on the floor; the jaw moves
    with the input, the eyes glow with the output. Drag the skull: x = rate, y = bits. */
class RotEditor : public px::PixelEditor
{
public:
    explicit RotEditor (RotProcessor&);
    ~RotEditor() override;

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
    void drawSkull (px::Canvas&);
    void drawCrumbs (px::Canvas&);
    void drawTitle (px::Canvas&);
    void drawPanel (px::Canvas&);
    void drawScope (px::Canvas&);
    void drawBits (px::Canvas&);
    void drawMeters (px::Canvas&);

    void spawnCrumbs (int count, bool burst);
    float rnd() noexcept;

    // skull source picture
    static constexpr int SW = 72, SH = 88;
    enum Kind : uint8_t { empty = 0, bone, socket, nose, crack, tooth };
    struct Src { float shade = 0.0f; float glow = 0.0f; Kind kind = empty; bool jaw = false; };
    std::array<Src, (size_t) (SW * SH)> src {};
    void buildSkull();
    const Src& sample (int sx, int sy) const noexcept; // skull-local, with the jaw dropped by jawOpen

    static constexpr int skullX = 76 - SW / 2, skullY = 50;
    static constexpr int groundY = 160;

    RotProcessor& proc;
    nf::Splash splash;

    SkullHandle skullHandle;
    px::Selector presetSel;
    px::Choice cMode;
    px::LedToggle bypass;
    px::Knob kDrv, kBits, kRate, kJit, kTone, kMix, kOut;

    // eased state
    float bits = 8.0f, rateHz = 22050.0f, jitter = 0.0f, mixAmt = 1.0f, driveDb = 0.0f;
    float jawOpen = 0.0f, eyeGlow = 0.0f, grit = 0.0f, inLevel = 0.0f;
    int blockH = 1, blockW = 1, lastBlock = 1;
    float poke = 0.0f;

    struct Meter
    {
        float shown = 0.0f, peak = 0.0f, hold = 0.0f, value = -100.0f;
        void feed (float norm, float v, float dt, float attack, float release) noexcept;
    };
    Meter mIn, mGrit, mOut;

    std::array<int, 96> rowJitter {};
    float jitterClock = 0.0f;

    struct Crumb { float x = 0, y = 0, vx = 0, vy = 0, life = 0; int size = 1; px::RGB col = 0; bool landed = false; };
    std::array<Crumb, 160> crumbs {};
    float crumbAcc = 0.0f;
    std::array<px::RGB, (size_t) (SW * SH)> lastFrame {}; // crushed skull of the last paint (crumbs take its colours)

    // scope (copied from the ring each frame)
    static constexpr int scopeW = 158;
    std::array<float, scopeW> scopeDry {}, scopeWet {};
    float scopeZoom = 1.0f;

    uint32_t rngState = 0x7f4a7c15u;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RotEditor)
};
