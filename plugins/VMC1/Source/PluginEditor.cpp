#include "PluginEditor.h"

using namespace sui;

namespace
{
// ---- layout (logical px, 1280 x 354 = 19" x 3U)
constexpr float inX = 335, inY = 158, bigR = 44;
constexpr float atX = 520, atY = 112, recY = 262, midR = 26;
constexpr float outX = 1078, outY = 158;
constexpr float row2Y = 292, row2R = 15;                  // second row below the big knobs
constexpr float scX = 283, stX = 387, mixX = 1036, abX = 1122;
constexpr float mtrX = 150, mtrY = 290, smallR = 17;
constexpr float balX = 108, balY = 185, balU = 8.5f;
constexpr float impX = 192, impY = 185, togU = 11;
constexpr float vfdX = 155, vfdY = 92;                     // program display (window centre)
constexpr float btnY = 128, prevX = 116, nextX = 194, btnU = 6.5f;
constexpr float pwrX = 1197, pwrY = 250;
constexpr float lampX = 1197, lampY = 78, lampU = 13;
constexpr float vuX = 790, vuY = 177;

const juce::Colour inkBlack (0xff151515), inkRed (0xffa8231b);
const V3 paintColour = hexLin (0x8e9695);

std::vector<float> spread (int n, float a0, float a1)
{
    std::vector<float> v;
    for (int i = 0; i < n; ++i) v.push_back (a0 + (a1 - a0) * (float) i / (float) (n - 1));
    return v;
}

const std::vector<float> attackAngles = spread (12, -150.0f, 150.0f);
const std::vector<float> recoveryAngles = spread (7, -135.0f, 135.0f);
const std::vector<float> outputAngles = spread (31, -150.0f, 150.0f);
const std::vector<float> meterAngles = { -45.0f, 0.0f, 45.0f };
const std::vector<float> stereoAngles = { -45.0f, 0.0f, 45.0f };

struct Lbl { juce::Font font; float weight; };
Lbl label (float h, bool bold = false, float kern = 0.06f)
{
    return { studioFont (h, kern), bold ? h * 0.085f : h * 0.03f };
}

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
} // namespace

