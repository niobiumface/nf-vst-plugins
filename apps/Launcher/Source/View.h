#pragma once
#include "Painter.h"
#include <map>

#if JUCE_WINDOWS
extern "C" __declspec (dllimport) int __stdcall SystemParametersInfoW (unsigned int, unsigned int, void*, unsigned int);
#endif

namespace nfl
{
enum class Act { none, nav, mode, card, primary, updateAll, openSearch, closeOverlay, result, uninstall, block };
enum class Fx { fade, dissolve, louver, lens };

struct Hit { Rect area; Act act; int arg; };
struct HeroSlot { Rect area; juce::Rectangle<int> crop; float radius = 0.0f; float alpha = 1.0f; };

struct Flyer
{
    int plugin = 0;
    HeroSlot from, to;
    float delay = 0.0f;
};

/** The launcher UI. A series change has three layers: the material morph (Fx) between two finished pictures, the real
    plugin renders flying to their new slots on top, and a short theme-specific afterglow when everything has landed. */
class View final : public juce::Component,
                   private juce::DarkModeSettingListener
{
public:
    View()
    {
        setWantsKeyboardFocus (true);
        setOpaque (true);
        lastTick = juce::Time::getMillisecondCounterHiRes();
        vblank = juce::VBlankAttachment (this, [this] { tick(); });
        juce::Desktop::getInstance().addDarkModeSettingListener (this);
    }

    ~View() override { juce::Desktop::getInstance().removeDarkModeSettingListener (this); }

    void darkModeSettingChanged() override
    {
        if (mode == 0)
            beginMorph (getLocalBounds().toFloat().getCentre(), [] {});
    }

    void resized() override
    {
        sceneDirty = true;
        morphing = false;
        flyers.clear();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const float scale = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
        ensureFrame (juce::jmax (1.0f, scale));

        if (pendingIntro && ! animationsOff)
        {
            pendingIntro = false;
            startIntro();
        }

        if (morphing)
        {
            if (sceneDirty)
            {
                drawHeroes = ! morphFlies;
                renderScene (morphTo, theme(), isDark());
                drawHeroes = true;
                sceneDirty = false;
            }
            compose (morphFrom, morphTo, frame, morphTime, morphOrigin * renderScale, morphFx);
        }
        else if (sceneDirty)
        {
            renderScene (frame, theme(), isDark());
            sceneDirty = false;
        }

        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImage (frame, getLocalBounds().toFloat());

        if (morphing) drawFlyers (g);
        else drawHover (g);
        drawDetailFlight (g);
        drawAmbient (g);
        drawAfterglow (g);
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (e.position); }
    void mouseDrag (const juce::MouseEvent& e) override { mousePos = e.position; }

    void mouseExit (const juce::MouseEvent&) override
    {
        if (isSceneAct (hovered.first)) sceneDirty = true;
        hovered = { Act::none, -1 };
        overlayDirty = true;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        const auto hit = hitAt (e.position);
        perform (hit.act, hit.arg, e.position);
        setHover (e.position);
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (searchOpen || detailOpen) return;
        scrollTarget = juce::jlimit (0.0f, maxScroll, scrollTarget - wheel.deltaY * 300.0f);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key.getModifiers().isCtrlDown() && key.getKeyCode() == 'K') { setSearch (true); return true; }
        if (key == juce::KeyPress::escapeKey)
        {
            if (searchOpen) setSearch (false);
            else if (detailOpen) detailOpen = false;
            sceneDirty = true;
            return true;
        }
        if (! searchOpen)
        {
            if (key.getTextCharacter() == '/') { setSearch (true); return true; }
            return false;
        }

        const auto results = model.search (query);
        if (key == juce::KeyPress::downKey) searchIndex = juce::jmin (searchIndex + 1, juce::jmin (6, (int) results.size() - 1));
        else if (key == juce::KeyPress::upKey) searchIndex = juce::jmax (searchIndex - 1, 0);
        else if (key == juce::KeyPress::returnKey) { if (juce::isPositiveAndBelow (searchIndex, (int) results.size())) openResult (results[(size_t) searchIndex]); }
        else if (key == juce::KeyPress::backspaceKey) { query = query.dropLastCharacters (1); searchIndex = 0; }
        else if (key.getTextCharacter() >= ' ' && ! key.getModifiers().isCtrlDown()) { query += juce::String::charToString (key.getTextCharacter()); searchIndex = 0; }
        else return false;
        sceneDirty = true;
        return true;
    }

    /** Dev check: renders the main states and real morph frames to PNG and drives the UI without a window. */
    void writeSnapshots (const juce::File& dir)
    {
        dir.createDirectory();
        setSize (1280, 820);
        renderScale = 1.0f;
        animationsOff = true;
        pendingIntro = false;
        ensureFrame (1.0f);

        const auto shot = [&] (const juce::String& name, const juce::Image& image)
        {
            const auto file = dir.getChildFile (name + ".png");
            file.deleteFile();
            juce::PNGImageFormat png;
            juce::FileOutputStream out (file);
            png.writeImageToStream (image, out);
        };
        const auto scene = [&] (const juce::String& name)
        {
            juce::Image image (juce::Image::ARGB, 1280, 820, true, juce::SoftwareImageType());
            renderScene (image, theme(), isDark());
            shot (name, image);
        };

        mode = 1; nav = 0; scene ("glass_light");
        mode = 2; scene ("glass_dark");
        nav = 1; scene ("dark_series");
        mode = 1; nav = 2; scene ("studio_light");
        mode = 2; scene ("studio_dark");
        nav = 4; scene ("updates_glass");

        nav = 1; detailIndex = 10; detailOpen = true; detailAmount = 1.0f; scene ("detail_pixel");
        nav = 2; detailIndex = 12; scene ("detail_rack");
        nav = 0; detailIndex = 10; mode = 1; scene ("detail_glass");
        detailOpen = false; detailAmount = 0.0f; detailIndex = -1;

        searchOpen = true; searchAmount = 1.0f; query = "seanse"; scene ("search_glass");
        nav = 1; query = "synth"; scene ("search_pixel");
        nav = 2; query = "comp"; scene ("search_rack");
        searchOpen = false; searchAmount = 0.0f; query = {};

        animationsOff = false;
        juce::Image capture (juce::Image::ARGB, 1280, 820, true, juce::SoftwareImageType());
        const auto present = [&] { juce::Graphics g (capture); paint (g); };
        const auto run = [&] (const juce::String& name, Act act, int arg, juce::Point<float> from, std::initializer_list<float> marks)
        {
            sceneDirty = true;
            present();
            perform (act, arg, from);
            for (float mark : marks)
            {
                while (morphing && morphTime < mark) step (1.0f / 120.0f);
                present();
                shot (name + "_" + juce::String ((int) (mark * 100.0f)), capture);
            }
            while (morphing) step (1.0f / 60.0f);
            afterglow = 1.0f;
            present();
        };
        mode = 2; nav = 0;
        run ("morph_glass_pixel", Act::nav, 1, { 110, 206 }, { 0.2f, 0.4f, 0.6f, 0.8f });
        run ("morph_pixel_rack", Act::nav, 2, { 110, 250 }, { 0.3f, 0.6f });
        run ("morph_rack_glass", Act::nav, 0, { 110, 132 }, { 0.35f, 0.65f });
        run ("morph_mode", Act::mode, 1, { 190, 770 }, { 0.35f, 0.65f });

        dir.getChildFile ("interaction.txt").replaceWithText (runInteractionCheck());
    }

private:
    /** Drives the real hit targets, keys and animation steps without a window. */
    juce::String runInteractionCheck()
    {
        juce::String log;
        int failures = 0;
        const auto expect = [&] (bool ok, const juce::String& what) { log << (ok ? "ok    " : "FAIL  ") << what << "\n"; failures += ok ? 0 : 1; };
        juce::Image canvas (juce::Image::ARGB, 1280, 820, true, juce::SoftwareImageType());
        const auto frames = [&] (int count) { for (int i = 0; i < count; ++i) { step (1.0f / 60.0f); juce::Graphics g (canvas); paint (g); } };
        const auto click = [&] (Act act, int arg)
        {
            for (auto h = hits.rbegin(); h != hits.rend(); ++h) // topmost target first, like the mouse
                if (h->act == act && h->arg == arg)
                {
                    const auto centre = h->area.getCentre();
                    const auto top = hitAt (centre);
                    if (top.act != act || top.arg != arg) return false;
                    perform (top.act, top.arg, centre);
                    return true;
                }
            return false;
        };
        const auto type = [&] (const juce::String& s) { for (auto c : s) keyPressed (juce::KeyPress ((int) c, {}, c)); };
        const auto indexOf = [&] (const juce::String& id) { for (int i = 0; i < (int) model.plugins.size(); ++i) if (model.plugins[(size_t) i].id == id) return i; return -1; };

        animationsOff = false; mode = 1; nav = 0; sceneDirty = true;
        frames (2);
        expect (click (Act::nav, 1) && morphing && theme() == Theme::pixel && morphFx == Fx::dissolve, "series click starts the pixel morph");
        expect (! flyers.empty(), "plugin renders fly to their new slots");
        frames (20);
        expect (morphing, "pixel morph is still running after 20 frames");
        expect (click (Act::nav, 2) && morphing && theme() == Theme::rack && morphFx == Fx::louver, "morph can be interrupted by another series");
        frames (75);
        expect (! morphing && nav == 2 && flyers.empty(), "interrupted morph lands on the Studio Series");
        expect (click (Act::mode, 2) && morphing && isDark(), "dark mode switch animates");
        frames (60);
        expect (! morphing, "mode morph finishes");

        keyPressed (juce::KeyPress ('K', juce::ModifierKeys::ctrlModifier, 0));
        frames (10);
        expect (searchOpen, "Ctrl+K opens search");
        type ("hydr");
        expect (model.search (query).size() == 1 && query == "hydr", "typing filters across series");
        keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
        frames (80);
        expect (! searchOpen && nav == 1 && detailOpen && detailIndex == indexOf ("hydra"), "Enter morphs to the series and opens details");
        expect (click (Act::primary, detailIndex) && model.plugins[(size_t) detailIndex].busy(), "detail button starts the update");
        frames (160);
        expect (! model.plugins[(size_t) detailIndex].hasUpdate() && ! model.plugins[(size_t) detailIndex].busy(), "simulated update finishes");
        expect (toastText.contains ("Hydra"), "completion toast appears");
        expect (click (Act::uninstall, detailIndex) && ! model.plugins[(size_t) detailIndex].isInstalled(), "uninstall works");
        keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        frames (40);
        expect (! detailOpen, "Esc closes the details");

        expect (click (Act::nav, 4), "Updates opens");
        frames (80);
        expect (visible().size() == 2 && click (Act::updateAll, 0), "Update all starts");
        frames (160);
        expect (model.updateCount() == 0 && visible().empty(), "all updates finish and the list empties");
        log << (failures == 0 ? "ALL PASSED\n" : juce::String (failures) + " FAILED\n");
        return log;
    }

