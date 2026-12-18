#include "PluginEditor.h"

using namespace sui;

namespace
{
// ---- layout (logical px, 1280 x 118 = 19" x 1U)
constexpr float knobY = 60, knobR = 14;
constexpr float brandX = 104;
constexpr float vfdX = 232, vfdY = 44, btnY = 80, prevX = 194, nextX = 270, btnU = 5.0f;
constexpr float driveX = 338;
constexpr float circX = 418, kneeX = 496;
constexpr float splitX = 568, freqX = 622, lowX = 686;
constexpr float ceilX = 760, outX = 824, autoX = 868, mixX = 912, deltaPosX = 962;
constexpr float deltaLampY = 36, deltaBtnY = 68, deltaU = 6.0f;
constexpr float togU = 7.0f;
constexpr float mtrX = 1058, mtrY = 60;
constexpr float ledX = 1136;
constexpr float pwrX = 1192, pwrY = 74, pilotY = 32;
constexpr float headY = 11, nameY = 104;

struct Section { const char* name; float x0, x1; };
constexpr Section sections[] = { { "INPUT", 304, 372 }, { "CLIP", 382, 534 }, { "808", 546, 718 },
                                 { "OUTPUT", 728, 988 }, { "METER", 996, 1152 } };

constexpr float ledThresh[8] = { 0.05f, 0.5f, 1.0f, 2.0f, 3.0f, 4.5f, 6.0f, 9.0f };   // dB cut, bottom to top
const char* ledText[8] = { "CLIP", "0.5", "1", "2", "3", "4.5", "6", "9" };
float ledY (int i) { return 94.0f - 9.6f * (float) i; }
uint32_t ledTint (int i) { return i < 4 ? 0x1fd040u : (i < 6 ? 0xffa010u : 0xff2a18u); }

const juce::Colour inkBlack (0xff141312), inkRed (0xff7e1610);
const V3 paintColour = hexLin (0xb07a34);   // burnt ochre powder coat

std::vector<float> spread (int n, float a0, float a1)
{
    std::vector<float> v;
    for (int i = 0; i < n; ++i) v.push_back (a0 + (a1 - a0) * (float) i / (float) (n - 1));
    return v;
}
const std::vector<float> circuitAngles = { -60.0f, -20.0f, 20.0f, 60.0f };

struct Lbl { juce::Font font; float weight; };
Lbl label (float h, bool bold = false, float kern = 0.06f) { return { studioFont (h, kern), bold ? h * 0.085f : h * 0.03f }; }

void text (juce::Graphics& g, const juce::String& s, float cx, float cy, const Lbl& l, juce::Colour c)
{
    inkTextAt (g, s, cx, cy, l.font, c, l.weight);
}

juce::Point<float> polar (float cx, float cy, float deg, float r)
{
    const float a = juce::degreesToRadians (deg);
    return { cx + std::sin (a) * r, cy - std::cos (a) * r };
}

void dot (juce::Graphics& g, juce::Point<float> p, float r, juce::Colour c)
{
    g.setColour (c);
    g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (p));
}

/** Tick dots around a continuous pot (n ticks over -135..135) and labels at the given normalised positions. */
void potScale (juce::Graphics& g, float cx, int ticks, std::initializer_list<std::pair<float, const char*>> labels)
{
    for (int i = 0; i < ticks; ++i)
        dot (g, polar (cx, knobY, -135.0f + 270.0f * (float) i / (float) (ticks - 1), 21.5f), i == 0 || i == ticks - 1 ? 1.25f : 0.9f, inkBlack);
    for (auto& [norm, s] : labels)
    {
        const float a = -135.0f + 270.0f * norm;
        const auto p = polar (cx, knobY, a, std::abs (a) > 100.0f ? 30.0f : 29.0f);
        text (g, s, p.x, p.y, label (6.6f, true, 0.02f), inkBlack);
    }
}

float cutDefl (float db) { return std::log10 (1.0f + std::max (0.0f, db)) / std::log10 (13.0f); }
float outDefl (float dbfs) { return (dbfs + 24.0f) / 24.0f; }
} // namespace

