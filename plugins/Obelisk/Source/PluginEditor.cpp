#include "PluginEditor.h"

using namespace px;

namespace
{
// 7x9 title glyphs, drawn at 2x
const char* const gO[] = { ".#####.", "##...##", "##...##", "##...##", "##...##", "##...##", "##...##", "##...##", ".#####." };
const char* const gB[] = { "######.", "##...##", "##...##", "##..##.", "######.", "##...##", "##...##", "##...##", "######." };
const char* const gE[] = { "#######", "##.....", "##.....", "##.....", "######.", "##.....", "##.....", "##.....", "#######" };
const char* const gL[] = { "##.....", "##.....", "##.....", "##.....", "##.....", "##.....", "##.....", "##.....", "#######" };
const char* const gI[] = { "...#...", "..###..", "..###..", "..###..", "..###..", "..###..", "..###..", "..###..", ".#####." }; // a tiny obelisk
const char* const gS[] = { ".######", "##.....", "##.....", "##.....", ".#####.", ".....##", ".....##", ".....##", "######." };
const char* const gK[] = { "##...##", "##..##.", "##.##..", "####...", "###....", "####...", "##.##..", "##..##.", "##...##" };

struct TitleGlyph { const char* const* rows; int x; bool accent; };
constexpr TitleGlyph title[] = { { gO, 8, false }, { gB, 25, false }, { gE, 42, false }, { gL, 59, false },
                                 { gI, 76, true }, { gS, 93, false }, { gK, 110, false } };
constexpr int titleY = 5, titleScale = 2, glyphH = 9;

constexpr int panelX = 180, panelY = 69, panelW = 218, panelH = 134;
constexpr int spX = 182, spY = 14, spW = 214, spH = 44;
constexpr int legendY = 62;
constexpr int readoutY = 231;
constexpr float spTop = 0.0f, spBottom = -60.0f;
constexpr int meterX = 365, meterTop = 155, meterSegs = 10;
constexpr int kx0 = 184, kStep = 35;
constexpr int scopeX = 184, scopeY = 131, scopeW = 210, scopeH = 17;

const char* const layerNames[ObeliskMeters::layers] = { "CORE", "SUB", "FIFTH", "SWARM", "WIND", "CHOIR", "BELLS", "SHIMR" };

float gainToDb (float g) noexcept { return juce::Decibels::gainToDecibels (g, -100.0f); }
float noteToHz (float n) noexcept { return 440.0f * std::exp2 ((n - 69.0f) / 12.0f); }

uint32_t hash (int x, int y) noexcept
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

float sq (float v) noexcept { return v * v; }
float smoothstep (float u) noexcept { u = juce::jlimit (0.0f, 1.0f, u); return u * u * (3.0f - 2.0f * u); }

/** Smooth value noise 0..1 on an integer lattice. */
float vnoise (float x, float y) noexcept
{
    const float fx = std::floor (x), fy = std::floor (y);
    const int xi = (int) fx, yi = (int) fy;
    const float tx = smoothstep (x - fx), ty = smoothstep (y - fy);
    auto h = [] (int a, int b) { return (float) (hash (a, b) & 0xffffu) * (1.0f / 65535.0f); };
    const float a = h (xi, yi), b = h (xi + 1, yi), c = h (xi, yi + 1), d = h (xi + 1, yi + 1);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}

/** Half width of the monolith at local row v (pyramidion above the shoulder). */
int halfWidth (int v) noexcept
{
    constexpr int shoulder = 16;
    if (v < shoulder) return v * 21 / shoulder;
    return 21 + (v - shoulder) * 5 / 144;
}

// Crack polylines in design units (u = -12..12 across the shaft, v = 0..116 apex to base); scaled when plotted.
struct Pt { int u, v; };
int su (int u) noexcept { return (int) std::lround ((float) u * 1.75f); }
int sv (int v) noexcept { return (int) std::lround ((float) v * 1.38f); }

constexpr Pt crCore1[] = { { 0, 48 }, { 0, 72 } };                       // the rune: a stave with two pairs of arms
constexpr Pt crCore2[] = { { -5, 49 }, { 0, 55 }, { 5, 49 } };
constexpr Pt crCore3[] = { { -5, 71 }, { 0, 65 }, { 5, 71 } };
constexpr Pt crSub[]   = { { -12, 101 }, { -9, 99 }, { -6, 102 }, { -2, 100 }, { 2, 103 }, { 6, 100 }, { 9, 102 }, { 12, 99 } };
constexpr Pt crFifA[]  = { { -11, 78 }, { -8, 80 }, { -3, 81 }, { 2, 84 }, { 7, 85 }, { 11, 88 } };
constexpr Pt crFifB[]  = { { -11, 83 }, { -7, 85 }, { -2, 86 }, { 3, 89 }, { 8, 90 }, { 11, 93 } };
constexpr Pt crSw1[]   = { { -2, 16 }, { 0, 20 }, { -1, 25 }, { 2, 29 }, { 1, 34 }, { 3, 40 } };
constexpr Pt crSw2[]   = { { 0, 20 }, { -5, 23 }, { -8, 27 } };
constexpr Pt crSw3[]   = { { 2, 29 }, { 6, 26 }, { 9, 30 } };
constexpr Pt crSw4[]   = { { -1, 25 }, { -5, 31 }, { -4, 37 } };
constexpr Pt crSw5[]   = { { 1, 34 }, { 6, 38 } };
constexpr Pt crWind[]  = { { -9, 40 }, { -10, 46 }, { -9, 52 }, { -11, 58 }, { -10, 64 }, { -11, 70 }, { -10, 75 } };
constexpr Pt crCh1[]   = { { 8, 42 }, { 11, 43 } };
constexpr Pt crCh2[]   = { { 7, 46 }, { 11, 47 } };
constexpr Pt crCh3[]   = { { 8, 50 }, { 11, 51 } };
constexpr Pt crSh1[]   = { { 0, 2 }, { -8, 11 } };
constexpr Pt crSh2[]   = { { 0, 2 }, { 8, 11 } };
constexpr Pt crSh3[]   = { { 0, 2 }, { 0, 7 } };

// where the swarm partials sparkle (one per partial, low harmonics at the bottom of the network)
constexpr Pt sparkAt[ObeliskMeters::partials] = { { 3, 40 }, { 6, 38 }, { -4, 37 }, { 1, 34 }, { -5, 31 }, { 9, 30 },
                                                  { 2, 29 }, { -8, 27 }, { -1, 25 }, { -2, 16 } };

// fissures in the ground in front of the base (relative to the centre / base), lit by the sub
constexpr Pt gfA[] = { { -20, 1 }, { -27, 5 }, { -36, 4 }, { -45, 10 }, { -58, 12 } };
constexpr Pt gfB[] = { { 18, 1 }, { 25, 7 }, { 34, 8 }, { 41, 16 }, { 50, 21 } };
constexpr Pt gfC[] = { { -1, 2 }, { -3, 10 }, { 1, 18 }, { -1, 26 } };

// standing stones (one per voice slot): x, ground y, height
struct Stone { int x, y, h; };
constexpr Stone stones[ObeliskMeters::slots] = { { 16, 226, 22 }, { 160, 228, 22 }, { 36, 208, 16 }, { 140, 209, 16 },
                                                 { 50, 191, 12 }, { 126, 193, 12 }, { 20, 183, 10 }, { 156, 184, 10 },
                                                 { 57, 175, 8 }, { 119, 176, 8 }, { 38, 166, 6 }, { 138, 167, 6 } };
} // namespace

//==============================================================================
void ObeliskEditor::Meter::feed (float norm, float v, float dt, float attack, float release) noexcept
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
px::Knob& ObeliskEditor::addKnob (const char* id, const char* shortName, const char* longName, const char* unit, int pg, int x, int y)
{
    auto k = std::make_unique<px::Knob> (*proc.apvts.getParameter (id), shortName, longName, unit, obeliskpal::glow);
    k->bounds = { x, y, 32, 32 };
    k->hot = obeliskpal::hot;
    k->unlit = obeliskpal::dim;
    if (pg >= 0) pageWidgets[pg].push_back (k.get());
    knobs.push_back (std::move (k));
    return *knobs.back();
}

