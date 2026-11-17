#include "PluginEditor.h"

using namespace px;

namespace
{
// 7x9 title glyphs, drawn at 2x. The O is a rose window (accent).
const char* const gO[] = { "..###..", ".#.#.#.", "#..#..#", "#.###.#", "#######", "#.###.#", "#..#..#", ".#.#.#.", "..###.." };
const char* const gR[] = { "######.", "##...##", "##...##", "##...##", "######.", "##.##..", "##..##.", "##...##", "##...##" };
const char* const gG[] = { ".######", "##.....", "##.....", "##.....", "##..###", "##...##", "##...##", "##...##", ".######" };
const char* const gA[] = { "..###..", ".##.##.", "##...##", "##...##", "#######", "##...##", "##...##", "##...##", "##...##" };
const char* const gN[] = { "##...##", "###..##", "####.##", "##.####", "##..###", "##...##", "##...##", "##...##", "##...##" };
const char* const gU[] = { "##...##", "##...##", "##...##", "##...##", "##...##", "##...##", "##...##", "##...##", ".#####." };
const char* const gM[] = { "##...##", "###.###", "#######", "##.#.##", "##...##", "##...##", "##...##", "##...##", "##...##" };

struct TitleGlyph { const char* const* rows; int x; bool accent; };
constexpr TitleGlyph title[] = { { gO, 6, true }, { gR, 23, false }, { gG, 40, false }, { gA, 57, false },
                                 { gN, 74, false }, { gU, 91, false }, { gM, 108, false } };
constexpr int titleY = 4, titleScale = 2, glyphH = 9;

constexpr int panelX = 230, panelY = 67, panelW = 168, panelH = 146;
constexpr int dispX = 232, dispY = 14, dispW = 164, dispH = 48;
constexpr int readoutY = 241;
constexpr int kx0 = 232, kStep = 33;
constexpr int rowA = 95, rowB = 127, rowG = 161;
constexpr int meterX = 387, meterTop = 16, meterSegs = 14;

// drawbar labels (two short lines) and colours
const char* const barTop[9] = { "16'", "5", "8'", "4'", "2", "2'", "1", "1", "1'" };
const char* const barBot[9] = { "", "1/3", "", "", "2/3", "", "3/5", "1/3", "" };
constexpr BoneDrawbar::Kind barKind[9] = { BoneDrawbar::brown, BoneDrawbar::brown, BoneDrawbar::white, BoneDrawbar::white, BoneDrawbar::black,
                                           BoneDrawbar::white, BoneDrawbar::black, BoneDrawbar::black, BoneDrawbar::white };

// pedal tower pipes: x, width, top
struct TowerPipe { int x, w, top; };
constexpr TowerPipe towers[6] = { { 3, 6, 66 }, { 10, 7, 48 }, { 18, 6, 58 }, { 202, 6, 58 }, { 209, 7, 48 }, { 217, 6, 66 } };

const char* const vertebra[] = { ".###.", "#####", ".###.", "..#.." };
const char* const keystoneSkull[] = { "..#####..", ".#######.", "#########", "##..#..##", "##..#..##", "####.####", ".#######.", "..#.#.#.." };
const char* const frieze[] = { ".###.", "#.#.#", ".###.", ".#.#." };

uint32_t hash (int x, int y) noexcept
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float hash01 (int x, int y) noexcept { return (float) (hash (x, y) & 0xffffu) * (1.0f / 65535.0f); }

float gainToDb (float g) noexcept { return juce::Decibels::gainToDecibels (g, -100.0f); }

int pipeTopFor (int band) noexcept { return 148 - (int) std::lround (68.0f - (float) band * 2.15f); }
} // namespace

//==============================================================================
void OrganumEditor::Meter::feed (float norm, float v, float dt, float attack, float release) noexcept
{
    norm = juce::jlimit (0.0f, 1.0f, norm);
    shown += (norm - shown) * ease (dt, norm > shown ? attack : release);
    if (norm >= peak) { peak = norm; value = v; hold = 1.2f; }
    else if ((hold -= dt) < 0.0f)
    {
        peak = std::max (shown, peak - dt * 0.6f);
        if (peak <= shown + 0.001f) value = v;
    }
}

//==============================================================================
px::Knob& OrganumEditor::addKnob (const char* id, const char* shortName, const char* longName, const char* unit, int pg, int x, int y)
{
    auto k = std::make_unique<px::Knob> (*proc.apvts.getParameter (id), shortName, longName, unit, organpal::glow);
    k->bounds = { x, y, 32, 32 };
    k->hot = organpal::hot;
    k->unlit = organpal::dim;
    if (pg >= 0) pageWidgets[pg].push_back (k.get());
    knobs.push_back (std::move (k));
    return *knobs.back();
}

px::Choice& OrganumEditor::addChoice (std::unique_ptr<px::Choice>& slot, const char* id, const char* label, const juce::StringArray& names,
                                      int pg, int x, int y)
{
    slot = std::make_unique<px::Choice> (*proc.apvts.getParameter (id), label, names, organpal::glow);
    slot->bounds = { x, y, slot->getPreferredWidth(), 7 };
    slot->hot = organpal::hot;
    slot->dim = organpal::dim;
    pageWidgets[pg].push_back (slot.get());
    return *slot;
}

