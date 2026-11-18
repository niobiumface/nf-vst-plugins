#include "PluginEditor.h"

using namespace px;

namespace
{
// 7x9 title glyphs, drawn at 2x. The O is an eye.
const char* const glyphO[] = { ".#####.", "##...##", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#", "##...##", ".#####." };
const char* const glyphM[] = { "##...##", "###.###", "#######", "##.#.##", "##.#.##", "##...##", "##...##", "##...##", "##...##" };
const char* const glyphE[] = { "#######", "##.....", "##.....", "##.....", "######.", "##.....", "##.....", "##.....", "#######" };
const char* const glyphN[] = { "##...##", "###..##", "###..##", "####.##", "##.####", "##..###", "##..###", "##...##", "##...##" };

struct TitleGlyph { const char* const* rows; int x; };
constexpr TitleGlyph title[] = { { glyphO, 6 }, { glyphM, 23 }, { glyphE, 40 }, { glyphN, 57 } };
constexpr int titleY = 6, titleScale = 2, glyphH = 9;

constexpr int panelX = 182, panelW = 160;
constexpr int shX = 184, shY = 13, shW = 156, shH = 36;
constexpr int boxY = 51, boxH = 148;
constexpr int stripY = 184;                    // FIRE / ROLL / DRAG / meter
constexpr int meterX = 313, meterSegs = 9;
constexpr int readoutY = 207;
constexpr int stageH = 205;

// 4x5 button glyphs
const char* const glyphBolt[] = { "..##", ".##.", "####", ".##.", "##.." };
const char* const glyphDie[]  = { "####", "#..#", "#.##", "#..#", "####" };
const char* const glyphDrag[] = { ".##.", ".##.", "####", ".##.", "..#." };

constexpr RGB woodEdge = 0x120d0e, woodDark = 0x221819, wood = 0x37282a, woodHi = 0x52403a;
constexpr RGB silver = 0x8a8796, lining = 0x1a0f17;

float gainToDb (float g) noexcept { return juce::Decibels::gainToDecibels (g, -100.0f); }

uint32_t hash (int x, int y) noexcept
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

float hash01 (int x, int y) noexcept { return (float) (hash (x, y) & 0xffffu) / 65535.0f; }

/** Surface of the hill (stage x -> y). */
int hillY (int x) noexcept
{
    return 158 - (int) std::lround (3.0f * std::sin ((float) x * 0.035f + 0.6f) + 1.5f * std::sin ((float) x * 0.11f));
}

const char* shortType (int t)
{
    static const char* n[] = { "RISER", "DOWNLIFTER", "IMPACT", "REVERSE", "SIREN", "SHEPARD" };
    return n[juce::jlimit (0, 5, t)];
}
} // namespace

//==============================================================================
OmenEditor::OmenEditor (OmenProcessor& p)
    : PixelEditor (p, W, H, (int) p.apvts.state.getProperty ("uiScale", 3)),
      proc (p),
      coffinHandle (*p.apvts.getParameter (params::curve), *p.apvts.getParameter (params::range)),
      fireBtn ("FIRE", glyphBolt, "FIRE ONE EVENT (OR PLAY A MIDI NOTE)"),
      rollBtn ("ROLL", glyphDie, "ROLL: RANDOM VARIATION OF THIS FX"),
      dragBtn ("DRAG", glyphDrag, "DRAG INTO THE DAW AS WAV  CLICK = SAVE"),
      cType  (*p.apvts.getParameter (params::type),   "FX",   { "RISE", "DOWN", "HIT", "REV", "SIREN", "SHEP" }, omenpal::bolt),
      cLen   (*p.apvts.getParameter (params::length), "LEN",  { "1/4", "1/2", "1", "2", "4", "8", "16" }, omenpal::bolt),
      cLoop  (*p.apvts.getParameter (params::cycle),  "LOOP", { "MIDI", "4", "8", "16", "32" }, omenpal::bolt),
      cGap   (*p.apvts.getParameter (params::gap),    "GAP",  { "OFF", "1/16", "1/8", "1/4", "1/2" }, omenpal::bolt),
      bypass (*p.apvts.getParameter (params::bypass), "BYP", omenpal::bolt),
      kPitch  (*p.apvts.getParameter (params::pitch),  "PITCH", "PITCH",  "ST", omenpal::bolt),
      kRange  (*p.apvts.getParameter (params::range),  "RANGE", "RANGE",  "ST", omenpal::bolt),
      kCurve  (*p.apvts.getParameter (params::curve),  "CURVE", "CURVE",  "",   omenpal::bolt),
      kNoise  (*p.apvts.getParameter (params::noise),  "NOISE", "NOISE",  "%",  omenpal::bolt),
      kReso   (*p.apvts.getParameter (params::reso),   "RESO",  "RESO",   "%",  omenpal::bolt),
      kMotion (*p.apvts.getParameter (params::motion), "MOTN",  "MOTION", "%",  omenpal::bolt),
      kRate   (*p.apvts.getParameter (params::rate),   "RATE",  "RATE",   "",   omenpal::bolt),
      kGrit   (*p.apvts.getParameter (params::grit),   "GRIT",  "GRIT",   "%",  omenpal::bolt),
      kWidth  (*p.apvts.getParameter (params::width),  "WIDTH", "WIDTH",  "%",  omenpal::bolt),
      kSpace  (*p.apvts.getParameter (params::space),  "SPACE", "SPACE",  "%",  omenpal::bolt),
      kDecay  (*p.apvts.getParameter (params::decay),  "DECAY", "DECAY",  "S",  omenpal::bolt),
      kLow    (*p.apvts.getParameter (params::lowcut), "LOCUT", "LOW CUT", "HZ", omenpal::bolt),
      kHigh   (*p.apvts.getParameter (params::highcut), "HICUT", "HIGH CUT", "HZ", omenpal::bolt),
      kSlam   (*p.apvts.getParameter (params::slam),   "SLAM",  "SLAM",   "%",  omenpal::bolt),
      kOut    (*p.apvts.getParameter (params::output), "OUT",   "OUTPUT", "DB", omenpal::bolt)
{
    coffinHandle.bounds = { coffinCx - 34, coffinTop - 4, 68, coffinH + 8 };
    presetSel.bounds = { 196, 3, 132, 7 };
    cType.bounds = { 186, 53, cType.getPreferredWidth(), 7 };
    cLen.bounds  = { 186, 62, cLen.getPreferredWidth(), 7 };
    cLoop.bounds = { 186, 71, cLoop.getPreferredWidth(), 7 };
    cGap.bounds  = { 186, 80, cGap.getPreferredWidth(), 7 };
    bypass.bounds = { 318, 82, 22, 5 };
    for (auto* c : { &cType, &cLen, &cLoop, &cGap }) { c->hot = omenpal::hot; c->dim = omenpal::dim; }

    px::Knob* grid[] = { &kPitch, &kRange, &kCurve, &kNoise, &kReso, &kMotion, &kRate, &kGrit, &kWidth, &kSpace,
                         &kDecay, &kLow, &kHigh, &kSlam, &kOut };
    for (int i = 0; i < 15; ++i)
    {
        grid[i]->bounds = { panelX + (i % 5) * 32, 90 + (i / 5) * 30, 32, 30 };
        grid[i]->hot = omenpal::hot;
        grid[i]->unlit = omenpal::dim;
    }

    fireBtn.bounds = { 184, stripY, 44, 12 };
    rollBtn.bounds = { 231, stripY, 36, 12 };
    dragBtn.bounds = { 270, stripY, 40, 12 };
    fireBtn.onPress = [this] { proc.fire(); };
    coffinHandle.onClick = [this] { proc.fire(); };
    rollBtn.onPress = [this]
    {
        proc.roll();
        rollBtn.flashNow();
        presetSel.flashNow();
        spawnBolt (false);
        setStatus ("ROLLED - FIRE TO HEAR IT");
    };
    dragBtn.onDragOut = [this]
    {
        const auto f = renderNow();
        if (f.existsAsFile())
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
    };
    dragBtn.onClick = [this]
    {
        const auto f = renderNow();
        if (f.existsAsFile()) f.revealToUser();
    };

    presetSel.accent = omenpal::bolt;
    presetSel.getText = [this] { return proc.getPresetDisplayName() + (proc.isPresetModified() ? "*" : ""); };
    presetSel.onStep = [this] (int dir) { proc.setCurrentProgram ((proc.getCurrentProgram() + dir + presets::count) % presets::count); };
    presetSel.onClick = [this] { showPresetMenu(); };

    for (auto* w : allWidgets())
        addWidget (*w);

    lastHits = proc.meters.hits.load();
    lastTriggers = proc.meters.triggers.load();

    // storm clouds: tileable value noise (3 octaves), denser near the top
    auto lattice = [] (int x, int y, int period) { return hash01 (((x % period) + period) % period, y); };
    auto vnoise = [&] (float x, float y, int cell)
    {
        const int period = cloudW / cell;
        const float fx = x / (float) cell, fy = y / (float) cell;
        const int ix = (int) std::floor (fx), iy = (int) std::floor (fy);
        const float tx = fx - (float) ix, ty = fy - (float) iy;
        const float sx = tx * tx * (3.0f - 2.0f * tx), sy = ty * ty * (3.0f - 2.0f * ty);
        const float a = lattice (ix, iy, period), b = lattice (ix + 1, iy, period);
        const float c = lattice (ix, iy + 1, period), d = lattice (ix + 1, iy + 1, period);
        return (a + (b - a) * sx) + ((c + (d - c) * sx) - (a + (b - a) * sx)) * sy;
    };
    for (int y = 0; y < cloudH; ++y)
        for (int x = 0; x < cloudW; ++x)
        {
            float v = 0.55f * vnoise ((float) x, (float) y * 1.6f, 32) + 0.3f * vnoise ((float) x, (float) y * 1.6f, 16) + 0.15f * vnoise ((float) x, (float) y * 1.6f, 8);
            v = (v - 0.42f) * 2.4f - (float) y / (float) cloudH * 0.9f + 0.25f;
            cloud[(size_t) (y * cloudW + x)] = juce::jlimit (0.0f, 1.0f, v);
        }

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

OmenEditor::~OmenEditor()
{
    if (splash.isActive()) proc.splashSound.stop();
}

std::array<px::Widget*, 25> OmenEditor::allWidgets()
{
    return { &coffinHandle, &presetSel, &cType, &cLen, &cLoop, &cGap, &bypass, &kPitch, &kRange, &kCurve, &kNoise,
             &kReso, &kMotion, &kRate, &kGrit, &kWidth, &kSpace, &kDecay, &kLow, &kHigh, &kSlam, &kOut,
             &fireBtn, &rollBtn, &dragBtn };
}

juce::File OmenEditor::renderNow()
{
    const auto f = proc.renderToWav();
    dragBtn.flashNow();
    setStatus (f.existsAsFile() ? "RENDERED " + f.getFileNameWithoutExtension() : juce::String ("RENDER FAILED"));
    return f;
}

void OmenEditor::showPresetMenu()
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
    menu.addItem (902, "OPEN RENDER FOLDER");

    const auto sb = presetSel.bounds * getPixelScale();
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (sb)),
                        [safe = juce::Component::SafePointer<OmenEditor> (this), user] (int result)
                        {
                            if (safe == nullptr || result <= 0) return;
                            if (result <= presets::count) safe->proc.setCurrentProgram (result - 1);
                            else if (result == 900) { safe->savePresetDialog(); return; }
                            else if (result == 901 || result == 902)
                            {
                                const auto dir = result == 901 ? OmenProcessor::userPresetFolder() : OmenProcessor::renderFolder();
                                dir.createDirectory();
                                dir.startAsProcess();
                                return;
                            }
                            else if (result >= 1000 && result - 1000 < user.size()) safe->proc.loadUserPreset (user[result - 1000]);
                            safe->presetSel.flashNow();
                        });
}

