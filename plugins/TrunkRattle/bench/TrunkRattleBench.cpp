#include "PluginProcessor.h"

#include <chrono>
#include <cmath>
#include <iostream>
#include <windows.h>
#include <psapi.h>

namespace
{
double runSequence (int osMode, double seconds)
{
    TrunkRattleAudioProcessor proc;
    proc.prepareToPlay (48000.0, 128);
    auto set = [&] (const char* id, float value)
    {
        auto& param = *dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (id));
        param.setValueNotifyingHost (param.convertTo0to1 (value));
    };

    set ("punch", 80.0f);
    set ("decay", 55.0f);
    set ("drive", 45.0f);
    set ("warmth", 40.0f);
    set ("tone", 60.0f);
    set ("glide", 20.0f);
    set ("sub", 1.0f);
    set ("compress", 35.0f);
    set ("out", 0.0f);
    set ("os", (float) osMode);

    juce::AudioBuffer<float> buffer (2, 128);
    juce::MidiBuffer midi;
    const int blocks = (int) std::lround (seconds * 48000.0 / 128.0);
    const auto start = std::chrono::steady_clock::now();

    for (int b = 0; b < blocks; ++b)
    {
        buffer.clear();
        midi.clear();
        if ((b % 40) == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, 36 + (b / 40) % 12, (juce::uint8) 110), 0);
        if ((b % 40) == 30)
            midi.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0);
        proc.processBlock (buffer, midi);
    }

    const auto elapsed = std::chrono::steady_clock::now() - start;
    const double wall = std::chrono::duration<double> (elapsed).count();
    return 100.0 * wall / seconds;
}

double runIdle()
{
    TrunkRattleAudioProcessor proc;
    proc.prepareToPlay (48000.0, 128);
    juce::AudioBuffer<float> buffer (2, 128);
    juce::MidiBuffer midi;
    const double seconds = 5.0;
    const int blocks = (int) std::lround (seconds * 48000.0 / 128.0);
    const auto start = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b)
    {
        buffer.clear();
        proc.processBlock (buffer, midi);
    }
    const double wall = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    return 100.0 * wall / seconds;
}
} // namespace

int main()
{
    const double off = runSequence (0, 60.0);
    const double x2 = runSequence (1, 60.0);
    const double x4 = runSequence (2, 60.0);
    const double idle = runIdle();

    PROCESS_MEMORY_COUNTERS counters {};
    GetProcessMemoryInfo (GetCurrentProcess(), &counters, sizeof (counters));
    const double megabytes = (double) counters.WorkingSetSize / (1024.0 * 1024.0);

    std::cout << "MEASURE  cpu_os_off_pct = " << off << "\n";
    std::cout << "MEASURE  cpu_os_2x_pct = " << x2 << "\n";
    std::cout << "MEASURE  cpu_os_4x_pct = " << x4 << "\n";
    std::cout << "MEASURE  cpu_idle_pct = " << idle << "\n";
    std::cout << "MEASURE  working_set_mb = " << megabytes << "\n";

    if (x2 >= 0.5)
    {
        std::cout << "BENCH FAILED\n";
        return 1;
    }

    std::cout << "BENCH PASSED\n";
    return 0;
}
