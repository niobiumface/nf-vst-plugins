#include "PluginEditor.h"

using namespace px;

namespace
{
// 7x9 title glyphs, drawn at 2x
const char* const glyphR[] = { "######.", "##...##", "##...##", "##...##", "######.", "##.##..", "##..##.", "##...##", "##...##" };
const char* const glyphO[] = { ".#####.", "##...##", "##...##", "##...##", "##...##", "##...##", "##...##", "##...##", ".#####." };
const char* const glyphT[] = { "#######", "#######", "..###..", "..###..", "..###..", "..###..", "..###..", "..###..", "..###.." };

struct TitleGlyph { const char* const* rows; int x; bool accent; };
constexpr TitleGlyph title[] = { { glyphR, 8, false }, { glyphO, 25, false }, { glyphT, 42, true } };
constexpr int titleY = 5, titleScale = 2, glyphH = 9;

constexpr int panelX = 154, panelY = 67, panelW = 164, panelH = 92;
constexpr int scX = 158, scY = 14, scH = 42;
constexpr int bitsRowY = 60;
constexpr int meterRowY[3] = { 120, 132, 144 };
constexpr int meterBarX = 244, meterSegs = 18;
constexpr int readoutY = 176;

// bone ramp, dark -> light
constexpr RGB boneRamp[8] = { 0x141217, 0x27232a, 0x3c3639, 0x58504d, 0x786d65, 0x998d7e, 0xbab09b, 0xdcd3bf };

float gainToDb (float g) noexcept { return juce::Decibels::gainToDecibels (g, -100.0f); }

uint32_t hash (int x, int y) noexcept
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

float sq (float v) noexcept { return v * v; }

float segDist (float px_, float py, float ax, float ay, float bx, float by) noexcept
{
    const float dx = bx - ax, dy = by - ay;
    const float t = juce::jlimit (0.0f, 1.0f, ((px_ - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy));
    return std::hypot (px_ - (ax + t * dx), py - (ay + t * dy));
}

/** Pixel block size for a bit depth: >= 12 bit = 1 (intact), 8 bit = 3, 4 bit = 5, 1 bit = 7. */
int blockForBits (float b) noexcept
{
    return juce::jlimit (1, 12, (int) std::lround (std::exp2 ((14.0f - b) / 4.5f)));
}

/** Horizontal stretch of the blocks for a decimation rate (1 = off / >= 22 kHz). */
float stretchForRate (float hz) noexcept
{
    if (params::rateOff (hz) || hz >= 22050.0f) return 1.0f;
    return 1.0f + std::log2 (22050.0f / hz) * 0.6f;
}
} // namespace

//==============================================================================
void RotEditor::Meter::feed (float norm, float v, float dt, float attack, float release) noexcept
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
RotEditor::RotEditor (RotProcessor& p)
    : PixelEditor (p, W, H, (int) p.apvts.state.getProperty ("uiScale", 3)),
      proc (p),
      skullHandle (*p.apvts.getParameter (params::rate), *p.apvts.getParameter (params::bits)),
      cMode  (*p.apvts.getParameter (params::mode), "QUANT", { "LIN", "MU" }, rotpal::mould),
      bypass (*p.apvts.getParameter (params::bypass), "BYP", rotpal::mould),
      kDrv  (*p.apvts.getParameter (params::drive),  "DRIVE", "DRIVE",  "DB",  rotpal::mould),
      kBits (*p.apvts.getParameter (params::bits),   "BITS",  "BITS",   "BIT", rotpal::mould),
      kRate (*p.apvts.getParameter (params::rate),   "RATE",  "RATE",   "HZ",  rotpal::mould),
      kJit  (*p.apvts.getParameter (params::jitter), "JITR",  "JITTER", "%",   rotpal::mould),
      kTone (*p.apvts.getParameter (params::tone),   "TONE",  "TONE",   "HZ",  rotpal::mould),
      kMix  (*p.apvts.getParameter (params::mix),    "MIX",   "MIX",    "%",   rotpal::mould),
      kOut  (*p.apvts.getParameter (params::output), "OUT",   "OUTPUT", "DB",  rotpal::mould)
{
    skullHandle.bounds = { 20, 30, 112, 126 };
    presetSel.bounds   = { 172, 3, 128, 7 };
    cMode.bounds       = { 158, 71, cMode.getPreferredWidth(), 7 };
    cMode.hot = rotpal::hot;
    cMode.dim = rotpal::dim;
    bypass.bounds = { 294, 73, 22, 5 };

    px::Knob* row1[] = { &kDrv, &kBits, &kRate, &kJit, &kTone };
    for (int i = 0; i < 5; ++i) row1[i]->bounds = { 157 + i * 32, 81, 32, 32 };
    kMix.bounds = { 157, 115, 32, 32 };
    kOut.bounds = { 189, 115, 32, 32 };
    for (auto* k : { &kDrv, &kBits, &kRate, &kJit, &kTone, &kMix, &kOut })
    {
        k->hot = rotpal::hot;
        k->unlit = rotpal::dim;
    }

    presetSel.accent = rotpal::mould;
    presetSel.getText = [this] { return proc.getProgramName (proc.getCurrentProgram()) + (proc.isPresetModified() ? "*" : ""); };
    presetSel.onStep = [this] (int dir) { proc.setCurrentProgram ((proc.getCurrentProgram() + dir + presets::count) % presets::count); };
    presetSel.onClick = [this] { showPresetMenu(); };

    skullHandle.onPoke = [this] { poke = 1.0f; spawnCrumbs (10, true); };

    for (auto* w : allWidgets())
        addWidget (*w);

    auto& ap = p.apvts;
    bits = ap.getRawParameterValue (params::bits)->load();
    rateHz = ap.getRawParameterValue (params::rate)->load();
    jitter = ap.getRawParameterValue (params::jitter)->load() * 0.01f;
    mixAmt = ap.getRawParameterValue (params::mix)->load() * 0.01f;
    driveDb = ap.getRawParameterValue (params::drive)->load();
    lastBlock = blockForBits (bits);

    buildSkull();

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

RotEditor::~RotEditor()
{
    if (splash.isActive()) proc.splashSound.stop();
}

std::array<px::Widget*, 11> RotEditor::allWidgets()
{
    return { &skullHandle, &presetSel, &cMode, &bypass, &kDrv, &kBits, &kRate, &kJit, &kTone, &kMix, &kOut };
}

void RotEditor::showPresetMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("PRESETS");
    for (int i = 0; i < presets::count; ++i)
        menu.addItem (i + 1, presets::factory[i].name, true, i == proc.getCurrentProgram());

    const auto sb = presetSel.bounds * getPixelScale();
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (sb)),
                        [safe = juce::Component::SafePointer<RotEditor> (this)] (int result)
                        {
                            if (safe != nullptr && result > 0)
                            {
                                safe->proc.setCurrentProgram (result - 1);
                                safe->presetSel.flashNow();
                            }
                        });
}

