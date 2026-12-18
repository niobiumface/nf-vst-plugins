#include "PluginEditor.h"
#include <complex>

using namespace px;

namespace
{
// 7x9 title glyphs, drawn at 2x
const char* const gH[] = { "##...##", "##...##", "##...##", "#######", "#######", "##...##", "##...##", "##...##", "##...##" };
const char* const gY[] = { "##...##", "##...##", ".##.##.", "..###..", "..###..", "..###..", "..###..", "..###..", "..###.." };
const char* const gD[] = { "#####..", "##..##.", "##...##", "##...##", "##...##", "##...##", "##...##", "##..##.", "#####.." };
const char* const gR[] = { "######.", "##...##", "##...##", "##..##.", "#####..", "##.##..", "##..##.", "##...##", "##...##" };
const char* const gA[] = { "..###..", ".##.##.", "##...##", "##...##", "#######", "##...##", "##...##", "##...##", "##...##" };
const char* const* const titleGlyphs[] = { gH, gY, gD, gR, gA };
constexpr int titleX = 6, titleY = 6, titleScale = 2;

constexpr int panelX = 202;
constexpr int dispX = 204, dispY = 13, dispW = 194, dispH = 34;
constexpr int readoutY = 242;
constexpr int col0 = 204, colW = 32;
constexpr int meterX = 330, meterSegs = 20, meterY = 225;

constexpr RGB rockA = 0x0c0c0f, rockB = 0x16151b, rockC = 0x201e26, airC = 0x050506, sky = 0x2c3a1c, floorA = 0x121214, floorB = 0x1b1a1f;
constexpr RGB flesh = 0x5a1420;

// heads at rest (stage coordinates of the jaw hinge / neck end) and the neck bases on the coil
constexpr float restX[3] = { 44.0f, 100.0f, 156.0f }, restY[3] = { 90.0f, 58.0f, 94.0f };
constexpr float baseX[3] = { 88.0f, 100.0f, 112.0f }, baseY[3] = { 176.0f, 171.0f, 176.0f };
constexpr float apexX = 160.0f, apexY = 3.0f; // cave mouth (light source)

uint32_t hash (int x, int y) noexcept
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float hash01 (int x, int y) noexcept { return (float) (hash (x, y) & 0xffffu) / 65535.0f; }

int floorY (int x) noexcept { return 200 + (int) std::lround (2.0f * std::sin ((float) x * 0.06f) + 1.0f * std::sin ((float) x * 0.23f + 1.0f)); }
int ceilY (int x) noexcept
{
    if (x > 128 && x < 190) return -1 + (int) std::lround (3.0f * std::sin ((float) x * 0.3f)); // the cave mouth
    return 14 + (int) std::lround (5.0f * std::sin ((float) x * 0.05f + 0.5f) + 3.0f * std::sin ((float) x * 0.19f));
}
int wallL (int y) noexcept { return 4 + (int) std::lround (4.0f * std::sin ((float) y * 0.045f) + 2.0f * std::sin ((float) y * 0.17f)); }
int wallR (int y) noexcept { return 195 - (int) std::lround (4.0f * std::sin ((float) y * 0.05f + 2.0f) + 2.0f * std::sin ((float) y * 0.13f)); }

float gainToDb (float g) noexcept { return juce::Decibels::gainToDecibels (g, -100.0f); }

const char* romans[] = { "I", "II", "III" };
} // namespace

//==============================================================================
px::Knob& HydraEditor::addKnob (const juce::String& id, const char* shortName, const char* longName, const char* unit, int pg, int head, int x, int y, int w)
{
    auto k = std::make_unique<px::Knob> (*proc.apvts.getParameter (id), shortName, longName, unit, hydrapal::venom);
    k->bounds = { x, y, w, 30 };
    k->hot = hydrapal::hot;
    k->unlit = hydrapal::dim;
    auto& ref = *k;
    entries.push_back ({ k.get(), pg, head });
    owned.push_back (std::move (k));
    return ref;
}

px::Choice& HydraEditor::addChoice (const juce::String& id, const char* label, const juce::StringArray& names, int pg, int head, int x, int y)
{
    auto c = std::make_unique<px::Choice> (*proc.apvts.getParameter (id), label, names, hydrapal::venom);
    c->bounds = { x, y, c->getPreferredWidth(), 7 };
    c->hot = hydrapal::hot;
    c->dim = hydrapal::dim;
    auto& ref = *c;
    entries.push_back ({ c.get(), pg, head });
    owned.push_back (std::move (c));
    return ref;
}

VenomToggle& HydraEditor::addToggle (const juce::String& id, const char* label, const char* name, int pg, int head, int x, int y)
{
    auto t = std::make_unique<VenomToggle> (*proc.apvts.getParameter (id), label, name);
    t->bounds = { x, y, 8 + font::textWidth (label), 6 };
    auto& ref = *t;
    entries.push_back ({ t.get(), pg, head });
    owned.push_back (std::move (t));
    return ref;
}

