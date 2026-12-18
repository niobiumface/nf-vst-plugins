#pragma once

namespace tr
{
class SafetyLimiter
{
public:
    float process (float x) const noexcept;
};
} // namespace tr
