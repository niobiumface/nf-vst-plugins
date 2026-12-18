#include "PluginEditor.h"
#include "PluginProcessor.h"


LofiMakerAudioProcessorEditor::LofiMakerAudioProcessorEditor(
    LofiMakerAudioProcessor &p)
    : AudioProcessorEditor(&p), audioProcessor(p) {
  setLookAndFeel(&lofiLookAndFeel);

  // Group 1: Vibe & Dynamics
  setupControl(driveCtrl, "Tape Drive", "DRIVE");
  setupControl(punchCtrl, "Punch", "PUNCH");
  setupControl(auraCtrl, "Aura", "AURA");
  setupControl(widthCtrl, "Width", "WIDTH");

  // Group 2: Tone & Space
  setupControl(lpfCutoffCtrl, "Cutoff", "LPF_CUTOFF");
  setupControl(lpfResoCtrl, "Reso", "LPF_RESO");
  setupControl(hpfCutoffCtrl, "Cutoff", "HPF_CUTOFF");
  setupControl(hpfResoCtrl, "Reso", "HPF_RESO");
  setupControl(bitDepthCtrl, "Bit Depth", "BIT_DEPTH");

  // Group 3: Stain & Wear
  setupControl(hissCtrl, "Hiss", "NOISE");
  setupControl(crackleCtrl, "Crackle", "CRACKLE");
  setupControl(flutterRateCtrl, "F. Rate", "WOBBLE_RATE");
  setupControl(flutterDepthCtrl, "F. Depth", "WOBBLE_DEPTH");
  setupControl(srReduceCtrl, "Degrade", "SR_REDUCE");

  // Preset Selector
  addAndMakeVisible(presetSelector);
  presetSelector.addItem("Natural", 0);
  presetSelector.addItem("Vintage Tape", 1);
  presetSelector.addItem("8-Bit Gritty", 2);
  presetSelector.addItem("Dreamy Space", 3);
  presetSelector.onChange = [this] {
    audioProcessor.loadPreset(presetSelector.getSelectedId());
  };
  presetSelector.setSelectedId(0);

  vizBuffer.setSize(1, 256);
  vizBuffer.clear();

  startTimerHz(60);
  setSize(800, 580);
}

LofiMakerAudioProcessorEditor::~LofiMakerAudioProcessorEditor() {
  setLookAndFeel(nullptr);
}

void LofiMakerAudioProcessorEditor::setupControl(ParameterControl &ctrl,
                                                 const juce::String &name,
                                                 const juce::String &paramId) {
  addAndMakeVisible(ctrl.slider);
  ctrl.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
  ctrl.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 18);
  ctrl.slider.setColour(juce::Slider::textBoxOutlineColourId,
                        juce::Colours::transparentBlack);

  addAndMakeVisible(ctrl.label);
  ctrl.label.setText(name, juce::dontSendNotification);
  ctrl.label.setFont(juce::FontOptions(13.0f, juce::Font::bold));
  ctrl.label.setJustificationType(juce::Justification::centred);

  ctrl.attachment =
      std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
          audioProcessor.apvts, paramId, ctrl.slider);
}

void LofiMakerAudioProcessorEditor::timerCallback() {
  lastLevelLeft = audioProcessor.getLevelLeft();
  lastLevelRight = audioProcessor.getLevelRight();

  float rate = audioProcessor.apvts.getRawParameterValue("WOBBLE_RATE")->load();
  reelRotation += (rate * 0.035f);

  const int numSamples = vizBuffer.getNumSamples();
  float *vizData = vizBuffer.getWritePointer(0);
  for (int i = 0; i < numSamples - 1; ++i)
    vizData[i] = vizData[i + 1];

  float targetVal = (lastLevelLeft + lastLevelRight) * 0.5f;
  vizData[numSamples - 1] =
      targetVal * (0.8f + juce::Random::getSystemRandom().nextFloat() * 0.4f);

  repaint();
}

