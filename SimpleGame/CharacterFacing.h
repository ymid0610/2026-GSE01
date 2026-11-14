#pragma once
#include "WorldTypes.h"
#include <cmath>

namespace CharacterFacing
{
    inline float Yaw(WorldPosition direction)
    {
        // 현재 로더는 GLB를 사용하며, 실제 얼굴은 +Z, 배낭은 -Z에 있다.
        // 게임 heading의 양수 방향은 -Y축 회전이므로 +Z 정면은 (-sin(angle), cos(angle))로 향한다.
        return static_cast<float>(std::atan2(-direction.x, direction.y));
    }
}