HydraEditor::HydraEditor (HydraProcessor& p)
    : PixelEditor (p, W, H, (int) p.apvts.state.getProperty ("uiScale", 3)),
      proc (p),
      severBtn ("SEVER", "SEVER: CUT THIS HEAD OFF (MUTE)  CLICK AGAIN = HEAL"),
      regrowBtn ("REGROW", "REGROW: A NEW HEAD - NEW SOUND, NEW CHARACTER"),
      keyboard (p.keyboardState)
{
    using namespace params;
    tabs.tabs = { "HEADS", "MIX", "FILTER", "MOD" };
    tabs.bounds = { 204, 50, tabs.preferredWidth() + 4, 7 };
    tabs.onChange = [this] (int t) { setPage (t); };
    tabs.readout = "PAGE";

    headTabs.tabs = { "I", "II", "III" };
    headTabs.gap = 8;
    headTabs.bounds = { 206, 61, headTabs.preferredWidth() + 4, 7 };
    headTabs.readout = "HEAD";
    headTabs.onChange = [this] (int h) { selectHead (h); };
    headTabs.isMarked = [this] (int h) { return severed[(size_t) h]; };

    presetSel.bounds = { 206, 3, 172, 7 };
    presetSel.accent = hydrapal::venom;
    presetSel.getText = [this] { return proc.getPresetDisplayName() + (proc.isPresetModified() ? "*" : ""); };
    presetSel.onStep = [this] (int dir) { proc.setCurrentProgram ((proc.getCurrentProgram() + dir + presets::count()) % presets::count()); };
    presetSel.onClick = [this] { showPresetMenu(); };

    severBtn.bounds = { 300, 60, 36, 9 };
    regrowBtn.bounds = { 340, 60, 44, 9 };
    severBtn.getLabel = [this] { return juce::String (severed[(size_t) selHead] ? "HEAL" : "SEVER"); };
    severBtn.accent = pal::blood;
    severBtn.onPress = [this]
    {
        const bool cut = ! severed[(size_t) selHead];
        proc.sever (selHead, cut);
        setStatus (juce::String ("HEAD ") + romans[selHead] + (cut ? " SEVERED" : " HEALED"));
    };
    regrowBtn.onPress = [this]
    {
        proc.regrow (selHead);
        presetSel.flashNow();
        setStatus (juce::String ("HEAD ") + romans[selHead] + " REGROWN");
    };

    // ---- HEADS page (one set of controls per head, only the selected one is shown)
    for (int h = 0; h < 3; ++h)
    {
        auto id = [h] (const char* k) { return headId (h, k); };
        addToggle (id ("sync"), "SYNC", (juce::String ("HEAD ") + romans[h] + " SYNC").toRawUTF8(), pageHeads, h, 258, 61);
        addChoice (id ("oct"), "OCT", { "-3", "-2", "-1", "0", "+1", "+2", "+3" }, pageHeads, h, 206, 71);
        addChoice (id ("filter"), "FILTER", { "A", "B" }, pageHeads, h, 340, 71);
        const int r1 = 80, r2 = 110, r3 = 140;
        addKnob (id ("shape"),  "SHAPE", "SHAPE",   "",   pageHeads, h, col0 + 0 * colW, r1);
        addKnob (id ("pw"),     "PW",    "PULSE WIDTH", "%", pageHeads, h, col0 + 1 * colW, r1);
        addKnob (id ("pwm"),    "PWM",   "PWM (LFO)", "%", pageHeads, h, col0 + 2 * colW, r1);
        addKnob (id ("semi"),   "SEMI",  "SEMITONES", "ST", pageHeads, h, col0 + 3 * colW, r1);
        addKnob (id ("fine"),   "FINE",  "FINE",    "CT", pageHeads, h, col0 + 4 * colW, r1);
        addKnob (id ("level"),  "LEVEL", "LEVEL",   "%",  pageHeads, h, col0 + 5 * colW, r1);
        addKnob (id ("uni"),    "UNI",   "UNISON VOICES", "", pageHeads, h, col0 + 0 * colW, r2);
        addKnob (id ("detune"), "DETUN", "DETUNE",  "%",  pageHeads, h, col0 + 1 * colW, r2);
        addKnob (id ("curve"),  "CURVE", "DETUNE CURVE", "%", pageHeads, h, col0 + 2 * colW, r2);
        addKnob (id ("spread"), "SPRED", "STEREO SPREAD", "%", pageHeads, h, col0 + 3 * colW, r2);
        addKnob (id ("blend"),  "BLEND", "UNISON BLEND", "%", pageHeads, h, col0 + 4 * colW, r2);
        addKnob (id ("drift"),  "DRIFT", "DRIFT",   "%",  pageHeads, h, col0 + 5 * colW, r2);
        addKnob (id ("fm"),     "FM",    (juce::String ("TZ-FM FROM HEAD ") + romans[(h + 2) % 3]).toRawUTF8(), "%", pageHeads, h, col0 + 0 * colW, r3);
        addKnob (id ("ring"),   "RING",  (juce::String ("RING MOD WITH HEAD ") + romans[(h + 2) % 3]).toRawUTF8(), "%", pageHeads, h, col0 + 1 * colW, r3);
        addKnob (id ("char"),   "CHAR",  "CHARACTER (TOLERANCES)", "%", pageHeads, h, col0 + 2 * colW, r3);
    }

    // ---- MIX page
    addKnob (headId (0, "level"), "I",     "HEAD I LEVEL",   "%", pageMix, -1, col0 + 0 * colW, 62);
    addKnob (headId (1, "level"), "II",    "HEAD II LEVEL",  "%", pageMix, -1, col0 + 1 * colW, 62);
    addKnob (headId (2, "level"), "III",   "HEAD III LEVEL", "%", pageMix, -1, col0 + 2 * colW, 62);
    addKnob (subLevel,            "SUB",   "SUB LEVEL",      "%", pageMix, -1, col0 + 3 * colW, 62);
    addKnob (noiseLevel,          "NOISE", "NOISE LEVEL",    "%", pageMix, -1, col0 + 4 * colW, 62);
    addKnob (feedback,            "FDBK",  "FEEDBACK",       "%", pageMix, -1, col0 + 5 * colW, 62);
    addChoice (subOct,      "SUB",   { "-1", "-2" }, pageMix, -1, 206, 96);
    addChoice (subWave,     "WAVE",  { "SQR", "SIN" }, pageMix, -1, 256, 96);
    addChoice (subFilter,   "TO",    { "A", "B" }, pageMix, -1, 330, 96);
    addChoice (noiseColor,  "NOISE", { "WHT", "PNK", "BRN", "CRK" }, pageMix, -1, 206, 106);
    addChoice (noiseFilter, "TO",    { "A", "B" }, pageMix, -1, 330, 106);
    addKnob (glide,     "GLIDE", "GLIDE",        "",   pageMix, -1, col0 + 0 * colW, 118);
    addKnob (bendRange, "BEND",  "BEND RANGE",   "ST", pageMix, -1, col0 + 1 * colW, 118);
    addKnob (ampVel,    "VELO",  "VELOCITY > AMP", "%", pageMix, -1, col0 + 2 * colW, 118);
    addKnob (output,    "OUT",   "OUTPUT",       "DB", pageMix, -1, col0 + 5 * colW, 118);
    addChoice (mode, "MODE", { "POLY", "MONO", "LEGATO" }, pageMix, -1, 206, 154);
    addToggle (bypass, "BYPASS", "BYPASS", pageMix, -1, 206, 166);

    // ---- FILTER page
    addChoice (froute, "ROUTE", { "SERIAL", "PARALLEL", "SPLIT" }, pageFilter, -1, 206, 61);
    for (int f = 0; f < 2; ++f)
    {
        auto id = [f] (const char* k) { return filterId (f, k); };
        const int y0 = f == 0 ? 72 : 122;
        const juce::String ab = f == 0 ? "A" : "B";
        addToggle (id ("on"), f == 0 ? "A" : "B", ("FILTER " + ab).toRawUTF8(), pageFilter, -1, 206, y0);
        addChoice (id ("type"), "", { "L12", "L24", "LP", "BP", "HP", "NOT", "PK", "CMB", "FRM" }, pageFilter, -1, 222, y0);
        const int ky = y0 + 8, kw = 27;
        addKnob (id ("cutoff"), "CUT",   ("CUTOFF " + ab).toRawUTF8(),    "HZ", pageFilter, -1, col0 + 0 * kw, ky, kw);
        addKnob (id ("reso"),   "RES",   ("RESONANCE " + ab).toRawUTF8(), "%",  pageFilter, -1, col0 + 1 * kw, ky, kw);
        addKnob (id ("drive"),  "DRIVE", ("DRIVE " + ab).toRawUTF8(),     "%",  pageFilter, -1, col0 + 2 * kw, ky, kw);
        addKnob (id ("env"),    "ENV",   ("ENV AMOUNT " + ab).toRawUTF8(), "%", pageFilter, -1, col0 + 3 * kw, ky, kw);
        addKnob (id ("key"),    "KEY",   ("KEY TRACK " + ab).toRawUTF8(), "%",  pageFilter, -1, col0 + 4 * kw, ky, kw);
        addKnob (id ("vel"),    "VEL",   ("VELOCITY > CUTOFF " + ab).toRawUTF8(), "%", pageFilter, -1, col0 + 5 * kw, ky, kw);
        addKnob (id ("fm"),     "FM",    ("FILTER FM " + ab).toRawUTF8(), "%",  pageFilter, -1, col0 + 6 * kw, ky, kw);
        addChoice (id ("fmsrc"), "FM FROM HEAD", { "I", "II", "III" }, pageFilter, -1, 206, ky + 31);
    }
    addKnob (fbal, "BAL", "PARALLEL BALANCE A/B", "%", pageFilter, -1, col0 + 6 * 27, 170, 27);

    // ---- MOD page
    addKnob (ampA,   "ATK",  "AMP ATTACK",  "", pageMod, -1, col0 + 0 * colW, 68);
    addKnob (ampD,   "DEC",  "AMP DECAY",   "", pageMod, -1, col0 + 1 * colW, 68);
    addKnob (ampS,   "SUS",  "AMP SUSTAIN", "%", pageMod, -1, col0 + 2 * colW, 68);
    addKnob (ampR,   "REL",  "AMP RELEASE", "", pageMod, -1, col0 + 3 * colW, 68);
    addKnob (fenvA,  "ATK",  "FILTER ATTACK",  "", pageMod, -1, col0 + 0 * colW, 107);
    addKnob (fenvD,  "DEC",  "FILTER DECAY",   "", pageMod, -1, col0 + 1 * colW, 107);
    addKnob (fenvS,  "SUS",  "FILTER SUSTAIN", "%", pageMod, -1, col0 + 2 * colW, 107);
    addKnob (fenvR,  "REL",  "FILTER RELEASE", "", pageMod, -1, col0 + 3 * colW, 107);
    addChoice (lfoShape, "LFO", { "SIN", "TRI", "SAW", "SQR", "S-H" }, pageMod, -1, 206, 139);
    addKnob (lfoRate,  "RATE",  "LFO RATE",       "HZ", pageMod, -1, col0 + 0 * colW, 148);
    addKnob (lfoPitch, "PITCH", "LFO > PITCH",    "%",  pageMod, -1, col0 + 1 * colW, 148);
    addKnob (lfoCut,   "CUT",   "LFO > CUTOFF",   "%",  pageMod, -1, col0 + 2 * colW, 148);

    // head handles in the scene
    for (int h = 0; h < 3; ++h)
    {
        handles[(size_t) h] = std::make_unique<HeadHandle> (h, *p.apvts.getParameter (headId (h, "detune")), *p.apvts.getParameter (headId (h, "level")));
        handles[(size_t) h]->onSelect = [this] (int hh) { selectHead (hh); setPage (pageHeads); };
        headX[(size_t) h] = restX[h];
        headY[(size_t) h] = restY[h];
    }

    keyboard.lo = 36;
    keyboard.hi = 96;
    keyboard.bounds = { 4, 225, keyboard.preferredWidth(), KeyboardWidget::keyH + 2 };
    keyboard.isHeld = [this] (int n) { return proc.keyboardState.isNoteOnForChannels (0xffff, n); };

    for (auto& h : handles) addWidget (*h);
    addWidget (keyboard);
    addWidget (tabs);
    addWidget (presetSel);
    addWidget (headTabs);
    addWidget (severBtn);
    addWidget (regrowBtn);
    for (auto& e : entries) addWidget (*e.w);

    for (int h = 0; h < 3; ++h) severed[(size_t) h] = headParam (h, "sever") > 0.5f;
    for (int h = 0; h < 3; ++h) grow[(size_t) h] = severed[(size_t) h] ? 0.0f : 1.0f;
    lastOns = proc.meters.noteOns.load();

    buildBackground();
    for (int i = 0; i < 40; ++i) // dust in the air
    {
        auto& d = parts[(size_t) i];
        d.kind = 0; d.x = 10.0f + rnd() * 180.0f; d.y = 20.0f + rnd() * 175.0f; d.vx = (rnd() - 0.5f) * 3.0f; d.vy = (rnd() - 0.5f) * 2.0f;
        d.maxLife = d.life = 4.0f + rnd() * 6.0f;
    }

    selHead = juce::jlimit (0, 2, (int) p.apvts.state.getProperty ("head", 0));
    headTabs.index = selHead;
    setPage ((int) p.apvts.state.getProperty ("page", 0));

    splash.onSkip = [this] { proc.splashSound.stop(); };
    setModalLayer (&splash);
    if (p.splashPending)
    {
        p.splashPending = false;
        splash.start();
        p.splashSound.trigger();
    }
    onScaleChanged = [this] (int s) { proc.apvts.state.setProperty ("uiScale", s, nullptr); };
}