OrganumEditor::OrganumEditor (OrganumProcessor& p)
    : PixelEditor (p, W, H, (int) p.apvts.state.getProperty ("uiScale", 3)),
      proc (p),
      rose (*p.apvts.getParameter (params::rotor)),
      swellH (*p.apvts.getParameter (params::swell)),
      keys (p.keyboardState),
      bypass (*p.apvts.getParameter (params::bypass), "BYP", organpal::glow)
{
    using namespace params;
    auto& ap = p.apvts;
    rose.bounds      = { roseX - roseR, roseY - roseR, roseR * 2 + 1, roseR * 2 + 1 };
    swellH.bounds    = { caseX0, caseY0, caseX1 - caseX0, footY - caseY0 };
    keys.bounds      = { roseX - KeyboardWidget::whiteCount() * 5 / 2 - 2, keyY - 1, KeyboardWidget::whiteCount() * 5 + 3, 15 };
    keys.isHeld      = [this] (int k) { return keyHeld (k); };
    presetSel.bounds = { 244, 3, 136, 7 };
    bypass.bounds    = { 368, rowG + 10, 24, 5 };
    tabs.bounds      = { 232, 70, 150, 7 };
    tabs.tabs        = { "VOICE", "WHEEL", "PEDAL", "ROTOR" };
    tabs.onChange    = [this] (int t) { setPage (t); };

    for (int i = 0; i < 9; ++i)
    {
        bars[(size_t) i] = std::make_unique<BoneDrawbar> (*ap.getParameter (params::bars[i]), barKind[i], barLong[i], barRole[i], barTop[i], barBot[i]);
        const int cx = roseX + (i - 4) * barStep;
        bars[(size_t) i]->bounds = { cx - 8, railY, 17, 64 };
    }

    auto col = [] (int i) { return kx0 + i * kStep; };

    // VOICE
    addChoice (cVoicing, voicing, "VOICE", voicingNames, voicePage, 234, 84);
    addKnob (tune, "TUNE", "TUNE", "CT", voicePage, col (0), rowA);
    addKnob (params::celeste, "CELST", "CELESTE", "%", voicePage, col (1), rowA);
    chiffKnob = &addKnob (chiff, "CHIFF", "CHIFF", "%", voicePage, col (2), rowA);
    windKnob = &addKnob (params::wind, "WIND", "WIND", "%", voicePage, col (3), rowA);
    addKnob (velo, "VELO", "VELOCITY", "%", voicePage, col (4), rowA);
    addKnob (params::trem, "TREM", "TREMULANT", "%", voicePage, col (0), rowB);
    addKnob (tremrate, "T.HZ", "TREM RATE", "HZ", voicePage, col (1), rowB);
    spreadKnob = &addKnob (spread, "SPRD", "SPREAD", "%", voicePage, col (2), rowB);
    temperSel = std::make_unique<ParamStepper> (*ap.getParameter (temper), temperNames);
    temperSel->bounds = { 334, rowB + 14, 62, 7 };
    temperSel->onClick = [this] { showStepperMenu (*temperSel); };
    pageWidgets[voicePage].push_back (temperSel.get());

    // WHEEL: the scanner vibrato and the percussion
    addChoice (cVib, vibrato, "VIB", vibNames, wheelPage, 234, 84);
    addChoice (cPerc, params::perc, "PERC", percNames, wheelPage, 302, rowA + 3);
    addKnob (perclevel, "P.LVL", "PERC LEVEL", "%", wheelPage, col (0), rowA);
    addKnob (percdecay, "P.DEC", "PERC DECAY", "S", wheelPage, col (1), rowA);

    // PEDAL
    addChoice (cFeet, pedalfeet, "PEDAL", feetNames, pedalPage, 234, 84);
    addChoice (cPedMode, pedalmode, "MODE", pedalModeNames, pedalPage, 302, 84);
    addKnob (params::pedal, "LEVEL", "PEDAL LEVEL", "%", pedalPage, col (0), rowA);
    addKnob (split, "SPLIT", "SPLIT", "", pedalPage, col (1), rowA);

    // ROTOR
    addChoice (cRotor, rotor, "SPEED", rotorNames, rotorPage, 234, 84);
    addKnob (rotormix,  "MIX",   "ROTOR MIX",     "%", rotorPage, col (0), rowA);
    addKnob (rotorwide, "WIDTH", "ROTOR WIDTH",   "%", rotorPage, col (1), rowA);
    addKnob (inertia,   "INERT", "ROTOR INERTIA", "%", rotorPage, col (2), rowA);
    addKnob (tone,      "TONE",  "AMP TONE",      "%", rotorPage, col (3), rowA);

    // global
    addKnob (drive,  "DRIVE", "DRIVE",  "%",  -1, col (0), rowG);
    addKnob (params::swell, "SWELL", "SWELL", "%", -1, col (1), rowG);
    addKnob (params::nave,  "NAVE",  "NAVE",  "%", -1, col (2), rowG);
    addKnob (output, "OUT",   "OUTPUT", "DB", -1, col (3), rowG);

    presetSel.accent = organpal::glow;
    presetSel.getText = [this] { return proc.getPresetDisplayName() + (proc.isPresetModified() ? "*" : ""); };
    presetSel.onStep = [this] (int dir) { proc.setCurrentProgram ((proc.getCurrentProgram() + dir + presets::count) % presets::count); };
    presetSel.onClick = [this] { showPresetMenu(); };

    allWidgets = { &swellH, &rose, &keys, &presetSel, &bypass, &tabs };
    for (auto& b : bars) allWidgets.push_back (b.get());
    for (auto& k : knobs) allWidgets.push_back (k.get());
    for (px::Widget* w : { (px::Widget*) cVoicing.get(), (px::Widget*) cVib.get(), (px::Widget*) cPerc.get(), (px::Widget*) cFeet.get(),
                           (px::Widget*) cPedMode.get(), (px::Widget*) cRotor.get(), (px::Widget*) temperSel.get() })
        allWidgets.push_back (w);
    for (auto* w : allWidgets) addWidget (*w);
    setPage ((int) p.apvts.state.getProperty ("page", 0));

    // facade: lowest band in the middle, then alternating outwards
    const int mid = numPipes / 2;
    for (int b = 0; b < numPipes; ++b)
    {
        const int k = (b + 1) / 2;
        const int pos = b == 0 ? mid : (b % 2 == 1 ? mid - k : mid + k);
        posBand[(size_t) pos] = b;
        bandPos[(size_t) b] = pos;
    }
    for (auto& r : rings) r.age = 1.0f;

    // n-f.pro splash: once per plugin instance, the first time its editor opens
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

OrganumEditor::~OrganumEditor()
{
    if (splash.isActive()) proc.splashSound.stop();
}

void OrganumEditor::setPage (int pg)
{
    page = juce::jlimit (0, numPages - 1, pg);
    tabs.index = page;
    for (int i = 0; i < numPages; ++i)
        for (auto* w : pageWidgets[i]) w->visible = i == page;
    proc.apvts.state.setProperty ("page", page, nullptr);
}

void OrganumEditor::showPresetMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("FACTORY");
    for (int i = 0; i < presets::count; ++i)
        menu.addItem (i + 1, presets::factory[i].name, true, i == proc.getCurrentProgram() && proc.getPresetDisplayName() == presets::factory[i].name);

    const auto user = proc.getUserPresets();
    juce::PopupMenu userMenu;
    for (int i = 0; i < user.size(); ++i)
        userMenu.addItem (1000 + i, user[i].getFileNameWithoutExtension(), true, user[i].getFileNameWithoutExtension() == proc.getPresetDisplayName());
    if (user.isEmpty()) userMenu.addItem (999, "(none yet)", false);
    menu.addSeparator();
    menu.addSubMenu ("USER", userMenu);
    menu.addItem (900, "SAVE PRESET...");
    menu.addItem (901, "OPEN PRESET FOLDER");

    const auto sb = presetSel.bounds * getPixelScale();
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (sb)),
                        [safe = juce::Component::SafePointer<OrganumEditor> (this), user] (int result)
                        {
                            if (safe == nullptr || result <= 0) return;
                            if (result <= presets::count) safe->proc.setCurrentProgram (result - 1);
                            else if (result == 900) { safe->savePresetDialog(); return; }
                            else if (result == 901)
                            {
                                const auto dir = OrganumProcessor::userPresetFolder();
                                dir.createDirectory();
                                dir.startAsProcess();
                                return;
                            }
                            else if (result >= 1000 && result - 1000 < user.size()) safe->proc.loadUserPreset (user[result - 1000]);
                            safe->presetSel.flashNow();
                        });
}

void OrganumEditor::savePresetDialog()
{
    const auto dir = OrganumProcessor::userPresetFolder();
    dir.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save Organum preset", dir.getChildFile (proc.getPresetDisplayName() + ".organum"), "*.organum");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<OrganumEditor> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f != juce::File() && safe->proc.saveUserPreset (f)) safe->presetSel.flashNow();
                          });
}

void OrganumEditor::showStepperMenu (ParamStepper& st)
{
    juce::PopupMenu menu;
    const auto& items = st.getItems();
    for (int i = 0; i < items.size(); ++i) menu.addItem (i + 1, items[i], true, i == st.getIndex());
    const auto sb = st.bounds * getPixelScale();
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (sb)),
                        [safe = juce::Component::SafePointer<OrganumEditor> (this)] (int result)
                        {
                            if (safe != nullptr && result > 0) safe->temperSel->choose (result - 1);
                        });
}

void OrganumEditor::updateAll (float dt)
{
    for (auto* w : allWidgets) w->update (dt);
}

void OrganumEditor::advanceForTest (float seconds)
{
    constexpr float dt = 1.0f / 60.0f;
    for (float t = 0.0f; t < seconds; t += dt)
    {
        time += dt;
        updateAll (dt);
        tick (dt);
        if (splash.isActive()) splash.update (dt);
    }
}

float OrganumEditor::rnd() noexcept
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return (float) (rngState >> 8) * (1.0f / 16777216.0f);
}