ObeliskEditor::ObeliskEditor (ObeliskProcessor& p)
    : PixelEditor (p, W, H, (int) p.apvts.state.getProperty ("uiScale", 3)),
      proc (p),
      handle (*p.apvts.getParameter (params::unrest), *p.apvts.getParameter (params::depth)),
      bypass (*p.apvts.getParameter (params::bypass), "BYP", obeliskpal::glow)
{
    using namespace params;
    auto& ap = p.apvts;
    handle.bounds    = { mcx - 30, apexY - 2, 60, baseY - apexY + 4 };
    presetSel.bounds = { 204, 3, 160, 7 };
    bypass.bounds    = { 372, 73, 22, 5 };
    tabs.bounds      = { 184, 72, 160, 7 };
    tabs.tabs        = { "LAYERS", "VOICE", "FILTER", "MOTION" };
    tabs.onChange    = [this] (int t) { setPage (t); };

    auto col = [] (int i) { return kx0 + i * kStep; };

    // LAYERS
    addKnob (core,    "CORE",  "CORE",    "%", layersPage, col (1), 85);
    addKnob (sub,     "SUB",   "SUB",     "%", layersPage, col (2), 85);
    addKnob (fifth,   "FIFTH", "FIFTH",   "%", layersPage, col (3), 85);
    addKnob (swarm,   "SWARM", "SWARM",   "%", layersPage, col (4), 85);
    addKnob (wind,    "WIND",  "WIND",    "%", layersPage, col (1), 117);
    addKnob (choir,   "CHOIR", "CHOIR",   "%", layersPage, col (2), 117);
    addKnob (bells,   "BELLS", "BELLS",   "%", layersPage, col (3), 117);
    addKnob (shimmer, "SHIMR", "SHIMMER", "%", layersPage, col (4), 117);

    // VOICE
    cMode = std::make_unique<px::Choice> (*ap.getParameter (mode), "MODE", modeNames, obeliskpal::glow);
    cMode->bounds = { 184, 86, cMode->getPreferredWidth(), 7 };
    chordSel = std::make_unique<ParamStepper> (*ap.getParameter (chord), chordNames);
    chordSel->bounds = { 306, 86, 90, 7 };
    chordSel->onClick = [this] { showStepperMenu (*chordSel); };
    pageWidgets[voicePage].push_back (cMode.get());
    pageWidgets[voicePage].push_back (chordSel.get());
    addKnob (root,    "ROOT",  "ROOT",    "",   voicePage, col (0), 100);
    addKnob (tune,    "TUNE",  "TUNE",    "CT", voicePage, col (1), 100);
    addKnob (glide,   "GLIDE", "GLIDE",   "S",  voicePage, col (2), 100);
    addKnob (attack,  "ATK",   "ATTACK",  "S",  voicePage, col (3), 100);
    addKnob (release, "REL",   "RELEASE", "S",  voicePage, col (4), 100);
    addKnob (width,   "WIDTH", "WIDTH",   "%",  voicePage, col (5), 100);

    // FILTER
    cFtype = std::make_unique<px::Choice> (*ap.getParameter (ftype), "TYPE", filterNames, obeliskpal::glow);
    cFtype->bounds = { 184, 86, cFtype->getPreferredWidth(), 7 };
    pageWidgets[filterPage].push_back (cFtype.get());
    addKnob (cutoff, "CUT",   "CUTOFF",     "HZ", filterPage, col (1), 100);
    addKnob (reso,   "RESO",  "RESONANCE",  "%",  filterPage, col (2), 100);
    addKnob (drive,  "DRIVE", "DRIVE",      "%",  filterPage, col (3), 100);
    addKnob (fenv,   "F.ENV", "FILTER ENV", "%",  filterPage, col (4), 100);

    // MOTION
    cShape = std::make_unique<px::Choice> (*ap.getParameter (mshape), "LFO", shapeNames, obeliskpal::glow);
    cShape->bounds = { 184, 86, cShape->getPreferredWidth(), 7 };
    syncSel = std::make_unique<ParamStepper> (*ap.getParameter (msync), syncNames);
    syncSel->bounds = { 336, 86, 60, 7 };
    syncSel->onClick = [this] { showStepperMenu (*syncSel); };
    pageWidgets[motionPage].push_back (cShape.get());
    pageWidgets[motionPage].push_back (syncSel.get());
    addKnob (mrate,  "RATE",  "MOTION RATE",     "HZ", motionPage, col (0), 97);
    addKnob (mcut,   ">CUT",  "MOTION > CUTOFF", "%",  motionPage, col (1), 97);
    addKnob (mpan,   ">PAN",  "MOTION > PAN",    "%",  motionPage, col (2), 97);
    addKnob (mlevel, ">LVL",  "MOTION > LEVEL",  "%",  motionPage, col (3), 97);
    addKnob (mpitch, ">PTCH", "MOTION > PITCH",  "%",  motionPage, col (4), 97);
    addKnob (orbit,  "ORBIT", "ORBIT",           "%",  motionPage, col (5), 97);

    // global
    addKnob (params::depth,  "DEPTH", "DEPTH",  "%",  -1, col (0), 154);
    addKnob (params::unrest, "UNRST", "UNREST", "%",  -1, col (1), 154);
    addKnob (space,  "SPACE", "SPACE",  "%",  -1, col (2), 154);
    addKnob (params::surge,  "SURGE", "SURGE",  "%",  -1, col (3), 154);
    addKnob (output, "OUT",   "OUTPUT", "DB", -1, col (4), 154);

    presetSel.accent = obeliskpal::glow;
    presetSel.getText = [this] { return proc.getProgramName (proc.getCurrentProgram()) + (proc.isPresetModified() ? "*" : ""); };
    presetSel.onStep = [this] (int dir) { proc.setCurrentProgram ((proc.getCurrentProgram() + dir + presets::count) % presets::count); };
    presetSel.onClick = [this] { showPresetMenu(); };

    for (auto* ch : { cMode.get(), cFtype.get(), cShape.get() }) { ch->hot = obeliskpal::hot; ch->dim = obeliskpal::dim; }

    addWidget (handle);
    addWidget (presetSel);
    addWidget (bypass);
    addWidget (tabs);
    for (auto& k : knobs) addWidget (*k);
    for (px::Widget* w : { (px::Widget*) cMode.get(), (px::Widget*) chordSel.get(), (px::Widget*) cFtype.get(),
                           (px::Widget*) cShape.get(), (px::Widget*) syncSel.get() })
        addWidget (*w);
    setPage ((int) p.apvts.state.getProperty ("page", 0));

    this->depth  = ap.getRawParameterValue (params::depth)->load() * 0.01f;
    this->unrest = ap.getRawParameterValue (params::unrest)->load() * 0.01f;
    layerDb.fill (-60.0f);
    buildCracks();

    // scatter some dust so the plain is not empty on the first frame
    for (int i = 0; i < 30; ++i)
    {
        auto& d = dust[(size_t) i];
        d.x = rnd() * (float) stageW; d.y = (float) horizonY - 36.0f + rnd() * 80.0f;
        d.vx = 4.0f + rnd() * 6.0f; d.vy = 0.0f;
        d.maxLife = d.life = 6.0f + rnd() * 6.0f;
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

ObeliskEditor::~ObeliskEditor()
{
    if (splash.isActive()) proc.splashSound.stop();
}

void ObeliskEditor::setPage (int pg)
{
    page = juce::jlimit (0, numPages - 1, pg);
    tabs.index = page;
    for (int i = 0; i < numPages; ++i)
        for (auto* w : pageWidgets[i]) w->visible = i == page;
    proc.apvts.state.setProperty ("page", page, nullptr);
}

void ObeliskEditor::showPresetMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("PRESETS");
    for (int i = 0; i < presets::count; ++i)
        menu.addItem (i + 1, presets::factory[i].name, true, i == proc.getCurrentProgram());

    const auto sb = presetSel.bounds * getPixelScale();
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (sb)),
                        [safe = juce::Component::SafePointer<ObeliskEditor> (this)] (int result)
                        {
                            if (safe != nullptr && result > 0)
                            {
                                safe->proc.setCurrentProgram (result - 1);
                                safe->presetSel.flashNow();
                            }
                        });
}