    // ------------------------------------------------------------ state helpers
    bool isDark() const
    {
        if (mode == 1) return false;
        if (mode == 2) return true;
        return juce::Desktop::getInstance().isDarkModeActive();
    }

    Theme theme() const { return nav == 1 ? Theme::pixel : nav == 2 ? Theme::rack : Theme::glass; }

    std::vector<int> visible() const
    {
        std::vector<int> out;
        for (int i = 0; i < (int) model.plugins.size(); ++i)
        {
            const auto& p = model.plugins[(size_t) i];
            const bool show = nav == 0 || (nav == 1 && p.series == "dark") || (nav == 2 && p.series == "studio")
                              || (nav == 3 && p.isInstalled()) || (nav == 4 && (p.hasUpdate() || (p.busy() && p.isInstalled())));
            if (show) out.push_back (i);
        }
        return out;
    }

    juce::String navTitle() const
    {
        switch (nav)
        {
            case 1: return model.series[0].name;
            case 2: return model.series[1].name;
            case 3: return "Installed";
            case 4: return "Updates";
            default: return "All plugins";
        }
    }

    juce::String navSubtitle (int count) const
    {
        if (nav == 1) return model.series[0].description;
        if (nav == 2) return model.series[1].description;
        return juce::String (count) + (count == 1 ? " plugin" : " plugins");
    }

    static bool reducedMotion()
    {
       #if JUCE_WINDOWS
        int enabled = 1;
        SystemParametersInfoW (0x1042 /* SPI_GETCLIENTAREAANIMATION */, 0, &enabled, 0);
        return enabled == 0;
       #else
        return false;
       #endif
    }

    juce::Image blankImage() const
    {
        return juce::Image (juce::Image::ARGB, juce::jmax (1, frame.getWidth()), juce::jmax (1, frame.getHeight()), true, juce::SoftwareImageType());
    }

    void startIntro()
    {
        morphFrom = blankImage();
        {
            juce::Graphics g (morphFrom);
            g.drawImageTransformed (materials.get (getWidth(), getHeight(), theme(), isDark()).sharp,
                                    juce::AffineTransform::scale (renderScale));
        }
        morphTo = blankImage();
        const bool reduced = reducedMotion();
        morphFlies = ! reduced;
        drawHeroes = ! morphFlies;
        renderScene (morphTo, theme(), isDark());
        drawHeroes = true;
        sceneDirty = false;
        buildFlyers ({}, heroSlots, { 110.0f, 130.0f });
        morphFx = Fx::fade;
        morphDuration = reduced ? 0.16f : 0.9f;
        morphTime = 0.0f;
        morphOrigin = { 110.0f, 130.0f };
        morphing = true;
        repaint();
    }

    template <typename Change>
    void beginMorph (juce::Point<float> origin, Change&& change)
    {
        if (! frame.isValid() || animationsOff)
        {
            change();
            sceneDirty = true;
            return;
        }

        const auto oldTheme = theme();
        const bool oldDark = isDark(), reduced = reducedMotion();
        std::map<int, HeroSlot> fromSlots;

        if (morphing)
        {
            // Interrupted: continue from exactly what is on screen.
            morphFrom = frame.createCopy();
            for (auto& f : flyers)
            {
                const auto now = flyerNow (f);
                if (now.alpha > 0.05f) fromSlots[f.plugin] = now;
            }
            if (! morphFlies) fromSlots.clear();
        }
        else
        {
            morphFrom = blankImage();
            drawHeroes = reduced;
            renderScene (morphFrom, oldTheme, oldDark);
            drawHeroes = true;
            fromSlots = heroSlots;
        }

        change();

        morphFlies = ! reduced;
        morphTo = blankImage();
        drawHeroes = ! morphFlies;
        renderScene (morphTo, theme(), isDark());
        drawHeroes = true;
        sceneDirty = false;

        const auto newTheme = theme();
        if (reduced) { morphFx = Fx::fade; morphDuration = 0.16f; flyers.clear(); }
        else if (oldTheme != newTheme && (oldTheme == Theme::pixel || newTheme == Theme::pixel) && ! (oldTheme == Theme::rack || newTheme == Theme::rack))
        {
            morphFx = Fx::dissolve; morphDuration = 0.98f;
        }
        else if (oldTheme != newTheme) { morphFx = Fx::louver; morphDuration = 1.0f; }
        else if (oldDark != isDark())  { morphFx = Fx::lens;   morphDuration = 0.78f; }
        else                           { morphFx = Fx::fade;   morphDuration = 0.52f; }

        if (morphFlies) buildFlyers (fromSlots, heroSlots, origin);
        morphTime = 0.0f;
        morphOrigin = origin;
        afterglow = 1.0f;
        morphing = true;
        repaint();
    }

    void buildFlyers (const std::map<int, HeroSlot>& from, const std::map<int, HeroSlot>& to, juce::Point<float> origin)
    {
        flyers.clear();
        const float reach = juce::jmax (1.0f, (float) std::hypot (getWidth(), getHeight()));
        const auto onScreen = [&] (const Rect& r) { return r.intersects (gridClip); };

        for (auto& [plugin, target] : to)
        {
            if (! onScreen (target.area)) continue;
            Flyer f;
            f.plugin = plugin;
            f.to = target;
            const auto source = from.find (plugin);
            if (source != from.end())
                f.from = source->second;
            else
            {
                f.from = target;
                f.from.area = target.area.withSizeKeepingCentre (target.area.getWidth() * 0.92f, target.area.getHeight() * 0.92f).translated (0, 22.0f);
                f.from.alpha = 0.0f;
            }
            f.delay = 0.30f * juce::jlimit (0.0f, 1.0f, origin.getDistanceFrom (target.area.getCentre()) / reach);
            flyers.push_back (f);
        }

        for (auto& [plugin, source] : from)
        {
            if (to.count (plugin) != 0 || ! onScreen (source.area)) continue;
            Flyer f;
            f.plugin = plugin;
            f.from = source;
            f.to = source;
            f.to.area = source.area.withSizeKeepingCentre (source.area.getWidth() * 0.9f, source.area.getHeight() * 0.9f).translated (0, -10.0f);
            f.to.alpha = 0.0f;
            f.delay = 0.16f * juce::jlimit (0.0f, 1.0f, origin.getDistanceFrom (source.area.getCentre()) / reach);
            flyers.push_back (f);
        }
    }

    static float easeInOutQuart (float t)
    {
        return t < 0.5f ? 8.0f * t * t * t * t : 1.0f - std::pow (-2.0f * t + 2.0f, 4.0f) * 0.5f;
    }

