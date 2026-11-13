#include "PluginEditor.h"
#include <complex>

using namespace px;

namespace
{
// 7x9 title glyphs, drawn at 2x
const char* const glyphM[] = { "##...##", "###.###", "#######", "##.#.##", "##...##", "##...##", "##...##", "##...##", "##...##" };
const char* const glyphO[] = { ".#####.", "##...##", "##...##", "##...##", "##...##", "##...##", "##...##", "##...##", ".#####." };
const char* const glyphT[] = { "#######", "#######", "..###..", "..###..", "..###..", "..###..", "..###..", "..###..", "..###.." };
const char* const glyphHrows[] = { "##...##", "##...##", "##...##", "##...##", "#######", "##...##", "##...##", "##...##", "##...##" };

struct TitleGlyph { const char* const* rows; int x; bool accent; };
constexpr TitleGlyph title[] = { { glyphM, 8, false }, { glyphO, 25, true }, { glyphT, 42, false }, { glyphHrows, 59, false } };
constexpr int titleY = 5, titleScale = 2, glyphH = 9;

constexpr int panelX = 154, panelY = 67, panelW = 164, panelH = 92;
constexpr int rpX = 158, rpY = 14, rpH = 42;
constexpr int voiceRowY = 59;
constexpr int meterRowY[3] = { 120, 132, 144 };
constexpr int meterBarX = 244, meterSegs = 18;
constexpr int readoutY = 176;
constexpr float dbTop = 12.0f, dbBottom = -30.0f;

constexpr float detune[6] = { 1.0f, 1.13f, 0.89f, 1.21f, 0.83f, 1.07f }; // same as sdsp::ModFx (chorus)
constexpr int flapSeq[4] = { 0, 1, 2, 1 };

float gainToDb (float g) noexcept { return juce::Decibels::gainToDecibels (g, -100.0f); }

uint32_t hash (int x, int y) noexcept
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

float sq (float v) noexcept { return v * v; }
float wrapHalf (float d) noexcept { return d - std::floor (d + 0.5f); }
float smoothstep (float u) noexcept { u = juce::jlimit (0.0f, 1.0f, u); return u * u * (3.0f - 2.0f * u); }
} // namespace

//==============================================================================
void MothEditor::Meter::feed (float norm, float v, float dt, float attack, float release) noexcept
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
MothEditor::MothEditor (MothProcessor& p)
    : PixelEditor (p, W, H, (int) p.apvts.state.getProperty ("uiScale", 3)),
      proc (p),
      lanternHandle (*p.apvts.getParameter (params::rate), *p.apvts.getParameter (params::depth)),
      cMode  (*p.apvts.getParameter (params::mode), "MODE", { "CHORUS", "FLANGE", "PHASE" }, mothpal::glow),
      bypass (*p.apvts.getParameter (params::bypass), "BYP", mothpal::glow),
      voiceRow (*p.apvts.getParameter (params::voices)),
      kRate   (*p.apvts.getParameter (params::rate),     "RATE",  "RATE",     "HZ", mothpal::glow),
      kDepth  (*p.apvts.getParameter (params::depth),    "DEPTH", "DEPTH",    "%",  mothpal::glow),
      kFb     (*p.apvts.getParameter (params::feedback), "FDBK",  "FEEDBACK", "%",  mothpal::glow),
      kSpread (*p.apvts.getParameter (params::spread),   "SPRD",  "SPREAD",   "%",  mothpal::glow),
      kMix    (*p.apvts.getParameter (params::mix),      "MIX",   "MIX",      "%",  mothpal::glow),
      kOut    (*p.apvts.getParameter (params::output),   "OUT",   "OUTPUT",   "DB", mothpal::glow)
{
    lanternHandle.bounds = { pivotX - 24, pivotY + chainLen - 10, 48, 48 };
    presetSel.bounds     = { 172, 3, 128, 7 };
    cMode.bounds         = { 158, 71, cMode.getPreferredWidth(), 7 };
    cMode.hot = mothpal::hot;
    cMode.dim = mothpal::dim;
    bypass.bounds   = { 294, 73, 22, 5 };
    voiceRow.bounds = { 158, voiceRowY, 158, 6 };

    px::Knob* row1[] = { &kRate, &kDepth, &kFb, &kSpread, &kMix };
    for (int i = 0; i < 5; ++i) row1[i]->bounds = { 157 + i * 32, 81, 32, 32 };
    kOut.bounds = { 173, 115, 32, 32 };
    for (auto* k : { &kRate, &kDepth, &kFb, &kSpread, &kMix, &kOut })
    {
        k->hot = mothpal::hot;
        k->unlit = mothpal::dim;
    }

    presetSel.accent = mothpal::glow;
    presetSel.getText = [this] { return proc.getProgramName (proc.getCurrentProgram()) + (proc.isPresetModified() ? "*" : ""); };
    presetSel.onStep = [this] (int dir) { proc.setCurrentProgram ((proc.getCurrentProgram() + dir + presets::count) % presets::count); };
    presetSel.onClick = [this] { showPresetMenu(); };

    for (auto* w : allWidgets())
        addWidget (*w);

    auto& ap = p.apvts;
    rateHz = ap.getRawParameterValue (params::rate)->load();
    depth  = ap.getRawParameterValue (params::depth)->load() * 0.01f;
    fbk    = ap.getRawParameterValue (params::feedback)->load() * 0.01f;
    spread = ap.getRawParameterValue (params::spread)->load() * 0.01f;
    mixAmt = ap.getRawParameterValue (params::mix)->load() * 0.01f;
    const int nv = juce::roundToInt (ap.getRawParameterValue (params::voices)->load());
    for (int v = 0; v < MothMeters::voices; ++v)
    {
        moths[(size_t) v].phase = p.meters.phase[(size_t) v].load();
        moths[(size_t) v].alpha = v < nv ? 1.0f : 0.0f;
        moths[(size_t) v].flap = (float) v * 1.3f;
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

MothEditor::~MothEditor()
{
    if (splash.isActive()) proc.splashSound.stop();
}

std::array<px::Widget*, 11> MothEditor::allWidgets()
{
    return { &lanternHandle, &presetSel, &cMode, &bypass, &voiceRow, &kRate, &kDepth, &kFb, &kSpread, &kMix, &kOut };
}

void MothEditor::showPresetMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("PRESETS");
    for (int i = 0; i < presets::count; ++i)
        menu.addItem (i + 1, presets::factory[i].name, true, i == proc.getCurrentProgram());

    const auto sb = presetSel.bounds * getPixelScale();
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (sb)),
                        [safe = juce::Component::SafePointer<MothEditor> (this)] (int result)
                        {
                            if (safe != nullptr && result > 0)
                            {
                                safe->proc.setCurrentProgram (result - 1);
                                safe->presetSel.flashNow();
                            }
                        });
}