void OmenEditor::savePresetDialog()
{
    const auto dir = OmenProcessor::userPresetFolder();
    dir.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save Omen preset", dir.getChildFile (proc.getPresetDisplayName() + ".omen"), "*.omen");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<OmenEditor> (this)] (const juce::FileChooser& fc)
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

void OmenEditor::advanceForTest (float seconds)
{
    constexpr float dt = 1.0f / 60.0f;
    for (float t = 0.0f; t < seconds - 1.0e-4f; t += dt)
    {
        time += dt;
        for (auto* w : allWidgets()) w->update (dt);
        tick (dt);
        if (splash.isActive()) splash.update (dt);
    }
}

float OmenEditor::rnd() noexcept
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return (float) (rngState >> 8) * (1.0f / 16777216.0f);
}

float OmenEditor::halfWidth (float v) const noexcept
{
    constexpr float topW = 11.0f, shoulderW = 22.0f, footW = 10.0f, shoulderV = 28.0f;
    if (v < shoulderV) return topW + (shoulderW - topW) * (v / shoulderV);
    return shoulderW + (footW - shoulderW) * ((v - shoulderV) / ((float) coffinH - shoulderV));
}

//==============================================================================
void OmenEditor::spawnBolt (bool big)
{
    Bolt* b = &bolts[0];
    for (auto& bb : bolts) if (bb.life <= 0.0f) { b = &bb; break; }
    *b = Bolt {};
    b->big = big;
    b->maxLife = b->life = big ? 0.55f : 0.28f + 0.15f * rnd();
    float x = big ? 20.0f + rnd() * 140.0f : 8.0f + rnd() * 164.0f, y = 0.0f;
    const float endY = big ? (float) hillY ((int) x) - 2.0f : 25.0f + rnd() * 60.0f;
    const float drift = (rnd() - 0.5f) * 3.0f;
    b->pts[0] = { x, y };
    b->n = 1;
    while (y < endY && b->n < (int) b->pts.size())
    {
        y += 4.0f + rnd() * 5.0f;
        x += drift + (rnd() - 0.5f) * 9.0f;
        b->pts[(size_t) b->n++] = { x, std::min (y, endY) };
    }
    if (b->n > 4)
    {
        b->branchFrom = 1 + (int) (rnd() * (float) (b->n / 2));
        auto p0 = b->pts[(size_t) b->branchFrom];
        const float dir = rnd() < 0.5f ? -1.0f : 1.0f;
        b->branch[0] = p0;
        b->branchN = 1;
        const int len = 3 + (int) (rnd() * 6.0f);
        for (int k = 0; k < len && b->branchN < (int) b->branch.size(); ++k)
        {
            p0.x += dir * (2.0f + rnd() * 5.0f);
            p0.y += 3.0f + rnd() * 4.0f;
            b->branch[(size_t) b->branchN++] = p0;
        }
    }
    flash = std::max (flash, big ? 1.0f : 0.3f + 0.2f * rnd());
}

