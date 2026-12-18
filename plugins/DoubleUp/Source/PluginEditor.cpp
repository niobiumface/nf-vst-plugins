#include "PluginEditor.h"

#include "dsp/FastMath.h"
#include "ui/ModeColorFx.h"
#include "ui/PixelFont.h"
#include "ui/PixelScaler.h"

namespace
{
constexpr int kSeq[4] = { 0, 1, 0, 2 };
} // namespace

DoubleUpAudioProcessorEditor::DoubleUpAudioProcessorEditor (DoubleUpAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&laf);
    setResizable (false, false);
    setWantsKeyboardFocus (true);
    native = juce::Image (juce::Image::ARGB, 260, 200, true);

    auto bindKnob = [this] (du::KnobStrip& knob, const char* id, int radius)
    {
        if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (processor.apvts.getParameter (id)))
            knob.bind (*param, radius);
        knob.onEdit = [this, id] { armPreview (id); };
        knob.onDrag = [this] (bool down)
        {
            dragging = down;
            if (down) { fast = true; startTimerHz (15); }
        };
        addAndMakeVisible (knob);
    };

    bindKnob (kIn, du::idIn, 8);
    bindKnob (kOut, du::idOut, 8);
    bindKnob (kDouble, du::idDouble, 13);
    bindKnob (kTight, du::idTight, 13);
    bindKnob (kWidth, du::idWidth, 13);
    bindKnob (kVoices, du::idVoices, 13);
    bindKnob (kTone, du::idTone, 13);
    bindKnob (kAir, du::idAir, 13);
    bindKnob (kOct, du::idOct, 8);
    bindKnob (kMix, du::idMix, 8);

    if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (processor.apvts.getParameter (du::idMode)))
        modeButton.bind (*param);
    modeButton.onEdit = [this] { armPreview (du::idMode); repaint(); };
    modeButton.setComponentID ("mode");
    addAndMakeVisible (modeButton);

    if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (processor.apvts.getParameter (du::idBypass)))
        bypassButton.bind (*param);
    bypassButton.onEdit = [this] { armPreview (du::idBypass); repaint(); };
    bypassButton.setComponentID ("bypass");
    addAndMakeVisible (bypassButton);

    booth.onTrigger = [this]
    {
        processor.triggerBoothPreview();
        testLatch = 16;
        activeControl = nullptr;
        fast = true;
        startTimerHz (15);
        repaint();
    };
    booth.onPopup = [this] { showContextMenu(); };
    booth.setComponentID ("booth");
    addAndMakeVisible (booth);

    int s = processor.uiScale.load();
    if (s < 2 || s > 5) s = 3;
    setSize (260 * s, 200 * s);
    startTimerHz (2);
}

DoubleUpAudioProcessorEditor::~DoubleUpAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

int DoubleUpAudioProcessorEditor::scaleOf() const
{
    const int s = getWidth() / 260;
    return s < 2 ? 2 : (s > 5 ? 5 : s);
}

void DoubleUpAudioProcessorEditor::place (juce::Component& c, int x, int y, int w, int h)
{
    const int s = scaleOf();
    c.setBounds (x * s, y * s, w * s, h * s);
}

void DoubleUpAudioProcessorEditor::layoutChildren()
{
    place (kIn, 16, 8, 14, 14);
    place (kOut, 232, 8, 14, 14);
    place (booth, 18, 28, 224, 88);
    place (bypassButton, 22, 117, 18, 10);
    place (kDouble, 20, 134, 24, 24);
    place (kTight, 60, 134, 24, 24);
    place (kWidth, 100, 134, 24, 24);
    place (kVoices, 138, 134, 24, 24);
    place (kTone, 178, 134, 24, 24);
    place (kAir, 218, 134, 24, 24);
    place (modeButton, 42, 177, 28, 14);
    place (kOct, 118, 178, 14, 14);
    place (kMix, 168, 178, 14, 14);
}

void DoubleUpAudioProcessorEditor::resized()
{
    const int s = scaleOf();
    processor.uiScale.store (s);
    layoutChildren();
}

