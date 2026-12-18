#include "BoilinEngine.h"

#include "Clipper.h"
#include "ColorTilt.h"
#include "FastMath.h"
#include "GlueComp.h"
#include "HeatDrive.h"

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace boilin
{
namespace
{

struct Halfband
{
    static constexpr float direct0 = 0.041893184f;
    static constexpr float direct1 = 0.390456663f;
    static constexpr float delay0 = 0.168739950f;
    static constexpr float delay1 = 0.743698478f;

    float upState[2][4] {};
    float downState[2][4] {};
    float downHold[2] {};

    void reset() noexcept
    {
        std::fill (&upState[0][0], &upState[0][0] + 8, 0.0f);
        std::fill (&downState[0][0], &downState[0][0] + 8, 0.0f);
        downHold[0] = downHold[1] = 0.0f;
    }

    void upsample (const float* in, float* out, int n, int ch) noexcept
    {
        float s0 = upState[ch][0];
        float s1 = upState[ch][1];
        float s2 = upState[ch][2];
        float s3 = upState[ch][3];

        for (int i = 0; i < n; ++i)
        {
            float x = in[i];
            float y = direct0 * x + s0;
            s0 = x - direct0 * y;
            x = y;
            y = direct1 * x + s1;
            s1 = x - direct1 * y;
            out[i << 1] = y;

            x = in[i];
            y = delay0 * x + s2;
            s2 = x - delay0 * y;
            x = y;
            y = delay1 * x + s3;
            s3 = x - delay1 * y;
            out[(i << 1) + 1] = y;
        }

        upState[ch][0] = s0;
        upState[ch][1] = s1;
        upState[ch][2] = s2;
        upState[ch][3] = s3;
    }

    void downsample (const float* in, float* out, int n, int ch) noexcept
    {
        float s0 = downState[ch][0];
        float s1 = downState[ch][1];
        float s2 = downState[ch][2];
        float s3 = downState[ch][3];
        float hold = downHold[ch];

        for (int i = 0; i < n; ++i)
        {
            float x = in[i << 1];
            float y = direct0 * x + s0;
            s0 = x - direct0 * y;
            x = y;
            y = direct1 * x + s1;
            s1 = x - direct1 * y;
            const float even = y;

            x = in[(i << 1) + 1];
            y = delay0 * x + s2;
            s2 = x - delay0 * y;
            x = y;
            y = delay1 * x + s3;
            s3 = x - delay1 * y;

            out[i] = 0.5f * (hold + even);
            hold = y;
        }

        downState[ch][0] = s0;
        downState[ch][1] = s1;
        downState[ch][2] = s2;
        downState[ch][3] = s3;
        downHold[ch] = hold;
    }
};

struct Smoother
{
    float current = 0.0f;
    float target = 0.0f;
    float step = 0.0f;
    int remaining = 0;

    void snap (float value) noexcept
    {
        current = target = value;
        step = 0.0f;
        remaining = 0;
    }

    void setTarget (float value, int samples) noexcept
    {
        if (value == target)
            return;

        target = value;
        if (samples <= 0 || current == value)
        {
            snap (value);
            return;
        }

        step = (value - current) / (float) samples;
        remaining = samples;
    }

    float next() noexcept
    {
        if (remaining > 0)
        {
            current += step;
            if (--remaining == 0)
                current = target;
        }

        return current;
    }

    bool settled() const noexcept { return remaining == 0; }

    bool settledAt (float value) const noexcept
    {
        return remaining == 0 && current == value && target == value;
    }
};

int readOsIndex (const std::atomic<float>* raw) noexcept
{
    if (raw == nullptr)
        return 1;
    return juce::jlimit (0, 2, (int) std::lround (raw->load()));
}

float readFloat (const std::atomic<float>* raw, float fallback) noexcept
{
    return raw != nullptr ? raw->load() : fallback;
}

bool readBool (const std::atomic<float>* raw, bool fallback) noexcept
{
    return raw != nullptr ? raw->load() >= 0.5f : fallback;
}

void flushBuffer (juce::AudioBuffer<float>& buffer, int numChannels, int numSamples) noexcept
{
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* data = buffer.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
        {
            const float y = data[i];
            if (! std::isfinite (y) || (y != 0.0f && std::abs (y) < 1.0e-30f))
                data[i] = 0.0f;
        }
    }
}

} // namespace

