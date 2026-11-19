#include "PluginEditor.h"
#include <complex>

using namespace px;
namespace lich = sdsp::lich;

namespace
{
// 7x9 title glyphs, drawn at 2x
const char* const gL[] = { "##.....", "##.....", "##.....", "##.....", "##.....", "##.....", "##.....", "#######", "#######" };
const char* const gI[] = { "#######", "#######", "..###..", "..###..", "..###..", "..###..", "..###..", "#######", "#######" };
const char* const gC[] = { "..#####", ".######", "##.....", "##.....", "##.....", "##.....", "##.....", ".######", "..#####" };
const char* const gH[] = { "##...##", "##...##", "##...##", "#######", "#######", "##...##", "##...##", "##...##", "##...##" };
const char* const* const titleGlyphs[] = { gL, gI, gC, gH };

// skull 13 x 15: # bone, O socket, n nose, t tooth, . nothing
const char* const skull[] = {
    "...#######...",
    ".###########.",
    "#############",
    "#############",
    "#############",
    "##OOO###OOO##",
    "#OOOO###OOOO#",
    "#OOOO###OOOO#",
    "##OO##.##OO##",
    ".#####n#####.",
    "..###nnn###..",
    "..#########..",
    "...t.t.t.t...",
    "...#######...",
    "....#####....",
};

// 16 runes, 3 x 4
const char* const runes[16][4] = {
    { "#.#", ".#.", ".#.", ".#." }, { "##.", "#.#", "##.", "#.." }, { ".#.", "###", ".#.", ".#." }, { "#..", "##.", "#.#", "#.." },
    { "###", "#..", "##.", "#.." }, { "#.#", "#.#", ".#.", "#.#" }, { ".##", "#..", ".#.", "##." }, { "#.#", "###", "#.#", "#.#" },
    { "..#", ".#.", "#.#", "..#" }, { "###", ".#.", "#.#", "#.#" }, { "#..", "#.#", "###", "..#" }, { ".#.", "#.#", ".#.", "#.#" },
    { "##.", ".#.", ".##", "..#" }, { "#.#", ".#.", "#.#", "..." }, { ".#.", ".#.", "###", ".#." }, { "#..", ".#.", "..#", ".#." },
};

constexpr int dispX = 204, dispY = 13, dispW = 194, dispH = 34;
constexpr int readoutY = 242;
constexpr int col0 = 204, colW = 32;
constexpr int meterX = 330, meterSegs = 20, meterY = 225;

constexpr int spineX = 100, pageTop = 124, pageBot = 148, pageHalf = 45;

uint32_t hash (int x, int y) noexcept
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float hash01 (int x, int y) noexcept { return (float) (hash (x, y) & 0xffffu) / 65535.0f; }
float gainToDb (float g) noexcept { return juce::Decibels::gainToDecibels (g, -100.0f); }

const juce::StringArray warpShort { "OFF", "BEND", "SYNC", "FOLD", "FORM", "MIRR", "QUANT", "PWM", "FM" };
} // namespace

//==============================================================================
px::Knob& LichEditor::addKnob (const juce::String& id, const char* shortName, const juce::String& longName, const char* unit, int pg, int osc, int x, int y, int w)
{
    auto k = std::make_unique<px::Knob> (*proc.apvts.getParameter (id), shortName, longName, unit, lichpal::frost);
    k->bounds = { x, y, w, 30 };
    k->hot = lichpal::hot;
    k->unlit = lichpal::dim;
    auto& ref = *k;
    entries.push_back ({ k.get(), pg, osc });
    owned.push_back (std::move (k));
    return ref;
}

px::Choice& LichEditor::addChoice (const juce::String& id, const char* label, const juce::StringArray& names, int pg, int osc, int x, int y)
{
    auto c = std::make_unique<px::Choice> (*proc.apvts.getParameter (id), label, names, lichpal::frost);
    c->bounds = { x, y, c->getPreferredWidth(), 7 };
    c->hot = lichpal::hot;
    c->dim = lichpal::dim;
    auto& ref = *c;
    entries.push_back ({ c.get(), pg, osc });
    owned.push_back (std::move (c));
    return ref;
}

RuneToggle& LichEditor::addToggle (const juce::String& id, const char* label, const juce::String& name, int pg, int osc, int x, int y)
{
    auto t = std::make_unique<RuneToggle> (*proc.apvts.getParameter (id), label, name);
    t->bounds = { x, y, 8 + font::textWidth (label), 6 };
    auto& ref = *t;
    entries.push_back ({ t.get(), pg, osc });
    owned.push_back (std::move (t));
    return ref;
}

MenuChoice& LichEditor::addMenu (const juce::String& id, const char* label, const juce::StringArray& names, int pg, int x, int y, int w)
{
    auto m = std::make_unique<MenuChoice> (*proc.apvts.getParameter (id), label, names);
    m->bounds = { x, y, w, 8 };
    auto& ref = *m;
    entries.push_back ({ m.get(), pg, -1 });
    owned.push_back (std::move (m));
    return ref;
}

PlateButton& LichEditor::addButton (const char* label, const char* readout, int pg, int x, int y, int w, std::function<void()> fn)
{
    auto b = std::make_unique<PlateButton> (label, readout);
    b->bounds = { x, y, w, 9 };
    b->onPress = std::move (fn);
    auto& ref = *b;
    entries.push_back ({ b.get(), pg, -1 });
    owned.push_back (std::move (b));
    return ref;
}