HydraEditor::~HydraEditor()
{
    if (splash.isActive()) proc.splashSound.stop();
}

float HydraEditor::param (const juce::String& id) const
{
    auto* r = proc.apvts.getRawParameterValue (id);
    return r != nullptr ? r->load() : 0.0f;
}

void HydraEditor::setPage (int pg)
{
    page = juce::jlimit (0, numPages - 1, pg);
    tabs.index = page;
    proc.apvts.state.setProperty ("page", page, nullptr);
    updateVisibility();
}

void HydraEditor::selectHead (int h)
{
    selHead = juce::jlimit (0, 2, h);
    headTabs.index = selHead;
    proc.apvts.state.setProperty ("head", selHead, nullptr);
    updateVisibility();
}

void HydraEditor::updateVisibility()
{
    for (auto& e : entries) e.w->visible = e.page == page && (e.head < 0 || e.head == selHead);
    headTabs.visible = severBtn.visible = regrowBtn.visible = page == pageHeads;
}

void HydraEditor::showPresetMenu()
{
    juce::PopupMenu menu;
    const auto& bank = presets::bank();
    const juce::String cur = proc.getPresetDisplayName();
    menu.addItem (1, "INIT", true, cur == "INIT");
    for (int b = 0; b < presets::bankNames.size(); ++b)
    {
        juce::PopupMenu sub;
        for (int i = 0; i < (int) bank.size(); ++i)
            if (bank[(size_t) i].bank == b) sub.addItem (i + 1, bank[(size_t) i].name, true, i == proc.getCurrentProgram() && cur == proc.getProgramName (i));
        menu.addSubMenu (presets::bankNames[b], sub);
    }
    const auto user = proc.getUserPresets();
    juce::PopupMenu userMenu;
    for (int i = 0; i < user.size(); ++i)
        userMenu.addItem (1000 + i, user[i].getFileNameWithoutExtension(), true, user[i].getFileNameWithoutExtension() == cur);
    if (user.isEmpty()) userMenu.addItem (999, "(none yet)", false);
    menu.addSeparator();
    menu.addSubMenu ("USER", userMenu);
    menu.addItem (900, "SAVE PRESET...");
    menu.addItem (901, "OPEN PRESET FOLDER");

    const auto sb = presetSel.bounds * getPixelScale();
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (sb)),
                        [safe = juce::Component::SafePointer<HydraEditor> (this), user] (int result)
                        {
                            if (safe == nullptr || result <= 0) return;
                            if (result <= presets::count()) safe->proc.setCurrentProgram (result - 1);
                            else if (result == 900) { safe->savePresetDialog(); return; }
                            else if (result == 901)
                            {
                                const auto dir = HydraProcessor::userPresetFolder();
                                dir.createDirectory();
                                dir.startAsProcess();
                                return;
                            }
                            else if (result >= 1000 && result - 1000 < user.size()) safe->proc.loadUserPreset (user[result - 1000]);
                            safe->presetSel.flashNow();
                        });
}

void HydraEditor::savePresetDialog()
{
    const auto dir = HydraProcessor::userPresetFolder();
    dir.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save Hydra preset", dir.getChildFile (proc.getPresetDisplayName() + ".hydra"), "*.hydra");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<HydraEditor> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f != juce::File() && safe->proc.saveUserPreset (f))
                              {
                                  safe->presetSel.flashNow();
                                  safe->setStatus ("SAVED " + f.getFileNameWithoutExtension());
                              }
                          });
}

void HydraEditor::advanceForTest (float seconds)
{
    constexpr float dt = 1.0f / 60.0f;
    for (float t = 0.0f; t < seconds - 1.0e-4f; t += dt)
    {
        time += dt;
        for (auto& h : handles) h->update (dt);
        keyboard.update (dt);
        tabs.update (dt); headTabs.update (dt); presetSel.update (dt); severBtn.update (dt); regrowBtn.update (dt);
        for (auto& e : entries) e.w->update (dt);
        tick (dt);
        if (splash.isActive()) splash.update (dt);
    }
}

float HydraEditor::rnd() noexcept
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return (float) (rngState >> 8) * (1.0f / 16777216.0f);
}

//==============================================================================
void HydraEditor::buildBackground()
{
    bg.assign ((size_t) (stageW * stageH), airC);
    air.assign ((size_t) (stageW * stageH), 0);
    for (int y = 0; y < stageH; ++y)
        for (int x = 0; x < stageW; ++x)
        {
            const size_t i = (size_t) (y * stageW + x);
            const int fy = floorY (x);
            const bool isFloor = y >= fy;
            const bool isCeil = y <= ceilY (x);
            const bool isWall = x <= wallL (y) || x >= wallR (y);
            // stalactites hanging from the ceiling
            bool stal = false;
            for (int s = 0; s < 9; ++s)
            {
                const int sx = 14 + s * 13 + (int) (hash (s, 7) % 6);
                if (sx > 124 && sx < 194) continue;
                const int len = 6 + (int) (hash (s, 3) % 14);
                const int top = ceilY (sx);
                const int dy = y - top;
                if (dy >= 0 && dy < len && std::abs (x - sx) <= (len - dy) / 5) stal = true;
            }
            if (isFloor)
            {
                const float n = hash01 (x / 2, y);
                RGB c = mix (floorA, floorB, n * 0.8f);
                if (y == fy) c = mix (c, rockC, 0.8f);
                if ((hash (x, y) & 63) == 0) c = 0x26252c; // pebbles
                bg[i] = c;
                air[i] = 2;
            }
            else if (isCeil || isWall || stal)
            {
                // layered rock: big blobs + grain + cracks
                const float n = 0.55f * hash01 (x / 6, y / 4) + 0.3f * hash01 (x / 3, y / 2) + 0.15f * hash01 (x, y);
                RGB c = mix (rockA, rockB, n);
                if (n > 0.72f) c = mix (c, rockC, 0.7f);
                if ((hash (x / 2, y) % 97) == 0) c = 0x050506;
                bg[i] = c;
            }
            else if (y < 24 && x > 128 && x < 192)
            {
                bg[i] = mix (sky, airC, (float) y / 24.0f); // the night outside the cave mouth
                air[i] = 1;
            }
            else
            {
                bg[i] = Canvas::bayer (x, y, 0.15f + 0.1f * std::sin ((float) x * 0.02f)) ? (RGB) 0x08080a : airC;
                air[i] = 1;
            }
        }
    // bones on the floor (from the ones who came before)
    auto bone = [&] (int x0, int y0, int len, bool skull)
    {
        for (int k = 0; k < len; ++k)
        {
            const int x = x0 + k, y = y0 - (k * 2) / std::max (1, len);
            if (x >= 0 && x < stageW && y >= 0 && y < stageH) bg[(size_t) (y * stageW + x)] = k == 0 || k == len - 1 ? 0x8f8877 : 0x6d675a;
        }
        if (skull)
        {
            const char* s[] = { ".###.", "#####", "#.#.#", "#####", ".#.#." };
            for (int j = 0; j < 5; ++j)
                for (int i = 0; i < 5; ++i)
                    if (s[j][i] == '#') bg[(size_t) ((y0 - 5 + j) * stageW + x0 + len + 2 + i)] = j == 2 ? (RGB) 0x5a5548 : (RGB) 0x8f8877;
        }
    };
    bone (22, floorY (22) + 3, 9, true);
    bone (150, floorY (150) + 4, 7, false);
    bone (162, floorY (162) + 6, 5, false);
}