void RotEditor::advanceForTest (float seconds)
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

float RotEditor::rnd() noexcept
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return (float) (rngState >> 8) * (1.0f / 16777216.0f);
}

//==============================================================================
/** The skull as a smooth, shaded "signal" (72 x 88, front view, lit from the upper left). */
void RotEditor::buildSkull()
{
    const float lx = -0.45f, ly = -0.6f, lz = 0.66f; // light direction (y down)
    const float ln = std::sqrt (lx * lx + ly * ly + lz * lz);

    auto lambert = [&] (float nx, float ny)
    {
        const float nz = std::sqrt (std::max (0.05f, 1.0f - nx * nx - ny * ny));
        return std::max (0.0f, (nx * lx + ny * ly + nz * lz) / ln);
    };

    for (int y = 0; y < SH; ++y)
        for (int x = 0; x < SW; ++x)
        {
            const float X = (float) x - (float) SW * 0.5f + 0.5f;
            const float Y = (float) y - 44.0f + 0.5f; // 0 = eye line
            const float aX = std::abs (X);
            Src s;

            // --- outline
            const bool cranium = sq (X / 30.0f) + sq ((Y + 12.0f) / 30.0f) <= 1.0f;
            float hw = 0.0f;
            if (Y >= -12.0f && Y < -3.0f) hw = 26.5f;
            else if (Y >= -3.0f && Y < 6.0f) hw = 28.5f;                         // cheekbones
            else if (Y >= 6.0f && Y <= 20.0f) hw = 28.5f - (Y - 6.0f) * 0.7f;    // tapering to the maxilla
            const bool face = aX <= hw;
            const bool upperTeeth = Y > 20.0f && Y <= 25.0f && aX <= 15.0f;
            float jw = 0.0f;
            if (Y > 25.0f && Y <= 41.0f) jw = 20.0f - (Y - 25.0f) * 0.3f - (Y > 35.0f ? sq (Y - 35.0f) * 0.35f : 0.0f);
            const bool jaw = (Y > 25.0f && aX <= jw) || (Y > 17.0f && Y <= 25.0f && aX > 15.5f && aX <= 20.5f);

            if (! (cranium || face || upperTeeth || jaw))
            {
                src[(size_t) (y * SW + x)] = s;
                continue;
            }

            s.kind = bone;
            s.jaw = jaw && ! upperTeeth && ! face;
            if (s.jaw)
                s.shade = 0.85f * (0.2f + 0.8f * lambert (X / 24.0f, (Y - 30.0f) / 16.0f));
            else
                s.shade = 0.2f + 0.8f * lambert (X / 31.0f, (Y + 6.0f) / 46.0f);

            // --- eye sockets (brow-cut ellipses), nose, teeth, cracks
            const float ex = aX - 12.5f, ey = Y + 1.0f;
            const float eyeD = sq (ex / 9.0f) + sq (ey / 8.0f);
            const bool eye = eyeD <= 1.0f && Y > -8.5f + aX * 0.04f;
            const bool noseHole = Y >= 7.0f && Y <= 16.0f && aX <= (Y - 7.0f) * 0.45f + 0.5f && ! (aX < 0.6f && Y > 12.0f);

            if (eye)
            {
                s.kind = socket;
                s.shade = 0.1f + 0.15f * (1.0f - eyeD);
                s.glow = std::exp (-(sq (ex) + sq (ey - 1.5f)) / 14.0f);
            }
            else if (noseHole)
            {
                s.kind = nose;
                s.shade = 0.05f;
            }
            else
            {
                // ambient occlusion around the holes, hollow cheeks, temples
                const float rim = juce::jlimit (0.0f, 1.0f, (std::sqrt (eyeD) - 1.0f) * 3.0f);
                s.shade *= 0.55f + 0.45f * rim;
                if (Y > 8.0f && Y < 20.0f && aX > 15.0f) s.shade *= 0.75f;
                if (Y > -14.0f && Y < -3.0f && aX > 23.0f) s.shade *= 0.7f;
            }

            if (upperTeeth || (s.jaw && Y > 25.0f && Y <= 30.0f && aX <= 14.0f))
            {
                s.kind = tooth;
                const int col = (int) std::floor (X + 32.0f);
                const bool gap = (col % 4 == 0) || Y > 29.5f || (Y <= 21.0f);
                s.shade = gap ? 0.12f : 0.72f - 0.04f * aX / 15.0f + (Y < 23.0f ? 0.08f : 0.0f);
            }

            // rot: cracks in the cranium
            const float cd = std::min ({ segDist (X, Y, -9.0f, -41.0f, -5.0f, -33.0f), segDist (X, Y, -5.0f, -33.0f, -8.0f, -26.0f),
                                         segDist (X, Y, -8.0f, -26.0f, -3.0f, -18.0f), segDist (X, Y, -5.0f, -33.0f, 1.0f, -30.0f),
                                         segDist (X, Y, 17.0f, -36.0f, 13.0f, -29.0f) });
            if (cd < 0.55f && s.kind == bone) { s.kind = crack; s.shade = 0.04f; }

            src[(size_t) (y * SW + x)] = s;
        }
}

