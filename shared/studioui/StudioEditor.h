#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Controls.h"
#include "StudioSplash.h"

/** Base editor of the Studio Series: a 19" faceplate of fixed aspect ratio, freely resizable (60 % .. 200 %).
    - The static panel (paint, silkscreen, screws, bezels) is ray-traced once per render scale into one image.
    - Controls draw cached sprites; only areas that change are repainted (vsync-driven).
    - Render scale = curZoom x the display's physical pixel scale, so the picture is pixel-exact on HiDPI screens.
    - While the window is being resized the old caches are drawn scaled; 180 ms after the last change everything is
      re-rendered at the new scale.
    - The STUDIO SERIES splash (studio::Splash, photoreal, shaded per frame) can run on top and dissolves into the unit. */
namespace sui
{
class StudioEditor : public juce::AudioProcessorEditor
{
public:
    StudioEditor (juce::AudioProcessor& p, int logicalW, int logicalH, float initialZoom)
        : juce::AudioProcessorEditor (p), W (logicalW), H (logicalH)
    {
        setOpaque (true);
        setResizable (true, true);
        if (auto* c = getConstrainer())
        {
            c->setFixedAspectRatio ((double) W / (double) H);
            c->setSizeLimits (juce::roundToInt (W * 0.6f), juce::roundToInt (H * 0.6f), W * 2, H * 2);
        }
        curZoom = juce::jlimit (0.6f, 2.0f, initialZoom);
        setSize (juce::roundToInt ((float) W * curZoom), juce::roundToInt ((float) H * curZoom));
    }

    float getZoom() const noexcept { return curZoom; }
    std::function<void (float)> onZoomChanged;

    /** Test hook: forces a render at the given physical scale (snapshot tool). */
    void prepareForSnapshot (float physicalScale)
    {
        physScale = physicalScale;
        ensureRendered (true);
    }
    void advanceForTest (float dt) { frame (dt); }

protected:
    /** Draw the static panel into bgImg (size W*curRs x H*curRs). Called on the message thread. */
    virtual void renderStatic (juce::Image& bgImg, float curRs) = 0;
    /** Re-render any scale-dependent caches of the subclass (meter face, overlay ...). */
    virtual void renderScaleChanged (float /*curRs*/) {}
    /** Live layers above the background and below the controls (g in component coords). */
    virtual void paintLive (juce::Graphics&, float /*curZoom*/) {}
    /** Per-frame logic. Call repaintLogical() for whatever changed. */
    virtual void tick (float /*dt*/) {}

    void addControl (Control& c) { controls.push_back (&c); }
    void repaintLogical (juce::Rectangle<float> r)
    {
        if (r.isEmpty()) return;
        repaint (r.expanded (2.0f).transformedBy (juce::AffineTransform::scale (curZoom)).getSmallestIntegerContainer());
    }
    V3 camera() const noexcept { return { (float) W * 0.5f, (float) H * 0.5f, (float) W * 2.0f }; }
    float renderScale() const noexcept { return curRs; }

    void setSplash (studio::Splash* s) { splash = s; }

    const int W, H;
    float time = 0.0f;

    void resized() override
    {
        const float z = (float) getWidth() / (float) W;
        if (std::abs (z - curZoom) > 1.0e-4f)
        {
            curZoom = z;
            resizeStamp = time;
            pendingRender = true;
            if (onZoomChanged) onZoomChanged (curZoom);
        }
    }

private:
    void ensureRendered (bool force)
    {
        const float target = curZoom * physScale;
        if (! force && bgImg.isValid() && std::abs (target - curRs) < 1.0e-3f) return;
        curRs = target;
        bgImg = juce::Image (juce::Image::ARGB, (int) std::ceil ((float) W * curRs), (int) std::ceil ((float) H * curRs), true, juce::SoftwareImageType());
        renderStatic (bgImg, curRs);
        for (auto* c : controls) c->setRenderScale (curRs, camera());
        renderScaleChanged (curRs);
        pendingRender = false;
    }

    void paint (juce::Graphics& g) override
    {
        physScale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const bool resizing = bgImg.isValid() && pendingRender && (time - resizeStamp) < 0.18f;
        if (! resizing) ensureRendered (false);

        g.setImageResamplingQuality (resizing ? juce::Graphics::mediumResamplingQuality : juce::Graphics::lowResamplingQuality);
        g.drawImageTransformed (bgImg, juce::AffineTransform::scale (curZoom / curRs));
        paintLive (g, curZoom);
        for (auto* c : controls) c->paint (g, curZoom);
        paintReadout (g);

        if (splash != nullptr && splash->isActive())
            splash->paint (g, W, H, curZoom, curZoom * physScale);
    }

