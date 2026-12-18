#include "PluginEditor.h"

using namespace sui;

namespace
{
// ---- layout (logical px, 1280 x 354 = 19" x 3U)
constexpr float brandX = 172;
constexpr float vfdX = 172, vfdY = 158, btnY = 192, prevX = 106, nextX = 238, btnU = 6.0f;
constexpr float throwX = 92, throwY = 282, throwU = 10.5f, throwLampY = 238;
constexpr float tModeX = 160, sandX = 236, sandY = 282, sandU = 6.0f, sandLampY = 248;
constexpr float winCX = 566, winCY = 177, winHw = 244, winHh = 150, winFrame = 7;
constexpr float knobR = 15, togU = 7.0f;
constexpr float rowA = 72, rowB = 178, rowC = 284;
constexpr float c1 = 852, c2 = 914, c3 = 976, c4 = 1038, c5 = 1100, c6 = 1162, c7 = 1214;
constexpr float pilotX = 1150, pwrX = 1206;

struct Section { const char* name; float x0, x1, y; };
constexpr Section sections[] = { { "SEND", 826, 1240, rowA - 50 },
                                 { "PLATE", 826, 1000, rowB - 50 }, { "UNMASK", 1010, 1122, rowB - 50 }, { "STEREO", 1132, 1240, rowB - 50 },
                                 { "TONE", 826, 944, rowC - 50 }, { "RETURN", 954, 1094, rowC - 50 }, { "POWER", 1124, 1240, rowC - 50 },
                                 { "PERFORM", 56, 290, throwLampY - 22 } };

const juce::Colour inkWhite (0xffe9e2d2), inkRed (0xffde5236);
const V3 paintColour = hexLin (0x30373d);   // slate powder coat

std::vector<float> spread (int n, float a0, float a1)
{
    std::vector<float> v;
    for (int i = 0; i < n; ++i) v.push_back (a0 + (a1 - a0) * (float) i / (float) (n - 1));
    return v;
}
const std::vector<float> materialAngles = { -40.0f, 0.0f, 40.0f };
const std::vector<float> noteAngles = spread (10, -135.0f, 135.0f);

struct Lbl { juce::Font font; float weight; };
Lbl label (float h, bool bold = false, float kern = 0.06f) { return { studioFont (h, kern), bold ? h * 0.085f : h * 0.03f }; }
void text (juce::Graphics& g, const juce::String& s, float cx, float cy, const Lbl& l, juce::Colour c) { inkTextAt (g, s, cx, cy, l.font, c, l.weight); }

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
void potScale (juce::Graphics& g, float cx, float cy, int ticks, std::initializer_list<std::pair<float, const char*>> labels)
{
    for (int i = 0; i < ticks; ++i)
        dot (g, polar (cx, cy, -135.0f + 270.0f * (float) i / (float) (ticks - 1), knobR + 7.5f), i == 0 || i == ticks - 1 ? 1.25f : 0.9f, inkWhite);
    for (auto& [norm, s] : labels)
    {
        const float a = -135.0f + 270.0f * norm;
        const auto p = polar (cx, cy, a, std::abs (a) > 100.0f ? knobR + 16.0f : knobR + 15.0f);
        text (g, s, p.x, p.y, label (6.4f, true, 0.02f), inkWhite);
    }
}

// ---- plate colours (linear)
struct PlateLook { V3 albedo, spec; float rough; };
PlateLook plateLook (int m)
{
    if (m == 1) return { hexLin (0x8a6a2c), hexLin (0xffc770), 0.25f };   // GOLD: gold-plated steel
    if (m == 2) return { hexLin (0xa7adb2), hexLin (0xe8f0ff), 0.35f };   // ALU: bright, slightly matte
    return { hexLin (0x6d7276), hexLin (0xe9eef2), 0.18f };               // STEEL: cold, polished
}
const char* markerName (int i) { return i == 0 ? "DRIVER" : (i == 1 ? "PICKUP L" : "PICKUP R"); }
} // namespace

//==============================================================================
void LaminaEditor::PlateView::setMaterial (int m)
{
    if (m == material) return;
    material = m;
    const auto& pm = sdsp::plateMaterial (m);
    const float aspect = (float) (pm.lx / pm.ly);
    const float maxW = win.getWidth() - 64.0f, maxH = win.getHeight() - 62.0f;
    float w = maxW, h = w / aspect;
    if (h > maxH) { h = maxH; w = h * aspect; }
    plate = juce::Rectangle<float> (w, h).withCentre (win.getCentre().translated (0.0f, -2.0f));
    for (int i = 0; i < MM; ++i)
        for (int x = 0; x < GW; ++x)
        {
            const float u = (float) x / (float) (GW - 1), k = (float) (i + 1) * juce::MathConstants<float>::pi;
            sx[(size_t) (i * GW + x)] = std::sin (k * u);
            sxd[(size_t) (i * GW + x)] = k * std::cos (k * u);
        }
    for (int i = 0; i < NN; ++i)
        for (int y = 0; y < GH; ++y)
        {
            const float v = (float) y / (float) (GH - 1), k = (float) (i + 1) * juce::MathConstants<float>::pi;
            sy[(size_t) (i * GH + y)] = std::sin (k * v);
            syd[(size_t) (i * GH + y)] = k * std::cos (k * v);
        }
    // visual rates: every mode turns at a slow rate that grows with its real frequency (slow motion)
    for (int a = 0; a < MM; ++a)
        for (int b = 0; b < NN; ++b)
        {
            const double kx = (a + 1) * sdsp::platePi / pm.lx, ky = (b + 1) * sdsp::platePi / pm.ly, k2 = kx * kx + ky * ky;
            const double f = std::sqrt (pm.kappa * pm.kappa * k2 * k2 + pm.tensionC * pm.tensionC * k2) / (2.0 * sdsp::platePi);
            fvis[(size_t) (a * NN + b)] = (float) juce::jlimit (0.25, 2.6, 0.22 * std::sqrt (f / 12.0));
        }
    gx.assign ((size_t) (GW * GH), 0.0f);
    gy.assign ((size_t) (GW * GH), 0.0f);
    rms.assign ((size_t) (GW * GH), 0.0f);
    if (sand.size() != (size_t) (GW * GH)) sand.assign ((size_t) (GW * GH), 0.32f);
}

