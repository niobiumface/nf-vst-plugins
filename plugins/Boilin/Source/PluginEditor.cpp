#include "PluginEditor.h"

#include "presets/PresetManager.h"
#include "ui/HeatMapping.h"
#include "ui/PixelFont.h"
#include "ui/PixelScaler.h"

namespace
{

int knobFrame (float value, float minValue, float maxValue, int lastFrame)
{
    const float norm = juce::jlimit (0.0f, 1.0f, (value - minValue) / (maxValue - minValue));
    return juce::jlimit (0, lastFrame, (int) std::lround (norm * (float) lastFrame));
}

void putIndex (juce::Image::BitmapData& dest, int x, int y, const boilin::Palette4& palette, uint8_t index)
{
    if (index == 255 || x < 0 || y < 0 || x >= dest.width || y >= dest.height)
        return;

    const auto& rgb = palette.c[index];
    auto* pixel = reinterpret_cast<juce::PixelARGB*> (dest.getPixelPointer (x, y));
    pixel->setARGB (255, rgb.r, rgb.g, rgb.b);
}

void fillIndex (juce::Image::BitmapData& dest, juce::Rectangle<int> area, const boilin::Palette4& palette, uint8_t index)
{
    for (int y = area.getY(); y < area.getBottom(); ++y)
        for (int x = area.getX(); x < area.getRight(); ++x)
            putIndex (dest, x, y, palette, index);
}

void blitIndex (juce::Image::BitmapData& dest, const boilin::IndexImage& image, int dx, int dy, const boilin::Palette4& palette)
{
    if (image.index.empty())
        return;

    for (int y = 0; y < image.height; ++y)
        for (int x = 0; x < image.width; ++x)
            putIndex (dest, dx + x, dy + y, palette, image.at (x, y));
}

void blitStripFrame (juce::Image::BitmapData& dest,
                     const boilin::IndexImage& strip,
                     int frame,
                     int frameSize,
                     int dx,
                     int dy,
                     const boilin::Palette4& palette)
{
    if (strip.index.empty() || frameSize <= 0)
        return;

    const int y0 = juce::jlimit (0, std::max (0, strip.height - frameSize), frame * frameSize);
    for (int y = 0; y < frameSize; ++y)
        for (int x = 0; x < frameSize && x < strip.width; ++x)
            putIndex (dest, dx + x, dy + y, palette, strip.at (x, y0 + y));
}

float rawValue (const juce::AudioProcessorValueTreeState& state, const char* id, float fallback)
{
    if (auto* raw = state.getRawParameterValue (id))
        return raw->load();
    return fallback;
}

} // namespace

BoilinAudioProcessorEditor::BoilinAudioProcessorEditor (BoilinAudioProcessor& processor)
    : AudioProcessorEditor (&processor),
      audioProcessor (processor)
{
    setLookAndFeel (&lookAndFeel);
    setOpaque (true);
    setResizable (false, false);
    setWantsKeyboardFocus (true);

    addAndMakeVisible (scene);
    addAndMakeVisible (heatKnob);
    addAndMakeVisible (colorKnob);
    addAndMakeVisible (inKnob);
    addAndMakeVisible (outKnob);
    addAndMakeVisible (bypassButton);

    heatAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, boilin::ParamIDs::heat, heatKnob);
    colorAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, boilin::ParamIDs::color, colorKnob);
    inAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, boilin::ParamIDs::inGain, inKnob);
    outAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, boilin::ParamIDs::outGain, outKnob);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, boilin::ParamIDs::bypass, bypassButton);

    heatKnob.setDoubleClickReturnValue (true, 0.0);
    colorKnob.setDoubleClickReturnValue (true, 50.0);
    inKnob.setDoubleClickReturnValue (true, 0.0);
    outKnob.setDoubleClickReturnValue (true, 0.0);

    heatKnob.onTextEntry = [this] (boilin::KnobStrip& knob) { editKnobValue (knob); };
    colorKnob.onTextEntry = heatKnob.onTextEntry;
    inKnob.onTextEntry = heatKnob.onTextEntry;
    outKnob.onTextEntry = heatKnob.onTextEntry;
    bypassButton.onRightClick = [this] { showContextMenu(); };

    processor.apvts.addParameterListener (boilin::ParamIDs::heat, this);
    processor.apvts.addParameterListener (boilin::ParamIDs::color, this);
    processor.apvts.addParameterListener (boilin::ParamIDs::inGain, this);
    processor.apvts.addParameterListener (boilin::ParamIDs::outGain, this);
    processor.apvts.addParameterListener (boilin::ParamIDs::bypass, this);

    const int scale = currentScale();
    setSize (240 * scale, 186 * scale);
    updateAnimationTimer();
}

