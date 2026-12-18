#include "SafetyLimiter.h"
#include "FastMath.h"

#include <cmath>

namespace tr
{
float SafetyLimiter::process (float x) const noexcept
{
    constexpr float ceiling = 0.9885530947f; // -0.1 dBFS
    constexpr float knee = 0.90f;
    const float ax = std::fabs (x);

    if (ax <= knee)
        return x;

    const float u = (ax - knee) / (1.0f - knee);
    float shaped = knee + (ceiling - knee) * fastTanh (u);
    if (shaped > ceiling)
        shaped = ceiling;

    return std::copysign (shaped, x);
}
} // namespace tr