LichEditor::LichEditor (LichProcessor& p)
    : PixelEditor (p, W, H, (int) p.apvts.state.getProperty ("uiScale", 3)),
      proc (p),
      keyboard (p.keyboardState)
{
    using namespace params;
    tabs.tabs = { "OSC", "SPECT", "MIX", "FILT", "MOD", "MATRIX", "EDIT" };
    tabs.gap = 7;
    tabs.bounds = { 204, 50, tabs.preferredWidth() + 4, 7 };
    tabs.onChange = [this] (int t) { setPage (t); };

    oscTabs.tabs = { "A", "B" };
    oscTabs.gap = 6;
    oscTabs.bounds = { 205, 61, oscTabs.preferredWidth() + 4, 7 };
    oscTabs.readout = "OSCILLATOR";
    oscTabs.onChange = [this] (int o) { selectOsc (o); };

    presetSel.bounds = { 206, 3, 172, 7 };
    presetSel.accent = lichpal::frost;
    presetSel.getText = [this] { return proc.getPresetDisplayName() + (proc.isPresetModified() ? "*" : ""); };
    presetSel.onStep = [this] (int dir) { proc.setCurrentProgram ((proc.getCurrentProgram() + dir + presets::count()) % presets::count()); };
    presetSel.onClick = [this] { showPresetMenu(); };

    tableSel.bounds = { 226, 61, 172, 7 };
    tableSel.accent = lichpal::frost;
    tableSel.getText = [this]
    {
        auto t = proc.getTable (selOsc);
        if (t == nullptr) return juce::String ("-");
        return juce::String (t->name) + (t->factory < 0 ? "" : "") + " " + juce::String (t->frames) + "F";
    };
    tableSel.onStep = [this] (int dir)
    {
        auto t = proc.getTable (selOsc);
        const int cur = t != nullptr && t->factory >= 0 ? t->factory : (dir > 0 ? -1 : 0);
        proc.loadFactoryTable (selOsc, (cur + dir + lich::factory::count) % lich::factory::count);
    };
    tableSel.onClick = [this] { showTableMenu(); };

    // ---- OSC page (one set per oscillator)
    for (int o = 0; o < 2; ++o)
    {
        auto id = [o] (const char* k) { return oscId (o, k); };
        const juce::String on = o == 0 ? "OSC A " : "OSC B ";
        addToggle (id ("on"), "ON", on + "ON", pageOsc, o, 206, 72);
        addChoice (id ("interp"), "FRAMES", { "LINEAR", "SPECTRAL" }, pageOsc, o, 236, 72);
        const int r1 = 81, r2 = 111;
        addKnob (id ("pos"),   "POS",   on + "POSITION", "%", pageOsc, o, col0 + 0 * colW, r1);
        addKnob (id ("level"), "LEVEL", on + "LEVEL", "%", pageOsc, o, col0 + 1 * colW, r1);
        addKnob (id ("oct"),   "OCT",   on + "OCTAVE", "", pageOsc, o, col0 + 2 * colW, r1);
        addKnob (id ("semi"),  "SEMI",  on + "SEMITONES", "ST", pageOsc, o, col0 + 3 * colW, r1);
        addKnob (id ("fine"),  "FINE",  on + "FINE", "CT", pageOsc, o, col0 + 4 * colW, r1);
        addKnob (id ("pan"),   "PAN",   on + "PAN", "%", pageOsc, o, col0 + 5 * colW, r1);
        addKnob (id ("uni"),   "UNI",   on + "UNISON VOICES", "", pageOsc, o, col0 + 0 * colW, r2);
        addKnob (id ("detune"),"DETUN", on + "DETUNE", "%", pageOsc, o, col0 + 1 * colW, r2);
        addKnob (id ("spread"),"SPRED", on + "STEREO SPREAD", "%", pageOsc, o, col0 + 2 * colW, r2);
        addKnob (id ("phase"), "PHASE", on + "START PHASE", "", pageOsc, o, col0 + 3 * colW, r2);
        addKnob (id ("w1amt"), "WARP1", on + "WARP 1", "%", pageOsc, o, col0 + 4 * colW, r2);
        addKnob (id ("w2amt"), "WARP2", on + "WARP 2", "%", pageOsc, o, col0 + 5 * colW, r2);
        addChoice (id ("w1type"), "W1", warpShort, pageOsc, o, 206, 145);
        addChoice (id ("w2type"), "W2", warpShort, pageOsc, o, 206, 156);

        // ---- SPECT page
        addKnob (id ("shift"), "SHIFT", on + "FORMANT SHIFT", "ST", pageSpect, o, col0 + 0 * colW, 72);
        addKnob (id ("comb"),  "COMB",  on + "SPECTRAL COMB", "%", pageSpect, o, col0 + 1 * colW, 72);
        addKnob (id ("teeth"), "TEETH", on + "COMB TEETH (HARMONICS)", "", pageSpect, o, col0 + 2 * colW, 72);
        addKnob (id ("tilt"),  "TILT",  on + "SPECTRAL TILT", "DB/OCT", pageSpect, o, col0 + 3 * colW, 72);
        addKnob (id ("blur"),  "BLUR",  on + "SPECTRAL BLUR", "%", pageSpect, o, col0 + 4 * colW, 72);
    }
    addToggle (drainFreeze, "FREEZE", "SOUL DRAIN FREEZE", pageSpect, -1, 206, 124);
    addChoice (drainTarget, "ON", { "A", "B", "A+B" }, pageSpect, -1, 252, 124);
    addKnob (drainAmount, "DRAIN", "SOUL DRAIN (TIME BLUR)", "%", pageSpect, -1, col0 + 0 * colW, 134);
    addKnob (drainScatter, "SCATR", "SOUL DRAIN SCATTER", "%", pageSpect, -1, col0 + 1 * colW, 134);

    // ---- MIX page
    addKnob (oscId (0, "level"), "OSC A", "OSC A LEVEL", "%", pageMix, -1, col0 + 0 * colW, 62);
    addKnob (oscId (1, "level"), "OSC B", "OSC B LEVEL", "%", pageMix, -1, col0 + 1 * colW, 62);
    addKnob (subLevel,   "SUB",   "SUB LEVEL", "%", pageMix, -1, col0 + 2 * colW, 62);
    addKnob (noiseLevel, "NOISE", "NOISE LEVEL", "%", pageMix, -1, col0 + 3 * colW, 62);
    addKnob (glide,      "GLIDE", "GLIDE", "", pageMix, -1, col0 + 4 * colW, 62);
    addKnob (output,     "OUT",   "OUTPUT", "DB", pageMix, -1, col0 + 5 * colW, 62);
    addChoice (subOct,   "SUB", { "-1", "-2" }, pageMix, -1, 206, 96);
    addChoice (subShape, "SHAPE", { "SIN", "TRI", "SQR" }, pageMix, -1, 262, 96);
    addChoice (noiseColor, "NOISE", { "WHITE", "PINK", "BROWN" }, pageMix, -1, 206, 107);
    addKnob (bendRange, "BEND", "BEND RANGE", "ST", pageMix, -1, col0 + 0 * colW, 118);
    addKnob (ampVel,    "VELO", "VELOCITY > AMP", "%", pageMix, -1, col0 + 1 * colW, 118);
    addChoice (mode, "MODE", { "POLY", "MONO", "LEGATO" }, pageMix, -1, 206, 154);
    addToggle (bypass, "BYPASS", "BYPASS", pageMix, -1, 206, 166);

    // ---- FILTER page
    addChoice (froute, "ROUTE", { "SERIAL", "PARALLEL", "SPLIT" }, pageFilter, -1, 206, 61);
    for (int f = 0; f < 2; ++f)
    {
        auto id = [f] (const char* k) { return filterId (f, k); };
        const int y0 = f == 0 ? 72 : 122;
        const juce::String nm = f == 0 ? "FILTER 1 " : "FILTER 2 ";
        addToggle (id ("on"), f == 0 ? "1" : "2", nm + "ON", pageFilter, -1, 206, y0);
        addChoice (id ("type"), "", { "L12", "L24", "LP", "BP", "HP", "NOTCH", "PEAK" }, pageFilter, -1, 222, y0);
        const int ky = y0 + 9;
        addKnob (id ("cutoff"), "CUT",   nm + "CUTOFF", "HZ", pageFilter, -1, col0 + 0 * colW, ky);
        addKnob (id ("reso"),   "RES",   nm + "RESONANCE", "%", pageFilter, -1, col0 + 1 * colW, ky);
        addKnob (id ("drive"),  "DRIVE", nm + "DRIVE", "%", pageFilter, -1, col0 + 2 * colW, ky);
        addKnob (id ("env"),    "ENV",   nm + "ENV AMOUNT", "%", pageFilter, -1, col0 + 3 * colW, ky);
        addKnob (id ("key"),    "KEY",   nm + "KEY TRACK", "%", pageFilter, -1, col0 + 4 * colW, ky);
    }
    addKnob (fbal, "BAL", "PARALLEL BALANCE 1/2", "%", pageFilter, -1, col0 + 5 * colW, 81);

    // ---- MOD page
    addKnob (ampA,  "ATK", "AMP ATTACK", "", pageMod, -1, col0 + 0 * colW, 62);
    addKnob (ampD,  "DEC", "AMP DECAY", "", pageMod, -1, col0 + 1 * colW, 62);
    addKnob (ampS,  "SUS", "AMP SUSTAIN", "%", pageMod, -1, col0 + 2 * colW, 62);
    addKnob (ampR,  "REL", "AMP RELEASE", "", pageMod, -1, col0 + 3 * colW, 62);
    addKnob (fenvA, "ATK", "FILTER ENV ATTACK", "", pageMod, -1, col0 + 0 * colW, 94);
    addKnob (fenvD, "DEC", "FILTER ENV DECAY", "", pageMod, -1, col0 + 1 * colW, 94);
    addKnob (fenvS, "SUS", "FILTER ENV SUSTAIN", "%", pageMod, -1, col0 + 2 * colW, 94);
    addKnob (fenvR, "REL", "FILTER ENV RELEASE", "", pageMod, -1, col0 + 3 * colW, 94);
    addKnob (menvA, "ATK", "MOD ENV ATTACK", "", pageMod, -1, col0 + 0 * colW, 126);
    addKnob (menvD, "DEC", "MOD ENV DECAY", "", pageMod, -1, col0 + 1 * colW, 126);
    addKnob (menvS, "SUS", "MOD ENV SUSTAIN", "%", pageMod, -1, col0 + 2 * colW, 126);
    addKnob (menvR, "REL", "MOD ENV RELEASE", "", pageMod, -1, col0 + 3 * colW, 126);
    const juce::StringArray lfoShapes { "SIN", "TRI", "SAW", "SQR", "S-H", "RND" };
    addKnob (lfo1Rate, "RATE", "LFO 1 RATE", "HZ", pageMod, -1, col0 + 0 * colW, 158);
    addChoice (lfo1Shape, "", lfoShapes, pageMod, -1, 240, 164);
    addToggle (lfo1Retrig, "RETRIG", "LFO 1 RETRIGGER", pageMod, -1, 240, 175);
    addKnob (lfo2Rate, "RATE", "LFO 2 RATE", "HZ", pageMod, -1, col0 + 0 * colW, 189);
    addChoice (lfo2Shape, "", lfoShapes, pageMod, -1, 240, 195);
    addToggle (lfo2Retrig, "RETRIG", "LFO 2 RETRIGGER", pageMod, -1, 240, 206);

    // ---- MATRIX page
    for (int s = 0; s < 4; ++s)
    {
        const int y = 64 + s * 38;
        addMenu (slotId (s, "src"), "", srcNames, pageMatrix, 216, y + 9, 66);
        addMenu (slotId (s, "dst"), "", dstNames, pageMatrix, 294, y + 9, 70);
        addKnob (slotId (s, "amt"), "AMT", "MOD " + juce::String (s + 1) + " AMOUNT", "%", pageMatrix, -1, 366, y);
    }

    // ---- EDIT page
    waveDraw.bounds = { 205, 72, 192, 58 };
    waveDraw.getFrame = [this] () -> const float*
    {
        auto t = work != nullptr && workOsc == selOsc ? std::shared_ptr<const lich::Wavetable> (work) : proc.getTable (selOsc);
        if (t == nullptr) return nullptr;
        return t->frameWave (std::min (currentFrame(), t->frames - 1));
    };
    waveDraw.onDraw = [this] (int a, int b, float va, float vb)
    {
        auto w = ensureWork();
        if (w == nullptr) return;
        const int f = std::min (currentFrame(), w->frames - 1);
        float* d = w->frameWave (f);
        for (int i = a; i <= b; ++i) d[i] = b > a ? va + (vb - va) * (float) (i - a) / (float) (b - a) : va;
        w->analyseFrame (f, fft);
        workDirty = true;
    };
    waveDraw.onEnd = [this] { publishWork(); };
    harmBars.bounds = { 205, 137, 192, 40 };
    harmBars.getMag = [this] (int h)
    {
        auto t = work != nullptr && workOsc == selOsc ? std::shared_ptr<const lich::Wavetable> (work) : proc.getTable (selOsc);
        if (t == nullptr) return 0.0f;
        return t->mag[(size_t) std::min (currentFrame(), t->frames - 1) * lich::specLen + (size_t) h];
    };
    harmBars.onSet = [this] (int h, float m)
    {
        auto w = ensureWork();
        if (w == nullptr) return;
        const int f = std::min (currentFrame(), w->frames - 1);
        const size_t k = (size_t) f * lich::specLen + (size_t) h;
        const float ph = w->mag[k] > 1.0e-6f ? w->ph[k] : -0.5f * lich::pi;
        w->setPolar (f, h, m, ph);
        w->synthFrame (f, fft);
        workDirty = true;
    };
    harmBars.onEnd = [this] { publishWork(); };
    strip.bounds = { dispX + 1, dispY + 1, dispW - 2, dispH - 2 };
    strip.frames = [this] { auto t = proc.getTable (selOsc); return t != nullptr ? t->frames : 1; };
    strip.sample = [this] (int f, float ph)
    {
        auto t = work != nullptr && workOsc == selOsc ? std::shared_ptr<const lich::Wavetable> (work) : proc.getTable (selOsc);
        return t != nullptr ? t->sampleAt (f, ph) : 0.0f;
    };
    strip.position = [this] { return oscParam (selOsc, "pos") * 0.01f; };
    strip.onPosition = [this] (float v)
    {
        if (auto* prm = proc.apvts.getParameter (params::oscId (selOsc, "pos"))) prm->setValueNotifyingHost (prm->convertTo0to1 (v * 100.0f));
    };
    frameSel.bounds = { 206, 208, 110, 7 };
    frameSel.accent = lichpal::frost;
    frameSel.getText = [this]
    {
        auto t = proc.getTable (selOsc);
        return "FRAME " + juce::String (currentFrame() + 1) + "/" + juce::String (t != nullptr ? t->frames : 1);
    };
    frameSel.onStep = [this] (int dir)
    {
        auto t = proc.getTable (selOsc);
        if (t == nullptr || t->frames < 2) return;
        const int f = juce::jlimit (0, t->frames - 1, currentFrame() + dir);
        if (auto* prm = proc.apvts.getParameter (params::oscId (selOsc, "pos")))
            prm->setValueNotifyingHost (prm->convertTo0to1 (100.0f * (float) f / (float) (t->frames - 1)));
    };

    auto scopeFn = [this] (const std::function<void (lich::Wavetable&, int)>& fn) { editFrames (fn); };
    addButton ("SMOOTH", "SMOOTH THE FRAME (OR ALL)", pageEdit, 205, 183, 40, [this, scopeFn]
    {
        scopeFn ([this] (lich::Wavetable& t, int f)
        {
            float* d = t.frameWave (f);
            std::array<float, lich::frameLen> tmp;
            for (int i = 0; i < lich::frameLen; ++i)
            {
                float s = 0.0f;
                for (int k = -6; k <= 6; ++k) s += d[(i + k) & (lich::frameLen - 1)];
                tmp[(size_t) i] = s / 13.0f;
            }
            std::copy (tmp.begin(), tmp.end(), d);
            t.analyseFrame (f, fft);
        });
        setStatus ("SMOOTHED");
    });
    addButton ("NORM", "NORMALISE THE FRAME (OR ALL, EACH ON ITS OWN)", pageEdit, 248, 183, 32, [this, scopeFn]
    {
        scopeFn ([] (lich::Wavetable& t, int f) { const float p = t.framePeak (f); if (p > 1.0e-6f) t.scaleFrame (f, 0.9f / p); });
        setStatus ("NORMALISED");
    });
    addButton ("CLEAR", "CLEAR TO A SINE", pageEdit, 283, 183, 34, [this, scopeFn]
    {
        scopeFn ([this] (lich::Wavetable& t, int f)
        {
            float* d = t.frameWave (f);
            for (int i = 0; i < lich::frameLen; ++i) d[i] = 0.9f * std::sin (lich::twoPi * (float) i / (float) lich::frameLen);
            t.analyseFrame (f, fft);
        });
        setStatus ("CLEARED");
    });
    auto& scope = addButton ("FRAME", "SCOPE: THIS FRAME OR ALL FRAMES", pageEdit, 320, 183, 36, [this] { scopeAll = ! scopeAll; });
    scope.getLabel = [this] { return juce::String (scopeAll ? "ALL" : "FRAME"); };
    scope.isLit = [this] { return scopeAll; };
    addButton ("IMPORT", "IMPORT A WAVETABLE (WAV, FRAME LENGTH DETECTED)", pageEdit, 205, 195, 40, [this] { chooseFile (false); });
    addButton ("RESYNTH", "PHYLACTERY: TURN ANY SAMPLE INTO A WAVETABLE", pageEdit, 248, 195, 44, [this] { chooseFile (true); });
    addButton ("EXPORT", "EXPORT AS WAV (2048 PER FRAME)", pageEdit, 295, 195, 40, [this] { exportDialog(); });

    keyboard.lo = 36;
    keyboard.hi = 96;
    keyboard.bounds = { 4, 225, keyboard.preferredWidth(), KeyboardWidget::keyH + 2 };
    keyboard.isHeld = [this] (int n) { return proc.keyboardState.isNoteOnForChannels (0xffff, n); };

    book.bounds = { 50, 100, 100, 54 };
    book.warpName = [this]
    {
        const int t = juce::roundToInt (oscParam (selOsc, "w1type"));
        return t == 0 ? juce::String ("WARP 1 (OFF)") : juce::String (lich::warpName (t));
    };

    addWidget (book);
    addWidget (keyboard);
    addWidget (tabs);
    addWidget (presetSel);
    addWidget (oscTabs);
    addWidget (tableSel);
    addWidget (frameSel);
    addWidget (waveDraw);
    addWidget (harmBars);
    addWidget (strip);
    for (auto& e : entries) addWidget (*e.w);

    lastOns = proc.meters.noteOns.load();
    lastStatusCount = proc.getStatusCount();
    buildBackground();
    for (int i = 0; i < 30; ++i)
    {
        auto& d = parts[(size_t) i];
        d.kind = 0; d.x = 20.0f + rnd() * 160.0f; d.y = 20.0f + rnd() * 140.0f; d.vx = (rnd() - 0.5f) * 2.0f; d.vy = -1.0f - rnd() * 3.0f;
        d.maxLife = d.life = 3.0f + rnd() * 6.0f;
    }

    selOsc = juce::jlimit (0, 1, (int) p.apvts.state.getProperty ("osc", 0));
    oscTabs.index = selOsc;
    book.bind (*p.apvts.getParameter (params::oscId (selOsc, "pos")), *p.apvts.getParameter (params::oscId (selOsc, "w1amt")));
    setPage ((int) p.apvts.state.getProperty ("page", 0));
    for (int o = 0; o < 2; ++o) posShown[(size_t) o] = oscParam (o, "pos") * 0.01f;
    refreshCycle();
    refreshTerrain();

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

LichEditor::~LichEditor()
{
    juce::PopupMenu::dismissAllActiveMenus();
    if (work != nullptr && workDirty) publishWork();
    if (splash.isActive()) proc.splashSound.stop();
}

float LichEditor::param (const juce::String& id) const
{
    auto* r = proc.apvts.getRawParameterValue (id);
    return r != nullptr ? r->load() : 0.0f;
}

void LichEditor::setPage (int pg)
{
    page = juce::jlimit (0, numPages - 1, pg);
    tabs.index = page;
    proc.apvts.state.setProperty ("page", page, nullptr);
    updateVisibility();
}

void LichEditor::selectOsc (int o)
{
    if (work != nullptr && workDirty) publishWork();
    selOsc = juce::jlimit (0, 1, o);
    oscTabs.index = selOsc;
    proc.apvts.state.setProperty ("osc", selOsc, nullptr);
    book.bind (*proc.apvts.getParameter (params::oscId (selOsc, "pos")), *proc.apvts.getParameter (params::oscId (selOsc, "w1amt")));
    updateVisibility();
}

void LichEditor::updateVisibility()
{
    for (auto& e : entries) e.w->visible = e.page == page && (e.osc < 0 || e.osc == selOsc);
    const bool perOsc = page == pageOsc || page == pageSpect || page == pageEdit;
    oscTabs.visible = tableSel.visible = perOsc;
    waveDraw.visible = harmBars.visible = strip.visible = frameSel.visible = page == pageEdit;
}

int LichEditor::currentFrame() const
{
    auto t = proc.getTable (selOsc);
    if (t == nullptr) return 0;
    return juce::jlimit (0, t->frames - 1, juce::roundToInt (oscParam (selOsc, "pos") * 0.01f * (float) (t->frames - 1)));
}

//==============================================================================
std::shared_ptr<lich::Wavetable> LichEditor::ensureWork()
{
    auto cur = proc.getTable (selOsc);
    if (cur == nullptr) return nullptr;
    if (work == nullptr || workOsc != selOsc || cur.get() != lastPublished)
    {
        if (work != nullptr && workDirty) publishWork();
        work = std::make_shared<lich::Wavetable> (*cur);
        work->factory = -1;
        workOsc = selOsc;
        lastPublished = cur.get();
    }
    return work;
}

void LichEditor::publishWork()
{
    if (work == nullptr) return;
    auto copy = std::make_shared<lich::Wavetable> (*work);
    copy->updateTopHarm();
    proc.publishTable (workOsc, copy);
    lastPublished = copy.get();
    workDirty = false;
    publishTimer = 0.0f;
}

void LichEditor::editFrames (const std::function<void (lich::Wavetable&, int)>& fn)
{
    auto w = ensureWork();
    if (w == nullptr) return;
    if (scopeAll) for (int f = 0; f < w->frames; ++f) fn (*w, f);
    else fn (*w, std::min (currentFrame(), w->frames - 1));
    publishWork();
}

//==============================================================================
void LichEditor::showPresetMenu()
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

    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(),
                        [safe = juce::Component::SafePointer<LichEditor> (this), user] (int result)
                        {
                            if (safe == nullptr || result <= 0) return;
                            if (result <= presets::count()) safe->proc.setCurrentProgram (result - 1);
                            else if (result == 900) { safe->savePresetDialog(); return; }
                            else if (result == 901)
                            {
                                const auto dir = LichProcessor::userPresetFolder();
                                dir.createDirectory();
                                dir.startAsProcess();
                                return;
                            }
                            else if (result >= 1000 && result - 1000 < user.size()) safe->proc.loadUserPreset (user[result - 1000]);
                            safe->presetSel.flashNow();
                        });
}