//==============================================================================
KerfEditor::KerfEditor (KerfProcessor& p)
    : StudioEditor (p, W, H, (float) (double) p.apvts.state.getProperty ("uiZoom", 1.0)),
      proc (p),
      kDrive   (*p.apvts.getParameter (params::drive), driveX, knobY, knobR, {}, -135.0f, 135.0f),
      kCircuit (*p.apvts.getParameter (params::circuit), circX, knobY, knobR, circuitAngles),
      kKnee    (*p.apvts.getParameter (params::knee), kneeX, knobY, knobR, {}, -135.0f, 135.0f),
      kFreq    (*p.apvts.getParameter (params::splitFreq), freqX, knobY, knobR, {}, -135.0f, 135.0f),
      kLow     (*p.apvts.getParameter (params::lowDrive), lowX, knobY, knobR, {}, -135.0f, 135.0f),
      kCeiling (*p.apvts.getParameter (params::ceiling), ceilX, knobY, knobR, {}, -135.0f, 135.0f),
      kOutput  (*p.apvts.getParameter (params::output), outX, knobY, knobR, {}, -135.0f, 135.0f),
      kMix     (*p.apvts.getParameter (params::mix), mixX, knobY, knobR, {}, -135.0f, 135.0f),
      tSplit (*p.apvts.getParameter (params::split), splitX, knobY, togU, true),
      tAuto  (*p.apvts.getParameter (params::autoGain), autoX, knobY, togU, true),
      tPower (*p.apvts.getParameter (params::bypass), pwrX, pwrY, togU, false),
      bDelta (deltaPosX, deltaBtnY, deltaU), bPrev (prevX, btnY, btnU), bNext (nextX, btnY, btnU),
      vfd ({ vfdX - 60, vfdY - 8, 120, 16 }, 1.15f),
      meterClick ({ mtrX - 58, mtrY - 35, 116, 62 })
{
    auto& ap = p.apvts;
    auto val = [&ap] (const char* id) { return ap.getRawParameterValue (id)->load(); };
    kDrive.format = [val] { return "INPUT DRIVE  " + params::signedDb (val (params::drive)) + " dB"; };
    kCircuit.format = [val]
    {
        const char* t[] = { "DIODE  symmetric, clean below the knee", "TAPE  soft, slightly asymmetric",
                            "TUBE  asymmetric, even harmonics", "HARD  digital clamp" };
        return juce::String ("CIRCUIT  ") + t[juce::jlimit (0, 3, juce::roundToInt (val (params::circuit)))];
    };
    kKnee.format = [val] { return "KNEE  " + juce::String (juce::roundToInt (val (params::knee))) + " %  (0 hard, 100 soft)"; };
    kFreq.format = [val] { return "808 SPLIT FREQ  " + juce::String (juce::roundToInt (val (params::splitFreq))) + " Hz"; };
    kLow.format = [val] { return "LOW DRIVE  " + params::signedDb (val (params::lowDrive)) + " dB  (808 band, relative)"; };
    kCeiling.format = [val] { return "CEILING  " + juce::String (val (params::ceiling), 1) + " dBFS"; };
    kOutput.format = [val] { return "OUTPUT  " + params::signedDb (val (params::output)) + " dB"; };
    kMix.format = [val] { return "MIX  " + juce::String (juce::roundToInt (val (params::mix))) + " % clipped"; };
    tSplit.format = [val] { return val (params::split) > 0.5f ? juce::String ("808 SPLIT  ON") : juce::String ("808 SPLIT  OFF"); };
    tAuto.format = [val] { return val (params::autoGain) > 0.5f ? juce::String ("AUTO GAIN  ON  (output follows -drive)") : juce::String ("AUTO GAIN  OFF"); };
    tPower.format = [val] { return val (params::bypass) > 0.5f ? juce::String ("POWER  OFF  (bypass)") : juce::String ("POWER  ON"); };
    bDelta.format = [val] { return val (params::delta) > 0.5f ? juce::String ("DELTA  ON  (you hear what is cut)") : juce::String ("DELTA  OFF"); };
    bDelta.onClick = [this] { toggleParam (params::delta); };
    meterClick.format = [val] { return val (params::meter) > 0.5f ? juce::String ("METER  OUTPUT LEVEL  (click: dB CUT)") : juce::String ("METER  dB CUT  (click: OUTPUT)"); };
    meterClick.onClick = [this] { toggleParam (params::meter); };

    for (auto* k : { &kDrive, &kCircuit, &kKnee, &kFreq, &kLow, &kCeiling, &kOutput, &kMix }) { k->tipLen = 1.3f; k->finHeight = 1.0f; }

    vfd.text = [this] { return programText; };
    vfd.onClick = [this] { showPresetMenu(); };
    vfd.format = [] { return juce::String ("PROGRAM  click for the list, A/B, save, folder"); };
    vfd.lit = juce::Colour (0xffffb45a);   // amber VFD (the VMC-1's is blue-green)
    bPrev.onClick = [this] { proc.stepPreset (-1); };
    bNext.onClick = [this] { proc.stepPreset (1); };
    bPrev.format = [] { return juce::String ("PREVIOUS PROGRAM"); };
    bNext.format = [] { return juce::String ("NEXT PROGRAM"); };

    for (Control* c : std::initializer_list<Control*> { &kDrive, &kCircuit, &kKnee, &kFreq, &kLow, &kCeiling, &kOutput, &kMix,
                                                        &tSplit, &tAuto, &tPower, &bDelta, &vfd, &bPrev, &bNext, &meterClick })
        addControl (*c);

    // meter geometry
    bezel.hw = 66; bezel.hh = 42; bezel.winHw = 58; bezel.winHh = 31; bezel.winOffY = -4;
    bezel.height = 5.0f; bezel.faceZ = -7.0f; bezel.hoodScale = 0.42f;
    vu.win = { mtrX - bezel.winHw, mtrY + bezel.winOffY - bezel.winHh, bezel.winHw * 2, bezel.winHh * 2 };
    vu.pivot = { mtrX, vu.win.getBottom() + 9.0f };
    vu.radius = 53.0f;
    vu.halfAngle = 0.78f;

    onZoomChanged = [this] (float z) { proc.apvts.state.setProperty ("uiZoom", z, nullptr); };

    const bool on = proc.apvts.getRawParameterValue (params::bypass)->load() < 0.5f;
    pilot = backlight = on ? 1.0f : 0.0f;
    deltaLamp = on && proc.apvts.getRawParameterValue (params::delta)->load() > 0.5f ? 1.0f : 0.0f;

    splash.onSkip = [this] { proc.splashSound.stop(); };
    setSplash (&splash);
    if (proc.splashPending)
    {
        proc.splashPending = false;
        splash.start();
        proc.splashSound.trigger();
    }
}