juce::Point<float> HydraEditor::neckPoint (int h, float t) const
{
    const float hx = headX[(size_t) h], hy = headY[(size_t) h];
    const float dir = faceDir[(size_t) h];
    const juce::Point<float> p0 { baseX[h], baseY[h] };
    const juce::Point<float> p1 { baseX[h] + (float) (h - 1) * 10.0f, baseY[h] - 34.0f };
    const juce::Point<float> p2 { hx - dir * 16.0f + std::sin (swayPh[(size_t) h] * 0.7f) * sway[(size_t) h] * 1.5f, hy + 22.0f };
    const juce::Point<float> p3 { hx - dir * 1.0f, hy - 2.0f };
    const float u = 1.0f - t;
    return p0 * (u * u * u) + p1 * (3.0f * u * u * t) + p2 * (3.0f * u * t * t) + p3 * (t * t * t);
}

//==============================================================================
void HydraEditor::tick (float dt)
{
    auto& m = proc.meters;
    statusTime = std::max (0.0f, statusTime - dt);

    // output meter
    auto feed = [dt] (Meter& mt, float pk)
    {
        const float n = juce::jlimit (0.0f, 1.0f, (gainToDb (pk) + 48.0f) / 48.0f);
        mt.shown = n > mt.shown ? n : mt.shown + (n - mt.shown) * ease (dt, 6.0f);
        if (n >= mt.peak) { mt.peak = n; mt.hold = 1.0f; }
        else if ((mt.hold -= dt) < 0.0f) mt.peak = std::max (0.0f, mt.peak - dt * 0.5f);
    };
    feed (mL, m.outPeakL.exchange (0.0f));
    feed (mR, m.outPeakR.exchange (0.0f));

    const float envT = m.env.load (std::memory_order_relaxed);
    env += (envT - env) * ease (dt, envT > env ? 30.0f : 6.0f);
    const int active = m.active.load (std::memory_order_relaxed);

    // filter = light cone (base cutoff while silent)
    const float cA = active > 0 ? m.cutoffA.load() : param (params::filterId (0, "cutoff"));
    const float cB = active > 0 ? m.cutoffB.load() : param (params::filterId (1, "cutoff"));
    cutA += (std::log2 (std::max (cA, 20.0f)) - cutA) * ease (dt, 14.0f);
    cutB += (std::log2 (std::max (cB, 20.0f)) - cutB) * ease (dt, 14.0f);
    const float reso = param (params::filterId (0, "reso")) * 0.01f;
    flicker += ((rnd() - 0.5f) * 2.0f * reso * reso - flicker) * ease (dt, 25.0f);
    fbGlow += (std::min (1.0f, m.feedback.exchange (0.0f) * 2.0f) - fbGlow) * ease (dt, 10.0f);

    const uint32_t ons = m.noteOns.load (std::memory_order_relaxed);
    const bool newNote = ons != lastOns;
    lastOns = ons;

    // heads
    for (int h = 0; h < 3; ++h)
    {
        const size_t hs = (size_t) h;
        const bool sev = headParam (h, "sever") > 0.5f;
        if (sev != severed[hs])
        {
            if (sev) // the head falls
            {
                auto& f = fallen[hs];
                f = {};
                f.alive = true; f.alpha = 1.0f;
                f.x = headX[hs]; f.y = headY[hs]; f.vy = -40.0f;
                // lands beside the coil, on the side it faces
                f.vx = ((faceDir[hs] > 0.0f ? 172.0f : 24.0f) + (rnd() - 0.5f) * 10.0f - f.x) / 1.3f;
                f.dir = (int) faceDir[hs];
                f.shape = headParam (h, "shape"); f.pw = headParam (h, "pw") * 0.01f;
                for (int i = 0; i < 14; ++i)
                    for (auto& pt : parts)
                        if (pt.life <= 0.0f)
                        {
                            const auto np = neckPoint (h, 0.5f);
                            pt.kind = 2; pt.x = np.x; pt.y = np.y; pt.vx = (rnd() - 0.5f) * 60.0f; pt.vy = -30.0f - rnd() * 50.0f;
                            pt.maxLife = pt.life = 1.5f;
                            break;
                        }
            }
            else
            {
                grow[hs] = 0.0f;
                for (int i = 0; i < 18; ++i) // a burst of venom light where it grows back
                    for (auto& pt : parts)
                        if (pt.life <= 0.0f)
                        {
                            const auto np = neckPoint (h, 0.5f);
                            const float a = rnd() * 6.2831f, v = 20.0f + rnd() * 40.0f;
                            pt.kind = 1; pt.x = np.x; pt.y = np.y; pt.vx = std::cos (a) * v; pt.vy = std::sin (a) * v;
                            pt.maxLife = pt.life = 0.4f + rnd() * 0.4f;
                            break;
                        }
            }
            severed[hs] = sev;
        }
        grow[hs] += ((sev ? 0.0f : 1.0f) - grow[hs]) * ease (dt, sev ? 30.0f : 3.0f);
        if (! sev && fallen[hs].alive && grow[hs] > 0.3f) fallen[hs].alpha -= dt * 1.5f;
        if (fallen[hs].alpha <= 0.0f) fallen[hs].alive = false;

        // mouth = level in the mix (dB scale)
        const float lv = m.head[hs].exchange (0.0f);
        const float lvN = juce::jlimit (0.0f, 1.0f, (gainToDb (lv * 0.7f) + 42.0f) / 42.0f);
        level[hs] += (lvN - level[hs]) * ease (dt, lvN > level[hs] ? 25.0f : 7.0f);

        // sway = unison detune
        const float det = headParam (h, "detune") * 0.01f;
        const float uni = headParam (h, "uni");
        const float swayT = (uni > 1.5f ? 1.0f + det * 9.0f : 0.6f + det * 2.0f);
        sway[hs] += (swayT - sway[hs]) * ease (dt, 4.0f);
        swayPh[hs] += dt * (0.7f + det * (uni > 1.5f ? 3.5f : 1.0f)) * 2.0f;

        // sync: snaps shut in rhythm (faster when the slave is tuned higher)
        const bool sync = headParam (h, "sync") > 0.5f;
        const int mh = (h + 2) % 3;
        auto tune = [this] (int k) { return (float) ((juce::roundToInt (headParam (k, "oct")) - 3) * 12) + headParam (k, "semi") + headParam (k, "fine") * 0.01f; };
        if (sync) snapPh[hs] += dt * juce::jlimit (0.6f, 6.0f, 1.6f * std::exp2 ((tune (h) - tune (mh)) / 12.0f));

        // FM: the modulator bites the carrier's neck
        const float fm = headParam (h, "fm") * 0.01f;
        const bool biting = fm > 0.001f && ! severed[(size_t) mh] && grow[(size_t) mh] > 0.5f;
        biteAmt[(size_t) mh] += ((biting ? std::sqrt (fm) : 0.0f) - biteAmt[(size_t) mh]) * ease (dt, 4.0f);

        // tongue flicks now and then (and on new notes)
        tongueTimer[hs] -= dt;
        if (tongueTimer[hs] <= 0.0f || (newNote && rnd() < 0.3f)) { tongue[hs] = 1.0f; tongueTimer[hs] = 2.0f + rnd() * 5.0f; }
        tongue[hs] = std::max (0.0f, tongue[hs] - dt * 2.5f);
    }

    // head positions: rest + sway + bite lunge + FM shiver
    for (int h = 0; h < 3; ++h)
    {
        const size_t hs = (size_t) h;
        float x = restX[h] + std::sin (swayPh[hs]) * sway[hs] * 1.6f;
        float y = restY[h] + std::cos (swayPh[hs] * 0.77f + (float) h) * sway[hs] * 0.7f - level[hs] * 3.0f;
        float dir = h == 0 ? -1.0f : 1.0f;
        bitePh[hs] += dt * 6.2831f * 1.3f;
        if (biteAmt[hs] > 0.01f)
        {
            const int carrier = (h + 1) % 3;
            const juce::Point<float> rest { restX[carrier], restY[carrier] };
            const juce::Point<float> target { baseX[carrier] + (rest.x - baseX[carrier]) * 0.62f, baseY[carrier] + (rest.y - baseY[carrier]) * 0.62f - 4.0f };
            const float lunge = biteAmt[hs] * (0.45f + 0.15f * std::sin (bitePh[hs]));
            x += (target.x - x) * lunge;
            y += (target.y - y) * lunge;
            if (lunge > 0.2f) dir = target.x > x ? 1.0f : -1.0f;
        }
        const float fmIn = headParam (h, "fm") * 0.01f;
        if (fmIn > 0.0f && biteAmt[(size_t) ((h + 2) % 3)] > 0.05f) { x += (rnd() - 0.5f) * fmIn * 2.0f * env; y += (rnd() - 0.5f) * fmIn * 1.5f * env; }
        headX[hs] += (x - headX[hs]) * ease (dt, 12.0f);
        headY[hs] += (y - headY[hs]) * ease (dt, 12.0f);
        faceDir[hs] = dir;

        // jaw opening
        float open = 0.08f + 0.92f * level[hs];
        if (biteAmt[hs] > 0.05f) open = std::max (open * 0.6f, biteAmt[hs] * (0.5f + 0.5f * std::sin (bitePh[hs] * 1.0f + 1.5f)));
        if (headParam (h, "sync") > 0.5f && level[hs] > 0.05f && std::fmod (snapPh[hs], 1.0f) < 0.16f) open = 0.0f;
        mouth[hs] += (open - mouth[hs]) * ease (dt, open < mouth[hs] ? 40.0f : 14.0f);

        auto& hd = *handles[hs];
        const int L = 20;
        const int bx = (int) headX[hs] + (faceDir[hs] < 0 ? -L : 0);
        hd.bounds = { bx - 2, (int) headY[hs] - 11, L + 4, 18 };
        hd.visible = grow[hs] > 0.3f;
    }

    // particles
    glitterAcc += dt * (env * env * 70.0f + fbGlow * 20.0f);
    while (glitterAcc >= 1.0f)
    {
        glitterAcc -= 1.0f;
        for (auto& pt : parts)
            if (pt.life <= 0.0f)
            {
                pt.kind = 1;
                const float s = rnd();
                if (rnd() < 0.55f) // coil
                {
                    const float a = s * 6.2831f * 2.2f;
                    pt.x = 100.0f + std::cos (a) * (58.0f - 26.0f * s) + (rnd() - 0.5f) * 6.0f;
                    pt.y = 202.0f - 22.0f * s + std::sin (a) * (12.0f - 4.0f * s) - rnd() * 5.0f;
                }
                else
                {
                    const int h = (int) (rnd() * 2.999f);
                    if (grow[(size_t) h] < 0.5f) { pt.life = 0.0f; break; }
                    const auto np = neckPoint (h, rnd() * grow[(size_t) h]);
                    pt.x = np.x + (rnd() - 0.5f) * 5.0f; pt.y = np.y + (rnd() - 0.5f) * 5.0f;
                }
                pt.vx = pt.vy = 0.0f;
                pt.maxLife = pt.life = 0.12f + rnd() * 0.25f;
                break;
            }
    }
    dripAcc += dt * 0.6f;
    for (int h = 0; h < 3; ++h) if (severed[(size_t) h]) dripAcc += dt * 2.5f; // the stumps drip venom
    while (dripAcc >= 1.0f)
    {
        dripAcc -= 1.0f;
        for (auto& pt : parts)
            if (pt.life <= 0.0f)
            {
                int stump = -1;
                for (int h = 0; h < 3; ++h) if (severed[(size_t) h] && rnd() < 0.6f) stump = h;
                if (stump >= 0)
                {
                    const auto np = neckPoint (stump, 0.5f);
                    pt.kind = 2; pt.x = np.x + (rnd() - 0.5f) * 3.0f; pt.y = np.y + 2.0f;
                }
                else
                {
                    pt.kind = 3; pt.x = 10.0f + rnd() * 118.0f; pt.y = (float) ceilY ((int) pt.x) + 8.0f;
                }
                pt.vx = 0.0f; pt.vy = 0.0f;
                pt.maxLife = pt.life = 3.0f;
                break;
            }
    }
    for (auto& pt : parts)
    {
        if (pt.life <= 0.0f) continue;
        pt.life -= dt;
        if (pt.kind == 0)
        {
            pt.x += pt.vx * dt; pt.y += pt.vy * dt;
            pt.vx += (rnd() - 0.5f) * 4.0f * dt;
            pt.vy += (rnd() - 0.5f) * 4.0f * dt;
            if (pt.life <= 0.0f || pt.x < 8 || pt.x > 192 || pt.y < 16 || pt.y > 196)
            {
                pt.x = 20.0f + rnd() * 160.0f; pt.y = 20.0f + rnd() * 170.0f; pt.vx = (rnd() - 0.5f) * 3.0f; pt.vy = (rnd() - 0.5f) * 2.0f;
                pt.maxLife = pt.life = 4.0f + rnd() * 6.0f;
            }
        }
        else if (pt.kind == 1) { pt.x += pt.vx * dt; pt.y += pt.vy * dt; pt.vx *= 0.92f; pt.vy *= 0.92f; }
        else
        {
            pt.vy += 160.0f * dt;
            pt.x += pt.vx * dt; pt.y += pt.vy * dt;
            if (pt.y >= (float) floorY ((int) pt.x)) pt.life = 0.0f;
        }
    }

    // fallen heads
    for (auto& f : fallen)
    {
        if (! f.alive || f.landed) continue;
        f.vy += 220.0f * dt;
        f.x += f.vx * dt;
        f.y += f.vy * dt;
        f.x = juce::jlimit (16.0f, 170.0f, f.x);
        const float ground = (float) floorY ((int) f.x) - 2.0f;
        if (f.y >= ground)
        {
            f.y = ground;
            if (f.vy > 60.0f) { f.vy = -f.vy * 0.3f; f.vx *= 0.5f; }
            else f.landed = true;
        }
    }
}