float DoubleUpAudioProcessorEditor::displayedPercent() const
{
    const float d = processor.getPlain (du::idDouble);
    const float mix = processor.getPlain (du::idMix);
    const bool bypass = processor.getPlain (du::idBypass) >= 0.5f;
    if (bypass || mix <= 0.0f || d <= 0.0f)
        return 0.0f;
    if (previewHold > 0)
        return d;
    const float env = processor.currentInputEnv.load();
    if (env > 0.02f)
    {
        const float width = processor.getPlain (du::idWidth);
        const float shaped = (d / 100.0f) * (0.40f + 0.60f * env) * (0.75f + 0.25f * (width / 100.0f));
        return juce::jlimit (0.0f, 100.0f, shaped * 100.0f);
    }
    return std::round (d * 0.35f);
}

int DoubleUpAudioProcessorEditor::displayedLevel() const
{
    return du::doubleToLevel (displayedPercent());
}

int DoubleUpAudioProcessorEditor::displayedFrame() const
{
    if (! processor.animate.load())
        return 0;
    if (! fast && previewHold <= 0 && processor.currentInputEnv.load() <= 0.02f && testLatch <= 0)
        return 0;
    return kSeq[animStep & 3];
}

bool DoubleUpAudioProcessorEditor::wantsFast() const
{
    return dragging || previewHold > 0 || testLatch > 0 || processor.synthActive.load() != 0
           || processor.currentInputEnv.load() > 0.02f;
}

void DoubleUpAudioProcessorEditor::timerCallback()
{
    if (! wantsFast())
    {
        if (fast)
        {
            fast = false;
            animStep = 0;
            repaint();
            startTimerHz (2);
        }
        return;
    }
    if (! fast)
    {
        fast = true;
        startTimerHz (15);
    }
    if (previewHold > 0) --previewHold;
    if (testLatch > 0) --testLatch;
    if (processor.animate.load())
        animStep = (animStep + 1) & 3;
    else
        animStep = 0;
    repaint();
}

void DoubleUpAudioProcessorEditor::armPreview (const char* controlId)
{
    activeControl = controlId;
    previewHold = 12;
    fast = true;
    startTimerHz (15);
    repaint();
}

juce::String DoubleUpAudioProcessorEditor::plateText() const
{
    if (activeControl != nullptr && previewHold > 0)
    {
        const juce::String id (activeControl);
        if (id == du::idDouble) return "DOUBLE " + juce::String (juce::roundToInt (processor.getPlain (du::idDouble))) + "%";
        if (id == du::idTight)
        {
            const float tight = processor.getPlain (du::idTight);
            const int ms = (int) std::lround (du::lerpf (4.5f, 22.0f, 1.0f - tight / 100.0f));
            return "TIGHT " + juce::String (juce::roundToInt (tight)) + "% (" + juce::String (ms) + "MS)";
        }
        if (id == du::idWidth) return "WIDTH " + juce::String (juce::roundToInt (processor.getPlain (du::idWidth))) + "%";
        if (id == du::idVoices)
        {
            const float v = processor.getPlain (du::idVoices);
            if (v < 25.0f) return "VOICES 1 CENTER";
            if (v < 60.0f) return "VOICES 2 DOUBLE";
            return "VOICES 4 STACK";
        }
        if (id == du::idTone) return "TONE " + juce::String (juce::roundToInt (processor.getPlain (du::idTone))) + "%";
        if (id == du::idAir) return "AIR " + juce::String (juce::roundToInt (processor.getPlain (du::idAir))) + "%";
        if (id == du::idMix) return "MIX " + juce::String (juce::roundToInt (processor.getPlain (du::idMix))) + "%";
        if (id == du::idMode) return processor.getPlain (du::idMode) >= 0.5f ? "MODE: RNB" : "MODE: RAP";
        if (id == du::idOct)
        {
            const float o = processor.getPlain (du::idOct);
            const int r = juce::roundToInt (o);
            if (std::abs (o) < 3.0f) return "OCT 0% OFF";
            if (r < 0) return "OCT " + juce::String (r) + "% SUB";
            return "OCT +" + juce::String (r) + "% UP";
        }
        if (id == du::idIn || id == du::idOut)
        {
            const float db = processor.getPlain (id == du::idIn ? du::idIn : du::idOut);
            juce::String n (db, 1);
            if (db > 0.0f) n = "+" + n;
            return (id == du::idIn ? "IN " : "OUT ") + n + " DB";
        }
        if (id == du::idBypass)
            return processor.getPlain (du::idBypass) >= 0.5f ? "BYPASSED" : "DOUBLE UP";
    }
    if (testLatch > 0 || processor.synthActive.load() != 0)
        return "VOCAL TEST PHRASE";
    if (processor.getPlain (du::idBypass) >= 0.5f)
        return "BYPASSED";
    return "CLICK BOOTH = TEST";
}