void MothEditor::advanceForTest (float seconds)
{
    constexpr float dt = 1.0f / 60.0f;
    for (float t = 0.0f; t < seconds; t += dt)
    {
        time += dt;
        for (auto* w : allWidgets()) w->update (dt);
        tick (dt);
        if (splash.isActive()) splash.update (dt);
    }
}

float MothEditor::rnd() noexcept
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return (float) (rngState >> 8) * (1.0f / 16777216.0f);
}

//==============================================================================
void MothEditor::burst (float x, float y)
{
    int n = 14;
    for (auto& pt : particles)
        if (pt.life <= 0.0f && n > 0)
        {
            --n;
            pt.kind = 0;
            pt.x = x + (rnd() - 0.5f) * 4.0f;
            pt.y = y - 2.0f;
            pt.vx = (rnd() - 0.5f) * 44.0f;
            pt.vy = -15.0f - rnd() * 45.0f;
            pt.maxLife = pt.life = 0.5f + rnd() * 0.7f;
        }
    for (auto& a : ash)
        if (a.life <= 0.0f)
        {
            a.x = x + (rnd() - 0.5f) * 8.0f;
            a.y = y + 12.0f;
            a.vy = 0.0f;
            a.sway = rnd() * 6.0f;
            a.life = 25.0f;
            a.landed = false;
            break;
        }
}