void ObeliskEditor::showStepperMenu (ParamStepper& st)
{
    juce::PopupMenu menu;
    const auto& items = st.getItems();
    for (int i = 0; i < items.size(); ++i) menu.addItem (i + 1, items[i], true, i == st.getIndex());
    const auto sb = st.bounds * getPixelScale();
    const bool isChord = &st == chordSel.get();
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (sb)),
                        [safe = juce::Component::SafePointer<ObeliskEditor> (this), isChord] (int result)
                        {
                            if (safe == nullptr || result <= 0) return;
                            (isChord ? safe->chordSel : safe->syncSel)->choose (result - 1);
                        });
}

void ObeliskEditor::advanceForTest (float seconds)
{
    constexpr float dt = 1.0f / 60.0f;
    for (float t = 0.0f; t < seconds; t += dt)
    {
        time += dt;
        handle.update (dt); presetSel.update (dt); bypass.update (dt); tabs.update (dt);
        for (auto& k : knobs) k->update (dt);
        for (px::Widget* w : { (px::Widget*) cMode.get(), (px::Widget*) chordSel.get(), (px::Widget*) cFtype.get(),
                               (px::Widget*) cShape.get(), (px::Widget*) syncSel.get() })
            w->update (dt);
        tick (dt);
        if (splash.isActive()) splash.update (dt);
    }
}

float ObeliskEditor::rnd() noexcept
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return (float) (rngState >> 8) * (1.0f / 16777216.0f);
}

float ObeliskEditor::crackLight() const noexcept
{
    float s = 0.0f;
    for (int i = 0; i < ObeliskMeters::layers; ++i) s += bright[(size_t) i] * (i == 0 ? 1.2f : i == 4 ? 0.6f : 0.8f);
    return juce::jlimit (0.0f, 1.0f, s / 3.2f);
}

int ObeliskEditor::sinkPx() const noexcept { return (int) std::lround (depth * (float) maxSink); }