//==============================================================================
void HydraEditor::paintScene (Canvas& c)
{
    c.clear (pal::voidC);
    for (int y = 0; y < stageH; ++y)
        for (int x = 0; x < stageW; ++x)
            c.set (x, y, bg[(size_t) (y * stageW + x)]);

    drawLight (c);
    drawTitle (c);
    drawCoil (c);
    drawFallen (c);
    // necks + heads: the middle head behind, the outer ones in front
    for (int h : { 1, 0, 2 })
    {
        drawNeck (c, h);
        const size_t hs = (size_t) h;
        drawTongue = tongue[hs];
        if (grow[hs] > 0.05f)
            drawHead (c, headX[hs], headY[hs], (int) faceDir[hs], headParam (h, "shape"), headParam (h, "pw") * 0.01f,
                      mouth[hs], 0.3f + 0.7f * level[hs], grow[hs], false, h == selHead && page == pageHeads);
    }
    drawParticles (c);

    // stage frame
    c.vline (stageW, 0, stageH - 1, pal::iron);
    drawPanel (c);
    drawDisplay (c);
    drawMeter (c);
}

void HydraEditor::drawLight (Canvas& c)
{
    // the cone from the cave mouth: its half angle is the cutoff, the bright rim the resonance
    auto halfAngle = [] (float log2Hz) { return juce::degreesToRadians (3.0f + 30.0f * juce::jlimit (0.0f, 1.0f, (log2Hz - std::log2 (30.0f)) / std::log2 (18000.0f / 30.0f))); };
    const bool onA = param (params::filterId (0, "on")) > 0.5f, onB = param (params::filterId (1, "on")) > 0.5f;
    const float main = onA ? cutA : (onB ? cutB : std::log2 (18000.0f));
    const float tanMain = std::tan (halfAngle (main));
    const float tanB = onA && onB ? std::tan (halfAngle (cutB)) : -1.0f;
    const float reso = param (params::filterId (onA ? 0 : 1, "reso")) * 0.01f;
    const float rim = 0.15f + reso * 0.85f * (0.75f + flicker * 1.5f);
    const float bright = 0.75f + 0.25f * env + flicker * 0.4f;
    const float ax = 64.0f - apexX, ay = 200.0f - apexY;
    const float al = std::sqrt (ax * ax + ay * ay);
    const float dx = ax / al, dy = ay / al;
    const RGB light = mix (pal::bone, hydrapal::venom, 0.35f);

    for (int y = 0; y < stageH; ++y)
        for (int x = 0; x < stageW; ++x)
        {
            const float vx = (float) x - apexX, vy = (float) y - apexY;
            const float along = std::max (vx * dx + vy * dy, 0.5f);
            const float across = std::abs (vx * dy - vy * dx);
            const float r = across / (along * tanMain);
            const uint8_t a = air[(size_t) (y * stageW + x)];
            const float surf = a == 1 ? 0.55f : (a == 2 ? 1.0f : 0.25f);
            float lvl = 0.0f;
            if (r < 1.0f)
            {
                lvl = (1.0f - r * r * r * r) * (1.0f - along / 300.0f) * 0.6f * bright * surf;
                if (r > 0.88f) lvl += rim * 0.55f * surf;
            }
            if (tanB > 0.0f)
            {
                const float rb = across / (along * tanB);
                if (rb > 0.93f && rb < 1.0f) lvl += 0.2f * surf * (0.6f + 0.4f * rim);
            }
            const float hd = std::hypot ((float) x - apexX, ((float) y - apexY) * 1.6f);
            if (hd < 34.0f) lvl += (1.0f - hd / 34.0f) * 0.35f * surf;
            if (lvl <= 0.0f) continue;
            // quantised and dithered (no smooth gradients)
            const float q = lvl * 4.0f;
            const int qi = (int) q;
            const int step = qi + (Canvas::bayer (x, y, q - (float) qi) ? 1 : 0);
            if (step > 0) c.add (x, y, light, (float) step * 0.085f);
        }
}