KerfEditor::~KerfEditor() { proc.splashSound.stop(); }

void KerfEditor::toggleParam (const char* id)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f);
        prm->endChangeGesture();
    }
}

//==============================================================================
void KerfEditor::paintSilkscreen (juce::Graphics& g)
{
    // --- brand block
    text (g, "KERF", brandX, 33, label (25.0f, true, 0.14f), inkBlack);
    g.setColour (inkRed);
    g.fillRect (juce::Rectangle<float> (brandX - 37, 48, 74, 1.6f));
    text (g, "K-808  SOFT CLIPPER", brandX, 58, label (7.2f, true, 0.16f), inkBlack);
    text (g, "n-f.pro", brandX, 86, label (12.5f, true, 0.0f), inkBlack);
    text (g, "STUDIO SERIES", brandX, 99, label (6.2f, false, 0.34f), inkBlack);

    // --- program section
    text (g, "PROGRAM", vfdX, btnY, label (7.0f, true, 0.25f), inkBlack);
    for (auto [bx, dir] : { std::pair { prevX, -1.0f }, { nextX, 1.0f } })
    {
        juce::Path tri;
        const float ax = bx + 12.0f * dir;
        tri.addTriangle (ax + 2.5f * dir, btnY, ax - 2.0f * dir, btnY - 3.0f, ax - 2.0f * dir, btnY + 3.0f);
        g.setColour (inkBlack);
        g.fillPath (tri);
    }

    // --- section headers: name with a rule either side
    for (auto& s : sections)
    {
        const auto l = label (7.4f, true, 0.3f);
        const float tw = juce::GlyphArrangement::getStringWidth (l.font, s.name) + 8.0f;
        const float cx = 0.5f * (s.x0 + s.x1);
        text (g, s.name, cx, headY, l, inkBlack);
        g.setColour (inkBlack);
        g.fillRect (juce::Rectangle<float> (s.x0, headY - 0.5f, cx - tw * 0.5f - s.x0, 1.0f));
        g.fillRect (juce::Rectangle<float> (cx + tw * 0.5f, headY - 0.5f, s.x1 - cx - tw * 0.5f, 1.0f));
        g.fillRect (juce::Rectangle<float> (s.x0, headY - 0.5f, 1.0f, 4.0f));
        g.fillRect (juce::Rectangle<float> (s.x1 - 1.0f, headY - 0.5f, 1.0f, 4.0f));
    }

    const auto name = label (7.0f, true, 0.2f);
    // --- INPUT
    potScale (g, driveX, 7, { { 0.0f, "-12" }, { 1.0f / 3.0f, "0" }, { 1.0f, "+24" } });
    text (g, "DRIVE", driveX, nameY, name, inkBlack);

    // --- CLIP
    const char* cNames[] = { "DIODE", "TAPE", "TUBE", "HARD" };
    for (int i = 0; i < 4; ++i)
    {
        const auto c = i == 3 ? inkRed : inkBlack;
        dot (g, polar (circX, knobY, circuitAngles[(size_t) i], 21.5f), 1.3f, c);
        const auto pt = polar (circX, knobY, circuitAngles[(size_t) i], i == 0 || i == 3 ? 33.0f : 29.5f);
        text (g, cNames[i], pt.x, pt.y, label (6.4f, true, 0.04f), c);
    }
    text (g, "CIRCUIT", circX, nameY, name, inkBlack);
    potScale (g, kneeX, 6, { { 0.0f, "HARD" }, { 1.0f, "SOFT" } });
    text (g, "KNEE", kneeX, nameY, name, inkBlack);

    // --- 808
    const auto small = label (6.6f, true, 0.06f);
    text (g, "ON", splitX, knobY - 27, small, inkBlack);
    text (g, "OFF", splitX, knobY + 28, small, inkBlack);
    text (g, "SPLIT", splitX, nameY, name, inkBlack);
    potScale (g, freqX, 6, { { 0.0f, "40" }, { 1.0f, "200" } });
    text (g, "FREQ  Hz", freqX, nameY, name, inkBlack);
    potScale (g, lowX, 7, { { 0.0f, "-12" }, { 0.5f, "0" }, { 1.0f, "+12" } });
    text (g, "LOW DRIVE", lowX, nameY, name, inkBlack);

    // --- OUTPUT
    potScale (g, ceilX, 7, { { 0.0f, "-12" }, { 1.0f, "0" } });
    text (g, "CEILING", ceilX, nameY, name, inkBlack);
    potScale (g, outX, 7, { { 0.0f, "-12" }, { 0.5f, "0" }, { 1.0f, "+12" } });
    text (g, "OUTPUT", outX, nameY, name, inkBlack);
    text (g, "ON", autoX, knobY - 27, small, inkBlack);
    text (g, "OFF", autoX, knobY + 28, small, inkBlack);
    text (g, "AUTO", autoX, nameY, name, inkBlack);
    potScale (g, mixX, 6, { { 0.0f, "DRY" }, { 1.0f, "WET" } });
    text (g, "MIX", mixX, nameY, name, inkBlack);
    text (g, "DELTA", deltaPosX, nameY, name, inkRed);

    // --- LED chain legend
    for (int i = 0; i < 8; ++i)
        text (g, ledText[i], ledX + (i == 0 ? 15.0f : 12.0f), ledY (i), label (i == 0 ? 5.2f : 5.8f, true, 0.02f), i == 0 ? inkRed : inkBlack);

    // --- power
    text (g, "ON", pwrX, pwrY - 27, small, inkBlack);
    text (g, "POWER", pwrX, nameY, name, inkBlack);
}