void OmenEditor::spawnDust (int count, float x, float y, float area)
{
    for (int i = 0; i < count; ++i)
        for (auto& pt : parts)
            if (pt.life <= 0.0f)
            {
                pt.fog = false;
                pt.x = x + (rnd() - 0.5f) * area;
                pt.y = y - rnd() * 4.0f;
                pt.vx = (rnd() - 0.5f) * 70.0f;
                pt.vy = -20.0f - rnd() * 60.0f;
                pt.maxLife = pt.life = 0.6f + rnd() * 0.9f;
                break;
            }
}

//==============================================================================
void OmenEditor::tick (float dt)
{
    auto& m = proc.meters;
    active = m.active.load (std::memory_order_relaxed);
    type   = m.type.load (std::memory_order_relaxed);
    phase  = m.phase.load (std::memory_order_relaxed);
    const float envT = active ? m.env.load (std::memory_order_relaxed) : 0.0f;
    env   += (envT - env) * ease (dt, envT > env ? 30.0f : 8.0f);
    sweep += ((active ? m.sweep.load (std::memory_order_relaxed) : 0.0f) - sweep) * ease (dt, 20.0f);
    lfo   += (m.lfo.load (std::memory_order_relaxed) - lfo) * ease (dt, 25.0f);
    const float cutoff = m.cutoff.load (std::memory_order_relaxed);

    // --- events
    const uint32_t trig = m.triggers.load (std::memory_order_relaxed);
    if (trig != lastTriggers)
    {
        lastTriggers = trig;
        fireBtn.flashNow();
        spawnBolt (false);
    }

    // --- lid target: the event's shape
    float target = 0.0f;
    if (active)
        switch (type)
        {
            case sdsp::Omen::riser:
            case sdsp::Omen::shepard:    target = 104.0f * std::pow (sweep, 0.9f) + std::sin (time * 23.0f) * 1.5f * env; break;
            case sdsp::Omen::downlifter: target = 104.0f * sweep * std::min (1.0f, env * 3.0f); break;
            case sdsp::Omen::reverse:    target = 104.0f * sweep; break;
            case sdsp::Omen::siren:      target = 8.0f + 60.0f * lfo * std::min (1.0f, env * 2.0f); break;
            default: break;
        }

    const uint32_t hits = m.hits.load (std::memory_order_relaxed);
    if (hits != lastHits)
    {
        lastHits = hits;
        spawnBolt (true);
        shake = 1.0f;
        if (target > 30.0f)   lidVel += 420.0f;  // blown open (downlifter: slam + lid flies open)
        else if (lid > 8.0f)  lidVel = -950.0f;  // slammed shut
        else                  lidVel = 1300.0f;  // a blow from inside: pops open, falls back
        nooseVel += 2.5f * (rnd() < 0.5f ? -1.0f : 1.0f);
        spawnDust (14, (float) coffinCx, (float) (coffinTop + coffinH), 40.0f);
    }

    // lid: spring towards the target, hard stop at closed (with bounce, dust, shake)
    lidVel += (95.0f * (target - lid) - 9.0f * lidVel) * dt;
    lid += lidVel * dt;
    if (lid < 0.0f)
    {
        if (lidVel < -150.0f)
        {
            shake = std::max (shake, std::min (1.0f, -lidVel / 900.0f));
            spawnDust ((int) (-lidVel / 70.0f), (float) coffinCx + 10.0f, (float) (coffinTop + coffinH / 2), 40.0f);
            lidVel = -lidVel * 0.28f;
        }
        else lidVel = 0.0f;
        lid = 0.0f;
    }
    if (lid > 112.0f) { lid = 112.0f; lidVel = std::min (lidVel, 0.0f); }

    const float open = std::clamp (lid / 90.0f, 0.0f, 1.0f);
    glow += ((env * (0.35f + 0.65f * open) + flash * 0.25f) - glow) * ease (dt, 12.0f);
    const float eyesT = active ? juce::jlimit (0.0f, 1.0f, std::log2 (std::max (cutoff, 100.0f) / 100.0f) / 7.0f) * std::sqrt (env) : 0.0f;
    eyes += (eyesT - eyes) * ease (dt, 10.0f);

    // noose: pendulum, pushed by the wind, the siren and impacts
    float force = 0.25f * std::sin (time * 0.7f) * std::sin (time * 0.23f);
    if (active && type == sdsp::Omen::siren) force += (lfo - 0.5f) * env * 9.0f;
    if (active && type == sdsp::Omen::riser) force += std::sin (time * 3.0f) * env * 1.5f;
    nooseVel += (force - 7.0f * noose - 0.7f * nooseVel) * dt;
    noose += nooseVel * dt;
    noose = juce::jlimit (-1.0f, 1.0f, noose);

    // lightning: more often the louder the event
    boltTimer -= dt * (0.12f + (active ? 0.35f + 3.2f * env * env : 0.0f));
    if (boltTimer <= 0.0f) { spawnBolt (env > 0.6f && rnd() < 0.3f); boltTimer = 0.6f + rnd() * 1.8f; }
    for (auto& b : bolts) b.life = std::max (0.0f, b.life - dt);
    flash = std::max (0.0f, flash - dt * 3.2f);
    shake = std::max (0.0f, shake - dt * 3.5f);
    shakeX = shake > 0.02f ? (int) std::lround ((rnd() - 0.5f) * 6.0f * shake) : 0;
    shakeY = shake > 0.02f ? (int) std::lround ((rnd() - 0.5f) * 4.0f * shake) : 0;
    cloudX += dt * (1.5f + 6.0f * env);
    if (cloudX >= (float) cloudW) cloudX -= (float) cloudW;

    // fog spills out of the open coffin
    fogAcc += dt * open * (6.0f + 30.0f * glow);
    while (fogAcc >= 1.0f)
    {
        fogAcc -= 1.0f;
        for (auto& pt : parts)
            if (pt.life <= 0.0f)
            {
                pt.fog = true;
                pt.x = (float) coffinCx + (rnd() - 0.5f) * 16.0f;
                pt.y = (float) (coffinTop + coffinH) - 6.0f - rnd() * 30.0f;
                pt.vx = (rnd() - 0.3f) * 22.0f;
                pt.vy = 4.0f + rnd() * 8.0f;
                pt.maxLife = pt.life = 1.5f + rnd() * 2.0f;
                break;
            }
    }
    for (auto& pt : parts)
        if (pt.life > 0.0f)
        {
            pt.life -= dt;
            if (pt.fog)
            {
                pt.x += pt.vx * dt;
                pt.y += pt.vy * dt;
                const float gy = (float) hillY ((int) pt.x) - 1.0f;
                if (pt.y > gy) { pt.y = gy; pt.vy = 0.0f; pt.vx *= 1.0f + dt; }
            }
            else
            {
                pt.vy += 150.0f * dt;
                pt.x += pt.vx * dt;
                pt.y += pt.vy * dt;
                const float gy = (float) hillY ((int) pt.x);
                if (pt.y > gy) { pt.y = gy; pt.vy *= -0.2f; pt.vx *= 0.4f; }
            }
            if (pt.x < 0.0f || pt.x >= (float) stageW) pt.life = 0.0f;
        }

    // rain: sets in when the storm builds (loud events), falls diagonally with the wind
    storm += ((active ? std::pow (env, 1.3f) : 0.0f) - storm) * ease (dt, storm < env ? 1.5f : 0.6f);
    const int wanted = (int) (storm * (float) rain.size());
    for (int i = 0; i < (int) rain.size(); ++i)
    {
        auto& d = rain[(size_t) i];
        if (d.y < 0.0f)
        {
            if (i < wanted && rnd() < dt * 8.0f) { d.x = rnd() * (float) (stageW + 40) - 20.0f; d.y = rnd() * 20.0f; d.v = 150.0f + rnd() * 90.0f; }
            continue;
        }
        d.y += d.v * dt;
        d.x += d.v * 0.25f * dt;
        if (d.y >= (float) hillY ((int) d.x)) d.y = -1.0f;
    }

    // countdown to the drop (host-locked): the last beats light up in the sky
    const float toDrop = m.beatsToDrop.load (std::memory_order_relaxed);
    const int count = m.locked.load (std::memory_order_relaxed) && toDrop >= 0.0f && toDrop <= 4.0f ? (int) std::ceil (toDrop - 1.0e-3f) : -1;
    if (count != lastCount && count > 0) countPulse = 1.0f;
    lastCount = count;
    countPulse = std::max (0.0f, countPulse - dt * 2.5f);

    spread += (m.width.load (std::memory_order_relaxed) * (active ? 1.0f : 0.0f) - spread) * ease (dt, 6.0f);
    statusTime = std::max (0.0f, statusTime - dt);

    // output meters (L / R)
    auto feed = [dt] (Meter& mt, float lin)
    {
        const float norm = juce::jlimit (0.0f, 1.0f, (gainToDb (lin) + 60.0f) / 60.0f);
        mt.shown += (norm - mt.shown) * ease (dt, norm > mt.shown ? 60.0f : 6.0f);
        if (norm >= mt.peak) { mt.peak = norm; mt.hold = 1.0f; }
        else if ((mt.hold -= dt) < 0.0f) mt.peak = std::max (mt.shown, mt.peak - dt * 0.6f);
    };
    feed (mL, m.outPeakL.exchange (0.0f));
    feed (mR, m.outPeakR.exchange (0.0f));
}