//==============================================================================
VMC1Editor::VMC1Editor (VMC1Processor& p)
    : StudioEditor (p, W, H, (float) (double) p.apvts.state.getProperty ("uiZoom", 1.0)),
      proc (p),
      kInput    (*p.apvts.getParameter (params::input), inX, inY, bigR, {}, -135.0f, 135.0f),
      kAttack   (*p.apvts.getParameter (params::attack), atX, atY, midR, attackAngles),
      kRecovery (*p.apvts.getParameter (params::recovery), atX, recY, midR, recoveryAngles),
      kOutput   (*p.apvts.getParameter (params::output), outX, outY, bigR, outputAngles),
      kMeter    (*p.apvts.getParameter (params::meter), mtrX, mtrY, smallR, meterAngles),
      kSidechain (*p.apvts.getParameter (params::sidechain), scX, row2Y, row2R, {}, -135.0f, 135.0f),
      kStereo   (*p.apvts.getParameter (params::stereo), stX, row2Y, row2R, stereoAngles),
      kMix      (*p.apvts.getParameter (params::mix), mixX, row2Y, row2R, {}, -135.0f, 135.0f),
      tImpedance (*p.apvts.getParameter (params::impedance), impX, impY, togU, true),
      tPower     (*p.apvts.getParameter (params::bypass), pwrX, pwrY, togU, false),
      trimBal    (*p.apvts.getParameter (params::balance), balX, balY, balU, paintColour),
      vfd ({ vfdX - 76, vfdY - 9, 152, 18 }, 1.2f),
      bPrev (prevX, btnY, btnU), bNext (nextX, btnY, btnU), bAB (abX, row2Y, 9.0f)
{
    auto& ap = p.apvts;
    kInput.format = [&ap]
    {
        const float v = ap.getRawParameterValue (params::input)->load();
        const float db = params::inputDb (v);
        return "INPUT  " + juce::String (v, 1) + "   (" + (db >= 0 ? "+" : "") + juce::String (db, 1) + " dB)";
    };
    kAttack.format = [&ap] { return "ATTACK  " + params::attackText (juce::roundToInt (ap.getRawParameterValue (params::attack)->load())); };
    kRecovery.format = [&ap] { return "RECOVERY  " + params::recoveryText (juce::roundToInt (ap.getRawParameterValue (params::recovery)->load())); };
    kOutput.format = [&ap]
    {
        const int v = juce::roundToInt (ap.getRawParameterValue (params::output)->load());
        return "OUTPUT  " + juce::String (v > 0 ? "+" : "") + juce::String (v) + " dB";
    };
    kMeter.format = [&ap]
    {
        const char* names[] = { "INPUT (0 VU = -18 dBFS)", "GAIN REDUCTION", "OUTPUT (0 VU = -18 dBFS)" };
        return juce::String ("METER  ") + names[juce::jlimit (0, 2, juce::roundToInt (ap.getRawParameterValue (params::meter)->load()))];
    };
    tImpedance.format = [&ap] { return ap.getRawParameterValue (params::impedance)->load() > 0.5f ? juce::String (juce::CharPointer_UTF8 ("OUTPUT IMPEDANCE  600 \xce\xa9")) : juce::String (juce::CharPointer_UTF8 ("OUTPUT IMPEDANCE  200 \xce\xa9  (more iron)")); };
    tPower.format = [&ap] { return ap.getRawParameterValue (params::bypass)->load() > 0.5f ? juce::String ("POWER  OFF  (bypass)") : juce::String ("POWER  ON"); };
    trimBal.format = [&ap]
    {
        const float v = ap.getRawParameterValue (params::balance)->load();
        return "BALANCE  " + juce::String (v >= 0 ? "+" : "") + juce::String (v, 2) + (std::abs (v) < 0.005f ? "  (nulled)" : "  (thump)");
    };

    kInput.tipLen = 1.35f;
    kOutput.tipLen = 1.35f;
    kMeter.tipLen = 1.25f;

    vfd.text = [this] { return programText; };
    vfd.onClick = [this] { showPresetMenu(); };
    vfd.format = [] { return juce::String ("PROGRAM  click for the list, save, folder"); };
    bPrev.onClick = [this] { proc.stepPreset (-1); };
    bNext.onClick = [this] { proc.stepPreset (1); };
    bAB.onClick = [this] { proc.switchAB(); programClock = 1.0f; };
    bAB.format = [this] { return juce::String ("COMPARE  now on ") + (proc.getActiveSlot() == 0 ? "A" : "B"); };
    kSidechain.format = [&ap]
    {
        const float v = ap.getRawParameterValue (params::sidechain)->load();
        return "SC HIGH-PASS  " + (v < params::scMin + 0.5f ? juce::String ("OFF") : juce::String (juce::roundToInt (v)) + " Hz");
    };
    kStereo.format = [&ap]
    {
        const char* names[] = { "LINKED", "DUAL MONO", "MID / SIDE" };
        return juce::String ("STEREO  ") + names[juce::jlimit (0, 2, juce::roundToInt (ap.getRawParameterValue (params::stereo)->load()))];
    };
    kMix.format = [&ap] { return "MIX  " + juce::String (juce::roundToInt (ap.getRawParameterValue (params::mix)->load())) + " % compressed"; };
    bPrev.format = [] { return juce::String ("PREVIOUS PROGRAM"); };
    bNext.format = [] { return juce::String ("NEXT PROGRAM"); };

    for (Control* c : std::initializer_list<Control*> { &kInput, &kAttack, &kRecovery, &kOutput, &kMeter, &tImpedance, &tPower, &trimBal,
                                                        &vfd, &bPrev, &bNext, &kSidechain, &kStereo, &kMix, &bAB })
        addControl (*c);

    // meter geometry
    bezel.hw = 180; bezel.hh = 160; bezel.winHw = 158; bezel.winHh = 128; bezel.winOffY = -10;
    vu.win = { vuX - bezel.winHw, vuY + bezel.winOffY - bezel.winHh, bezel.winHw * 2, bezel.winHh * 2 };
    vu.pivot = { vuX, vu.win.getBottom() - 22.0f };
    vu.radius = 178.0f;
    vu.halfAngle = 0.82f;

    onZoomChanged = [this] (float z) { proc.apvts.state.setProperty ("uiZoom", z, nullptr); };

    // the bulbs are already warm when the editor opens on a running unit
    const bool on = proc.apvts.getRawParameterValue (params::bypass)->load() < 0.5f;
    lamp = backlight = on ? 1.0f : 0.0f;

    splash.onSkip = [this] { proc.splashSound.stop(); };
    setSplash (&splash);
    if (proc.splashPending)
    {
        proc.splashPending = false;
        splash.start();
        proc.splashSound.trigger();
    }
}

VMC1Editor::~VMC1Editor() { proc.splashSound.stop(); }