void KerfEditor::renderStatic (juce::Image& bg, float rs)
{
    const auto cam = camera();

    juce::Image mask (juce::Image::ARGB, bg.getWidth(), bg.getHeight(), true, juce::SoftwareImageType());
    {
        juce::Graphics g (mask);
        g.addTransform (juce::AffineTransform::scale (rs));
        paintSilkscreen (g);
    }

    PanelSpec spec;
    spec.W = W; spec.H = H;
    spec.paint = paintColour;
    spec.paintRough = 0.48f;
    spec.camera = cam;
    spec.seed = 808;
    spec.rackSlots = { { 9, 12, 23, 10 }, { 9, 96, 23, 10 }, { 1248, 12, 23, 10 }, { 1248, 96, 23, 10 } };
    const auto panel = renderPanel (spec, rs, mask);

    juce::Graphics g (bg);
    g.drawImageAt (panel, 0, 0);
    auto put = [&] (const Sprite& s) { g.drawImageAt (s.img, juce::roundToInt (s.x * rs), juce::roundToInt (s.y * rs)); };

    // rack screws in the ear slots
    for (auto [x, y] : { std::pair { 16.5f, 17.0f }, { 16.5f, 101.0f }, { 1263.5f, 17.0f }, { 1263.5f, 101.0f } })
    {
        RackScrew rsw; rsw.r = 5.6f;
        put (renderPart (rsw, x, y, rsw.r * 1.5f, rs, cam));
    }
    // two panel screws holding the front to the chassis
    int seed = 0;
    for (auto [x, y] : { std::pair { 47.0f, 59.0f }, { 1231.0f, 59.0f } })
    {
        PanScrew s; s.r = 4.6f;
        s.crossAngle = 0.3f + hash01 (seed++, 5, 808u) * 1.2f;
        put (renderPart (s, x, y, s.r + 1.0f, rs, cam));
    }

    // meter bezel
    {
        SpriteSpec sp;
        sp.objX = mtrX; sp.objY = mtrY;
        sp.left = bezel.hw + 3; sp.top = bezel.hh + 3; sp.right = bezel.hw + 6; sp.bottom = bezel.hh + 7;
        sp.maxZ = bezel.maxZ(); sp.scale = rs; sp.camera = cam;
        bezelSprite = renderSdf (sp, [&] (V3 q) { return bezel.dist (q); },
                                 [&] (V3 q, V3 n, V3 v, float sh, float ao) { return bezel.shade (q, n, v, sh, ao); },
                                 [&] (float x, float y) { return bezel.hole (x, y); });
        put (bezelSprite);
    }

    // cold lamps: pilot, delta, LED chain
    {
        JewelLamp l; l.u = 5.5f; l.glow = 0.0f;
        put (renderPart (l, pwrX, pilotY, l.u * 1.5f, rs, cam));
        JewelLamp d; d.u = 4.6f; d.glow = 0.0f; d.tint = hexLin (0xffa020);
        put (renderPart (d, deltaPosX, deltaLampY, d.u * 1.5f, rs, cam));
        for (int i = 0; i < 8; ++i)
        {
            JewelLamp e; e.u = 3.4f; e.glow = 0.0f; e.tint = hexLin (ledTint (i));
            put (renderPart (e, ledX, ledY (i), e.u * 1.5f, rs, cam));
        }
    }

    // program display window
    {
        WindowBezel wb; wb.hw = 66; wb.hh = 13; wb.frame = 4;
        SpriteSpec sp;
        sp.objX = vfdX; sp.objY = vfdY;
        sp.left = wb.hw + 2; sp.top = wb.hh + 2; sp.right = wb.hw + 5; sp.bottom = wb.hh + 6;
        sp.maxZ = wb.maxZ(); sp.scale = rs; sp.camera = cam;
        put (renderSdf (sp, [&] (V3 q) { return wb.dist (q); },
                        [&] (V3 q, V3 n, V3 v, float sh, float ao) { return wb.shade (q, n, v, sh, ao); },
                        [&] (float x, float y) { return wb.hole (x, y); }));
    }
}