//==============================================================================
void OmenEditor::paintScene (Canvas& c)
{
    c.clear (pal::voidC);
    drawSky (c);
    drawBolts (c);
    drawGallows (c, shakeX / 2, shakeY / 2);
    drawGround (c, shakeX, shakeY);
    drawCoffin (c, shakeX, shakeY);
    drawParticles (c, shakeX, shakeY);
    drawRain (c);
    drawCountdown (c);
    drawTitle (c);

    drawPanel (c);
    drawShape (c);
    drawMeter (c);
}

void OmenEditor::paintOverlay (Canvas& c)
{
    std::string txt;
    RGB col = pal::bone;
    if (auto* w = getActiveWidget())
        txt = w->getReadout().toUpperCase().toStdString();
    if (txt.empty() && statusTime > 0.0f)
    {
        txt = status.toStdString();
        col = mix (pal::smoke, omenpal::bolt, std::min (1.0f, statusTime));
    }
    if (txt.empty())
    {
        txt = bypass.isOn() ? "BYPASSED" : "CLICK THE COFFIN OR PLAY A NOTE";
        col = pal::smoke;
    }
    if (font::textWidth (txt) > W - 52) txt = txt.substr (0, (size_t) ((W - 52) / 4 - 2)) + "..";
    font::drawRight (c, W - 4, readoutY, txt, col);

    // signature
    font::drawText (c, 4, readoutY, "BY N-", pal::smoke);
    font::drawText (c, 4 + 5 * 4, readoutY, "F", pal::blood);
    font::drawText (c, 4 + 6 * 4, readoutY, ".PRO", pal::smoke);
}

void OmenEditor::drawSky (Canvas& c)
{
    const int cx = (int) cloudX;
    for (int y = 0; y < stageH; ++y)
        for (int x = 0; x < stageW; ++x)
        {
            RGB col = mix (0x06060b, 0x13131d, (float) y / (float) groundY);
            // moon
            const float mdx = (float) (x - 148), mdy = (float) (y - 26);
            const float md = std::sqrt (mdx * mdx + mdy * mdy);
            if (md < 9.0f)
            {
                col = mix (0x8e8c86, 0xb8b4a8, juce::jlimit (0.0f, 1.0f, (-mdx - mdy) / 12.0f + 0.5f));
                const int c1 = (x - 145) * (x - 145) + (y - 28) * (y - 28), c2 = (x - 151) * (x - 151) + (y - 22) * (y - 22);
                if (c1 < 5 || c2 < 2 || (x == 150 && y == 30)) col = mix (col, 0x5a5852, 0.55f);
            }
            else if (md < 16.0f && Canvas::bayer (x, y, 0.25f * (1.0f - (md - 9.0f) / 7.0f))) col = mix (col, 0x3a3a48, 0.6f);

            if (y < cloudH)
            {
                const float d = cloud[(size_t) (y * cloudW + ((x + cx) % cloudW))];
                if (d > 0.0f)
                {
                    RGB cl = mix (0x101019, 0x1d1d2a, d);
                    cl = mix (cl, 0x7c84a8, flash * d * 0.8f);
                    if (Canvas::bayer (x, y, std::min (1.0f, d * 1.6f))) col = cl;
                }
            }
            if (flash > 0.01f) col = mix (col, 0x384060, flash * 0.45f);
            c.set (x, y, col);
        }
}