const RotEditor::Src& RotEditor::sample (int sx, int sy) const noexcept
{
    static const Src none;
    if (sx < 0 || sx >= SW || sy < 0 || sy >= SH) return none;
    const auto& s = src[(size_t) (sy * SW + sx)];
    const int drop = (int) std::lround (jawOpen);
    if (drop <= 0) return s;
    // the jaw hangs lower: what is shown at sy comes from sy - drop if that is jaw
    if (s.jaw) { if (sy - drop < 0) return none; const auto& up = src[(size_t) ((sy - drop) * SW + sx)]; return up.jaw ? up : none; }
    if (sy - drop >= 0)
    {
        const auto& up = src[(size_t) ((sy - drop) * SW + sx)];
        if (up.jaw) return up;
    }
    return s;
}

//==============================================================================
void RotEditor::spawnCrumbs (int count, bool burst)
{
    for (int n = 0; n < count; ++n)
    {
        // pick a visible piece of the crushed skull, preferring its lower half
        int x = 0, y = 0;
        bool found = false;
        RGB col = 0;
        for (int tries = 0; tries < 24 && ! found; ++tries)
        {
            x = (int) (rnd() * (float) SW);
            y = (int) ((0.3f + 0.7f * rnd()) * (float) SH);
            col = lastFrame[(size_t) (y * SW + x)];
            if (col == 0 && src[(size_t) (y * SW + x)].kind == bone) // nothing painted yet: take the bone itself
                col = boneRamp[juce::jlimit (0, 7, (int) (src[(size_t) (y * SW + x)].shade * 7.0f))];
            found = col != 0;
        }
        if (! found) continue;
        for (auto& c : crumbs)
            if (c.life <= 0.0f)
            {
                c.x = (float) (skullX + x);
                c.y = (float) (skullY + y);
                c.vx = (rnd() - 0.5f) * (burst ? 40.0f : 10.0f);
                c.vy = burst ? -10.0f - rnd() * 30.0f : rnd() * 5.0f;
                c.size = juce::jlimit (1, 4, (blockH + 1) / 2 + (rnd() < 0.3f ? 1 : 0));
                c.col = col;
                c.life = 4.0f + rnd() * 3.0f;
                c.landed = false;
                break;
            }
    }
}