void MothEditor::updateMoths (float dt)
{
    const int mode = cMode.getIndex();
    const int nv = juce::roundToInt (proc.apvts.getRawParameterValue (params::voices)->load());
    const float f = std::abs (fbk);

    auto orbit = [&] (int v, float phase, float& x, float& y, float& z)
    {
        const float spiral = 1.0f - 0.5f * f * f - 0.22f * f * f * f * (0.5f + 0.5f * std::sin (time * 2.3f + (float) v * 1.7f));
        const float rv = (10.0f + 52.0f * depth) * spiral * (mode == 0 ? 0.72f + 0.1f * (float) v : 1.0f);
        const float ry = rv * (0.16f + 0.42f * spread);
        const float a = juce::MathConstants<float>::twoPi * phase;
        float dx = rv * std::sin (a), dy = ry * std::cos (a);
        z = std::cos (a);
        if (mode == 0)
        {
            // chorus: every orbit tilted its own way (more with spread), the moths flutter
            const float tilt = spread * 0.35f * (v % 2 == 1 ? 1.0f : -1.0f) * (1.0f + 0.3f * (float) v / 5.0f);
            const float c = std::cos (tilt), s = std::sin (tilt);
            const float rx2 = dx * c - dy * s, ry2 = dx * s + dy * c;
            dx = rx2;
            dy = ry2 + std::sin (time * 6.1f + (float) v * 2.3f) * 1.5f;
        }
        x = flameX + dx;
        y = flameY + dy;
    };

    for (int v = 0; v < MothMeters::voices; ++v)
    {
        auto& m = moths[(size_t) v];

        // the angle follows the DSP's LFO phase; between audio blocks it is predicted from the rate
        m.phase += rateHz * (mode == 0 ? detune[v] : 1.0f) * dt;
        const float dsp = proc.meters.phase[(size_t) v].load (std::memory_order_relaxed);
        if (dsp != m.lastDsp) { m.lastDsp = dsp; m.stale = 0.0f; }
        else m.stale += dt;
        if (m.stale < 0.25f) m.phase += wrapHalf (dsp - m.phase) * ease (dt, 6.0f);
        m.phase -= std::floor (m.phase);

        m.alpha += ((v < nv ? 1.0f : 0.0f) - m.alpha) * ease (dt, 3.5f);
        m.flap += dt * (9.0f + 3.0f * std::min (rateHz, 6.0f)) * (m.fate == Fate::diving ? 2.0f : 1.0f);
        m.t += dt;

        float ox, oy, oz;
        orbit (v, m.phase, ox, oy, oz);

        switch (m.fate)
        {
            case Fate::orbit:
            {
                m.x = ox; m.y = oy; m.z = oz;
                const float p = 0.7f * sq (juce::jlimit (0.0f, 1.0f, (f - 0.55f) / 0.4f)) * (0.35f + 0.65f * std::min (1.0f, loop * 4.0f));
                if (m.alpha > 0.6f && ! bypass.isOn() && rnd() < p * dt)
                {
                    m.fate = Fate::diving; m.t = 0.0f; m.fromX = m.x; m.fromY = m.y;
                }
                break;
            }
            case Fate::diving:
            {
                const float u = std::min (1.0f, m.t / 0.8f);
                const float k = std::pow (u, 1.5f);
                m.x = m.fromX + (flameX - m.fromX) * k + (1.0f - u) * 8.0f * std::sin (m.t * 14.0f);
                m.y = m.fromY + (flameY - 2.0f - m.fromY) * k + (1.0f - u) * 4.0f * std::cos (m.t * 14.0f);
                m.z = 1.0f;
                if (u >= 1.0f)
                {
                    burst (flameX, flameY);
                    flare = 1.0f;
                    m.fate = Fate::dead; m.t = -(rnd() * 0.8f);
                }
                break;
            }
            case Fate::dead:
                if (m.t > 1.4f)
                {
                    m.fate = Fate::returning; m.t = 0.0f;
                    m.fromX = rnd() < 0.5f ? -6.0f : (float) stageW + 6.0f;
                    m.fromY = 20.0f + rnd() * 90.0f;
                }
                break;
            case Fate::returning:
            {
                const float u = smoothstep (m.t / 1.2f);
                m.x = m.fromX + (ox - m.fromX) * u;
                m.y = m.fromY + (oy - m.fromY) * u;
                m.z = oz;
                if (m.t >= 1.2f) m.fate = Fate::orbit;
                break;
            }
        }

        m.trailPos = (m.trailPos + 1) % (int) m.trail.size();
        m.trail[(size_t) m.trailPos] = { m.x, m.y };
    }
}