//==============================================================================
void VMC1Editor::paintSilkscreen (juce::Graphics& g)
{
    // --- brand block
    text (g, "n-f.pro", 150, 33, label (23.0f, true, 0.0f), inkBlack);
    g.setColour (inkRed);
    g.fillRect (juce::Rectangle<float> (100, 48, 100, 1.5f));
    text (g, "STUDIO SERIES", 150, 57, label (8.5f, false, 0.32f), inkBlack);

    // --- program section
    text (g, "PROGRAM", vfdX, btnY, label (8.5f, true, 0.25f), inkBlack);
    for (auto [bx, dir] : { std::pair { prevX, -1.0f }, { nextX, 1.0f } })
    {
        juce::Path tri;
        const float ax = bx + 15.0f * dir;
        tri.addTriangle (ax + 3.0f * dir, btnY, ax - 2.5f * dir, btnY - 3.5f, ax - 2.5f * dir, btnY + 3.5f);
        g.setColour (inkBlack);
        g.fillPath (tri);
    }

    // --- BAL trim
    g.setColour (inkBlack);
    g.drawRoundedRectangle (juce::Rectangle<float> (balX - 19, balY + 23, 38, 17), 1.5f, 1.3f);
    text (g, "BAL.", balX, balY + 31.5f, label (11.0f, true, 0.12f), inkBlack);

    // --- impedance toggle
    text (g, juce::String (juce::CharPointer_UTF8 ("600 \xce\xa9")), impX, impY - 38, label (11.5f, true), inkBlack);
    text (g, juce::String (juce::CharPointer_UTF8 ("200 \xce\xa9")), impX, impY + 40, label (11.5f, true), inkBlack);
    text (g, "IMPEDANCE", impX, impY + 56, label (8.5f, false, 0.2f), inkBlack);

    // --- meter selector
    const char* mNames[] = { "IN", "GR", "OUT" };
    for (int i = 0; i < 3; ++i)
    {
        dot (g, polar (mtrX, mtrY, meterAngles[(size_t) i], 26), 1.7f, inkBlack);
        text (g, mNames[i], polar (mtrX, mtrY, meterAngles[(size_t) i], 37).x, polar (mtrX, mtrY, meterAngles[(size_t) i], 37).y, label (10.5f, true), inkBlack);
    }
    text (g, "METER", mtrX, mtrY + 34, label (10.0f, true, 0.25f), inkBlack);

    // --- input control
    text (g, "INPUT", inX, 40, label (16.0f, true, 0.22f), inkBlack);
    for (int i = 0; i <= 10; ++i)
    {
        const float a = -135.0f + 27.0f * (float) i;
        dot (g, polar (inX, inY, a, 68), i % 5 == 0 ? 3.3f : 2.6f, inkBlack);
        const auto p = polar (inX, inY, a, 86);
        text (g, juce::String (i), p.x, p.y, label (15.0f, false, 0.0f), inkBlack);
    }

    // --- attack / recovery switches
    text (g, "ATTACK", atX, 29, label (12.5f, true, 0.22f), inkBlack);
    for (int i = 0; i < 12; ++i)
    {
        const bool variant = i >= 9;
        const auto c = variant ? inkRed : inkBlack;
        dot (g, polar (atX, atY, attackAngles[(size_t) i], 40), 2.2f, c);
        const auto p = polar (atX, atY, attackAngles[(size_t) i], variant ? 55.0f : 53.0f);
        text (g, params::attackNames[i], p.x, p.y, label (variant ? 10.5f : 12.0f, variant, 0.0f), c);
    }
    text (g, "RECOVERY", atX, 334, label (12.5f, true, 0.22f), inkBlack);
    for (int i = 0; i < 7; ++i)
    {
        const bool hold = i == 6;
        const auto c = hold ? inkRed : inkBlack;
        dot (g, polar (atX, recY, recoveryAngles[(size_t) i], 40), 2.2f, c);
        const auto p = polar (atX, recY, recoveryAngles[(size_t) i], hold ? 58.0f : 53.0f);
        text (g, params::recoveryNames[i], p.x, p.y, label (hold ? 10.5f : 12.0f, hold, 0.04f), c);
    }

    // --- output
    text (g, "OUTPUT  dB", outX, 40, label (16.0f, true, 0.22f), inkBlack);
    for (int i = 0; i < 31; ++i)
    {
        const int db = i - 6;
        const auto p = polar (outX, outY, outputAngles[(size_t) i], 66);
        dot (g, p, db % 6 == 0 ? 3.0f : (db % 3 == 0 ? 2.2f : 1.4f), inkBlack);
        if (db % 6 == 0)
        {
            const auto t = polar (outX, outY, outputAngles[(size_t) i], 86);
            text (g, (db > 0 ? "+" : "") + juce::String (db), t.x, t.y, label (14.0f, false, 0.0f), inkBlack);
        }
    }

    // --- second row: sidechain filter, stereo mode, mix, compare
    for (int i = 0; i <= 6; ++i)
    {
        const float a = -135.0f + 45.0f * (float) i;
        dot (g, polar (scX, row2Y, a, 24), 1.5f, inkBlack);
        dot (g, polar (mixX, row2Y, a, 24), 1.5f, inkBlack);
    }
    const auto small = label (9.5f, true, 0.02f);
    for (auto [str, x, deg] : { std::tuple { "OFF", scX, -135.0f }, { "400", scX, 135.0f }, { "DRY", mixX, -135.0f }, { "WET", mixX, 135.0f } })
    {
        const auto t = polar (x, row2Y, deg, 36);
        text (g, str, t.x, t.y, small, inkBlack);
    }
    const char* stNames[] = { "LINK", "DUAL", "M/S" };
    for (int i = 0; i < 3; ++i)
    {
        dot (g, polar (stX, row2Y, stereoAngles[(size_t) i], 24), 1.6f, inkBlack);
        const auto t = polar (stX, row2Y, stereoAngles[(size_t) i], 36);
        text (g, stNames[i], t.x, t.y, small, inkBlack);
    }
    text (g, "SC HPF", scX, row2Y + 43, label (10.0f, true, 0.2f), inkBlack);
    text (g, "STEREO", stX, row2Y + 43, label (10.0f, true, 0.2f), inkBlack);
    text (g, "MIX", mixX, row2Y + 43, label (10.0f, true, 0.2f), inkBlack);
    text (g, "A / B", abX, row2Y + 43, label (10.0f, true, 0.2f), inkBlack);

    // --- right column: model plate, power
    text (g, "COMPRESSOR", lampX, 110, label (11.5f, true, 0.12f), inkBlack);
    text (g, "TYPE VMC-1", lampX, 124, label (11.5f, true, 0.12f), inkBlack);
    g.setColour (inkBlack);
    g.drawRect (juce::Rectangle<float> (lampX - 38, 132, 76, 15), 1.2f);
    text (g, "VARIABLE-MU", lampX, 139.5f, label (9.0f, true, 0.18f), inkBlack);
    text (g, juce::String (juce::CharPointer_UTF8 ("6BC8 \xc2\xb7 6CG7 \xc2\xb7 6AL5")), lampX, 178, label (8.5f, false, 0.05f), inkBlack);
    text (g, "ON", pwrX, pwrY - 38, label (11.5f, true, 0.1f), inkBlack);
    text (g, "OFF", pwrX, pwrY + 40, label (11.5f, true, 0.1f), inkBlack);
    text (g, "POWER", pwrX, pwrY + 56, label (8.5f, false, 0.2f), inkBlack);
}