void RotEditor::tick (float dt)
{
    auto& ap = proc.apvts;
    bits    += (ap.getRawParameterValue (params::bits)->load() - bits) * ease (dt, 14.0f);
    rateHz  += (ap.getRawParameterValue (params::rate)->load() - rateHz) * ease (dt, 14.0f);
    jitter  += (ap.getRawParameterValue (params::jitter)->load() * 0.01f - jitter) * ease (dt, 10.0f);
    mixAmt  += (ap.getRawParameterValue (params::mix)->load() * 0.01f - mixAmt) * ease (dt, 10.0f);
    driveDb += (ap.getRawParameterValue (params::drive)->load() - driveDb) * ease (dt, 14.0f);
    poke = std::max (0.0f, poke - dt * 1.5f);

    const bool bypassed = bypass.isOn();
    const float shownBits = bypassed ? 16.0f : bits;
    blockH = blockForBits (shownBits);
    blockW = juce::jlimit (1, 24, (int) std::lround ((float) blockH * (bypassed ? 1.0f : stretchForRate (rateHz))));
    if (blockH > lastBlock) spawnCrumbs (6 * (blockH - lastBlock), true); // a coarser grid: chunks break off
    lastBlock = blockH;

    // --- audio
    const float inLin   = proc.meters.inPeak.exchange (0.0f);
    const float outLin  = proc.meters.outPeak.exchange (0.0f);
    const float gritLin = proc.meters.grit.exchange (0.0f);
    const float inDb = gainToDb (inLin), outDb = gainToDb (outLin), gritDb = gainToDb (gritLin);
    mIn.feed ((inDb + 60.0f) / 60.0f, inDb, dt, 60.0f, 7.0f);
    mOut.feed ((outDb + 60.0f) / 60.0f, outDb, dt, 60.0f, 7.0f);
    mGrit.feed ((gritDb + 60.0f) / 60.0f, gritDb, dt, 60.0f, 6.0f);

    inLevel += (std::min (inLin, 1.0f) - inLevel) * ease (dt, inLin > inLevel ? 40.0f : 5.0f);
    const float jawTarget = juce::jlimit (0.0f, 1.0f, (inDb + 40.0f) / 40.0f) * 7.0f;
    jawOpen += (jawTarget - jawOpen) * ease (dt, jawTarget > jawOpen ? 30.0f : 6.0f);
    const float glowTarget = juce::jlimit (0.0f, 1.0f, (outDb + 42.0f) / 42.0f);
    eyeGlow += (glowTarget - eyeGlow) * ease (dt, glowTarget > eyeGlow ? 30.0f : 4.0f);
    const float gritTarget = juce::jlimit (0.0f, 1.0f, (gritDb + 48.0f) / 48.0f);
    grit += (gritTarget - grit) * ease (dt, gritTarget > grit ? 20.0f : 3.0f);

    // --- crumbling: the error the crusher adds makes the skull shed pieces
    crumbAcc += dt * grit * grit * mixAmt * (bypassed ? 0.0f : 1.0f) * (4.0f + 3.0f * (float) blockH) + poke * dt * 10.0f;
    while (crumbAcc >= 1.0f) { crumbAcc -= 1.0f; spawnCrumbs (1, false); }
    for (auto& c : crumbs)
        if (c.life > 0.0f)
        {
            c.life -= dt;
            if (c.landed) continue;
            c.vy += 160.0f * dt;
            c.x += c.vx * dt;
            c.y += c.vy * dt;
            if (c.y >= (float) (groundY - c.size))
            {
                c.y = (float) (groundY - c.size);
                if (c.vy > 50.0f) { c.vy *= -0.25f; c.vx *= 0.5f; }
                else c.landed = true;
            }
            if (c.x < 1.0f || c.x > (float) (stageW - 1 - c.size)) c.vx = -c.vx;
        }

    // --- jitter: rows tear sideways, re-rolled like an unstable clock
    jitterClock += dt * (6.0f + 18.0f * jitter);
    if (jitterClock >= 1.0f)
    {
        jitterClock = std::fmod (jitterClock, 1.0f);
        for (auto& j : rowJitter)
            j = rnd() < jitter * 0.8f ? (int) std::lround ((rnd() - 0.5f) * 2.0f * jitter * (float) (blockW + 3)) : 0;
    }

    // --- scope: newest ~8 ms, triggered on a rising zero crossing of the input
    {
        const int pos = proc.meters.scopePos.load (std::memory_order_acquire);
        const double sr = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0;
        const int n = juce::jlimit (64, RotMeters::scopeSize / 3, (int) (sr * 0.008));
        constexpr int mask = RotMeters::scopeSize - 1;
        int start = (pos - n - n) & mask;
        for (int k = 0; k < n; ++k)
        {
            const int i0 = (pos - 2 * n + k) & mask, i1 = (i0 + 1) & mask;
            if (proc.meters.dry[(size_t) i0].load (std::memory_order_relaxed) < 0.0f
                && proc.meters.dry[(size_t) i1].load (std::memory_order_relaxed) >= 0.0f)
            {
                start = i1;
                break;
            }
        }
        const float dg = juce::Decibels::decibelsToGain (driveDb);
        for (int c = 0; c < scopeW; ++c)
        {
            const int idx = (start + c * n / scopeW) & mask;
            scopeDry[(size_t) c] = juce::jlimit (-1.0f, 1.0f, proc.meters.dry[(size_t) idx].load (std::memory_order_relaxed) * dg);
            scopeWet[(size_t) c] = proc.meters.wet[(size_t) idx].load (std::memory_order_relaxed);
        }
    }
}