void MothEditor::tick (float dt)
{
    auto& ap = proc.apvts;
    rateHz += (ap.getRawParameterValue (params::rate)->load() - rateHz) * ease (dt, 14.0f);
    depth  += (ap.getRawParameterValue (params::depth)->load() * 0.01f - depth) * ease (dt, 10.0f);
    fbk    += (ap.getRawParameterValue (params::feedback)->load() * 0.01f - fbk) * ease (dt, 10.0f);
    spread += (ap.getRawParameterValue (params::spread)->load() * 0.01f - spread) * ease (dt, 10.0f);
    mixAmt += (ap.getRawParameterValue (params::mix)->load() * 0.01f - mixAmt) * ease (dt, 10.0f);
    flare = std::max (0.0f, flare - dt * 2.5f);
    const bool bypassed = bypass.isOn();

    // --- audio
    const float inLin  = proc.meters.inPeak.exchange (0.0f);
    const float outLin = proc.meters.outPeak.exchange (0.0f);
    const float wetLin = proc.meters.wetPeak.exchange (0.0f);
    const float inDb = gainToDb (inLin), outDb = gainToDb (outLin), wetDb = gainToDb (wetLin);
    mIn.feed ((inDb + 60.0f) / 60.0f, inDb, dt, 60.0f, 7.0f);
    mWet.feed ((wetDb + 60.0f) / 60.0f, wetDb, dt, 60.0f, 7.0f);
    mOut.feed ((outDb + 60.0f) / 60.0f, outDb, dt, 60.0f, 7.0f);
    auto follow = [dt] (float& v, float target, float up, float down) { v += (target - v) * ease (dt, target > v ? up : down); };
    follow (inLevel,  juce::jlimit (0.0f, 1.0f, (inDb + 48.0f) / 48.0f), 30.0f, 5.0f);
    follow (wetLevel, juce::jlimit (0.0f, 1.0f, (wetDb + 48.0f) / 48.0f) * (bypassed ? 0.0f : mixAmt * 0.6f + 0.4f), 20.0f, 3.0f);
    follow (outLevel, juce::jlimit (0.0f, 1.0f, (outDb + 48.0f) / 48.0f), 30.0f, 4.0f);
    follow (loop, proc.meters.loop.load (std::memory_order_relaxed), 20.0f, 3.0f);

    // --- lantern pendulum: dragging pushes it, a faint draught keeps it alive
    swingVel += lanternHandle.takePush() * 0.03f;
    const float draught = 0.025f * std::sin (time * 0.43f) + 0.012f * std::sin (time * 1.31f);
    swingVel += (-9.0f * (swing - draught) - 1.6f * swingVel) * dt;
    swing = juce::jlimit (-0.6f, 0.6f, swing + swingVel * dt);
    const float L = (float) chainLen + 17.0f;
    flameX = (float) pivotX + std::sin (swing) * L;
    flameY = (float) pivotY + std::cos (swing) * L;

    updateMoths (dt);

    // --- particles: sparks rise and cool, wing dust drifts down in the light
    dustAcc += dt * (0.4f + 5.0f * wetLevel);
    while (dustAcc >= 1.0f)
    {
        dustAcc -= 1.0f;
        const auto& m = moths[(size_t) (rnd() * 5.99f)];
        if (m.alpha < 0.5f || m.fate == Fate::dead) continue;
        for (auto& pt : particles)
            if (pt.life <= 0.0f)
            {
                pt.kind = 1; pt.x = m.x; pt.y = m.y + 1.0f;
                pt.vx = (rnd() - 0.5f) * 4.0f; pt.vy = 3.0f + rnd() * 6.0f;
                pt.maxLife = pt.life = 1.5f + rnd() * 1.5f;
                break;
            }
    }
    for (auto& pt : particles)
        if (pt.life > 0.0f)
        {
            pt.life -= dt;
            if (pt.kind == 0) { pt.vy += 25.0f * dt; pt.vx *= 1.0f - dt * 1.5f; }
            pt.x += pt.vx * dt;
            pt.y += pt.vy * dt;
            if (pt.y >= (float) groundY) pt.life = 0.0f;
        }
    for (auto& a : ash)
        if (a.life > 0.0f)
        {
            a.life -= dt;
            if (a.landed) continue;
            a.vy = std::min (22.0f, a.vy + 40.0f * dt);
            a.y += a.vy * dt;
            a.x += std::sin (time * 3.0f + a.sway) * 6.0f * dt;
            if (a.y >= (float) (groundY - 2)) { a.y = (float) (groundY - 2); a.landed = true; }
        }

    // --- response of the running DSP: H = (1 - mix) + mix * W / (1 - fb W)
    {
        using C = std::complex<float>;
        const int mode = proc.meters.mode.load (std::memory_order_relaxed);
        const float fs = proc.getSampleRate() > 0.0 ? (float) proc.getSampleRate() : 48000.0f;
        const float m = bypassed ? 0.0f : mixAmt;
        float wv[6], dv[6], gv[6], av[6];
        for (int v = 0; v < 6; ++v)
        {
            wv[v] = proc.meters.weight[(size_t) v].load (std::memory_order_relaxed);
            dv[v] = proc.meters.mod[(size_t) v].load (std::memory_order_relaxed) * 0.001f * fs;
            gv[v] = proc.meters.gain[(size_t) v].load (std::memory_order_relaxed);
            const float t = std::tan (juce::MathConstants<float>::pi * juce::jlimit (10.0f, 0.49f * fs, proc.meters.mod[(size_t) v].load()) / fs);
            av[v] = (t - 1.0f) / (t + 1.0f);
        }
        const int sub = mode == 0 ? 6 : 2;
        for (int i = 0; i < respW; ++i)
        {
            float acc = 0.0f;
            for (int s = 0; s < sub; ++s)
            {
                const float hz = 20.0f * std::pow (1000.0f, ((float) i + (float) s / (float) sub) / (float) (respW - 1));
                const float w = juce::MathConstants<float>::twoPi * std::min (hz, 0.49f * fs) / fs;
                C Wt (0.0f, 0.0f);
                if (mode == 2)
                {
                    Wt = 1.0f;
                    const C z1 = std::polar (1.0f, -w);
                    for (int v = 0; v < 6; ++v)
                    {
                        if (gv[v] < 1.0e-3f) continue;
                        const C A = (av[v] + z1) / (1.0f + av[v] * z1);
                        Wt *= gv[v] * A * A + (1.0f - gv[v]);
                    }
                }
                else
                    for (int v = 0; v < 6; ++v)
                        if (wv[v] != 0.0f) Wt += wv[v] * std::polar (1.0f, -w * dv[v]);
                const C Hc = (1.0f - m) + m * Wt / (1.0f - fbk * Wt);
                acc += std::norm (Hc);
            }
            const float db = 10.0f * std::log10 (std::max (1.0e-6f, acc / (float) sub));
            respDb[(size_t) i] += (db - respDb[(size_t) i]) * ease (dt, 25.0f);
        }
    }
}