struct Engine::Impl
{
    struct Path
    {
        HeatDrive drive;
        GlueComp comp;
        ColorTilt tilt;
        Clipper clip;
        int factor = 1;
        float alignL[128] {};
        float alignR[128] {};
        int alignPos = 0;
        float lastHeat = -1000.0f;
        float lastColor = -1000.0f;
        float lastTilt = 1000.0f;
        float lastCeiling = 1000.0f;
    };

    void prepare (double sr, int block, int channels);
    void reset() noexcept;
    void processChunk (juce::AudioBuffer<float>& buffer, int numSamples, const ParamBindings& params, bool forceBypass);
    void writeDelay (const juce::AudioBuffer<float>& buffer, int numSamples) noexcept;
    void readDelay (juce::AudioBuffer<float>& dest, int numSamples, int delay) noexcept;
    void advanceDelay (int numSamples) noexcept;
    void renderPath (int osIndex, juce::AudioBuffer<float>& buffer, int numSamples, bool constant, bool autoGain, float heatValue, float colorValue, float ceilingDb);
    void updatePathCoeffs (Path& path, float heatValue, float colorValue, float ceilingDb);
    int rampSamples (double seconds) const noexcept;
    int measureLatency (int osIndex) noexcept;

    double sampleRate = 48000.0;
    int maxBlock = 512;
    int numChannels = 2;
    bool prepared = false;
    bool primed = false;

    Path paths[3];
    std::unique_ptr<juce::dsp::Oversampling<float>> os2;
    std::unique_ptr<juce::dsp::Oversampling<float>> os4;
    Halfband hb2;
    Halfband hb4a;
    Halfband hb4b;
    int latencyForOs[3] { 0, 0, 0 };
    int latencySamples = 0;
    int activeOs = 1;
    int fadeFrom = 1;
    int fadeTo = 1;
    int fadePos = 0;
    int fadeLen = 0;

    Smoother heat, color, inGain, outGain, mix, ceiling, bypass;

    std::vector<float> delayBuf;
    int delayMask = 0;
    int writePos = 0;

    juce::AudioBuffer<float> aux;
    juce::AudioBuffer<float> dry;
    std::vector<float> inCurve, outCurve, mixCurve, heatValues, colorValues, shaped, osWork;
};

int Engine::Impl::rampSamples (double seconds) const noexcept
{
    return std::max (1, (int) std::lround (seconds * sampleRate));
}

int Engine::Impl::measureLatency (int osIndex) noexcept
{
    const int n = std::min (maxBlock, 256);
    if (n < 8 || osWork.size() < (size_t) maxBlock * 8)
        return 0;

    std::vector<float> impulse ((size_t) n, 0.0f);
    std::vector<float> response ((size_t) n, 0.0f);
    impulse[0] = 1.0f;
    float* mid = osWork.data();
    float* up = osWork.data() + (size_t) maxBlock * 4;

    if (osIndex == 1)
    {
        hb2.upsample (impulse.data(), up, n, 0);
        hb2.downsample (up, response.data(), n, 0);
    }
    else
    {
        hb4a.upsample (impulse.data(), mid, n, 0);
        hb4b.upsample (mid, up, n * 2, 0);
        hb4b.downsample (up, mid, n * 2, 0);
        hb4a.downsample (mid, response.data(), n, 0);
    }

    int peak = 0;
    float best = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float mag = std::abs (response[(size_t) i]);
        if (mag > best)
        {
            best = mag;
            peak = i;
        }
    }

    return juce::jlimit (0, 127, peak);
}