//==============================================================================
void RotEditor::paintScene (Canvas& c)
{
    c.clear (pal::voidC);
    drawBackdrop (c);
    drawSkull (c);
    drawCrumbs (c);
    drawTitle (c);

    drawPanel (c);
    drawScope (c);
    drawBits (c);
    drawMeters (c);
}

void RotEditor::paintOverlay (Canvas& c)
{
    std::string txt;
    RGB col = pal::bone;
    if (auto* w = getActiveWidget())
        txt = w->getReadout().toUpperCase().toStdString();
    if (txt.empty())
    {
        txt = bypass.isOn() ? "BYPASSED" : "DRAG THE SKULL: X RATE  Y BITS";
        col = pal::smoke;
    }
    font::drawRight (c, W - 4, readoutY, txt, col);

    // signature
    font::drawText (c, 4, readoutY, "BY N-", pal::smoke);
    font::drawText (c, 4 + 5 * 4, readoutY, "F", pal::blood);
    font::drawText (c, 4 + 6 * 4, readoutY, ".PRO", pal::smoke);
}

void RotEditor::drawBackdrop (Canvas& c)
{
    // crypt wall: faint dot grid (the "sample grid"), stretched like the skull's blocks
    const int gx = std::max (4, blockW * 2), gy = std::max (4, blockH * 2);
    for (int y = 0; y < groundY; ++y)
        for (int x = 0; x < stageW; ++x)
        {
            RGB col = mix (0x060608, 0x0b0b0e, (float) y / (float) groundY);
            if ((x - skullX) % gx == 0 && (y - skullY) % gy == 0) col = 0x121417;
            // sickly halo behind the skull, with the output
            const float dx = (float) (x - 76), dy = (float) (y - 92) * 0.9f;
            const float d = std::sqrt (dx * dx + dy * dy) / 70.0f;
            if (d < 1.0f && Canvas::bayer (x, y, eyeGlow * 0.45f * sq (1.0f - d))) col = mix (col, rotpal::deep, 0.9f);
            c.set (x, y, col);
        }

    // floor
    for (int y = groundY; y < H; ++y)
        for (int x = 0; x < stageW; ++x)
        {
            const auto h = hash (x, y);
            RGB col = y == groundY ? (RGB) 0x16151a : (h % 7u == 0u ? (RGB) 0x0f0e12 : (RGB) 0x0a0a0c);
            c.set (x, y, col);
        }
}