void VMC1Editor::renderStatic (juce::Image& bg, float rs)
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
    spec.camera = cam;
    spec.rackSlots = { { 9, 21, 23, 10 }, { 9, 323, 23, 10 }, { 1248, 21, 23, 10 }, { 1248, 323, 23, 10 } };
    spec.holes = { { balX, balY, balU } };
    const auto panel = renderPanel (spec, rs, mask);

    juce::Graphics g (bg);
    g.drawImageAt (panel, 0, 0);
    auto put = [&] (const Sprite& s) { g.drawImageAt (s.img, juce::roundToInt (s.x * rs), juce::roundToInt (s.y * rs)); };

    // rack screws in the ear slots
    for (auto [x, y] : { std::pair { 16.5f, 26.0f }, { 16.5f, 328.0f }, { 1263.5f, 26.0f }, { 1263.5f, 328.0f } })
    {
        RackScrew rsw; rsw.r = 6.2f;
        put (renderPart (rsw, x, y, rsw.r * 1.5f, rs, cam));
    }
    // panel screws (black oxide) and meter screws
    int seed = 0;
    for (auto [x, y] : { std::pair { 60.0f, 24.0f }, { 60.0f, 330.0f }, { 1220.0f, 24.0f }, { 1220.0f, 330.0f },
                         { 597.0f, 28.0f }, { 983.0f, 28.0f }, { 597.0f, 326.0f }, { 983.0f, 326.0f } })
    {
        PanScrew s; s.r = seed < 4 ? 6.5f : 5.6f;
        s.crossAngle = hash01 (seed, 3, 91u) * 1.57f;
        put (renderPart (s, x, y, s.r + 1.0f, rs, cam));
        ++seed;
    }

    // meter bezel (also kept as the overlay inside the window)
    {
        SpriteSpec sp;
        sp.objX = vuX; sp.objY = vuY;
        sp.left = bezel.hw + 3; sp.top = bezel.hh + 3; sp.right = bezel.hw + 8; sp.bottom = bezel.hh + 10;
        sp.maxZ = bezel.maxZ(); sp.scale = rs; sp.camera = cam;
        bezelSprite = renderSdf (sp, [&] (V3 q) { return bezel.dist (q); },
                                 [&] (V3 q, V3 n, V3 v, float sh, float ao) { return bezel.shade (q, n, v, sh, ao); },
                                 [&] (float x, float y) { return bezel.hole (x, y); });
        put (bezelSprite);
    }

    // pilot lamp (cold)
    JewelLamp l; l.u = lampU; l.glow = 0.0f;
    put (renderPart (l, lampX, lampY, l.u * 1.5f, rs, cam));

    // program display window
    {
        WindowBezel wb; wb.hw = 82; wb.hh = 15; wb.frame = 5;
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
void VMC1Editor::showPresetMenu()
{
    juce::PopupMenu menu, userMenu;
    for (int i = 0; i < presets::count; ++i)
        menu.addItem (i + 1, juce::String (i + 1).paddedLeft ('0', 2) + "  " + presets::factory[i].name, true,
                      i == proc.getCurrentProgram() && proc.getPresetDisplayName() == presets::factory[i].name);
    const auto users = VMC1Processor::getUserPresets();
    for (int i = 0; i < users.size(); ++i)
        userMenu.addItem (1000 + i, users[i].getFileNameWithoutExtension(), true, users[i].getFileNameWithoutExtension() == proc.getPresetDisplayName());
    menu.addSeparator();
    menu.addSubMenu ("User", userMenu, users.size() > 0);
    menu.addItem (902, proc.getActiveSlot() == 0 ? "Copy A to B" : "Copy B to A");
    menu.addItem (900, "Save preset...");
    menu.addItem (901, "Open preset folder");

    const auto area = juce::Rectangle<float> (vfdX - 82, vfdY - 15, 164, 30).transformedBy (juce::AffineTransform::scale (getZoom()));
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (area.getSmallestIntegerContainer())),
                        [safe = juce::Component::SafePointer<VMC1Editor> (this), users] (int r)
                        {
                            if (safe == nullptr || r <= 0) return;
                            if (r <= presets::count) safe->proc.loadFactoryProgram (r - 1);
                            else if (r == 902) safe->proc.copyActiveToOther();
                            else if (r >= 1000) safe->proc.loadUserPreset (users[r - 1000]);
                            else if (r == 900) safe->savePresetDialog();
                            else if (r == 901)
                            {
                                const auto dir = VMC1Processor::userPresetFolder();
                                dir.createDirectory();
                                dir.revealToUser();
                            }
                        });
}