void LichEditor::showTableMenu()
{
    juce::PopupMenu menu;
    auto t = proc.getTable (selOsc);
    for (int i = 0; i < lich::factory::count; ++i) menu.addItem (i + 1, lich::factory::names[i], true, t != nullptr && t->factory == i);
    menu.addSeparator();
    menu.addItem (100, "IMPORT WAVETABLE...");
    menu.addItem (101, "RESYNTHESISE SAMPLE (PHYLACTERY)...");
    menu.addItem (102, "EXPORT AS WAV...");
    menu.addItem (103, juce::String ("COPY FROM OSC ") + (selOsc == 0 ? "B" : "A"));
    menu.addItem (104, "OPEN WAVETABLE FOLDER");
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<LichEditor> (this)] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r <= lich::factory::count) safe->proc.loadFactoryTable (safe->selOsc, r - 1);
        else if (r == 100) safe->chooseFile (false);
        else if (r == 101) safe->chooseFile (true);
        else if (r == 102) safe->exportDialog();
        else if (r == 103)
        {
            if (auto other = safe->proc.getTable (1 - safe->selOsc))
                safe->proc.publishTable (safe->selOsc, std::make_shared<lich::Wavetable> (*other));
        }
        else if (r == 104)
        {
            const auto dir = LichProcessor::userTableFolder();
            dir.createDirectory();
            dir.startAsProcess();
        }
        safe->tableSel.flashNow();
    });
}

void LichEditor::chooseFile (bool resynth)
{
    const auto dir = LichProcessor::userTableFolder();
    dir.createDirectory();
    chooser = std::make_unique<juce::FileChooser> (resynth ? "Feed the book a sample" : "Import a wavetable", dir, tableio::wildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<LichEditor> (this), resynth] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f.existsAsFile())
                                  safe->proc.loadFileAsync (safe->selOsc, f, resynth ? LichProcessor::FileMode::resynth : LichProcessor::FileMode::autoDetect);
                          });
}

void LichEditor::exportDialog()
{
    const auto dir = LichProcessor::userTableFolder();
    dir.createDirectory();
    auto t = proc.getTable (selOsc);
    const juce::String name = t != nullptr ? juce::String (t->name).toLowerCase().replaceCharacter (' ', '_') : juce::String ("lich");
    chooser = std::make_unique<juce::FileChooser> ("Export wavetable", dir.getChildFile (name + ".wav"), "*.wav");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<LichEditor> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f != juce::File()) safe->proc.exportTable (safe->selOsc, f);
                          });
}

void LichEditor::savePresetDialog()
{
    const auto dir = LichProcessor::userPresetFolder();
    dir.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save Lich preset", dir.getChildFile (proc.getPresetDisplayName() + ".lich"), "*.lich");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<LichEditor> (this)] (const juce::FileChooser& fc)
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

//==============================================================================
bool LichEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (tableio::isAudioFile (juce::File (f))) return true;
    return false;
}

void LichEditor::fileDragMove (const juce::StringArray&, int x, int y)
{
    const float lx = (float) x / (float) getPixelScale(), ly = (float) y / (float) getPixelScale();
    dropHover = book.bounds.toFloat().expanded (6.0f).contains (lx, ly) ? 1 : 2;
}

void LichEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    fileDragMove (files, x, y);
    const int where = dropHover;
    dropHover = 0;
    for (auto& f : files)
    {
        const juce::File file (f);
        if (! tableio::isAudioFile (file)) continue;
        proc.loadFileAsync (selOsc, file, where == 1 ? LichProcessor::FileMode::resynth : LichProcessor::FileMode::autoDetect);
        break;
    }
}

//==============================================================================
void LichEditor::advanceForTest (float seconds)
{
    constexpr float dt = 1.0f / 60.0f;
    for (float t = 0.0f; t < seconds - 1.0e-4f; t += dt)
    {
        time += dt;
        book.update (dt); keyboard.update (dt); tabs.update (dt); oscTabs.update (dt); presetSel.update (dt); tableSel.update (dt);
        frameSel.update (dt); waveDraw.update (dt); harmBars.update (dt); strip.update (dt);
        for (auto& e : entries) e.w->update (dt);
        tick (dt);
        if (splash.isActive()) splash.update (dt);
    }
}

float LichEditor::rnd() noexcept
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return (float) (rngState >> 8) * (1.0f / 16777216.0f);
}

//==============================================================================
void LichEditor::refreshCycle()
{
    for (int o = 0; o < 2; ++o)
    {
        auto t = proc.getTable (o);
        if (t == nullptr) continue;
        lich::FrameSpec s;
        s.pos = posShown[(size_t) o];
        s.spectral = juce::roundToInt (oscParam (o, "interp")) == 1;
        s.shift = proc.meters.shift[(size_t) o].load();
        if (proc.meters.active.load() == 0) s.shift = oscParam (o, "shift");
        s.comb = oscParam (o, "comb") * 0.01f;
        s.teeth = oscParam (o, "teeth");
        s.tilt = oscParam (o, "tilt");
        s.blur = oscParam (o, "blur") * 0.01f;
        int wt[2] { juce::roundToInt (oscParam (o, "w1type")), juce::roundToInt (oscParam (o, "w2type")) };
        float wa[2] { proc.meters.warp[(size_t) (o * 2)].load(), proc.meters.warp[(size_t) (o * 2 + 1)].load() };
        if (proc.meters.active.load() == 0) { wa[0] = oscParam (o, "w1amt") * 0.01f; wa[1] = oscParam (o, "w2amt") * 0.01f; }
        const float key = s.pos * 7.0f + s.shift * 0.37f + s.comb * 3.1f + s.teeth * 0.11f + s.tilt * 0.53f + s.blur * 1.7f
                          + (float) wt[0] * 13.0f + wa[0] * 2.9f + (float) wt[1] * 17.0f + wa[1] * 3.7f + (s.spectral ? 0.5f : 0.0f);
        const bool needSpec = o == selOsc;
        if (t.get() == cycTable[(size_t) o] && std::abs (key - cycKey[(size_t) o]) < 1.0e-5f && ! needSpec) continue;
        cycTable[(size_t) o] = t.get();
        cycKey[(size_t) o] = key;
        const int H = std::min (256, std::max (1, t->topHarm));
        if (needSpec)
        {
            lich::FrameSpec raw;
            raw.pos = s.pos; raw.spectral = s.spectral;
            lich::buildPolarFrame (*t, raw, 95, scratch);
            for (int h = 0; h < 96; ++h) specRaw[(size_t) h] = h >= 1 ? scratch.m[(size_t) h] : 0.0f;
        }
        lich::buildPolarFrame (*t, s, H, scratch);
        if (needSpec) for (int h = 0; h < 96; ++h) specFilt[(size_t) h] = h >= 1 && h <= H ? scratch.m[(size_t) h] : 0.0f;
        cycN = lich::tableSizeFor (H);
        lich::renderPolar (scratch.m.data(), scratch.p.data(), H, cycBuf.data(), cycN, fft, scratch);
        for (int i = 0; i < 192; ++i)
        {
            const float ph = (float) i / 192.0f;
            cycle[(size_t) o][(size_t) i] = lich::warpedRead (cycBuf.data(), cycN, ph, wt, wa, std::sin (lich::twoPi * ph));
        }
    }
}

void LichEditor::refreshTerrain()
{
    auto t = proc.getTable (selOsc);
    if (t == nullptr) { terrainRows = 0; return; }
    if (t.get() == terrainTable) return;
    terrainTable = t.get();
    terrainFrames = t->frames;
    terrainRows = std::min (maxRows, t->frames);
    for (int r = 0; r < terrainRows; ++r)
    {
        const int f = terrainRows > 1 ? (int) std::lround ((double) r * (t->frames - 1) / (terrainRows - 1)) : 0;
        for (int c = 0; c < terrainCols; ++c) terrain[(size_t) r][(size_t) c] = t->sampleAt (f, (float) c / (float) terrainCols);
    }
}

//==============================================================================
void LichEditor::tick (float dt)
{
    // status from the processor (async loads)
    if (proc.getStatusCount() != lastStatusCount)
    {
        lastStatusCount = proc.getStatusCount();
        setStatus (proc.getStatus());
    }
    statusTime = std::max (0.0f, statusTime - dt);

    // throttled publishing while drawing
    publishTimer += dt;
    if (work != nullptr && workDirty && publishTimer > 0.06f) publishWork();
    if (work != nullptr && ! workDirty)
    {
        auto cur = proc.getTable (workOsc);
        if (cur.get() != lastPublished) work.reset(); // replaced from elsewhere (preset, load)
    }

    // meters
    const bool playing = proc.meters.active.load() > 0;
    for (int o = 0; o < 2; ++o)
    {
        const float target = playing ? proc.meters.pos[(size_t) o].load() : oscParam (o, "pos") * 0.01f;
        posShown[(size_t) o] += (target - posShown[(size_t) o]) * ease (dt, 30.0f);
        const float w = playing ? std::max (proc.meters.warp[(size_t) (o * 2)].load(), proc.meters.warp[(size_t) (o * 2 + 1)].load())
                                : std::max (oscParam (o, "w1amt"), oscParam (o, "w2amt")) * 0.01f;
        const bool anyWarp = juce::roundToInt (oscParam (o, "w1type")) != 0 || juce::roundToInt (oscParam (o, "w2type")) != 0;
        warpShown[(size_t) o] += ((anyWarp ? w : 0.0f) - warpShown[(size_t) o]) * ease (dt, 12.0f);
    }
    const float e = proc.meters.env.load();
    env += (e - env) * ease (dt, e > env ? 30.0f : 6.0f);
    const float pk = std::max (proc.meters.outPeakL.exchange (0.0f), proc.meters.outPeakR.exchange (0.0f));
    const float lvl = juce::jlimit (0.0f, 1.0f, (gainToDb (pk) + 42.0f) / 42.0f);
    crown += (lvl - crown) * ease (dt, lvl > crown ? 25.0f : 3.0f);
    jaw += (lvl * lvl - jaw) * ease (dt, 14.0f);
    auto meterStep = [&] (Meter& m, float g)
    {
        const float n = juce::jlimit (0.0f, 1.0f, (gainToDb (g) + 48.0f) / 48.0f);
        m.shown = n > m.shown ? n : m.shown + (n - m.shown) * ease (dt, 6.0f);
        if (m.shown >= m.peak) { m.peak = m.shown; m.hold = 0.8f; }
        else if ((m.hold -= dt) < 0.0f) m.peak = std::max (m.shown, m.peak - dt * 0.5f);
    };
    meterStep (mL, pk);
    meterStep (mR, pk);

    // SOUL DRAIN
    const bool tgt = juce::roundToInt (param (params::drainTarget)) == 2 || juce::roundToInt (param (params::drainTarget)) == selOsc;
    const float drain = tgt ? param (params::drainAmount) * 0.01f : 0.0f;
    const float frz = tgt && param (params::drainFreeze) > 0.5f ? 1.0f : 0.0f;
    const float sc = tgt ? param (params::drainScatter) * 0.01f : 0.0f;
    drainVis += (std::max ({ drain, frz * 0.8f, sc * 0.7f }) - drainVis) * ease (dt, 4.0f);
    freezeVis += (frz - freezeVis) * ease (dt, 5.0f);
    scatterVis += (sc - scatterVis) * ease (dt, 5.0f);
    armRaise += ((drainVis > 0.05f ? 1.0f : 0.0f) - armRaise) * ease (dt, 3.0f);
    busyVis += ((proc.isBusy() ? 1.0f : 0.0f) - busyVis) * ease (dt, 4.0f);

    refreshCycle();
    refreshTerrain();

    // note-on spells: sparks from the fingertips into the book
    const uint32_t ons = proc.meters.noteOns.load();
    if (ons != lastOns)
    {
        const int n = (int) std::min<uint32_t> (ons - lastOns, 4u);
        lastOns = ons;
        spell = 1.0f;
        for (int k = 0; k < n * 6; ++k)
            for (auto& p : parts)
                if (p.life <= 0.0f)
                {
                    const bool left = (k & 1) == 0;
                    p.kind = 1;
                    p.x = left ? 62.0f : 138.0f; p.y = 104.0f;
                    p.vx = (left ? 1.0f : -1.0f) * (6.0f + rnd() * 18.0f); p.vy = 8.0f + rnd() * 14.0f;
                    p.maxLife = p.life = 0.4f + rnd() * 0.5f;
                    break;
                }
    }
    spell = std::max (0.0f, spell - dt * 2.5f);

    // pages: the shown frame of the selected oscillator
    auto t = proc.getTable (selOsc);
    const int frames = t != nullptr ? t->frames : 1;
    const int fr = juce::jlimit (0, frames - 1, juce::roundToInt (posShown[(size_t) selOsc] * (float) (frames - 1)));
    flipCooldown -= dt;
    if (fr != shownFrame && flipCooldown <= 0.0f)
    {
        const int dir = fr > shownFrame ? 1 : -1;
        for (auto& f : flips) if (! f.alive) { f.alive = true; f.p = 0.0f; f.dir = dir; break; }
        shownFrame = fr;
        flipCooldown = 0.045f;
    }
    if (busyVis > 0.3f && flipCooldown <= 0.0f)
    {
        for (auto& f : flips) if (! f.alive) { f.alive = true; f.p = 0.0f; f.dir = 1; break; }
        flipCooldown = 0.12f;
    }
    for (auto& f : flips)
        if (f.alive) { f.p += dt / 0.24f; if (f.p >= 1.0f) f.alive = false; }
    bookPage = shownFrame;

    // particles
    moteAcc += dt * (2.0f + env * 10.0f);
    while (moteAcc > 1.0f)
    {
        moteAcc -= 1.0f;
        for (auto& p : parts)
            if (p.life <= 0.0f)
            {
                p.kind = 0;
                p.x = 60.0f + rnd() * 80.0f; p.y = 120.0f + rnd() * 6.0f;
                p.vx = (rnd() - 0.5f) * 4.0f; p.vy = -4.0f - rnd() * 6.0f;
                p.maxLife = p.life = 2.0f + rnd() * 3.0f;
                break;
            }
    }
    if (scatterVis > 0.05f || busyVis > 0.05f)
    {
        wispAcc += dt * (scatterVis * 25.0f + busyVis * 40.0f);
        while (wispAcc > 1.0f)
        {
            wispAcc -= 1.0f;
            for (auto& p : parts)
                if (p.life <= 0.0f)
                {
                    if (busyVis > 0.05f && rnd() < busyVis)
                    {
                        // drawn into the book from all around
                        const float a = rnd() * lich::twoPi;
                        p.kind = 3; p.x = 100.0f + std::cos (a) * 70.0f; p.y = 128.0f + std::sin (a) * 50.0f;
                        p.vx = 0; p.vy = 0;
                        p.maxLife = p.life = 0.9f + rnd() * 0.5f;
                    }
                    else
                    {
                        const float u = rnd() * 0.9f;
                        p.kind = 2;
                        p.x = (1 - u) * (1 - u) * 112.0f + 2 * u * (1 - u) * 162.0f + u * u * 152.0f;
                        p.y = (1 - u) * (1 - u) * 122.0f + 2 * u * (1 - u) * 112.0f + u * u * 66.0f;
                        p.vx = (rnd() - 0.5f) * 10.0f; p.vy = (rnd() - 0.5f) * 10.0f - 3.0f;
                        p.maxLife = p.life = 0.8f + rnd() * 1.0f;
                    }
                    break;
                }
        }
    }
    for (auto& p : parts)
    {
        if (p.life <= 0.0f) continue;
        p.life -= dt;
        if (p.kind == 3)
        {
            const float dx = 100.0f - p.x, dy = 132.0f - p.y;
            p.vx += (dx * 3.0f - dy * 2.0f) * dt;
            p.vy += (dy * 3.0f + dx * 2.0f) * dt;
            p.vx *= 1.0f - dt * 1.5f; p.vy *= 1.0f - dt * 1.5f;
            if (dx * dx + dy * dy < 30.0f) p.life = 0.0f;
        }
        else if (p.kind == 1) p.vy += 30.0f * dt;
        else p.vx += std::sin (time * 1.3f + p.y * 0.1f) * dt * 2.0f;
        p.x += p.vx * dt; p.y += p.vy * dt;
    }
}

