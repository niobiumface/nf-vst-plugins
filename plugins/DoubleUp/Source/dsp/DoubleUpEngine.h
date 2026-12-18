#pragma once

#include "AirShelfDeEsser.h"
#include "FractionalDelayLine.h"
#include "HumanizeLfo.h"
#include "MicroPitchShifter.h"
#include "OctaveGenerator.h"
#include "RapRnbVoicing.h"
#include "SafetyLimiter.h"
#include "ToneTiltFilter.h"
#include "VocalTestSynth.h"

namespace du
{
struct EngineTargets
{
    float doubleAmt = 65.0f;
    float tight = 70.0f;
    float width = 80.0f;
    float voices = 60.0f;
    float tone = 55.0f;
    float air = 45.0f;
    float mode = 0.0f;
    float oct = 0.0f;
    float mix = 100.0f;
    float inDb = 0.0f;
    float outDb = 0.0f;
    float bypass = 0.0f;
    float killDry = 0.0f;
};

class DoubleUpEngine
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    void process (float* ch0, float* ch1, int numSamples, int numIn, int numOut, const EngineTargets& targets) noexcept;
    void triggerSynth() noexcept { synth.trigger(); }
    bool synthIsActive() const noexcept { return synth.isActive(); }

    float inputEnv = 0.0f;
    float stereoSpread = 0.0f;

private:
    struct OnePoleAp
    {
        float a = 0.0f, x1 = 0.0f, y1 = 0.0f;
        void reset() noexcept { x1 = y1 = 0.0f; }
        float process (float x) noexcept
        {
            const float y = a * x + x1 - a * y1;
            x1 = x;
            y1 = y;
            return y;
        }
    };

    double sr = 48000.0;
    ExactRamp doubleRamp, tightRamp, widthRamp, voicesRamp, toneRamp, airRamp, modeRamp, octRamp, mixRamp, inRamp, outRamp, bypassRamp, killRamp;
    FractionalDelayLine delay;
    MicroPitchShifter shifters[4];
    HumanizeLfo lfos[4];
    OctaveGenerator octave;
    ToneTiltFilter tone;
    AirShelfDeEsser air;
    RapRnbVoicing voicing;
    SafetyLimiter limiter;
    VocalTestSynth synth;
    OnePoleAp apL, apR;
    float ratios[4] { 1, 1, 1, 1 };
    float transEnv = 0.0f;
    float pull = 0.0f;
    float attEnv = 0.1f, relEnv = 0.01f, pullCoef = 0.1f;
};
} // namespace du
