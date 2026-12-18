#pragma once

#include "AmpEnvelope.h"
#include "DriveStage.h"
#include "GlideProcessor.h"
#include "HalfBand.h"
#include "Oscillator808.h"
#include "PitchEnvelope.h"
#include "PunchCompressor.h"
#include "SafetyLimiter.h"
#include "SubLayer.h"
#include "ToneFilter.h"
#include "WarmthStage.h"

#include <atomic>
#include <juce_audio_basics/juce_audio_basics.h>

namespace tr
{
struct SynthParams
{
    float punch = 65.0f;
    float decay = 55.0f;
    float drive = 25.0f;
    float warmth = 40.0f;
    float tone = 60.0f;
    float glide = 20.0f;
    float compress = 35.0f;
    float outDb = 0.0f;
    float sub = 1.0f;
    int oversampling = 1;
};

class TrunkRattleSynth
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset() noexcept;
    void process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, const SynthParams& params,
                  std::atomic<float>& envOut, std::atomic<int>& lastNote, int uiNote);

    int getLatencySamples() const noexcept { return latencySamples; }
    float getEnvLevel() const noexcept { return envLevel; }
    float getVisualPhase() const noexcept { return visualPhase; }

private:
    struct Entry
    {
        int note = 0;
        bool keyHeld = false;
    };

    void handleMessage (const juce::MidiMessage& message);
    void noteOn (int note, int velocity, bool forceHard);
    void noteOff (int note);
    void releaseAll() noexcept;
    void dropSustained() noexcept;
    void renderRange (float* dest, int start, int count);
    float renderVoice() noexcept;
    void refreshSmoothers (const SynthParams& params) noexcept;
    void stepSmoothers() noexcept;
    void updateLatency() noexcept;
    void enterHardIdle() noexcept;
    bool voiceIsSilent() const noexcept;

    double sr = 48000.0;
    int maxBlock = 512;
    int latencySamples = 0;

    Oscillator808 osc;
    Oscillator808 tailOsc;
    PitchEnvelope pitch;
    AmpEnvelope amp;
    GlideProcessor glide;
    SubLayer sub;
    WarmthStage warmth;
    DriveStage drive;
    DriveStage driveUp;
    ToneFilter tone;
    PunchCompressor compressor;
    SafetyLimiter limiter;

    HalfBand half2x;
    HalfBand half4a;
    HalfBand half4b;
    juce::AudioBuffer<float> preDrive;
    juce::AudioBuffer<float> osMid;
    juce::AudioBuffer<float> osUp;
    Entry stack[16] {};
    int stackSize = 0;

    bool sustain = false;
    bool hardIdle = true;
    int silentSamples = 0;
    int osMode = 1;

    float punchTarget = 65.0f;
    float decayTarget = 55.0f;
    float driveTarget = 25.0f;
    float warmthTarget = 40.0f;
    float toneTarget = 60.0f;
    float glideTarget = 20.0f;
    float compressTarget = 35.0f;
    float outTarget = 0.0f;
    float subTarget = 1.0f;

    float punchSm = 65.0f;
    float decaySm = 55.0f;
    float driveSm = 25.0f;
    float warmthSm = 40.0f;
    float toneSm = 60.0f;
    float glideSm = 20.0f;
    float compressSm = 35.0f;
    float outSm = 0.0f;
    float subSm = 1.0f;
    float outGain = 1.0f;
    float lastFreq = 65.0f;
    double subPhase = 0.0;

    float smPunch = 0.2f;
    float smDecay = 0.15f;
    float smDrive = 0.15f;
    float smWarmth = 0.15f;
    float smTone = 0.15f;
    float smGlide = 0.2f;
    float smCompress = 0.15f;
    float smOut = 0.15f;
    float smSub = 0.2f;

    int baseNote = 36;
    float bendSemis = 0.0f;
    float velGain = 1.0f;
    float velTarget = 1.0f;
    float punchTrim = 1.0f;
    float envLevel = 0.0f;
    float visualPhase = 0.0f;

    bool tailActive = false;
    int tailPos = 0;
    int tailSamples = 1;
    float tailEnv = 0.0f;
    float tailVel = 1.0f;
    float tailFreq = 65.0f;

    int uiNote = -1;
    int uiSamplesLeft = 0;

    int activeOs = -1;
};
} // namespace tr