void Engine::Impl::prepare (double sr, int block, int channels)
{
    sampleRate = sr > 1.0 ? sr : 48000.0;
    numChannels = juce::jlimit (1, 2, channels);
    maxBlock = juce::jlimit (1, 8192, std::max (block, 1));

    for (int i = 0; i < 3; ++i)
    {
        paths[i].factor = 1 << i;
        const double rate = sampleRate * (double) paths[i].factor;
        paths[i].drive.prepare (rate);
        paths[i].comp.prepare (rate);
        paths[i].tilt.prepare (rate);
        paths[i].clip.setCeilingDb (-0.3f);
        paths[i].lastHeat = -1000.0f;
        paths[i].lastColor = -1000.0f;
        paths[i].lastTilt = 1000.0f;
        paths[i].lastCeiling = 1000.0f;
    }

    os2 = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) numChannels,
                                                            (size_t) 1,
                                                            juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,
                                                            false,
                                                            true);
    os4 = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) numChannels,
                                                            (size_t) 2,
                                                            juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,
                                                            false,
                                                            true);
    os2->initProcessing ((size_t) maxBlock);
    os4->initProcessing ((size_t) maxBlock);
    os2->reset();
    os4->reset();

    latencyForOs[0] = 0;
    latencyForOs[1] = 0;
    latencyForOs[2] = 0;

    const int delaySize = 8192;
    delayMask = delaySize - 1;
    delayBuf.assign ((size_t) numChannels * (size_t) delaySize, 0.0f);
    writePos = 0;

    aux.setSize (numChannels, maxBlock, false, false, true);
    dry.setSize (numChannels, maxBlock, false, false, true);
    aux.clear();
    dry.clear();

    inCurve.assign ((size_t) maxBlock, 1.0f);
    outCurve.assign ((size_t) maxBlock, 1.0f);
    mixCurve.assign ((size_t) maxBlock, 1.0f);
    heatValues.assign ((size_t) maxBlock, 0.0f);
    shaped.assign ((size_t) maxBlock * 8, 0.0f);
    osWork.assign ((size_t) maxBlock * 16, 0.0f);
    colorValues.assign ((size_t) maxBlock, 50.0f);

    hb2.reset();
    hb4a.reset();
    hb4b.reset();
    latencyForOs[1] = measureLatency (1);
    latencyForOs[2] = measureLatency (2);
    hb2.reset();
    hb4a.reset();
    hb4b.reset();

    prepared = true;
    primed = false;
    fadeLen = 0;
    activeOs = 1;
    fadeFrom = 1;
    fadeTo = 1;
    latencySamples = latencyForOs[1];
}

void Engine::Impl::reset() noexcept
{
    for (auto& path : paths)
    {
        path.drive.reset();
        path.comp.reset();
        path.tilt.reset();
        path.lastHeat = -1000.0f;
        path.lastColor = -1000.0f;
        path.lastTilt = 1000.0f;
        path.lastCeiling = 1000.0f;
        std::fill (std::begin (path.alignL), std::end (path.alignL), 0.0f);
        std::fill (std::begin (path.alignR), std::end (path.alignR), 0.0f);
        path.alignPos = 0;
    }

    if (os2 != nullptr)
        os2->reset();
    if (os4 != nullptr)
        os4->reset();
    hb2.reset();
    hb4a.reset();
    hb4b.reset();

    std::fill (delayBuf.begin(), delayBuf.end(), 0.0f);
    writePos = 0;
}

void Engine::Impl::writeDelay (const juce::AudioBuffer<float>& buffer, int numSamples) noexcept
{
    for (int ch = 0; ch < numChannels; ++ch)
    {
        float* dest = delayBuf.data() + (size_t) ch * (size_t) (delayMask + 1);
        const float* src = buffer.getReadPointer (ch);
        for (int i = 0; i < numSamples; ++i)
            dest[(writePos + i) & delayMask] = src[i];
    }
}

void Engine::Impl::readDelay (juce::AudioBuffer<float>& destBuffer, int numSamples, int delay) noexcept
{
    delay = juce::jlimit (0, delayMask, delay);
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const float* src = delayBuf.data() + (size_t) ch * (size_t) (delayMask + 1);
        float* dest = destBuffer.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
            dest[i] = src[(writePos + i - delay) & delayMask];
    }
}