void HydraEditor::drawCoil (Canvas& c)
{
    // the body: a coil that rises in 2.2 turns from the floor to the necks
    const float breathe = env * 1.2f;
    auto drawSeg = [&] (float s)
    {
        const float a = s * 6.2831f * 2.2f;
        const float rx = 58.0f - 26.0f * s, ry = 12.0f - 4.0f * s;
        const float cx = 100.0f + std::cos (a) * rx;
        const float cy = 202.0f - 22.0f * s - breathe * s + std::sin (a) * ry;
        const float rad = std::min (9.0f - 3.0f * s, s / 0.06f * 9.0f);
        const int ir = (int) std::ceil (rad);
        for (int j = -ir; j <= ir; ++j)
            for (int i = -ir; i <= ir; ++i)
            {
                const float d2 = (float) (i * i + j * j);
                if (d2 > rad * rad) continue;
                const float shade = -((float) i * 0.35f + (float) j * 0.9f) / std::max (rad, 1.0f);
                RGB col = shade > 0.45f ? hydrapal::scaleHi : shade > -0.25f ? hydrapal::scaleMid : hydrapal::scaleDark;
                const int px0 = (int) cx + i, py0 = (int) cy + j;
                if (((px0 + py0 * 2) % 5 == 0) && shade > -0.6f) col = mix (col, hydrapal::scaleDark, 0.6f); // scale rows
                if (j > (int) (rad * 0.55f)) col = mix (col, hydrapal::belly, 0.25f);
                c.set (px0, py0, col);
            }
    };
    // back half first, then the front half
    for (int pass = 0; pass < 2; ++pass)
        for (int k = 0; k <= 260; ++k)
        {
            const float s = (float) k / 260.0f;
            const bool front = std::sin (s * 6.2831f * 2.2f) >= 0.0f;
            if (front == (pass == 1)) drawSeg (s);
        }
}

void HydraEditor::drawNeck (Canvas& c, int h)
{
    const size_t hs = (size_t) h;
    const float tEnd = severed[hs] ? 0.5f : 0.5f + 0.5f * grow[hs];
    const float ring = headParam (h, "ring") * 0.01f;
    const int steps = 70;
    for (int k = 0; k <= steps; ++k)
    {
        const float t = tEnd * (float) k / (float) steps;
        const auto p = neckPoint (h, t);
        const float rad = 6.2f - 2.6f * t;
        const int ir = (int) std::ceil (rad);
        for (int j = -ir; j <= ir; ++j)
            for (int i = -ir; i <= ir; ++i)
            {
                if ((float) (i * i + j * j) > rad * rad) continue;
                const float shade = ((float) i * 0.7f - (float) j * 0.6f) / std::max (rad, 1.0f); // lit from the upper right
                RGB col = shade > 0.4f ? hydrapal::scaleHi : shade > -0.35f ? hydrapal::scaleMid : hydrapal::scaleDark;
                if (k % 4 == 0 && std::abs (shade) < 0.5f) col = mix (col, hydrapal::scaleDark, 0.5f); // segments
                if ((float) i * faceDir[hs] < -rad * 0.45f) col = mix (col, hydrapal::belly, 0.35f);
                c.set ((int) p.x + i, (int) p.y + j, col);
            }
    }
    // stump: raw flesh ring
    if (grow[hs] < 0.15f)
    {
        const auto p = neckPoint (h, tEnd);
        c.disc ((int) p.x, (int) p.y, 3.0f, flesh);
        c.disc ((int) p.x, (int) p.y, 1.5f, hydrapal::venom);
    }
    // ring mod: a ring of venom wound around the neck
    if (ring > 0.01f && grow[hs] > 0.5f)
    {
        const auto p = neckPoint (h, 0.38f);
        const int dots = 4 + (int) (ring * 10.0f);
        for (int d = 0; d < dots; ++d)
        {
            const float a = time * (1.5f + ring * 3.0f) + (float) d / (float) dots * 6.2831f;
            const float sx = std::cos (a) * 7.5f, sy = std::sin (a) * 2.5f;
            if (sy < 0.0f && d % 2 == 1) continue; // behind the neck
            c.set ((int) (p.x + sx), (int) (p.y + sy), mix (hydrapal::venom, hydrapal::hot, 0.5f + 0.5f * std::sin (a * 3.0f)));
        }
    }
}

void HydraEditor::drawHead (Canvas& c, float hx, float hy, int dir, float shape, float pw, float open, float eye, float size, bool dead, bool selected)
{
    const int L = std::max (3, (int) std::lround (20.0f * size));
    const int x0 = (int) std::lround (hx), y0 = (int) std::lround (hy);
    const int flip = dead ? -1 : 1;
    shape = juce::jlimit (0.0f, 4.0f, shape);
    auto prof = [&] (int i, float un, int u) -> float
    {
        switch (i)
        {
            case 0: return 2.5f + 5.5f * std::sin (3.14159f * (0.12f + 0.8f * un));                      // dome
            case 1: return un < 0.3f ? 4.0f + 5.0f * (un / 0.3f) : 9.0f - 7.5f * ((un - 0.3f) / 0.7f);  // arrow
            case 2: return (un < 0.84f ? 2.5f + 6.5f * (un / 0.84f) : 2.0f) + ((u % 3 == 0 && un < 0.84f) ? 1.0f : 0.0f); // ramp + hook
            case 3: return un < juce::jlimit (0.1f, 0.95f, pw) ? 7.5f : 3.0f;                           // block = duty cycle
            default:
            {
                const float w = std::max (0.07f, pw * 0.25f);
                return 3.0f + ((un > 0.18f && un < 0.18f + w) ? 6.5f : 0.0f);                          // flat + one horn
            }
        }
    };
    auto top = [&] (float un, int u)
    {
        const int i = (int) shape;
        const float f = shape - (float) i;
        const float a = prof (i, un, u);
        return (i >= 4 ? a : a + (prof (i + 1, un, u) - a) * f) * (0.45f + 0.7f * size);
    };
    const float ang = open * 0.62f;
    const float tanA = std::tan (ang);
    const int hinge = (int) (3.0f * size);
    const int eyeU = (int) std::lround ((float) (L - 1) * 0.32f);

    for (int u = 0; u < L; ++u)
    {
        const float un = (float) u / (float) std::max (1, L - 1);
        const int px0 = x0 + dir * u;
        const int ht = std::max (1, (int) std::lround (top (un, u)));
        for (int j = 1; j <= ht; ++j)
        {
            RGB col = j == ht ? hydrapal::scaleHi : (j <= 1 ? hydrapal::belly : hydrapal::scaleMid);
            if (j > 1 && j < ht && ((u + j * 2) % 4 == 0)) col = hydrapal::scaleDark;
            c.set (px0, y0 - j * flip, col);
        }
        if (u == 0) for (int j = 1; j <= ht; ++j) c.set (px0, y0 - j * flip, hydrapal::scaleDark);
        const int d = u > hinge ? (int) std::lround ((float) (u - hinge) * tanA) : 0;
        for (int j = 0; j < d; ++j) c.set (px0, y0 + j * flip, j == 0 ? mix (hydrapal::gum, pal::voidC, 0.3f) : hydrapal::gum);
        if (d >= 2 && (u == L - 2 || u == L - 4)) { c.set (px0, y0, pal::bone); c.set (px0, y0 + flip, mix (pal::bone, hydrapal::venom, 0.4f)); } // fangs
        const int b = std::max (1, (int) std::lround (2.2f * size * (1.0f - 0.35f * un)));
        for (int j = 0; j < b; ++j) c.set (px0, y0 + (d + j) * flip, j == b - 1 ? hydrapal::scaleDark : hydrapal::scaleMid);
        if (u == eyeU)
        {
            const int ey = y0 - std::max (2, ht - 2) * flip;
            if (dead)
            {
                c.set (px0, ey, pal::smoke);
                c.set (px0 - 1, ey - 1, pal::smoke); c.set (px0 + 1, ey + 1, pal::smoke);
                c.set (px0 - 1, ey + 1, pal::smoke); c.set (px0 + 1, ey - 1, pal::smoke);
            }
            else
            {
                const RGB ec = mix (hydrapal::dim, hydrapal::venom, eye);
                c.set (px0, ey, ec);
                c.set (px0 + dir, ey, mix (ec, hydrapal::hot, eye * 0.8f));
                for (int j = -2; j <= 2; ++j)
                    for (int i = -2; i <= 2; ++i)
                        if (i * i + j * j <= 5) c.add (px0 + i, ey + j, hydrapal::venom, 0.12f * eye);
            }
        }
        if (u == L - 2) c.set (px0, y0 - std::max (1, ht - 1) * flip, hydrapal::scaleDark); // nostril
    }
    // forked tongue
    if (! dead && size > 0.9f && drawTongue > 0.0f && open < 0.5f)
    {
        const int tl = (int) (6.0f * std::sin (drawTongue * 3.14159f));
        const int tx = x0 + dir * L;
        for (int k = 0; k < tl; ++k) c.set (tx + dir * k, y0, pal::blood);
        if (tl > 3) { c.set (tx + dir * tl, y0 - 1, pal::blood); c.set (tx + dir * tl, y0 + 1, pal::blood); }
    }
    if (selected)
    {
        const int mx = x0 + dir * (L / 2);
        const int my = y0 - 14;
        const float bob = std::sin (time * 4.0f);
        c.hline (mx - 2, mx + 2, my + (int) bob, hydrapal::venom);
        c.hline (mx - 1, mx + 1, my + 1 + (int) bob, hydrapal::venom);
        c.set (mx, my + 2 + (int) bob, hydrapal::hot);
    }
}