    HeroSlot flyerNow (const Flyer& f) const
    {
        const float local = juce::jlimit (0.0f, 1.0f, (morphTime - f.delay) / (1.0f - f.delay));
        const float e = easeInOutQuart (local), arc = std::sin (juce::MathConstants<float>::pi * local);
        const auto lerp = [e] (float a, float b) { return a + (b - a) * e; };
        const auto& a = f.from;
        const auto& b = f.to;
        HeroSlot out;
        const float moving = a.area == b.area ? 0.0f : 1.0f;
        const float width = lerp (a.area.getWidth(), b.area.getWidth()) * (1.0f + 0.035f * arc * moving);
        const float height = lerp (a.area.getHeight(), b.area.getHeight()) * (1.0f + 0.035f * arc * moving);
        out.area = Rect (width, height).withCentre ({ lerp (a.area.getCentreX(), b.area.getCentreX()),
                                                      lerp (a.area.getCentreY(), b.area.getCentreY()) - 16.0f * arc * moving });
        out.crop = { juce::roundToInt (lerp ((float) a.crop.getX(), (float) b.crop.getX())),
                     juce::roundToInt (lerp ((float) a.crop.getY(), (float) b.crop.getY())),
                     juce::jmax (1, juce::roundToInt (lerp ((float) a.crop.getWidth(), (float) b.crop.getWidth()))),
                     juce::jmax (1, juce::roundToInt (lerp ((float) a.crop.getHeight(), (float) b.crop.getHeight()))) };
        out.radius = lerp (a.radius, b.radius);
        out.alpha = lerp (a.alpha, b.alpha);
        return out;
    }

    void perform (Act act, int arg, juce::Point<float> at)
    {
        switch (act)
        {
            case Act::nav:
                if (nav != arg)
                    beginMorph (at, [&] { nav = arg; detailOpen = false; detailAmount = 0.0f; detailIndex = -1; scroll = scrollTarget = 0.0f; });
                break;
            case Act::mode:      if (mode != arg) beginMorph (at, [&] { mode = arg; }); break;
            case Act::card:      detailIndex = arg; detailOpen = true; break;
            case Act::primary:   { auto& p = model.plugins[(size_t) arg]; if (! p.isInstalled() || p.hasUpdate()) model.startInstall (arg); break; }
            case Act::updateAll: model.updateAll(); break;
            case Act::openSearch: setSearch (true); break;
            case Act::closeOverlay: if (searchOpen) setSearch (false); else detailOpen = false; break;
            case Act::result:    openResult (arg); break;
            case Act::uninstall: model.uninstall (arg); toastText = model.plugins[(size_t) arg].name + " removed"; toastTimer = 3.2f; break;
            case Act::none: case Act::block: default: break;
        }
        sceneDirty = true;
    }

    void setSearch (bool open)
    {
        searchOpen = open;
        if (open) { query = {}; searchIndex = 0; detailOpen = false; grabKeyboardFocus(); }
        sceneDirty = true;
    }

    void openResult (int index)
    {
        const int targetNav = model.plugins[(size_t) index].series == "studio" ? 2 : 1;
        searchOpen = false;
        searchAmount = 0.0f;
        if (nav != targetNav)
            beginMorph (getLocalBounds().toFloat().getCentre().withY (140.0f), [&] { nav = targetNav; scroll = scrollTarget = 0.0f; });
        detailIndex = index;
        detailOpen = true;
        sceneDirty = true;
    }

    Hit hitAt (juce::Point<float> p) const
    {
        for (auto it = hits.rbegin(); it != hits.rend(); ++it)
            if (it->area.contains (p)) return *it;
        return { {}, Act::none, -1 };
    }

    static bool isSceneAct (Act a) { return a != Act::none && a != Act::card && a != Act::block; }