void VMC1Editor::savePresetDialog()
{
    const auto dir = VMC1Processor::userPresetFolder();
    dir.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save VMC-1 preset", dir.getChildFile (proc.getPresetDisplayName() + ".vmc1"), "*.vmc1");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<VMC1Editor> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f != juce::File()) safe->proc.saveUserPreset (f);
                          });
}

void VMC1Editor::renderScaleChanged (float rs)
{
    faceUnlit = renderVuFace (vu, rs, false);
    faceLit = renderVuFace (vu, rs, true);
    const auto title = "VU";
    const juce::String sub = "GAIN REDUCTION  dB";
    printVuScale (faceUnlit, vu, rs, "Bahnschrift", title, sub, "n-f.pro  STUDIO");
    printVuScale (faceLit, vu, rs, "Bahnschrift", title, sub, "n-f.pro  STUDIO");
    glass = renderVuGlass (vu, rs);
    JewelLamp l; l.u = lampU; l.glow = 1.0f;
    lampOn = renderPart (l, lampX, lampY, l.u * 1.5f, rs, camera());
    shownLamp = shownBacklight = -1.0f;
}

//==============================================================================
juce::Rectangle<float> VMC1Editor::needleBounds (float defl) const
{
    const float ang = vu.angleFor (defl);
    const auto tip = vu.at (ang, vu.radius + 16.0f), back = vu.at (ang, -20.0f);
    return juce::Rectangle<float> (tip, back).expanded (6.0f).withTrimmedRight (-5.0f).withTrimmedBottom (-6.0f)
               .getIntersection (vu.win);
}