int DoubleUpAudioProcessorEditor::knobFrame (const char* id, int frames) const
{
    float norm = 0.0f;
    if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (processor.apvts.getParameter (id)))
        norm = param->getValue();
    return juce::jlimit (0, frames - 1, (int) std::lround (norm * (float) (frames - 1)));
}

void DoubleUpAudioProcessorEditor::compose (juce::Image::BitmapData& bmp) const
{
    du::PixelScaler::fill (bmp, du::kArgb[0]);
    uint8_t lut[18];
    const bool rnb = processor.getPlain (du::idMode) >= 0.5f;
    const bool fx = processor.modeFx.load();
    const float tone = processor.getPlain (du::idTone);
    const float air = processor.getPlain (du::idAir);
    du::ModeColorFx::buildLut (lut, fx && rnb, fx && tone < 30.0f, fx && air > 75.0f);

    const int level = displayedLevel();
    const int frame = displayedFrame();
    du::PixelScaler::blit (bmp, 18, 28, bank.scene (level, frame), 0, 0, 224, 88, lut);
    du::PixelScaler::blit (bmp, 0, 0, bank.uiFrame(), 0, 0, 260, 200, nullptr);

    auto knob = [&] (const char* id, int x, int y, bool small)
    {
        const auto& strip = small ? bank.knobSmall() : bank.knobMain();
        const int size = small ? 14 : 24;
        const int frames = small ? 32 : 64;
        const int f = knobFrame (id, frames);
        du::PixelScaler::blit (bmp, x, y, strip, 0, f * size, size, size, nullptr);
    };
    knob (du::idIn, 16, 8, true);
    knob (du::idOut, 232, 8, true);
    knob (du::idDouble, 20, 134, false);
    knob (du::idTight, 60, 134, false);
    knob (du::idWidth, 100, 134, false);
    knob (du::idVoices, 138, 134, false);
    knob (du::idTone, 178, 134, false);
    knob (du::idAir, 218, 134, false);
    knob (du::idOct, 118, 178, true);
    knob (du::idMix, 168, 178, true);

    const bool modeRnb = processor.getPlain (du::idMode) >= 0.5f;
    const auto& modeImg = modeRnb ? bank.modeRnb() : bank.modeRap();
    du::PixelScaler::blit (bmp, 42, 177, modeImg, 0, 0, 28, 14, nullptr);
    const bool bypassed = processor.getPlain (du::idBypass) >= 0.5f;
    const auto& byp = bypassed ? bank.bypassOn() : bank.bypassOff();
    du::PixelScaler::blit (bmp, 22, 117, byp, 0, 0, 18, 10, nullptr);

    const auto text = plateText();
    const int tw = du::PixelFont::textWidth (text);
    const int tx = 64 + (132 - tw) / 2;
    const uint32_t colour = modeRnb ? du::kArgb[8] : du::kArgb[15];
    du::PixelFont::draw (bmp, tx, 120, text, colour);
}

void DoubleUpAudioProcessorEditor::paint (juce::Graphics& g)
{
    {
        juce::Image::BitmapData bmp (native, juce::Image::BitmapData::writeOnly);
        compose (bmp);
    }
    const int s = scaleOf();
    du::PixelScaler::scaleNearest (native, scaled, s);
    g.drawImageAt (scaled, 0, 0);
}

void DoubleUpAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    if (e.mods.isPopupMenu())
    {
        showContextMenu();
        return;
    }
    const int s = scaleOf();
    const int x = (int) (e.position.x / (float) s);
    const int y = (int) (e.position.y / (float) s);
    if (x >= 48 && x <= 211 && y >= 2 && y <= 25)
        showPresetMenu();
}