void HydraEditor::drawFallen (Canvas& c)
{
    for (const auto& f : fallen)
    {
        if (! f.alive) continue;
        if (f.alpha < 1.0f)
        {
            // dissolve: draw into a scratch region would cost; skip pixels by dither instead
            if (! Canvas::bayer ((int) (time * 30.0f), 0, f.alpha)) continue;
        }
        drawHead (c, f.x, f.y - 8.0f, f.dir, f.shape, f.pw, 0.35f, 0.0f, 1.0f, true, false);
        if (f.landed) c.hline ((int) f.x - 3, (int) f.x + 3 * f.dir, (int) f.y + 1, hydrapal::dim); // venom puddle
    }
}

void HydraEditor::drawParticles (Canvas& c)
{
    for (const auto& pt : parts)
    {
        if (pt.life <= 0.0f) continue;
        const int x = (int) pt.x, y = (int) pt.y;
        const float a = pt.life / pt.maxLife;
        switch (pt.kind)
        {
            case 0: // dust in the light: visible where the cone is
            {
                if (! c.inside (x, y)) break;
                const RGB under = c.get (x, y);
                const float lum = (float) (r8 (under) + g8 (under) + b8 (under)) / 765.0f;
                if (lum > 0.08f) c.add (x, y, mix (pal::bone, hydrapal::venom, 0.3f), std::min (0.5f, lum * 1.6f) * std::min (1.0f, a * 3.0f));
                break;
            }
            case 1: c.set (x, y, mix (hydrapal::venom, hydrapal::hot, a)); if (a > 0.6f) { c.add (x + 1, y, hydrapal::venom, 0.3f); c.add (x - 1, y, hydrapal::venom, 0.3f); } break;
            case 2: c.set (x, y, hydrapal::venom); c.set (x, y - 1, mix (hydrapal::venom, hydrapal::dim, 0.5f)); break;
            default: c.set (x, y, 0x3a4a52); break; // water drop from the ceiling
        }
    }
}

void HydraEditor::drawTitle (Canvas& c)
{
    for (int g = 0; g < 5; ++g)
    {
        const int gx = titleX + g * 16;
        for (int j = 0; j < 9; ++j)
            for (int i = 0; titleGlyphs[g][j][i] != 0; ++i)
            {
                if (titleGlyphs[g][j][i] != '#') continue;
                const float down = (float) j / 9.0f;
                c.fillRect (gx + i * titleScale, titleY + j * titleScale, titleScale, titleScale, mix (pal::bone, pal::smoke, down * 0.6f));
                if (j + 1 >= 9 || titleGlyphs[g][j + 1][i] != '#')
                    c.hline (gx + i * titleScale, gx + i * titleScale + titleScale - 1, titleY + (j + 1) * titleScale, 0x101012);
            }
    }
    // the Y is a forked tongue: venom tips
    c.set (titleX + 16 + 1, titleY - 1, hydrapal::venom);
    c.set (titleX + 16 + 12, titleY - 1, hydrapal::venom);
    font::drawText (c, titleX, titleY + 22, "VIRTUAL ANALOG", pal::smoke);
}

//==============================================================================
void HydraEditor::drawPanel (Canvas& c)
{
    c.fillRect (panelX, 0, W - panelX, H, 0x09090b);
    c.vline (panelX, 0, stageH, pal::iron);
    c.hline (panelX, W - 1, 58, pal::iron);
    c.hline (0, W - 1, stageH, pal::iron);
    c.hline (panelX, W - 1, stageH - 2, mix (pal::iron, pal::voidC, 0.5f));

    auto label = [&] (int x, int y, const char* t) { font::drawText (c, x, y, t, mix (pal::smoke, hydrapal::venom, 0.25f)); };
    switch (page)
    {
        case pageHeads:
        {
            const int h = selHead, m = (h + 2) % 3;
            const juce::String src = romans[m];
            font::drawText (c, 206, 176, ("FM / RING / SYNC FROM HEAD " + src).toStdString(), pal::smoke);
            const auto seed = proc.getSeed (h);
            const float ch = headParam (h, "char") * 0.01f;
            const float tc = ch * 6.0f * sdsp::Hydra::tol (seed, 1, 0);
            const float tp = ch * 6.0f * sdsp::Hydra::tol (seed, 3, 0);
            font::drawText (c, 206, 186, ("SEED " + juce::String::toHexString ((int) (seed & 0xffff)).toUpperCase().paddedLeft ('0', 4)
                                         + "  TOL " + (tc >= 0 ? "+" : "") + juce::String (tc, 1) + " CT  PW " + (tp >= 0 ? "+" : "") + juce::String (tp, 1) + "%").toStdString(),
                           mix (pal::smoke, pal::ash, 0.3f));
            if (severed[(size_t) h]) font::drawText (c, 206, 198, "SEVERED - STILL MODULATES THE NEXT HEAD", pal::blood);
            break;
        }
        case pageMix:
            font::drawText (c, 260, 166, "PB", pal::ash);
            font::drawText (c, 272, 166, juce::String (proc.meters.bend.load() * param (params::bendRange), 1).toStdString(), pal::smoke);
            font::drawText (c, 300, 166, "MW", pal::ash);
            font::drawText (c, 312, 166, juce::String (juce::roundToInt (proc.meters.mod.load() * 100.0f)).toStdString(), pal::smoke);
            break;
        case pageFilter: break;
        case pageMod:
            label (206, 61, "AMP ENVELOPE");
            label (206, 100, "FILTER ENVELOPE");
            font::drawText (c, 306, 156, "PWM: PER HEAD", pal::ash);
            break;
        default: break;
    }

    // voices
    const int act = proc.meters.active.load();
    font::drawText (c, 206, 226, "VOICES", pal::ash);
    for (int v = 0; v < 8; ++v) c.fillRect (232 + v * 4, 226, 3, 5, v < act ? hydrapal::venom : hydrapal::dim);
    const int note = proc.meters.note.load();
    if (note >= 0 && act > 0) font::drawText (c, 268, 226, juce::MidiMessage::getMidiNoteName (note, true, true, 4).toUpperCase().toStdString(), pal::smoke);
}

