#pragma once
#include <pixelui/PixelEditor.h>
#include <pixelui/Widgets.h>
#include <brand/NfSplash.h>
#include "PluginProcessor.h"
#include "OrganumWidgets.h"

/** Organum: an organ built from bones in a dark nave. Everything in the scene is read from the DSP.
    - The facade has 25 bone pipes, one per third of an octave (C1..C8, longest in the middle). A pipe glows and blows
      dust out of its mouth and top while partials sound in its band; a fresh note (chiff) puffs a cloud.
      The two towers at the sides are the pedal: they glow and rumble with the pedal (32' shakes the pipes).
    - The nine drawbars are bone levers hanging out of the console (brown sub, white octaves, charred off-octaves):
      pulled out = louder; the joint glows when its rank sounds. Drag them.
    - The rose window is the rotor: its tracery turns with the drum, the inner rosette with the horn (opposite way),
      it blurs when fast; the horn's light beam sweeps over the pipes. Click it: SLOW / FAST.
    - Behind the pipes is the swell box: its louvres open with SWELL (drag the pipes).
    - DRIVE rattles the pipes, cracks the bone and turns some dust to soot; the tremulant makes the pipes breathe;
      CELESTE leaves a beating ghost beside the pipes; NAVE lets the dust hang in the air longer.
    - The keyboard shows the held keys (and the split point, the pedal key). */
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
    enum Page { voicePage = 0, percPage, pedalPage, rotorPage, numPages };
    static constexpr int numPipes = OrganumMeters::pipes;

    void tick (float dt) override;
    void paintScene (px::Canvas&) override;
    void paintOverlay (px::Canvas&) override;
    void showPresetMenu();
    void showStepperMenu (ParamStepper&);
    void setPage (int);
    void updateAll (float dt);

    px::Knob& addKnob (const char* id, const char* shortName, const char* longName, const char* unit, int page, int x, int y);
    px::Choice& addChoice (std::unique_ptr<px::Choice>&, const char* id, const char* label, const juce::StringArray& names, int page, int x, int y);

    void drawNave (px::Canvas&);
    void drawRose (px::Canvas&);
    void drawBeams (px::Canvas&);
    void drawSwellBox (px::Canvas&);
    void drawPipe (px::Canvas&, int x, int w, int top, int foot, float lvl, int seed);
    void drawPipes (px::Canvas&);
    void drawLedge (px::Canvas&);
    void drawConsole (px::Canvas&);
    void drawKeyboard (px::Canvas&);
    void drawDust (px::Canvas&);
    void drawTitle (px::Canvas&);
    void drawPanel (px::Canvas&);
    void drawRotorView (px::Canvas&);
    void drawMeter (px::Canvas&);
    void drawInfo (px::Canvas&);

    void spawnDust (float x, float y, float vx, float vy, float life, int kind);
    float rnd() noexcept;

    // scene geometry
    static constexpr int roseX = 113, roseY = 50, roseR = 18;
    static constexpr int caseX0 = 32, caseX1 = 194, caseY0 = 72, footY = 148;
    static constexpr int pipeX0 = 38, pipeStep = 6, pipeW = 5;
    static constexpr int railY = 156;
    static constexpr int barStep = 17;
    static constexpr int keyY = 223, keyLo = 36, keyHi = 96;

    OrganumProcessor& proc;
    nf::Splash splash;

    RoseHandle rose;
    SwellHandle swellH;
    px::Selector presetSel;
    px::LedToggle bypass;
    TabBar tabs;
    std::array<std::unique_ptr<BoneDrawbar>, 9> bars;
    std::vector<std::unique_ptr<px::Knob>> knobs;
    std::unique_ptr<px::Choice> cVoicing, cPerc, cFeet, cPedMode, cRotor;
    std::unique_ptr<ParamStepper> temperSel;
    std::vector<px::Widget*> pageWidgets[numPages];
    std::vector<px::Widget*> allWidgets;
    int page = 0;

    // pipe layout: facade position -> band, band -> position
    std::array<int, numPipes> posBand {}, bandPos {};

    // eased state
    std::array<float, numPipes> lvl {}, prevLvl {}, puff {};
    float pedalLvl = 0.0f, pedalEnv = 0.0f, grit = 0.0f, hornA = 0.0f, drumA = 0.0f, hornHz = 0.0f, drumHz = 0.0f;
    float perc = 0.0f, trem = 0.0f, sag = 0.0f, swellShown = 1.0f, activity = 0.0f, celeste = 0.0f, nave = 0.3f, rotorMix = 0.7f;
    float shake = 0.0f;
    int frameNo = 0;

    struct Meter
    {
        float shown = 0.0f, peak = 0.0f, hold = 0.0f, value = -100.0f;
        void feed (float norm, float v, float dt, float attack, float release) noexcept;
    };
    Meter mOut;

    struct Dust { float x = 0, y = 0, vx = 0, vy = 0, life = 0, maxLife = 1; int kind = 0; bool big = false; };
    std::array<Dust, 360> dust {};
    int dustNext = 0;
    std::array<float, numPipes + 2> spawnAcc {};

    uint32_t rngState = 0x0a6f17c3u;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OrganumEditor)
};
