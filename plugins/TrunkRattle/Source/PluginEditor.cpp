#include "PluginEditor.h"

#include "dsp/FastMath.h"
#include "presets/PresetManager.h"
#include "ui/IndexedImage.h"
#include "ui/PixelScaler.h"
#include "ui/WarmthFx.h"

#include <cmath>

namespace
{
juce::RangedAudioParameter& ranged (juce::AudioProcessorValueTreeState& apvts, const char* id)
{
    return *dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
}

juce::String percentText (float value)
{
    if (std::abs (value - std::round (value)) < 0.05f)
        return juce::String ((int) std::lround (value)) + "%";
    return juce::String (value, 1) + "%";
}

juce::String noteNameFor (int midi)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int pc = ((midi % 12) + 12) % 12;
    const int octave = midi / 12 - 2;
    return juce::String (names[pc]) + juce::String (octave);
}

int decayMilliseconds (float decay)
{
    const float d = juce::jlimit (0.0f, 100.0f, decay) / 100.0f;
    return (int) std::lround (80.0 * std::pow (50.0, (double) d));
}

int glideMilliseconds (float glide)
{
    const float g = juce::jlimit (0.0f, 100.0f, glide) / 100.0f;
    if (g <= 0.0f)
        return 0;
    return (int) std::lround (500.0 * std::pow ((double) g, 1.6));
}

int filmFrame (float normalised, int frames)
{
    return juce::jlimit (0, frames - 1, (int) std::lround (normalised * (float) (frames - 1)));
}
} // namespace

TrunkRattleAudioProcessorEditor::TrunkRattleAudioProcessorEditor (TrunkRattleAudioProcessor& processor)
    : juce::AudioProcessorEditor (&processor),
      proc (processor),
      punchKnob (ranged (processor.apvts, "punch"), 24, 13.0f),
      decayKnob (ranged (processor.apvts, "decay"), 24, 13.0f),
      driveKnob (ranged (processor.apvts, "drive"), 24, 13.0f),
      warmthKnob (ranged (processor.apvts, "warmth"), 24, 13.0f),
      toneKnob (ranged (processor.apvts, "tone"), 24, 13.0f),
      glideKnob (ranged (processor.apvts, "glide"), 24, 13.0f),
      compressKnob (ranged (processor.apvts, "compress"), 14, 8.0f),
      outKnob (ranged (processor.apvts, "out"), 14, 8.0f),
      subButton (ranged (processor.apvts, "sub"))
{
    bank.load();
    setLookAndFeel (&lookAndFeel);
    setResizable (false, false);
    setWantsKeyboardFocus (true);

    addAndMakeVisible (scene);
    addAndMakeVisible (punchKnob);
    addAndMakeVisible (decayKnob);
    addAndMakeVisible (driveKnob);
    addAndMakeVisible (warmthKnob);
    addAndMakeVisible (toneKnob);
    addAndMakeVisible (glideKnob);
    addAndMakeVisible (compressKnob);
    addAndMakeVisible (outKnob);
    addAndMakeVisible (subButton);

    scene.onClick = [this] { triggerPreviewNote (36); };
    scene.onPopup = [this] { showContextMenu(); };

    auto bind = [this] (KnobStrip& knob, const char* id)
    {
        knob.onChanged = [this, id] { onControlMoved (id); };
    };

    bind (punchKnob, "punch");
    bind (decayKnob, "decay");
    bind (driveKnob, "drive");
    bind (warmthKnob, "warmth");
    bind (toneKnob, "tone");
    bind (glideKnob, "glide");
    bind (compressKnob, "compress");
    bind (outKnob, "out");
    subButton.onChanged = [this] { onControlMoved ("sub"); };

    stateA = proc.apvts.copyState();
    stateB = stateA.createCopy();
    scale = proc.getUiScale();
    applyScale (scale);
    proc.registerEditor (this);
    if (proc.currentEnvLevel.load() > 0.02f || proc.currentHeard.load() > 0.02f)
        startTimerHz (15);
}