//==============================================================================
void LichEditor::buildBackground()
{
    bg.assign ((size_t) (stageW * stageH), pal::voidC);
    for (int y = 0; y < stageH; ++y)
        for (int x = 0; x < stageW; ++x)
        {
            RGB c = mix (0x050509, 0x0a0a17, (float) y / (float) stageH);
            // pillars
            const bool pillar = (x >= 10 && x <= 24) || (x >= 176 && x <= 190);
            if (pillar)
            {
                const int bx = x < 100 ? x - 10 : x - 176;
                c = mix (0x0d0c18, 0x15142a, 0.4f + 0.4f * hash01 (x / 3, y / 5));
                if (y % 9 == 0 || (bx == 7 && (y / 9) % 2 == 0)) c = 0x08070f;
                if (bx == 0 || bx == 14) c = 0x07060c;
            }
            // pointed window behind the lich
            const float dx = (float) (x - 100);
            const float archTop = 8.0f + std::abs (dx) * 0.9f + dx * dx * 0.012f;
            const bool inWin = std::abs (dx) < 34.0f && (float) y > archTop && y < 100;
            const bool frame = std::abs (dx) < 37.0f && (float) y > archTop - 3.0f && y < 103 && ! inWin;
            if (frame) c = mix (0x100f1e, 0x17162b, hash01 (x / 2, y / 3));
            if (inWin)
            {
                c = mix (0x0a0b1e, 0x0d1030, (float) (100 - y) / 92.0f);
                if (std::abs (dx) < 1.0f || (y == 52)) c = 0x100f1e;              // tracery
                if ((hash (x, y) & 255) == 0) c = mix (c, lichpal::frost, 0.6f);   // stars
                if ((hash (x + 7, y) & 1023) == 0) c = mix (c, lichpal::hot, 0.5f);
            }
            bg[(size_t) (y * stageW + x)] = c;
        }
}

void LichEditor::paintScene (Canvas& c)
{
    c.clear (pal::voidC);
    for (int y = 0; y < stageH; ++y)
        for (int x = 0; x < stageW; ++x) c.set (x, y, bg[(size_t) (y * stageW + x)]);

    // light of the book (dithered halo)
    const float glow = 0.18f + 0.35f * env + 0.3f * busyVis + (dropHover == 1 ? 0.4f : 0.0f);
    for (int y = 70; y < 175; ++y)
        for (int x = 20; x < 180; ++x)
        {
            const float dx = (float) (x - 100) / 70.0f, dy = (float) (y - 128) / 42.0f;
            const float d = dx * dx + dy * dy;
            if (d < 1.0f && Canvas::bayer (x, y, (1.0f - d) * glow)) c.add (x, y, lichpal::frost, 0.07f);
        }

    drawLich (c);
    drawBook (c);
    drawWaveLine (c);
    {
        // hands above the book corners (the right one rises while draining)
        const float by = std::round (std::sin (time * 1.1f) * 1.5f);
        const float rx = 138.0f + armRaise * 14.0f, ry = 100.0f - armRaise * 34.0f;
        drawArm (c, 77.0f, 60.0f + by, 62.0f, 100.0f + by, false, env);
        drawArm (c, 123.0f, 60.0f + by, rx, ry + by, armRaise > 0.5f, std::max (env, drainVis));
    }
    drawThread (c);
    drawTerrain (c);
    drawParticles (c);
    drawTitle (c);
    drawPanel (c);
}

void LichEditor::drawLich (Canvas& c)
{
    const int by = (int) std::lround (std::sin (time * 1.1f) * 1.5f);
    const int cx = 100;

    // robe: from the shoulders down, tattered hem swaying behind the book
    for (int y = 46; y < 128; ++y)
    {
        const float hw = y < 58 ? 14.0f + (float) (y - 46) * 1.4f : 31.0f + (float) (y - 58) * 0.16f;
        for (int x = cx - (int) hw; x <= cx + (int) hw; ++x)
        {
            const float sway = std::sin (time * 1.7f + (float) x * 0.35f) * 1.6f;
            const int hem = 112 + (int) (hash (x, 3) % 9) + (int) sway;
            if (y > hem) continue;
            const float fold = std::sin ((float) x * 0.9f + std::sin ((float) y * 0.05f + time * 0.6f) * 1.5f);
            RGB col = fold > 0.6f ? lichpal::robeHi : (fold < -0.5f ? lichpal::robeDark : lichpal::robeMid);
            if (std::abs ((float) (x - cx)) > hw - 1.5f) col = lichpal::robeDark;
            if (y > hem - 3 && Canvas::bayer (x, y, 0.5f)) col = lichpal::robeDark;
            c.set (x, y + by, col);
            // underlight from the book
            if (y > 96) c.add (x, y + by, lichpal::frost, 0.05f * (float) (y - 96) / 30.0f * (0.6f + env));
        }
    }
    // hood
    for (int y = 12; y < 62; ++y)
        for (int x = cx - 19; x <= cx + 19; ++x)
        {
            const float dx = (float) (x - cx) / 18.0f, dy = (float) (y - 36) / 24.0f;
            if (dx * dx + dy * dy > 1.0f) continue;
            const float fold = std::sin ((float) x * 0.7f - (float) y * 0.15f);
            c.set (x, y + by, fold > 0.5f ? lichpal::robeHi : lichpal::robeMid);
            if (dx * dx + dy * dy > 0.82f) c.set (x, y + by, lichpal::robeDark);
        }
    // the face hollow
    for (int y = 19; y < 52; ++y)
        for (int x = cx - 12; x <= cx + 12; ++x)
        {
            const float dx = (float) (x - cx) / 11.5f, dy = (float) (y - 35) / 15.0f;
            if (dx * dx + dy * dy <= 1.0f) c.set (x, y + by, 0x040309);
        }

    // chest opening with ribs and the soul
    const float pulse = 0.5f + 0.5f * std::sin (time * 3.0f);
    for (int y = 54; y < 86; ++y)
    {
        const int hw = (int) (2.0f + (float) (y - 54) * 0.28f);
        for (int x = cx - hw; x <= cx + hw; ++x) c.set (x, y + by, 0x05040b);
    }
    {
        const float soul = 0.25f + 0.55f * env + 0.15f * pulse;
        for (int y = -7; y <= 7; ++y)
            for (int x = -7; x <= 7; ++x)
            {
                const float d = std::sqrt ((float) (x * x + y * y));
                if (d < 6.5f) c.add (cx + x, 72 + y + by, lichpal::frost, soul * 0.45f * (1.0f - d / 6.5f));
            }
        c.set (cx, 72 + by, mix (lichpal::frost, lichpal::hot, soul));
    }
    for (int r = 0; r < 6; ++r)
    {
        const int y = 58 + r * 4 + by;
        const int hw = 3 + r;
        for (int x = cx - hw; x <= cx + hw; ++x)
        {
            if (x == cx) continue;
            const int sag = std::abs (x - cx) > hw - 2 ? 1 : 0;
            c.set (x, y + sag, std::abs (x - cx) < 2 ? lichpal::boneMid : lichpal::boneHi);
        }
    }
    c.vline (cx, 56 + by, 80 + by, lichpal::boneMid);

    // skull
    const int sx = cx - 6, sy = 25 + by;
    const int jawDrop = (int) std::lround (jaw * 2.0f);
    for (int j = 0; j < 15; ++j)
        for (int i = 0; i < 13; ++i)
        {
            const char ch = skull[j][i];
            if (ch == '.' ) continue;
            const int yy = sy + j + (j >= 12 ? jawDrop : 0);
            RGB col = lichpal::boneHi;
            if (ch == 'O' || ch == 'n') col = 0x050409;
            else if (ch == 't') col = lichpal::boneHi;
            else
            {
                if (i >= 9 || j >= 10) col = lichpal::boneMid;
                if (i >= 11 || (j >= 13 && i >= 8)) col = lichpal::boneDark;
                if (i <= 3 && j <= 3) col = mix (lichpal::boneHi, pal::bone, 0.5f);
            }
            c.set (sx + i, yy, col);
        }
    // eyes
    const float eye = 0.4f + 0.6f * std::max (env, spell * 0.8f);
    for (int e = 0; e < 2; ++e)
    {
        const int ex = sx + (e == 0 ? 3 : 9), ey = sy + 6;
        for (int y = -3; y <= 3; ++y)
            for (int x = -3; x <= 3; ++x)
            {
                const float d = std::sqrt ((float) (x * x + y * y));
                if (d < 3.5f) c.add (ex + x, ey + y, lichpal::frost, eye * 0.25f * (1.0f - d / 3.5f));
            }
        c.set (ex, ey, mix (lichpal::frost, lichpal::hot, eye));
        c.set (ex, ey + 1, mix (lichpal::dim, lichpal::frost, eye));
    }

    // crown: band + five spikes, gems glow with the level
    const int cy0 = sy - 1;
    const int spikeX[5] = { -6, -3, 0, 3, 6 }, spikeH[5] = { 4, 6, 9, 6, 4 };
    const RGB metal = mix (lichpal::gold, lichpal::hot, crown * 0.3f);
    for (int x = -7; x <= 7; ++x)
    {
        c.set (cx + x, cy0, metal);
        c.set (cx + x, cy0 + 1, mix (metal, lichpal::boneDark, 0.5f));
    }
    for (int k = 0; k < 5; ++k)
    {
        const int x = cx + spikeX[k];
        c.vline (x, cy0 - spikeH[k], cy0, metal);
        if (spikeH[k] > 5) c.vline (x + (spikeX[k] < 0 ? 1 : (spikeX[k] > 0 ? -1 : 1)), cy0 - spikeH[k] + 3, cy0, mix (metal, lichpal::boneDark, 0.4f));
        const int gy = cy0 - spikeH[k] - 1;
        const float g = 0.2f + 0.8f * crown;
        c.set (x, gy, mix (lichpal::dim, k == 2 ? lichpal::hot : lichpal::frost, g));
        for (int y = -4; y <= 4; ++y)
            for (int xx = -4; xx <= 4; ++xx)
            {
                const float d = std::sqrt ((float) (xx * xx + y * y));
                if (d < 4.5f && d > 0.5f) c.add (x + xx, gy + y, lichpal::frost, crown * crown * 0.22f * (1.0f - d / 4.5f));
            }
        // rays at high levels
        if (crown > 0.6f)
            for (int r = 2; r < 4 + (int) (crown * 14.0f); ++r)
                if (Canvas::bayer (x, gy - r, (crown - 0.6f) * 2.5f * (1.0f - (float) r / 18.0f))) c.add (x, gy - r, lichpal::frost, 0.35f);
    }
    // band gem
    c.fillRect (cx - 1, cy0, 3, 2, mix (lichpal::dim, lichpal::frost, 0.3f + 0.7f * crown));
    c.set (cx, cy0, mix (lichpal::frost, lichpal::hot, crown));
}

