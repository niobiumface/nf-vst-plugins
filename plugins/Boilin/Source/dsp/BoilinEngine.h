#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <memory>

namespace boilin
{

struct ParamBindings
{
    std::atomic<float>* heat = nullptr;
    std::atomic<float>* color = nullptr;
    std::atomic<float>* inGain = nullptr;
    std::atomic<float>* outGain = nullptr;
    std::atomic<float>* mix = nullptr;
    std::atomic<float>* ceiling = nullptr;
    std::atomic<float>* autoGain = nullptr;
    std::atomic<float>* os = nullptr;
    std::atomic<float>* bypass = nullptr;
};

class Engine
{
public:
    Engine();
    ~Engine();

    void prepare (double sampleRate, int maxBlock, int numChannels);
    void setOsIndex (int index) noexcept;
    void reset() noexcept;
    void process (juce::AudioBuffer<float>& buffer, const ParamBindings& params, bool forceBypass);
    int getLatencySamples() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace boilin