BoilinAudioProcessorEditor::~BoilinAudioProcessorEditor()
{
    stopTimer();
    cancelPendingUpdate();
    audioProcessor.apvts.removeParameterListener (boilin::ParamIDs::heat, this);
    audioProcessor.apvts.removeParameterListener (boilin::ParamIDs::color, this);
    audioProcessor.apvts.removeParameterListener (boilin::ParamIDs::inGain, this);
    audioProcessor.apvts.removeParameterListener (boilin::ParamIDs::outGain, this);
    audioProcessor.apvts.removeParameterListener (boilin::ParamIDs::bypass, this);
    setLookAndFeel (nullptr);
}

int BoilinAudioProcessorEditor::currentScale() const noexcept
{
    return juce::jlimit (1, 5, audioProcessor.getUiScale());
}

void BoilinAudioProcessorEditor::paint (juce::Graphics& g)
{
    updateAnimationTimer();
    ensureCache();
    g.fillAll (juce::Colour (0xff0f380f));
    if (cache.isValid())
        boilin::PixelScaler::blit (g, cache, 0, 0);
}

void BoilinAudioProcessorEditor::resized()
{
    const int scale = currentScale();
    scene.setBounds (0, 20 * scale, 240 * scale, 124 * scale);

    auto place = [scale] (juce::Component& component, int centreX, int centreY, int radius)
    {
        const int size = radius * 2;
        component.setBounds ((centreX - radius) * scale, (centreY - radius) * scale, size * scale, size * scale);
    };

    place (heatKnob, 72, 170, 13);
    place (colorKnob, 168, 170, 13);
    place (inKnob, 20, 172, 7);
    place (outKnob, 220, 172, 7);
    bypassButton.setBounds (111 * scale, 160 * scale, 18 * scale, 10 * scale);
    cacheScale = -1;
}

void BoilinAudioProcessorEditor::mouseDown (const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
    {
        showContextMenu();
        return;
    }

    const int scale = currentScale();
    if (juce::Rectangle<int> (60 * scale, 0, 120 * scale, 19 * scale).contains (event.getPosition()))
        showPresetMenu();
}

void BoilinAudioProcessorEditor::visibilityChanged()
{
    updateAnimationTimer();
}

bool BoilinAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    const auto command = juce::ModifierKeys::commandModifier;
    if (key == juce::KeyPress ('z', command, 0))
    {
        audioProcessor.undoManager.undo();
        return true;
    }
    if (key == juce::KeyPress ('y', command, 0))
    {
        audioProcessor.undoManager.redo();
        return true;
    }
    return false;
}

void BoilinAudioProcessorEditor::parameterChanged (const juce::String&, float)
{
    triggerAsyncUpdate();
}

void BoilinAudioProcessorEditor::handleAsyncUpdate()
{
    updateAnimationTimer();
    repaint();
}

void BoilinAudioProcessorEditor::timerCallback()
{
    if (! isShowing() || ! audioProcessor.getAnimate())
    {
        stopTimer();
        return;
    }

    tickAnimationForTest();
}

void BoilinAudioProcessorEditor::tickAnimationForTest()
{
    scene.advance();
    const auto dirty = sprites.dirtyRect (scene.getLevel());
    const int scale = currentScale();
    cacheFrame = -1;
    if (dirty.isEmpty())
        repaint();
    else
        repaint (dirty.getX() * scale, (dirty.getY() + 20) * scale, dirty.getWidth() * scale, dirty.getHeight() * scale);
}

