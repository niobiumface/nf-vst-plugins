#include "DriveStage.h"
#include "FastMath.h"

#include <cmath>

namespace tr
{
void DriveStage::prepare (double sampleRate) noexcept
{
    setSampleRate (sampleRate);
    reset();
}

void DriveStage::setSampleRate (double sampleRate) noexcept
{
    sr = sampleRate > 1.0 ? sampleRate : 48000.0;
    dcR = std::exp (-kTwoPi * 10.0f / (float) sr);
    cachedDrive = -1.0f;
}

void DriveStage::reset() noexcept
{
    x1 = 0.0f;
    y1 = 0.0f;
}

float DriveStage::process (float x, float driveNorm) noexcept
{
    const float drv = std::clamp (driveNorm, 0.0f, 1.0f);

    if (drv <= 1.0e-6f)
    {
        reset();
        cachedDrive = 0.0f;
        return x;
    }

    if (std::fabs (drv - cachedDrive) > 0.001f)
    {
        cachedDrive = drv;
        const float preDb = lerp (0.0f, 24.0f, std::pow (drv, 1.15f));
        pre = dbToGain (preDb);
        invComp = 1.0f / std::pow (pre, 0.42f);
        mix = smoothstep (0.0f, 0.12f, drv);
    }

    const float driven = pre * x;
    const float clipped = std::clamp (driven, -0.95f, 0.95f);
    const float specified = 0.7f * fastTanh (driven + 0.15f * drv) + 0.3f * clipped;
    // Sharp zero-crossing crush adds the trunk-rattle overtones the lowpass can open.
    const float crushed = std::copysign (std::min (1.0f, std::abs (clipped) * 2.8f), clipped);
    const float shaped = specified + 0.40f * drv * (crushed - clipped);
    const float wet = shaped * invComp;
    const float mixed = lerp (x, wet, mix);
    const float dc = mixed - x1 + dcR * y1;
    x1 = mixed;
    y1 = dc;
    return y1;
}
} // namespace tr