void Engine::Impl::advanceDelay (int numSamples) noexcept
{
    writePos = (writePos + numSamples) & delayMask;
}

void Engine::Impl::updatePathCoeffs (Path& path, float heatValue, float colorValue, float ceilingDb)
{
    const float h01 = std::clamp (heatValue * 0.01f, 0.0f, 1.0f);
    const float c01 = std::clamp (colorValue * 0.01f, 0.0f, 1.0f);

    if (std::abs (h01 - path.lastHeat) > 1.0e-5f || std::abs (c01 - path.lastColor) > 1.0e-5f)
    {
        path.comp.update (h01, c01);
        path.lastHeat = h01;
        path.lastColor = c01;
    }

    const float tiltDb = 6.0f * (2.0f * c01 - 1.0f);
    if (std::abs (tiltDb - path.lastTilt) > 1.0e-5f)
    {
        path.tilt.update (tiltDb);
        path.lastTilt = tiltDb;
    }

    if (std::abs (ceilingDb - path.lastCeiling) > 1.0e-5f)
    {
        path.clip.setCeilingDb (ceilingDb);
        path.lastCeiling = ceilingDb;
    }
}

void Engine::Impl::renderPath (int osIndex,
                               juce::AudioBuffer<float>& buffer,
                               int numSamples,
                               bool constant,
                               bool autoGain,
                               float heatValue,
                               float colorValue,
                               float ceilingDb)
{
    auto& path = paths[osIndex];
    updatePathCoeffs (path, heatValue, colorValue, ceilingDb);

    const int factor = path.factor;
    const float h01 = std::clamp (heatValue * 0.01f, 0.0f, 1.0f);
    const float c01 = std::clamp (colorValue * 0.01f, 0.0f, 1.0f);
    const bool heatOn = ! constant || h01 > 1.0e-8f;
    const bool colorOn = ! constant || std::abs (colorValue - 50.0f) > 1.0e-4f;
    const float hc = heatOn ? heatCurve (h01) : 0.0f;
    const float driveGain = heatOn ? dbToGain (30.0f * hc) : 1.0f;
    const float bias = heatOn ? 0.15f * hc * (1.0f - c01) : 0.0f;
    const float autoDb = 9.0f * hc;
    const float levelTrim = 0.90f;

    if (! heatOn && ! colorOn)
    {
        if (osIndex > 0)
        {
            const int delay = juce::jlimit (0, 127, latencyForOs[osIndex]);
            const int mask = 127;
            for (int i = 0; i < numSamples; ++i)
            {
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    auto* data = buffer.getWritePointer (ch);
                    float* line = ch == 0 ? path.alignL : path.alignR;
                    line[path.alignPos] = data[i];
                    data[i] = line[(path.alignPos - delay) & mask];
                }
                path.alignPos = (path.alignPos + 1) & mask;
            }
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = buffer.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
                data[i] = path.clip.process (data[i]);
        }
        return;
    }

    auto processHigh = [&] (juce::dsp::AudioBlock<float>& block)
    {
        const int count = (int) block.getNumSamples();
        float* c0 = block.getChannelPointer (0);
        float* c1 = numChannels > 1 ? block.getChannelPointer (1) : nullptr;

        if (! heatOn && ! colorOn)
        {
            for (int i = 0; i < count; ++i)
            {
                c0[i] = path.clip.process (c0[i]);
                if (c1 != nullptr)
                    c1[i] = path.clip.process (c1[i]);
            }
            return;
        }

        if (constant && heatOn && ! colorOn && count * numChannels <= (int) shaped.size())
        {
            const float biasTanh = fastTanh (bias);
            float* s0 = shaped.data();
            float* s1 = shaped.data() + count;
            const __m128 driveV = _mm_set1_ps (driveGain);
            const __m128 biasV = _mm_set1_ps (bias);
            const __m128 biasTanhV = _mm_set1_ps (biasTanh);
            const __m128 colorV = _mm_set1_ps (c01);
            const __m128 one = _mm_set1_ps (1.0f);
            const __m128 negOne = _mm_set1_ps (-1.0f);
            const __m128 third = _mm_set1_ps (1.0f / 3.0f);

            auto shapeChannel = [&] (const float* in, float* out)
            {
                int i = 0;
                for (; i + 3 < count; i += 4)
                {
                    __m128 x = _mm_add_ps (_mm_mul_ps (driveV, _mm_loadu_ps (in + i)), biasV);
                    x = _mm_sub_ps (fastTanh4 (x), biasTanhV);
                    const __m128 limited = _mm_min_ps (_mm_max_ps (x, negOne), one);
                    const __m128 l2 = _mm_mul_ps (limited, limited);
                    const __m128 cubic = _mm_sub_ps (limited, _mm_mul_ps (_mm_mul_ps (l2, limited), third));
                    _mm_storeu_ps (out + i, _mm_add_ps (x, _mm_mul_ps (colorV, _mm_sub_ps (cubic, x))));
                }
                for (; i < count; ++i)
                {
                    const float shapedSample = fastTanh (driveGain * in[i] + bias) - biasTanh;
                    const float limited = std::clamp (shapedSample, -1.0f, 1.0f);
                    const float cubic = limited - (limited * limited * limited) * (1.0f / 3.0f);
                    out[i] = shapedSample + c01 * (cubic - shapedSample);
                }
            };

            if (c1 != nullptr)
            {
                shapeChannel (c0, c0);
                shapeChannel (c1, c1);
                path.drive.processDcBlock (c0, c1, count);
                path.comp.processStereoBlock (c0, c1, count, autoDb, autoGain);
                path.clip.processBuffer (c0, count);
                path.clip.processBuffer (c1, count);
                for (int i = 0; i < count; ++i)
                {
                    c0[i] *= levelTrim;
                    c1[i] *= levelTrim;
                }
                return;
            }

            shapeChannel (c0, s0);

            for (int i = 0; i < count; ++i)
            {
                float x0 = s0[i];
                float x1 = c1 != nullptr ? s1[i] : 0.0f;
                path.drive.applyDc (x0, 0);
                if (c1 != nullptr)
                    path.drive.applyDc (x1, 1);
                path.comp.process (x0, x1, numChannels);
                if (autoGain)
                {
                    const float mk = dbToGainFast (autoDb + path.comp.getGrEstimateDb());
                    x0 *= mk;
                    if (c1 != nullptr)
                        x1 *= mk;
                }
                c0[i] = x0;
                if (c1 != nullptr)
                    c1[i] = x1;
            }

            path.clip.processBuffer (c0, count);
            for (int i = 0; i < count; ++i)
                c0[i] *= levelTrim;
            return;
        }

        for (int i = 0; i < count; ++i)
        {
            float sampleHeat = heatValue;
            float sampleColor = colorValue;
            if (! constant)
            {
                const int base = i / std::max (factor, 1);
                const int limited = std::min (base, numSamples - 1);
                sampleHeat = heatValues[(size_t) limited];
                sampleColor = colorValues[(size_t) limited];
            }

            const float sh = std::clamp (sampleHeat * 0.01f, 0.0f, 1.0f);
            const float sc = std::clamp (sampleColor * 0.01f, 0.0f, 1.0f);
            const bool localHeat = sh > 1.0e-8f;
            const bool localColor = std::abs (sampleColor - 50.0f) > 1.0e-4f;
            const float localHc = localHeat ? (constant ? hc : heatCurve (sh)) : 0.0f;
            const float localDrive = localHeat ? (constant ? driveGain : dbToGain (30.0f * localHc)) : 1.0f;
            const float localBias = localHeat ? (constant ? bias : 0.15f * localHc * (1.0f - sc)) : 0.0f;

            float x0 = c0[i];
            float x1 = c1 != nullptr ? c1[i] : 0.0f;

            if (! constant)
                path.tilt.update (6.0f * (2.0f * sc - 1.0f));

            if (localColor)
            {
                path.tilt.processPre (x0, 0);
                if (c1 != nullptr)
                    path.tilt.processPre (x1, 1);
            }

            if (localHeat)
            {
                path.drive.process (x0, 0, localDrive, localBias, sc);
                if (c1 != nullptr)
                    path.drive.process (x1, 1, localDrive, localBias, sc);
                path.comp.process (x0, x1, numChannels);

                if (autoGain)
                {
                    const float mk = dbToGainFast ((constant ? autoDb : 9.0f * localHc) + path.comp.getGrEstimateDb());
                    x0 *= mk;
                    if (c1 != nullptr)
                        x1 *= mk;
                }
            }

            if (localColor)
            {
                path.tilt.processPost (x0, 0);
                if (c1 != nullptr)
                    path.tilt.processPost (x1, 1);
            }

            x0 = path.clip.process (x0);
            if (c1 != nullptr)
                x1 = path.clip.process (x1);
            if (localHeat)
            {
                x0 *= levelTrim;
                if (c1 != nullptr)
                    x1 *= levelTrim;
            }

            c0[i] = x0;
            if (c1 != nullptr)
                c1[i] = x1;
        }
    };

    juce::dsp::AudioBlock<float> block (buffer);
    auto sub = block.getSubBlock (0, (size_t) numSamples).getSubsetChannelBlock (0, (size_t) numChannels);

    if (osIndex <= 0 || osWork.size() < (size_t) maxBlock * 16)
    {
        processHigh (sub);
        return;
    }

    const int upCount = numSamples * (osIndex == 1 ? 2 : 4);
    float* up0 = osWork.data();
    float* up1 = osWork.data() + (size_t) maxBlock * 4;
    float* mid0 = osWork.data() + (size_t) maxBlock * 8;
    float* mid1 = osWork.data() + (size_t) maxBlock * 12;

    if (osIndex == 1)
    {
        hb2.upsample (buffer.getReadPointer (0), up0, numSamples, 0);
        if (numChannels > 1)
            hb2.upsample (buffer.getReadPointer (1), up1, numSamples, 1);
    }
    else
    {
        hb4a.upsample (buffer.getReadPointer (0), mid0, numSamples, 0);
        hb4b.upsample (mid0, up0, numSamples * 2, 0);
        if (numChannels > 1)
        {
            hb4a.upsample (buffer.getReadPointer (1), mid1, numSamples, 1);
            hb4b.upsample (mid1, up1, numSamples * 2, 1);
        }
    }

    float* ptrs[2] = { up0, up1 };
    juce::dsp::AudioBlock<float> up (ptrs, (size_t) numChannels, (size_t) upCount);
    processHigh (up);

    if (osIndex == 1)
    {
        hb2.downsample (up0, buffer.getWritePointer (0), numSamples, 0);
        if (numChannels > 1)
            hb2.downsample (up1, buffer.getWritePointer (1), numSamples, 1);
    }
    else
    {
        hb4b.downsample (up0, mid0, numSamples * 2, 0);
        hb4a.downsample (mid0, buffer.getWritePointer (0), numSamples, 0);
        if (numChannels > 1)
        {
            hb4b.downsample (up1, mid1, numSamples * 2, 1);
            hb4a.downsample (mid1, buffer.getWritePointer (1), numSamples, 1);
        }
    }
}

