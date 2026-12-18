#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

/** Phase-2 stand-in: JUCE's generic parameter editor so the DSP can be tested in a DAW. Phase 3 replaces it with the
    photoreal 3U faceplate and the animated plate window (shared/studioui). */
class LaminaEditor : public juce::GenericAudioProcessorEditor
{
public:
    explicit LaminaEditor (LaminaProcessor& p) : juce::GenericAudioProcessorEditor (p) { setSize (520, 720); }
};
