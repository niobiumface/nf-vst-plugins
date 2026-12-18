#include "PluginProcessor.h"

#include <cmath>
#include <cstdio>
#include <vector>

#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

int main()
{
#ifdef _WIN32
    SetPriorityClass (GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
#endif

    DoubleUpAudioProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000.0, 128);
    proc.prepareToPlay (48000.0, 128);
    proc.setPlain (du::idDouble, 80.0f);
    proc.setPlain (du::idTight, 55.0f);
    proc.setPlain (du::idWidth, 85.0f);
    proc.setPlain (du::idVoices, 100.0f);
    proc.setPlain (du::idTone, 60.0f);
    proc.setPlain (du::idAir, 50.0f);
    proc.setPlain (du::idMode, 0.0f);
    proc.setPlain (du::idOct, 40.0f);
    proc.setPlain (du::idMix, 100.0f);
    proc.setPlain (du::idIn, 0.0f);
    proc.setPlain (du::idOut, 0.0f);

    constexpr int N = 4800;
    std::vector<float> table ((size_t) N);
    for (int i = 0; i < N; ++i)
    {
        const float t = (float) i / 48000.0f;
        table[(size_t) i] = 0.16f * std::sin (2.0f * 3.14159265f * 140.0f * t)
                          + 0.11f * std::sin (2.0f * 3.14159265f * 280.0f * t)
                          + 0.07f * std::sin (2.0f * 3.14159265f * 560.0f * t)
                          + 0.04f * std::sin (2.0f * 3.14159265f * 1200.0f * t)
                          + 0.02f * std::sin (2.0f * 3.14159265f * 2400.0f * t);
    }

    juce::AudioBuffer<float> buffer (2, 128);
    juce::MidiBuffer midi;
    int cursor = 0;
    auto* w0 = buffer.getWritePointer (0);
    auto* w1 = buffer.getWritePointer (1);
    auto fill = [&]()
    {
        for (int i = 0; i < 128; ++i)
        {
            const float s = table[(size_t) cursor];
            cursor = (cursor + 1) % N;
            w0[i] = w1[i] = s;
        }
    };

    for (int i = 0; i < 200; ++i)
    {
        fill();
        proc.processBlock (buffer, midi);
    }

    constexpr int blocks = 48000 * 60 / 128;
    FILETIME creation {}, exitTime {}, kernel0 {}, user0 {}, kernel1 {}, user1 {};
    GetThreadTimes (GetCurrentThread(), &creation, &exitTime, &kernel0, &user0);
    for (int i = 0; i < blocks; ++i)
    {
        fill();
        proc.processBlock (buffer, midi);
    }
    GetThreadTimes (GetCurrentThread(), &creation, &exitTime, &kernel1, &user1);
    const auto toSec = [] (const FILETIME& a, const FILETIME& b)
    {
        ULARGE_INTEGER ua, ub;
        ua.LowPart = a.dwLowDateTime; ua.HighPart = a.dwHighDateTime;
        ub.LowPart = b.dwLowDateTime; ub.HighPart = b.dwHighDateTime;
        return (double) (ub.QuadPart - ua.QuadPart) * 1.0e-7;
    };
    const double seconds = toSec (kernel0, kernel1) + toSec (user0, user1);
    const double percent = 100.0 * seconds / 60.0;
    std::printf ("METRIC cpu_seconds %.6f\n", seconds);
    std::printf ("METRIC cpu_percent %.6f\n", percent);
    std::printf ("CPU %.4f%% of one core (limit 0.4%%)\n", percent);
    return percent < 0.40 ? 0 : 1;
}