void OmenEditor::drawBolts (Canvas& c)
{
    for (const auto& b : bolts)
    {
        if (b.life <= 0.0f) continue;
        const float k = b.life / b.maxLife;
        const float flick = std::sin (b.life * 90.0f) > -0.3f ? 1.0f : 0.35f;
        const float inten = std::min (1.0f, k * 1.6f) * flick;
        if (inten < 0.05f) continue;
        auto seg = [&] (juce::Point<float> a, juce::Point<float> e, bool core)
        {
            const int x0 = (int) a.x, y0 = (int) a.y, x1 = (int) e.x, y1 = (int) e.y;
            int dx = std::abs (x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -std::abs (y1 - y0), sy = y0 < y1 ? 1 : -1;
            int err = dx + dy, x = x0, y = y0;
            for (;;)
            {
                if (x >= 0 && x < stageW)
                {
                    c.add (x - 1, y, omenpal::bolt, 0.25f * inten);
                    c.add (x + 1, y, omenpal::bolt, 0.25f * inten);
                    c.set (x, y, mix (c.get (x, y), core ? omenpal::hot : omenpal::bolt, inten));
                }
                if (x == x1 && y == y1) break;
                const int e2 = 2 * err;
                if (e2 >= dy) { err += dy; x += sx; }
                if (e2 <= dx) { err += dx; y += sy; }
            }
        };
        for (int i = 1; i < b.n; ++i) seg (b.pts[(size_t) i - 1], b.pts[(size_t) i], true);
        for (int i = 1; i < b.branchN; ++i) seg (b.branch[(size_t) i - 1], b.branch[(size_t) i], false);
    }
}

void OmenEditor::drawGround (Canvas& c, int ox, int oy)
{
    const RGB rim = mix (0x1a1a22, 0x6a7090, flash);
    for (int x = 0; x < stageW; ++x)
    {
        const int top = hillY (x - ox) + oy;
        for (int y = top; y < stageH; ++y)
        {
            RGB col = y == top ? rim : (hash (x - ox, y - oy) % 9u == 0u ? (RGB) 0x0f0f14 : (RGB) 0x0a0a0d);
            // light from the open coffin on the ground
            const float dx = (float) (x - coffinCx - ox) / (30.0f + 40.0f * spread), dy = (float) (y - top - 2) / 10.0f;
            const float d = dx * dx + dy * dy;
            if (d < 1.0f && glow > 0.02f && Canvas::bayer (x, y, glow * 0.7f * (1.0f - d))) col = mix (col, omenpal::bolt, 0.25f);
            c.set (x, y, col);
        }
    }

    // tombstones / crosses (silhouettes, rim-lit by lightning)
    auto stone = [&] (int x0, int w, int h)
    {
        const int base = hillY (x0) + 1;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const float rx = ((float) x - (float) (w - 1) * 0.5f) / ((float) w * 0.5f);
                if (y < w / 2 && rx * rx + (float) ((w / 2 - y) * (w / 2 - y)) / (float) (w * w / 4) > 1.0f) continue;
                const bool edge = x == 0 || y == 0;
                c.set (x0 + x + ox, base - h + y + oy, edge ? mix (0x15141b, 0x8088a8, flash) : (RGB) 0x0d0d12);
            }
    };
    auto cross = [&] (int x0, int h)
    {
        const int base = hillY (x0) + 1;
        const RGB col = mix (0x111117, 0x7078a0, flash * 0.8f);
        c.fillRect (x0 + ox, base - h + oy, 2, h, col);
        c.fillRect (x0 - 2 + ox, base - h + 3 + oy, 6, 2, col);
    };
    stone (150, 9, 11);
    cross (166, 12);
    stone (74, 7, 8);
    cross (88, 9);
    cross (6, 10);
}

void OmenEditor::drawGallows (Canvas& c, int ox, int oy)
{
    const RGB dark = 0x15131a, lit = mix (0x2a2630, 0x8a90b0, flash);
    const int postX = 22, beamY = 46, base = hillY (postX);
    // platform with legs
    const int platY = base - 12;
    c.fillRect (12 + ox, platY + oy, 52, 3, dark);
    c.hline (12 + ox, 63 + ox, platY + oy, lit);
    for (int lx : { 14, 36, 60 }) c.fillRect (lx + ox, platY + 3 + oy, 2, hillY (lx) - platY - 2, dark);
    // trapdoor seam
    c.vline (50 + ox, platY + oy, platY + 2 + oy, 0x0a0a0d);
    // post, beam, brace
    c.fillRect (postX + ox, beamY + oy, 3, platY - beamY, dark);
    c.vline (postX + ox, beamY + oy, platY + oy, lit);
    c.fillRect (postX - 2 + ox, beamY + oy, 42, 3, dark);
    c.hline (postX - 2 + ox, postX + 39 + ox, beamY + oy, lit);
    c.line (postX + 2 + ox, beamY + 15 + oy, postX + 14 + ox, beamY + 3 + oy, dark);
    c.line (postX + 3 + ox, beamY + 15 + oy, postX + 15 + ox, beamY + 3 + oy, dark);

    // rope + noose
    const float ang = noose * 0.6f;
    const float ax = (float) (postX + 34 + ox), ay = (float) (beamY + 3 + oy);
    const float len = 26.0f;
    const float ex = ax + std::sin (ang) * len, ey = ay + std::cos (ang) * len;
    const RGB rope = mix (0x4a4034, 0xa8a4b8, flash * 0.6f);
    c.line ((int) ax, (int) ay, (int) std::lround (ex), (int) std::lround (ey), rope);
    const float ncx = ex + std::sin (ang) * 4.0f, ncy = ey + std::cos (ang) * 4.0f;
    for (int k = 0; k < 20; ++k)
    {
        const float a = (float) k / 20.0f * 6.2831853f;
        c.set ((int) std::lround (ncx + std::cos (a) * 2.5f), (int) std::lround (ncy + std::sin (a) * 3.5f), rope);
    }
    c.set ((int) std::lround (ex), (int) std::lround (ey) + 1, mix (rope, pal::voidC, 0.3f)); // knot
}