void LichEditor::drawArm (Canvas& c, float sx, float sy, float wx, float wy, bool up, float glowAmt)
{
    // sleeve: widening towards the wrist
    const int steps = 24;
    for (int i = 0; i <= steps; ++i)
    {
        const float t = (float) i / (float) steps;
        const float x = sx + (wx - sx) * t, y = sy + (wy - sy) * t;
        const float r = 2.5f + t * 2.2f;
        c.disc ((int) std::lround (x), (int) std::lround (y), r, lichpal::robeMid);
        c.set ((int) std::lround (x), (int) std::lround (y - r), lichpal::robeHi);
    }
    // the cuff (ragged)
    for (int k = -4; k <= 4; ++k) c.set ((int) wx + k, (int) wy + 3 + (int) (hash (k, (int) wx) % 3), lichpal::robeDark);

    // bony hand
    const int hx = (int) std::lround (wx), hy = (int) std::lround (wy) + (up ? -4 : 4);
    c.fillRect (hx - 1, hy - 1, 3, 3, lichpal::boneMid);
    c.set (hx - 1, hy - 1, lichpal::boneHi);
    const int dir = up ? -1 : 1;
    const float flex = std::sin (time * 2.3f + wx) * 0.5f + spell;
    for (int f = 0; f < 4; ++f)
    {
        const int fx = hx - 2 + f + (f >= 2 ? 1 : 0);
        const int len = (f == 0 || f == 3) ? 3 : 4;
        int x = fx, y = hy + dir * 2;
        for (int s = 0; s < len; ++s)
        {
            c.set (x, y, s == len - 1 ? lichpal::boneMid : lichpal::boneHi);
            y += dir;
            if (s == 1) x += (f < 2 ? -1 : 1) * (flex > 0.6f ? 1 : 0);
        }
        // fingertip light
        const float g = glowAmt * (0.4f + 0.6f * spell);
        if (g > 0.05f)
        {
            c.add (x, y, lichpal::frost, g * 0.8f);
            c.add (x, y + dir, lichpal::frost, g * 0.4f);
        }
    }
}

void LichEditor::drawRunes (Canvas& c, int x0, int x1, int side, int pg, int yoff)
{
    const int wt0 = juce::roundToInt (oscParam (selOsc, "w1type")), wt1 = juce::roundToInt (oscParam (selOsc, "w2type"));
    const int wt = wt0 != 0 ? wt0 : wt1;
    const float w = warpShown[(size_t) selOsc];
    const RGB ink = mix (lichpal::inkC, lichpal::frost, env * 0.35f + w * 0.2f);
    for (int r = 0; r < 4; ++r)
    {
        const int ry = pageTop + 4 + r * 5 + yoff;
        for (int i = 0; ; ++i)
        {
            int x = x0 + 2 + i * 5;
            if (x + 3 > x1 - 1) break;
            const uint32_t h = hash (pg * 2 + side, r * 31 + i);
            if ((h & 7) == 0) continue; // word gaps
            const auto& g = runes[h >> 4 & 15];
            float dx = std::sin ((float) r * 1.7f + (float) i * 0.9f + time * 3.0f) * w * 2.0f;
            float dy = std::cos ((float) i * 1.3f + time * 2.3f) * w * 1.2f;
            bool flipV = false, flipH = false, stretch = false;
            switch (wt)
            {
                case lich::warpBend:    dy += std::sin ((float) (x - x0) / (float) (x1 - x0) * lich::pi) * w * 3.0f; break;
                case lich::warpSync:    stretch = w > 0.2f; break;
                case lich::warpFold:    flipV = w > 0.25f && ((i + r) & 1); break;
                case lich::warpFormant: dx -= (float) (x - x0) * w * 0.45f; break;
                case lich::warpMirror:  flipH = side == 1 && w > 0.2f; break;
                case lich::warpFm:      dx += (hash01 (i, r + (int) (time * 12.0f)) - 0.5f) * w * 4.0f; break;
                default: break;
            }
            const int gx = x + (int) std::lround (dx), gy = ry + (int) std::lround (dy);
            for (int j = 0; j < 4; ++j)
                for (int k = 0; k < 3; ++k)
                {
                    const int sj = flipV ? 3 - j : j, sk = flipH ? 2 - k : k;
                    if (g[sj][sk] != '#') continue;
                    int px_ = gx + k, py = gy + j;
                    if (wt == lich::warpQuant && w > 0.05f)
                    {
                        if (Canvas::bayer (px_, py, w * 0.7f)) continue;
                        px_ &= ~1;
                    }
                    if (wt == lich::warpPwm) px_ = gx + (int) ((float) k * (1.0f + w));
                    c.set (px_, py, ink);
                    if (stretch) c.set (px_ + 3, py, mix (ink, lichpal::vellum, 0.5f));
                }
        }
    }
}

void LichEditor::drawBook (Canvas& c)
{
    const int bb = (int) std::lround (std::sin (time * 1.3f + 1.0f) * 1.0f);
    const float hot = dropHover == 1 ? 1.0f : 0.0f;

    // cover
    for (int y = 121; y <= 154; ++y)
        for (int x = 50; x <= 150; ++x)
        {
            const bool corner = (x - 50 + y - 121 < 3) || (150 - x + y - 121 < 3) || (x - 50 + 154 - y < 3) || (150 - x + 154 - y < 3);
            if (corner) continue;
            RGB col = mix (lichpal::leather, 0x2a2450, hash01 (x / 2, y / 2) * 0.3f);
            if (y >= 152 || x <= 51 || x >= 149) col = mix (col, pal::voidC, 0.4f);
            c.set (x, y + bb, col);
        }
    // corner guards + clasp gem (lights while drinking a sample)
    for (int k = 0; k < 4; ++k)
    {
        const int x = k & 1 ? 146 : 51, y = (k & 2 ? 150 : 122) + bb;
        c.fillRect (x, y, 3, 3, lichpal::gold);
    }
    const float gem = 0.3f + 0.7f * std::max (busyVis * (0.5f + 0.5f * std::sin (time * 9.0f)), hot);
    c.fillRect (98, 151 + bb, 5, 3, lichpal::gold);
    c.fillRect (99, 152 + bb, 3, 1, mix (lichpal::dim, lichpal::hot, gem));
    // page block edge (many pages)
    for (int x = 54; x <= 146; ++x)
        for (int y = pageBot + 1; y <= pageBot + 3; ++y)
            c.set (x, y + bb, (y + x / 3) % 2 == 0 ? lichpal::vellumLo : mix (lichpal::vellumLo, lichpal::vellum, 0.4f));

    // the two pages
    for (int x = spineX - pageHalf; x <= spineX + pageHalf; ++x)
    {
        const float d = std::abs ((float) (x - spineX)) / (float) pageHalf;
        const int top = pageTop - (int) std::lround (3.0f * std::sin (lich::pi * std::min (1.0f, d * 1.2f))) + (d > 0.95f ? 1 : 0);
        const int bot = pageBot - (int) std::lround (1.5f * std::sin (lich::pi * d));
        for (int y = top; y <= bot; ++y)
        {
            float shade = 0.75f + 0.25f * std::min (1.0f, d * 5.0f) - (d > 0.9f ? 0.15f : 0.0f);
            shade += (hash01 (x, y) - 0.5f) * 0.06f;
            RGB col = mix (lichpal::vellumLo, lichpal::vellum, shade);
            if (x == spineX) col = lichpal::vellumLo;
            c.set (x, y + bb, col);
            c.add (x, y + bb, lichpal::frost, (0.06f + 0.12f * env + 0.2f * hot) * (1.0f - (float) (y - top) / 26.0f));
        }
    }
    drawRunes (c, spineX - pageHalf + 3, spineX - 2, 0, bookPage, bb);
    drawRunes (c, spineX + 2, spineX + pageHalf - 2, 1, bookPage, bb);
    {
        auto t = proc.getTable (selOsc);
        const auto num = juce::String (bookPage + 1).toStdString();
        font::drawRight (c, spineX + pageHalf - 3, pageBot - 6 + bb, num, lichpal::vellumLo);
        if (t != nullptr && t->frames > 1)
        {
            // a bookmark ribbon at the position within the whole table
            const float pos = posShown[(size_t) selOsc];
            const int rx = spineX - pageHalf + 4 + (int) std::lround (pos * (float) (2 * pageHalf - 8));
            c.vline (rx, pageBot + 1, pageBot + 7 + bb, lichpal::frost);
            c.set (rx, pageBot + 8 + bb, lichpal::dim);
        }
    }

    // turning pages
    for (auto& f : flips)
    {
        if (! f.alive) continue;
        const float a = f.p * lich::pi;
        const float wv = (f.dir > 0 ? std::cos (a) : -std::cos (a)) * (float) pageHalf;
        const float lift = std::sin (a) * 10.0f;
        const int xa = std::min (spineX, spineX + (int) wv), xb = std::max (spineX, spineX + (int) wv);
        const float edgeOn = std::abs (std::cos (a));
        for (int x = xa; x <= xb; ++x)
        {
            const float t = std::abs ((float) (x - spineX)) / std::max (1.0f, std::abs (wv));
            const int top = pageTop - 1 - (int) std::lround (lift * t);
            const int bot = pageBot - (int) std::lround (lift * 0.7f * t);
            for (int y = top; y <= bot; ++y)
            {
                RGB col = mix (lichpal::vellumLo, lichpal::vellum, 0.45f + 0.5f * edgeOn);
                if (((y - top) % 5) == 3 && t > 0.15f && t < 0.9f && Canvas::bayer (x, y, 0.5f)) col = mix (col, lichpal::inkC, 0.5f);
                c.set (x, y + bb, col);
            }
            if (x == (f.dir > 0 ? (wv >= 0 ? xb : xa) : (wv >= 0 ? xb : xa)))
                c.vline (x, top + bb, bot + bb, lichpal::hot);
        }
    }

    // drop hint
    if (dropHover == 1)
        for (int x = 48; x <= 152; ++x) { c.dither (x, 118 + bb, lichpal::hot, 0.5f); c.dither (x, 157 + bb, lichpal::hot, 0.5f); }
}