TrunkRattleAudioProcessorEditor::~TrunkRattleAudioProcessorEditor()
{
    proc.unregisterEditor (this);
    stopTimer();
    setLookAndFeel (nullptr);
}

void TrunkRattleAudioProcessorEditor::ensureAnimating()
{
    if (! isTimerRunning())
        startTimerHz (15);
}

void TrunkRattleAudioProcessorEditor::applyScale (int newScale)
{
    scale = juce::jlimit (2, 5, newScale);
    proc.setUiScale (scale);
    punchKnob.setScale (scale);
    decayKnob.setScale (scale);
    driveKnob.setScale (scale);
    warmthKnob.setScale (scale);
    toneKnob.setScale (scale);
    glideKnob.setScale (scale);
    compressKnob.setScale (scale);
    outKnob.setScale (scale);
    setSize (260 * scale, 200 * scale);
    layoutChildren();
}

void TrunkRattleAudioProcessorEditor::layoutChildren()
{
    const auto place = [this] (juce::Component& child, int x, int y, int w, int h)
    {
        child.setBounds (x * scale, y * scale, w * scale, h * scale);
    };

    place (scene, 18, 28, 224, 88);
    place (punchKnob, 19, 133, 24, 24);
    place (decayKnob, 59, 133, 24, 24);
    place (driveKnob, 99, 133, 24, 24);
    place (warmthKnob, 137, 133, 24, 24);
    place (toneKnob, 177, 133, 24, 24);
    place (glideKnob, 217, 133, 24, 24);
    place (subButton, 64, 177, 20, 14);
    place (compressKnob, 155, 177, 14, 14);
    place (outKnob, 225, 177, 14, 14);
}

void TrunkRattleAudioProcessorEditor::resized()
{
    layoutChildren();
}

float TrunkRattleAudioProcessorEditor::rawValue (const char* id) const
{
    if (auto* raw = proc.apvts.getRawParameterValue (id))
        return raw->load();
    return 0.0f;
}

void TrunkRattleAudioProcessorEditor::triggerPreviewNote (int midiNote)
{
    proc.requestUiNote (midiNote);
    noteLatch = 24;
    plaque = formatPlaque();
    if (! isTimerRunning())
        startTimerHz (15);
    grabKeyboardFocus();
    repaint();
}

void TrunkRattleAudioProcessorEditor::onControlMoved (const char* id)
{
    previewId = id;
    previewHold = 12;
    const float punch = rawValue ("punch");
    const float drive = rawValue ("drive");
    if (previewId == "punch" || previewId == "drive")
        previewIntensity = rawValue (id);
    else
        previewIntensity = std::max (punch, drive);

    plaque = formatPlaque();
    if (! isTimerRunning())
        startTimerHz (15);
    repaint();
}

juce::String TrunkRattleAudioProcessorEditor::formatPlaque() const
{
    if (previewHold > 0)
    {
        if (previewId == "decay")
            return "DECAY " + juce::String (decayMilliseconds (rawValue ("decay"))) + "MS";
        if (previewId == "glide")
            return "GLIDE " + juce::String (glideMilliseconds (rawValue ("glide"))) + "MS";
        if (previewId == "out")
        {
            const float value = rawValue ("out");
            auto text = juce::String (value, 1);
            if (value >= 0.0f)
                text = "+" + text;
            return "OUT " + text + "DB";
        }
        if (previewId == "sub")
            return rawValue ("sub") >= 0.5f ? "SUB ON" : "SUB OFF";
        if (previewId == "punch")
            return "PUNCH " + percentText (rawValue ("punch"));
        if (previewId == "drive")
            return "DRIVE " + percentText (rawValue ("drive"));
        if (previewId == "warmth")
            return "WARMTH " + percentText (rawValue ("warmth"));
        if (previewId == "tone")
            return "TONE " + percentText (rawValue ("tone"));
        if (previewId == "compress")
            return "COMPRESS " + percentText (rawValue ("compress"));
    }

    const float env = proc.currentEnvLevel.load();
    if (env > 0.02f || noteLatch > 0)
    {
        const int note = proc.lastActiveMidiNote.load();
        const int shown = note >= 0 ? note : 36;
        float hz = tr::midiToHz ((float) shown);
        if (rawValue ("sub") >= 0.5f)
            hz *= 0.5f;
        return "NOTE " + noteNameFor (shown) + "  " + juce::String (hz, 1) + "HZ";
    }

    return "CLICK TRUNK = C1";
}