//==============================================================================
void ObeliskEditor::buildCracks()
{
    auto plot = [this] (int u, int v, int id)
    {
        if (v < 0 || v >= MH || std::abs (u) > halfWidth (v) - 1 || u < -MW / 2 || u >= MW / 2) return;
        crackId[(size_t) v][(size_t) (u + MW / 2)] = (uint8_t) id;
    };
    auto seg = [&] (int x0, int y0, int x1, int y1, int id, bool thick)
    {
        const int dx = std::abs (x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -std::abs (y1 - y0), sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        for (;;)
        {
            plot (x0, y0, id);
            if (thick && std::abs (x0) < 19) plot (x0, y0 + 1, id);
            if (x0 == x1 && y0 == y1) break;
            const int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    };
    auto poly = [&] (const Pt* pts, int n, int id, bool thick)
    {
        for (int k = 0; k + 1 < n; ++k) seg (su (pts[k].u), sv (pts[k].v), su (pts[k + 1].u), sv (pts[k + 1].v), id, thick);
    };
#define POLY(a, id, thick) poly (a, (int) std::size (a), id, thick)
    POLY (crCore1, 1, false); POLY (crCore2, 1, false); POLY (crCore3, 1, false);
    POLY (crSub, 2, true);
    POLY (crFifA, 3, false); POLY (crFifB, 3, false);
    POLY (crSw1, 4, false); POLY (crSw2, 4, false); POLY (crSw3, 4, false); POLY (crSw4, 4, false); POLY (crSw5, 4, false);
    POLY (crWind, 5, false);
    POLY (crCh1, 6, true); POLY (crCh2, 6, true); POLY (crCh3, 6, true);
    POLY (crSh1, 8, false); POLY (crSh2, 8, false); POLY (crSh3, 8, false);
#undef POLY
    // the bell ring around the rune
    ringV = sv (60);
    for (int a = 0; a < 160; ++a)
    {
        const float ang = 6.2831853f * (float) a / 160.0f;
        plot ((int) std::lround (14.0f * std::cos (ang)), ringV + (int) std::lround (11.0f * std::sin (ang)), 7);
    }

    // halo: the nearest crack within two pixels
    for (int v = 0; v < MH; ++v)
        for (int u = -MW / 2; u < MW / 2; ++u)
        {
            int best = 9, id = 0;
            for (int dv = -2; dv <= 2; ++dv)
                for (int du = -2; du <= 2; ++du)
                {
                    const int vv = v + dv, uu = u + du;
                    if (vv < 0 || vv >= MH || uu < -MW / 2 || uu >= MW / 2) continue;
                    const int c = crackId[(size_t) vv][(size_t) (uu + MW / 2)];
                    if (c == 0) continue;
                    const int dist = std::max (std::abs (du), std::abs (dv));
                    if (dist < best) { best = dist; id = c; }
                }
            haloId[(size_t) v][(size_t) (u + MW / 2)] = (uint8_t) id;
            haloDist[(size_t) v][(size_t) (u + MW / 2)] = (uint8_t) best;
        }

    for (int i = 0; i < ObeliskMeters::partials; ++i) sparkPos[(size_t) i] = { su (sparkAt[i].u), sv (sparkAt[i].v) };
}

//==============================================================================
void ObeliskEditor::tick (float dt)
{
    auto& ap = proc.apvts;
    depth  += (ap.getRawParameterValue (params::depth)->load() * 0.01f - depth) * ease (dt, 8.0f);
    unrest += (ap.getRawParameterValue (params::unrest)->load() * 0.01f - unrest) * ease (dt, 8.0f);
    auto& m = proc.meters;
    auto follow = [dt] (float& v, float target, float speed) { v += (target - v) * ease (dt, speed); };

    for (int i = 0; i < ObeliskMeters::layers; ++i)
    {
        const float db = gainToDb (m.layer[(size_t) i].exchange (0.0f));
        const float target = juce::jlimit (0.0f, 1.0f, (db + 44.0f) / 34.0f);
        // stone glows up fast and cools slowly (bells flash: faster)
        bright[(size_t) i] += (target - bright[(size_t) i]) * ease (dt, target > bright[(size_t) i] ? (i == 6 ? 30.0f : 10.0f) : 2.5f);
        follow (layerDb[(size_t) i], std::max (-70.0f, db), 8.0f);
        follow (layerPan[(size_t) i], m.pan[(size_t) i].load (std::memory_order_relaxed), 6.0f);
    }
    for (int i = 0; i < ObeliskMeters::partials; ++i) follow (spark[(size_t) i], m.partial[(size_t) i].load (std::memory_order_relaxed), 12.0f);
    for (int i = 0; i < ObeliskMeters::slots; ++i)
    {
        const float e = m.slotEnv[(size_t) i].load (std::memory_order_relaxed);
        follow (stoneEnv[(size_t) i], e, e > stoneEnv[(size_t) i] ? 14.0f : 4.0f);
        if (e > 0.001f) stoneNote[(size_t) i] = m.slotNote[(size_t) i].load (std::memory_order_relaxed);
    }
    for (int i = 0; i < 3; ++i)
    {
        follow (chaos[(size_t) i], m.chaos[(size_t) i].load (std::memory_order_relaxed), 6.0f);
        follow (formant[(size_t) i], m.formant[(size_t) i].load (std::memory_order_relaxed), 6.0f);
    }
    follow (activity, m.activity.load (std::memory_order_relaxed), 6.0f);
    follow (gust, m.gust.load (std::memory_order_relaxed), 6.0f);
    follow (windHz, m.windHz.load (std::memory_order_relaxed), 6.0f);
    follow (darkHz, m.darkHz.load (std::memory_order_relaxed), 6.0f);
    follow (cutHz, m.cutHz.load (std::memory_order_relaxed), 18.0f);
    const float rh = m.rootHz.load (std::memory_order_relaxed);
    if (rh > 1.0f) follow (rootHz, rh, 10.0f);
    follow (surge, m.surge.load (std::memory_order_relaxed), 6.0f);
    lfo = m.lfo.load (std::memory_order_relaxed);
    lfoPhase = m.lfoPhase.load (std::memory_order_relaxed);
    vib += (std::pow (bright[1], 1.6f) - vib) * ease (dt, 8.0f);
    shakeT += dt;

    const float outDb = gainToDb (m.outPeak.exchange (0.0f));
    mOut.feed ((outDb + 48.0f) / 48.0f, outDb, dt, 60.0f, 7.0f);

    // events: a surge sends a shockwave over the plain, a bell strike a ripple through the sky
    auto spawnWave = [this] (bool sky, float len)
    {
        for (auto& w : waves) if (w.age < 0.0f) { w.age = 0.0f; w.maxAge = len; w.sky = sky; return; }
    };
    const int se = m.surgeEvents.load (std::memory_order_relaxed), bs = m.bellStrikes.load (std::memory_order_relaxed);
    if (lastSurges >= 0 && se != lastSurges)
    {
        spawnWave (false, 2.0f);
        for (int k = 0; k < 18; ++k)
            for (auto& d : dust)
                if (d.life <= 0.0f)
                {
                    d.hop = true; d.x = (float) mcx + (rnd() - 0.5f) * 70.0f; d.ground = (float) baseY + rnd() * 20.0f; d.y = d.ground;
                    d.vx = (d.x - (float) mcx) * 0.6f; d.vy = -(15.0f + 25.0f * rnd()); d.maxLife = d.life = 2.0f;
                    break;
                }
    }
    if (lastStrikes >= 0 && bs != lastStrikes) spawnWave (true, 1.4f);
    lastSurges = se;
    lastStrikes = bs;
    for (auto& w : waves) if (w.age >= 0.0f && (w.age += dt) > w.maxAge) w.age = -1.0f;

    // fog drifts with the unrest (gusts push it), the near band faster (parallax)
    const float drift = (2.0f + 30.0f * unrest * (0.5f + 0.5f * gust)) * (1.0f + 0.3f * chaos[2]) * (1.0f + surge);
    fogFar += dt * drift;
    fogNear += dt * drift * 1.7f;

    // wisp trail
    wispPos = (wispPos + 1) % (int) wispTrail.size();
    {
        const float a = 6.2831853f * lfoPhase;
        wispTrail[(size_t) wispPos] = { (float) mcx + 40.0f * std::sin (a), (float) (apexY + sinkPx() + 70) - 16.0f * lfo + 6.0f * std::cos (a) };
    }

    // dust: carried by the wind across the plain; the sub makes dust hop off the ground
    const float windB = bright[4];
    dustAcc += dt * (1.0f + 25.0f * unrest + 70.0f * unrest * unrest + 30.0f * windB * gust) * (1.0f + 2.0f * surge);
    while (dustAcc >= 1.0f)
    {
        dustAcc -= 1.0f;
        for (auto& d : dust)
            if (d.life <= 0.0f)
            {
                d.hop = false;
                d.x = -2.0f;
                d.y = (float) horizonY - 40.0f + rnd() * ((float) (H - horizonY) + 34.0f);
                d.vx = (6.0f + 70.0f * unrest) * (0.4f + 0.6f * gust) * (0.6f + 0.8f * rnd()) * (1.0f + surge);
                d.vy = (rnd() - 0.5f) * 3.0f;
                d.maxLife = d.life = (float) (stageW + 4) / d.vx + 0.5f;
                break;
            }
    }
    hopAcc += dt * 40.0f * std::max (0.0f, vib - 0.25f);
    while (hopAcc >= 1.0f)
    {
        hopAcc -= 1.0f;
        for (auto& d : dust)
            if (d.life <= 0.0f)
            {
                d.hop = true;
                d.x = (float) mcx + (rnd() - 0.5f) * 110.0f;
                d.ground = (float) baseY - 2.0f + rnd() * 32.0f;
                d.y = d.ground;
                d.vx = (rnd() - 0.5f) * 6.0f + 4.0f * unrest;
                d.vy = -(8.0f + 22.0f * rnd()) * vib;
                d.maxLife = d.life = 2.0f;
                break;
            }
    }
    for (auto& d : dust)
        if (d.life > 0.0f)
        {
            d.life -= dt;
            if (d.hop)
            {
                d.vy += 70.0f * dt;
                if (d.y > d.ground && d.vy > 0.0f) d.life = 0.0f;
            }
            else
            {
                d.vy += (std::sin (time * 1.3f + d.x * 0.09f) * (2.0f + 10.0f * unrest) + chaos[1] * 8.0f * unrest - d.vy) * ease (dt, 2.0f);
                d.vx *= 1.0f + (gust - 0.6f) * 0.5f * dt;
            }
            d.x += d.vx * dt;
            d.y += d.vy * dt;
            if (d.x > (float) stageW + 2.0f || d.x < -4.0f || d.y >= (float) H) d.life = 0.0f;
        }
}

//==============================================================================
void ObeliskEditor::paintScene (Canvas& c)
{
    c.clear (pal::voidC);
    drawSky (c);
    drawFilterGlow (c);
    drawFog (c, false);
    drawGround (c);
    drawWaves (c);
    drawStones (c, false);
    drawWisp (c, false);
    drawMonolith (c);
    drawWisp (c, true);
    drawStones (c, true);
    drawFog (c, true);
    drawDust (c);
    drawTitle (c);

    drawPanel (c);
    drawSpectrum (c);
    drawLegend (c);
    drawMeter (c);
    if (page == motionPage) drawLfoScope (c);
    drawInfo (c);
}

void ObeliskEditor::paintOverlay (Canvas& c)
{
    std::string txt;
    RGB col = pal::bone;
    if (auto* w = getActiveWidget())
        txt = w->getReadout().toUpperCase().toStdString();
    if (txt.empty())
    {
        txt = bypass.isOn() ? "SILENCED" : "DRAG THE OBELISK: X UNREST  Y DEPTH";
        col = pal::smoke;
    }
    font::drawRight (c, W - 4, readoutY, txt, col);

    // signature
    font::drawText (c, 4, readoutY, "BY N-", pal::smoke);
    font::drawText (c, 4 + 5 * 4, readoutY, "F", pal::blood);
    font::drawText (c, 4 + 6 * 4, readoutY, ".PRO", pal::smoke);
}

void ObeliskEditor::drawSky (Canvas& c)
{
    const float L = crackLight();
    const RGB horizon = mix (mix (0x111a1c, 0x07090b, depth), obeliskpal::deep, 0.5f * L);
    const int starRate = (int) std::lround (10.0f * (1.0f - 0.85f * depth));
    for (int y = 0; y < horizonY; ++y)
        for (int x = 0; x < stageW; ++x)
        {
            const float t = std::pow ((float) y / (float) horizonY, 2.2f);
            RGB col = mix (0x040506, horizon, t);
            if (! Canvas::bayer (x, y, t * 0.5f + 0.25f)) col = mix (0x040506, horizon, std::max (0.0f, t - 0.06f));
            const auto h = hash (x, y);
            if (y < horizonY - 8 && (int) (h % 1000u) < starRate)
            {
                const float tw = 0.5f + 0.5f * std::sin (time * (0.6f + (float) (h % 7u) * 0.3f) + (float) (h % 101u));
                col = mix (0x1b1d22, (h >> 11) % 5u == 0u ? (RGB) 0x8a8f96 : (RGB) 0x40444b, tw * (1.0f - 0.6f * depth));
            }
            c.set (x, y, col);
        }
}

void ObeliskEditor::drawFilterGlow (Canvas& c)
{
    // the sky glow is the filter: its edge sits at the (modulated) cutoff, 20 Hz at the horizon, 20 kHz high up
    const int type = cFtype->getIndex();
    const float frac = juce::jlimit (0.0f, 1.0f, std::log (std::max (20.0f, cutHz) / 20.0f) / std::log (1000.0f));
    const float reso = proc.apvts.getRawParameterValue (params::reso)->load() * 0.01f;
    const float edge = (float) horizonY - 6.0f - frac * (float) (horizonY - 40);
    const float amt = 0.25f + 0.75f * std::max (activity, 0.2f);
    for (int x = 0; x < stageW; ++x)
    {
        const float ey = edge + std::sin ((float) x * 0.09f + time * 0.7f) * (0.6f + 2.4f * reso) + std::sin ((float) x * 0.23f - time * 1.3f) * 0.8f;
        for (int y = 30; y < horizonY; ++y)
        {
            const float d = (float) y - ey; // > 0 below the edge
            float l = 0.0f;
            switch (type)
            {
                case 3:  l = d < 0.0f ? 0.32f * std::exp (d / 30.0f) : 0.0f; break;                                  // HP: above
                case 2:  l = 0.38f * std::exp (-sq (d / 7.0f)); break;                                                // BP: around
                case 4:  l = std::abs (d) < 4.0f ? 0.0f : 0.22f * std::exp (-std::abs (d) / 40.0f); break;           // NOTCH: a gap
                default: l = d > 0.0f ? 0.02f + 0.2f * std::pow (d / std::max (8.0f, (float) horizonY - ey), 1.6f) : 0.0f; break; // LP: below
            }
            // resonance: a bright seam on the edge
            const bool seam = std::abs (d) < 1.0f && reso > 0.15f && type != 4;
            if (seam) l = std::max (l, 0.2f + 0.8f * reso);
            l *= amt;
            if (l <= 0.01f) continue;
            if (Canvas::bayer (x, y, l * 1.3f)) c.set (x, y, seam ? mix (obeliskpal::dim, obeliskpal::glow, reso * activity) : mix (obeliskpal::deep, obeliskpal::dim, l));
        }
    }
    // distant ridge in front of the glow
    for (int x = 0; x < stageW; ++x)
    {
        const int rh = 1 + (int) std::lround (4.0f * vnoise ((float) x / 13.0f, 3.5f) + 2.0f * vnoise ((float) x / 5.0f, 9.0f));
        for (int y = horizonY - rh; y < horizonY; ++y) c.set (x, y, 0x08090b);
    }
}

void ObeliskEditor::drawGround (Canvas& c)
{
    const float L = crackLight();
    const float vibAmp = vib * 2.2f;
    // the layers' light on the ground drifts with their orbit
    float pw = 0.0f, ps = 0.0f;
    for (int i = 0; i < ObeliskMeters::layers; ++i) { pw += bright[(size_t) i] * layerPan[(size_t) i]; ps += bright[(size_t) i]; }
    const float lightX = (float) mcx + (ps > 0.01f ? pw / ps : 0.0f) * 40.0f;
    for (int y = horizonY; y < H; ++y)
    {
        const float t = (float) (y - horizonY) / (float) (H - horizonY);
        const int shift = (int) std::lround (vibAmp * t * std::sin (time * 41.0f + (float) y * 1.7f));
        bool furrow = false;
        for (int k = 1; k < 11; ++k)
            if (y == horizonY + (int) std::lround ((float) (k * k) * 0.8f)) furrow = true;
        for (int x = 0; x < stageW; ++x)
        {
            const int hx = x - shift;
            const auto h = hash (hx / (1 + (int) (t * 2.0f)), y);
            RGB col = mix (0x0a0b0d, 0x111215, t);
            if (h % 9u == 0u) col = mix (col, (RGB) 0x17181c, 0.7f);
            if (furrow && Canvas::bayer (hx, y, 0.55f)) col = 0x15161a;
            if (h % 173u == 0u)
            {
                const bool up = vib > 0.3f && std::sin (time * 23.0f + (float) (h % 31u)) > 0.3f;
                c.set (x, y - (up ? 1 : 0), 0x24252a);
                if (! up) { c.set (x, y, 0x24252a); continue; }
            }
            const float d = std::hypot (((float) x - lightX) / 72.0f, ((float) y - (float) baseY - 2.0f) / 20.0f);
            if (d < 1.0f && y >= baseY - 8)
            {
                const float l = sq (1.0f - d) * L;
                if (Canvas::bayer (x, y, l * 1.6f)) col = obeliskpal::deep;
                if (Canvas::bayer (x, y, l * l * 1.5f)) col = mix (obeliskpal::deep, obeliskpal::dim, 0.7f);
            }
            c.set (x, y, col);
        }
    }

    // fissures in the earth, glowing with the sub
    const float sb = bright[1];
    auto fissure = [&] (const Pt* pts, int n)
    {
        for (int k = 0; k + 1 < n; ++k)
        {
            const int x0 = mcx + pts[k].u, y0 = baseY + pts[k].v, x1 = mcx + pts[k + 1].u, y1 = baseY + pts[k + 1].v;
            const int steps = std::max (std::abs (x1 - x0), std::abs (y1 - y0));
            for (int i = 0; i <= steps; ++i)
            {
                const int x = x0 + (x1 - x0) * i / std::max (1, steps), y = y0 + (y1 - y0) * i / std::max (1, steps);
                const float fade = 1.0f - 0.6f * (float) (k * steps + i) / (float) (n * std::max (1, steps));
                const float b = sb * fade;
                c.set (x, y, b > 0.75f ? mix (obeliskpal::glow, obeliskpal::hot, (b - 0.75f) * 3.0f) : mix (0x060607, obeliskpal::glow, b * 1.2f));
                if (b > 0.3f) c.dither (x, y - 1, obeliskpal::dim, (b - 0.3f));
            }
        }
    };
    fissure (gfA, (int) std::size (gfA));
    fissure (gfB, (int) std::size (gfB));
    fissure (gfC, (int) std::size (gfC));
}

void ObeliskEditor::drawWaves (Canvas& c)
{
    for (const auto& w : waves)
    {
        if (w.age < 0.0f) continue;
        const float u = w.age / w.maxAge, fade = 1.0f - u;
        if (w.sky)
        {
            // ripple from the bell ring through the air
            const float r = 10.0f + 70.0f * u;
            const float cy = (float) (apexY + sinkPx() + ringV);
            for (int a = 0; a < 220; ++a)
            {
                const float ang = 6.2831853f * (float) a / 220.0f;
                const int x = (int) std::lround ((float) mcx + r * std::cos (ang)), y = (int) std::lround (cy + r * 0.8f * std::sin (ang));
                if (x < 0 || x >= stageW || y < 0 || y >= horizonY) continue;
                if (y > apexY + sinkPx() && std::abs (x - mcx) <= halfWidth (y - apexY - sinkPx())) continue;
                if (Canvas::bayer (x, y, fade * 0.7f)) c.set (x, y, mix (obeliskpal::dim, obeliskpal::glow, fade * 0.6f));
            }
        }
        else
        {
            // shockwave of a surge over the plain
            const float r = 12.0f + 110.0f * smoothstep (u);
            for (int a = 0; a < 300; ++a)
            {
                const float ang = 6.2831853f * (float) a / 300.0f;
                const int x = (int) std::lround ((float) mcx + r * std::cos (ang)), y = (int) std::lround ((float) baseY + 2.0f + r * 0.22f * std::sin (ang));
                if (x < 0 || x >= stageW || y < horizonY || y >= H) continue;
                if (Canvas::bayer (x, y, fade)) c.set (x, y, mix (obeliskpal::dim, obeliskpal::hot, fade * 0.7f));
            }
        }
    }
}

void ObeliskEditor::drawStones (Canvas& c, bool front)
{
    for (int i = 0; i < numStones; ++i)
    {
        const auto& s = stones[i];
        if ((s.y > baseY) != front) continue;
        const float e = juce::jlimit (0.0f, 1.0f, stoneEnv[(size_t) i]);
        const int w = std::max (3, (int) std::lround ((float) s.h * 0.42f));
        const int x0 = s.x - w / 2;
        // light pillar into the sky
        if (e > 0.03f)
        {
            const int top = s.y - s.h - (int) std::lround (e * (30.0f + (float) s.h * 2.0f));
            for (int y = top; y < s.y - s.h; ++y)
            {
                const float f = (float) (y - top) / (float) std::max (1, s.y - s.h - top);
                for (int x = s.x - 1; x <= s.x + 1; ++x)
                    if (Canvas::bayer (x, y, e * f * (x == s.x ? 0.8f : 0.3f))) c.set (x, y, mix (obeliskpal::dim, obeliskpal::glow, e * f));
            }
            // light on the ground around the foot
            for (int y = s.y - 1; y <= s.y + 3; ++y)
                for (int x = s.x - w * 2; x <= s.x + w * 2; ++x)
                {
                    const float d = std::hypot ((float) (x - s.x) / (float) (w * 2), (float) (y - s.y - 1) / 3.0f);
                    if (d < 1.0f && Canvas::bayer (x, y, (1.0f - d) * e * 0.7f)) c.set (x, y, mix (obeliskpal::deep, obeliskpal::dim, e));
                }
        }
        // the stone
        for (int y = s.y - s.h; y <= s.y; ++y)
        {
            const int row = y - (s.y - s.h);
            const int inset = row == 0 ? 1 : 0;
            for (int x = x0 + inset; x < x0 + w - inset; ++x)
            {
                RGB col = x == x0 + inset ? (RGB) 0x24262b : x == x0 + w - 1 - inset ? (RGB) 0x0b0b0e : (RGB) 0x16171b;
                if (hash (x, y) % 7u == 0u) col = mix (col, (RGB) 0x1d1e22, 0.6f);
                col = mix (col, obeliskpal::deep, 0.5f * e);
                c.set (x, y, col);
            }
        }
        // its rune
        const int rx = s.x, ry0 = s.y - s.h + std::max (2, s.h / 4), ry1 = s.y - std::max (2, s.h / 4);
        const RGB rc = e > 0.8f ? mix (obeliskpal::glow, obeliskpal::hot, (e - 0.8f) * 5.0f) : mix ((RGB) 0x0e1111, obeliskpal::glow, e / 0.8f);
        for (int y = ry0; y <= ry1; ++y) c.set (rx, y, rc);
        if (s.h >= 10) { c.set (rx - 1, ry0 + 1, rc); c.set (rx + 1, ry0 + 2, rc); }
    }
}

void ObeliskEditor::drawWisp (Canvas& c, bool front)
{
    auto& ap = proc.apvts;
    const float amount = std::max ({ std::abs (ap.getRawParameterValue (params::mcut)->load()), ap.getRawParameterValue (params::mpan)->load(),
                                     ap.getRawParameterValue (params::mlevel)->load(), ap.getRawParameterValue (params::mpitch)->load() }) * 0.01f;
    if (amount < 0.02f) return;
    const bool inFront = std::cos (6.2831853f * lfoPhase) > 0.0f;
    if (inFront != front) return;
    const float bri = (0.35f + 0.65f * (0.5f + 0.5f * lfo)) * std::min (1.0f, 0.4f + amount);
    const int n = (int) wispTrail.size();
    for (int k = n - 1; k >= 0; --k)
    {
        const auto& p = wispTrail[(size_t) ((wispPos - k + n) % n)];
        const int x = (int) std::lround (p.x), y = (int) std::lround (p.y);
        if (x < 0 || x >= stageW) continue;
        const float f = 1.0f - (float) k / (float) n;
        if (k == 0)
        {
            c.set (x, y, mix (obeliskpal::glow, obeliskpal::hot, bri));
            for (auto [dx, dy] : { std::pair { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } }) c.set (x + dx, y + dy, mix (obeliskpal::dim, obeliskpal::glow, bri));
            for (auto [dx, dy] : { std::pair { -1, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -2, 0 }, { 2, 0 }, { 0, -2 }, { 0, 2 } })
                c.dither (x + dx, y + dy, obeliskpal::dim, bri * 0.6f);
        }
        else if (Canvas::bayer (x, y, f * bri * 0.7f)) c.set (x, y, mix (obeliskpal::deep, obeliskpal::glow, f * bri * 0.6f));
    }
}

void ObeliskEditor::drawFog (Canvas& c, bool front)
{
    const float amount = juce::jlimit (0.0f, 1.0f, 0.12f + 0.85f * std::sqrt (unrest) + 0.35f * bright[4] + 0.3f * surge);
    const float L = crackLight();
    const int y0 = front ? baseY - 20 : horizonY - 22;
    const int y1 = front ? H - 1 : horizonY + 14;
    const float centre = front ? (float) baseY + 6.0f : (float) horizonY - 4.0f;
    const float halfH = front ? 22.0f : 16.0f;
    const float off = front ? fogNear : fogFar;
    for (int y = y0; y <= y1; ++y)
    {
        const float profile = std::max (0.0f, 1.0f - std::abs ((float) y - centre) / halfH);
        if (profile <= 0.0f) continue;
        for (int x = 0; x < stageW; ++x)
        {
            const float fx = (float) x - off;
            const float n = 0.62f * vnoise (fx / 19.0f, (float) y / 4.5f + (front ? 40.0f : 0.0f))
                          + 0.38f * vnoise (fx / 6.5f - off * 0.05f, (float) y / 2.0f + 13.0f);
            const float lvl = juce::jlimit (0.0f, 1.0f, (n - 0.3f) * 2.4f) * std::sqrt (profile) * amount;
            if (lvl <= 0.01f || ! Canvas::bayer (x, y, lvl * (front ? 0.9f : 1.2f))) continue;
            const float near = std::max (0.0f, 1.0f - std::abs ((float) x - (float) mcx) / 60.0f) * L;
            c.set (x, y, mix (front ? (RGB) 0x2a3033 : (RGB) 0x1e2427, obeliskpal::dim, 0.15f + 0.6f * near));
        }
    }
}

void ObeliskEditor::drawMonolith (Canvas& c)
{
    const int sink = sinkPx();
    const int shx = vib > 0.62f ? ((int) (shakeT * 30.0f) & 1) : 0; // the stone itself trembles at a heavy sub
    const float L = crackLight();
    const float hov = std::max (handle.getGlow(), surge * 0.8f);

    auto crackCol = [] (float b)
    {
        if (b > 0.65f) return mix (obeliskpal::glow, obeliskpal::hot, (b - 0.65f) / 0.35f);
        return mix (0x0b0f0f, obeliskpal::glow, b / 0.65f);
    };

    // shimmer: a beam rises from the tip
    const float shB = bright[7];
    if (shB > 0.05f)
    {
        const int tipY = apexY + sink;
        const int top = tipY - (int) std::lround (shB * 40.0f);
        for (int y = std::max (0, top); y < tipY; ++y)
        {
            const float f = (float) (y - top) / (float) std::max (1, tipY - top);
            c.dither (mcx + shx, y, mix (obeliskpal::dim, obeliskpal::glow, shB * f), shB * f);
            if (shB > 0.5f) c.dither (mcx + shx + ((y & 1) ? 1 : -1), y, obeliskpal::dim, (shB - 0.5f) * f);
        }
    }

    for (int v = 0; v < MH; ++v)
    {
        const int y = apexY + sink + v;
        if (y > baseY) break;
        const int hw = halfWidth (v);
        for (int u = -hw; u <= hw; ++u)
        {
            const int x = mcx + u + shx;
            const auto h = hash (u + 40, v);
            const bool side = v < 16 ? u > 0 : u > hw - 5;
            RGB col = side ? (RGB) 0x0a0a0d : (RGB) 0x121316;
            if (! side && h % 11u == 0u) col = 0x16171b;
            if (! side && (v + (int) (h % 3u)) % 29 == 0) col = 0x0f1013; // strata
            if (u == -hw) col = 0x1d2024;                                  // rim light from the sky
            col = mix (col, obeliskpal::deep, (side ? 0.2f : 0.45f) * L);

            const int ui = u + MW / 2;
            if (ui >= 0 && ui < MW)
            {
                const int hid = haloId[(size_t) v][(size_t) ui];
                if (hid > 0)
                {
                    const float b = bright[(size_t) (hid - 1)];
                    const int dist = haloDist[(size_t) v][(size_t) ui];
                    if (dist == 0) col = crackCol (b);
                    else if (dist == 1 && Canvas::bayer (x, y, b * 0.95f)) col = mix (obeliskpal::dim, obeliskpal::glow, b * 0.45f);
                    else if (dist == 2 && Canvas::bayer (x, y, b * 0.5f)) col = mix (col, obeliskpal::dim, 0.8f);
                }
            }
            if ((u == -hw || u == hw) && hov > 0.02f) col = mix (col, obeliskpal::glow, 0.55f * hov);
            c.set (x, y, col);
        }
    }

    // swarm: one spark per partial on the branching crack
    const float sw = bright[3];
    for (int i = 0; i < ObeliskMeters::partials; ++i)
    {
        const auto sp = sparkPos[(size_t) i];
        const int x = mcx + sp.x + shx, y = apexY + sink + sp.y;
        if (y > baseY) continue;
        const float s = juce::jlimit (0.0f, 1.0f, spark[(size_t) i] * 1.6f) * sw;
        if (s < 0.12f) continue;
        c.set (x, y, mix (obeliskpal::glow, obeliskpal::hot, s));
        if (s > 0.45f)
            for (auto [dx, dy] : { std::pair { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } })
                c.dither (x + dx, y + dy, mix (obeliskpal::dim, obeliskpal::glow, s), (s - 0.45f) * 1.8f);
    }

    // a mound of earth around the base
    for (int u = -30; u <= 30; ++u)
    {
        const auto h = hash (u, 777);
        const int mh = 1 + (int) (h % 2u);
        for (int k = 0; k < mh; ++k)
            if (std::abs (u) > 25 || k == 0) c.set (mcx + u, baseY - k + 1, k == 0 ? (RGB) 0x15161a : (RGB) 0x101114);
    }
}

void ObeliskEditor::drawDust (Canvas& c)
{
    const float L = crackLight();
    for (const auto& d : dust)
    {
        if (d.life <= 0.0f) continue;
        const int x = (int) std::lround (d.x), y = (int) std::lround (d.y);
        if (x < 0 || x >= stageW || y < 0 || y >= H) continue;
        const float u = std::min (1.0f, d.life / std::min (d.maxLife, 0.8f));
        const float near = std::max (0.0f, 1.0f - std::hypot ((float) (x - mcx), (float) (y - (apexY + 80))) / 80.0f) * L;
        const RGB col = d.hop ? mix ((RGB) 0x3d3933, obeliskpal::dim, near) : mix ((RGB) 0x4e5157, obeliskpal::glow, 0.5f * near);
        if (Canvas::bayer (x, y, 0.35f + 0.65f * u)) c.set (x, y, col);
    }
}

void ObeliskEditor::drawTitle (Canvas& c)
{
    const float lit = 0.4f + 0.6f * bright[0];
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
                        const RGB col = g.accent ? mix (mix (obeliskpal::dim, obeliskpal::hot, lit), obeliskpal::glow, down)
                                                 : mix (pal::bone, pal::smoke, down * 0.6f);
                        c.set (bx + sx, by + sy, col);
                    }
                if (j + 1 >= glyphH || g.rows[j + 1][i] != '#')
                    for (int s = 0; s < titleScale; ++s) c.set (bx + s + 1, by + titleScale, g.accent ? obeliskpal::deep : (RGB) 0x15141a);
            }
    font::drawText (c, 8, 26, "DRONE GENERATOR", pal::smoke);
}