void RotEditor::drawSkull (Canvas& c)
{
    const bool bypassed = bypass.isOn();
    const float shownBits = bypassed ? 16.0f : bits;
    const int levels = juce::jlimit (2, 8, (int) std::floor (shownBits) + 1); // shades the quantiser leaves
    const float ditherAmt = juce::jlimit (0.0f, 1.0f, shownBits - 8.0f);    // >= 9 bit: smooth (dithered) shading
    const float mixShown = bypassed ? 0.0f : mixAmt;
    const float flick = 0.85f + 0.15f * std::sin (time * 17.0f) * std::sin (time * 5.3f);

    auto colourOf = [&] (const Src& s, int x, int y, bool crushed) -> RGB
    {
        if (s.kind == empty) return 0;
        float v = s.shade;
        RGB col;
        if (crushed && levels < 8)
        {
            v = std::round (v * (float) (levels - 1)) / (float) (levels - 1);
            col = boneRamp[juce::jlimit (0, 7, (int) std::lround (v * 7.0f))];
        }
        else
        {
            const float f = v * 7.0f;
            const int i = juce::jlimit (0, 6, (int) f);
            const float frac = f - (float) i;
            const bool up = crushed && ditherAmt < 1.0f ? frac > 0.5f : Canvas::bayer (x, y, frac);
            col = boneRamp[up ? i + 1 : i];
        }
        if (s.kind == socket || s.kind == nose || s.kind == crack)
        {
            col = mix (pal::voidC, 0x141217, s.shade * 3.0f);
            if (s.kind == socket)
            {
                float g = s.glow * eyeGlow * flick;
                if (crushed && levels < 8) g = std::round (g * (float) (levels - 1)) / (float) (levels - 1);
                if (g > 0.04f) col = mix (col, g > 0.7f ? rotpal::hot : rotpal::mould, std::min (1.0f, g * 1.4f));
            }
        }
        else if (crushed && grit > 0.05f && hash (x / std::max (1, blockW), y / std::max (1, blockH)) % 11u == 0u)
            col = mix (col, rotpal::mould, 0.25f * grit); // mould spots in the crushed blocks
        return col;
    };

    lastFrame.fill (0);
    const int jitterMargin = 12;
    for (int ly = 0; ly < SH; ++ly)
    {
        const int row = ly / blockH;
        const int jx = rowJitter[(size_t) (row % (int) rowJitter.size())];
        for (int lx = -jitterMargin; lx < SW + jitterMargin; ++lx)
        {
            const int x = skullX + lx, y = skullY + ly;
            if (x < 0 || x >= stageW) continue;

            const bool crushed = ! Canvas::bayer (x, y, 1.0f - mixShown) || mixShown >= 0.999f;
            RGB col;
            if (crushed)
            {
                // sample & hold: every block shows the source at its first sample (left), mid-height
                const int sxRel = lx - jx;
                const int bx = (int) std::floor ((float) sxRel / (float) blockW);
                const int sx = bx * blockW;
                const int sy = row * blockH + blockH / 2;
                col = colourOf (sample (sx, std::min (sy, SH - 1)), sx, sy, true);
            }
            else col = lx >= 0 && lx < SW ? colourOf (sample (lx, ly), x, y, false) : 0;

            if (col == 0) continue;
            c.set (x, y, col);
            if (lx >= 0 && lx < SW) lastFrame[(size_t) (ly * SW + lx)] = col;
        }
    }
}