bool OrganumEditor::keyHeld (int k) const noexcept
{
    const uint64_t lo = proc.meters.keysLo.load (std::memory_order_relaxed), hi = proc.meters.keysHi.load (std::memory_order_relaxed);
    return k < 64 ? ((lo >> k) & 1u) != 0 : ((hi >> (k - 64)) & 1u) != 0;
}

float OrganumEditor::beamX (int y) const noexcept
{
    const float t = (float) (y - roseY) / (float) (footY - roseY);
    return (float) roseX + std::sin (6.2831853f * hornA) * rotorMix * t * 60.0f + vib * 1.5f;
}

void OrganumEditor::spawnDust (float x, float y, float vx, float vy, float life, int kind)
{
    auto& d = dust[(size_t) dustNext];
    dustNext = (dustNext + 1) % (int) dust.size();
    d.x = x; d.y = y; d.vx = vx; d.vy = vy; d.kind = kind;
    d.life = d.maxLife = life;
    d.big = kind == 0 && rnd() < 0.35f;
}

//==============================================================================
void OrganumEditor::tick (float dt)
{
    auto& ap = proc.apvts;
    auto& m = proc.meters;
    const auto rl = std::memory_order_relaxed;
    auto follow = [dt] (float& v, float target, float speed) { v += (target - v) * ease (dt, speed); };
    ++frameNo;

    // controls that mean something else on the tonewheel
    const int voicing = cVoicing->getIndex();
    if (voicing != lastVoicing)
    {
        lastVoicing = voicing;
        const bool wheel = voicing == 1;
        chiffKnob->setLabels (wheel ? "CLICK" : "CHIFF", wheel ? "KEY CLICK" : "CHIFF");
        windKnob->setLabels (wheel ? "LEAK" : "WIND", wheel ? "LEAKAGE" : "WIND");
        spreadKnob->enabled = ! wheel;
    }
    const bool splitMode = ap.getRawParameterValue (params::pedalmode)->load() > 0.5f;
    keys.splitKey = splitMode ? juce::roundToInt (ap.getRawParameterValue (params::split)->load()) : -1;
    keys.pedalKey = ap.getRawParameterValue (params::pedal)->load() > 0.5f ? m.pedalNote.load (rl) : -1;

    prevLvl = lvl;
    for (int b = 0; b < numPipes; ++b)
    {
        const float db = gainToDb (m.pipe[(size_t) b].exchange (0.0f));
        const float target = juce::jlimit (0.0f, 1.0f, (db + 46.0f) / 38.0f);
        lvl[(size_t) b] += (target - lvl[(size_t) b]) * ease (dt, target > lvl[(size_t) b] ? 30.0f : 5.0f);
    }
    {
        const float db = gainToDb (m.pedal.exchange (0.0f));
        const float target = juce::jlimit (0.0f, 1.0f, (db + 40.0f) / 32.0f);
        pedalLvl += (target - pedalLvl) * ease (dt, target > pedalLvl ? 12.0f : 3.0f);
    }
    follow (grit, juce::jlimit (0.0f, 1.0f, std::sqrt (m.grit.exchange (0.0f)) * 1.6f), 10.0f);
    hornA = m.hornAngle.load (rl);
    drumA = m.drumAngle.load (rl);
    follow (hornHz, m.hornHz.load (rl), 8.0f);
    follow (drumHz, m.drumHz.load (rl), 8.0f);
    follow (perc, m.perc.load (rl), 20.0f);
    trem = m.trem.load (rl);
    vib = m.vib.load (rl);
    follow (sag, m.sag.load (rl), 6.0f);
    follow (swellShown, (m.swell.load (rl) - 0.16f) / 0.84f, 10.0f);
    follow (activity, m.activity.load (rl), 8.0f);
    follow (pedalEnv, m.pedalEnv.load (rl), 10.0f);
    follow (celeste, ap.getRawParameterValue (params::celeste)->load() * 0.01f, 8.0f);
    follow (nave, ap.getRawParameterValue (params::nave)->load() * 0.01f, 8.0f);
    follow (rotorMix, ap.getRawParameterValue (params::rotormix)->load() * 0.01f, 8.0f);
    follow (wind, ap.getRawParameterValue (params::wind)->load() * 0.01f, 8.0f);
    {
        const float pk = m.outPeak.exchange (0.0f);
        const float db = gainToDb (pk);
        mOut.feed ((db + 48.0f) / 48.0f, db, dt, 30.0f, 6.0f);
    }
    follow (keystone, mOut.shown, mOut.shown > keystone ? 20.0f : 3.0f);

    // drawbar joints glow with the band their rank lands in (for a middle C)
    for (int i = 0; i < 9; ++i)
    {
        const float hz = 261.6f * sdsp::Organ::barRatio[i];
        const int b = juce::jlimit (0, numPipes - 1, (int) std::lround (3.0f * std::log2 (hz / sdsp::Organ::pipeLoHz)));
        const float on = bars[(size_t) i]->getShown() > 0.05f ? 1.0f : 0.0f;
        bars[(size_t) i]->lit = on * activity * std::max (lvl[(size_t) b], 0.4f * activity);
    }

    // 32' pedal (and loud 16') rattles the pipes
    const bool feet32 = ap.getRawParameterValue (params::pedalfeet)->load() > 0.5f;
    follow (shake, pedalLvl * (feet32 ? 1.0f : 0.35f), 6.0f);

    // candle flames: flicker, lean with the rotor's draught, gutter with the wind, breathe with trem / vibrato
    const float swirl = rotorMix * (hornHz / 6.7f);
    for (int i = 0; i < 2; ++i)
    {
        auto& f = flames[(size_t) i];
        f.timer -= dt;
        if (f.timer <= 0.0f)
        {
            f.target = rnd() * (0.3f + 0.7f * wind) + 0.4f * swirl * rnd() + 0.3f * std::max (0.0f, trem);
            f.timer = 0.05f + rnd() * (0.15f - 0.08f * wind);
        }
        follow (f.flick, f.target, 18.0f);
        const float draught = std::sin (6.2831853f * drumA + (float) i * 1.7f) * swirl * 2.5f + (rnd() - 0.5f) * wind * 0.8f + vib * 0.6f;
        follow (f.lean, draught, 6.0f);
    }

    // dust: from the mouth and the top of every sounding pipe; a fresh note (chiff) puffs a ring
    const float chiffP = ap.getRawParameterValue (params::chiff)->load() * 0.01f;
    const float life0 = 1.3f + nave * 2.4f;
    const float pulse = 1.0f + 1.5f * std::max (0.0f, trem) + 0.6f * std::abs (vib);
    for (int b = 0; b < numPipes; ++b)
    {
        const float l = lvl[(size_t) b];
        const int pos = bandPos[(size_t) b];
        const float x = (float) (pipeX0 + pos * pipeStep) + 2.0f;
        const int top = pipeTopFor (b);
        const float mouthY = (float) (footY - 11);
        follow (puff[(size_t) b], 0.0f, 5.0f);
        if (l - prevLvl[(size_t) b] > 0.12f)
        {
            puff[(size_t) b] = 1.0f;
            auto& r = rings[(size_t) ringNext];
            ringNext = (ringNext + 1) % (int) rings.size();
            r.x = x; r.y = mouthY + 1.0f; r.age = 0.0f; r.strength = 0.4f + 0.6f * chiffP;
            const int n = 2 + (int) (chiffP * 7.0f);
            for (int k = 0; k < n; ++k)
                spawnDust (x, mouthY + 1.0f, (rnd() - 0.5f) * 40.0f, -6.0f - rnd() * 16.0f, life0 * (0.6f + 0.5f * rnd()), grit > 0.4f && rnd() < grit * 0.5f ? 1 : 0);
        }
        auto& acc = spawnAcc[(size_t) b];
        acc += dt * l * l * 40.0f * pulse;
        while (acc >= 1.0f)
        {
            acc -= 1.0f;
            const bool atTop = rnd() < 0.6f;
            const int kind = grit > 0.25f && rnd() < grit * 0.6f ? (rnd() < 0.25f ? 2 : 1) : 0;
            if (atTop) spawnDust (x + (rnd() - 0.5f) * 3.0f, (float) top, (rnd() - 0.5f) * 8.0f, -10.0f - rnd() * 14.0f * l, life0 * (0.7f + 0.6f * rnd()), kind);
            else       spawnDust (x + (rnd() - 0.5f) * 2.0f, mouthY + 1.0f, (rnd() - 0.5f) * 26.0f, -3.0f - rnd() * 8.0f, life0 * (0.6f + 0.5f * rnd()), kind);
        }
    }
    // pedal towers
    {
        auto& acc = spawnAcc[(size_t) numPipes];
        acc += dt * pedalLvl * pedalLvl * 30.0f;
        while (acc >= 1.0f)
        {
            acc -= 1.0f;
            const auto& tp = towers[(int) (rnd() * 5.99f)];
            spawnDust ((float) tp.x + (float) tp.w * 0.5f + (rnd() - 0.5f) * 3.0f, (float) tp.top, (rnd() - 0.5f) * 6.0f, -5.0f - rnd() * 10.0f,
                       life0 * (1.0f + 0.6f * rnd()), 0);
        }
    }
    // ambient motes in the nave
    {
        auto& acc = spawnAcc[(size_t) numPipes + 1];
        acc += dt * (1.0f + 3.0f * nave);
        while (acc >= 1.0f)
        {
            acc -= 1.0f;
            spawnDust (rnd() * (float) stageW, 30.0f + rnd() * 110.0f, (rnd() - 0.5f) * 3.0f, (rnd() - 0.5f) * 2.0f, 3.0f + rnd() * 4.0f, 3);
        }
    }

    // move: dust rises and slows, the rotor stirs it (faster rotor = wilder swirl), then it settles
    for (auto& d : dust)
    {
        if (d.life <= 0.0f) continue;
        d.life -= dt;
        const float age = 1.0f - d.life / d.maxLife;
        d.vx *= std::exp (-1.4f * dt);
        d.vy *= std::exp (-1.1f * dt);
        d.vy += (age > 0.5f ? 3.0f : -1.0f) * dt * (d.kind == 1 ? 2.0f : 1.0f);
        d.vx += std::sin (6.2831853f * drumA + d.y * 0.12f) * 70.0f * swirl * dt;
        d.vx += std::sin (time * 0.37f + d.y * 0.05f) * 1.5f * dt;
        d.x += d.vx * dt;
        d.y += d.vy * dt;
        if (d.x < -3.0f || d.x > (float) stageW + 2.0f || d.y < 0.0f || d.y > (float) footY + 4.0f) d.life = 0.0f;
    }
    for (auto& r : rings) if (r.age < 1.0f) r.age += dt * 1.8f;
}