void LofiMakerAudioProcessorEditor::paint(juce::Graphics &g) {
  auto cream = juce::Colour::fromString("FFF5EBE0");
  auto charcoal = juce::Colour::fromString("FF252422");
  auto accent = juce::Colour::fromString("FFD4A373");
  auto glass = juce::Colours::white.withAlpha(0.35f);

  // Background with subtle organic noise texture
  g.fillAll(cream);
  g.setColour(charcoal.withAlpha(0.03f));
  for (int i = 0; i < 300; ++i) {
    int x = juce::Random::getSystemRandom().nextInt(getWidth());
    int y = juce::Random::getSystemRandom().nextInt(getHeight());
    g.fillRect(x, y, 1, 1);
  }

  // --- Modern Metallic Header ---
  juce::ColourGradient headerGrad(charcoal.brighter(0.05f), 0, 0,
                                  charcoal.darker(0.1f), 0, 75, false);
  g.setGradientFill(headerGrad);
  g.fillRect(0, 0, getWidth(), 75);

  // Header shadow/border
  g.setColour(juce::Colours::black.withAlpha(0.4f));
  g.drawHorizontalLine(75, 0, getWidth());
  g.setColour(juce::Colours::white.withAlpha(0.05f));
  g.drawHorizontalLine(0, 0, getWidth());

  g.setColour(juce::Colours::white.withAlpha(0.95f));
  g.setFont(juce::FontOptions(34.0f, juce::Font::bold));
  g.drawText("LOFIMAKER PRO", 35, 0, 300, 75, juce::Justification::centredLeft);

  // --- Sections ---
  auto drawSection = [&](int x, int y, int w, int h, juce::String title,
                         juce::String desc) {
    // Shadow
    g.setColour(charcoal.withAlpha(0.08f));
    g.fillRoundedRectangle(x + 2, y + 3, w, h, 14.0f);

    // Panel
    g.setColour(juce::Colours::white.withAlpha(0.4f));
    g.fillRoundedRectangle(x, y, w, h, 14.0f);

    // Border
    g.setColour(charcoal.withAlpha(0.12f));
    g.drawRoundedRectangle(x, y, w, h, 14.0f, 1.8f);

    // Title
    g.setColour(charcoal);
    g.setFont(juce::FontOptions(22.0f, juce::Font::bold));
    g.drawText(title, x, y - 40, w, 30, juce::Justification::centred);

    // Desc
    g.setFont(juce::FontOptions(13.0f, juce::Font::italic));
    g.setColour(charcoal.withAlpha(0.55f));
    g.drawText(desc, x, y - 20, w, 20, juce::Justification::centred);
  };

  drawSection(25, 135, 230, 415, "VIBE", "Dynamics & Saturation");
  drawSection(285, 135, 230, 415, "TONE", "Filters & Imaging");
  drawSection(545, 135, 230, 415, "WEAR", "Vinyl & Tape Flutter");

  // --- High-End Visualizer ---
  auto vizArea = juce::Rectangle<int>(310, 18, 180, 40);
  g.setColour(juce::Colours::black.withAlpha(0.6f));
  g.fillRoundedRectangle(vizArea.toFloat(), 6.0f);

  // Waveform glow
  juce::Path vizPath;
  const float *vizData = vizBuffer.getReadPointer(0);
  const int numVizSamples = vizBuffer.getNumSamples();
  vizPath.startNewSubPath(vizArea.getX(), vizArea.getCentreY());
  for (int i = 0; i < numVizSamples; ++i) {
    float x = vizArea.getX() + (float)i / numVizSamples * vizArea.getWidth();
    float val = vizData[i] * vizArea.getHeight() * 0.9f;
    vizPath.lineTo(x, vizArea.getCentreY() - val * 0.5f);
  }

  // Stroke with glow
  g.setColour(accent.withAlpha(0.3f));
  g.strokePath(vizPath, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));
  g.setColour(accent);
  g.strokePath(vizPath, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));

  // Preset Background
  g.setColour(glass);
  g.fillRoundedRectangle(getWidth() - 215, 18, 190, 38, 6.0f);

  // --- Footer Branding ---
  g.setColour(charcoal.withAlpha(0.4f));
  g.setFont(juce::FontOptions(12.0f, juce::Font::plain));
  g.drawText("by N-F.pro", getWidth() - 110, getHeight() - 25, 100, 20,
             juce::Justification::centredRight);

  // Reel Animation
  auto reelArea =
      juce::Rectangle<float>(getWidth() - 85, getHeight() - 95, 65, 65);
  g.setColour(charcoal.withAlpha(0.06f));
  g.fillEllipse(reelArea);

  juce::Path reelPath;
  for (int i = 0; i < 3; ++i) {
    reelPath.addRoundedRectangle(-3.5f, -28.0f, 7.0f, 18.0f, 2.5f);
    reelPath.applyTransform(juce::AffineTransform::rotation(
        juce::MathConstants<float>::twoPi / 3.0f));
  }
  reelPath.applyTransform(juce::AffineTransform::rotation(reelRotation)
                              .translated(reelArea.getCentre()));
  g.setColour(charcoal.withAlpha(0.75f));
  g.fillPath(reelPath);

  // Center screw for reel
  g.setColour(charcoal.darker(0.3f));
  g.fillEllipse(reelArea.getCentreX() - 3, reelArea.getCentreY() - 3, 6, 6);
}

void LofiMakerAudioProcessorEditor::resized() {
  presetSelector.setBounds(getWidth() - 205, 23, 170, 28);

  auto setupPos = [&](ParameterControl &ctrl, int x, int y, int size) {
    ctrl.slider.setBounds(x, y, size, size);
    ctrl.label.setBounds(x, y - 24, size, 20);
  };

  // Col 1: Vibe
  setupPos(driveCtrl, 45, 175, 85);
  setupPos(punchCtrl, 145, 175, 85);
  setupPos(auraCtrl, 45, 305, 85);
  setupPos(widthCtrl, 145, 305, 85);

  // Col 2: Tone
  setupPos(lpfCutoffCtrl, 305, 175, 95);
  setupPos(lpfResoCtrl, 410, 175, 85);
  setupPos(hpfCutoffCtrl, 305, 305, 95);
  setupPos(hpfResoCtrl, 410, 305, 85);
  setupPos(bitDepthCtrl, 355, 435, 85);

  // Col 3: Wear
  setupPos(hissCtrl, 565, 175, 85);
  setupPos(crackleCtrl, 665, 175, 85);
  setupPos(flutterRateCtrl, 565, 305, 85);
  setupPos(flutterDepthCtrl, 665, 305, 85);
  setupPos(srReduceCtrl, 615, 435, 85);
}