//==============================================================================
void ObeliskEditor::drawPanel (Canvas& c)
{
    const int x = panelX, y = panelY, w = panelW, h = panelH;
    const float L = crackLight();
    c.fillRect (x + 1, y + 1, w - 2, h - 2, pal::ink);
    const RGB border = mix (pal::iron, obeliskpal::dim, 0.25f + 0.5f * L);
    c.hline (x + 1, x + w - 2, y, border);
    c.hline (x + 1, x + w - 2, y + h - 1, border);
    c.vline (x, y + 1, y + h - 2, border);
    c.vline (x + w - 1, y + 1, y + h - 2, border);
    c.hline (x + 2, x + w - 3, y + 1, 0x17161d);
    for (int i = x + 2; i < x + w - 2; ++i) { c.dither (i, 81, pal::ash, 0.5f); c.dither (i, 151, pal::ash, 0.5f); c.dither (i, 188, pal::ash, 0.35f); }

    if (page == voicePage) font::drawText (c, 282, 87, "CHORD", pal::smoke);
    if (page == filterPage)
    {
        const juce::String v = cutHz >= 1000.0f ? juce::String (cutHz / 1000.0f, 1) + "K" : juce::String (juce::roundToInt (cutHz));
        font::drawRight (c, 394, 87, ("NOW " + v).toStdString(), pal::smoke);
    }
}