//==============================================================================
void OrganumEditor::paintScene (Canvas& c)
{
    c.clear (pal::voidC);
    drawNave (c);
    drawBeams (c);
    drawSwellBox (c);
    drawCase (c);
    drawRose (c);
    drawKeystone (c);
    drawPipes (c);
    drawLedge (c);
    drawRings (c);
    drawDust (c);
    drawConsole (c);
    drawCandles (c);
    drawTitle (c);

    drawPanel (c);
    drawRotorView (c);
    drawMeter (c);
    drawInfo (c);
}

void OrganumEditor::paintOverlay (Canvas& c)
{
    std::string txt;
    RGB col = pal::bone;
    if (auto* w = getActiveWidget())
        txt = w->getReadout().toUpperCase().toStdString();
    if (txt.empty())
    {
        txt = bypass.isOn() ? "SILENCED" : "PULL THE BONES - CLICK THE ROSE - DRAG THE PIPES";
        col = pal::smoke;
    }
    font::drawRight (c, W - 4, readoutY, txt, col);

    // signature
    font::drawText (c, 4, readoutY, "BY N-", pal::smoke);
    font::drawText (c, 4 + 5 * 4, readoutY, "F", pal::blood);
    font::drawText (c, 4 + 6 * 4, readoutY, ".PRO", pal::smoke);
}

//==============================================================================
void OrganumEditor::drawNave (Canvas& c)
{
    // a pointed gothic arch around the organ, a second rib, faint vault haze lit by the window
    const float L = 0.25f + 0.75f * activity;
    auto arch = [&] (int inset, RGB col, float density)
    {
        const int x0 = 26 + inset, x1 = 200 - inset, spring = 78, apexY = 22 + inset;
        for (int y = spring; y < footY; ++y) { c.dither (x0, y, col, density); c.dither (x1, y, col, density); }
        const float half = (float) (x1 - x0) * 0.5f;
        const float h = (float) (spring - apexY);
        const float r = (half * half + h * h) / (2.0f * half); // radius through the spring point and the apex
        for (int y = apexY; y <= spring; ++y)
        {
            const float dy = (float) (spring - y);
            const float dx = std::sqrt (std::max (0.0f, r * r - dy * dy));
            c.dither (x0 + (int) std::lround (r - dx), y, col, density);
            c.dither (x1 - (int) std::lround (r - dx), y, col, density);
        }
    };
    arch (0, pal::ash, 0.85f);
    arch (3, pal::iron, 0.6f);
    // vault haze, lit by the window and thickened by the nave reverb
    for (int y = 14; y < 120; ++y)
        for (int x = 0; x < stageW; ++x)
        {
            const float dx = (float) (x - roseX), dy = (float) (y - roseY);
            const float d = std::sqrt (dx * dx + dy * dy * 1.4f);
            const float v = (1.0f - d / 110.0f) * (0.08f + 0.22f * nave) * L;
            if (v > 0.0f) c.dither (x, y, organpal::deep, v * 3.0f);
            if (v > 0.06f) c.dither (x, y, organpal::dim, (v - 0.06f) * 1.5f);
        }
    // cobwebs in the corners between the arch and the case
    for (int side = 0; side < 2; ++side)
    {
        const int ax = side == 0 ? caseX0 - 6 : caseX1 + 6, ay = caseY0 - 5, dir = side == 0 ? -1 : 1;
        for (int t = 0; t < 4; ++t)
        {
            const float ang = 1.5707963f * (float) t / 3.0f;
            const int ex = ax + dir * (int) std::lround (std::sin (ang) * 13.0f), ey = ay - (int) std::lround (std::cos (ang) * 13.0f);
            for (int s = 0; s <= 13; ++s)
                c.dither (ax + (ex - ax) * s / 13, ay + (ey - ay) * s / 13, pal::ash, 0.55f);
        }
        for (int r : { 5, 9, 12 })
            for (int a = 0; a <= 12; ++a)
            {
                const float ang = 1.5707963f * (float) a / 12.0f;
                const float sag2 = std::sin (ang * 4.0f) * 1.0f; // threads hang between the spokes
                c.dither (ax + dir * (int) std::lround (std::sin (ang) * ((float) r - sag2)), ay - (int) std::lround (std::cos (ang) * ((float) r - sag2)),
                          pal::ash, 0.35f);
            }
    }
    // floor
    for (int x = 0; x < stageW; ++x) c.set (x, footY + 6, 0x0b0b0e);
}

