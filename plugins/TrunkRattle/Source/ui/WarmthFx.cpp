#include "WarmthFx.h"

namespace trwarmth
{
int stageOf (float warmth) noexcept
{
    return warmthStageFor (warmth);
}
} // namespace trwarmth