void ObeliskEditor::drawInfo (Canvas& c)
{
    const int mode = cMode->getIndex();
    const bool midi = proc.meters.midi.load (std::memory_order_relaxed);
    std::string left;
    if (mode == 0)
    {
        const int note = proc.meters.note.load (std::memory_order_relaxed);
        left = "ROOT " + params::noteName (note).toUpperCase().toStdString() + " " + params::chordNames[chordSel->getIndex()].toStdString();
    }
    else
    {
        // the notes that sound, low to high, without repeats
        std::array<int, ObeliskMeters::slots> ns {};
        int n = 0;
        for (int i = 0; i < ObeliskMeters::slots; ++i)
            if (stoneEnv[(size_t) i] > 0.05f) ns[(size_t) n++] = juce::roundToInt (stoneNote[(size_t) i]);
        std::sort (ns.begin(), ns.begin() + n);
        n = (int) (std::unique (ns.begin(), ns.begin() + n) - ns.begin());
        left = n == 0 ? (mode == 1 ? "PLAY A NOTE" : "LATCH: PLAY A CHORD") : "";
        for (int i = 0; i < std::min (n, 6); ++i) left += (i > 0 ? " " : "") + params::noteName (ns[(size_t) i]).toUpperCase().toStdString();
    }
    font::drawText (c, 184, 192, left, mode == 0 && midi ? obeliskpal::glow : pal::bone);
    const std::string hz = rootHz > 1.0f && activity > 0.01f ? (rootHz < 100.0f ? juce::String (rootHz, 1) : juce::String (juce::roundToInt (rootHz))).toStdString() + " HZ" : "";
    font::drawRight (c, 362, 192, hz, pal::smoke);
    font::drawRight (c, 394, 192, "MIDI", midi || (mode != 0 && activity > 0.01f) ? obeliskpal::glow : pal::ash);
}