void OrganumEditor::drawCase (Canvas& c)
{
    // pilasters of stacked vertebrae left and right of the swell box
    for (int side = 0; side < 2; ++side)
    {
        const int x0 = side == 0 ? caseX0 - 6 : caseX1 + 1;
        int j = 0;
        for (int y = caseY0 - 1; y + 4 <= footY; y += 4, ++j)
            for (int r = 0; r < 4; ++r)
                for (int i = 0; i < 5; ++i)
                {
                    if (vertebra[r][i] != '#') continue;
                    RGB col = i <= 1 ? organpal::boneMid : i >= 4 ? (RGB) 0x2c2925 : organpal::boneDark;
                    if (r == 0 && i >= 1 && i <= 3) col = mix (col, organpal::boneMid, 0.5f);
                    col = mix (col, pal::voidC, 0.25f + 0.1f * (float) (j % 2));
                    c.set (x0 + i, y + r, col);
                }
    }
    // cornice: a bone moulding across the top of the case
    const int cx0 = caseX0 - 7, cx1 = caseX1 + 7;
    for (int x = cx0; x <= cx1; ++x)
    {
        c.set (x, caseY0 - 4, organpal::boneDark);
        c.set (x, caseY0 - 3, (x % 3 == 0) ? organpal::boneHi : organpal::boneMid);
        c.set (x, caseY0 - 2, (x % 3 == 0) ? (RGB) 0x2c2925 : organpal::boneDark);
        c.set (x, caseY0 - 1, pal::iron);
    }
}

void OrganumEditor::drawRose (Canvas& c)
{
    const float L = juce::jlimit (0.0f, 1.0f, 0.22f + 0.78f * activity + 0.25f * rose.getGlow());
    const float drumRad = 6.2831853f * drumA, hornRad = -6.2831853f * hornA;
    const float blurD = std::min (0.39f, drumHz * 0.07f), blurH = std::min (0.7f, hornHz * 0.1f);
    for (int y = -roseR - 2; y <= roseR + 2; ++y)
        for (int x = -roseR - 2; x <= roseR + 2; ++x)
        {
            const float d = std::sqrt ((float) (x * x + y * y));
            const float ang = std::atan2 ((float) y, (float) x);
            const int px = roseX + x, py = roseY + y;
            // scalloped outer edge: twelve stone lobes
            if (d > (float) roseR + 0.6f)
            {
                if (d < (float) roseR + 2.2f && std::cos (12.0f * ang) > 0.35f)
                    c.set (px, py, (x + y) < 0 ? organpal::boneDark : (RGB) 0x2a2722);
                continue;
            }
            if (d > (float) roseR - 2.2f)
            {
                // stone (bone) ring with light from the upper left
                const RGB col = (x + y) < -6 ? organpal::boneMid : (x + y) > 6 ? (RGB) 0x2a2722 : organpal::boneDark;
                c.set (px, py, mix (col, pal::voidC, 0.2f));
                continue;
            }
            // outer tracery: 8 spokes turning with the drum
            bool trac = false;
            float blurA = 0.0f;
            if (d > 6.0f)
            {
                float a = std::fmod (ang - drumRad, 0.7853982f);
                if (a < 0.0f) a += 0.7853982f;
                const float ad = std::min (a, 0.7853982f - a);
                if (ad * d < 0.75f) trac = true;
                else if (ad < blurD) blurA = 0.6f * (1.0f - ad / blurD);
                if (std::abs (d - 11.5f) < 0.6f) trac = true; // middle ring
            }
            else if (std::abs (d - 5.6f) < 0.6f) trac = true;
            else if (d > 2.2f)
            {
                // inner rosette: 4 petals turning with the horn (the other way)
                float a = std::fmod (ang - hornRad, 1.5707963f);
                if (a < 0.0f) a += 1.5707963f;
                const float ad = std::min (a, 1.5707963f - a);
                if (ad * d < 0.7f) trac = true;
                else if (ad < blurH) blurA = 0.6f * (1.0f - ad / blurH);
            }
            else trac = true; // boss

            if (trac) { c.set (px, py, d < 2.3f ? organpal::boneHi : mix (organpal::boneDark, organpal::boneMid, 0.4f)); continue; }
            // stained glass panes: sector + ring decide the tint
            const int sector = (int) std::floor ((ang - (d > 6.0f ? drumRad : hornRad)) / 0.7853982f + 64.0f);
            const int ring = d > 11.5f ? 2 : d > 6.0f ? 1 : 0;
            const float tint = hash01 (sector & 7, ring);
            RGB glass = tint < 0.35f ? organpal::dim : tint < 0.8f ? organpal::glow : organpal::hot;
            const float shimmer = 0.9f + 0.1f * std::sin (time * 2.0f + (float) (sector * 3 + ring));
            glass = mix (organpal::deep, glass, L * (0.55f + 0.45f * tint) * shimmer);
            c.set (px, py, glass);
            if (blurA > 0.0f) c.blend (px, py, organpal::boneDark, blurA);
        }
}

void OrganumEditor::drawKeystone (Canvas& c)
{
    // the skull the rose rests on; its eyes glow with the output
    const int x0 = roseX - 4, y0 = caseY0 - 10;
    for (int j = 0; j < 8; ++j)
        for (int i = 0; i < 9; ++i)
        {
            if (keystoneSkull[j][i] != '#') continue;
            RGB col = organpal::boneMid;
            if (j <= 1 || i <= 1) col = organpal::boneHi;
            if (i >= 7 || j >= 6) col = organpal::boneDark;
            c.set (x0 + i, y0 + j, col);
        }
    const float e = keystone;
    for (int j = 3; j <= 4; ++j)
        for (int i : { 2, 3, 5, 6 })
            c.set (x0 + i, y0 + j, mix (0x050506, j == 3 ? organpal::glow : organpal::hot, e));
    c.set (x0 + 4, y0 + 5, 0x050506);
    if (e > 0.05f)
        for (int dx = -1; dx <= 9; ++dx) c.add (x0 + dx, y0 + 3, organpal::glow, 0.1f * e);
}

void OrganumEditor::drawBeams (Canvas& c)
{
    // light falls from the window; the horn's beam sweeps over the pipes as it turns
    const float L = 0.1f + 0.9f * activity;
    for (int y = roseY + roseR; y < footY + 6; ++y)
    {
        const float t = (float) (y - roseY) / (float) (footY - roseY);
        const float halfW = 10.0f + t * 34.0f;
        const float bx = beamX (y);
        for (int x = (int) ((float) roseX - halfW - 2.0f); x <= (int) ((float) roseX + halfW + 2.0f); ++x)
        {
            const float edge = 1.0f - std::abs ((float) (x - roseX)) / halfW;
            if (edge > 0.0f) c.add (x, y, organpal::dim, 0.18f * edge * L * (1.0f - t * 0.5f));
        }
        for (int x = (int) (bx - 5.0f); x <= (int) (bx + 5.0f); ++x)
        {
            const float e = 1.0f - std::abs ((float) x - bx) / 5.0f;
            if (e > 0.0f && Canvas::bayer (x, y, 0.5f)) c.add (x, y, organpal::glow, 0.22f * e * L * rotorMix);
        }
    }
}

void OrganumEditor::drawSwellBox (Canvas& c)
{
    // the box behind the pipes: louvres open with the swell, the light inside follows the sound
    const float open = juce::jlimit (0.0f, 1.0f, swellShown);
    const float L = activity;
    c.fillRect (caseX0, caseY0, caseX1 - caseX0, footY - caseY0, 0x09090c);
    const RGB frame = mix (pal::iron, organpal::dim, 0.2f + 0.5f * swellH.getGlow());
    c.rect (caseX0 - 1, caseY0 - 1, caseX1 - caseX0 + 2, footY - caseY0 + 1, frame);
    const int slatH = 1 + (int) std::lround (3.0f * (1.0f - open));
    for (int y0 = caseY0 + 1; y0 < footY - 1; y0 += 5)
        for (int j = 0; j < 5 && y0 + j < footY; ++j)
        {
            const int y = y0 + j;
            const bool slat = j < slatH;
            for (int x = caseX0; x < caseX1; ++x)
            {
                if (slat) c.set (x, y, j == 0 ? pal::ash : (x % 9 == 0 ? (RGB) 0x15141a : pal::iron));
                else c.dither (x, y, mix (organpal::deep, organpal::dim, 0.3f + 0.7f * L), (0.2f + 0.45f * L) * open);
            }
        }
}