    void setHover (juce::Point<float> p)
    {
        mousePos = p;
        const auto hit = hitAt (p);
        if (hit.act != hovered.first || hit.arg != hovered.second)
        {
            if (isSceneAct (hit.act) || isSceneAct (hovered.first)) sceneDirty = true;
            hovered = { hit.act, hit.arg };
            setMouseCursor (hit.act == Act::none || hit.act == Act::block ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
        }
        if (hit.act == Act::card || hit.act == Act::primary) overlayDirty = true;
    }

    float hoverOf (Act act, int arg) const { return hovered.first == act && hovered.second == arg ? 1.0f : 0.0f; }

    // ------------------------------------------------------------ animation
    static bool approach (float& value, float target, float dt, float speed)
    {
        if (std::abs (value - target) < 0.002f) { if (value != target) { value = target; return true; } return false; }
        value += (target - value) * (1.0f - std::exp (-dt * speed));
        return true;
    }

    void tick()
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now - lastTick < 15.0) // about 60 fps, also on high-refresh monitors
            return;
        const float dt = juce::jlimit (0.0f, 0.05f, (float) (now - lastTick) * 0.001f);
        lastTick = now;
        step (dt);
    }

    void step (float dt)
    {
        clock += dt;

        bool dirty = model.advance (dt);
        if (model.finished.isNotEmpty())
        {
            toastText = model.finished;
            toastTimer = 3.2f;
            model.finished = {};
            dirty = true;
        }
        if (toastTimer > 0.0f) toastTimer -= dt;
        dirty |= approach (toastAmount, toastTimer > 0.0f ? 1.0f : 0.0f, dt, 13.0f);
        dirty |= approach (detailAmount, detailOpen ? 1.0f : 0.0f, dt, 11.0f);
        dirty |= approach (searchAmount, searchOpen ? 1.0f : 0.0f, dt, 20.0f);
        dirty |= approach (scroll, scrollTarget, dt, 15.0f);

        bool overlay = false;
        for (int i = 0; i < (int) model.plugins.size(); ++i)
            overlay |= approach (model.plugins[(size_t) i].hover, hoverOf (Act::card, i) > 0.0f || hoverOf (Act::primary, i) > 0.0f ? 1.0f : 0.0f, dt, 14.0f);

        if (theme() == Theme::pixel)
        {
            const int beat = (int) (clock * 20.0);
            if (beat != pixelStep) { pixelStep = beat; overlay = true; }
        }
        if (searchOpen)
        {
            const bool blink = std::fmod (clock, 1.0) < 0.55;
            if (blink != caretOn) { caretOn = blink; dirty = true; }
        }
        if (! morphing && afterglow < 1.0f)
        {
            afterglow = juce::jmin (1.0f, afterglow + dt / 0.62f);
            overlay = true;
        }
        if (dirty) sceneDirty = true;
        if (overlay) overlayDirty = true;

        if (morphing)
        {
            morphTime += dt / morphDuration;
            if (morphTime >= 1.0f)
            {
                morphing = false;
                morphFrom = {};
                flyers.clear();
                afterglow = 0.0f;
                glowOrigin = morphOrigin;
                sceneDirty = true;
            }
            repaint();
        }
        else if (sceneDirty || overlayDirty) repaint();
        overlayDirty = false;
    }

    void ensureFrame (float scale)
    {
        const int pw = juce::roundToInt ((float) getWidth() * scale), ph = juce::roundToInt ((float) getHeight() * scale);
        if (frame.isValid() && frame.getWidth() == pw && frame.getHeight() == ph) return;
        renderScale = scale;
        frame = juce::Image (juce::Image::ARGB, juce::jmax (1, pw), juce::jmax (1, ph), true, juce::SoftwareImageType());
        morphTo = {};
        morphing = false;
        flyers.clear();
        sceneDirty = true;
    }

    void renderScene (juce::Image& target, Theme t, bool dark)
    {
        if (! target.isValid()) target = blankImage();
        const float s = (float) target.getWidth() / (float) juce::jmax (1, getWidth());
        juce::Graphics g (target);
        g.addTransform (juce::AffineTransform::scale (s));
        Painter p (g, materials, t, dark, getWidth(), getHeight(), clock);
        drawScene (p);
        p.finish();
    }

    // ------------------------------------------------------------ material morphs
    static void compose (const juce::Image& a, const juce::Image& b, juce::Image& out, float rawTime,
                         juce::Point<float> origin, Fx fx)
    {
        juce::Image::BitmapData da (a, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData db (b, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData dout (out, juce::Image::BitmapData::writeOnly);
        const int W = juce::jmin (a.getWidth(), b.getWidth(), out.getWidth());
        const int H = juce::jmin (a.getHeight(), b.getHeight(), out.getHeight());
        const float t = juce::jlimit (0.0f, 1.0f, rawTime);

        if (fx == Fx::louver) { composeLouver (da, db, dout, W, H, t); return; }
        if (fx == Fx::lens)   { composeLens (da, db, dout, W, H, t, origin); return; }
        if (fx == Fx::fade)
        {
            const int mixB = (int) (256.0f * t * t * (3.0f - 2.0f * t)), mixA = 256 - mixB;
            for (int y = 0; y < H; ++y)
            {
                const auto* pa = da.getLinePointer (y);
                const auto* pb = db.getLinePointer (y);
                auto* po = dout.getLinePointer (y);
                for (int i = 0; i < W * 4; i += 4)
                {
                    po[i] = (juce::uint8) ((pa[i] * mixA + pb[i] * mixB) >> 8);
                    po[i + 1] = (juce::uint8) ((pa[i + 1] * mixA + pb[i + 1] * mixB) >> 8);
                    po[i + 2] = (juce::uint8) ((pa[i + 2] * mixA + pb[i + 2] * mixB) >> 8);
                    po[i + 3] = 255;
                }
            }
            return;
        }

        // Dissolve: the picture collapses into coarser blocks, a dither front eats through it and a hot edge leads the way.
        const float rx = juce::jmax (origin.x, (float) W - origin.x), ry = juce::jmax (origin.y, (float) H - origin.y);
        const float reach = std::sqrt (rx * rx + ry * ry), band = 0.46f;
        const float eased = t * t * (3.0f - 2.0f * t);
        const auto progress = [&] (float d) { return juce::jlimit (0.0f, 1.0f, (eased * (1.0f + band) - d / reach) / band); };
        const int tile = 16;

        for (int ty = 0; ty < H; ty += tile)
            for (int tx = 0; tx < W; tx += tile)
            {
                const int tw = juce::jmin (tile, W - tx), th = juce::jmin (tile, H - ty);
                const float d = origin.getDistanceFrom ({ (float) tx + (float) tw * 0.5f, (float) ty + (float) th * 0.5f });
                const float pNear = progress (d - (float) tile), pFar = progress (d + (float) tile);
                if (pNear <= 0.0f || pFar >= 1.0f)
                {
                    const auto& source = pNear <= 0.0f ? da : db;
                    for (int y = ty; y < ty + th; ++y)
                        std::memcpy (dout.getPixelPointer (tx, y), source.getPixelPointer (tx, y), (size_t) tw * 4);
                    continue;
                }

                const float p = progress (d), peak = 1.0f - std::abs (2.0f * p - 1.0f);
                const int block = 1 << juce::jlimit (1, 4, 1 + juce::roundToInt (3.0f * peak));
                const int heat = (int) (70.0f * peak * peak * peak);
                for (int by = ty; by < ty + th; by += block)
                    for (int bx = tx; bx < tx + tw; bx += block)
                    {
                        const bool useB = px::Canvas::bayer (bx / block, by / block, p);
                        const auto* src = (useB ? db : da).getPixelPointer (bx, by);
                        // Slight channel split on the front.
                        const int split = peak > 0.55f ? block : 0;
                        const auto* red = (useB ? db : da).getPixelPointer (juce::jmin (W - 1, bx + split), by);
                        const juce::uint8 pixel[4] = { (juce::uint8) juce::jmin (255, src[0] + heat / 2),
                                                       (juce::uint8) juce::jmin (255, src[1] + heat / 2),
                                                       (juce::uint8) juce::jmin (255, red[2] + heat), 255 };
                        for (int y = by; y < juce::jmin (by + block, ty + th); ++y)
                            for (int x = bx; x < juce::jmin (bx + block, tx + tw); ++x)
                                std::memcpy (dout.getPixelPointer (x, y), pixel, 4);
                    }
            }
    }

    /** Rack: blanking plates close row by row like machined shutters, each with a lit edge and a contact shadow. */
    static void composeLouver (const juce::Image::BitmapData& da, const juce::Image::BitmapData& db, juce::Image::BitmapData& dout,
                               int W, int H, float t)
    {
        const int unit = juce::jmax (24, H / 18), count = (H + unit - 1) / unit;
        for (int y = 0; y < H; ++y)
        {
            const int row = y / unit;
            const float start = 0.62f * (float) row / (float) juce::jmax (1, count - 1);
            const float local = juce::jlimit (0.0f, 1.0f, (t - start) / 0.38f);
            const float e = 1.0f - std::pow (1.0f - local, 3.0f);
            const int offset = y - row * unit;
            const float centre = (float) unit * 0.5f, reveal = centre * e;
            const float gap = std::abs ((float) offset + 0.5f - centre);
            const bool showB = local >= 1.0f || gap <= reveal;

            std::memcpy (dout.getLinePointer (y), (showB ? db : da).getLinePointer (y), (size_t) W * 4);

            if (local > 0.0f && local < 1.0f)
            {
                const float toEdge = reveal - gap;
                int add = 0, shade = 0;
                const float fadeOut = 1.0f - e; // the lit edge calms down as the plate seats
                if (showB && toEdge < 1.0f) add = (int) (58.0f * fadeOut);
                else if (showB && toEdge < 8.0f) add = (int) (16.0f * fadeOut * (1.0f - (toEdge - 1.0f) / 7.0f));
                else if (! showB && -toEdge < 18.0f) shade = (int) (150.0f * (1.0f + toEdge / 18.0f));
                if (add > 0 || shade > 0)
                {
                    auto* po = dout.getLinePointer (y);
                    for (int i = 0; i < W * 4; i += 4)
                        for (int c = 0; c < 3; ++c)
                            po[i + c] = (juce::uint8) juce::jlimit (0, 255, ((int) po[i + c] * (256 - shade) >> 8) + add);
                }
            }
        }
    }

    /** Light and dark: a glass lens expands from the toggle and refracts the new picture along its rim. */
    static void composeLens (const juce::Image::BitmapData& da, const juce::Image::BitmapData& db, juce::Image::BitmapData& dout,
                             int W, int H, float t, juce::Point<float> origin)
    {
        const float rx = juce::jmax (origin.x, (float) W - origin.x), ry = juce::jmax (origin.y, (float) H - origin.y);
        const float reach = std::sqrt (rx * rx + ry * ry) + 60.0f;
        const float e = t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow (-2.0f * t + 2.0f, 3.0f) * 0.5f;
        const float front = e * reach, rim = 44.0f;
        const int tile = 16;

        for (int ty = 0; ty < H; ty += tile)
            for (int tx = 0; tx < W; tx += tile)
            {
                const int tw = juce::jmin (tile, W - tx), th = juce::jmin (tile, H - ty);
                const float d = origin.getDistanceFrom ({ (float) tx + (float) tw * 0.5f, (float) ty + (float) th * 0.5f });
                if (d + 12.0f < front - rim || d - 12.0f > front)
                {
                    const auto& source = d < front ? db : da;
                    for (int y = ty; y < ty + th; ++y)
                        std::memcpy (dout.getPixelPointer (tx, y), source.getPixelPointer (tx, y), (size_t) tw * 4);
                    continue;
                }

                for (int y = ty; y < ty + th; ++y)
                    for (int x = tx; x < tx + tw; ++x)
                    {
                        const float dx = (float) x - origin.x, dy = (float) y - origin.y;
                        const float dist = std::sqrt (dx * dx + dy * dy);
                        auto* po = dout.getPixelPointer (x, y);
                        if (dist >= front) { std::memcpy (po, da.getPixelPointer (x, y), 4); continue; }
                        const float depth = (front - dist) / rim;
                        if (depth >= 1.0f) { std::memcpy (po, db.getPixelPointer (x, y), 4); continue; }
                        const float bend = (1.0f - depth) * (1.0f - depth) * 15.0f / juce::jmax (1.0f, dist);
                        const int sx = juce::jlimit (0, W - 1, (int) ((float) x - dx * bend));
                        const int sy = juce::jlimit (0, H - 1, (int) ((float) y - dy * bend));
                        const auto* src = db.getPixelPointer (sx, sy);
                        const int light = (int) (64.0f * (1.0f - depth) * (1.0f - depth) * (1.0f - depth));
                        for (int c = 0; c < 3; ++c) po[c] = (juce::uint8) juce::jmin (255, src[c] + light);
                        po[3] = 255;
                    }
            }
    }

    // ------------------------------------------------------------ live overlays
    void drawHeroImage (juce::Graphics& g, const Plugin& q, const HeroSlot& s) const
    {
        if (! q.hero.isValid() || s.alpha <= 0.002f || s.crop.isEmpty()) return;
        juce::Graphics::ScopedSaveState state (g);
        juce::Path path;
        path.addRoundedRectangle (s.area, s.radius);
        g.reduceClipRegion (path);
        g.setOpacity (s.alpha);
        const bool pixelArt = q.hero.getWidth() < 600 && s.area.getWidth() >= (float) s.crop.getWidth();
        g.setImageResamplingQuality (pixelArt ? juce::Graphics::lowResamplingQuality : juce::Graphics::mediumResamplingQuality);
        const auto part = q.hero.getClippedImage (s.crop);
        g.drawImageTransformed (part, juce::AffineTransform::scale (s.area.getWidth() / (float) s.crop.getWidth(),
                                                                    s.area.getHeight() / (float) s.crop.getHeight())
                                          .translated (s.area.getX(), s.area.getY()));
    }

    void drawFlyers (juce::Graphics& g) const
    {
        if (flyers.empty()) return;
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (gridClip.getSmallestIntegerContainer());
        for (auto& f : flyers)
        {
            const auto now = flyerNow (f);
            const float local = juce::jlimit (0.0f, 1.0f, (morphTime - f.delay) / (1.0f - f.delay));
            const float lift = std::sin (juce::MathConstants<float>::pi * local) * now.alpha;
            if (lift > 0.02f && f.from.area != f.to.area)
                for (int layer = 3; layer >= 1; --layer)
                {
                    g.setColour (juce::Colours::black.withAlpha (0.075f * lift));
                    g.fillRoundedRectangle (now.area.expanded ((float) layer * 4.0f).translated (0, 6.0f + (float) layer * 3.0f), now.radius + (float) layer * 4.0f);
                }
            drawHeroImage (g, model.plugins[(size_t) f.plugin], now);
            if (lift > 0.02f)
            {
                g.setColour (model.plugins[(size_t) f.plugin].accent.withAlpha (0.55f * lift));
                g.drawRoundedRectangle (now.area, now.radius, 1.2f);
            }
        }
    }

    void drawHover (juce::Graphics& g) const
    {
        if (detailAmount > 0.01f || searchAmount > 0.01f) return;
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (gridClip.getSmallestIntegerContainer());
        const auto t = theme();

        for (auto& [index, card] : cardRects)
        {
            const auto& q = model.plugins[(size_t) index];
            const float h = q.hover;
            if (h <= 0.004f) continue;
            const auto slot = heroSlots.find (index);

            if (t == Theme::glass)
            {
                if (slot != heroSlots.end())
                {
                    auto zoom = slot->second;
                    zoom.crop = zoom.crop.reduced (juce::roundToInt ((float) zoom.crop.getWidth() * 0.035f * h),
                                                   juce::roundToInt ((float) zoom.crop.getHeight() * 0.035f * h));
                    drawHeroImage (g, q, zoom);
                }
                juce::Path path;
                path.addRoundedRectangle (card, 16.0f);
                {
                    juce::Graphics::ScopedSaveState clip (g);
                    g.reduceClipRegion (path);
                    g.setGradientFill ({ juce::Colours::white.withAlpha (0.13f * h), mousePos.x, mousePos.y,
                                         juce::Colours::transparentWhite, mousePos.x + 190.0f, mousePos.y, true });
                    g.fillRect (card);
                }
                g.setGradientFill ({ q.accent.withAlpha (0.95f * h), mousePos.x, mousePos.y,
                                     q.accent.withAlpha (0.16f * h), mousePos.x + 300.0f, mousePos.y, true });
                g.strokePath (path, juce::PathStrokeType (1.4f));
            }
            else if (t == Theme::pixel)
            {
                const int gap = juce::roundToInt ((1.0f - h) * 8.0f) & ~1;
                const auto o = card.expanded (2.0f + (float) gap).getSmallestIntegerContainer();
                const int arm = 18, thick = 4;
                g.setColour (q.accent.withAlpha (juce::jmin (1.0f, h * 1.4f)));
                for (int sx = 0; sx < 2; ++sx)
                    for (int sy = 0; sy < 2; ++sy)
                    {
                        const int x = sx == 0 ? o.getX() : o.getRight() - arm, y = sy == 0 ? o.getY() : o.getBottom() - thick;
                        const int vx = sx == 0 ? o.getX() : o.getRight() - thick, vy = sy == 0 ? o.getY() : o.getBottom() - arm;
                        g.fillRect (x, y, arm, thick);
                        g.fillRect (vx, vy, thick, arm);
                    }
            }
            else
            {
                const float x = juce::jlimit (card.getX(), card.getRight(), mousePos.x);
                juce::Graphics::ScopedSaveState clip (g);
                g.reduceClipRegion (card.getSmallestIntegerContainer());
                g.setGradientFill ({ juce::Colours::white.withAlpha (0.0f), x - 150.0f, 0, juce::Colours::white.withAlpha (0.12f * h), x, 0, false });
                g.fillRect (card.withLeft (x - 150.0f).withRight (x));
                g.setGradientFill ({ juce::Colours::white.withAlpha (0.12f * h), x, 0, juce::Colours::white.withAlpha (0.0f), x + 150.0f, 0, false });
                g.fillRect (card.withLeft (x).withRight (x + 150.0f));
                g.setColour (juce::Colour (0xffffb238).withAlpha (0.65f * h));
                g.drawRect (card, 1.0f);
            }
        }
    }

    void drawDetailFlight (juce::Graphics& g) const
    {
        if (detailAmount <= 0.001f || detailAmount >= 0.999f || ! juce::isPositiveAndBelow (detailIndex, (int) model.plugins.size()) || morphing)
            return;
        const auto source = heroSlots.find (detailIndex);
        if (source == heroSlots.end() || sheetHero.area.isEmpty()) return;
        const float e = 1.0f - std::pow (1.0f - detailAmount, 3.0f);
        const auto lerp = [e] (float a, float b) { return a + (b - a) * e; };
        const auto& a = source->second;
        const auto& b = sheetHero;
        HeroSlot now;
        now.area = { lerp (a.area.getX(), b.area.getX()), lerp (a.area.getY(), b.area.getY()),
                     lerp (a.area.getWidth(), b.area.getWidth()), lerp (a.area.getHeight(), b.area.getHeight()) };
        now.crop = { juce::roundToInt (lerp ((float) a.crop.getX(), (float) b.crop.getX())), juce::roundToInt (lerp ((float) a.crop.getY(), (float) b.crop.getY())),
                     juce::jmax (1, juce::roundToInt (lerp ((float) a.crop.getWidth(), (float) b.crop.getWidth()))),
                     juce::jmax (1, juce::roundToInt (lerp ((float) a.crop.getHeight(), (float) b.crop.getHeight()))) };
        now.radius = lerp (a.radius, b.radius);
        drawHeroImage (g, model.plugins[(size_t) detailIndex], now);
    }

    void drawAmbient (juce::Graphics& g) const
    {
        if (theme() != Theme::pixel || morphing) return;
        const int W = getWidth(), H = getHeight();
        for (int i = 0; i < 34; ++i)
        {
            const float speed = 8.0f + (float) (i * 7 % 13) * 2.4f;
            const int rise = (int) std::fmod (clock * speed + (double) i * 137.0, (double) H);
            const int sway = (int) (std::sin (clock * 0.8 + (double) i) * 5.0);
            const int x = (((i * 197 + sway) % W) + W) % W & ~1, y = (H - rise) & ~1;
            const float life = (float) rise / (float) H;
            g.setColour (juce::Colour (i % 3 == 0 ? 0xffff3b3b : 0xffb3121f).withAlpha (0.75f * (1.0f - life)));
            g.fillRect (x, y, 2, 2);
        }
        const float roll = (float) std::fmod (clock * 54.0, (double) H + 160.0) - 160.0f;
        g.setGradientFill ({ juce::Colours::transparentWhite, 0, roll, juce::Colours::white.withAlpha (0.028f), 0, roll + 150.0f, false });
        g.fillRect (0.0f, roll, (float) W, 152.0f);
    }

    void drawAfterglow (juce::Graphics& g) const
    {
        if (morphing || afterglow >= 1.0f) return;
        const float W = (float) getWidth(), H = (float) getHeight(), a = afterglow, fade = (1.0f - a) * (1.0f - a);
        switch (theme())
        {
            case Theme::pixel:
            {
                // CRT settling: a bright raster line runs down and leaves a short phosphor trail.
                const int y = (int) (a * 1.5f * H) & ~1;
                g.setGradientFill ({ juce::Colours::transparentWhite, 0, (float) y - 90.0f, juce::Colour (0xffff5a5a).withAlpha (0.16f * fade), 0, (float) y, false });
                g.fillRect (0.0f, (float) y - 90.0f, W, 90.0f);
                g.setColour (juce::Colours::white.withAlpha (0.55f * fade));
                g.fillRect (0, y, getWidth(), 2);
                break;
            }
            case Theme::rack:
            {
                // A studio light glides across the metal once.
                const float x = -260.0f + (W + 520.0f) * (a * a * (3.0f - 2.0f * a));
                juce::Path band;
                band.addQuadrilateral (x - 70, 0, x + 70, 0, x - 110, H, x - 250, H);
                g.setGradientFill ({ juce::Colours::white.withAlpha (0.0f), x - 200, 0, juce::Colours::white.withAlpha (0.13f * std::sin (a * juce::MathConstants<float>::pi)), x - 40, 0, false });
                g.fillPath (band);
                break;
            }
            case Theme::glass:
            default:
                g.setGradientFill ({ juce::Colours::white.withAlpha (0.11f * fade), glowOrigin.x, glowOrigin.y,
                                     juce::Colours::transparentWhite, glowOrigin.x + 300.0f + 620.0f * a, glowOrigin.y, true });
                g.fillAll();
                break;
        }
    }

    // ------------------------------------------------------------ layout and drawing
    void drawScene (Painter& p)
    {
        hits.clear();
        heroSlots.clear();
        cardRects.clear();
        p.background();

        const float W = (float) getWidth(), H = (float) getHeight(), margin = 14.0f, railWidth = 236.0f;
        const Rect rail (margin, margin, railWidth, H - margin * 2);
        const Rect main (rail.getRight() + 20.0f, margin, W - rail.getRight() - 20.0f - margin, H - margin * 2);
        auto gridArea = Rect (main.getX() - 8, main.getY() + 86, main.getWidth() + 16, main.getHeight() - 86);
        if (p.getTheme() == Theme::pixel) gridArea = gridArea.withTrimmedBottom (32);
        gridClip = gridArea;

        if (p.getTheme() == Theme::pixel) p.pixelSigil (Rect (main.getRight() - 340, main.getY(), 300, main.getHeight()));
        p.beginClip (gridArea);
        if (p.getTheme() == Theme::rack) drawRackBay (p, gridArea.reduced (8, 0));
        else drawGrid (p, gridArea.reduced (8, 0));
        p.endClip (gridArea);
        if (p.getTheme() == Theme::pixel)
        {
            if (p.getTheme() == Theme::pixel) p.pixelSigil (Rect (main.getRight() - 340, main.getY(), 300, 84));
            const int count = (int) visible().size();
            p.pixelStatus (Rect (main.getX(), main.getBottom() - 26, main.getWidth(), 26),
                           juce::String (count) + " modules loaded   " + juce::String (model.updateCount()) + " updates waiting   system nominal");
        }

        drawRail (p, rail);
        drawTop (p, main.withHeight (74));
        drawJobBar (p, main);

        if (detailAmount > 0.001f && juce::isPositiveAndBelow (detailIndex, (int) model.plugins.size()))
            drawDetail (p, W, H);
        if (searchAmount > 0.001f)
            drawSearch (p, W, H);
        if (toastAmount > 0.001f)
            drawToast (p, W, H);
    }

    void drawRail (Painter& p, Rect r)
    {
        p.panel (r, 20.0f);
        const float inset = p.getTheme() == Theme::rack ? 30.0f : 22.0f;
        p.logo (Rect (r.getX() + inset, r.getY() + 22, r.getWidth() - inset * 2, 34));
        p.text ("Plugin Launcher", Rect (r.getX() + inset, r.getY() + 54, r.getWidth() - inset * 2, 18), Role::label, juce::Justification::centredLeft, p.muted());

        float y = r.getY() + 92;
        const auto item = [&] (int index, const juce::String& label, Icon icon, int count)
        {
            const Rect row (r.getX() + 12, y, r.getWidth() - 24, 40);
            p.navItem (row, label, icon, nav == index, hoverOf (Act::nav, index), count);
            hits.push_back ({ row, Act::nav, index });
            y += 44;
        };
        const auto section = [&] (const juce::String& label)
        {
            y += 10;
            p.text (label, Rect (r.getX() + 24, y, 150, 18), Role::label, juce::Justification::centredLeft, p.muted());
            y += 24;
        };

        item (0, "All plugins", Icon::grid, 0);
        section ("Series");
        item (1, model.series[0].name, Icon::flame, 0);
        item (2, model.series[1].name, Icon::rack, 0);
        section ("Library");
        item (3, "Installed", Icon::box, 0);
        item (4, "Updates", Icon::refresh, model.updateCount());

        const float bottom = r.getBottom() - 18;
        p.divider (Rect (r.getX() + 18, bottom - 74, r.getWidth() - 36, 1));
        const float segment = (r.getWidth() - 36) / 3.0f;
        const juce::StringArray names { "Auto", "Light", "Dark" };
        for (int i = 0; i < 3; ++i)
        {
            const Rect button (r.getX() + 18 + (float) i * segment, bottom - 32, segment - 3, 32);
            p.button (button, names[i], mode == i ? Btn::primary : Btn::quiet, hoverOf (Act::mode, i), p.accent());
            hits.push_back ({ button, Act::mode, i });
        }
        p.text ("Demo data, no connection", Rect (r.getX() + 18, bottom - 64, r.getWidth() - 36, 22), Role::label, juce::Justification::centred, p.muted());
    }

    void drawTop (Painter& p, Rect r)
    {
        const auto cards = visible();
        p.text (navTitle(), Rect (r.getX(), r.getY() + 2, r.getWidth() - 480, 40), Role::title, juce::Justification::centredLeft, p.fg());
        p.text (navSubtitle ((int) cards.size()), Rect (r.getX(), r.getY() + 44, r.getWidth() - 480, 22), Role::body, juce::Justification::centredLeft, p.muted());

        const Rect search (r.getRight() - 310, r.getY() + 8, 310, 46);
        const float hover = hoverOf (Act::openSearch, 0);
        if (p.getTheme() == Theme::rack)
        {
            p.vfd (search, hover > 0.5f ? "SEARCH ALL PLUGINS  _" : "SEARCH ALL PLUGINS", p.accent());
            p.text ("Ctrl K", Rect (search.getRight() - 64, search.getY(), 54, 46), Role::label, juce::Justification::centredRight, p.accent().withAlpha (0.65f));
        }
        else
        {
            p.panel (search, 13.0f, hover > 0.5f);
            p.icon (Icon::search, Rect (search.getX() + 15, search.getCentreY() - 8, 16, 16), hover > 0.5f ? p.fg() : p.muted());
            p.text ("Search all plugins", Rect (search.getX() + 42, search.getY(), 190, 46), Role::body, juce::Justification::centredLeft, p.muted());
            const float keyWidth = p.getTheme() == Theme::pixel ? 66.0f : 50.0f;
            const Rect key (search.getRight() - keyWidth - 11, search.getCentreY() - 12, keyWidth, 24);
            p.button (key, "Ctrl K", Btn::disabled, 0.0f, p.accent());
        }
        hits.push_back ({ search, Act::openSearch, 0 });

        const int updates = model.updateCount();
        if (updates > 0)
        {
            const Rect all (search.getX() - 148, search.getY() + 3, 136, 40);
            p.button (all, "Update all  " + juce::String (updates), Btn::primary, hoverOf (Act::updateAll, 0), p.accent());
            hits.push_back ({ all, Act::updateAll, 0 });
        }
    }

    void drawJobBar (Painter& p, Rect main)
    {
        float total = 0.0f;
        int jobs = 0;
        for (auto& q : model.plugins)
            if (q.busy()) { total += q.progress; ++jobs; }
        if (jobs > 0)
            p.bar (Rect (main.getX(), main.getY() + 77, main.getWidth(), 3), total / (float) jobs, p.accent());
    }

    void drawGrid (Painter& p, Rect r)
    {
        const auto cards = visible();
        const bool pixel = p.getTheme() == Theme::pixel;
        const float gap = pixel ? 12.0f : 14.0f, cardHeight = pixel ? 276.0f : 286.0f;
        const int columns = juce::jmax (1, (int) ((r.getWidth() + gap) / ((pixel ? 306.0f : 234.0f) + gap)));
        const float cardWidth = std::floor ((r.getWidth() - gap * (float) (columns - 1)) / (float) columns);
        const int rows = ((int) cards.size() + columns - 1) / columns;
        maxScroll = juce::jmax (0.0f, (float) rows * (cardHeight + gap) + 8.0f - r.getHeight());
        scrollTarget = juce::jlimit (0.0f, maxScroll, scrollTarget);
        scroll = juce::jlimit (0.0f, maxScroll, scroll);

        if (cards.empty())
        {
            const Rect centre = r.withSizeKeepingCentre (320, 120).translated (0, -60);
            p.icon (Icon::check, Rect (centre.getCentreX() - 14, centre.getY(), 28, 28), p.accent());
            p.text ("Everything is up to date", centre.withTrimmedTop (42).withHeight (26), Role::heading, juce::Justification::centred, p.fg());
            p.text ("New versions will appear here.", centre.withTrimmedTop (70).withHeight (22), Role::body, juce::Justification::centred, p.muted());
        }

        for (int n = 0; n < (int) cards.size(); ++n)
        {
            const float x = r.getX() + (float) (n % columns) * (cardWidth + gap);
            const float y = std::round (r.getY() + 4 + (float) (n / columns) * (cardHeight + gap) - scroll);
            if (y + cardHeight < r.getY() - 10 || y > r.getBottom() + 10) continue;
            const Rect card (x, y, cardWidth, cardHeight);
            if (pixel) drawPixelCard (p, card, cards[(size_t) n], n + 1);
            else drawGlassCard (p, card, cards[(size_t) n]);
        }
    }

    juce::String actionLabel (const Plugin& q) const
    {
        if (! q.isInstalled()) return "Install";
        if (q.hasUpdate()) return "Update";
        return "Up to date";
    }

    juce::String versionLabel (const Plugin& q) const
    {
        if (q.hasUpdate()) return q.installed + " > " + q.latest;
        return "v" + (q.isInstalled() ? q.installed : q.latest);
    }

    void placeHero (Painter& p, const Plugin& q, int index, Rect slot, float radius)
    {
        heroSlots[index] = { slot, heroCrop (q, slot, p.getTheme()), radius, 1.0f };
        const bool lifted = index == detailIndex && detailAmount > 0.001f && detailAmount < 0.999f; // it is in flight
        p.hero (q, slot, radius, drawHeroes && ! lifted);
    }

    void drawProgress (Painter& p, const Plugin& q, Rect row)
    {
        p.text ((q.hasUpdate() ? "Updating  " : "Installing  ") + juce::String ((int) (q.progress * 100.0f)) + " %",
                row.withHeight (18), Role::small, juce::Justification::centredLeft, p.fg());
        p.bar (Rect (row.getX(), row.getY() + 23, row.getWidth(), 5), q.progress, q.accent);
    }

    void addCardHits (Rect card, int index)
    {
        cardRects[index] = card;
        hits.push_back ({ card.getIntersection (gridClip), Act::card, index });
    }

    void drawAction (Painter& p, const Plugin& q, int index, Rect action, juce::Colour tint)
    {
        const bool enabled = ! q.isInstalled() || q.hasUpdate();
        p.button (action, actionLabel (q), enabled ? Btn::primary : Btn::disabled, hoverOf (Act::primary, index), tint);
        if (enabled) hits.push_back ({ action.getIntersection (gridClip), Act::primary, index });
    }

    void drawStatusChip (Painter& p, const Plugin& q, Rect hero)
    {
        juce::String label;
        juce::Colour tint;
        if (q.busy())            { label = "Working";   tint = q.accent; }
        else if (q.hasUpdate())  { label = "Update";    tint = juce::Colour (0xffffb020); }
        else if (q.isInstalled()) { label = "Installed"; tint = juce::Colour (0xff35d07f); }
        else return;
        const float width = p.chipWidth (label);
        p.chip (Rect (hero.getRight() - width - 7, hero.getY() + 7, width, 22), label, tint);
    }

    void drawGlassCard (Painter& p, Rect r, int index)
    {
        const auto& q = model.plugins[(size_t) index];
        p.panel (r, 16.0f);
        addCardHits (r, index);

        const Rect slot (r.getX() + 7, r.getY() + 7, r.getWidth() - 14, 138);
        placeHero (p, q, index, slot, 11.0f);
        drawStatusChip (p, q, slot);

        const float x = r.getX() + 16, width = r.getWidth() - 32;
        p.text (q.name, Rect (x, r.getY() + 154, width - 86, 24), Role::heading, juce::Justification::centredLeft, p.fg());
        p.text (q.category, Rect (r.getRight() - 16 - 100, r.getY() + 154, 100, 24), Role::label, juce::Justification::centredRight, p.muted());
        p.text (q.description, Rect (x, r.getY() + 181, width, 40), Role::body, juce::Justification::topLeft, p.muted(), 2);

        const float rowY = r.getBottom() - 47;
        if (q.busy()) { drawProgress (p, q, Rect (x, rowY + 2, width, 30)); return; }
        p.text (versionLabel (q), Rect (x, rowY, 104, 32), Role::small, juce::Justification::centredLeft, q.hasUpdate() ? p.fg() : p.muted());
        drawAction (p, q, index, Rect (r.getRight() - 16 - 90, rowY, 90, 32), q.hasUpdate() ? q.accent : p.accent());
    }

    void drawPixelCard (Painter& p, Rect r, int index, int number)
    {
        const auto& q = model.plugins[(size_t) index];
        p.cartridge (r, number, q.name, q.type == "instrument" ? "INST" : "FX", q.accent, false);
        addCardHits (r, index);

        const Rect slot (r.getX() + 8, r.getY() + 34, r.getWidth() - 16, 154);
        placeHero (p, q, index, slot, 0.0f);
        drawStatusChip (p, q, slot);

        const float x = r.getX() + 10, width = r.getWidth() - 20;
        p.text (q.description, Rect (x, r.getY() + 198, width, 30), Role::body, juce::Justification::topLeft, p.muted(), 2);
        const float rowY = r.getBottom() - 42;
        if (q.busy()) { drawProgress (p, q, Rect (x, rowY + 2, width, 30)); return; }
        p.text (versionLabel (q), Rect (x, rowY, 130, 32), Role::small, juce::Justification::centredLeft, q.hasUpdate() ? p.fg() : p.muted());
        drawAction (p, q, index, Rect (r.getRight() - 10 - 104, rowY, 104, 32), q.accent);
    }

    /** Studio Series: a real rack. Each unit is its faceplate with a 1U service strip, the rest of the bay is blanked off. */
    void drawRackBay (Painter& p, Rect r)
    {
        const auto units = visible();
        const float railWidth = 26.0f, unitHeight = 34.0f;
        const Rect bay = r.withTrimmedLeft (railWidth).withTrimmedRight (railWidth);
        float y = r.getY() + 2 - scroll;

        for (int index : units)
        {
            const auto& q = model.plugins[(size_t) index];
            const float faceHeight = q.hero.isValid() ? std::round (bay.getWidth() * (float) q.hero.getHeight() / (float) q.hero.getWidth()) : 240.0f;
            const Rect face (bay.getX(), y, bay.getWidth(), faceHeight);
            const Rect strip (bay.getX(), face.getBottom() + 2, bay.getWidth(), unitHeight * 2.0f);
            const Rect whole = face.getUnion (strip);
            placeHero (p, q, index, face, 0.0f);
            p.panel (strip, 0.0f);
            addCardHits (whole, index);

            const float cy = strip.getCentreY();
            float x = strip.getX() + 34;
            const auto lamp = [&] (const juce::String& label, bool on, juce::Colour c)
            {
                p.led (x + 5, cy - 10, on, c);
                p.text (label, Rect (x - 18, cy + 1, 46, 16), Role::label, juce::Justification::centred, p.muted());
                x += 54;
            };
            lamp ("Power", q.isInstalled(), juce::Colour (0xff35d07f));
            lamp ("Update", q.hasUpdate(), juce::Colour (0xffffb238));
            lamp ("Busy", q.busy(), juce::Colour (0xffff5a3c));

            const juce::String status = q.busy() ? (q.hasUpdate() ? "UPDATING " : "INSTALLING ") + juce::String ((int) (q.progress * 100.0f)) + "%"
                                                 : q.name + "  " + versionLabel (q) + (q.hasUpdate() ? "  READY" : q.isInstalled() ? "  OK" : "  NOT INSTALLED");
            const Rect display (x + 4, cy - 18, strip.getRight() - x - 184, 36);
            p.vfd (display, status, p.accent());
            if (q.busy()) p.bar (display.withTop (display.getBottom() - 3).reduced (3, 0), q.progress, p.accent());
            else drawAction (p, q, index, Rect (strip.getRight() - 164, cy - 17, 128, 34), p.accent());
            y = strip.getBottom() + 3;
        }

        const float contentBottom = y + scroll;
        int blank = 0;
        while (y < r.getBottom() + unitHeight)
        {
            const float size = blank % 3 == 1 ? unitHeight * 2.0f : unitHeight;
            p.blankPanel (Rect (bay.getX(), y, bay.getWidth(), size - 2.0f), blank);
            y += size;
            ++blank;
        }
        maxScroll = juce::jmax (0.0f, contentBottom - r.getBottom());
        scrollTarget = juce::jlimit (0.0f, maxScroll, scrollTarget);
        scroll = juce::jlimit (0.0f, maxScroll, scroll);

        p.rackRail (Rect (r.getX(), r.getY(), railWidth - 2, r.getHeight()), unitHeight);
        p.rackRail (Rect (r.getRight() - railWidth + 2, r.getY(), railWidth - 2, r.getHeight()), unitHeight);
    }

    void drawDetail (Painter& p, float W, float H)
    {
        const auto& q = model.plugins[(size_t) detailIndex];
        p.scrim (detailAmount);
        if (detailOpen) hits.push_back ({ Rect (0, 0, W, H), Act::closeOverlay, 0 });

        const float width = 478.0f, eased = 1.0f - std::pow (1.0f - detailAmount, 3.0f);
        const float homeX = W - 14 - width;
        const Rect r (std::round (homeX + (1.0f - eased) * (width + 34)), 14, width, H - 28);
        p.panel (r, 22.0f, true);
        if (detailOpen) hits.push_back ({ r, Act::block, 0 });

        const float inset = p.getTheme() == Theme::rack ? 32.0f : 24.0f;
        const float x = r.getX() + inset, column = r.getWidth() - inset * 2;
        const Rect slot (x, r.getY() + (p.getTheme() == Theme::rack ? 30.0f : 20.0f), column, 212);
        const auto finalSlot = slot.withX (homeX + inset);
        sheetHero = { finalSlot, heroCrop (q, finalSlot, p.getTheme()), p.getTheme() == Theme::glass ? 13.0f : 0.0f, 1.0f };
        p.hero (q, slot, sheetHero.radius, drawHeroes && detailAmount >= 0.999f);
        drawStatusChip (p, q, slot);

        const Rect close (slot.getX() + 8, slot.getY() + 8, 32, 30);
        p.iconButton (close, Icon::close, hoverOf (Act::closeOverlay, 1));
        if (detailOpen) hits.push_back ({ close, Act::closeOverlay, 1 });

        float y = slot.getBottom() + 16;
        p.text (q.name, Rect (x, y, column, 40), Role::title, juce::Justification::centredLeft, p.fg());
        y += 40;
        p.text (model.seriesName (q.series) + "  /  " + q.category, Rect (x, y, column, 20), Role::small, juce::Justification::centredLeft, p.muted());
        y += 30;
        p.text (q.description, Rect (x, y, column, 38), Role::body, juce::Justification::topLeft, p.fg(), 2);
        y += 44;
        p.divider (Rect (x, y, column, 1));
        y += 10;
        const auto row = [&] (const juce::String& key, const juce::String& value)
        {
            p.text (key, Rect (x, y, 130, 24), Role::small, juce::Justification::centredLeft, p.muted());
            p.text (value, Rect (x + 130, y, column - 130, 24), Role::small, juce::Justification::centredRight, p.fg());
            y += 26;
        };
        row ("Type", q.type.substring (0, 1).toUpperCase() + q.type.substring (1));
        row ("Installed", q.isInstalled() ? q.installed : "Not installed");
        row ("Latest", q.latest);
        row ("Size", juce::String (q.sizeMB, 1) + " MB");
        y += 6;
        p.divider (Rect (x, y, column, 1));
        y += 10;
        p.text ("What's new", Rect (x, y, column, 24), Role::heading, juce::Justification::centredLeft, p.fg());
        y += 26;
        p.text (q.notes, Rect (x, y, column, 38), Role::body, juce::Justification::topLeft, p.muted(), 2);

        const float bottom = r.getBottom() - (p.getTheme() == Theme::rack ? 30.0f : 22.0f);
        if (q.busy())
        {
            p.text ("Working  " + juce::String ((int) (q.progress * 100.0f)) + " %", Rect (x, bottom - 36, column, 20), Role::small, juce::Justification::centredLeft, p.fg());
            p.bar (Rect (x, bottom - 10, column, 7), q.progress, q.accent);
            return;
        }

        const bool enabled = ! q.isInstalled() || q.hasUpdate();
        const float mainWidth = q.isInstalled() ? column - 126 : column;
        const Rect action (x, bottom - 42, mainWidth, 42);
        const auto tint = p.getTheme() == Theme::pixel ? q.accent : p.accent();
        p.button (action, actionLabel (q), enabled ? Btn::primary : Btn::disabled, hoverOf (Act::primary, detailIndex), tint);
        if (enabled && detailOpen) hits.push_back ({ action, Act::primary, detailIndex });
        if (q.isInstalled())
        {
            const Rect remove (action.getRight() + 10, bottom - 42, 116, 42);
            p.button (remove, "Uninstall", Btn::danger, hoverOf (Act::uninstall, detailIndex), p.accent());
            if (detailOpen) hits.push_back ({ remove, Act::uninstall, detailIndex });
        }
    }

    void drawSearch (Painter& p, float W, float H)
    {
        p.scrim (searchAmount);
        if (searchOpen) hits.push_back ({ Rect (0, 0, W, H), Act::closeOverlay, 0 });

        const auto results = model.search (query);
        const int shown = juce::jmin (7, (int) results.size());
        const float width = juce::jmin (700.0f, W - 80.0f), rowHeight = 62.0f;
        const float height = 74.0f + juce::jmax (1.0f, (float) shown) * rowHeight + 44.0f;
        const float settle = 1.0f - searchAmount;
        const float scaleWidth = width * (1.0f - settle * 0.03f);
        const Rect r (std::round ((W - scaleWidth) * 0.5f), std::round (70.0f - settle * 18.0f), std::round (scaleWidth), height);
        p.panel (r, 20.0f, true);
        if (searchOpen) hits.push_back ({ r, Act::block, 0 });

        const float inset = p.getTheme() == Theme::rack ? 30.0f : 22.0f;
        p.icon (Icon::search, Rect (r.getX() + inset, r.getY() + 28, 18, 18), p.accent());
        const Rect input (r.getX() + inset + 30, r.getY() + 14, r.getWidth() - inset * 2 - 92, 46);
        if (query.isEmpty())
            p.text ("Search every series", input, Role::heading, juce::Justification::centredLeft, p.muted());
        else
            p.text (query, input, Role::heading, juce::Justification::centredLeft, p.fg());
        if (caretOn && searchOpen)
            p.caret (Rect (input.getX() + (query.isEmpty() ? 0.0f : p.textWidth (query, Role::heading)) + 2, input.getCentreY() - 11, 1.5f, 22), p.accent());
        p.button (Rect (r.getRight() - inset - 46, r.getY() + 25, 46, 24), "Esc", Btn::disabled, 0.0f, p.accent());
        p.divider (Rect (r.getX() + 16, r.getY() + 72, r.getWidth() - 32, 1));

        float y = r.getY() + 76;
        if (shown == 0)
            p.text ("No plugin found", Rect (r.getX(), y, r.getWidth(), rowHeight), Role::body, juce::Justification::centred, p.muted());

        for (int i = 0; i < shown; ++i)
        {
            const int index = results[(size_t) i];
            const auto& q = model.plugins[(size_t) index];
            const Rect row (r.getX() + 12, y + 3, r.getWidth() - 24, rowHeight - 6);
            const bool selected = i == searchIndex || hoverOf (Act::result, index) > 0.0f;
            if (selected) p.navItem (row, {}, Icon::search, true, 0.0f, 0);
            const Rect thumb (row.getX() + 7, row.getY() + 6, 76, 44);
            p.hero (q, thumb, p.getTheme() == Theme::glass ? 7.0f : 0.0f);
            p.text (q.name, Rect (thumb.getRight() + 13, row.getY() + 6, 240, 22), Role::heading, juce::Justification::centredLeft, p.fg());
            p.text (q.category + "  /  " + q.description, Rect (thumb.getRight() + 13, row.getY() + 30, row.getWidth() - 270, 18), Role::label, juce::Justification::centredLeft, p.muted());
            p.text (model.seriesName (q.series), Rect (row.getRight() - 150, row.getY(), 138, row.getHeight()), Role::small, juce::Justification::centredRight, selected ? p.fg() : p.muted());
            if (searchOpen) hits.push_back ({ row, Act::result, index });
            y += rowHeight;
        }

        p.text ("Up and Down to move     Enter to open     Esc to close", Rect (r.getX() + inset, r.getBottom() - 36, r.getWidth() - inset * 2, 26), Role::label, juce::Justification::centredLeft, p.muted());
    }

    void drawToast (Painter& p, float W, float H)
    {
        const float width = juce::jmax (260.0f, p.textWidth (toastText, Role::small) + 76.0f);
        const float e = 1.0f - std::pow (1.0f - toastAmount, 3.0f);
        const Rect r (W - 24 - width, H - 22 - 52 + (1.0f - e) * 86.0f, width, 52);
        p.panel (r, 14.0f, true);
        p.icon (Icon::check, Rect (r.getX() + (p.getTheme() == Theme::rack ? 30.0f : 18.0f), r.getCentreY() - 8, 16, 16), p.accent());
        p.text (toastText, r.withTrimmedLeft (p.getTheme() == Theme::rack ? 56.0f : 46.0f).withTrimmedRight (14), Role::small, juce::Justification::centredLeft, p.fg());
    }

    Model model;
    Materials materials;
    juce::VBlankAttachment vblank;
    juce::Image frame, morphFrom, morphTo;
    std::vector<Hit> hits;
    std::vector<Flyer> flyers;
    std::map<int, HeroSlot> heroSlots;
    std::map<int, Rect> cardRects;
    HeroSlot sheetHero;
    std::pair<Act, int> hovered { Act::none, -1 };

    int nav = 0, mode = 0, detailIndex = -1, searchIndex = 0, pixelStep = 0;
    bool detailOpen = false, searchOpen = false, sceneDirty = true, overlayDirty = false, morphing = false, morphFlies = true;
    bool caretOn = true, animationsOff = false, pendingIntro = true, drawHeroes = true;
    float detailAmount = 0.0f, searchAmount = 0.0f, scroll = 0.0f, scrollTarget = 0.0f, maxScroll = 0.0f;
    float morphTime = 0.0f, morphDuration = 0.8f, renderScale = 1.0f, afterglow = 1.0f, toastAmount = 0.0f, toastTimer = 0.0f;
    Fx morphFx = Fx::fade;
    juce::Point<float> morphOrigin, glowOrigin, mousePos;
    Rect gridClip;
    juce::String query, toastText;
    double lastTick = 0.0, clock = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (View)
};
} // namespace nfl
