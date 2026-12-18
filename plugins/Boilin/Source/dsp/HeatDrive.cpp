#include "HeatDrive.h"

#include <juce_dsp/juce_dsp.h>

namespace boilin
{

void HeatDrive::prepare (double sampleRate) noexcept
{
    const double sr = sampleRate > 1.0 ? sampleRate : 1.0;
    dcR = (float) std::exp (-juce::MathConstants<double>::twoPi * 10.0 / sr);
    reset();
}

void HeatDrive::reset() noexcept
{
    state = {};
}

} // namespace boilin