void ObeliskEditor::drawSpectrum (Canvas& c)
{
    const int x0 = spX, y0 = spY, w = spW, h = spH;
    const float L = crackLight();
    c.fillRect (x0, y0, w, h, 0x08080a);
    c.rect (x0 - 1, y0 - 1, w + 2, h + 2, mix (pal::iron, obeliskpal::dim, 0.3f + 0.5f * L));
    auto xOf = [&] (float hz) { return x0 + (int) std::lround (std::log (std::max (hz, 1.0f) / 20.0f) / std::log (1000.0f) * (float) (w - 1)); };
    auto yOf = [&] (float db) { return y0 + (int) std::lround ((spTop - db) / (spTop - spBottom) * (float) (h - 1)); };
    auto att = [this] (float hz) { return hz > darkHz ? -12.0f * std::log2 (hz / darkHz) : 0.0f; };

    for (float hz : { 100.0f, 1000.0f, 10000.0f })
    {
        const int gx = xOf (hz);
        for (int j = y0; j < y0 + h; ++j) c.dither (gx, j, pal::iron, 0.5f);
    }
    font::drawText (c, x0 + 2, y0 + 2, "SPECTRUM", pal::ash);
    {
        const int dx = xOf (darkHz);
        for (int i = std::max (x0, dx); i < x0 + w; ++i)
            for (int j = y0; j < y0 + h; j += 2) c.dither (i, j, 0x101014, 0.5f);
    }

    auto stem = [&] (float hz, float db, RGB tip, RGB body, float density)
    {
        if (hz < 20.0f || hz > 20000.0f) return;
        db += att (hz);
        if (db < spBottom + 1.0f) return;
        const int x = xOf (hz), y = juce::jlimit (y0, y0 + h - 1, yOf (db));
        if (x >= x0 + w) return;
        for (int j = y + 1; j < y0 + h; ++j)
            if (Canvas::bayer (x, j, density)) c.set (x, j, body);
        c.set (x, y, tip);
    };
    auto hump = [&] (float centreHz, float db, float widthOct, RGB col)
    {
        if (db < spBottom + 1.0f) return;
        for (int i = 0; i < w; ++i)
        {
            const float hz = 20.0f * std::pow (1000.0f, (float) i / (float) (w - 1));
            const float v = db + 20.0f * std::log10 (std::max (1.0e-3f, std::exp (-sq (std::log2 (hz / centreHz) / widthOct)))) + att (hz);
            if (v < spBottom + 1.0f) continue;
            const int y = juce::jlimit (y0, y0 + h - 1, yOf (v));
            for (int j = y; j < y0 + h; ++j)
                if (Canvas::bayer (x0 + i, j, j == y ? 0.8f : 0.22f)) c.set (x0 + i, j, j == y ? col : obeliskpal::dim);
        }
    };

    // wind
    hump (std::max (50.0f, windHz), layerDb[4] - 6.0f, 0.6f, mix (obeliskpal::dim, obeliskpal::glow, 0.4f));
    hump (150.0f, layerDb[4] - 12.0f, 1.2f, obeliskpal::dim);
    // choir formants
    for (int k = 0; k < 3; ++k) hump (formant[(size_t) k], layerDb[5] - 4.0f - 8.0f * (float) k, 0.25f, mix (obeliskpal::glow, pal::bone, 0.3f));

    float lowest = 0.0f;
    for (int s = 0; s < ObeliskMeters::slots; ++s)
    {
        const float e = stoneEnv[(size_t) s];
        if (e < 0.03f) continue;
        const float f = noteToHz (stoneNote[(size_t) s]);
        if (lowest <= 0.0f || f < lowest) lowest = f;
        const float eDb = 20.0f * std::log10 (e);
        for (int k = 1; k <= 5; ++k)
            stem (1.5f * f * (float) k, layerDb[2] + eDb - 20.0f * std::log10 ((float) k) - 2.0f, mix (obeliskpal::glow, pal::bone, 0.4f), mix (obeliskpal::dim, pal::smoke, 0.3f), 0.45f);
        for (int k = 1; k <= 12; ++k)
            stem (f * (float) k, layerDb[0] + eDb - 20.0f * std::log10 ((float) k), obeliskpal::glow, obeliskpal::dim, 0.7f);
        static constexpr float shMul[4] = { 2.0f, 3.0f, 4.0f, 6.0f };
        for (float mlt : shMul) stem (f * mlt, layerDb[7] + eDb - 4.0f, obeliskpal::hot, obeliskpal::dim, 0.3f);
        for (float r : sdsp::Drone::bellRatio) stem (2.0f * f * r, layerDb[6] + eDb - 2.0f, pal::bone, mix (obeliskpal::dim, pal::smoke, 0.5f), 0.3f);
    }
    if (lowest > 0.0f)
    {
        for (int i = 0; i < ObeliskMeters::partials; ++i)
            stem (lowest * (float) sdsp::Drone::harmonics[i], layerDb[3] + 20.0f * std::log10 (std::max (1.0e-3f, spark[(size_t) i])) + 4.0f,
                  obeliskpal::hot, obeliskpal::deep, 0.35f);
        stem (0.5f * lowest, layerDb[1], obeliskpal::hot, obeliskpal::glow, 1.0f);
        stem (0.5f * lowest * 1.02f, layerDb[1], obeliskpal::hot, obeliskpal::glow, 1.0f);
    }

    // the filter's response, dotted
    {
        const int type = cFtype->getIndex();
        const float q = 0.55f + sq (proc.apvts.getRawParameterValue (params::reso)->load() * 0.01f) * 14.0f;
        auto mag = [] (float xr, float qq, int t)
        {
            const float re = 1.0f - xr * xr, im = xr / qq, den = std::sqrt (re * re + im * im);
            switch (t)
            {
                case 2:  return (xr / qq) / den;
                case 3:  return xr * xr / den;
                case 4:  return std::abs (re) / den;
                default: return 1.0f / den;
            }
        };
        for (int i = 0; i < w; i += 2)
        {
            const float hz = 20.0f * std::pow (1000.0f, (float) i / (float) (w - 1));
            const float xr = hz / std::max (20.0f, cutHz);
            const float g = type == 1 ? mag (xr, 0.54f, 0) * mag (xr, q, 0) : mag (xr, q, type);
            const float dbv = 20.0f * std::log10 (std::max (1.0e-4f, g)) - 8.0f;
            if (dbv < spBottom) continue;
            c.set (x0 + i, juce::jlimit (y0, y0 + h - 1, yOf (dbv)), mix (pal::smoke, pal::bone, 0.5f));
        }
    }
}