bool LaminaEditor::PlateView::step (const float* raw, float dt, bool sandOn)
{
    // envelopes: fast attack, the DSP's own decay plus a little smoothing
    float total2 = 0.0f;
    for (size_t k = 0; k < amp.size(); ++k)
    {
        const float r = raw != nullptr ? raw[k] : 0.0f;
        amp[k] = r > amp[k] ? r : amp[k] + (r - amp[k]) * (1.0f - std::exp (-dt / 0.06f));
        total2 += amp[k] * amp[k];
        phase[k] = std::fmod (phase[k] + dt * 6.2831853f * fvis[k], 6.2831853f);
    }
    const float total = std::sqrt (total2);
    agc = std::max ({ total, agc * std::exp (-dt / 4.0f), 1.0e-7f });
    const float target = total > 1.0e-9f ? std::sqrt (total / agc) : 0.0f;      // 0..1, gentle on decays
    level += (target - level) * (1.0f - std::exp (-dt / 0.05f));
    if (level < 0.004f && ! moving) return false;
    moving = level >= 0.004f;
    for (size_t k = 0; k < amp.size(); ++k) coef[k] = total > 1.0e-12f ? amp[k] / total * std::cos (phase[k]) : 0.0f;

    // slope field on the grid (separable sums: modes x columns, then rows)
    float maxG = 1.0e-6f;
    std::array<float, (size_t) NN * GW> cx {}, cdx {};
    for (int b = 0; b < NN; ++b)
        for (int x = 0; x < GW; ++x)
        {
            float s0 = 0.0f, s1 = 0.0f;
            for (int a = 0; a < MM; ++a)
            {
                const float c = coef[(size_t) (a * NN + b)];
                s0 += c * sx[(size_t) (a * GW + x)];
                s1 += c * sxd[(size_t) (a * GW + x)];
            }
            cx[(size_t) (b * GW + x)] = s0;
            cdx[(size_t) (b * GW + x)] = s1;
        }
    const float ax = 1.0f / plate.getWidth(), ay = 1.0f / plate.getHeight();
    for (int y = 0; y < GH; ++y)
        for (int x = 0; x < GW; ++x)
        {
            float dX = 0.0f, dY = 0.0f;
            for (int b = 0; b < NN; ++b)
            {
                dX += cdx[(size_t) (b * GW + x)] * sy[(size_t) (b * GH + y)];
                dY += cx[(size_t) (b * GW + x)] * syd[(size_t) (b * GH + y)];
            }
            dX *= ax; dY *= ay;
            gx[(size_t) (y * GW + x)] = dX;
            gy[(size_t) (y * GW + x)] = dY;
            maxG = std::max (maxG, std::abs (dX) + std::abs (dY));
        }
    slopeNorm += (maxG - slopeNorm) * (1.0f - std::exp (-dt / 0.25f));
    const float sc = 0.014f * level / std::max (slopeNorm, 1.0e-6f);
    for (size_t i = 0; i < gx.size(); ++i) { gx[i] *= sc; gy[i] *= sc; }

    // sand: drifts away from moving parts to the nodal lines while the plate rings
    if (sandOn && level > 0.05f)
    {
        // Chladni figures belong to the strongest modes: weight them with a^4 so a couple of them dominate
        std::array<float, MM * NN> wk {};
        float sw = 1.0e-30f;
        for (size_t k = 0; k < wk.size(); ++k) { const float a2 = amp[k] * amp[k]; wk[k] = a2 * a2; sw += wk[k]; }
        for (auto& v : wk) v /= sw;
        float mean = 1.0e-12f;
        for (int y = 0; y < GH; ++y)
            for (int x = 0; x < GW; ++x)
            {
                float s = 0.0f;
                for (int a = 0; a < MM; ++a)
                    for (int b = 0; b < NN; ++b)
                    {
                        const float w = sx[(size_t) (a * GW + x)] * sy[(size_t) (b * GH + y)];
                        s += wk[(size_t) (a * NN + b)] * w * w;
                    }
                rms[(size_t) (y * GW + x)] = s;
                mean += s;
            }
        mean /= (float) (GW * GH);
        const float k = 1.0f - std::exp (-dt * 1.4f * level);
        for (size_t i = 0; i < sand.size(); ++i)
        {
            const float t = std::exp (-rms[i] / (0.12f * mean));
            sand[i] += (t - sand[i]) * k;
        }
    }
    return true;
}