//==============================================================================
/** The meter face: outer arc = dB cut (log spaced, red from 6 dB), inner arc = output level in dBFS. */
void KerfEditor::printScale (juce::Image& face, float rs) const
{
    juce::Graphics gr (face);
    gr.addTransform (juce::AffineTransform::translation (-vu.win.getX(), -vu.win.getY()).scaled (rs));
    const juce::Colour ink (0xff1b1a19), red (0xffb3261e);
    auto print = [&] (const juce::String& s, juce::Point<float> c, float h, bool bold, juce::Colour col)
    {
        inkText (gr, s, juce::Rectangle<float> (40, h + 4).withCentre (c), studioFont (h, 0.02f), col, bold ? h * 0.07f : h * 0.035f);
    };
    const float r = vu.radius;
    auto arc = [&] (float rad, float d0, float d1, float w, juce::Colour c)
    {
        juce::Path pth;
        pth.addCentredArc (vu.pivot.x, vu.pivot.y, rad, rad, 0.0f, vu.angleFor (d0), vu.angleFor (d1), true);
        gr.setColour (c);
        gr.strokePath (pth, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    };
    arc (r, 0.0f, cutDefl (6.0f), 0.9f, ink);
    arc (r, cutDefl (6.0f), 1.0f, 0.9f, red);
    arc (r + 1.8f, cutDefl (6.0f), 1.0f, 3.0f, red);
    for (float c : { 0.0f, 0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f, 10.0f, 12.0f })
    {
        const bool major = c == 0.0f || c == 1.0f || c == 2.0f || c == 3.0f || c == 6.0f || c == 12.0f;
        const float a = vu.angleFor (cutDefl (c));
        gr.setColour (c >= 6.0f ? red : ink);
        gr.drawLine ({ vu.at (a, r), vu.at (a, r + (major ? 5.5f : 3.0f)) }, major ? 1.0f : 0.7f);
        if (major) print (juce::String ((int) c), vu.at (a, r + 10.5f), 7.0f, false, c >= 6.0f ? red : ink);
    }
    // inner arc: output level
    const float ri = r - 11.0f;
    arc (ri, 0.0f, 1.0f, 0.7f, ink);
    for (float d : { -24.0f, -18.0f, -12.0f, -9.0f, -6.0f, -3.0f, 0.0f })
    {
        const float a = vu.angleFor (outDefl (d));
        gr.setColour (ink);
        gr.drawLine ({ vu.at (a, ri), vu.at (a, ri - 3.5f) }, 0.8f);
        if (d == -24.0f || d == -12.0f || d == -6.0f || d == 0.0f)
            print (juce::String ((int) d), vu.at (a, ri - 8.5f), 5.6f, false, ink);
    }
    // legends in the lower corners, beside the movement hood
    print ("dB CUT", { vu.win.getX() + 17.0f, vu.win.getBottom() - 8.0f }, 6.6f, true, ink);
    print ("OUT dBFS", { vu.win.getRight() - 17.0f, vu.win.getBottom() - 8.0f }, 4.9f, false, ink);
}

void KerfEditor::renderScaleChanged (float rs)
{
    faceUnlit = renderVuFace (vu, rs, false);
    faceLit = renderVuFace (vu, rs, true);
    printScale (faceUnlit, rs);
    printScale (faceLit, rs);
    glass = renderVuGlass (vu, rs);
    const auto cam = camera();
    JewelLamp l; l.u = 5.5f; l.glow = 1.0f;
    pilotOn = renderPart (l, pwrX, pilotY, l.u * 1.5f, rs, cam);
    JewelLamp d; d.u = 4.6f; d.glow = 1.0f; d.tint = hexLin (0xffa020);
    deltaOn = renderPart (d, deltaPosX, deltaLampY, d.u * 1.5f, rs, cam);
    for (int i = 0; i < 8; ++i)
    {
        JewelLamp e; e.u = 3.4f; e.glow = 1.0f; e.tint = hexLin (ledTint (i));
        ledOn[(size_t) i] = renderPart (e, ledX, ledY (i), e.u * 1.5f, rs, cam);
    }
    shownPilot = shownBacklight = shownDelta = -1.0f;
    shownLed.fill (-1.0f);
}

//==============================================================================
void KerfEditor::showPresetMenu()
{
    juce::PopupMenu menu, userMenu;
    for (int i = 0; i < presets::count; ++i)
        menu.addItem (i + 1, juce::String (i + 1).paddedLeft ('0', 2) + "  " + presets::factory[i].name, true,
                      i == proc.getCurrentProgram() && proc.getPresetDisplayName() == presets::factory[i].name);
    const auto users = KerfProcessor::getUserPresets();
    for (int i = 0; i < users.size(); ++i)
        userMenu.addItem (1000 + i, users[i].getFileNameWithoutExtension(), true, users[i].getFileNameWithoutExtension() == proc.getPresetDisplayName());
    menu.addSeparator();
    menu.addSubMenu ("User", userMenu, users.size() > 0);
    menu.addItem (903, proc.getActiveSlot() == 0 ? "Compare: switch to B" : "Compare: switch to A");
    menu.addItem (902, proc.getActiveSlot() == 0 ? "Copy A to B" : "Copy B to A");
    menu.addItem (900, "Save preset...");
    menu.addItem (901, "Open preset folder");

    const auto area = juce::Rectangle<float> (vfdX - 66, vfdY - 13, 132, 26).transformedBy (juce::AffineTransform::scale (getZoom()));
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (area.getSmallestIntegerContainer())),
                        [safe = juce::Component::SafePointer<KerfEditor> (this), users] (int r)
                        {
                            if (safe == nullptr || r <= 0) return;
                            if (r <= presets::count) safe->proc.loadFactoryProgram (r - 1);
                            else if (r == 903) { safe->proc.switchAB(); safe->programClock = 1.0f; }
                            else if (r == 902) safe->proc.copyActiveToOther();
                            else if (r >= 1000) safe->proc.loadUserPreset (users[r - 1000]);
                            else if (r == 900) safe->savePresetDialog();
                            else if (r == 901)
                            {
                                const auto dir = KerfProcessor::userPresetFolder();
                                dir.createDirectory();
                                dir.revealToUser();
                            }
                        });
}