    void paintReadout (juce::Graphics& g)
    {
        Control* c = captured != nullptr ? captured : hoveredC;
        readoutRect = {};
        if (c == nullptr || (splash != nullptr && splash->isActive())) return;
        const auto text = c->readout();
        if (text.isEmpty()) return;
        const juce::Font f (juce::FontOptions ("Bahnschrift", 14.0f * curZoom, juce::Font::plain));
        const float tw = juce::GlyphArrangement::getStringWidth (f, text) + 18.0f * curZoom, th = 24.0f * curZoom;
        const auto va = c->visualArea().transformedBy (juce::AffineTransform::scale (curZoom));
        auto r = juce::Rectangle<float> (tw, th).withCentre ({ va.getCentreX(), va.getY() - th * 0.2f });
        r = r.constrainedWithin (getLocalBounds().toFloat().reduced (4.0f));
        g.setColour (juce::Colour (0xe0101112));
        g.fillRoundedRectangle (r, 5.0f * curZoom);
        g.setColour (juce::Colour (0x30ffffff));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f * curZoom, 1.0f);
        g.setColour (juce::Colour (0xffe9e4d8));
        g.setFont (f);
        g.drawText (text, r, juce::Justification::centred);
        readoutRect = r;
    }

    void frame (float dt)
    {
        dt = juce::jlimit (0.0f, 0.1f, dt);
        time += dt;
        for (auto* c : controls)
        {
            const auto r = c->update (dt);
            if (! r.isEmpty()) { repaintLogical (r); repaintReadout(); }
        }
        tick (dt);
        if (splash != nullptr && (splash->isActive() || splashWasActive))
        {
            splash->update (dt);
            splashWasActive = splash->isActive();
            repaint();
        }
        if (pendingRender && time - resizeStamp >= 0.18f) repaint();
    }

    void repaintReadout()
    {
        if (! readoutRect.isEmpty()) repaint (readoutRect.expanded (2.0f).getSmallestIntegerContainer());
        if (auto* c = captured != nullptr ? captured : hoveredC)
        {
            const auto va = c->visualArea().transformedBy (juce::AffineTransform::scale (curZoom));
            repaint (juce::Rectangle<float> (va.getCentreX() - 220.0f * curZoom, va.getY() - 40.0f * curZoom, 440.0f * curZoom, 60.0f * curZoom).getSmallestIntegerContainer());
        }
    }

    Control* hit (juce::Point<float> lp) const
    {
        for (auto it = controls.rbegin(); it != controls.rend(); ++it)
            if ((*it)->hitArea.contains (lp)) return *it;
        return nullptr;
    }
    juce::Point<float> toLogical (juce::Point<float> p) const noexcept { return p / curZoom; }
    bool modal() const noexcept { return splash != nullptr && splash->isActive(); }

    void setHover (Control* c)
    {
        if (c == hoveredC) return;
        repaintReadout();
        if (hoveredC != nullptr) hoveredC->hovered = false;
        hoveredC = c;
        if (hoveredC != nullptr) hoveredC->hovered = true;
        setMouseCursor (hoveredC != nullptr ? hoveredC->cursor() : juce::MouseCursor::NormalCursor);
        repaintReadout();
    }

    void mouseMove (const juce::MouseEvent& e) override { if (! modal()) setHover (hit (toLogical (e.position))); }
    void mouseExit (const juce::MouseEvent&) override { if (captured == nullptr) setHover (nullptr); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (modal()) { splash->clicked(); return; }
        captured = hit (toLogical (e.position));
        if (captured != nullptr) { captured->mouseDown (toLogical (e.position), e.mods); repaintReadout(); }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (captured != nullptr) { captured->mouseDrag (toLogical (e.position), e.mods); repaintReadout(); }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (captured != nullptr) captured->mouseUp();
        captured = nullptr;
        repaintReadout();
        setHover (hit (toLogical (e.position)));
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (modal()) return;
        if (auto* c = hit (toLogical (e.position))) { c->mouseDoubleClick(); repaintReadout(); }
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wd) override
    {
        if (modal()) return;
        if (auto* c = hit (toLogical (e.position))) { c->mouseWheel (wd.deltaY, e.mods); repaintReadout(); }
    }


    float curZoom = 1.0f, physScale = 1.0f, curRs = 0.0f;
    float resizeStamp = -1.0f;
    bool pendingRender = false;
    juce::Image bgImg;
    std::vector<Control*> controls;
    Control* hoveredC = nullptr;
    Control* captured = nullptr;
    juce::Rectangle<float> readoutRect;
    studio::Splash* splash = nullptr;
    bool splashWasActive = false;
    double lastTs = 0.0;
    juce::VBlankAttachment vblank { this, [this] (double ts)
    {
        const float dt = lastTs > 0.0 ? (float) (ts - lastTs) : 1.0f / 60.0f;
        lastTs = ts;
        frame (dt);
    } };
};
} // namespace sui
