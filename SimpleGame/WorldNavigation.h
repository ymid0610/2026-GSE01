#pragma once
#include "WorldCollision.h"
#include <vector>

namespace WorldNavigation
{
    // 먼 목적지는 구간별로 탐색한다. 길찾기 비용이 무한 맵의 크기에 비례하지 않는다.
    bool FindPath(WorldPosition start,
                  WorldPosition target,
                  double stop,
                  const std::vector<WorldCollision::Shape>& obstacles,
                  std::vector<WorldPosition>& path);
}