void ObeliskEditor::drawLegend (Canvas& c)
{
    int x = spX;
    for (int i = 0; i < ObeliskMeters::layers; ++i)
    {
        const float b = bright[(size_t) i];
        const RGB col = b > 0.85f ? mix (obeliskpal::glow, obeliskpal::hot, (b - 0.85f) * 6.0f) : mix (pal::ash, obeliskpal::glow, b / 0.85f);
        font::drawText (c, x, legendY, layerNames[i], col);
        x += font::textWidth (layerNames[i]) + 5;
    }
    font::drawRight (c, spX + spW, legendY, "SURGE", mix (pal::ash, obeliskpal::hot, surge));
}

void ObeliskEditor::drawMeter (Canvas& c)
{
    const int peakSeg = (int) std::lround (mOut.peak * meterSegs) - 1;
    for (int s = 0; s < meterSegs; ++s)
    {
        const float pos = (float) (s + 1) / (float) meterSegs;
        RGB col = pos > 0.9f ? obeliskpal::hot : mix (obeliskpal::dim, obeliskpal::glow, pos);
        if (pos > mOut.shown + 0.001f) col = 0x141218;
        if (s == peakSeg && mOut.peak > 0.02f) col = pal::bone;
        c.fillRect (meterX, meterTop + (meterSegs - 1 - s) * 3, 7, 2, col);
    }
    const juce::String txt = mOut.value <= -99.0f ? juce::String ("-INF") : juce::String (juce::roundToInt (mOut.value));
    font::drawRight (c, 394, meterTop + 12, txt.toStdString(), pal::smoke);
    font::drawRight (c, 394, meterTop + 4, "PK", pal::ash);
}

void ObeliskEditor::drawLfoScope (Canvas& c)
{
    const int shape = cShape->getIndex();
    c.fillRect (scopeX, scopeY, scopeW, scopeH, 0x08080a);
    for (int i = scopeX; i < scopeX + scopeW; ++i) c.dither (i, scopeY + scopeH / 2, pal::iron, 0.5f);
    auto f = [shape] (float ph)
    {
        switch (shape)
        {
            case 1: return 1.0f - 4.0f * std::abs (ph - 0.5f);
            case 2: return 1.0f - 2.0f * ph;
            case 3: return ph < 0.5f ? 1.0f : -1.0f;
            case 4: { const int k = (int) std::floor (ph * 4.0f); return (float) (hash (k, 5) % 200u) / 100.0f - 1.0f; }
            case 5: return std::sin (6.2831853f * ph) * 0.6f + std::sin (6.2831853f * ph * 2.7f + 1.0f) * 0.4f;
            default: return std::sin (6.2831853f * ph);
        }
    };
    const float cycles = 2.0f;
    int prev = -1;
    for (int i = 0; i < scopeW; ++i)
    {
        const float ph = std::fmod ((float) i / (float) scopeW * cycles, 1.0f);
        const int y = scopeY + scopeH / 2 - (int) std::lround (f (ph) * (float) (scopeH / 2 - 1));
        if (prev >= 0) c.vline (scopeX + i, std::min (prev, y), std::max (prev, y), obeliskpal::dim);
        prev = y;
    }
    // the actual value now
    const int px0 = scopeX + (int) std::lround (lfoPhase / cycles * (float) scopeW);
    const int py = scopeY + scopeH / 2 - (int) std::lround (lfo * (float) (scopeH / 2 - 1));
    for (int j = scopeY; j < scopeY + scopeH; ++j) c.dither (px0, j, obeliskpal::dim, 0.5f);
    c.set (px0, py, obeliskpal::hot);
    c.set (px0 - 1, py, obeliskpal::glow); c.set (px0 + 1, py, obeliskpal::glow);
    c.set (px0, py - 1, obeliskpal::glow); c.set (px0, py + 1, obeliskpal::glow);
    const std::string label = syncSel->getIndex() > 0 ? "SYNC " + params::syncNames[syncSel->getIndex()].toStdString() : "FREE";
    font::drawRight (c, scopeX + scopeW - 2, scopeY + 1, label, pal::ash);
}