void LichEditor::drawWaveLine (Canvas& c)
{
    const int x0 = 56, w = 89, cy = 108 + (int) std::lround (std::sin (time * 1.3f + 1.0f));
    const float bright = 0.45f + 0.55f * std::max (env, 0.25f);
    const int other = 1 - selOsc;
    const bool otherOn = oscParam (other, "on") > 0.5f && oscParam (other, "level") > 0.5f;
    for (int pass = otherOn ? 0 : 1; pass < 2; ++pass)
    {
        const int o = pass == 0 ? other : selOsc;
        if (pass == 1 && oscParam (o, "on") < 0.5f) continue;
        int ly = 0;
        for (int i = 0; i < w; ++i)
        {
            const float v = cycle[(size_t) o][(size_t) (i * 192 / w)];
            const int y = cy - (int) std::lround (juce::jlimit (-1.2f, 1.2f, v) * 10.0f);
            if (pass == 0)
            {
                if (i > 0) c.line (x0 + i - 1, ly, x0 + i, y, mix (lichpal::deep, lichpal::dim, 0.9f));
            }
            else
            {
                for (int k = -3; k <= 3; ++k)
                    if (k != 0) c.add (x0 + i, y + k, lichpal::frost, bright * 0.22f / (float) std::abs (k));
                if (i > 0) c.line (x0 + i - 1, ly, x0 + i, y, mix (lichpal::frost, lichpal::hot, bright));
            }
            ly = y;
        }
    }
}

void LichEditor::drawThread (Canvas& c)
{
    if (drainVis < 0.02f) return;
    float mx = 1.0e-6f;
    for (int h = 1; h < 96; ++h) mx = std::max (mx, specFilt[(size_t) h]);
    const float by = std::round (std::sin (time * 1.1f) * 1.5f);
    const float ex = 152.0f, ey = 62.0f + by;
    const float len = 0.25f + 0.75f * std::min (1.0f, drainVis * 1.2f);
    const int steps = 90;
    for (int i = 0; i <= steps; ++i)
    {
        const float u = (float) i / (float) steps;
        if (u > len) break;
        const float px_ = (1 - u) * (1 - u) * 112.0f + 2 * u * (1 - u) * 166.0f + u * u * ex;
        const float py = (1 - u) * (1 - u) * 122.0f + 2 * u * (1 - u) * 116.0f + u * u * ey;
        const int h = juce::jlimit (1, 95, (int) std::lround (std::exp (u * std::log (64.0f))));
        const float m = std::sqrt (specFilt[(size_t) h] / mx);
        const float live = 1.0f - freezeVis;
        const float wig = std::sin (u * 22.0f - time * 6.0f) * (0.5f + 2.5f * m) * live;
        // normal of the curve
        const float tx = 2 * (1 - u) * (166.0f - 112.0f) + 2 * u * (ex - 166.0f);
        const float ty = 2 * (1 - u) * (116.0f - 122.0f) + 2 * u * (ey - 116.0f);
        const float tl = std::max (0.001f, std::sqrt (tx * tx + ty * ty));
        const float nx = -ty / tl, ny = tx / tl;
        const int x = (int) std::lround (px_ + nx * wig), y = (int) std::lround (py + ny * wig);
        const float a = std::min (1.0f, drainVis * 1.3f) * (0.45f + 0.55f * m);
        const RGB col = mix (lichpal::frost, lichpal::hot, freezeVis * 0.7f + m * 0.3f);
        c.blend (x, y, col, std::min (1.0f, a + 0.2f));
        if (m > 0.35f) { c.add (x + (int) std::lround (nx), y + (int) std::lround (ny), lichpal::frost, a * 0.6f); c.add (x - (int) std::lround (nx), y - (int) std::lround (ny), lichpal::frost, a * 0.6f); }
        // frozen: ice crystals along the thread
        if (freezeVis > 0.3f && (hash (i, 9) % 7) == 0)
        {
            const int l = 1 + (int) (m * 3.0f);
            for (int k = 1; k <= l; ++k) { c.blend (x + k, y - k, lichpal::hot, freezeVis * 0.7f); c.blend (x - k, y - k, lichpal::hot, freezeVis * 0.5f); }
        }
    }
}

void LichEditor::drawTerrain (Canvas& c)
{
    if (terrainRows <= 0) return;
    const float pos = posShown[(size_t) selOsc];
    const float posRow = pos * (float) (terrainRows - 1);
    const float rowStep = terrainRows > 1 ? 30.0f / (float) (terrainRows - 1) : 0.0f;
    for (int r = terrainRows - 1; r >= 0; --r)
    {
        const float depth = (float) r / (float) std::max (1, terrainRows - 1);
        const int ox = 26 + (int) std::lround ((float) r * rowStep * 0.95f);
        const int base = 214 - (int) std::lround ((float) r * rowStep * 1.5f);
        const float near = std::max (0.0f, 1.0f - std::abs ((float) r - posRow) / 1.5f);
        const RGB body = mix (0x0b0b1c, 0x07070f, depth);
        for (int col = 0; col < terrainCols; ++col)
        {
            const float v = terrain[(size_t) r][(size_t) col];
            const int x = ox + col;
            const int yt = base - (int) std::lround (v * 8.0f);
            for (int y = yt + 1; y <= base + 1; ++y) c.set (x, y, body);
            const float hgt = (v + 1.0f) * 0.5f;
            RGB top = mix (lichpal::dim, lichpal::frost, 0.15f + 0.55f * hgt * (1.0f - 0.6f * depth));
            top = mix (top, lichpal::hot, near);
            c.set (x, yt, top);
            if (near > 0.5f) { c.add (x, yt - 1, lichpal::frost, 0.3f * near); c.add (x, yt + 1, lichpal::frost, 0.15f * near); }
        }
    }
    font::drawRight (c, 196, 216, (juce::String ("FRAME ") + juce::String (shownFrame + 1) + "/" + juce::String (terrainFrames)).toStdString(), pal::ash);
}

void LichEditor::drawParticles (Canvas& c)
{
    for (auto& p : parts)
    {
        if (p.life <= 0.0f) continue;
        const float a = p.life / p.maxLife;
        const int x = (int) std::lround (p.x), y = (int) std::lround (p.y);
        switch (p.kind)
        {
            case 1: c.blend (x, y, lichpal::hot, a); c.add (x, y - 1, lichpal::frost, a * 0.4f); break;
            case 2: c.blend (x, y, lichpal::frost, a * 0.7f); break;
            case 3: c.blend (x, y, lichpal::hot, std::min (1.0f, (1.0f - a) * 2.0f)); break;
            default: if (x < stageW) c.blend (x, y, mix (lichpal::dim, lichpal::frost, 0.5f), a * 0.6f); break;
        }
    }
}

void LichEditor::drawTitle (Canvas& c)
{
    int x = 6;
    for (int g = 0; g < 4; ++g)
    {
        for (int j = 0; j < 9; ++j)
            for (int i = 0; i < 7; ++i)
                if (titleGlyphs[g][j][i] == '#')
                {
                    const int px_ = x + i * 2, py = 6 + j * 2;
                    const float shine = 0.5f + 0.5f * std::sin (time * 1.5f - (float) (px_ + py) * 0.12f);
                    const RGB col = mix (lichpal::boneMid, lichpal::hot, shine * 0.35f + crown * 0.25f);
                    c.fillRect (px_, py, 2, 2, col);
                }
        x += 16;
    }
    font::drawText (c, 7, 27, "WAVETABLE", pal::ash);
}

void LichEditor::drawPanel (Canvas& c)
{
    c.fillRect (stageW, 0, W - stageW, H, pal::voidC);
    c.vline (stageW + 1, 0, 222, pal::iron);
    drawDisplay (c);
    // page-specific labels
    if (page == pageSpect)
    {
        font::drawText (c, 206, 110, "SOUL DRAIN", mix (pal::smoke, lichpal::frost, drainVis));
        c.hline (248, 396, 112, pal::iron);
    }
    else if (page == pageMod)
    {
        font::drawText (c, 336, 72, "AMP ENV", pal::smoke);
        font::drawText (c, 336, 104, "FILTER ENV", pal::smoke);
        font::drawText (c, 336, 136, "MOD ENV", pal::smoke);
        font::drawText (c, 336, 166, "LFO 1", pal::smoke);
        font::drawText (c, 336, 197, "LFO 2", pal::smoke);
    }
    else if (page == pageMatrix)
    {
        for (int s = 0; s < 4; ++s)
        {
            const int y = 64 + s * 38;
            font::drawText (c, 206, y + 10, juce::String (s + 1).toStdString(), pal::smoke);
            font::drawText (c, 284, y + 10, ">", pal::ash);
            c.hline (206, 396, y + 33, 0x111020);
        }
        font::drawText (c, 216, 66, "SOURCE", pal::ash);
        font::drawText (c, 294, 66, "DESTINATION", pal::ash);
    }
    else if (page == pageEdit)
    {
        font::drawText (c, 322, 209, "DRAW / HARMONICS", pal::ash);
    }
    else if (page == pageOsc)
    {
        const int o = selOsc;
        const bool fmUsed = juce::roundToInt (oscParam (o, "w1type")) == lich::warpFm || juce::roundToInt (oscParam (o, "w2type")) == lich::warpFm;
        if (fmUsed) font::drawText (c, 206, 168, juce::String ("FM FROM OSC ") .toStdString() + (o == 0 ? "B" : "A"), pal::smoke);
    }
    drawMeter (c);
}