void OmenEditor::drawCoffin (Canvas& c, int ox, int oy)
{
    const int cx = coffinCx + ox, top = coffinTop + oy;
    const int midY = top + coffinH / 2;

    auto inside = [&] (float lx, float v) { return v >= 0.0f && v <= (float) coffinH && std::abs (lx - (float) cx) <= halfWidth (v); };

    // box: back silhouette offset up-right (the side wall shows between back and front)
    for (int v = 0; v <= coffinH; ++v)
    {
        const int hw = (int) std::lround (halfWidth ((float) v));
        for (int x = cx - hw + 4; x <= cx + hw + 4; ++x)
        {
            const bool edge = x >= cx + hw + 3 || v == 0;
            c.set (x, top + v - 3, edge ? mix (woodEdge, 0x6a6a88, flash * 0.6f) : woodDark);
        }
    }

    // interior: lining, the figure, light
    for (int v = 0; v <= coffinH; ++v)
    {
        const float hwF = halfWidth ((float) v);
        const int hw = (int) std::lround (hwF);
        for (int x = cx - hw; x <= cx + hw; ++x)
        {
            const int y = top + v;
            const bool rim = x <= cx - hw + 1 || x >= cx + hw - 1 || v <= 1 || v >= coffinH - 1;
            if (rim) { c.set (x, y, x <= cx - hw + 1 ? woodHi : wood); continue; }
            const float rx = (float) (x - cx);
            // light: from inside, strongest around the chest
            const float ldx = rx / (hwF + 1.0f), ldy = ((float) v - 40.0f) / 60.0f;
            const float ld = std::sqrt (ldx * ldx + ldy * ldy);
            RGB col = (hash (x - ox, v) % 7u == 0u) ? mix (lining, pal::voidC, 0.4f) : lining;
            if (Canvas::bayer (x, y, glow * (1.1f - ld))) col = mix (omenpal::dim, omenpal::bolt, glow * (1.0f - ld) * 0.8f);
            if (Canvas::bayer (x, y, glow * (0.7f - ld) * 1.2f)) col = mix (omenpal::bolt, omenpal::hot, glow);

            // the figure (dark, backlit)
            const float hx = rx / 6.0f, hy = ((float) v - 22.0f) / 8.5f;
            const float bodyW = std::min (hwF - 4.0f, 15.0f) * std::clamp (((float) v - 30.0f) / 10.0f, 0.0f, 1.0f);
            const bool head = hx * hx + hy * hy <= 1.0f;
            const bool neck = v >= 29 && v <= 33 && std::abs (rx) <= 2.5f;
            const bool body = v >= 31 && std::abs (rx) <= bodyW;
            if (head || neck || body)
            {
                col = 0x07070a;
                // rim light on the figure's outline
                const bool outline = (head && hx * hx + hy * hy > 0.7f) || (body && std::abs (rx) > bodyW - 1.2f);
                if (outline && glow > 0.15f) col = mix (col, omenpal::bolt, glow * 0.5f);
                // eyes
                if (v >= 21 && v <= 22 && (x == cx - 3 || x == cx - 2 || x == cx + 2 || x == cx + 3) && eyes > 0.03f)
                    col = mix (omenpal::dim, eyes > 0.7f ? omenpal::hot : omenpal::bolt, std::min (1.0f, eyes * 1.5f));
                // ribs glint
                if (body && v > 38 && v < 66 && (v % 5) == 0 && std::abs (rx) < bodyW - 3.0f && glow > 0.3f)
                    col = mix (col, 0x9a96a6, (glow - 0.3f) * 0.6f);
            }
            c.set (x, y, col);
        }
    }

    // lid: rotates about a vertical axis at the left shoulder, swings towards the viewer (perspective grows its
    // free edge); beyond 90 degrees the quilted inner face shows.
    const float th = juce::degreesToRadians (lid);
    const float co = std::cos (th), si = std::sin (th);
    const int axisX = cx - 22;
    constexpr float lidW = 44.0f;
    std::array<int, 140> edgeX;
    edgeX.fill (-1);
    if (std::abs (co) > 0.025f)
    {
        const int xr0 = co > 0.0f ? axisX : axisX + (int) std::floor (co * lidW) - 1;
        const int xr1 = co > 0.0f ? axisX + (int) std::ceil (co * lidW) + 1 : axisX;
        for (int y = top - 10; y <= top + coffinH + 10; ++y)
            for (int x = xr0; x <= xr1; ++x)
            {
                const float u = ((float) x + 0.5f - (float) axisX) / co;
                if (u < 0.0f || u > lidW) continue;
                const float sc = 1.0f + 0.16f * si * u / lidW;
                const float lx = (float) axisX + u;
                const float v = ((float) midY + ((float) y + 0.5f - (float) midY) / sc) - (float) top;
                if (! inside (lx, v)) continue;
                const float hwV = halfWidth (v);
                const float edgeDist = hwV - std::abs (lx - (float) cx);
                const float rel = lx - (float) cx;
                RGB col;
                if (co > 0.0f)
                {
                    // outer face: planks, grain, a silver cross, nails
                    const float light = 0.72f + 0.28f * co + 0.4f * flash;
                    col = ((int) std::floor (lx) - axisX) % 11 == 0 ? woodDark : wood;
                    if (hash ((int) lx, (int) (v * 0.5f)) % 13u == 0u) col = woodDark;
                    if (edgeDist < 1.2f || v < 1.2f || v > (float) coffinH - 1.2f) col = woodHi;
                    const bool crossV = std::abs (rel) <= 1.4f && v >= 14.0f && v <= 74.0f;
                    const bool crossH = v >= 27.0f && v <= 29.6f && std::abs (rel) <= 9.0f;
                    if (crossV || crossH) col = (rel < -0.4f || v < 27.5f) ? mix (silver, 0xd8d4e0, 0.35f) : silver;
                    if (edgeDist >= 2.0f && edgeDist < 3.0f && ((int) v % 24) == 6) col = silver; // nails
                    col = scale (col, std::min (1.6f, light));
                }
                else
                {
                    // inner face: quilted lining
                    col = ((int) (lx * 0.5f) + (int) (v * 0.33f)) % 2 == 0 ? lining : mix (lining, 0x2a1824, 0.7f);
                    if (edgeDist < 1.5f) col = woodDark;
                    if (glow > 0.05f) col = mix (col, omenpal::dim, glow * 0.5f);
                }
                c.set (x, y, col);
                const int row = y - (top - 10);
                if (row >= 0 && row < (int) edgeX.size()) edgeX[(size_t) row] = co > 0.0f ? std::max (edgeX[(size_t) row], x) : edgeX[(size_t) row];
            }
    }
    // lid thickness at the free edge (seen as it swings towards the viewer)
    const int thick = (int) std::ceil (3.0f * si);
    if (co > -0.05f && thick > 0)
        for (int row = 0; row < (int) edgeX.size(); ++row)
            if (edgeX[(size_t) row] >= 0)
                for (int k = 1; k <= thick; ++k)
                    c.set (edgeX[(size_t) row] + k, top - 10 + row, k == thick ? woodEdge : mix (woodHi, 0x8088a8, flash * 0.5f));
}