void OrganumEditor::drawPipe (Canvas& c, int x, int w, int top, int foot, float l, int seed)
{
    const float bright = 0.26f + 0.74f * l + 0.25f * l * trem;
    const float age = hash01 (seed, 7) * 0.22f; // every bone has aged a little differently
    const int jit = grit > 0.2f && hash01 (seed, frameNo) < grit * l ? (hash (seed, frameNo) % 2 == 0 ? -1 : 1) : 0;
    const int shk = shake > 0.15f ? (int) std::lround (std::sin (time * 47.0f + (float) seed) * shake * 1.2f) : 0;
    x += jit;
    top += shk;
    const int mouthY = foot - 11;
    const int coneY = foot - 6;
    auto shade = [&] (int i, int width) -> RGB
    {
        const float t = width > 1 ? (float) i / (float) (width - 1) : 0.5f;
        RGB col = i == 0 ? organpal::boneHi : t < 0.6f ? pal::bone : t < 0.85f ? organpal::boneMid : organpal::boneDark;
        col = mix (col, organpal::boneOld, age);
        return mix (pal::voidC, col, bright);
    };
    const bool inBeam = std::abs ((float) x - beamX ((top + foot) / 2)) < 7.0f && rotorMix > 0.05f;
    // body
    for (int y = top + 2; y < coneY; ++y)
    {
        if (y >= mouthY && y <= mouthY + 2) continue;
        const bool knuckle = ((y - top) % 11) == 6;
        for (int i = 0; i < w; ++i)
        {
            RGB col = shade (i, w);
            if (knuckle) col = mix (col, organpal::boneDark, 0.5f);
            if (! knuckle && i == 1 && ((y - top) % 11) == 7) col = mix (col, organpal::boneHi, 0.3f * bright); // the knuckle catches light
            if (grit > 0.3f && hash01 (seed * 31 + i, y) < (grit - 0.3f) * 0.18f) col = 0x1d1a17; // cracks
            c.set (x + i, y, col);
        }
        if (knuckle) { c.set (x - 1, y, mix (pal::voidC, organpal::boneMid, bright)); c.set (x + w, y, mix (pal::voidC, organpal::boneDark, bright)); }
        if (inBeam) c.add (x, y, organpal::glow, 0.25f * activity);
    }
    // head: an open bone end, a little wider
    for (int i = -1; i <= w; ++i) c.set (x + i, top + 1, i == -1 ? mix (pal::voidC, organpal::boneMid, bright) : shade (std::clamp (i, 0, w - 1), w));
    for (int i = 0; i < w; ++i) c.set (x + i, top, (i == 0 || i == w - 1) ? shade (i, w) : (RGB) 0x050506);
    // mouth: an arched upper lip, a row of teeth that chatter while it sounds, the slit glows with the breath inside
    const bool chatter = l > 0.6f && (frameNo / 2) % 2 == 0;
    for (int i = 0; i < w; ++i)
    {
        const bool arch = w >= 5 && (i == 0 || i == w - 1);
        c.set (x + i, mouthY, arch ? shade (i, w) : mix (pal::voidC, organpal::boneDark, bright));
        const bool tooth = w >= 5 && ((i % 2 == 1) != chatter) && i > 0 && i < w - 1;
        const RGB slit = mix (0x050506, organpal::glow, 0.65f * l);
        c.set (x + i, mouthY + 1, tooth ? mix (pal::voidC, organpal::boneHi, bright) : slit);
        c.set (x + i, mouthY + 2, l > 0.55f && i > 0 && i < w - 1 ? slit : shade (i, w));
    }
    // foot: a cone into the wind chest
    for (int y = coneY; y < foot; ++y)
    {
        const int inset = (y - coneY) / 2;
        for (int i = inset; i < w - inset; ++i) c.set (x + i, y, mix (shade (i, w), pal::voidC, 0.25f));
    }
    // celeste: a beating ghost beside the pipe
    if (celeste > 0.02f && l > 0.1f)
    {
        const int gx = std::sin (time * (3.0f + 9.0f * celeste) + (float) seed) > 0.0f ? x + w : x - 1;
        for (int y = top + 2; y < mouthY; ++y) c.dither (gx, y, organpal::glow, celeste * l * 0.55f);
    }
}

void OrganumEditor::drawPipes (Canvas& c)
{
    // pedal towers
    for (int i = 0; i < 6; ++i)
    {
        const auto& tp = towers[i];
        drawPipe (c, tp.x, tp.w, tp.top, footY, pedalLvl, 100 + i);
        if (pedalLvl > 0.05f)
            for (int y = tp.top; y < footY; ++y) c.add (tp.x + tp.w, y, organpal::glow, 0.12f * pedalLvl);
        // a bone ring cap on the tower pipes
        for (int k = -1; k <= tp.w; ++k) c.set (tp.x + k, tp.top + 4, mix (organpal::boneDark, organpal::boneMid, (float) (k < 1)));
    }
    // the facade
    for (int pos = 0; pos < numPipes; ++pos)
    {
        const int b = posBand[(size_t) pos];
        const int x = pipeX0 + pos * pipeStep;
        const int top = pipeTopFor (b);
        const float l = lvl[(size_t) b];
        drawPipe (c, x, pipeW, top, footY, l, b);
        // a flash at the top on a fresh note / percussion
        const float f = std::max (puff[(size_t) b], perc * l);
        if (f > 0.05f)
            for (int i = -1; i <= pipeW; ++i) c.add (x + i, top - 1, organpal::hot, 0.5f * f);
    }
}

void OrganumEditor::drawLedge (Canvas& c)
{
    // the impost: a stone ledge with a frieze of small skulls
    c.fillRect (0, footY, stageW, 7, pal::iron);
    c.hline (0, stageW - 1, footY, pal::ash);
    c.hline (0, stageW - 1, footY + 6, 0x0b0b0e);
    for (int sx = 6; sx < stageW - 6; sx += 14)
        for (int j = 0; j < 4; ++j)
            for (int i = 0; i < 5; ++i)
                if (frieze[j][i] == '#') c.set (sx + i, footY + 1 + j, mix (organpal::boneDark, organpal::boneMid, (float) (j == 0)));
}

void OrganumEditor::drawConsole (Canvas& c)
{
    // the rail the drawbars hang from, the candles stand at its ends
    const int x0 = 14, x1 = stageW - 14;
    c.fillRect (x0, railY - 1, x1 - x0, 4, 0x121116);
    c.hline (x0, x1 - 1, railY - 1, pal::ash);
    c.hline (x0, x1 - 1, railY + 2, 0x08080a);
    for (int x = x0 + 3; x < x1 - 3; x += 6) c.set (x, railY, pal::iron); // rivets
}

