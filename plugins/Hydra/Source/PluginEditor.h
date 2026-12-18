#pragma once
#include <pixelui/PixelEditor.h>
#include <pixelui/Widgets.h>
#include <brand/NfSplash.h>
#include "PluginProcessor.h"
#include "HydraWidgets.h"

/** Hydra: a three-headed serpent coiled in a cave. Every head is an oscillator and the scene reads like a meter:
    the head's silhouette is its waveform (round = sine, arrow = triangle, ramp with a hook = saw, block = rect whose
    length is the pulse width, flat with one horn = pulse), the opening of its jaws is its level in the mix, the swaying
    of its neck is the unison detune. SYNC makes a head snap shut in rhythm, FM lets the modulating head bite the
    neck of the modulated one, RING winds a ring of venom around the neck. SEVER cuts a head off (it falls to the
    floor, the stump drips), REGROW lets a new one grow with a new character. The cone of light from the cave mouth
    is the filter: its edge is the cutoff (A; B is a second, fainter edge), its flicker the resonance. The scales
    glitter with the amp envelope. Drag a head: x = detune, y = level; click = edit it. */
class HydraEditor : public px::PixelEditor
{
public:
    explicit HydraEditor (HydraProcessor&);
    ~HydraEditor() override;

    static constexpr int W = 400, H = 250;
    static constexpr int stageW = 200, stageH = 222;

    enum Page { pageHeads = 0, pageMix, pageFilter, pageMod, numPages };

    /** Test hooks for the snapshot tool. */
    void advanceForTest (float seconds);
    void setPageForTest (int pg, int head) { selectHead (head); setPage (pg); }
    nf::Splash& getSplash() noexcept { return splash; }

private:
    void tick (float dt) override;
    void paintScene (px::Canvas&) override;
    void paintOverlay (px::Canvas&) override;

    struct Entry { px::Widget* w; int page; int head; };
    px::Knob& addKnob (const juce::String& id, const char* shortName, const char* longName, const char* unit, int page, int head, int x, int y, int w = 32);
    px::Choice& addChoice (const juce::String& id, const char* label, const juce::StringArray& names, int page, int head, int x, int y);
    VenomToggle& addToggle (const juce::String& id, const char* label, const char* name, int page, int head, int x, int y);
    void setPage (int pg);
    void selectHead (int h);
    void updateVisibility();
    void showPresetMenu();
    void savePresetDialog();
    void setStatus (const juce::String& s) { status = s.toUpperCase(); statusTime = 3.5f; }
    float param (const juce::String& id) const;
    float headParam (int h, const char* key) const { return param (params::headId (h, key)); }

    // scene
    void buildBackground();
    void drawLight (px::Canvas&);
    void drawCoil (px::Canvas&);
    void drawNeck (px::Canvas&, int h);
    void drawHead (px::Canvas&, float x, float y, int dir, float shape, float pw, float open, float eye, float size, bool dead, bool selected);
    void drawFallen (px::Canvas&);
    void drawParticles (px::Canvas&);
    void drawTitle (px::Canvas&);
    void drawPanel (px::Canvas&);
    void drawDisplay (px::Canvas&);
    void drawMeter (px::Canvas&);
    float rnd() noexcept;

    juce::Point<float> neckPoint (int h, float t) const;
    juce::Point<float> headPos (int h) const { return { headX[(size_t) h], headY[(size_t) h] }; }

    HydraProcessor& proc;
    nf::Splash splash;

    TabBar tabs, headTabs;
    px::Selector presetSel;
    PlateButton severBtn, regrowBtn;
    std::array<std::unique_ptr<HeadHandle>, 3> handles;
    KeyboardWidget keyboard;
    std::vector<std::unique_ptr<px::Widget>> owned;
    std::vector<Entry> entries;
    std::unique_ptr<juce::FileChooser> chooser;

    int page = 0, selHead = 0;
    juce::String status;
    float statusTime = 0.0f;

    // eased meters / state
    std::array<float, 3> mouth {}, level {}, sway {}, swayPh {}, snapPh {}, bitePh {}, biteAmt {}, grow { 1, 1, 1 }, tongue {}, tongueTimer { 1.0f, 2.3f, 3.1f };
    std::array<float, 3> headX {}, headY {}, faceDir { -1, 1, 1 };
    std::array<bool, 3> severed {};
    float drawTongue = 0.0f;
    float env = 0.0f, cutA = 1000.0f, cutB = 1000.0f, flicker = 0.0f, fbGlow = 0.0f;
    struct Meter { float shown = 0.0f, peak = 0.0f, hold = 0.0f; };
    Meter mL, mR;
    uint32_t lastOns = 0;

    struct Fallen { float x = 0, y = 0, vy = 0, vx = 0, alpha = 0; int dir = 1; float shape = 2, pw = 0.5f; bool landed = false, alive = false; };
    std::array<Fallen, 3> fallen {};

    struct Particle { float x = 0, y = 0, vx = 0, vy = 0, life = 0, maxLife = 1; int kind = 0; };
    std::array<Particle, 200> parts {};
    float dripAcc = 0.0f, glitterAcc = 0.0f;

    std::vector<px::RGB> bg;      // rock + cave, static
    std::vector<uint8_t> air;     // 1 = cavity (light can fill it)

    uint32_t rngState = 0x2545f491u;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HydraEditor)
};