void KerfEditor::savePresetDialog()
{
    const auto dir = KerfProcessor::userPresetFolder();
    dir.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save KERF K-808 preset", dir.getChildFile (proc.getPresetDisplayName() + ".kerf"), "*.kerf");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<KerfEditor> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f != juce::File()) safe->proc.saveUserPreset (f);
                          });
}

//==============================================================================
juce::Rectangle<float> KerfEditor::needleBounds (float defl) const
{
    const float ang = vu.angleFor (defl);
    const auto tip = vu.at (ang, vu.radius + 16.0f), back = vu.at (ang, -20.0f);
    return juce::Rectangle<float> (tip, back).expanded (5.0f).withTrimmedRight (-4.0f).withTrimmedBottom (-4.0f)
               .getIntersection (vu.win);
}

void KerfEditor::settleForTest (float seconds)
{
    for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f) advanceForTest (1.0f / 60.0f);
}

void KerfEditor::tick (float dt)
{
    if ((programClock += dt) >= 0.1f)
    {
        programClock = 0.0f;
        const bool user = proc.getPresetDisplayName() != proc.getProgramName (proc.getCurrentProgram());
        auto t = juce::String (proc.getActiveSlot() == 0 ? "A " : "B ")
                 + (user ? juce::String ("U  ") : juce::String (proc.getCurrentProgram() + 1).paddedLeft ('0', 2) + "  ")
                 + proc.getPresetDisplayName().toUpperCase();
        programText = proc.isPresetModified() ? t + " *" : t;
    }

    auto& m = proc.meters;
    const int blocks = m.blocks.exchange (0, std::memory_order_relaxed);
    float cutNow = 0.0f;
    if (blocks > 0)
    {
        cutNow = m.cutDb.exchange (0.0f);
        const float ms = m.outMs.exchange (0.0f) / (float) blocks;
        outDb = 10.0f * std::log10 (ms + 1.0e-12f);
        idle = 0.0f;
    }
    else if ((idle += dt) > 0.25f)
        outDb = -100.0f;
    if (! std::isfinite (cutNow)) cutNow = 0.0f;
    if (! std::isfinite (outDb)) outDb = -100.0f;

    const bool on = proc.apvts.getRawParameterValue (params::bypass)->load() < 0.5f;
    const bool deltaOnP = proc.apvts.getRawParameterValue (params::delta)->load() > 0.5f;
    pilot += ((on ? 1.0f : 0.0f) - pilot) * (1.0f - std::exp (-dt / (on ? 0.12f : 0.07f)));
    backlight += ((on ? 1.0f : 0.0f) - backlight) * (1.0f - std::exp (-dt / (on ? 0.35f : 0.2f)));
    deltaLamp += ((on && deltaOnP ? 1.0f : 0.0f) - deltaLamp) * (1.0f - std::exp (-dt / 0.1f));
    vfd.brightness = 0.12f + 0.88f * backlight;

    // needle: held peak cut (300 ms release; the needle adds its own inertia) or the output level
    cutHeld = std::max (cutNow, cutHeld * std::exp (-dt / 0.3f));
    const bool outMode = proc.apvts.getRawParameterValue (params::meter)->load() > 0.5f;
    float target = 0.0f;
    if (on) target = outMode ? std::clamp (outDefl (outDb), 0.0f, 1.1f) : std::min (1.1f, cutDefl (cutHeld));
    needle.omega = 22.0f;
    needle.zeta = 0.75f;
    needle.step (target, dt);
    if (std::abs (needle.pos - shownDefl) > 2.0e-4f)
    {
        repaintLogical (needleBounds (shownDefl).getUnion (needleBounds (needle.pos)));
        shownDefl = needle.pos;
    }

    // LED chain: instant on, 120 ms hold, fast decay - every clip flashes the bottom LED
    for (int i = 0; i < 8; ++i)
    {
        auto& l = led[(size_t) i];
        if (on && cutNow >= ledThresh[i]) { l = 1.0f; ledHold[(size_t) i] = 0.12f; }
        else if ((ledHold[(size_t) i] -= dt) <= 0.0f) l *= std::exp (-dt / 0.06f);
        if (l < 0.004f) l = 0.0f;
        if (std::abs (l - shownLed[(size_t) i]) > 0.02f || (l == 0.0f && shownLed[(size_t) i] != 0.0f))
        {
            shownLed[(size_t) i] = l;
            repaintLogical (juce::Rectangle<float> (ledX - 9, ledY (i) - 9, 18, 18));
        }
    }

    if (std::abs (backlight - shownBacklight) > 0.003f) { shownBacklight = backlight; repaintLogical (vu.win); }
    if (std::abs (pilot - shownPilot) > 0.003f) { shownPilot = pilot; repaintLogical (juce::Rectangle<float> (pwrX - 22, pilotY - 22, 44, 44)); }
    if (std::abs (deltaLamp - shownDelta) > 0.003f) { shownDelta = deltaLamp; repaintLogical (juce::Rectangle<float> (deltaPosX - 20, deltaLampY - 20, 40, 40)); }
}