void OrganumEditor::drawCandles (Canvas& c)
{
    for (int i = 0; i < 2; ++i)
    {
        const int cx = candleX[i], baseY = railY - 1;
        const auto& f = flames[(size_t) i];
        // dish
        c.hline (cx - 3, cx + 3, baseY - 1, organpal::boneDark);
        c.hline (cx - 2, cx + 2, baseY - 1, organpal::boneMid);
        // wax with drips (the left candle burned further down)
        const int h = i == 0 ? 10 : 13;
        const int top = baseY - 1 - h;
        for (int y = top; y < baseY - 1; ++y)
        {
            c.set (cx - 1, y, organpal::boneHi);
            c.set (cx, y, pal::bone);
            c.set (cx + 1, y, organpal::boneMid);
        }
        c.set (cx - 2, top + 3, organpal::boneHi); c.set (cx - 2, top + 4, pal::bone);
        c.set (cx + 2, top + 6, organpal::boneMid);
        c.set (cx, top - 1, 0x1a1715); // wick
        // flame: blue-white, flickering, leaning with the draught
        const int fh = 5 + (int) std::lround (f.flick * 3.0f);
        const float lean = juce::jlimit (-2.5f, 2.5f, f.lean);
        // halo first (behind the flame)
        const float glowA = 0.1f + 0.07f * f.flick;
        for (int y = -10; y <= 7; ++y)
            for (int x = -10; x <= 10; ++x)
            {
                const float d = std::sqrt ((float) (x * x + y * y));
                if (d < 10.0f && d > 2.0f) c.add (cx + x, top - 5 + y, organpal::glow, glowA * (1.0f - d / 10.0f));
            }
        for (int k = 0; k < fh; ++k)
        {
            const float t = (float) k / (float) std::max (1, fh - 1);
            const int fx = cx + (int) std::lround (lean * t * t);
            const int fy = top - 2 - k;
            if (k == 0) { c.set (fx, fy, organpal::glow); c.set (fx - 1, fy, organpal::dim); c.set (fx + 1, fy, organpal::dim); continue; }
            const RGB core = mix (organpal::hot, 0xffffff, 0.4f * (1.0f - t));
            c.set (fx, fy, t > 0.8f ? mix (organpal::hot, organpal::boneHi, 0.5f) : core);
            if (t < 0.6f) { c.set (fx - 1, fy, mix (organpal::glow, organpal::hot, 0.3f)); c.set (fx + 1, fy, mix (organpal::glow, organpal::hot, 0.2f)); }
            else if (t < 0.8f) c.set (fx + (lean > 0.0f ? -1 : 1), fy, organpal::glow);
        }
    }
}

void OrganumEditor::drawRings (Canvas& c)
{
    // a puff of dust on every fresh note: a ring that widens and thins out
    for (const auto& r : rings)
    {
        if (r.age >= 1.0f) continue;
        const float rad = 1.5f + r.age * 9.0f;
        const float a = (1.0f - r.age) * r.strength;
        for (int k = 0; k < 28; ++k)
        {
            const float ang = 6.2831853f * (float) k / 28.0f;
            const int x = (int) std::lround (r.x + std::cos (ang) * rad), y = (int) std::lround (r.y + std::sin (ang) * rad * 0.55f - r.age * 4.0f);
            c.dither (x, y, mix (pal::ash, pal::bone, a), a * 0.9f);
        }
    }
}

void OrganumEditor::drawDust (Canvas& c)
{
    for (const auto& d : dust)
    {
        if (d.life <= 0.0f) continue;
        const float a = d.life / d.maxLife;
        const int x = (int) std::lround (d.x), y = (int) std::lround (d.y);
        // dust inside the horn's beam lights up
        const float inBeam = y > roseY + roseR && std::abs ((float) x - beamX (y)) < 5.0f ? rotorMix * activity : 0.0f;
        switch (d.kind)
        {
            case 1: c.dither (x, y, 0x1a1715, 0.4f + 0.6f * a); break;                                    // soot
            case 2: c.set (x, y, mix (organpal::boneMid, organpal::hot, a)); break;                        // spark
            case 3: c.dither (x, y, mix (mix (organpal::dim, pal::smoke, 0.5f), organpal::hot, inBeam), (0.6f + inBeam) * std::sin (a * 3.14159f)); break; // mote
            default:
            {
                RGB col = mix (pal::ash, mix (pal::bone, organpal::hot, 0.15f * activity), 0.25f + 0.55f * a);
                col = mix (col, organpal::hot, inBeam * 0.7f);
                if (d.big)
                {
                    for (int j = 0; j < 2; ++j)
                        for (int i = 0; i < 2; ++i) c.dither (x + i, y + j, col, 0.35f + 0.65f * a);
                }
                else if (a > 0.5f) c.set (x, y, col);
                else c.dither (x, y, col, a * 2.0f);
            }
        }
    }
}

void OrganumEditor::drawTitle (Canvas& c)
{
    const float lit = 0.4f + 0.6f * activity;
    for (const auto& g : title)
        for (int j = 0; j < glyphH; ++j)
            for (int i = 0; g.rows[j][i] != 0; ++i)
            {
                if (g.rows[j][i] != '#') continue;
                const int bx = g.x + i * titleScale, by = titleY + j * titleScale;
                for (int sy = 0; sy < titleScale; ++sy)
                    for (int sx = 0; sx < titleScale; ++sx)
                    {
                        const float down = (float) (j * titleScale + sy) / (float) (glyphH * titleScale);
                        const RGB col = g.accent ? mix (mix (organpal::dim, organpal::hot, lit), organpal::glow, down)
                                                 : mix (pal::bone, pal::smoke, down * 0.6f);
                        c.set (bx + sx, by + sy, col);
                    }
                if (j + 1 >= glyphH || g.rows[j + 1][i] != '#')
                    for (int s = 0; s < titleScale; ++s) c.set (bx + s + 1, by + titleScale, g.accent ? organpal::deep : (RGB) 0x15141a);
            }
    font::drawText (c, 6, 25, "BONE ORGAN", pal::smoke);
}

//==============================================================================
void OrganumEditor::drawPanel (Canvas& c)
{
    const int x = panelX, y = panelY, w = panelW, h = panelH;
    c.fillRect (x + 1, y + 1, w - 2, h - 2, pal::ink);
    const RGB border = mix (pal::iron, organpal::dim, 0.25f + 0.5f * activity);
    c.hline (x + 1, x + w - 2, y, border);
    c.hline (x + 1, x + w - 2, y + h - 1, border);
    c.vline (x, y + 1, y + h - 2, border);
    c.vline (x + w - 1, y + 1, y + h - 2, border);
    for (int i = x + 2; i < x + w - 2; ++i) { c.dither (i, 80, pal::ash, 0.5f); c.dither (i, rowG - 3, pal::ash, 0.5f); c.dither (i, 195, pal::ash, 0.35f); }

    auto note = [&] (int tx, int ty, const char* t) { font::drawText (c, tx, ty, t, pal::smoke); };
    switch (page)
    {
        case voicePage: note (334, rowB + 5, "TEMPERAMENT"); break;
        case wheelPage:
            note (302, rowA + 14, "ONLY NOTES STRUCK");
            note (302, rowA + 21, "AFTER ALL KEYS");
            note (302, rowA + 28, "WERE RELEASED");
            font::drawText (c, 234, rowB + 8, "SCANNER 6.9 HZ: V = VIBRATO,", pal::ash);
            font::drawText (c, 234, rowB + 15, "C = CHORUS (MIXED WITH DRY)", pal::ash);
            break;
        case pedalPage:
            note (302, rowA + 3, "FOLLOW: BOURDON ON");
            note (302, rowA + 10, "THE LOWEST KEY");
            note (302, rowA + 17, "SPLIT: KEYS BELOW");
            note (302, rowA + 24, "THE SPLIT = PEDAL");
            font::drawText (c, 234, rowB + 8, "32' = ONE OCTAVE DEEPER,", pal::ash);
            font::drawText (c, 234, rowB + 15, "FELT MORE THAN HEARD", pal::ash);
            break;
        case rotorPage:
            font::drawText (c, 234, rowB + 8, "MOD WHEEL UP = FAST", pal::ash);
            font::drawText (c, 234, rowB + 15, "CLICK THE ROSE = SLOW / FAST", pal::ash);
            break;
        default: break;
    }
}