//==============================================================================
LaminaEditor::LaminaEditor (LaminaProcessor& p)
    : StudioEditor (p, W, H, (float) (double) p.apvts.state.getProperty ("uiZoom", 1.0)),
      proc (p),
      kSend   (*p.apvts.getParameter (params::send), c1, rowA, knobR, {}, -135.0f, 135.0f),
      kDrive  (*p.apvts.getParameter (params::drive), c2, rowA, knobR, {}, -135.0f, 135.0f),
      kLow    (*p.apvts.getParameter (params::lowCut), c3, rowA, knobR, {}, -135.0f, 135.0f),
      kHigh   (*p.apvts.getParameter (params::highCut), c4, rowA, knobR, {}, -135.0f, 135.0f),
      kPre    (*p.apvts.getParameter (params::preDelay), c5, rowA, knobR, {}, -135.0f, 135.0f),
      kNote   (*p.apvts.getParameter (params::preNote), c6, rowA, knobR, noteAngles),
      kDecay  (*p.apvts.getParameter (params::decay), c1, rowB, knobR, {}, -135.0f, 135.0f),
      kMaterial (*p.apvts.getParameter (params::material), c2, rowB, knobR, materialAngles),
      kUnmask (*p.apvts.getParameter (params::unmask), c4 + 4, rowB, knobR, {}, -135.0f, 135.0f),
      kWidth  (*p.apvts.getParameter (params::width), c6, rowB, knobR, {}, -135.0f, 135.0f),
      kBass   (*p.apvts.getParameter (params::bass), c1, rowC, knobR, {}, -135.0f, 135.0f),
      kTreble (*p.apvts.getParameter (params::treble), c2, rowC, knobR, {}, -135.0f, 135.0f),
      kMix    (*p.apvts.getParameter (params::mix), c3 + 18, rowC, knobR, {}, -135.0f, 135.0f),
      kOutput (*p.apvts.getParameter (params::output), c4 + 30, rowC, knobR, {}, -135.0f, 135.0f),
      tSync    (*p.apvts.getParameter (params::sync), c7, rowA, togU, true),
      tQuality (*p.apvts.getParameter (params::quality), c3 - 6, rowB, togU, true),
      tExt     (*p.apvts.getParameter (params::extSc), c5 - 4, rowB, togU, true),
      tMono    (*p.apvts.getParameter (params::bassMono), c7, rowB, togU, true),
      tThrowMode (*p.apvts.getParameter (params::throwMode), tModeX, throwY, togU, true),
      tPower   (*p.apvts.getParameter (params::bypass), pwrX, rowC, togU, false),
      bThrow (*p.apvts.getParameter (params::throwOn), throwX, throwY, throwU),
      bSand (sandX, sandY, sandU), bPrev (prevX, btnY, btnU), bNext (nextX, btnY, btnU),
      vfd ({ vfdX - 82, vfdY - 8, 164, 16 }, 1.15f),
      plateCtl (*this, { winCX - winHw + winFrame, winCY - winHh + winFrame, 2 * (winHw - winFrame), 2 * (winHh - winFrame) })
{
    auto& ap = p.apvts;
    auto val = [&ap] (const char* id) { return ap.getRawParameterValue (id)->load(); };
    kSend.format = [val] { const float v = val (params::send); return v <= -59.9f ? juce::String ("SEND  OFF") : "SEND  " + params::signedDb (v) + " dB"; };
    kDrive.format = [val] { return "DRIVE  " + juce::String (juce::roundToInt (val (params::drive))) + " %  (driver coil saturation)"; };
    kLow.format = [val] { return "LOW CUT  " + juce::String (juce::roundToInt (val (params::lowCut))) + " Hz  (into the plate)"; };
    kHigh.format = [val] { return "HIGH CUT  " + juce::String (val (params::highCut) / 1000.0f, 1) + " kHz  (into the plate)"; };
    kPre.format = [val]
    {
        if (val (params::sync) > 0.5f) return juce::String ("PRE-DELAY  synced: set it with NOTE");
        return "PRE-DELAY  " + juce::String (juce::roundToInt (val (params::preDelay))) + " ms";
    };
    kNote.format = [val]
    {
        const auto n = params::noteNames[juce::jlimit (0, params::noteNames.size() - 1, juce::roundToInt (val (params::preNote)))];
        return "PRE-DELAY NOTE  " + n + (val (params::sync) > 0.5f ? juce::String() : juce::String ("  (SYNC is off)"));
    };
    kDecay.format = [val] { return "DECAY  " + juce::String (val (params::decay), 2) + " s"; };
    kMaterial.format = [val]
    {
        const char* t[] = { "STEEL  2 x 1 m, the classic", "GOLD  thin foil, small and dense", "ALU  big, bright and long" };
        return juce::String ("PLATE  ") + t[juce::jlimit (0, 2, juce::roundToInt (val (params::material)))];
    };
    kUnmask.format = [val] { return "UNMASK  " + juce::String (juce::roundToInt (val (params::unmask))) + " %  (the plate ducks where the key is)"; };
    kWidth.format = [val] { return "WIDTH  " + juce::String (juce::roundToInt (val (params::width))) + " %"; };
    kBass.format = [val] { return "BASS  " + params::signedDb (val (params::bass)) + " dB  (wet, 200 Hz)"; };
    kTreble.format = [val] { return "TREBLE  " + params::signedDb (val (params::treble)) + " dB  (wet, 4 kHz)"; };
    kMix.format = [val] { return "MIX  " + juce::String (juce::roundToInt (val (params::mix))) + " % wet"; };
    kOutput.format = [val] { return "OUTPUT  " + params::signedDb (val (params::output)) + " dB"; };
    tSync.format = [val] { return val (params::sync) > 0.5f ? juce::String ("PRE-DELAY SYNC  ON  (NOTE)") : juce::String ("PRE-DELAY SYNC  OFF  (ms)"); };
    tQuality.format = [val] { return val (params::quality) > 0.5f ? juce::String ("QUALITY  HQ  (modes to 2.4 kHz)") : juce::String ("QUALITY  ECO  (modes to 1.2 kHz, half the CPU)"); };
    tExt.format = [val] { return val (params::extSc) > 0.5f ? juce::String ("UNMASK KEY  SIDECHAIN INPUT") : juce::String ("UNMASK KEY  DRY SIGNAL"); };
    tMono.format = [val] { return val (params::bassMono) > 0.5f ? juce::String ("BASS MONO  ON  (below 120 Hz)") : juce::String ("BASS MONO  OFF"); };
    tThrowMode.format = [val] { return val (params::throwMode) > 0.5f ? juce::String ("THROW MODE  SEND + THROW  (+6 dB while held)") : juce::String ("THROW MODE  THROW ONLY  (sends only while held)"); };
    tPower.format = [val] { return val (params::bypass) > 0.5f ? juce::String ("POWER  OFF  (bypass)") : juce::String ("POWER  ON"); };
    bThrow.format = [] { return juce::String ("THROW  hold to send into the plate"); };
    bSand.format = [this] { return sandOn ? juce::String ("SAND  ON  (Chladni figures, click to sweep it off)") : juce::String ("SAND  OFF  (click to sprinkle sand on the plate)"); };
    bSand.onClick = [this]
    {
        sandOn = ! sandOn;
        proc.apvts.state.setProperty ("sand", sandOn, nullptr);
        std::fill (view.sand.begin(), view.sand.end(), 0.32f);   // fresh, even layer (or swept off)
        plateDirty = true;
    };

    for (auto* k : { &kSend, &kDrive, &kLow, &kHigh, &kPre, &kNote, &kDecay, &kMaterial, &kUnmask, &kWidth, &kBass, &kTreble, &kMix, &kOutput })
    {
        k->tipLen = 1.3f;
        k->finHeight = 1.0f;
    }

    vfd.text = [this] { return programText; };
    vfd.onClick = [this] { showPresetMenu(); };
    vfd.format = [] { return juce::String ("PROGRAM  click for the list, A/B, save, folder"); };
    vfd.lit = juce::Colour (0xff9fe8ff);
    bPrev.onClick = [this] { proc.stepPreset (-1); };
    bNext.onClick = [this] { proc.stepPreset (1); };
    bPrev.format = [] { return juce::String ("PREVIOUS PROGRAM"); };
    bNext.format = [] { return juce::String ("NEXT PROGRAM"); };

    for (Control* c : std::initializer_list<Control*> { &plateCtl, &kSend, &kDrive, &kLow, &kHigh, &kPre, &kNote, &kDecay, &kMaterial,
                                                        &kUnmask, &kWidth, &kBass, &kTreble, &kMix, &kOutput, &tSync, &tQuality, &tExt,
                                                        &tMono, &tThrowMode, &tPower, &bThrow, &bSand, &vfd, &bPrev, &bNext })
        addControl (*c);

    view.win = plateCtl.hitArea;
    view.setMaterial (juce::roundToInt (val (params::material)));
    sandOn = (bool) proc.apvts.state.getProperty ("sand", false);

    onZoomChanged = [this] (float z) { proc.apvts.state.setProperty ("uiZoom", z, nullptr); };
    const bool on = val (params::bypass) < 0.5f;
    pilot = lamp = on ? 1.0f : 0.0f;

    splash.onSkip = [this] { proc.splashSound.stop(); };
    setSplash (&splash);
    if (proc.splashPending)
    {
        proc.splashPending = false;
        splash.start();
        proc.splashSound.trigger();
    }
}

LaminaEditor::~LaminaEditor() { proc.splashSound.stop(); }

void LaminaEditor::setSandForTest (bool on)
{
    sandOn = on;
    std::fill (view.sand.begin(), view.sand.end(), 0.32f);
}

void LaminaEditor::settleForTest (float seconds)
{
    for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f) advanceForTest (1.0f / 60.0f);
}

//==============================================================================
juce::Point<float> LaminaEditor::markerPos (int i) const
{
    auto v = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    if (i == 0) return view.toScreen (v (params::driverX), v (params::driverY));
    if (i == 1) return view.toScreen (v (params::pickLX), v (params::pickLY));
    return view.toScreen (v (params::pickRX), v (params::pickRY));
}