void TrunkRattleAudioProcessorEditor::advanceAnimation()
{
    const float env = proc.currentEnvLevel.load();
    const float heard = std::max (env, proc.currentHeard.load());
    const float punch = rawValue ("punch");
    const float drive = rawValue ("drive");
    bool active = false;
    bool fromSound = false;
    float intensity = 0.0f;

    if (heard > 0.02f)
    {
        const float amount = 0.60f + 0.40f * std::max (punch, drive) / 100.0f;
        intensity = juce::jlimit (0.0f, 1.0f, heard * amount) * 100.0f;
        active = true;
        fromSound = true;
    }
    else if (previewHold > 0)
    {
        intensity = previewIntensity;
        active = true;
        --previewHold;
    }

    if (noteLatch > 0)
        --noteLatch;

    if (! active)
    {
        level = 0;
        animFrame = 0;
        plaque = formatPlaque();
        if (noteLatch <= 0 && previewHold <= 0)
        {
            if (isTimerRunning())
                stopTimer();
        }
        else if (! isTimerRunning())
        {
            startTimerHz (15);
        }
        repaint();
        return;
    }

    level = rattleToLevel (intensity);
    if (! proc.animate.load())
    {
        animFrame = 0;
    }
    else if (fromSound)
    {
        const float phase = proc.currentPhase.load();
        const float shake = intensity / 100.0f;
        if (shake >= 0.22f)
        {
            if (phase < 0.125f || phase >= 0.875f)
                animFrame = 0;
            else if (phase < 0.5f)
                animFrame = 1;
            else
                animFrame = 2;
        }
        else
        {
            animFrame = 0;
        }
    }
    else
    {
        static const int sequence[] = { 0, 1, 0, 2 };
        animFrame = sequence[sequencePos & 3];
        ++sequencePos;
    }

    if (! isTimerRunning())
        startTimerHz (15);

    plaque = formatPlaque();
    repaint();
}

void TrunkRattleAudioProcessorEditor::timerCallback()
{
    advanceAnimation();
}

void TrunkRattleAudioProcessorEditor::compose (juce::Image& native) const
{
    native.clear (native.getBounds(), juce::Colours::transparentBlack);

    int remap[20];
    const bool shift = proc.warmthFx.load();
    const int stage = warmthStageFor (rawValue ("warmth"));
    for (int i = 0; i < 20; ++i)
        remap[i] = shift ? warmthRemapIndex (i, stage) : i;

    if (bank.loaded)
    {
        bank.scene (level, animFrame).stamp (native, 18, 28, remap);
        bank.frameImage().stamp (native, 0, 0, nullptr);

        const auto stampKnob = [&] (const KnobStrip& knob, int x, int y, const IndexedImage& strip, int framePx, int frames)
        {
            const int frame = filmFrame (knob.parameter.getValue(), frames);
            strip.stampRect (native, x, y, 0, frame * framePx, framePx, framePx);
        };

        stampKnob (punchKnob, 19, 133, bank.goldStrip(), 24, 64);
        stampKnob (decayKnob, 59, 133, bank.goldStrip(), 24, 64);
        stampKnob (driveKnob, 99, 133, bank.goldStrip(), 24, 64);
        stampKnob (warmthKnob, 137, 133, bank.goldStrip(), 24, 64);
        stampKnob (toneKnob, 177, 133, bank.goldStrip(), 24, 64);
        stampKnob (glideKnob, 217, 133, bank.goldStrip(), 24, 64);
        stampKnob (compressKnob, 155, 177, bank.smallStrip(), 14, 32);
        stampKnob (outKnob, 225, 177, bank.smallStrip(), 14, 32);

        const auto& subImage = rawValue ("sub") >= 0.5f ? bank.subOn() : bank.subOff();
        subImage.stamp (native, 64, 177, nullptr);
    }

    const auto text = plaque.isEmpty() ? formatPlaque() : plaque;
    const int width = PixelFont::textWidth (text.length());
    const int textX = 64 + (132 - width) / 2;
    PixelFont::drawText (native, textX, 120, text, juce::Colour (0xFF3CE2F2));
    PixelFont::drawCredit (native, 218, 12);
}