void VMC1Editor::settleForTest (float seconds)
{
    for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f) advanceForTest (1.0f / 60.0f);
}

void VMC1Editor::tick (float dt)
{
    // program line: rebuilt ten times a second, not every frame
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
    static constexpr float silenceAfter = 0.25f;
    if (blocks > 0)
    {
        const float inv = 1.0f / (float) blocks;
        inAvg = m.inAbs.exchange (0.0f) * inv;
        outAvg = m.outAbs.exchange (0.0f) * inv;
        grAvg = m.grDb.exchange (0.0f) * inv;
        idle = 0.0f;
    }
    else if ((idle += dt) > silenceAfter)
        inAvg = outAvg = grAvg = 0.0f;

    const bool on = proc.apvts.getRawParameterValue (params::bypass)->load() < 0.5f;
    // incandescent filaments: fast pilot bulb, slower meter lamps
    lamp += ((on ? 1.0f : 0.0f) - lamp) * (1.0f - std::exp (-dt / (on ? 0.12f : 0.07f)));
    backlight += ((on ? 1.0f : 0.0f) - backlight) * (1.0f - std::exp (-dt / (on ? 0.35f : 0.2f)));
    vfd.brightness = 0.12f + 0.88f * backlight; // the display keeps a faint standby glow

    // VU: mean-rectified level of a -18 dBFS RMS sine = 0 VU
    constexpr float zeroVuMeanAbs = 0.11338f;
    const int mode = juce::roundToInt (proc.apvts.getRawParameterValue (params::meter)->load());
    float target = 0.0f;
    if (on)
    {
        if (mode == 1) target = vu.zeroVu * std::pow (10.0f, -grAvg / 20.0f);
        else target = (mode == 0 ? inAvg : outAvg) / zeroVuMeanAbs * vu.zeroVu;
    }
    needle.step (std::isfinite (target) ? std::min (target, 1.3f) : 0.0f, dt);

    if (std::abs (needle.pos - shownDefl) > 2.0e-4f)
    {
        repaintLogical (needleBounds (shownDefl).getUnion (needleBounds (needle.pos)));
        shownDefl = needle.pos;
    }
    if (std::abs (backlight - shownBacklight) > 0.003f) { shownBacklight = backlight; repaintLogical (vu.win); }
    if (std::abs (lamp - shownLamp) > 0.003f)
    {
        shownLamp = lamp;
        repaintLogical (juce::Rectangle<float> (lampX - 48, lampY - 48, 96, 96));
    }
}

void VMC1Editor::paintLive (juce::Graphics& g, float zoom)
{
    const float rs = renderScale();

    // pilot lamp + halo
    if (lamp > 0.002f)
    {
        g.setOpacity (std::min (1.0f, lamp));
        drawSprite (g, lampOn, zoom, 1.0f);
        g.setOpacity (1.0f);
        const juce::Point<float> c (lampX * zoom, lampY * zoom);
        juce::ColourGradient halo (juce::Colour (0xffff3a20).withAlpha (0.20f * lamp), c, juce::Colour (0x00ff2010), c.translated (44.0f * zoom, 0), true);
        g.setGradientFill (halo);
        g.fillEllipse (juce::Rectangle<float> (88.0f * zoom, 88.0f * zoom).withCentre (c));
    }

    // meter
    juce::Path win;
    win.addRoundedRectangle (vu.win, 6.0f);
    g.saveState();
    g.reduceClipRegion (win, juce::AffineTransform::scale (zoom));
    const auto faceT = juce::AffineTransform::scale (zoom / rs).translated (vu.win.getX() * zoom, vu.win.getY() * zoom);
    g.drawImageTransformed (faceUnlit, faceT);
    if (backlight > 0.002f)
    {
        g.setOpacity (std::min (1.0f, backlight));
        g.drawImageTransformed (faceLit, faceT);
        g.setOpacity (1.0f);
    }
    {
        juce::Graphics::ScopedSaveState s (g);
        g.addTransform (juce::AffineTransform::scale (zoom));
        drawNeedle (g, vu, shownDefl);
    }
    drawSprite (g, bezelSprite, zoom, 1.0f);   // hood, reveal and their shadows on the face
    g.drawImageTransformed (glass, faceT);
    g.restoreState();
}