void OmenEditor::drawParticles (Canvas& c, int ox, int oy)
{
    for (const auto& pt : parts)
    {
        if (pt.life <= 0.0f) continue;
        const float k = pt.life / pt.maxLife;
        const int x = (int) pt.x + ox, y = (int) pt.y + oy;
        if (pt.fog)
        {
            const float a = std::min (1.0f, k * 1.5f) * std::min (1.0f, (1.0f - k) * 4.0f) * (0.25f + 0.5f * glow);
            for (int j = -1; j <= 1; ++j)
                for (int i = -2; i <= 2; ++i)
                    if (Canvas::bayer (x + i, y + j, a * (1.0f - 0.25f * (float) (std::abs (i) + std::abs (j)))))
                        c.blend (x + i, y + j, omenpal::bolt, 0.18f);
        }
        else if (Canvas::bayer (x, y, std::min (1.0f, k * 2.0f)))
            c.set (x, y, mix (0x6a5c50, 0x3a3230, 1.0f - k));
    }
}

void OmenEditor::drawTitle (Canvas& c)
{
    const RGB base = mix (pal::bone, omenpal::hot, flash);
    for (const auto& g : title)
        for (int j = 0; j < glyphH; ++j)
            for (int i = 0; g.rows[j][i] != 0; ++i)
            {
                if (g.rows[j][i] != '#') continue;
                const float down = (float) j / (float) glyphH;
                c.fillRect (g.x + i * titleScale, titleY + j * titleScale, titleScale, titleScale, mix (base, pal::smoke, down * 0.6f));
                if (j + 1 >= glyphH || g.rows[j + 1][i] != '#')
                    c.hline (g.x + i * titleScale + 1, g.x + i * titleScale + titleScale, titleY + (j + 1) * titleScale, 0x15141a);
            }
    // the eye in the O: looks towards the coffin, glows with the event, blinks on impacts
    const int px0 = title[0].x + 5 + (int) std::lround (std::sin (time * 0.4f) * 1.0f) + 1, py0 = titleY + 7;
    const float lit = 0.35f + 0.65f * std::max (glow, flash);
    if (shake < 0.6f)
    {
        c.fillRect (px0, py0, 4, 4, mix (omenpal::dim, omenpal::bolt, lit));
        c.fillRect (px0 + 1, py0 + 1, 2, 2, pal::voidC);
        c.set (px0, py0, omenpal::hot);
    }
    else c.hline (px0, px0 + 3, py0 + 2, omenpal::bolt);
    font::drawText (c, 6, 27, "TRANSITION FX", pal::smoke);
}

//==============================================================================
void OmenEditor::drawRain (Canvas& c)
{
    const RGB col = mix (0x3a4058, 0xa8b4e0, flash);
    for (const auto& d : rain)
    {
        if (d.y < 0.0f) continue;
        const int x = (int) d.x, y = (int) d.y;
        for (int k = 0; k < 3; ++k)
            if (x - k / 2 >= 0 && x - k / 2 < stageW) c.blend (x - k / 2, y - k, col, 0.55f - 0.15f * (float) k);
    }
}

void OmenEditor::drawCountdown (Canvas& c)
{
    if (lastCount <= 0) return;
    // the last beats before the drop, big in the sky, flaring on every beat
    const auto txt = std::to_string (lastCount);
    const int sc = 3;
    const int x = 116 - font::textWidth (txt, sc) / 2, y = 12;
    const RGB col = mix (omenpal::dim, omenpal::hot, 0.35f + 0.65f * countPulse);
    for (int j = -1; j <= 5 * sc; ++j)
        for (int i = -1; i <= font::textWidth (txt, sc); ++i)
            c.blend (x + i, y + j, pal::voidC, 0.25f);
    font::drawText (c, x, y, txt, col, sc);
    if (countPulse > 0.5f)
        for (int i = -2; i < font::textWidth (txt, sc) + 2; ++i) c.add (x + i, y + 5 * sc + 1, omenpal::bolt, countPulse * 0.4f);
}

//==============================================================================
void OmenEditor::drawPanel (Canvas& c)
{
    const int x = panelX, y = boxY, w = panelW, h = boxH;
    c.fillRect (x + 1, y + 1, w - 2, h - 2, pal::ink);
    const RGB border = mix (pal::iron, omenpal::dim, 0.3f + 0.7f * std::max (glow, flash * 0.6f));
    c.hline (x + 1, x + w - 2, y, border);
    c.hline (x + 1, x + w - 2, y + h - 1, border);
    c.vline (x, y + 1, y + h - 2, border);
    c.vline (x + w - 1, y + 1, y + h - 2, border);
    for (int i = x + 2; i < x + w - 2; ++i) c.dither (i, 88, pal::ash, 0.5f);
    // units next to the rows
    font::drawText (c, cLen.bounds.getRight() + 3, 63, "BARS", pal::ash);
    font::drawText (c, cLoop.bounds.getRight() + 3, 72, cLoop.getIndex() == 0 ? "NOTE" : "BARS", pal::ash);
    // pitch bend / mod wheel, when in use
    const float bend = proc.meters.bend.load (std::memory_order_relaxed), mod = proc.meters.mod.load (std::memory_order_relaxed);
    std::string pm;
    if (std::abs (bend) > 0.05f) pm += "PB" + std::string (bend > 0.0f ? "+" : "") + juce::String (bend, 1).toStdString();
    if (mod > 0.01f) pm += (pm.empty() ? "" : " ") + std::string ("MW") + std::to_string (juce::roundToInt (mod * 100.0f));
    if (! pm.empty()) font::drawRight (c, x + w - 3, 62, pm, omenpal::bolt);
}