void LaminaEditor::setMarker (int i, juce::Point<float> uv, bool begin, bool end)
{
    const char* ids[3][2] = { { params::driverX, params::driverY }, { params::pickLX, params::pickLY }, { params::pickRX, params::pickRY } };
    const float c[2] = { juce::jlimit (params::posMin, params::posMax, uv.x), juce::jlimit (params::posMin, params::posMax, uv.y) };
    for (int k = 0; k < 2; ++k)
        if (auto* prm = proc.apvts.getParameter (ids[i][k]))
        {
            if (begin) prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (c[k]));
            if (end) prm->endChangeGesture();
        }
}

void LaminaEditor::PlateControl::mouseDown (juce::Point<float> p, const juce::ModifierKeys&)
{
    grabbed = -1;
    float best = 18.0f;
    for (int i = 0; i < 3; ++i)
    {
        const float d = ed.markerPos (i).getDistanceFrom (p);
        if (d < best) { best = d; grabbed = i; }
    }
    if (grabbed < 0) return;
    dragging = true;
    offset = ed.markerPos (grabbed) - p;
    ed.setMarker (grabbed, ed.view.toPlate (p + offset), true, false);
}

void LaminaEditor::PlateControl::mouseDrag (juce::Point<float> p, const juce::ModifierKeys&)
{
    if (grabbed >= 0) ed.setMarker (grabbed, ed.view.toPlate (p + offset), false, false);
}

void LaminaEditor::PlateControl::mouseUp()
{
    if (grabbed >= 0)
    {
        const auto m = ed.markerPos (grabbed);
        ed.setMarker (grabbed, ed.view.toPlate (m), false, true);
    }
    dragging = false;
    grabbed = -1;
}

void LaminaEditor::PlateControl::mouseDoubleClick()
{
    // double click: driver and pickups back to the factory spots
    const juce::Point<float> def[3] = { { 0.37f, 0.43f }, { 0.71f, 0.29f }, { 0.83f, 0.68f } };
    for (int i = 0; i < 3; ++i) ed.setMarker (i, def[i], true, true);
}

juce::String LaminaEditor::PlateControl::readout() const
{
    if (grabbed >= 0)
    {
        const auto uv = ed.view.toPlate (ed.markerPos (grabbed));
        return juce::String (markerName (grabbed)) + "  " + juce::String (uv.x * 100.0f, 0) + " / " + juce::String (uv.y * 100.0f, 0) + " %";
    }
    return "PLATE  drag the DRIVER or a PICKUP  (double click: factory spots)";
}

//==============================================================================
void LaminaEditor::paintSilkscreen (juce::Graphics& g)
{
    // --- brand block
    text (g, "LAMINA", brandX, 50, label (34.0f, true, 0.2f), inkWhite);
    g.setColour (inkRed);
    g.fillRect (juce::Rectangle<float> (brandX - 82, 72, 164, 2.0f));
    text (g, "PL-1  PLATE REVERBERATOR", brandX, 85, label (8.0f, true, 0.18f), inkWhite);
    text (g, "n-f.pro", brandX - 38, 114, label (13.0f, true, 0.0f), inkWhite);
    text (g, "STUDIO SERIES", brandX + 40, 115, label (6.4f, false, 0.32f), inkWhite);

    // --- program
    text (g, "PROGRAM", vfdX, btnY, label (7.0f, true, 0.25f), inkWhite);
    for (auto [bx, dir] : { std::pair { prevX, -1.0f }, { nextX, 1.0f } })
    {
        juce::Path tri;
        const float ax = bx + 14.0f * dir;
        tri.addTriangle (ax + 2.5f * dir, btnY, ax - 2.0f * dir, btnY - 3.0f, ax - 2.0f * dir, btnY + 3.0f);
        g.setColour (inkWhite);
        g.fillPath (tri);
    }

    // --- section headers
    for (auto& s : sections)
    {
        const auto l = label (7.4f, true, 0.3f);
        const float tw = juce::GlyphArrangement::getStringWidth (l.font, s.name) + 8.0f;
        const float cx = 0.5f * (s.x0 + s.x1);
        text (g, s.name, cx, s.y, l, inkWhite);
        g.setColour (inkWhite);
        g.fillRect (juce::Rectangle<float> (s.x0, s.y - 0.5f, cx - tw * 0.5f - s.x0, 1.0f));
        g.fillRect (juce::Rectangle<float> (cx + tw * 0.5f, s.y - 0.5f, s.x1 - cx - tw * 0.5f, 1.0f));
        g.fillRect (juce::Rectangle<float> (s.x0, s.y - 0.5f, 1.0f, 4.0f));
        g.fillRect (juce::Rectangle<float> (s.x1 - 1.0f, s.y - 0.5f, 1.0f, 4.0f));
    }

    const auto name = label (7.0f, true, 0.2f);
    const auto small = label (6.4f, true, 0.06f);
    const float nameDy = 36.0f;
    auto toggleLegend = [&] (float x, float y, const char* up, const char* down, const char* nm)
    {
        text (g, up, x, y - 27, small, inkWhite);
        if (down != nullptr) text (g, down, x, y + 27, small, inkWhite);
        text (g, nm, x, y + nameDy + (down != nullptr ? 6.0f : 0.0f), name, inkWhite);
    };

    // --- SEND row
    potScale (g, c1, rowA, 7, { { 0.0f, "OFF" }, { 1.0f, "+6" } });
    text (g, "SEND", c1, rowA + nameDy, name, inkWhite);
    potScale (g, c2, rowA, 6, { { 0.0f, "0" }, { 1.0f, "100" } });
    text (g, "DRIVE", c2, rowA + nameDy, name, inkWhite);
    potScale (g, c3, rowA, 6, { { 0.0f, "40" }, { 1.0f, "400" } });
    text (g, "LOW CUT", c3, rowA + nameDy, name, inkWhite);
    potScale (g, c4, rowA, 6, { { 0.0f, "2k" }, { 1.0f, "20k" } });
    text (g, "HIGH CUT", c4, rowA + nameDy, name, inkWhite);
    potScale (g, c5, rowA, 6, { { 0.0f, "0" }, { 1.0f, "250" } });
    text (g, "PRE-DELAY", c5, rowA + nameDy, name, inkWhite);
    for (int i = 0; i < 10; ++i)
        dot (g, polar (c6, rowA, noteAngles[(size_t) i], knobR + 7.5f), 1.0f, inkWhite);
    for (int i : { 0, 3, 6, 9 })
    {
        const auto pt = polar (c6, rowA, noteAngles[(size_t) i], knobR + 16.5f);
        text (g, params::noteNames[i], pt.x, pt.y, label (5.8f, true, 0.0f), inkWhite);
    }
    text (g, "NOTE", c6, rowA + nameDy, name, inkWhite);
    toggleLegend (c7, rowA, "NOTE", "ms", "SYNC");

    // --- PLATE / UNMASK / STEREO row
    potScale (g, c1, rowB, 7, { { 0.0f, "0.4" }, { 1.0f, "6 s" } });
    text (g, "DECAY", c1, rowB + nameDy, name, inkWhite);
    const char* mNames[] = { "STEEL", "GOLD", "ALU" };
    for (int i = 0; i < 3; ++i)
    {
        dot (g, polar (c2, rowB, materialAngles[(size_t) i], knobR + 7.5f), 1.3f, inkWhite);
        const auto pt = polar (c2, rowB, materialAngles[(size_t) i] * 1.5f, knobR + (i == 1 ? 15.0f : 19.0f));
        text (g, mNames[i], pt.x, pt.y, label (6.2f, true, 0.04f), inkWhite);
    }
    text (g, "MATERIAL", c2, rowB + nameDy, name, inkWhite);
    toggleLegend (c3 - 6, rowB, "HQ", "ECO", "QUALITY");
    potScale (g, c4 + 4, rowB, 6, { { 0.0f, "0" }, { 1.0f, "100" } });
    text (g, "AMOUNT", c4 + 4, rowB + nameDy, name, inkWhite);
    toggleLegend (c5 - 4, rowB, "EXT", "DRY", "KEY");
    potScale (g, c6, rowB, 7, { { 0.0f, "0" }, { 2.0f / 3.0f, "100" }, { 1.0f, "150" } });
    text (g, "WIDTH", c6, rowB + nameDy, name, inkWhite);
    toggleLegend (c7, rowB, "ON", "OFF", "BASS MONO");

    // --- TONE / RETURN / POWER row
    potScale (g, c1, rowC, 7, { { 0.0f, "-12" }, { 0.5f, "0" }, { 1.0f, "+12" } });
    text (g, "BASS", c1, rowC + nameDy, name, inkWhite);
    potScale (g, c2, rowC, 7, { { 0.0f, "-12" }, { 0.5f, "0" }, { 1.0f, "+12" } });
    text (g, "TREBLE", c2, rowC + nameDy, name, inkWhite);
    potScale (g, c3 + 18, rowC, 6, { { 0.0f, "DRY" }, { 1.0f, "WET" } });
    text (g, "MIX", c3 + 18, rowC + nameDy, name, inkWhite);
    potScale (g, c4 + 30, rowC, 7, { { 0.0f, "-12" }, { 0.5f, "0" }, { 1.0f, "+12" } });
    text (g, "OUTPUT", c4 + 30, rowC + nameDy, name, inkWhite);
    text (g, "ON", pwrX, rowC - 27, small, inkWhite);
    text (g, "POWER", pwrX, rowC + nameDy, name, inkWhite);
    text (g, "PILOT", pilotX, rowC + nameDy, label (6.0f, false, 0.2f), inkWhite);

    // --- PERFORM
    text (g, "THROW", throwX, throwY + nameDy, name, inkRed);
    toggleLegend (tModeX, throwY, "+SEND", "ONLY", "MODE");
    text (g, "SAND", sandX, sandY + nameDy, name, inkWhite);

    // --- under the window
    text (g, "DRAG  DRIVER  AND  PICKUPS", winCX, winCY + winHh + 13, label (6.0f, false, 0.3f), inkWhite);
}

