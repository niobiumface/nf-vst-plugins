#pragma once
#include <pixelui/PixelEditor.h>
#include <pixelui/Widgets.h>
#include <brand/NfSplash.h>
#include "PluginProcessor.h"
#include "ObeliskWidgets.h"

/** Obelisk: a huge monolith on an empty plain, everything in the scene is read from the DSP.
    - Every layer is a glowing crack in the stone, brightness = that layer's level: the rune = CORE, the fissure at
      the base = SUB, two diagonals = FIFTH, the branching network at the top = SWARM (one spark per partial), the
      left crack = WIND, three slits on the right = CHOIR, the ring around the rune = BELLS (it flashes on every
      strike and a ripple runs through the sky), the edges of the pyramidion = SHIMMER (a beam rises from the tip).
    - Every voice slot is a standing stone on the plain; its rune and light pillar follow that voice's envelope.
    - The glow in the sky is the filter: its edge sits at the cutoff (LP glows below, HP above, BP around it,
      NOTCH leaves a dark gap), resonance sharpens the edge.
    - The motion LFO is a wisp circling the monolith (angle = phase, height = value).
    - Unrest drives fog and dust, the sub shakes the ground and lights fissures, a surge sends a shockwave over the
      plain, orbit moves the light of the layers left and right. Depth sinks the stone and swallows the stars.
    Drag the monolith: x = unrest, y = depth. Pages: LAYERS / VOICE / FILTER / MOTION, global controls below. */
class ObeliskEditor : public px::PixelEditor
{
public:
    explicit ObeliskEditor (ObeliskProcessor&);
    ~ObeliskEditor() override;

    static constexpr int W = 400, H = 240;
    static constexpr int stageW = 176;

    /** Test hooks for the snapshot tool. */
    void advanceForTest (float seconds);
    void setPageForTest (int pg) { setPage (pg); }
    nf::Splash& getSplash() noexcept { return splash; }

private:
    enum Page { layersPage = 0, voicePage, filterPage, motionPage, numPages };

    void tick (float dt) override;
    void paintScene (px::Canvas&) override;
    void paintOverlay (px::Canvas&) override;
    void showPresetMenu();
    void showStepperMenu (ParamStepper&);
    void setPage (int);

    px::Knob& addKnob (const char* id, const char* shortName, const char* longName, const char* unit, int page, int x, int y);

    void buildCracks();
    void drawSky (px::Canvas&);
    void drawFilterGlow (px::Canvas&);
    void drawGround (px::Canvas&);
    void drawFog (px::Canvas&, bool front);
    void drawStones (px::Canvas&, bool front);
    void drawMonolith (px::Canvas&);
    void drawWisp (px::Canvas&, bool front);
    void drawWaves (px::Canvas&);
    void drawDust (px::Canvas&);
    void drawTitle (px::Canvas&);
    void drawPanel (px::Canvas&);
    void drawSpectrum (px::Canvas&);
    void drawLegend (px::Canvas&);
    void drawMeter (px::Canvas&);
    void drawLfoScope (px::Canvas&);
    void drawInfo (px::Canvas&);

    float rnd() noexcept;
    float crackLight() const noexcept;
    int sinkPx() const noexcept;

    // scene geometry
    static constexpr int horizonY = 152;
    static constexpr int mcx = 88;            // monolith centre
    static constexpr int apexY = 44;          // tip of the pyramidion (before sinking)
    static constexpr int baseY = 204;         // where the stone meets the ground
    static constexpr int MW = 56, MH = baseY - apexY + 1; // crack map (local u = -28..27, v = 0..MH-1)
    static constexpr int maxSink = 14;
    static constexpr int numStones = ObeliskMeters::slots;

    ObeliskProcessor& proc;
    nf::Splash splash;

    ObeliskHandle handle;
    px::Selector presetSel;
    px::LedToggle bypass;
    TabBar tabs;
    std::vector<std::unique_ptr<px::Knob>> knobs;
    std::unique_ptr<px::Choice> cMode, cFtype, cShape;
    std::unique_ptr<ParamStepper> chordSel, syncSel;
    std::vector<px::Widget*> pageWidgets[numPages];
    int page = 0;

    // eased state
    float depth = 0.4f, unrest = 0.3f;
    std::array<float, ObeliskMeters::layers> bright {}, layerDb {}, layerPan {};
    std::array<float, ObeliskMeters::partials> spark {};
    std::array<float, ObeliskMeters::slots> stoneEnv {}, stoneNote {};
    std::array<float, 3> chaos {}, formant { 600, 1100, 2700 };
    float activity = 0.0f, gust = 0.6f, windHz = 1000.0f, darkHz = 18000.0f, cutHz = 20000.0f, rootHz = 65.4f;
    float lfo = 0.0f, lfoPhase = 0.0f, surge = 0.0f;
    float fogFar = 0.0f, fogNear = 0.0f, vib = 0.0f, shakeT = 0.0f;
    int lastSurges = -1, lastStrikes = -1;

    struct Meter
    {
        float shown = 0.0f, peak = 0.0f, hold = 0.0f, value = -100.0f;
        void feed (float norm, float v, float dt, float attack, float release) noexcept;
    };
    Meter mOut;

    // crack map: id 1..8 = layer + 1 on the crack itself, halo id/dist around it
    std::array<std::array<uint8_t, MW>, MH> crackId {}, haloId {}, haloDist {};
    std::array<juce::Point<int>, ObeliskMeters::partials> sparkPos {};
    int ringV = 80; // centre row of the bell ring (local)

    struct Dust { float x = 0, y = 0, vx = 0, vy = 0, life = 0, maxLife = 1, ground = 0; bool hop = false; };
    std::array<Dust, 220> dust {};
    float dustAcc = 0.0f, hopAcc = 0.0f;

    struct Wave { float age = -1.0f, maxAge = 1.0f; bool sky = false; };
    std::array<Wave, 6> waves {};
    std::array<juce::Point<float>, 14> wispTrail {};
    int wispPos = 0;

    uint32_t rngState = 0x51ed2701u;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ObeliskEditor)
};