void OrganumEditor::drawRotorView (Canvas& c)
{
    c.fillRect (dispX, dispY, dispW, dispH, 0x08080a);
    c.rect (dispX - 1, dispY - 1, dispW + 2, dispH + 2, mix (pal::iron, organpal::dim, 0.3f + 0.5f * activity));
    const float width = proc.apvts.getRawParameterValue (params::rotorwide)->load() * 0.01f;
    const float micA = width * 1.5707963f;

    auto circle = [&] (int cx, int cy, int r, RGB col)
    {
        for (int a = 0; a < 96; ++a)
        {
            const float t = 6.2831853f * (float) a / 96.0f;
            c.set (cx + (int) std::lround (std::cos (t) * (float) r), cy + (int) std::lround (std::sin (t) * (float) r), col);
        }
    };
    auto mics = [&] (int cx, int cy, int r)
    {
        for (float s : { -1.0f, 1.0f })
        {
            const float t = 1.5707963f + s * micA; // 0 = towards the listener (down)
            const int mx = cx + (int) std::lround (std::cos (t) * (float) (r + 3)), my = cy + (int) std::lround (std::sin (t) * (float) (r + 3));
            c.set (mx, my, pal::bone);
            c.set (mx, my + 1, pal::smoke);
        }
    };

    // drum: the scoop opening turns
    const int dcx = 254, dcy = dispY + 21, dr = 16;
    const float da = 6.2831853f * drumA;
    for (int y = -dr; y <= dr; ++y)
        for (int x = -dr; x <= dr; ++x)
        {
            const float d = std::sqrt ((float) (x * x + y * y));
            if (d > (float) dr - 1.5f) continue;
            const float rel = std::atan2 ((float) y, (float) x) - da;
            if (std::cos (rel) > 0.0f) c.dither (dcx + x, dcy + y, mix (organpal::deep, organpal::dim, activity), 0.6f);
        }
    circle (dcx, dcy, dr, pal::ash);
    c.line (dcx, dcy, dcx + (int) std::lround (std::cos (da) * (float) (dr - 2)), dcy + (int) std::lround (std::sin (da) * (float) (dr - 2)), organpal::boneMid);
    mics (dcx, dcy, dr);
    font::drawCentred (c, dcx, dispY + 42, "DRUM", pal::ash);

    // horn: a flared bell on one side, the dummy on the other
    const int hcx = 297, hcy = dispY + 21, hr = 12;
    const float ha = 6.2831853f * hornA;
    circle (hcx, hcy, hr, pal::ash);
    const float ca = std::cos (ha), sa = std::sin (ha);
    const int ex = hcx + (int) std::lround (ca * (float) (hr - 2)), ey = hcy + (int) std::lround (sa * (float) (hr - 2));
    c.line (hcx, hcy, ex, ey, mix (organpal::boneMid, organpal::hot, 0.5f * activity));
    for (int k = -2; k <= 2; ++k) c.set (ex + (int) std::lround (-sa * (float) k), ey + (int) std::lround (ca * (float) k), mix (organpal::glow, organpal::hot, activity));
    c.line (hcx, hcy, hcx - (int) std::lround (ca * (float) (hr - 5)), hcy - (int) std::lround (sa * (float) (hr - 5)), pal::ash);
    c.set (hcx, hcy, pal::bone);
    mics (hcx, hcy, hr);
    font::drawCentred (c, hcx, dispY + 42, "HORN", pal::ash);

    // speeds
    const int tx = 318;
    auto rpm = [] (float hz) { return juce::String (juce::roundToInt (hz * 60.0f)).toStdString(); };
    font::drawText (c, tx, dispY + 4, "HORN", pal::smoke);
    font::drawRight (c, 380, dispY + 4, rpm (hornHz), pal::bone);
    font::drawText (c, tx, dispY + 11, "DRUM", pal::smoke);
    font::drawRight (c, 380, dispY + 11, rpm (drumHz), pal::bone);
    font::drawText (c, tx, dispY + 18, "RPM", pal::ash);
    const bool wheel = proc.meters.fastByWheel.load (std::memory_order_relaxed);
    const int sp = cRotor->getIndex();
    font::drawText (c, tx, dispY + 27, wheel ? "WHEEL" : params::rotorNames[sp].toStdString(), wheel || sp == 2 ? organpal::hot : organpal::glow);
    if (cVib->getIndex() > 0)
        font::drawRight (c, 380, dispY + 27, params::vibNames[cVib->getIndex()].toStdString(), mix (organpal::glow, organpal::hot, 0.5f + 0.5f * vib));
    // grit bar
    font::drawText (c, tx, dispY + 37, "GRIT", pal::smoke);
    for (int i = 0; i < 12; ++i)
        c.fillRect (tx + 18 + i * 4, dispY + 38, 3, 3, (float) i / 12.0f < grit ? mix (organpal::glow, organpal::hot, (float) i / 12.0f) : (RGB) 0x141218);
}

void OrganumEditor::drawMeter (Canvas& c)
{
    const int peakSeg = (int) std::lround (mOut.peak * meterSegs) - 1;
    for (int s = 0; s < meterSegs; ++s)
    {
        const float pos = (float) (s + 1) / (float) meterSegs;
        RGB col = pos > 0.9f ? organpal::hot : mix (organpal::dim, organpal::glow, pos);
        if (pos > mOut.shown + 0.001f) col = 0x141218;
        if (s == peakSeg && mOut.peak > 0.02f) col = pal::bone;
        c.fillRect (meterX, meterTop + (meterSegs - 1 - s) * 3, 7, 2, col);
    }
}

void OrganumEditor::drawInfo (Canvas& c)
{
    // registration in the usual notation: 00 8604 000
    std::string reg;
    for (int i = 0; i < 9; ++i)
    {
        if (i == 2 || i == 6) reg += ' ';
        reg += (char) ('0' + juce::jlimit (0, 8, juce::roundToInt (bars[(size_t) i]->getValue())));
    }
    font::drawText (c, 234, 199, "REG", pal::ash);
    font::drawText (c, 250, 199, reg, pal::bone);

    const int pk = proc.meters.pedalNote.load (std::memory_order_relaxed);
    const bool pedalOn = proc.apvts.getRawParameterValue (params::pedal)->load() > 0.5f;
    if (pk >= 0 && pedalOn)
    {
        const bool feet32 = proc.apvts.getRawParameterValue (params::pedalfeet)->load() > 0.5f;
        const int pn = (feet32 ? 12 : 24) + pk % 12;
        font::drawRight (c, 394, 199, "PED " + params::noteName (pn).toUpperCase().toStdString(), mix (organpal::dim, organpal::hot, std::max (0.4f, pedalEnv)));
    }
    else
    {
        static const char* const shortT[] = { "EQUAL", "WERCK III", "MEANTONE", "PYTHAG" };
        font::drawRight (c, 394, 199, shortT[temperSel->getIndex()], pal::ash);
    }

    std::string notes;
    int n = 0;
    for (int k = 0; k < 128 && n < 8; ++k)
    {
        if (! keyHeld (k)) continue;
        notes += (n > 0 ? " " : "") + params::noteName (k).toUpperCase().toStdString();
        ++n;
    }
    font::drawText (c, 234, 206, n > 0 ? notes : "PLAY - OR CLICK THE KEYS", n > 0 ? organpal::glow : pal::ash);
}