void Engine::Impl::processChunk (juce::AudioBuffer<float>& buffer,
                                 int numSamples,
                                 const ParamBindings& params,
                                 bool forceBypass)
{
    const float heatTarget = readFloat (params.heat, 0.0f);
    const float colorTarget = readFloat (params.color, 50.0f);
    const float inTarget = readFloat (params.inGain, 0.0f);
    const float outTarget = readFloat (params.outGain, 0.0f);
    const float mixTarget = readFloat (params.mix, 100.0f);
    const float ceilingTarget = readFloat (params.ceiling, -0.3f);
    const bool autoGain = readBool (params.autoGain, true);
    const int osTarget = readOsIndex (params.os);
    const bool bypassTarget = forceBypass || readBool (params.bypass, false);

    if (! primed)
    {
        heat.snap (heatTarget);
        color.snap (colorTarget);
        inGain.snap (inTarget);
        outGain.snap (outTarget);
        mix.snap (mixTarget);
        ceiling.snap (ceilingTarget);
        bypass.snap (bypassTarget ? 1.0f : 0.0f);
        activeOs = fadeFrom = fadeTo = osTarget;
        fadeLen = 0;
        fadePos = 0;
        latencySamples = latencyForOs[osTarget];
        primed = true;
    }

    heat.setTarget (heatTarget, rampSamples (0.030));
    color.setTarget (colorTarget, rampSamples (0.030));
    inGain.setTarget (inTarget, rampSamples (0.020));
    outGain.setTarget (outTarget, rampSamples (0.020));
    mix.setTarget (mixTarget, rampSamples (0.020));
    ceiling.setTarget (ceilingTarget, rampSamples (0.020));
    bypass.setTarget (bypassTarget ? 1.0f : 0.0f, rampSamples (0.010));

    if (osTarget != fadeTo)
    {
        fadeFrom = fadeLen > 0 ? fadeFrom : activeOs;
        fadeTo = osTarget;
        fadePos = 0;
        fadeLen = rampSamples (0.010);
    }

    activeOs = osTarget;
    latencySamples = latencyForOs[osTarget];

    writeDelay (buffer, numSamples);

    if (bypass.settledAt (1.0f))
    {
        readDelay (buffer, numSamples, latencySamples);
        advanceDelay (numSamples);
        flushBuffer (buffer, numChannels, numSamples);
        return;
    }

    readDelay (dry, numSamples, latencySamples);
    advanceDelay (numSamples);

    const float heatForBlock = heat.current;
    const float colorForBlock = color.current;
    const float ceilingForBlock = ceiling.current;
    const bool constant = heat.settled() && color.settled() && ceiling.settled();
    if (! constant)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            heatValues[(size_t) i] = heat.next();
            colorValues[(size_t) i] = color.next();
        }
    }

    if (! ceiling.settled())
        for (int i = 0; i < numSamples; ++i)
            ceiling.next();

    if (! inGain.settledAt (0.0f))
    {
        if (inGain.settled())
        {
            const float g = dbToGain (inGain.current);
            for (int ch = 0; ch < numChannels; ++ch)
                juce::FloatVectorOperations::multiply (buffer.getWritePointer (ch), g, numSamples);
        }
        else
        {
            for (int i = 0; i < numSamples; ++i)
                inCurve[(size_t) i] = dbToGain (inGain.next());
            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* data = buffer.getWritePointer (ch);
                for (int i = 0; i < numSamples; ++i)
                    data[i] *= inCurve[(size_t) i];
            }
        }
    }

    const float heatValue = constant ? heat.current : heatForBlock;
    const float colorValue = constant ? color.current : colorForBlock;
    const float ceilingValue = ceiling.settled() ? ceiling.current : ceilingForBlock;

    if (fadeLen > 0)
    {
        for (int ch = 0; ch < numChannels; ++ch)
            aux.copyFrom (ch, 0, buffer, ch, 0, numSamples);

        renderPath (fadeFrom, buffer, numSamples, constant, autoGain, heatValue, colorValue, ceilingValue);
        renderPath (fadeTo, aux, numSamples, constant, autoGain, heatValue, colorValue, ceilingValue);

        int i = 0;
        for (; i < numSamples && fadePos < fadeLen; ++i, ++fadePos)
        {
            const float t = (float) fadePos / (float) fadeLen;
            const float a = 1.0f - t;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* wetA = buffer.getWritePointer (ch);
                const auto* wetB = aux.getReadPointer (ch);
                wetA[i] = wetA[i] * a + wetB[i] * t;
            }
        }

        if (fadePos >= fadeLen)
        {
            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* wetA = buffer.getWritePointer (ch);
                const auto* wetB = aux.getReadPointer (ch);
                for (int j = i; j < numSamples; ++j)
                    wetA[j] = wetB[j];
            }
            fadeLen = 0;
            fadeFrom = fadeTo;
        }
    }
    else
    {
        renderPath (activeOs, buffer, numSamples, constant, autoGain, heatValue, colorValue, ceilingValue);
    }

    if (! mix.settledAt (100.0f))
    {
        if (mix.settledAt (0.0f))
        {
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.copyFrom (ch, 0, dry, ch, 0, numSamples);
        }
        else if (mix.settled())
        {
            const float m = mix.current * 0.01f;
            const float dryG = 1.0f - m;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* wet = buffer.getWritePointer (ch);
                const auto* dryData = dry.getReadPointer (ch);
                for (int i = 0; i < numSamples; ++i)
                    wet[i] = dryData[i] * dryG + wet[i] * m;
            }
        }
        else
        {
            for (int i = 0; i < numSamples; ++i)
                mixCurve[(size_t) i] = mix.next() * 0.01f;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* wet = buffer.getWritePointer (ch);
                const auto* dryData = dry.getReadPointer (ch);
                for (int i = 0; i < numSamples; ++i)
                {
                    const float m = mixCurve[(size_t) i];
                    wet[i] = dryData[i] * (1.0f - m) + wet[i] * m;
                }
            }
        }
    }

    if (! outGain.settledAt (0.0f))
    {
        if (outGain.settled())
        {
            const float g = dbToGain (outGain.current);
            for (int ch = 0; ch < numChannels; ++ch)
                juce::FloatVectorOperations::multiply (buffer.getWritePointer (ch), g, numSamples);
        }
        else
        {
            for (int i = 0; i < numSamples; ++i)
                outCurve[(size_t) i] = dbToGain (outGain.next());
            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* data = buffer.getWritePointer (ch);
                for (int i = 0; i < numSamples; ++i)
                    data[i] *= outCurve[(size_t) i];
            }
        }
    }

    {
        const float ceilLin = dbToGain (ceiling.current);
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = buffer.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
            {
                const float y = data[i];
                if (y > ceilLin)
                    data[i] = ceilLin;
                else if (y < -ceilLin)
                    data[i] = -ceilLin;
            }
        }
    }

    if (! bypass.settledAt (0.0f))
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float b = bypass.next();
            const float wetG = 1.0f - b;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* wet = buffer.getWritePointer (ch);
                wet[i] = wet[i] * wetG + dry.getReadPointer (ch)[i] * b;
            }
        }
    }

    flushBuffer (buffer, numChannels, numSamples);
}

