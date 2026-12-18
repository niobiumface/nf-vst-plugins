#pragma once
#include <pixelui/PixelEditor.h>
#include <pixelui/Widgets.h>
#include <brand/NfSplash.h>
#include "PluginProcessor.h"
#include "OrganumWidgets.h"

/** Organum: an organ built from bones in a dark nave. Everything in the scene is read from the DSP.
    - The facade has 25 bone pipes, one per third of an octave (C1..C8, longest in the middle). A pipe glows and blows
      dust out of its mouth and top while partials sound in its band; a fresh note (chiff) puffs a ring of dust.
      The two towers at the sides are the pedal: they glow and rumble with the pedal (32' shakes the pipes).
    - The nine drawbars are bone levers hanging out of the console (brown sub, white octaves, charred off-octaves):
      pulled out = louder; the joint glows when its rank sounds. Drag them; click a footage label = all in / out.
    - The rose window is the rotor: its tracery turns with the drum, the inner rosette with the horn (opposite way),
      it blurs when fast; the horn's light beam sweeps over the pipes and lights the dust. Click it: SLOW / FAST.
      The skull below it is the keystone: its eyes glow with the output.
    - Behind the pipes is the swell box: its louvres open with SWELL (drag the pipes).
    - Two candles on the console: their flames lean with the rotor's draught, gutter with the wind and pulse with
      the tremulant and the vibrato.
    - DRIVE rattles the pipes, cracks the bone and turns some dust to soot; CELESTE leaves a beating ghost beside the
      pipes; NAVE lets the dust hang in the air longer.
    - The keyboard can be played with the mouse and shows every held key, the split point and the pedal key. */
class OrganumEditor : public px::PixelEditor
{
public:
    explicit OrganumEditor (OrganumProcessor&);
    ~OrganumEditor() override;

    static constexpr int W = 400, H = 250;
    static constexpr int stageW = 226;

    /** Test hooks for the snapshot tool. */
    void advanceForTest (float seconds);
    void setPageForTest (int pg) { setPage (pg); }
    nf::Splash& getSplash() noexcept { return splash; }

private:
    enum Page { voicePage = 0, wheelPage, pedalPage, rotorPage, numPages };
    static constexpr int numPipes = OrganumMeters::pipes;

    void tick (float dt) override;
    void paintScene (px::Canvas&) override;
    void paintOverlay (px::Canvas&) override;
    void showPresetMenu();
    void showStepperMenu (ParamStepper&);
    void savePresetDialog();
    void setPage (int);
    void updateAll (float dt);

    px::Knob& addKnob (const char* id, const char* shortName, const char* longName, const char* unit, int page, int x, int y);
    px::Choice& addChoice (std::unique_ptr<px::Choice>&, const char* id, const char* label, const juce::StringArray& names, int page, int x, int y);

    void drawNave (px::Canvas&);
    void drawCase (px::Canvas&);
    void drawRose (px::Canvas&);
    void drawKeystone (px::Canvas&);
    void drawBeams (px::Canvas&);
    void drawSwellBox (px::Canvas&);
    void drawPipe (px::Canvas&, int x, int w, int top, int foot, float lvl, int seed);
    void drawPipes (px::Canvas&);
    void drawLedge (px::Canvas&);
    void drawConsole (px::Canvas&);
    void drawCandles (px::Canvas&);
    void drawDust (px::Canvas&);
    void drawRings (px::Canvas&);
    void drawTitle (px::Canvas&);
    void drawPanel (px::Canvas&);
    void drawRotorView (px::Canvas&);
    void drawMeter (px::Canvas&);
    void drawInfo (px::Canvas&);

    void spawnDust (float x, float y, float vx, float vy, float life, int kind);
    float rnd() noexcept;
    float beamX (int y) const noexcept;
    bool keyHeld (int k) const noexcept;

    // scene geometry
    static constexpr int roseX = 113, roseY = 46, roseR = 18;
    static constexpr int caseX0 = 32, caseX1 = 194, caseY0 = 72, footY = 148;
    static constexpr int pipeX0 = 38, pipeStep = 6, pipeW = 5;
    static constexpr int railY = 156;
    static constexpr int barStep = 17;
    static constexpr int keyY = 222;
    static constexpr int candleX[2] = { 22, 202 };

    OrganumProcessor& proc;
    nf::Splash splash;

    RoseHandle rose;
    SwellHandle swellH;
    KeyboardWidget keys;
    px::Selector presetSel;
    px::LedToggle bypass;
    TabBar tabs;
    std::array<std::unique_ptr<BoneDrawbar>, 9> bars;
    std::vector<std::unique_ptr<px::Knob>> knobs;
    px::Knob* chiffKnob = nullptr;
    px::Knob* windKnob = nullptr;
    px::Knob* spreadKnob = nullptr;
    std::unique_ptr<px::Choice> cVoicing, cVib, cPerc, cFeet, cPedMode, cRotor;
    std::unique_ptr<ParamStepper> temperSel;
    std::vector<px::Widget*> pageWidgets[numPages];
    std::vector<px::Widget*> allWidgets;
    std::unique_ptr<juce::FileChooser> chooser;
    int page = 0, lastVoicing = -1;

    // pipe layout: facade position -> band, band -> position
    std::array<int, numPipes> posBand {}, bandPos {};

    // eased state
    std::array<float, numPipes> lvl {}, prevLvl {}, puff {};
    float pedalLvl = 0.0f, pedalEnv = 0.0f, grit = 0.0f, hornA = 0.0f, drumA = 0.0f, hornHz = 0.0f, drumHz = 0.0f;
    float perc = 0.0f, trem = 0.0f, vib = 0.0f, sag = 0.0f, swellShown = 1.0f, activity = 0.0f, celeste = 0.0f, nave = 0.3f, rotorMix = 0.7f;
    float wind = 0.25f, shake = 0.0f, keystone = 0.0f;
    int frameNo = 0;

    struct Meter
    {
        float shown = 0.0f, peak = 0.0f, hold = 0.0f, value = -100.0f;
        void feed (float norm, float v, float dt, float attack, float release) noexcept;
    };
    Meter mOut;

    struct Dust { float x = 0, y = 0, vx = 0, vy = 0, life = 0, maxLife = 1; int kind = 0; bool big = false; };
    std::array<Dust, 420> dust {};
    int dustNext = 0;
    std::array<float, numPipes + 2> spawnAcc {};

    struct Ring { float x = 0, y = 0, age = 1.0f, strength = 0.0f; };
    std::array<Ring, 24> rings {};
    int ringNext = 0;

    struct Flame { float flick = 0.0f, target = 0.0f, timer = 0.0f, lean = 0.0f; };
    std::array<Flame, 2> flames {};

    uint32_t rngState = 0x0a6f17c3u;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OrganumEditor)
};