void LaminaEditor::renderStatic (juce::Image& bg, float rs)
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
    spec.paintRough = 0.5f;
    spec.camera = cam;
    spec.seed = 1140;
    spec.rackSlots = { { 9, 21, 23, 10 }, { 9, 323, 23, 10 }, { 1248, 21, 23, 10 }, { 1248, 323, 23, 10 } };
    const auto panel = renderPanel (spec, rs, mask);

    juce::Graphics g (bg);
    g.drawImageAt (panel, 0, 0);
    auto put = [&] (const Sprite& s) { g.drawImageAt (s.img, juce::roundToInt (s.x * rs), juce::roundToInt (s.y * rs)); };

    for (auto [x, y] : { std::pair { 16.5f, 26.0f }, { 16.5f, 328.0f }, { 1263.5f, 26.0f }, { 1263.5f, 328.0f } })
    {
        RackScrew rsw; rsw.r = 6.2f;
        put (renderPart (rsw, x, y, rsw.r * 1.5f, rs, cam));
    }

    // the Schauglas bezel and the program window
    auto window = [&] (float cx, float cy, WindowBezel wb)
    {
        SpriteSpec sp;
        sp.objX = cx; sp.objY = cy;
        sp.left = wb.hw + 2; sp.top = wb.hh + 2; sp.right = wb.hw + 6; sp.bottom = wb.hh + 7;
        sp.maxZ = wb.maxZ(); sp.scale = rs; sp.camera = cam;
        put (renderSdf (sp, [&] (V3 q) { return wb.dist (q); },
                        [&] (V3 q, V3 n, V3 v, float sh, float ao) { return wb.shade (q, n, v, sh, ao); },
                        [&] (float x, float y) { return wb.hole (x, y); }));
    };
    { WindowBezel wb; wb.hw = winHw; wb.hh = winHh; wb.frame = winFrame; wb.height = 4.5f; window (winCX, winCY, wb); }
    { WindowBezel wb; wb.hw = 88; wb.hh = 13; wb.frame = 4; window (vfdX, vfdY, wb); }

    // cold lamps
    JewelLamp l; l.u = 6.0f; l.glow = 0.0f;
    put (renderPart (l, pilotX, rowC, l.u * 1.5f, rs, cam));
    JewelLamp t; t.u = 5.0f; t.glow = 0.0f; t.tint = hexLin (0xffa020);
    put (renderPart (t, throwX, throwLampY, t.u * 1.5f, rs, cam));
    JewelLamp s; s.u = 3.8f; s.glow = 0.0f; s.tint = hexLin (0xffd890);
    put (renderPart (s, sandX, sandLampY, s.u * 1.5f, rs, cam));
}

