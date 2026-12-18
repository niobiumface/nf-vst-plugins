#include "PluginProcessor.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>

namespace
{

void pinkInto (juce::AudioBuffer<float>& buffer, uint32_t seed)
{
    float b0 = 0.0f, b1 = 0.0f, b2 = 0.0f;
    uint32_t state = seed;
    float peak = 1.0e-8f;
    std::vector<float> mono ((size_t) buffer.getNumSamples());
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        state = state * 1664525u + 1013904223u;
        const float white = ((int) (state & 0x00FFFFFFu) / 8388608.0f) - 1.0f;
        b0 = 0.99765f * b0 + white * 0.0990460f;
        b1 = 0.96300f * b1 + white * 0.2965164f;
        b2 = 0.57000f * b2 + white * 1.0526913f;
        mono[(size_t) i] = b0 + b1 + b2 + white * 0.1848f;
        peak = std::max (peak, std::abs (mono[(size_t) i]));
    }

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        auto* data = buffer.getWritePointer (ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            data[i] = mono[(size_t) i] / peak * 0.5f;
    }
}

double measure (int osIndex, float heat, int blockSize, int audioSeconds)
{
    BoilinAudioProcessor processor;
    processor.setPlayConfigDetails (2, 2, 48000.0, blockSize);
    processor.setPlainParam ("heat", heat);
    processor.setPlainParam ("color", 50.0f);
    processor.setPlainParam ("os", (float) osIndex);
    processor.setPlainParam ("mix", 100.0f);
    processor.prepareToPlay (48000.0, blockSize);

    juce::AudioBuffer<float> source (2, blockSize);
    juce::AudioBuffer<float> buffer (2, blockSize);
    pinkInto (source, 0x12345678u);
    juce::MidiBuffer midi;
    const int total = 48000 * audioSeconds;
    const auto start = std::chrono::steady_clock::now();
    for (int done = 0; done < total; done += blockSize)
    {
        for (int ch = 0; ch < 2; ++ch)
            std::memcpy (buffer.getWritePointer (ch), source.getReadPointer (ch), sizeof (float) * (size_t) blockSize);
        processor.processBlock (buffer, midi);
    }
    return std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
}

} // namespace

int main()
{
    const char* osName[] = { "Off", "2x", "4x" };
    const float heats[] = { 0.0f, 50.0f, 100.0f };
    const int blocks[] = { 64, 128, 512 };
    bool ok = true;

    int audioSeconds = 60;
    char* env = nullptr;
    size_t envLen = 0;
    if (_dupenv_s (&env, &envLen, "BOILIN_BENCH_SECONDS") == 0 && env != nullptr)
    {
        audioSeconds = std::max (1, std::atoi (env));
        std::free (env);
    }

    std::cout << "block\tos\theat\trealtime\tcpu%\n";
    for (int block : blocks)
    {
        for (int os = 0; os < 3; ++os)
        {
            for (float heat : heats)
            {
                const double cpu = measure (os, heat, block, audioSeconds);
                const double audio = (double) audioSeconds;
                const double factor = audio / cpu;
                const double percent = 100.0 * cpu / audio;
                std::cout << block << "\t" << osName[os] << "\t" << heat << "\t" << factor << "\t" << percent << "\n";

                const double limit = os == 0 ? 0.3 : os == 1 ? 0.6 : 1.2;
                if (percent > limit)
                    ok = false;
            }
        }
    }

    if (! ok)
    {
        std::cout << "CPU LIMIT EXCEEDED\n";
        return 1;
    }

    std::cout << "CPU limits OK\n";
    return 0;
}