void TrunkRattleAudioProcessorEditor::paint (juce::Graphics& g)
{
    juce::Image native (juce::Image::ARGB, 260, 200, true);
    compose (native);
    const auto scaled = scaleNearest (native, scale);
    g.drawImageAt (scaled, 0, 0);
}

void TrunkRattleAudioProcessorEditor::mouseDown (const juce::MouseEvent& event)
{
    grabKeyboardFocus();
    const int x = (int) (event.position.x / (float) scale);
    const int y = (int) (event.position.y / (float) scale);
    pressNative (x, y, event.mods.isPopupMenu());
}

void TrunkRattleAudioProcessorEditor::pressNative (int x, int y, bool popup)
{
    if (popup)
    {
        showContextMenu();
        return;
    }

    if (x >= 18 && x <= 241 && y >= 28 && y <= 115)
    {
        triggerPreviewNote (36);
        return;
    }

    if (x >= 44 && x <= 215 && y >= 3 && y <= 25)
        showPresetMenu();
}

bool TrunkRattleAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    if (mods.isCommandDown() && key.getKeyCode() == 'Z' && ! mods.isShiftDown())
    {
        proc.undoManager.undo();
        repaint();
        return true;
    }

    if (mods.isCommandDown() && (key.getKeyCode() == 'Y' || (key.getKeyCode() == 'Z' && mods.isShiftDown())))
    {
        proc.undoManager.redo();
        repaint();
        return true;
    }

    return false;
}

void TrunkRattleAudioProcessorEditor::showContextMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, "C1 (36)");
    menu.addItem (2, "E1 (40)");
    menu.addItem (3, "G1 (43)");
    menu.addSeparator();

    const int os = (int) std::lround (rawValue ("os"));
    menu.addItem (10, "Oversampling Off", true, os == 0);
    menu.addItem (11, "Oversampling 2x", true, os == 1);
    menu.addItem (12, "Oversampling 4x", true, os == 2);
    menu.addSeparator();
    menu.addItem (20, "UI 2x", true, scale == 2);
    menu.addItem (21, "UI 3x", true, scale == 3);
    menu.addItem (22, "UI 4x", true, scale == 4);
    menu.addItem (23, "UI 5x", true, scale == 5);
    menu.addSeparator();
    menu.addItem (30, "Animation", true, proc.animate.load());
    menu.addItem (31, "Warmth-Farbshift", true, proc.warmthFx.load());
    menu.addSeparator();
    menu.addItem (40, "Reset all");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                        [this] (int result)
                        {
                            if (result == 1) triggerPreviewNote (36);
                            else if (result == 2) triggerPreviewNote (40);
                            else if (result == 3) triggerPreviewNote (43);
                            else if (result >= 10 && result <= 12)
                                ranged (proc.apvts, "os").setValueNotifyingHost (ranged (proc.apvts, "os").convertTo0to1 ((float) (result - 10)));
                            else if (result >= 20 && result <= 23)
                                applyScale (result - 18);
                            else if (result == 30)
                                proc.animate.store (! proc.animate.load());
                            else if (result == 31)
                                proc.warmthFx.store (! proc.warmthFx.load());
                            else if (result == 40)
                            {
                                for (auto* param : proc.getParameters())
                                    if (auto* rangedParam = dynamic_cast<juce::RangedAudioParameter*> (param))
                                        rangedParam->setValueNotifyingHost (rangedParam->getDefaultValue());
                                proc.animate.store (true);
                                proc.warmthFx.store (true);
                                applyScale (3);
                            }
                            repaint();
                        });
}