//==============================================================================
void MothEditor::paintScene (Canvas& c)
{
    c.clear (pal::voidC);
    drawBackdrop (c);
    drawRings (c);
    drawMoths (c, true);
    drawLantern (c);
    drawMoths (c, false);
    drawParticles (c);
    drawTitle (c);

    drawPanel (c);
    drawResponse (c);
    drawMeters (c);
}

void MothEditor::paintOverlay (Canvas& c)
{
    std::string txt;
    RGB col = pal::bone;
    if (auto* w = getActiveWidget())
        txt = w->getReadout().toUpperCase().toStdString();
    if (txt.empty())
    {
        txt = bypass.isOn() ? "BYPASSED" : "DRAG THE LANTERN: X RATE  Y DEPTH";
        col = pal::smoke;
    }
    font::drawRight (c, W - 4, readoutY, txt, col);

    // signature
    font::drawText (c, 4, readoutY, "BY N-", pal::smoke);
    font::drawText (c, 4 + 5 * 4, readoutY, "F", pal::blood);
    font::drawText (c, 4 + 6 * 4, readoutY, ".PRO", pal::smoke);
}

void MothEditor::drawBackdrop (Canvas& c)
{
    const float R = 34.0f + 40.0f * wetLevel + 10.0f * flare + 6.0f * inLevel;
    const float intensity = 0.45f + 0.55f * std::max (inLevel, flare);
    for (int y = 0; y < groundY; ++y)
        for (int x = 0; x < stageW; ++x)
        {
            RGB col = mix (0x07070a, 0x0c0c10, (float) y / (float) groundY);
            const auto h = hash (x, y);
            if (y < 120 && h % 911u == 0u)
                col = (h >> 12) % 3u == 0u && std::sin (time * 1.7f + (float) (h % 97u)) > 0.6f ? (RGB) 0x3a3c44 : (RGB) 0x22232a;
            // the lantern's light, dithered in two tiers
            const float d = std::hypot ((float) x - flameX, ((float) y - flameY) * 1.1f) / R;
            if (d < 1.0f)
            {
                const float l = sq (1.0f - d) * intensity;
                if (Canvas::bayer (x, y, l * 1.7f)) col = mothpal::deep;
                if (Canvas::bayer (x, y, l * l * 1.6f)) col = mix (mothpal::deep, mothpal::dim, 0.55f);
                if (Canvas::bayer (x, y, l * l * l * 1.4f)) col = mix (mothpal::dim, mothpal::glow, 0.18f);
            }
            c.set (x, y, col);
        }

    // dead branch the lantern hangs from (lit from below near the lantern)
    auto branchCol = [&] (int x, int y, bool under)
    {
        const float l = std::max (0.0f, 1.0f - std::hypot ((float) x - flameX, (float) y - flameY) / (R * 1.3f));
        return under ? mix (0x15141a, mothpal::dim, l * intensity * 0.8f) : (RGB) 0x121117;
    };
    struct Seg { int x0, y0, x1, y1, thick; };
    constexpr Seg segs[] = { { stageW, 9, 128, 12, 3 }, { 128, 12, 106, 15, 3 }, { 106, 15, pivotX - 6, 16, 2 },
                             { 126, 12, 134, 4, 1 }, { 112, 14, 108, 7, 1 }, { 108, 7, 103, 5, 1 }, { 140, 10, 149, 15, 1 } };
    for (const auto& s : segs)
        for (int t = 0; t < s.thick; ++t)
        {
            const int n = std::max (std::abs (s.x1 - s.x0), std::abs (s.y1 - s.y0));
            for (int i = 0; i <= n; ++i)
            {
                const int x = s.x0 + (s.x1 - s.x0) * i / std::max (1, n), y = s.y0 + (s.y1 - s.y0) * i / std::max (1, n) + t;
                c.set (x, y, branchCol (x, y, t == s.thick - 1 && s.thick > 1));
            }
        }

    // ground with grass, lit near the lantern
    for (int y = groundY; y < H; ++y)
        for (int x = 0; x < stageW; ++x)
        {
            const auto h = hash (x, y);
            c.set (x, y, y == groundY ? (RGB) 0x121216 : (h % 7u == 0u ? (RGB) 0x0e0e12 : (RGB) 0x09090b));
        }
    for (int x = 0; x < stageW; ++x)
    {
        const auto h = hash (x, 999);
        const int bh = (int) (h % 5u);
        const float l = std::max (0.0f, 1.0f - std::abs ((float) x - flameX) / (R * 1.6f)) * intensity;
        for (int k = 0; k < bh; ++k)
            c.set (x + ((h >> 8) % 3u == 0u && k > 1 ? 1 : 0), groundY - 1 - k, mix (0x101115, mothpal::dim, l * (0.4f + 0.15f * (float) k)));
    }
}