void LaminaEditor::renderScaleChanged (float rs)
{
    const auto cam = camera();
    JewelLamp l; l.u = 6.0f; l.glow = 1.0f;
    pilotOn = renderPart (l, pilotX, rowC, l.u * 1.5f, rs, cam);
    JewelLamp t; t.u = 5.0f; t.glow = 1.0f; t.tint = hexLin (0xffa020);
    throwOn = renderPart (t, throwX, throwLampY, t.u * 1.5f, rs, cam);
    JewelLamp s; s.u = 3.8f; s.glow = 1.0f; s.tint = hexLin (0xffd890);
    sandOnSprite = renderPart (s, sandX, sandLampY, s.u * 1.5f, rs, cam);

    // window in plate pixels: the Schauglas is rendered every frame, so it is capped at 1.25 px per logical px
    // (upscaled smoothly at higher zoom)
    plateScale = std::min (rs, 1.25f);
    const float ps = plateScale;
    const auto w = view.win;
    winPx = juce::Rectangle<float> (w.getX() * ps, w.getY() * ps, w.getWidth() * ps, w.getHeight() * ps).getSmallestIntegerContainer();
    const int pw = winPx.getWidth(), ph = winPx.getHeight();

    // cabinet: black felt on the back wall, lit from the lamp at the top of the window; two frame rails
    cabinet = juce::Image (juce::Image::ARGB, pw, ph, false, juce::SoftwareImageType());
    {
        juce::Image::BitmapData bd (cabinet, juce::Image::BitmapData::writeOnly);
        const auto& tl = toneLut();
        parallelRows (ph, [&] (int y)
        {
            for (int x = 0; x < pw; ++x)
            {
                const float lx = (float) (winPx.getX() + x) / ps, ly = (float) (winPx.getY() + y) / ps;
                const float u = (lx - w.getX()) / w.getWidth(), v = (ly - w.getY()) / w.getHeight();
                const float fall = std::exp (-2.2f * v) * (0.55f + 0.45f * std::exp (-std::pow ((u - 0.5f) * 2.2f, 2.0f)));
                const float felt = 0.85f + 0.3f * fbm (lx * 0.9f, ly * 0.9f, 3, 77u);
                float c = 0.018f * felt * (0.35f + fall);
                // frame rails (dark anodised) top and bottom, with the spring anchors
                const float rail = std::min (std::abs (ly - (w.getY() + 13.0f)), std::abs (ly - (w.getBottom() - 13.0f)));
                if (rail < 3.5f) c = 0.03f + 0.05f * (1.0f - rail / 3.5f) * (ly < w.getCentreY() ? 1.0f : 0.5f);
                const uint8_t q = tl (c * 1.4f), qb = tl (c * 1.55f);
                auto* px = reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (x, y));
                px->setARGB (255, q, q, qb);
            }
        });
    }
    // glass: a faint reflection of the room (soft diagonal band) and the inner shadow of the bezel
    glassImg = juce::Image (juce::Image::ARGB, pw, ph, true, juce::SoftwareImageType());
    {
        juce::Image::BitmapData bd (glassImg, juce::Image::BitmapData::writeOnly);
        parallelRows (ph, [&] (int y)
        {
            for (int x = 0; x < pw; ++x)
            {
                const float lx = (float) (winPx.getX() + x) / ps, ly = (float) (winPx.getY() + y) / ps;
                const float u = (lx - w.getX()) / w.getWidth(), v = (ly - w.getY()) / w.getHeight();
                const float band = std::exp (-std::pow ((u * 0.8f + v * 0.55f - 0.42f) * 5.5f, 2.0f)) * 0.055f + 0.012f * (1.0f - v);
                const float edge = std::min ({ lx - w.getX(), w.getRight() - lx, ly - w.getY(), w.getBottom() - ly });
                const float shadowTL = std::min (lx - w.getX(), ly - w.getY());
                const float sh = 0.55f * std::exp (-std::max (0.0f, shadowTL) / 5.0f) + 0.25f * std::exp (-std::max (0.0f, edge) / 2.0f);
                const float a = juce::jlimit (0.0f, 1.0f, band + sh);
                const float lum = sh > band ? 0.0f : 0.85f;
                putPixel (bd, x, y, lum, lum, lum * 1.03f, a);
            }
        });
    }
    // brushed texture (fine streaks across the plate)
    brush.assign ((size_t) (pw * ph), 1.0f);
    parallelRows (ph, [&] (int y)
    {
        for (int x = 0; x < pw; ++x)
        {
            const float lx = (float) (winPx.getX() + x) / ps, ly = (float) (winPx.getY() + y) / ps;
            brush[(size_t) (y * pw + x)] = 0.86f + 0.16f * vnoise (lx * 0.035f, ly * 2.6f, 9u) + 0.06f * vnoise (lx * 0.6f, ly * 0.6f, 3u);
        }
    });
    plateImg = juce::Image (juce::Image::ARGB, pw, ph, true, juce::SoftwareImageType());
    shownPilot = shownThrow = shownSand = shownLamp = -1.0f;
    plateDirty = true;
}

//==============================================================================
void LaminaEditor::renderPlateImage()
{
    const float rs = plateScale;
    const int pw = winPx.getWidth(), ph = winPx.getHeight();
    if (pw <= 0 || ph <= 0 || brush.size() != (size_t) (pw * ph)) return;
    const auto look = plateLook (view.material);
    const auto pr = view.plate;
    const V3 cam = camera();
    const float li = 0.06f + 0.94f * lamp;
    const auto& tl = toneLut();
    const int GW = PlateView::GW, GH = PlateView::GH;
    const bool sand = sandOn;
    juce::Image::BitmapData out (plateImg, juce::Image::BitmapData::writeOnly);
    juce::Image::BitmapData cab (cabinet, juce::Image::BitmapData::readOnly);
    const V3 L = normalize (V3 (-0.62f, -0.58f, 0.30f));   // grazing light from the cabinet lamp (shows the waves)

    auto bil = [&] (const std::vector<float>& f, float gu, float gv)
    {
        const int x0 = std::clamp ((int) gu, 0, GW - 2), y0 = std::clamp ((int) gv, 0, GH - 2);
        const float fx = gu - (float) x0, fy = gv - (float) y0;
        const float* r0 = f.data() + y0 * GW + x0;
        const float* r1 = r0 + GW;
        return (r0[0] + (r0[1] - r0[0]) * fx) * (1.0f - fy) + (r1[0] + (r1[1] - r1[0]) * fx) * fy;
    };

    parallelRows (ph, [&] (int y)
    {
        const float ly = (float) (winPx.getY() + y + 0.5f) / rs;
        for (int x = 0; x < pw; ++x)
        {
            auto* dst = reinterpret_cast<juce::PixelARGB*> (out.getPixelPointer (x, y));
            const auto* src = reinterpret_cast<const juce::PixelARGB*> (cab.getPixelPointer (x, y));
            const float lx = (float) (winPx.getX() + x + 0.5f) / rs;
            const float u = (lx - pr.getX()) / pr.getWidth(), v = (ly - pr.getY()) / pr.getHeight();
            if (u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f)
            {
                // the plate's shadow on the felt (it hangs ~3 cm in front of the back wall)
                const float du = std::max ({ 0.0f, -u, u - 1.0f }) * pr.getWidth(), dv = std::max ({ 0.0f, -v, v - 1.0f }) * pr.getHeight();
                const float shadowOff = (u > 0.02f && v > 0.03f) ? std::exp (-(du + dv) / 6.0f) : 0.0f;
                const float k = 1.0f - 0.7f * shadowOff;
                dst->setARGB (255, (uint8_t) (src->getRed() * k), (uint8_t) (src->getGreen() * k), (uint8_t) (src->getBlue() * k));
                continue;
            }
            const float gu = u * (float) (GW - 1), gv = v * (float) (GH - 1);
            const float sx = bil (view.gx, gu, gv), sy = bil (view.gy, gu, gv);
            V3 n = normalize (V3 (-sx, -sy, 1.0f));
            const V3 p (lx, ly, 0.0f);
            const V3 vdir = normalize (cam - p);
            const float nv = std::max (0.0f, dot (n, vdir));
            const V3 r = n * (2.0f * nv) - vdir;
            // a long strip light in the room reflected in the plate: a band across the upper third that ripples with the
            // waves, plus a soft sky gradient
            const float strip = std::exp (-std::pow ((r.y + 0.03f) / (0.011f + 0.02f * look.rough), 2.0f))
                                * smooth (-0.16f, -0.08f, r.x) * (1.0f - smooth (0.06f, 0.14f, r.x));
            const float spec = strip * 1.5f / (1.0f + look.rough * 3.0f) + 0.10f * clamp01 (0.6f - r.y * 6.0f);
            const float diff = std::max (0.0f, dot (n, L)) * 1.9f;
            const float edgeAO = 1.0f - 0.35f * std::exp (-std::min ({ u, 1.0f - u, v, 1.0f - v }) * 90.0f);
            const float b = brush[(size_t) (y * pw + x)];
            const float fres = 0.6f + 0.4f * std::pow (1.0f - nv, 5.0f);
            V3 c = look.albedo * (b * (0.08f + 0.5f * diff)) + look.spec * (spec * fres * b);
            c = c * (li * edgeAO);
            if (sand)
            {
                const float d = bil (view.sand, gu, gv);
                const float grain = hash01 ((int) (lx * 1.5f), (int) (ly * 1.5f), 4242u);
                if (grain < d * 0.95f)
                {
                    const float shade = 0.55f + 0.45f * hash01 ((int) (lx * 1.5f), (int) (ly * 1.5f), 99u);
                    const V3 sc = hexLin (0xcdb48a) * (shade * (0.25f + 0.75f * diff) * li);
                    const float cov = std::min (1.0f, d * 1.6f);
                    c = c * (1.0f - cov) + sc * cov;
                }
            }
            dst->setARGB (255, tl (c.x), tl (c.y), tl (c.z));
        }
    });
}