void TrunkRattleAudioProcessorEditor::showPresetMenu()
{
    juce::PopupMenu factory;
    for (int i = 0; i < PresetManager::kFactoryCount; ++i)
        factory.addItem (100 + i, PresetManager::factoryName (i));

    juce::PopupMenu user;
    const auto files = PresetManager::userDirectory().findChildFiles (juce::File::findFiles, false, "*.trunkrattle");
    int userId = 200;
    juce::StringArray userPaths;
    for (const auto& file : files)
    {
        user.addItem (userId++, file.getFileNameWithoutExtension());
        userPaths.add (file.getFullPathName());
    }
    if (userPaths.isEmpty())
        user.addItem (299, "(empty)", false);

    juce::PopupMenu menu;
    menu.addSubMenu ("Factory", factory);
    menu.addSubMenu ("User", user);
    menu.addItem (1, "Save...");
    menu.addItem (2, "Load...");
    menu.addItem (3, "A/B tauschen");
    menu.addItem (4, "A->B kopieren");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                        [this, userPaths] (int result)
                        {
                            if (result >= 100 && result < 200)
                                proc.setCurrentProgram (result - 100);
                            else if (result >= 200 && result < 299)
                            {
                                const int index = result - 200;
                                if (index >= 0 && index < userPaths.size())
                                    PresetManager::loadFromFile (proc.apvts, juce::File (userPaths[index]));
                            }
                            else if (result == 1)
                            {
                                auto chooser = std::make_shared<juce::FileChooser> ("Save Trunk Rattle preset",
                                                                                     PresetManager::userDirectory(),
                                                                                     "*.trunkrattle");
                                chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                                      [this, chooser] (const juce::FileChooser& dialog)
                                                      {
                                                          auto file = dialog.getResult();
                                                          if (file == juce::File())
                                                              return;
                                                          if (! file.hasFileExtension (".trunkrattle"))
                                                              file = file.withFileExtension (".trunkrattle");
                                                          PresetManager::saveToFile (proc.apvts, file, file.getFileNameWithoutExtension());
                                                      });
                            }
                            else if (result == 2)
                            {
                                auto chooser = std::make_shared<juce::FileChooser> ("Load Trunk Rattle preset",
                                                                                     PresetManager::userDirectory(),
                                                                                     "*.trunkrattle");
                                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                                      [this, chooser] (const juce::FileChooser& dialog)
                                                      {
                                                          const auto file = dialog.getResult();
                                                          if (file != juce::File())
                                                              PresetManager::loadFromFile (proc.apvts, file);
                                                      });
                            }
                            else if (result == 3)
                            {
                                auto current = proc.apvts.copyState();
                                if (activeIsA)
                                {
                                    stateA = current;
                                    if (stateB.isValid())
                                        proc.apvts.replaceState (stateB);
                                    activeIsA = false;
                                }
                                else
                                {
                                    stateB = current;
                                    if (stateA.isValid())
                                        proc.apvts.replaceState (stateA);
                                    activeIsA = true;
                                }
                            }
                            else if (result == 4)
                            {
                                stateA = proc.apvts.copyState();
                                stateB = stateA.createCopy();
                                activeIsA = true;
                            }
                            repaint();
                        });
}