void RotEditor::drawCrumbs (Canvas& c)
{
    for (const auto& cr : crumbs)
    {
        if (cr.life <= 0.0f) continue;
        const float fade = std::min (1.0f, cr.life / 1.5f);
        for (int j = 0; j < cr.size; ++j)
            for (int i = 0; i < cr.size; ++i)
            {
                const int x = (int) cr.x + i, y = (int) cr.y + j;
                if (x < 0 || x >= stageW || y < 0 || y >= H) continue;
                if (Canvas::bayer (x, y, fade)) c.set (x, y, j == 0 && cr.size > 1 ? cr.col : mix (cr.col, pal::voidC, 0.3f));
            }
    }
}

void RotEditor::drawTitle (Canvas& c)
{
    // the title rots too: the lower the bit depth, the more of its pixels are gone
    const float decay = bypass.isOn() ? 0.0f : juce::jlimit (0.0f, 0.45f, (12.0f - bits) / 11.0f * 0.45f);
    for (const auto& g : title)
        for (int j = 0; j < glyphH; ++j)
            for (int i = 0; g.rows[j][i] != 0; ++i)
            {
                if (g.rows[j][i] != '#') continue;
                const int bx = g.x + i * titleScale, by = titleY + j * titleScale;
                const bool gone = (float) (hash (bx, by) % 1000u) / 1000.0f < decay * (0.4f + (float) j / (float) glyphH);
                for (int sy = 0; sy < titleScale; ++sy)
                    for (int sx = 0; sx < titleScale; ++sx)
                    {
                        const int x = bx + sx, y = by + sy;
                        const float down = (float) (j * titleScale + sy) / (float) (glyphH * titleScale);
                        RGB col = g.accent ? mix (rotpal::hot, rotpal::mould, down) : mix (pal::bone, pal::smoke, down * 0.6f);
                        if (gone) col = g.accent ? rotpal::deep : (RGB) 0x15141a;
                        c.set (x, y, col);
                    }
                if (! gone && (j + 1 >= glyphH || g.rows[j + 1][i] != '#'))
                    for (int s = 0; s < titleScale; ++s) c.set (bx + s + 1, by + titleScale, g.accent ? rotpal::deep : (RGB) 0x15141a);
            }

    font::drawText (c, 62, 18, "BITCRUSHER", pal::smoke);
}

//==============================================================================
void RotEditor::drawPanel (Canvas& c)
{
    const int x = panelX, y = panelY, w = panelW, h = panelH;
    c.fillRect (x + 1, y + 1, w - 2, h - 2, pal::ink);
    const RGB border = mix (pal::iron, rotpal::dim, 0.25f + 0.5f * grit);
    c.hline (x + 1, x + w - 2, y, border);
    c.hline (x + 1, x + w - 2, y + h - 1, border);
    c.vline (x, y + 1, y + h - 2, border);
    c.vline (x + w - 1, y + 1, y + h - 2, border);
    c.hline (x + 2, x + w - 3, y + 1, 0x17161d);
    for (int i = x + 2; i < x + w - 2; ++i) c.dither (i, 79, pal::ash, 0.5f);
}