void KerfEditor::paintLive (juce::Graphics& g, float zoom)
{
    auto lamp = [&] (const Sprite& s, float level, float x, float y, juce::Colour c, float haloR)
    {
        if (level <= 0.002f) return;
        g.setOpacity (std::min (1.0f, level));
        drawSprite (g, s, zoom, 1.0f);
        g.setOpacity (1.0f);
        const juce::Point<float> p (x * zoom, y * zoom);
        juce::ColourGradient halo (c.withAlpha (0.22f * level), p, c.withAlpha (0.0f), p.translated (haloR * zoom, 0), true);
        g.setGradientFill (halo);
        g.fillEllipse (juce::Rectangle<float> (2.0f * haloR * zoom, 2.0f * haloR * zoom).withCentre (p));
    };
    lamp (pilotOn, shownPilot, pwrX, pilotY, juce::Colour (0xffff3a20), 18.0f);
    lamp (deltaOn, shownDelta, deltaPosX, deltaLampY, juce::Colour (0xffffa030), 16.0f);
    for (int i = 0; i < 8; ++i)
        lamp (ledOn[(size_t) i], shownLed[(size_t) i], ledX, ledY (i), juce::Colour (0xff000000u | ledTint (i)), 8.0f);

    // meter
    const float rs = renderScale();
    juce::Path win;
    win.addRoundedRectangle (vu.win, 4.0f);
    g.saveState();
    g.reduceClipRegion (win, juce::AffineTransform::scale (zoom));
    const auto faceT = juce::AffineTransform::scale (zoom / rs).translated (vu.win.getX() * zoom, vu.win.getY() * zoom);
    g.drawImageTransformed (faceUnlit, faceT);
    if (shownBacklight > 0.002f)
    {
        g.setOpacity (std::min (1.0f, shownBacklight));
        g.drawImageTransformed (faceLit, faceT);
        g.setOpacity (1.0f);
    }
    {
        juce::Graphics::ScopedSaveState s (g);
        g.addTransform (juce::AffineTransform::scale (zoom));
        drawNeedle (g, vu, shownDefl);
    }
    drawSprite (g, bezelSprite, zoom, 1.0f);
    g.drawImageTransformed (glass, faceT);
    g.restoreState();
}
