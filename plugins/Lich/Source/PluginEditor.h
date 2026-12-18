#pragma once
#include <pixelui/PixelEditor.h>
#include <pixelui/Widgets.h>
#include <brand/NfSplash.h>
#include "PluginProcessor.h"
#include "LichWidgets.h"

/** Lich: a lich floats above a hovering spellbook. Every page of the book is a frame of the wavetable - scanning
    turns the pages visibly, the runes on them are distorted by the warp, the current cycle glows as a line above the
    book and below it the whole wavetable lies as a pixel terrain (frame 0 in front, the played frame lit).
    The output level lights the crown, the soul in the ribcage pulses with the envelope; with SOUL DRAIN the lich
    raises a hand and pulls the spectrum out of the book as a thread of light (frozen = crystal, scatter = wisps).
    Drag through the pages: x = position, y = warp 1 of the selected oscillator. Drop a sample on the book =
    PHYLACTERY resynthesis, anywhere else = wavetable import. */
class LichEditor : public px::PixelEditor, public juce::FileDragAndDropTarget
{
public:
    explicit LichEditor (LichProcessor&);
    ~LichEditor() override;

    static constexpr int W = 400, H = 250;
    static constexpr int stageW = 200, stageH = 222;

    enum Page { pageOsc = 0, pageSpect, pageMix, pageFilter, pageMod, pageMatrix, pageEdit, numPages };

    // test hooks (snapshot tool)
    void advanceForTest (float seconds);
    void setPageForTest (int pg, int osc) { selectOsc (osc); setPage (pg); }
    nf::Splash& getSplash() noexcept { return splash; }

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int x, int y) override { fileDragMove ({}, x, y); }
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override { dropHover = 0; }
    void filesDropped (const juce::StringArray&, int x, int y) override;

private:
    void tick (float dt) override;
    void paintScene (px::Canvas&) override;
    void paintOverlay (px::Canvas&) override;

    struct Entry { px::Widget* w; int page; int osc; };
    px::Knob& addKnob (const juce::String& id, const char* shortName, const juce::String& longName, const char* unit, int page, int osc, int x, int y, int w = 32);
    px::Choice& addChoice (const juce::String& id, const char* label, const juce::StringArray& names, int page, int osc, int x, int y);
    RuneToggle& addToggle (const juce::String& id, const char* label, const juce::String& name, int page, int osc, int x, int y);
    MenuChoice& addMenu (const juce::String& id, const char* label, const juce::StringArray& names, int page, int x, int y, int w);
    PlateButton& addButton (const char* label, const char* readout, int page, int x, int y, int w, std::function<void()> fn);
    void setPage (int pg);
    void selectOsc (int o);
    void updateVisibility();
    void showPresetMenu();
    void showTableMenu();
    void savePresetDialog();
    void chooseFile (bool resynth);
    void exportDialog();
    void setStatus (const juce::String& s) { status = s.toUpperCase(); statusTime = 4.0f; }
    float param (const juce::String& id) const;
    float oscParam (int o, const char* key) const { return param (params::oscId (o, key)); }
    float rnd() noexcept;

    // wavetable editing
    int currentFrame() const;
    std::shared_ptr<sdsp::lich::Wavetable> ensureWork();
    void publishWork();
    void editFrames (const std::function<void (sdsp::lich::Wavetable&, int)>& fn);

    // display data
    void refreshCycle();
    void refreshTerrain();

    // scene
    void buildBackground();
    void drawLich (px::Canvas&);
    void drawArm (px::Canvas&, float sx, float sy, float wx, float wy, bool up, float glow);
    void drawBook (px::Canvas&);
    void drawRunes (px::Canvas&, int x0, int x1, int side, int page, int yoff);
    void drawWaveLine (px::Canvas&);
    void drawThread (px::Canvas&);
    void drawTerrain (px::Canvas&);
    void drawParticles (px::Canvas&);
    void drawTitle (px::Canvas&);
    void drawPanel (px::Canvas&);
    void drawDisplay (px::Canvas&);
    void drawMeter (px::Canvas&);

    LichProcessor& proc;
    nf::Splash splash;

    TabBar tabs, oscTabs;
    px::Selector presetSel, tableSel, frameSel;
    BookHandle book;
    KeyboardWidget keyboard;
    WaveDraw waveDraw;
    HarmonicBars harmBars;
    TableStrip strip;
    std::vector<std::unique_ptr<px::Widget>> owned;
    std::vector<Entry> entries;
    std::unique_ptr<juce::FileChooser> chooser;

    int page = 0, selOsc = 0;
    juce::String status;
    float statusTime = 0.0f;
    uint32_t lastStatusCount = 0;

    // editing
    std::shared_ptr<sdsp::lich::Wavetable> work;
    int workOsc = -1;
    const sdsp::lich::Wavetable* lastPublished = nullptr;
    bool workDirty = false, scopeAll = false;
    float publishTimer = 0.0f;

    // display / scene state
    sdsp::lich::Fft fft { sdsp::lich::frameLen };
    sdsp::lich::FrameScratch scratch;
    std::array<float, sdsp::lich::frameLen + 4> cycBuf {};
    int cycN = 64;
    std::array<std::array<float, 192>, 2> cycle {};   // warped cycle per oscillator (display + line over the book)
    std::array<float, 96> specRaw {}, specFilt {};    // harmonic magnitudes (SPECT page, soul thread)
    std::array<const sdsp::lich::Wavetable*, 2> cycTable { nullptr, nullptr };
    std::array<float, 2> cycKey {};

    const sdsp::lich::Wavetable* terrainTable = nullptr;
    int terrainRows = 0, terrainFrames = 1;
    static constexpr int terrainCols = 120, maxRows = 32;
    std::array<std::array<float, terrainCols>, maxRows> terrain {};

    std::array<float, 2> posShown {}, warpShown {};
    float env = 0.0f, crown = 0.0f, drainVis = 0.0f, freezeVis = 0.0f, scatterVis = 0.0f, armRaise = 0.0f, busyVis = 0.0f;
    float jaw = 0.0f, spell = 0.0f;
    int shownFrame = 0, bookPage = 0;
    float flipCooldown = 0.0f;
    struct Flip { float p = 0.0f; int dir = 1; bool alive = false; };
    std::array<Flip, 6> flips {};
    struct Meter { float shown = 0.0f, peak = 0.0f, hold = 0.0f; };
    Meter mL, mR;
    uint32_t lastOns = 0;
    int dropHover = 0; // 0 none, 1 book (resynth), 2 elsewhere (import)

    struct Particle { float x = 0, y = 0, vx = 0, vy = 0, life = 0, maxLife = 1; int kind = 0; };
    std::array<Particle, 220> parts {};
    float moteAcc = 0.0f, wispAcc = 0.0f;

    std::vector<px::RGB> bg;
    uint32_t rngState = 0x6d2b79f5u;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LichEditor)
};