void LaminaEditor::paintPlate (juce::Graphics& g, float zoom)
{
    const float rs = plateScale;
    const auto w = view.win;
    juce::Path clip;
    clip.addRoundedRectangle (w, 2.0f);
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (clip, juce::AffineTransform::scale (zoom));
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    g.drawImageTransformed (plateImg, juce::AffineTransform::scale (zoom / rs).translated ((float) winPx.getX() * zoom / rs, (float) winPx.getY() * zoom / rs));

    g.addTransform (juce::AffineTransform::scale (zoom));
    const auto pr = view.plate;
    const float li = 0.06f + 0.94f * lamp;
    // suspension: four springs from the plate corners to the frame rails
    for (auto [px, py, fx, fy] : { std::array<float, 4> { pr.getX(), pr.getY(), pr.getX() - 18.0f, w.getY() + 13.0f },
                                   { pr.getRight(), pr.getY(), pr.getRight() + 18.0f, w.getY() + 13.0f },
                                   { pr.getX(), pr.getBottom(), pr.getX() - 18.0f, w.getBottom() - 13.0f },
                                   { pr.getRight(), pr.getBottom(), pr.getRight() + 18.0f, w.getBottom() - 13.0f } })
    {
        juce::Path sp;
        const int coils = 9;
        const juce::Point<float> a (px, py), b (fx, fy);
        const auto d = b - a;
        const auto nrm = juce::Point<float> (-d.y, d.x) / std::max (1.0f, d.getDistanceFromOrigin());
        sp.startNewSubPath (a);
        for (int i = 1; i < coils * 2; ++i)
        {
            const float t = (float) i / (float) (coils * 2);
            sp.lineTo (a + d * t + nrm * ((i % 2) ? 2.6f : -2.6f));
        }
        sp.lineTo (b);
        g.setColour (juce::Colour::fromFloatRGBA (0.55f * li, 0.56f * li, 0.58f * li, 1.0f));
        g.strokePath (sp, juce::PathStrokeType (0.9f));
        g.setColour (juce::Colour::fromFloatRGBA (0.2f * li, 0.2f * li, 0.21f * li, 1.0f));
        g.fillEllipse (juce::Rectangle<float> (4.5f, 4.5f).withCentre (a));
    }

    // driver (black coil housing with a nickel rim) and the two contact pickups (brass, with their leads)
    for (int i = 2; i >= 0; --i)
    {
        const auto m = markerPos (i);
        const float r = i == 0 ? 10.0f : 6.5f;
        const bool hot = plateCtl.grabbed == i || (plateCtl.hovered && plateCtl.grabbed < 0);
        // lead to the nearest long edge
        if (i > 0)
        {
            const float ey = m.y < pr.getCentreY() ? w.getY() + 13.0f : w.getBottom() - 13.0f;
            juce::Path lead;
            lead.startNewSubPath (m);
            lead.cubicTo (m.translated (0, (ey - m.y) * 0.5f), { m.x + 14.0f, ey - (ey - m.y) * 0.2f }, { m.x + 18.0f, ey });
            g.setColour (juce::Colour::fromFloatRGBA (0.05f, 0.05f, 0.05f, 0.9f));
            g.strokePath (lead, juce::PathStrokeType (1.4f));
        }
        // soft shadow down-right
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (juce::Rectangle<float> (2.0f * r + 4.0f, 2.0f * r + 4.0f).withCentre (m.translated (2.5f, 3.5f)));
        const juce::Colour rim = i == 0 ? juce::Colour::fromFloatRGBA (0.62f * li, 0.63f * li, 0.64f * li, 1.0f)
                                        : juce::Colour::fromFloatRGBA (0.78f * li, 0.58f * li, 0.26f * li, 1.0f);
        const juce::Colour body = i == 0 ? juce::Colour::fromFloatRGBA (0.03f, 0.03f, 0.032f, 1.0f)
                                         : juce::Colour::fromFloatRGBA (0.42f * li, 0.29f * li, 0.11f * li, 1.0f);
        juce::ColourGradient rg (rim.brighter (0.6f), m.translated (-r * 0.6f, -r * 0.7f), rim.darker (0.8f), m.translated (r * 0.7f, r * 0.8f), false);
        g.setGradientFill (rg);
        g.fillEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (m));
        juce::ColourGradient bg (body.brighter (0.35f), m.translated (-r * 0.4f, -r * 0.5f), body, m.translated (r * 0.5f, r * 0.5f), false);
        g.setGradientFill (bg);
        g.fillEllipse (juce::Rectangle<float> (2.0f * r - 3.0f, 2.0f * r - 3.0f).withCentre (m));
        if (i == 0)
        {
            g.setColour (rim.withAlpha (0.9f));
            g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre (m));
        }
        else
            inkTextAt (g, i == 1 ? "L" : "R", m.x, m.y + 0.3f, studioFont (6.5f, 0.0f), juce::Colour::fromFloatRGBA (0.08f, 0.06f, 0.03f, 1.0f), 0.25f);
        if (hot)
        {
            g.setColour (juce::Colour (0x60ffffff));
            g.drawEllipse (juce::Rectangle<float> (2.0f * r + 5.0f, 2.0f * r + 5.0f).withCentre (m), 0.8f);
        }
    }
    // the lamp at the top of the cabinet (warm glow along the top rail)
    if (lamp > 0.01f)
    {
        juce::ColourGradient lg (juce::Colour (0xffffd9a0).withAlpha (0.10f * lamp), { w.getCentreX(), w.getY() }, juce::Colour (0x00ffd9a0), { w.getCentreX(), w.getY() + 60.0f }, false);
        g.setGradientFill (lg);
        g.fillRect (w.withHeight (60.0f));
    }
    g.addTransform (juce::AffineTransform::scale (1.0f / zoom));
    g.drawImageTransformed (glassImg, juce::AffineTransform::scale (zoom / rs).translated ((float) winPx.getX() * zoom / rs, (float) winPx.getY() * zoom / rs));
}