void LichEditor::drawDisplay (Canvas& c)
{
    c.fillRect (dispX, dispY, dispW, dispH, 0x090a18);
    c.rect (dispX - 1, dispY - 1, dispW + 2, dispH + 2, pal::iron);
    const int cy = dispY + dispH / 2;
    if (page == pageEdit) return; // the table strip draws itself

    auto plotCycle = [&] (int o, int x0, int w, RGB col)
    {
        int ly = 0;
        for (int i = 0; i < w; ++i)
        {
            const float v = cycle[(size_t) o][(size_t) (i * 192 / w)];
            const int y = juce::jlimit (dispY + 1, dispY + dispH - 2, cy - (int) std::lround (v * (float) (dispH / 2 - 3)));
            if (i > 0) c.line (x0 + i - 1, ly, x0 + i, y, col);
            ly = y;
        }
    };
    if (page == pageOsc)
    {
        for (int x = dispX; x < dispX + dispW; x += 2) c.set (x, cy, 0x15173a);
        plotCycle (selOsc, dispX + 2, dispW - 4, lichpal::frost);
        auto t = proc.getTable (selOsc);
        font::drawText (c, dispX + 2, dispY + 2, (juce::String (selOsc == 0 ? "A " : "B ") + "FRAME " + juce::String (shownFrame + 1)).toStdString(), pal::smoke);
        if (t != nullptr) font::drawRight (c, dispX + dispW - 3, dispY + 2, juce::roundToInt (oscParam (selOsc, "interp")) == 1 ? "SPECTRAL" : "LINEAR", pal::smoke);
    }
    else if (page == pageSpect)
    {
        // harmonics 1..64: raw (dim) and through the spectral filter (bright), dB scale
        float mx = 1.0e-6f;
        for (int h = 1; h < 96; ++h) mx = std::max ({ mx, specRaw[(size_t) h], specFilt[(size_t) h] });
        for (int h = 1; h <= 64; ++h)
        {
            const int x = dispX + 2 + (h - 1) * 3;
            auto hgt = [&] (float m) { return (int) std::lround (juce::jlimit (0.0f, 1.0f, (gainToDb (m / mx) + 60.0f) / 60.0f) * (float) (dispH - 4)); };
            const int hr = hgt (specRaw[(size_t) h]), hf = hgt (specFilt[(size_t) h]);
            c.fillRect (x, dispY + dispH - 2 - hr, 2, hr, lichpal::dim);
            c.fillRect (x, dispY + dispH - 2 - hf, 2, hf, mix (lichpal::frost, lichpal::hot, drainVis * 0.5f));
        }
        font::drawText (c, dispX + 2, dispY + 2, juce::String (selOsc == 0 ? "A SPECTRUM" : "B SPECTRUM").toStdString(), pal::smoke);
        if (freezeVis > 0.5f) font::drawRight (c, dispX + dispW - 3, dispY + 2, "FROZEN", lichpal::hot);
    }
    else if (page == pageMix)
    {
        const int w = (dispW - 6) / 2;
        for (int o = 0; o < 2; ++o)
        {
            const bool on = oscParam (o, "on") > 0.5f;
            const float lv = on ? oscParam (o, "level") * 0.01f : 0.0f;
            plotCycle (o, dispX + 2 + o * (w + 2), w, mix (lichpal::dim, lichpal::frost, 0.25f + 0.75f * lv));
            font::drawText (c, dispX + 3 + o * (w + 2), dispY + 2, o == 0 ? "A" : "B", pal::smoke);
        }
    }
    else if (page == pageFilter)
    {
        auto response = [&] (int f, RGB col)
        {
            if (param (params::filterId (f, "on")) < 0.5f) return;
            const int type = juce::roundToInt (param (params::filterId (f, "type")));
            const float fc = param (params::filterId (f, "cutoff"));
            const float reso = param (params::filterId (f, "reso")) * 0.01f;
            int ly = 0;
            for (int i = 0; i < dispW - 4; ++i)
            {
                const float hz = 20.0f * std::pow (1000.0f, (float) i / (float) (dispW - 5));
                const std::complex<float> s (0.0f, hz / fc);
                const auto one = std::complex<float> (1.0f, 0.0f);
                const float k = reso * 4.1f, kk = 1.0f / (0.5f * std::pow (60.0f, reso));
                std::complex<float> Hs;
                switch (type)
                {
                    case 0: { auto a = (one + s) * (one + s); Hs = a / (a * a + k) * (1.0f + k * 0.5f); break; }
                    case 1: { auto a = (one + s) * (one + s); Hs = one / (a * a + k) * (1.0f + k * 0.5f); break; }
                    case 2: Hs = one / (s * s + kk * s + one); break;
                    case 3: Hs = s * std::sqrt (kk) / (s * s + kk * s + one); break;
                    case 4: Hs = s * s / (s * s + kk * s + one); break;
                    case 5: Hs = (s * s + one) / (s * s + kk * s + one); break;
                    default: Hs = one + 3.0f * kk * s / (s * s + kk * s + one); break;
                }
                const float db = juce::jlimit (-36.0f, 18.0f, 20.0f * std::log10 (std::max (std::abs (Hs), 1.0e-5f)));
                const int y = dispY + 3 + (int) std::lround ((18.0f - db) / 54.0f * (float) (dispH - 6));
                if (i > 0) c.line (dispX + 2 + i - 1, ly, dispX + 2 + i, y, col);
                ly = y;
            }
        };
        response (1, mix (lichpal::dim, lichpal::frost, 0.5f));
        response (0, lichpal::frost);
        font::drawText (c, dispX + 2, dispY + 2, "1 " + params::hzText (param (params::filterId (0, "cutoff"))).toStdString(), pal::smoke);
        if (param (params::filterId (1, "on")) > 0.5f)
            font::drawRight (c, dispX + dispW - 3, dispY + 2, "2 " + params::hzText (param (params::filterId (1, "cutoff"))).toStdString(), pal::smoke);
    }
    else
    {
        // envelopes + LFOs
        auto drawEnv = [&] (const char* a, const char* d, const char* s, const char* r, RGB col, int x0, int w)
        {
            const float at = param (a), dt = param (d), su = param (s) * 0.01f, rt = param (r);
            const float total = at + dt + 0.4f + rt;
            auto X = [&] (float t) { return x0 + (int) std::lround (std::sqrt (t / total) * (float) w); };
            auto Y = [&] (float v) { return dispY + dispH - 3 - (int) std::lround (v * (float) (dispH - 8)); };
            int lx = X (0.0f), ly = Y (0.0f);
            for (int i = 1; i <= 50; ++i)
            {
                const float t = total * (float) i / 50.0f;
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
        drawEnv (params::ampA, params::ampD, params::ampS, params::ampR, lichpal::frost, dispX + 2, 44);
        drawEnv (params::fenvA, params::fenvD, params::fenvS, params::fenvR, mix (lichpal::dim, lichpal::frost, 0.6f), dispX + 50, 44);
        drawEnv (params::menvA, params::menvD, params::menvS, params::menvR, mix (lichpal::dim, lichpal::hot, 0.6f), dispX + 98, 44);
        for (int l = 0; l < 2; ++l)
        {
            const int lx0 = dispX + 146 + l * 24, lw = 20;
            const int shp = juce::roundToInt (param (l == 0 ? params::lfo1Shape : params::lfo2Shape));
            int py = 0;
            for (int i = 0; i < lw; ++i)
            {
                const float ph = std::fmod ((float) i / (float) lw * 2.0f, 1.0f);
                const float v = sdsp::Lich::lfoShape (shp, ph, hash01 (i / 10, 1) * 2 - 1, hash01 (i / 10 + 1, 1) * 2 - 1);
                const int y = cy + 2 - (int) std::lround (v * 9.0f);
                if (i > 0) c.line (lx0 + i - 1, py, lx0 + i, y, mix (pal::smoke, lichpal::frost, 0.4f));
                py = y;
            }
            const float lv = proc.meters.lfo[(size_t) l].load();
            c.fillRect (lx0 + lw, cy + 1 - (int) std::lround (lv * 9.0f), 2, 2, lichpal::hot);
            font::drawText (c, lx0, dispY + 2, l == 0 ? "L1" : "L2", pal::smoke);
        }
        font::drawText (c, dispX + 2, dispY + 2, "AMP", pal::smoke);
        font::drawText (c, dispX + 50, dispY + 2, "FILT", pal::smoke);
        font::drawText (c, dispX + 98, dispY + 2, "MOD", pal::smoke);
    }
}

void LichEditor::drawMeter (Canvas& c)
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
            RGB col = pos > 0.92f ? pal::ember : mix (lichpal::dim, lichpal::frost, pos);
            if (pos > mt.shown + 0.001f) col = 0x10101c;
            if (s == peakSeg && mt.peak > 0.02f) col = pal::bone;
            c.fillRect (meterX + s * 3, y, 2, 3, col);
        }
    }
    font::drawText (c, 312, meterY + 1, "OUT", pal::ash);
}

void LichEditor::paintOverlay (Canvas& c)
{
    std::string txt;
    RGB col = pal::bone;
    if (auto* w = getActiveWidget())
        txt = w->getReadout().toUpperCase().toStdString();
    if (dropHover != 0)
    {
        txt = dropHover == 1 ? "DROP ON THE BOOK: PHYLACTERY RESYNTHESIS" : "DROP: IMPORT WAVETABLE (OR RESYNTH)";
        col = lichpal::hot;
    }
    if (txt.empty() && proc.isBusy())
    {
        txt = proc.getStatus().toStdString();
        col = mix (pal::smoke, lichpal::frost, 0.5f + 0.5f * std::sin (time * 6.0f));
    }
    if (txt.empty() && statusTime > 0.0f)
    {
        txt = status.toStdString();
        col = mix (pal::smoke, lichpal::frost, std::min (1.0f, statusTime));
    }
    if (txt.empty())
    {
        txt = param (params::bypass) > 0.5f ? "BYPASSED" : "DRAG THE PAGES: X POSITION  Y WARP  - DROP A SAMPLE ON THE BOOK";
        col = pal::smoke;
    }
    if (font::textWidth (txt) > W - 52) txt = txt.substr (0, (size_t) ((W - 52) / 4 - 2)) + "..";
    font::drawRight (c, W - 4, readoutY, txt, col);

    font::drawText (c, 4, readoutY, "BY N-", pal::smoke);
    font::drawText (c, 4 + 5 * 4, readoutY, "F", pal::blood);
    font::drawText (c, 4 + 6 * 4, readoutY, ".PRO", pal::smoke);
}