void BoilinAudioProcessorEditor::updateAnimationTimer()
{
    const float heat = rawValue (audioProcessor.apvts, boilin::ParamIDs::heat, 0.0f);
    const bool bypass = rawValue (audioProcessor.apvts, boilin::ParamIDs::bypass, 0.0f) >= 0.5f;
    const int level = bypass ? 0 : heatToLevel (heat);
    scene.setLevel (level, sprites.framesDiffer (level));

    const bool run = audioProcessor.getAnimate() && ! bypass && isShowing() && scene.shouldAnimate();
    if (run && ! isTimerRunning())
        startTimerHz (8);
    else if (! run && isTimerRunning())
        stopTimer();
}

void BoilinAudioProcessorEditor::ensureCache()
{
    const int scale = currentScale();
    const float heat = rawValue (audioProcessor.apvts, boilin::ParamIDs::heat, 0.0f);
    const float color = rawValue (audioProcessor.apvts, boilin::ParamIDs::color, 50.0f);
    const float inGain = rawValue (audioProcessor.apvts, boilin::ParamIDs::inGain, 0.0f);
    const float outGain = rawValue (audioProcessor.apvts, boilin::ParamIDs::outGain, 0.0f);
    const bool bypass = rawValue (audioProcessor.apvts, boilin::ParamIDs::bypass, 0.0f) >= 0.5f;
    const bool smooth = audioProcessor.getSmoothHeat();
    const int level = bypass ? 0 : heatToLevel (heat);
    scene.setLevel (level, sprites.framesDiffer (level));
    const int frame = bypass ? 0 : scene.getFrame();
    const int colorStep = boilin::PaletteSwap::stepFor (color);
    const int heatShown = (int) std::lround (juce::jlimit (0.0f, 100.0f, heat));
    const int colorShown = (int) std::lround (juce::jlimit (0.0f, 100.0f, color));

    const bool sameChrome = cache.isValid()
                          && native.isValid()
                          && cacheScale == scale
                          && cacheLevel == level
                          && cacheColor == colorStep
                          && cacheBypass == (bypass ? 1 : 0)
                          && cacheHeatShown == heatShown
                          && cacheColorShown == colorShown
                          && cacheSmooth == smooth
                          && cache.getWidth() == getWidth()
                          && cache.getHeight() == getHeight();

    if (sameChrome && cacheFrame == frame)
        return;

    if (sameChrome)
    {
        const auto dirty = sprites.dirtyRect (level);
        const auto& palette = palettes.at (colorStep);
        const auto& image = sprites.scene (level, frame);
        if (! dirty.isEmpty() && ! image.index.empty())
        {
            juce::PixelARGB swatch[4];
            for (int i = 0; i < 4; ++i)
            {
                const auto argb = palette.argb (i);
                swatch[i].setARGB (255, (juce::uint8) ((argb >> 16) & 0xff), (juce::uint8) ((argb >> 8) & 0xff), (juce::uint8) (argb & 0xff));
            }

            juce::Image::BitmapData dest (cache, juce::Image::BitmapData::readWrite);
            for (int y = dirty.getY(); y < dirty.getBottom(); ++y)
            {
                for (int x = dirty.getX(); x < dirty.getRight(); ++x)
                {
                    const auto index = image.at (x, y);
                    if (index > 3)
                        continue;
                    const int wx = x * scale;
                    const int wy = (y + 20) * scale;
                    for (int dy = 0; dy < scale; ++dy)
                    {
                        auto* row = dest.getLinePointer (wy + dy);
                        for (int dx = 0; dx < scale; ++dx)
                        {
                            auto* pixel = reinterpret_cast<juce::PixelARGB*> (row + (wx + dx) * dest.pixelStride);
                            *pixel = swatch[index];
                        }
                    }
                }
            }
            cacheFrame = frame;
            return;
        }
    }

    const auto& palette = palettes.at (colorStep);
    native = juce::Image (juce::Image::ARGB, 240, 186, true);
    {
        juce::Image::BitmapData pixels (native, juce::Image::BitmapData::writeOnly);
        fillIndex (pixels, { 0, 0, 240, 186 }, palette, 0);
        blitIndex (pixels, sprites.scene (level, frame), 0, 20, palette);
        blitIndex (pixels, sprites.uiFrame(), 0, 0, palette);
        blitStripFrame (pixels, sprites.heatStrip(), knobFrame (heat, 0.0f, 100.0f, 63), 24, 61, 159, palette);
        blitStripFrame (pixels, sprites.colorStrip(), knobFrame (color, 0.0f, 100.0f, 63), 24, 157, 159, palette);
        blitStripFrame (pixels, sprites.smallStrip(), knobFrame (inGain, -24.0f, 24.0f, 31), 12, 15, 167, palette);
        blitStripFrame (pixels, sprites.smallStrip(), knobFrame (outGain, -24.0f, 12.0f, 31), 12, 215, 167, palette);
        blitIndex (pixels, bypass ? sprites.bypassOn() : sprites.bypassOff(), 111, 160, palette);

        fillIndex (pixels, { 74, 136, 93, 7 }, palette, 0);
        const auto text = juce::String::formatted ("H %d%%  C %d%%", heatShown, colorShown);
        const int width = boilin::PixelFont::textWidth (text.length());
        const int textX = 74 + (93 - width) / 2;
        boilin::PixelFont::draw (pixels, text, textX, 136, palette.argb (3));
    }

    cache = boilin::PixelScaler::scale (native, scale);
    cacheScale = scale;
    cacheLevel = level;
    cacheFrame = frame;
    cacheColor = colorStep;
    cacheBypass = bypass ? 1 : 0;
    cacheHeatShown = heatShown;
    cacheColorShown = colorShown;
    cacheSmooth = smooth;
    updateAnimationTimer();
}