void RotEditor::drawScope (Canvas& c)
{
    const int x0 = scX, y0 = scY, w = scopeW, h = scH;
    c.fillRect (x0, y0, w, h, 0x08080a);
    c.rect (x0 - 1, y0 - 1, w + 2, h + 2, mix (pal::iron, rotpal::dim, 0.3f + 0.5f * grit));
    const int cy = y0 + h / 2;
    float peak = 0.05f;
    for (int i = 0; i < w; ++i) peak = std::max ({ peak, std::abs (scopeDry[(size_t) i]), std::abs (scopeWet[(size_t) i]) });
    scopeZoom += (std::min (6.0f, 0.9f / peak) - scopeZoom) * 0.08f; // auto range, glides
    const float sy = (float) (h / 2 - 2) * scopeZoom;

    // quantiser levels as a grid, as long as they are coarse enough to see
    const float steps = std::exp2 (std::max (0.0f, (bypass.isOn() ? 16.0f : bits) - 1.0f));
    if (steps <= 12.0f)
        for (int k = -(int) steps; k <= (int) steps; ++k)
        {
            const float lv = (float) k / steps;
            const float shownLv = cMode.getIndex() == 1 // mu-law: the levels are spaced like the expander spaces them
                                      ? std::copysign ((std::pow (256.0f, std::abs (lv)) - 1.0f) / 255.0f, lv) : lv;
            const int gy = cy - (int) std::lround (shownLv * sy);
            if (gy <= y0 || gy >= y0 + h - 1) continue;
            for (int i = x0; i < x0 + w; ++i) c.dither (i, gy, 0x1c2014, 0.5f);
        }
    for (int i = x0; i < x0 + w; ++i) c.dither (i, cy, pal::ash, 0.35f);
    font::drawText (c, x0 + 2, y0 + 2, "SCOPE", pal::ash);

    int prevD = cy, prevW = cy;
    for (int i = 0; i < w; ++i)
    {
        const int dy = juce::jlimit (y0, y0 + h - 1, cy - (int) std::lround (scopeDry[(size_t) i] * sy));
        const int wy = juce::jlimit (y0, y0 + h - 1, cy - (int) std::lround (scopeWet[(size_t) i] * sy));
        if (i > 0) c.vline (x0 + i, std::min (prevD, dy), std::max (prevD, dy), 0x2e2c36);
        else       c.set (x0, dy, 0x2e2c36);
        prevD = dy;
        if (i > 0) c.vline (x0 + i, std::min (prevW, wy), std::max (prevW, wy), mix (rotpal::mould, rotpal::hot, 0.2f + 0.4f * grit));
        else       c.set (x0, wy, rotpal::mould);
        prevW = wy;
    }
}

void RotEditor::drawBits (Canvas& c)
{
    // 16 cells, MSB left: the bits that are left glow, the rest have rotted away
    const float b = bypass.isOn() ? 16.0f : bits;
    font::drawText (c, 158, bitsRowY, "BITS", pal::smoke);
    constexpr int cx0 = 176, cell = 6;
    for (int i = 0; i < 16; ++i)
    {
        const int x = cx0 + i * cell;
        const float on = juce::jlimit (0.0f, 1.0f, b - (float) i);
        for (int yy = 0; yy < 5; ++yy)
            for (int xx = 0; xx < cell - 1; ++xx)
            {
                RGB col = 0x111014;
                if (on >= 1.0f)        col = yy == 0 ? rotpal::hot : mix (rotpal::mould, rotpal::dim, (float) yy * 0.12f);
                else if (on > 0.0f)    col = Canvas::bayer (x + xx, bitsRowY + yy, on) ? rotpal::mould : (RGB) 0x111014;
                else if (hash (x + xx, bitsRowY + yy + i) % 5u == 0u) col = rotpal::deep; // mould on dead bits
                c.set (x + xx, bitsRowY + yy, col);
            }
    }
    font::drawRight (c, panelX + panelW - 3, bitsRowY, juce::String (b, 1).toStdString(), pal::bone);
}

void RotEditor::drawMeters (Canvas& c)
{
    const Meter* ms[3] = { &mIn, &mGrit, &mOut };
    const char* labels[3] = { "IN", "GRIT", "OUT" };
    for (int m = 0; m < 3; ++m)
    {
        const int y = meterRowY[m];
        const Meter& mt = *ms[m];
        const bool isGrit = m == 1;
        font::drawText (c, 224, y, labels[m], pal::smoke);
        const int peakSeg = (int) std::lround (mt.peak * meterSegs) - 1;
        for (int s = 0; s < meterSegs; ++s)
        {
            const float pos = (float) (s + 1) / (float) meterSegs;
            RGB col = isGrit ? mix (rotpal::dim, rotpal::hot, pos) : (pos > 0.9f ? rotpal::hot : mix (pal::smoke, pal::bone, pos));
            if (pos > mt.shown + 0.001f) col = 0x141218;
            if (s == peakSeg && mt.peak > 0.02f) col = pal::bone;
            c.fillRect (meterBarX + s * 3, y, 2, 5, col);
        }
        const juce::String txt = mt.value <= -99.0f ? juce::String ("-INF") : juce::String (juce::roundToInt (mt.value));
        font::drawRight (c, panelX + panelW - 3, y, txt.toStdString(), pal::smoke);
    }
}
