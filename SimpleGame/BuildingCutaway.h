#pragma once
#include <cmath>

// 벽 방향을 월드로 회전하여 카메라(+X,+Z)를 향하는 면만 가린다. 충돌은 유지한다.
namespace BuildingCutaway
{
    constexpr unsigned Roof = 1, Door = 2, Furniture = 4;
    constexpr unsigned West = 8, East = 16, North = 32, South = 64;
    constexpr unsigned OpenWindowInsert = 128;

    inline bool Hidden(unsigned flags, double angle)
    {
        const double c = std::cos(angle), s = std::sin(angle);
        return (flags & Roof) || ((flags & West) && -c - s > .0001) ||
               ((flags & East) && c + s > .0001) || ((flags & North) && s - c > .0001) ||
               ((flags & South) && c - s > .0001);
    }
}
