#include "AirShelfDeEsser.h"

namespace du
{
void AirShelfDeEsser::prepare (double sampleRate)
{
    sr = (float) sampleRate;
    shelfCoef = 1.0f - std::exp (-6.28318530718f * 8500.0f / sr);
    detCoef = 1.0f - std::exp (-6.28318530718f * 6000.0f / sr);
    setBandpass (detM, sr, 7000.0f, 2.0f);
    setBandpass (bandL, sr, 6800.0f, 1.3f);
    bandR.copyCoeffsFrom (bandL);
    lastAir = -1.0f;
    lastMode = -1.0f;
    setControls (0.0f, 0.0f);
    reset();
}

void AirShelfDeEsser::reset() noexcept
{
    env = 0.0f;
    shelfLpL = shelfLpR = 0.0f;
    detLp = 0.0f;
    bandHot = false;
    detM.reset();
    bandL.reset(); bandR.reset();
    shelfL.reset(); shelfR.reset();
}

void AirShelfDeEsser::setControls (float air01, float mode01) noexcept
{
    air01 = clampf (air01, 0.0f, 1.0f);
    mode01 = clampf (mode01, 0.0f, 1.0f);
    if (std::abs (mode01 - lastMode) > 0.002f)
    {
        lastMode = mode01;
        const float attMs = lerpf (1.6f, 6.0f, mode01);
        const float relMs = lerpf (28.0f, 70.0f, mode01);
        attack = 1.0f - std::exp (-1.0f / (attMs * 0.001f * sr));
        release = 1.0f - std::exp (-1.0f / (relMs * 0.001f * sr));
        maxDepth = lerpf (0.78f, 0.62f, mode01);
    }
    if (std::abs (air01 - lastAir) > 0.002f)
    {
        lastAir = air01;
        shelfAmt = std::pow (10.0f, (8.0f * air01) / 20.0f) - 1.0f;
        Biquad shelf;
        setHighShelf (shelf, sr, 8500.0f, 8.0f * air01);
        shelfL.copyCoeffsFrom (shelf);
        shelfR.copyCoeffsFrom (shelf);
    }
}
} // namespace du