void MothEditor::drawRings (Canvas& c)
{
    // PHASE: the allpass frequencies of the voices as rings of light around the lantern (low = small, high = wide)
    if (cMode.getIndex() != 2 || proc.meters.mode.load (std::memory_order_relaxed) != 2) return;
    const float ratio = 0.16f + 0.42f * spread;
    for (int v = 0; v < MothMeters::voices; ++v)
    {
        const float a = moths[(size_t) v].alpha;
        if (a < 0.05f) continue;
        const float hz = proc.meters.mod[(size_t) v].load (std::memory_order_relaxed);
        const float r = 8.0f + (8.0f + 40.0f * depth) * juce::jlimit (0.0f, 1.0f, std::log2 (std::max (hz, 1.0f) / sdsp::ModFx::fLo) / 6.5f);
        const int steps = (int) (r * 6.5f);
        for (int k = 0; k < steps; ++k)
        {
            const float ang = juce::MathConstants<float>::twoPi * (float) k / (float) steps;
            const int x = (int) std::lround (flameX + r * std::sin (ang)), y = (int) std::lround (flameY + r * ratio * std::cos (ang));
            if (x < 0 || x >= stageW) continue;
            if (Canvas::bayer (x, y, 0.3f * a)) c.set (x, y, mix (mothpal::dim, mothpal::glow, 0.15f + 0.25f * wetLevel));
        }
    }
}

void MothEditor::drawMoth (Canvas& c, int cx, int cy, int frame, RGB wing, RGB body, float alpha, bool mirror)
{
    const auto* rows = mothsprite::frames[frame];
    for (int j = 0; j < 5; ++j)
        for (int i = 0; rows[j][i] != 0; ++i)
        {
            const char ch = rows[j][mirror ? 6 - i : i];
            if (ch == '.') continue;
            const int x = cx - 3 + i, y = cy - 2 + j;
            if (x < 0 || x >= stageW || y >= groundY + 1) continue;
            if (alpha < 0.999f && ! Canvas::bayer (x, y, alpha)) continue;
            c.set (x, y, ch == 'b' ? body : wing);
        }
}

void MothEditor::drawMoths (Canvas& c, bool behind)
{
    const int mode = cMode.getIndex();
    const float R = 34.0f + 40.0f * wetLevel + 10.0f * flare + 6.0f * inLevel;
    const float f = std::abs (fbk);
    for (int v = 0; v < MothMeters::voices; ++v)
    {
        const auto& m = moths[(size_t) v];
        if (m.alpha < 0.03f || m.fate == Fate::dead) continue;
        if ((m.z < 0.0f) != behind) continue;
        float alpha = m.alpha;
        if (m.fate == Fate::returning) alpha *= smoothstep (m.t / 1.2f);

        const float light = juce::jlimit (0.0f, 1.0f, 1.0f - std::hypot (m.x - flameX, m.y - flameY) / (R * 1.5f));
        const float depthDim = behind ? 0.7f : 1.0f;
        RGB wing = mix (behind ? (RGB) 0x37343f : (RGB) 0x4c4858, mothpal::glow, (0.15f + 0.75f * light) * depthDim);
        RGB body = mix (behind ? (RGB) 0x4a4652 : (RGB) 0x6e6876, mothpal::hot, (0.25f + 0.65f * light) * depthDim);
        if (m.fate == Fate::diving)
        {
            const float u = std::min (1.0f, m.t / 0.8f);
            wing = mix (wing, mothpal::hot, u * u);
            body = mix (body, pal::bone, u);
        }

        // FLANGE: jet trails, longer with more feedback
        if (mode == 1 || m.fate == Fate::diving)
        {
            const int len = 3 + (int) (8.0f * f);
            const int n = (int) m.trail.size();
            for (int k = 1; k <= std::min (len, n - 1); ++k)
            {
                const auto& p = m.trail[(size_t) ((m.trailPos - k + n) % n)];
                const int x = (int) std::lround (p.x), y = (int) std::lround (p.y);
                if (x < 0 || x >= stageW) continue;
                if (Canvas::bayer (x, y, alpha * 0.7f * (1.0f - (float) k / (float) (len + 1))))
                    c.set (x, y, mix (mothpal::deep, mothpal::glow, 0.25f + 0.5f * light));
            }
        }

        const int frame = flapSeq[(int) std::floor (m.flap) & 3];
        drawMoth (c, (int) std::lround (m.x), (int) std::lround (m.y), frame, wing, body, alpha);
    }
}