void OmenEditor::drawShape (Canvas& c)
{
    const int x0 = shX, y0 = shY, w = shW, h = shH;
    c.fillRect (x0, y0, w, h, 0x08080b);
    c.rect (x0 - 1, y0 - 1, w + 2, h + 2, mix (pal::iron, omenpal::dim, 0.3f + 0.7f * glow));

    auto& ap = proc.apvts;
    const int t = juce::roundToInt (ap.getRawParameterValue (params::type)->load());
    const float curve = ap.getRawParameterValue (params::curve)->load() * 0.01f;
    const float motion = ap.getRawParameterValue (params::motion)->load() * 0.01f;
    const float range = ap.getRawParameterValue (params::range)->load();
    const int lenIdx = juce::jlimit (0, 6, juce::roundToInt (ap.getRawParameterValue (params::length)->load()));
    const int rateIdx = juce::jlimit (0, 5, juce::roundToInt (ap.getRawParameterValue (params::rate)->load()));
    const int gapIdx = juce::jlimit (0, 4, juce::roundToInt (ap.getRawParameterValue (params::gap)->load()));
    const float slam = ap.getRawParameterValue (params::slam)->load() * 0.01f;
    const float bpm = std::max (20.0f, proc.meters.bpm.load (std::memory_order_relaxed));
    const float barBeats = proc.meters.beatsPerBar.load (std::memory_order_relaxed);
    const float beatSec = 60.0f / bpm;
    const float lenSec = (float) params::lengthBars[lenIdx] * barBeats * beatSec;
    const float gapSec = (float) params::gapBeats[gapIdx] * beatSec;
    const float soundSec = sdsp::Omen::soundSeconds (t, lenSec, gapSec);
    const float rateHz = 1.0f / ((float) params::rateBeats[rateIdx] * beatSec);
    const int soundW = juce::jlimit (8, w, (int) std::lround ((float) w * soundSec / lenSec));

    const int top = y0 + 8, bot = y0 + h - 3, ph = bot - top;
    float gatePh = 0.0f;
    int prevY = -1;
    for (int i = 0; i < soundW; ++i)
    {
        const float phi = ((float) i + 0.5f) / (float) soundW;
        const auto s = sdsp::Omen::shape (t, phi, curve, soundSec);
        // gate pattern (as in the engine)
        float gr = rateHz;
        if (t == sdsp::Omen::riser || t == sdsp::Omen::shepard) gr = rateHz * std::exp2 (3.0f * phi);
        else if (t == sdsp::Omen::downlifter) gr = rateHz * 8.0f * std::exp2 (-3.0f * phi);
        else if (t == sdsp::Omen::reverse) gr = rateHz * 2.0f * std::exp2 (2.0f * phi);
        else if (t == sdsp::Omen::impact) gr = rateHz * 2.0f;
        gatePh += gr * soundSec / (float) soundW;
        float gate = 1.0f;
        if (t != sdsp::Omen::siren && motion > 0.0f)
        {
            const float depth = t == sdsp::Omen::impact ? motion * juce::jlimit (0.0f, 1.0f, phi * soundSec / 0.08f - 1.0f) : motion;
            gate = std::fmod (gatePh, 1.0f) < 0.55f ? 1.0f : 1.0f - depth;
        }
        const int ah = (int) std::lround (s.amp * gate * (float) ph);
        for (int k = 0; k < ah; ++k) c.dither (x0 + i, bot - k, omenpal::dim, k == ah - 1 ? 1.0f : 0.55f);

        float sw = s.sweep;
        if (t == sdsp::Omen::siren)
        {
            const float l = 0.5f - 0.5f * std::cos (6.2831853f * rateHz * soundSec * phi);
            sw = (0.12f * s.sweep + 0.33f * (0.25f + 0.75f * motion) * l) / 0.45f;
        }
        else if (t == sdsp::Omen::shepard)
        {
            const float v = s.sweep * std::max (1.0f, range / 12.0f); // every octave starts over: endless
            sw = 0.15f + 0.7f * (v - std::floor (v));
        }
        const int sy = bot - (int) std::lround (juce::jlimit (0.0f, 1.0f, sw) * (float) ph);
        if (prevY >= 0 && std::abs (prevY - sy) < ph / 2) c.vline (x0 + i, std::min (prevY, sy), std::max (prevY, sy), omenpal::bolt);
        else c.set (x0 + i, sy, omenpal::bolt);
        prevY = sy;
    }

    // gap (silence before the drop) and the slam on the boundary
    if (sdsp::Omen::endsOnBoundary (t))
    {
        for (int i = soundW; i < w; ++i)
            for (int y = top; y <= bot; ++y)
                if (((i + y) & 3) == 0) c.set (x0 + i, y, 0x15151d);
        if (w - soundW >= 16) font::drawCentred (c, x0 + (soundW + w) / 2, bot - 5, "GAP", pal::ash);
        if (slam > 0.01f)
            for (int y = bot - (int) (slam * (float) ph); y <= bot; ++y) c.set (x0 + w - 1, y, omenpal::hot);
    }

    // playhead
    if (active && type == t)
    {
        const int px0 = x0 + juce::jlimit (0, w - 1, (int) (phase * (float) soundW));
        for (int y = top - 1; y <= bot; ++y) c.blend (px0, y, omenpal::hot, 0.55f);
    }

    font::drawText (c, x0 + 2, y0 + 2, shortType (t), pal::smoke);
    const auto lenTxt = params::lengthNames[lenIdx].toUpperCase().toStdString();
    font::drawRight (c, x0 + w - 2, y0 + 2, lenTxt, pal::smoke);

    // status: countdown to the drop (host-locked), bpm otherwise
    std::string st;
    RGB stCol = pal::ash;
    const int cyc = juce::roundToInt (ap.getRawParameterValue (params::cycle)->load());
    if (proc.meters.locked.load (std::memory_order_relaxed))
    {
        const float beats = proc.meters.beatsToDrop.load (std::memory_order_relaxed);
        const int bars = (int) std::floor (beats / barBeats);
        const int rest = (int) std::floor (beats - (float) bars * barBeats) + 1;
        st = "DROP IN " + std::to_string (bars) + "." + std::to_string (rest);
        stCol = beats < barBeats ? omenpal::bolt : pal::smoke;
    }
    else if (cyc > 0) st = "WAITING FOR PLAY";
    else st = std::to_string (juce::roundToInt (bpm)) + " BPM";
    font::drawCentred (c, x0 + w / 2, y0 + 2, st, stCol);
}

void OmenEditor::drawMeter (Canvas& c)
{
    // stereo output: two rows of segments next to the buttons
    const Meter* ms[2] = { &mL, &mR };
    for (int ch = 0; ch < 2; ++ch)
    {
        const Meter& mt = *ms[ch];
        const int y = stripY + ch * 7;
        const int peakSeg = (int) std::lround (mt.peak * meterSegs) - 1;
        for (int s = 0; s < meterSegs; ++s)
        {
            const float pos = (float) (s + 1) / (float) meterSegs;
            RGB col = pos > 0.9f ? omenpal::hot : mix (pal::smoke, omenpal::bolt, pos);
            if (pos > mt.shown + 0.001f) col = 0x141218;
            if (s == peakSeg && mt.peak > 0.02f) col = pal::bone;
            c.fillRect (meterX + s * 3, y, 2, 5, col);
        }
    }
}