void BoilinAudioProcessorEditor::setPlain (const juce::String& id, float value)
{
    audioProcessor.setPlainParam (id, value);
}

void BoilinAudioProcessorEditor::editKnobValue (boilin::KnobStrip& knob)
{
    auto* window = new juce::AlertWindow (knob.getTitle(), "Enter value", juce::AlertWindow::NoIcon);
    window->addTextEditor ("value", juce::String (knob.getValue(), 1), knob.getTitle());
    window->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true,
                             juce::ModalCallbackFunction::create ([window, &knob] (int result)
                             {
                                 if (result == 1)
                                     knob.setValue (window->getTextEditorContents ("value").getFloatValue(), juce::sendNotificationSync);
                             }),
                             true);
}

void BoilinAudioProcessorEditor::showPresetMenu()
{
    juce::PopupMenu factory;
    for (int i = 0; i < boilin::PresetManager::numFactory; ++i)
        factory.addItem (i + 1, audioProcessor.getProgramName (i));

    juce::PopupMenu user;
    const auto files = boilin::PresetManager::userPresets();
    for (int i = 0; i < files.size(); ++i)
        user.addItem (100 + i, files[i].getFileNameWithoutExtension());
    if (files.isEmpty())
        user.addItem (-1, "(empty)", false);

    juce::PopupMenu menu;
    menu.addSubMenu ("Factory", factory);
    menu.addSubMenu ("User", user);
    menu.addItem (1000, "Save...");
    menu.addItem (1001, "Load...");
    menu.addItem (1002, "A/B tauschen");
    menu.addItem (1003, "A->B kopieren");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                        [this, files] (int result)
                        {
                            if (result >= 1 && result <= boilin::PresetManager::numFactory)
                                audioProcessor.setCurrentProgram (result - 1);
                            else if (result >= 100 && result < 100 + files.size())
                            {
                                if (auto xml = boilin::PresetManager::loadState (files[result - 100]))
                                    audioProcessor.loadStateXml (*xml);
                            }
                            else if (result == 1000)
                            {
                                const auto dir = boilin::PresetManager::userDirectory();
                                dir.createDirectory();
                                chooser = std::make_unique<juce::FileChooser> ("Save preset", dir.getChildFile ("Preset.boilin"), "*.boilin");
                                chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                                      [this] (const juce::FileChooser& fc)
                                                      {
                                                          const auto file = fc.getResult();
                                                          if (file == juce::File())
                                                              return;
                                                          if (auto xml = audioProcessor.createStateXml())
                                                              boilin::PresetManager::saveState (file, *xml);
                                                      });
                            }
                            else if (result == 1001)
                            {
                                chooser = std::make_unique<juce::FileChooser> ("Load preset", boilin::PresetManager::userDirectory(), "*.boilin");
                                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                                      [this] (const juce::FileChooser& fc)
                                                      {
                                                          if (auto xml = boilin::PresetManager::loadState (fc.getResult()))
                                                              audioProcessor.loadStateXml (*xml);
                                                      });
                            }
                            else if (result == 1002)
                                audioProcessor.swapAB();
                            else if (result == 1003)
                                audioProcessor.copyAToB();
                        });
}