void MothEditor::drawLantern (Canvas& c)
{
    const int hx = (int) std::lround (flameX), fy = (int) std::lround (flameY);
    const int hy = fy - 17; // top of the cap
    const float glowHover = lanternHandle.getGlow();
    const float lit = 0.45f + 0.55f * std::max (inLevel, flare);

    // chain
    {
        const int n = std::max (std::abs (hx - pivotX), std::abs (hy - 2 - pivotY));
        for (int i = 0; i <= n; ++i)
        {
            const int x = pivotX + (hx - pivotX) * i / std::max (1, n), y = pivotY + (hy - 2 - pivotY) * i / std::max (1, n);
            c.set (x, y, i % 2 == 0 ? (RGB) 0x2a2832 : (RGB) 0x18171d);
        }
    }
    // ring
    c.set (hx, hy - 2, pal::ash); c.set (hx - 1, hy - 1, pal::ash); c.set (hx + 1, hy - 1, pal::ash); c.set (hx, hy, 0x18171d);

    const RGB frameCol = mix (mix (pal::iron, mothpal::dim, 0.35f * lit), mothpal::glow, 0.45f * glowHover);
    // cap
    constexpr int capHalf[4] = { 2, 4, 6, 8 };
    for (int r = 0; r < 4; ++r)
        for (int dx = -capHalf[r]; dx <= capHalf[r]; ++dx)
        {
            RGB col = mix (pal::iron, pal::ash, (float) r / 4.0f);
            if (dx == -capHalf[r] || dx == capHalf[r]) col = 0x121117;
            if (r == 3) col = mix (col, mothpal::dim, 0.5f * lit);
            c.set (hx + dx, hy + 1 + r, col);
        }
    // glass
    const float hF = 3.0f + 6.0f * inLevel + 3.0f * flare + 0.8f * std::sin (time * 11.0f) * std::sin (time * 4.3f);
    for (int y = hy + 5; y <= hy + 22; ++y)
        for (int dx = -7; dx <= 7; ++dx)
        {
            const int x = hx + dx;
            RGB col;
            if (dx == -7 || dx == 7 || y == hy + 5 || y == hy + 22) col = frameCol;
            else
            {
                const float g = juce::jlimit (0.0f, 1.0f, 1.0f - std::hypot ((float) dx, (float) (y - fy) * 0.8f) / 11.0f) * lit;
                col = 0x0b1313;
                if (Canvas::bayer (x, y, g * 1.4f)) col = mix (mothpal::deep, mothpal::dim, 0.8f);
                if (Canvas::bayer (x, y, g * g * 1.3f)) col = mix (mothpal::dim, mothpal::glow, 0.35f);
                if (dx == -5 && y > hy + 7 && y < hy + 19) col = mix (col, mothpal::glow, 0.25f); // glint
            }
            c.set (x, y, col);
        }
    // flame (teardrop) and wick
    c.set (hx, fy + 3, 0x201c1c);
    c.set (hx, fy + 4, 0x2a2626);
    const int top = (int) std::ceil (hF);
    for (int dy = -top; dy <= 2; ++dy)
        for (int dx = -3; dx <= 3; ++dx)
        {
            float r;
            if (dy >= 0) r = std::hypot ((float) dx, (float) dy) / 2.3f;
            else
            {
                const float wv = 2.3f * std::pow (std::max (0.0f, 1.0f + (float) dy / hF), 0.8f);
                r = wv > 0.01f ? std::abs ((float) dx) / wv : 2.0f;
            }
            if (r >= 1.0f) continue;
            const RGB col = r < 0.45f && dy > -top + 1 ? mothpal::hot : mix (mothpal::glow, mothpal::hot, 0.3f * flare);
            c.set (hx + dx, fy + dy, col);
        }
    // base
    constexpr int baseHalf[4] = { 8, 8, 7, 5 };
    for (int r = 0; r < 4; ++r)
        for (int dx = -baseHalf[r]; dx <= baseHalf[r]; ++dx)
        {
            RGB col = r == 0 ? mix (pal::iron, mothpal::dim, 0.6f * lit) : mix (pal::iron, (RGB) 0x101015, (float) r / 3.0f);
            if (r == 0) col = mix (col, mothpal::glow, 0.4f * glowHover);
            c.set (hx + dx, hy + 23 + r, col);
        }
}

void MothEditor::drawParticles (Canvas& c)
{
    for (const auto& pt : particles)
    {
        if (pt.life <= 0.0f) continue;
        const int x = (int) std::lround (pt.x), y = (int) std::lround (pt.y);
        if (x < 0 || x >= stageW || y < 0 || y >= groundY) continue;
        const float u = pt.life / pt.maxLife; // 1 -> 0
        if (pt.kind == 0)
            c.set (x, y, u > 0.6f ? mothpal::hot : u > 0.3f ? mothpal::glow : mix (pal::ash, mothpal::dim, u * 2.0f));
        else if (Canvas::bayer (x, y, std::min (1.0f, u * 1.5f) * 0.8f))
            c.set (x, y, mix (pal::smoke, mothpal::glow, 0.3f));
    }
    for (const auto& a : ash)
    {
        if (a.life <= 0.0f) continue;
        const float fade = std::min (1.0f, a.life / 4.0f);
        drawMoth (c, (int) std::lround (a.x), (int) std::lround (a.y), a.landed ? 1 : 2, 0x2b2930, 0x3d3a42, fade);
    }
}