bool DoubleUpAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    const auto cmd = juce::ModifierKeys::commandModifier;
    if (key == juce::KeyPress ('z', cmd, 0))
    {
        processor.undoManager.undo();
        repaint();
        return true;
    }
    if (key == juce::KeyPress ('y', cmd, 0) || key == juce::KeyPress ('z', cmd | juce::ModifierKeys::shiftModifier, 0))
    {
        processor.undoManager.redo();
        repaint();
        return true;
    }
    return false;
}

void DoubleUpAudioProcessorEditor::showPresetMenu()
{
    juce::PopupMenu factory;
    for (int i = 0; i < du::PresetManager::count; ++i)
        factory.addItem (i + 1, processor.getProgramName (i));

    userFiles = processor.presetManager.listUserPresets();
    juce::PopupMenu user;
    for (int i = 0; i < userFiles.size(); ++i)
        user.addItem (1000 + i, userFiles.getReference (i).getFileNameWithoutExtension());
    if (userFiles.isEmpty())
        user.addItem (-1, "(empty)", false);

    juce::PopupMenu menu;
    menu.addSubMenu ("Factory", factory);
    menu.addSubMenu ("User", user);
    menu.addItem (200, "Save...");
    menu.addItem (201, "Load...");
    menu.addItem (202, "A/B swap");
    menu.addItem (203, "Copy A to B");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                        [this] (int result)
                        {
                            if (result >= 1 && result <= du::PresetManager::count)
                                processor.setCurrentProgram (result - 1);
                            else if (result >= 1000 && result - 1000 < userFiles.size())
                                processor.loadStateFromFile (userFiles.getReference (result - 1000));
                            else if (result == 202)
                                processor.swapAB();
                            else if (result == 203)
                                processor.copyAtoB();
                            else if (result == 200 || result == 201)
                            {
                                const bool save = result == 200;
                                const auto flags = save ? (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles)
                                                        : (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles);
                                chooser = std::make_unique<juce::FileChooser> (save ? "Save preset" : "Load preset",
                                                                                processor.presetManager.userDirectory(),
                                                                                "*.doubleup");
                                chooser->launchAsync (flags, [this, save] (const juce::FileChooser& fc)
                                {
                                    auto file = fc.getResult();
                                    if (file == juce::File())
                                        return;
                                    if (save)
                                    {
                                        if (! file.hasFileExtension ("doubleup"))
                                            file = file.withFileExtension ("doubleup");
                                        processor.saveStateToFile (file);
                                    }
                                    else
                                        processor.loadStateFromFile (file);
                                });
                            }
                            repaint();
                        });
}

void DoubleUpAudioProcessorEditor::showContextMenu()
{
    const int s = scaleOf();
    juce::PopupMenu sizes;
    for (int z = 2; z <= 5; ++z)
        sizes.addItem (10 + z, juce::String (z) + "x", true, z == s);

    juce::PopupMenu menu;
    menu.addItem (1, "Test Vocal Phrase");
    menu.addItem (2, "Kill Dry (100% Wet)", true, processor.killDry.load());
    menu.addSubMenu ("UI size", sizes);
    menu.addItem (3, "Animation", true, processor.animate.load());
    menu.addItem (4, "Mode color shift", true, processor.modeFx.load());
    menu.addSeparator();
    menu.addItem (5, "Reset all");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                        [this] (int result)
                        {
                            if (result == 1)
                            {
                                processor.triggerBoothPreview();
                                testLatch = 16;
                                fast = true;
                                startTimerHz (15);
                            }
                            else if (result == 2)
                                processor.killDry.store (! processor.killDry.load());
                            else if (result >= 12 && result <= 15)
                            {
                                const int z = result - 10;
                                processor.uiScale.store (z);
                                setSize (260 * z, 200 * z);
                            }
                            else if (result == 3)
                                processor.animate.store (! processor.animate.load());
                            else if (result == 4)
                                processor.modeFx.store (! processor.modeFx.load());
                            else if (result == 5)
                                processor.resetAll();
                            repaint();
                        });
}