void BoilinAudioProcessorEditor::showContextMenu()
{
    juce::PopupMenu mix;
    for (float value : { 0.0f, 25.0f, 50.0f, 75.0f, 100.0f })
        mix.addItem (3000 + (int) value, juce::String ((int) value) + " %");

    juce::PopupMenu ceiling;
    ceiling.addItem (3200, "-6 dBFS");
    ceiling.addItem (3201, "-3 dBFS");
    ceiling.addItem (3202, "-1 dBFS");
    ceiling.addItem (3203, "-0.3 dBFS");
    ceiling.addItem (3204, "0 dBFS");

    juce::PopupMenu oversampling;
    oversampling.addItem (3300, "Off", true, rawValue (audioProcessor.apvts, boilin::ParamIDs::os, 1.0f) < 0.5f);
    oversampling.addItem (3301, "2x", true, std::abs (rawValue (audioProcessor.apvts, boilin::ParamIDs::os, 1.0f) - 1.0f) < 0.25f);
    oversampling.addItem (3302, "4x", true, rawValue (audioProcessor.apvts, boilin::ParamIDs::os, 1.0f) > 1.5f);

    juce::PopupMenu scaleMenu;
    const int scale = juce::jlimit (2, 5, audioProcessor.getUiScale());
    for (int value = 2; value <= 5; ++value)
        scaleMenu.addItem (2300 + value, juce::String (value) + "x", true, value == scale);

    juce::PopupMenu menu;
    menu.addSubMenu ("Mix", mix);
    menu.addSubMenu ("Ceiling", ceiling);
    menu.addItem (2400, "Auto Gain", true, rawValue (audioProcessor.apvts, boilin::ParamIDs::autoGain, 1.0f) >= 0.5f);
    menu.addSubMenu ("Oversampling", oversampling);
    menu.addSubMenu ("UI size", scaleMenu);
    menu.addItem (2401, "Animation", true, audioProcessor.getAnimate());
    menu.addItem (2402, "Smooth heat", true, audioProcessor.getSmoothHeat());
    menu.addItem (2403, "Reset all");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                        [this] (int result)
                        {
                            if (result >= 3000 && result <= 3100 && (result - 3000) % 25 == 0)
                                setPlain (boilin::ParamIDs::mix, (float) (result - 3000));
                            else if (result == 3200) setPlain (boilin::ParamIDs::ceiling, -6.0f);
                            else if (result == 3201) setPlain (boilin::ParamIDs::ceiling, -3.0f);
                            else if (result == 3202) setPlain (boilin::ParamIDs::ceiling, -1.0f);
                            else if (result == 3203) setPlain (boilin::ParamIDs::ceiling, -0.3f);
                            else if (result == 3204) setPlain (boilin::ParamIDs::ceiling, 0.0f);
                            else if (result >= 3300 && result <= 3302) setPlain (boilin::ParamIDs::os, (float) (result - 3300));
                            else if (result >= 2302 && result <= 2305)
                            {
                                audioProcessor.setUiScale (result - 2300);
                                setSize (240 * currentScale(), 186 * currentScale());
                            }
                            else if (result == 2400)
                                setPlain (boilin::ParamIDs::autoGain, rawValue (audioProcessor.apvts, boilin::ParamIDs::autoGain, 1.0f) >= 0.5f ? 0.0f : 1.0f);
                            else if (result == 2401)
                            {
                                audioProcessor.setAnimate (! audioProcessor.getAnimate());
                                updateAnimationTimer();
                            }
                            else if (result == 2402)
                                audioProcessor.setSmoothHeat (! audioProcessor.getSmoothHeat());
                            else if (result == 2403)
                            {
                                audioProcessor.setCurrentProgram (0);
                                audioProcessor.setUiScale (3);
                                audioProcessor.setAnimate (true);
                                audioProcessor.setSmoothHeat (false);
                                setSize (240 * currentScale(), 186 * currentScale());
                                updateAnimationTimer();
                            }
                            repaint();
                        });
}