void HydraEditor::drawDisplay (Canvas& c)
{
    c.fillRect (dispX, dispY, dispW, dispH, 0x0b0d08);
    c.rect (dispX - 1, dispY - 1, dispW + 2, dispH + 2, pal::iron);
    const int cy = dispY + dispH / 2;
    for (int x = dispX; x < dispX + dispW; x += 2) c.set (x, cy, 0x1a2010);

    auto plotWave = [&] (int x0, int w, int h, float shape, float pw, float amp, RGB col, int periods)
    {
        int lastY = 0;
        for (int i = 0; i < w; ++i)
        {
            const float ph = std::fmod ((float) i / (float) w * (float) periods, 1.0f);
            const float v = sdsp::Hydra::displayWave (shape, ph, pw) * amp;
            const int y = cy - (int) std::lround (v * (float) (h / 2 - 2));
            if (i > 0) c.line (x0 + i - 1, lastY, x0 + i, y, col);
            lastY = y;
        }
    };

    if (page == pageHeads)
    {
        const int h = selHead;
        if (severed[(size_t) h])
        {
            c.hline (dispX + 2, dispX + dispW - 3, cy, pal::blood);
            font::drawCentred (c, dispX + dispW / 2, cy - 9, "SEVERED", pal::blood);
        }
        else plotWave (dispX + 2, dispW - 4, dispH, headParam (h, "shape"), headParam (h, "pw") * 0.01f, 0.9f, hydrapal::venom, 3);
        font::drawText (c, dispX + 2, dispY + 2, (juce::String ("HEAD ") + romans[h]).toStdString(), pal::smoke);
        font::drawRight (c, dispX + dispW - 3, dispY + 2, params::shapeText (headParam (h, "shape")).toStdString(), pal::smoke);
    }
    else if (page == pageMix)
    {
        const int w = (dispW - 8) / 3;
        for (int h = 0; h < 3; ++h)
        {
            const float lv = severed[(size_t) h] ? 0.0f : headParam (h, "level") * 0.01f;
            plotWave (dispX + 2 + h * (w + 2), w, dispH, headParam (h, "shape"), headParam (h, "pw") * 0.01f, 0.15f + 0.8f * lv,
                      mix (hydrapal::dim, hydrapal::venom, 0.3f + 0.7f * level[(size_t) h]), 2);
            font::drawText (c, dispX + 3 + h * (w + 2), dispY + 2, romans[h], pal::smoke);
        }
    }
    else if (page == pageFilter)
    {
        // magnitude responses of A and B at their current cutoff (analog prototypes)
        auto response = [&] (int f, RGB col)
        {
            if (param (params::filterId (f, "on")) < 0.5f) return;
            const int type = juce::roundToInt (param (params::filterId (f, "type")));
            const float fc = std::exp2 (f == 0 ? cutA : cutB);
            const float reso = param (params::filterId (f, "reso")) * 0.01f;
            int lastY = 0;
            for (int i = 0; i < dispW - 4; ++i)
            {
                const float hz = 20.0f * std::pow (1000.0f, (float) i / (float) (dispW - 5));
                const std::complex<float> s (0.0f, hz / fc);
                std::complex<float> H;
                const float k = reso * 4.15f, q = 0.5f * std::pow (60.0f, reso), kk = 1.0f / q;
                const auto one = std::complex<float> (1.0f, 0.0f);
                switch (type)
                {
                    case 0: { auto a = (one + s) * (one + s); H = a / (a * a + k) * (1.0f + k * 0.55f); break; }
                    case 1: { auto a = (one + s) * (one + s); H = one / (a * a + k) * (1.0f + k * 0.55f); break; }
                    case 2: H = one / (s * s + kk * s + one); break;
                    case 3: H = s * std::sqrt (kk) / (s * s + kk * s + one); break;
                    case 4: H = s * s / (s * s + kk * s + one); break;
                    case 5: H = (s * s + one) / (s * s + kk * s + one); break;
                    case 6: H = one + 3.0f * kk * s / (s * s + kk * s + one); break;
                    case 7:
                    {
                        const float fb = 0.25f + 0.73f * reso;
                        const float ph = 6.2831f * hz / fc;
                        H = one / (one - fb * std::complex<float> (std::cos (ph), -std::sin (ph)));
                        H *= (1.0f - fb) * 1.2f;
                        break;
                    }
                    default:
                    {
                        const float pos = juce::jlimit (0.0f, 1.0f, std::log2 (fc / 100.0f) / std::log2 (80.0f)) * 4.0f;
                        static constexpr float F[5][3] = { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 280, 2250, 2950 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
                        const int i0 = std::min (3, (int) pos);
                        const float fr = pos - (float) i0;
                        H = {};
                        for (int b = 0; b < 3; ++b)
                        {
                            const float fb = F[i0][b] + (F[i0 + 1][b] - F[i0][b]) * fr;
                            const std::complex<float> sb (0.0f, hz / fb);
                            const float kb = 1.0f / ((4.0f + reso * 22.0f) * (1.0f + 0.3f * (float) b));
                            H += sb * kb / (sb * sb + kb * sb + one) * (b == 0 ? 1.0f : 0.5f) * 2.2f;
                        }
                        break;
                    }
                }
                const float db = juce::jlimit (-36.0f, 18.0f, 20.0f * std::log10 (std::max (std::abs (H), 1.0e-5f)));
                const int y = dispY + 3 + (int) std::lround ((18.0f - db) / 54.0f * (float) (dispH - 6));
                if (i > 0) c.line (dispX + 2 + i - 1, lastY, dispX + 2 + i, y, col);
                lastY = y;
            }
        };
        response (1, mix (hydrapal::dim, hydrapal::venom, 0.45f));
        response (0, hydrapal::venom);
        font::drawText (c, dispX + 2, dispY + 2, "A " + params::hzText (std::exp2 (cutA)).toStdString(), pal::smoke);
        if (param (params::filterId (1, "on")) > 0.5f)
            font::drawRight (c, dispX + dispW - 3, dispY + 2, "B " + params::hzText (std::exp2 (cutB)).toStdString(), pal::smoke);
    }
    else
    {
        // envelopes (time on a common log-ish axis) + LFO
        auto drawEnv = [&] (const char* a, const char* d, const char* s, const char* r, RGB col, int x0, int w)
        {
            const float at = param (a), dt = param (d), su = param (s) * 0.01f, rt = param (r);
            const float total = at + dt + 0.4f + rt;
            auto X = [&] (float t) { return x0 + (int) std::lround (std::sqrt (t / total) * (float) w); };
            auto Y = [&] (float v) { return dispY + dispH - 3 - (int) std::lround (v * (float) (dispH - 8)); };
            int lx = X (0.0f), ly = Y (0.0f);
            for (int i = 1; i <= 60; ++i)
            {
                const float t = total * (float) i / 60.0f;
                float v;
                if (t < at) v = t / at;
                else if (t < at + dt) v = su + (1.0f - su) * std::exp (-4.6f * (t - at) / dt);
                else if (t < at + dt + 0.4f) v = su;
                else v = su * std::exp (-4.6f * (t - at - dt - 0.4f) / rt);
                const int x = X (t), y = Y (v);
                c.line (lx, ly, x, y, col);
                lx = x; ly = y;
            }
        };
        drawEnv (params::ampA, params::ampD, params::ampS, params::ampR, hydrapal::venom, dispX + 2, 70);
        drawEnv (params::fenvA, params::fenvD, params::fenvS, params::fenvR, mix (hydrapal::dim, hydrapal::venom, 0.55f), dispX + 76, 70);
        // LFO
        const int lx0 = dispX + 152, lw = 38;
        const int shp = juce::roundToInt (param (params::lfoShape));
        int py = 0;
        for (int i = 0; i < lw; ++i)
        {
            const float ph = std::fmod ((float) i / (float) lw * 2.0f, 1.0f);
            float v = 0.0f;
            switch (shp)
            {
                case 1: v = 1.0f - 4.0f * std::abs (ph - 0.5f); break;
                case 2: v = 1.0f - 2.0f * ph; break;
                case 3: v = ph < 0.5f ? 1.0f : -1.0f; break;
                case 4: v = sdsp::Hydra::tol (7, (uint32_t) (i * 2 / lw * 2 + (int) (ph * 4.0f)), 1); break;
                default: v = std::sin (ph * 6.2831f); break;
            }
            const int y = cy - (int) std::lround (v * 11.0f);
            if (i > 0) c.line (lx0 + i - 1, py, lx0 + i, y, mix (pal::smoke, hydrapal::venom, 0.4f));
            py = y;
        }
        const float lv = proc.meters.lfo.load();
        c.fillRect (lx0 + lw + 1, cy - (int) std::lround (lv * 11.0f) - 1, 2, 2, hydrapal::hot);
        font::drawText (c, dispX + 2, dispY + 2, "AMP", pal::smoke);
        font::drawText (c, dispX + 76, dispY + 2, "FILTER", pal::smoke);
        font::drawText (c, lx0, dispY + 2, "LFO", pal::smoke);
    }
}

void HydraEditor::drawMeter (Canvas& c)
{
    const Meter* ms[2] = { &mL, &mR };
    for (int ch = 0; ch < 2; ++ch)
    {
        const Meter& mt = *ms[ch];
        const int y = meterY + ch * 4;
        const int peakSeg = (int) std::lround (mt.peak * meterSegs) - 1;
        for (int s = 0; s < meterSegs; ++s)
        {
            const float pos = (float) (s + 1) / (float) meterSegs;
            RGB col = pos > 0.92f ? pal::ember : mix (hydrapal::dim, hydrapal::venom, pos);
            if (pos > mt.shown + 0.001f) col = 0x121410;
            if (s == peakSeg && mt.peak > 0.02f) col = pal::bone;
            c.fillRect (meterX + s * 3, y, 2, 3, col);
        }
    }
    font::drawText (c, 312, meterY + 1, "OUT", pal::ash);
}

void HydraEditor::paintOverlay (Canvas& c)
{
    std::string txt;
    RGB col = pal::bone;
    if (auto* w = getActiveWidget())
        txt = w->getReadout().toUpperCase().toStdString();
    if (txt.empty() && statusTime > 0.0f)
    {
        txt = status.toStdString();
        col = mix (pal::smoke, hydrapal::venom, std::min (1.0f, statusTime));
    }
    if (txt.empty())
    {
        txt = param (params::bypass) > 0.5f ? "BYPASSED" : "DRAG A HEAD: X DETUNE  Y LEVEL";
        col = pal::smoke;
    }
    if (font::textWidth (txt) > W - 52) txt = txt.substr (0, (size_t) ((W - 52) / 4 - 2)) + "..";
    font::drawRight (c, W - 4, readoutY, txt, col);

    font::drawText (c, 4, readoutY, "BY N-", pal::smoke);
    font::drawText (c, 4 + 5 * 4, readoutY, "F", pal::blood);
    font::drawText (c, 4 + 6 * 4, readoutY, ".PRO", pal::smoke);
}