void MothEditor::drawTitle (Canvas& c)
{
    const float lit = 0.6f + 0.4f * std::max (inLevel, flare);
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
                        const RGB col = g.accent ? mix (mix (mothpal::dim, mothpal::hot, lit), mothpal::glow, down)
                                                 : mix (pal::bone, pal::smoke, down * 0.6f);
                        c.set (bx + sx, by + sy, col);
                    }
                if (j + 1 >= glyphH || g.rows[j + 1][i] != '#')
                    for (int s = 0; s < titleScale; ++s) c.set (bx + s + 1, by + titleScale, g.accent ? mothpal::deep : (RGB) 0x15141a);
            }
    font::drawText (c, 8, 26, "CHORUS FLANGE PHASE", pal::smoke);
}

//==============================================================================
void MothEditor::drawPanel (Canvas& c)
{
    const int x = panelX, y = panelY, w = panelW, h = panelH;
    c.fillRect (x + 1, y + 1, w - 2, h - 2, pal::ink);
    const RGB border = mix (pal::iron, mothpal::dim, 0.25f + 0.5f * wetLevel);
    c.hline (x + 1, x + w - 2, y, border);
    c.hline (x + 1, x + w - 2, y + h - 1, border);
    c.vline (x, y + 1, y + h - 2, border);
    c.vline (x + w - 1, y + 1, y + h - 2, border);
    c.hline (x + 2, x + w - 3, y + 1, 0x17161d);
    for (int i = x + 2; i < x + w - 2; ++i) c.dither (i, 79, pal::ash, 0.5f);
}

void MothEditor::drawResponse (Canvas& c)
{
    const int x0 = rpX, y0 = rpY, w = respW, h = rpH;
    c.fillRect (x0, y0, w, h, 0x08080a);
    c.rect (x0 - 1, y0 - 1, w + 2, h + 2, mix (pal::iron, mothpal::dim, 0.3f + 0.5f * wetLevel));
    auto yOf = [&] (float db) { return y0 + (int) std::lround ((dbTop - db) / (dbTop - dbBottom) * (float) (h - 1)); };

    // grid: 0 dB, 100 Hz / 1 kHz / 10 kHz
    const int y0db = yOf (0.0f);
    for (int i = x0; i < x0 + w; ++i) c.dither (i, y0db, pal::ash, 0.4f);
    for (float hz : { 100.0f, 1000.0f, 10000.0f })
    {
        const int gx = x0 + (int) std::lround (std::log (hz / 20.0f) / std::log (1000.0f) * (float) (w - 1));
        for (int j = y0; j < y0 + h; ++j) c.dither (gx, j, pal::iron, 0.5f);
    }
    font::drawText (c, x0 + 2, y0 + 2, "RESPONSE", pal::ash);

    int prev = yOf (respDb[0]);
    for (int i = 0; i < w; ++i)
    {
        const int y = juce::jlimit (y0, y0 + h - 1, yOf (respDb[(size_t) i]));
        for (int j = y + 1; j < y0 + h; ++j)
            if (Canvas::bayer (x0 + i, j, 0.35f * (1.0f - (float) (j - y) / (float) h))) c.set (x0 + i, j, mothpal::deep);
        const RGB col = respDb[(size_t) i] > 0.5f ? mothpal::hot : mothpal::glow;
        if (i > 0) c.vline (x0 + i, std::min (prev, y), std::max (prev, y), col);
        else c.set (x0, y, col);
        prev = y;
    }
}

void MothEditor::drawMeters (Canvas& c)
{
    const Meter* ms[3] = { &mIn, &mWet, &mOut };
    const char* labels[3] = { "IN", "WET", "OUT" };
    for (int m = 0; m < 3; ++m)
    {
        const int y = meterRowY[m];
        const Meter& mt = *ms[m];
        font::drawText (c, 224, y, labels[m], pal::smoke);
        const int peakSeg = (int) std::lround (mt.peak * meterSegs) - 1;
        for (int s = 0; s < meterSegs; ++s)
        {
            const float pos = (float) (s + 1) / (float) meterSegs;
            RGB col = m == 1 ? mix (mothpal::dim, mothpal::hot, pos) : (pos > 0.9f ? mothpal::hot : mix (pal::smoke, pal::bone, pos));
            if (pos > mt.shown + 0.001f) col = 0x141218;
            if (s == peakSeg && mt.peak > 0.02f) col = pal::bone;
            c.fillRect (meterBarX + s * 3, y, 2, 5, col);
        }
        const juce::String txt = mt.value <= -99.0f ? juce::String ("-INF") : juce::String (juce::roundToInt (mt.value));
        font::drawRight (c, panelX + panelW - 3, y, txt.toStdString(), pal::smoke);
    }
}
