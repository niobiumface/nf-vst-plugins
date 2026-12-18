#include "SceneComponent.h"

namespace boilin
{

SceneComponent::SceneComponent()
{
    setInterceptsMouseClicks (false, false);
    setOpaque (false);
}

void SceneComponent::setLevel (int newLevel, bool different)
{
    if (newLevel != level)
        frame = 0;
    level = newLevel;
    framesAreDifferent = different;
}

} // namespace boilin