Engine::Engine() : impl (std::make_unique<Impl>()) {}

Engine::~Engine() = default;

void Engine::prepare (double sampleRate, int maxBlock, int numChannels)
{
    impl->prepare (sampleRate, maxBlock, numChannels);
}

void Engine::setOsIndex (int index) noexcept
{
    index = juce::jlimit (0, 2, index);
    impl->activeOs = impl->fadeFrom = impl->fadeTo = index;
    impl->fadeLen = 0;
    impl->fadePos = 0;
    impl->latencySamples = impl->latencyForOs[index];
}

void Engine::reset() noexcept
{
    impl->reset();
}

int Engine::getLatencySamples() const noexcept
{
    return impl->latencySamples;
}

void Engine::process (juce::AudioBuffer<float>& buffer, const ParamBindings& params, bool forceBypass)
{
    if (! impl->prepared)
        return;

    const int numSamples = buffer.getNumSamples();
    const int channels = buffer.getNumChannels();
    if (numSamples <= 0 || channels < impl->numChannels)
        return;

    if (numSamples <= impl->maxBlock)
    {
        impl->processChunk (buffer, numSamples, params, forceBypass);
        return;
    }

    int offset = 0;
    while (offset < numSamples)
    {
        const int count = std::min (impl->maxBlock, numSamples - offset);
        float* ptrs[2] = { buffer.getWritePointer (0) + offset, nullptr };
        if (impl->numChannels > 1)
            ptrs[1] = buffer.getWritePointer (1) + offset;
        juce::AudioBuffer<float> sub (ptrs, impl->numChannels, count);
        impl->processChunk (sub, count, params, forceBypass);
        offset += count;
    }
}

} // namespace boilin