//==============================================================================
void LaminaEditor::showPresetMenu()
{
    juce::PopupMenu menu, userMenu;
    for (int i = 0; i < presets::count; ++i)
        menu.addItem (i + 1, juce::String (i + 1).paddedLeft ('0', 2) + "  " + presets::factory[i].name, true,
                      i == proc.getCurrentProgram() && proc.getPresetDisplayName() == presets::factory[i].name);
    const auto users = LaminaProcessor::getUserPresets();
    for (int i = 0; i < users.size(); ++i)
        userMenu.addItem (1000 + i, users[i].getFileNameWithoutExtension(), true, users[i].getFileNameWithoutExtension() == proc.getPresetDisplayName());
    menu.addSeparator();
    menu.addSubMenu ("User", userMenu, users.size() > 0);
    menu.addItem (903, proc.getActiveSlot() == 0 ? "Compare: switch to B" : "Compare: switch to A");
    menu.addItem (902, proc.getActiveSlot() == 0 ? "Copy A to B" : "Copy B to A");
    menu.addItem (900, "Save preset...");
    menu.addItem (901, "Open preset folder");

    const auto area = juce::Rectangle<float> (vfdX - 88, vfdY - 13, 176, 26).transformedBy (juce::AffineTransform::scale (getZoom()));
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (area.getSmallestIntegerContainer())),
                        [safe = juce::Component::SafePointer<LaminaEditor> (this), users] (int r)
                        {
                            if (safe == nullptr || r <= 0) return;
                            if (r <= presets::count) safe->proc.loadFactoryProgram (r - 1);
                            else if (r == 903) { safe->proc.switchAB(); safe->programClock = 1.0f; }
                            else if (r == 902) safe->proc.copyActiveToOther();
                            else if (r >= 1000) safe->proc.loadUserPreset (users[r - 1000]);
                            else if (r == 900) safe->savePresetDialog();
                            else if (r == 901)
                            {
                                const auto dir = LaminaProcessor::userPresetFolder();
                                dir.createDirectory();
                                dir.revealToUser();
                            }
                        });
}

void LaminaEditor::savePresetDialog()
{
    const auto dir = LaminaProcessor::userPresetFolder();
    dir.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save LAMINA PL-1 preset", dir.getChildFile (proc.getPresetDisplayName() + ".lamina"), "*.lamina");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<LaminaEditor> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f != juce::File()) safe->proc.saveUserPreset (f);
                          });
}

//==============================================================================
void LaminaEditor::tick (float dt)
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

    auto& ap = proc.apvts;
    const bool on = ap.getRawParameterValue (params::bypass)->load() < 0.5f;
    const bool thrown = ap.getRawParameterValue (params::throwOn)->load() > 0.5f;
    pilot += ((on ? 1.0f : 0.0f) - pilot) * (1.0f - std::exp (-dt / (on ? 0.12f : 0.07f)));
    lamp += ((on ? 1.0f : 0.0f) - lamp) * (1.0f - std::exp (-dt / (on ? 0.4f : 0.25f)));
    throwLamp += ((on && thrown ? 1.0f : 0.0f) - throwLamp) * (1.0f - std::exp (-dt / 0.05f));
    sandLamp += ((sandOn ? 1.0f : 0.0f) - sandLamp) * (1.0f - std::exp (-dt / 0.12f));
    vfd.brightness = 0.12f + 0.88f * lamp;

    // material switch: the plate in the window changes size
    const int mat = juce::roundToInt (ap.getRawParameterValue (params::material)->load());
    if (mat != view.material) { view.setMaterial (mat); plateDirty = true; }

    // plate motion from the DSP's mode envelopes
    std::array<float, 96> raw {};
    const int blocks = proc.meters.blocks.exchange (0, std::memory_order_relaxed);
    if (blocks > 0)
        for (size_t k = 0; k < raw.size(); ++k) raw[k] = proc.meters.modes[k].exchange (0.0f, std::memory_order_relaxed);
    proc.meters.wetMs.exchange (0.0f);
    proc.meters.unmaskDb.exchange (0.0f);
    for (auto& v : raw) if (! std::isfinite (v)) v = 0.0f;
    if (view.step (on ? raw.data() : nullptr, dt, sandOn)) plateDirty = true;

    // markers moved (automation, preset, drag)?
    if (std::abs (lamp - shownLamp) > 0.003f) { shownLamp = lamp; plateDirty = true; }
    const float sig = markerPos (0).x + markerPos (1).x * 3.1f + markerPos (2).x * 7.3f + markerPos (0).y * 1.7f + markerPos (1).y * 5.3f + markerPos (2).y * 11.1f;
    if (sig != markerSig) { markerSig = sig; plateDirty = true; }
    plateFrame = ! plateFrame;
    if (plateDirty && (plateFrame || ! view.moving))
    {
        plateDirty = false;
        renderPlateImage();
        repaintLogical (view.win);
    }

    if (std::abs (pilot - shownPilot) > 0.003f) { shownPilot = pilot; repaintLogical (juce::Rectangle<float> (pilotX - 24, rowC - 24, 48, 48)); }
    if (std::abs (throwLamp - shownThrow) > 0.003f) { shownThrow = throwLamp; repaintLogical (juce::Rectangle<float> (throwX - 22, throwLampY - 22, 44, 44)); }
    if (std::abs (sandLamp - shownSand) > 0.003f) { shownSand = sandLamp; repaintLogical (juce::Rectangle<float> (sandX - 16, sandLampY - 16, 32, 32)); }
}

void LaminaEditor::paintLive (juce::Graphics& g, float zoom)
{
    paintPlate (g, zoom);
    auto lampDraw = [&] (const Sprite& s, float level, float x, float y, juce::Colour c, float haloR)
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
    lampDraw (pilotOn, shownPilot, pilotX, rowC, juce::Colour (0xffff3a20), 20.0f);
    lampDraw (throwOn, shownThrow, throwX, throwLampY, juce::Colour (0xffffa030), 18.0f);
    lampDraw (sandOnSprite, shownSand, sandX, sandLampY, juce::Colour (0xffffd890), 12.0f);
}
