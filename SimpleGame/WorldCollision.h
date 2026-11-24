#pragma once
#include "WorldTypes.h"
#include <algorithm>
#include <cmath>
#include <vector>

// 이동 전용 바닥 충돌. 인물은 장애물 목록에 넣지 않으므로 동료끼리는 통과한다.
namespace WorldCollision
{
    inline constexpr double CharacterRadius = .28;

    inline double PropRadius(bool tree, double scale)
    {
        // 나무는 수관 대신 줄기, 바위는 지면의 몸체를 기준으로 한다.
        return (tree ? .25 : .65) * scale;
    }

    struct Shape
    {
        WorldPosition center;
        double halfX = 0, halfY = 0, angle = 0, radius = 0;

        bool Near(WorldPosition position, double travel) const
        {
            return std::hypot(position.x - center.x, position.y - center.y) <=
                   travel + CharacterRadius + radius + std::hypot(halfX, halfY);
        }

        WorldPosition Local(WorldPosition position) const
        {
            const double x = position.x - center.x, y = position.y - center.y;
            return {x * std::cos(angle) + y * std::sin(angle),
                    -x * std::sin(angle) + y * std::cos(angle)};
        }

        // 원-원 또는 원-회전 사각형의 최소 분리 벡터를 월드 좌표로 돌려준다.
        WorldPosition Correction(WorldPosition position) const
        {
            const auto p = Local(position);
            const WorldPosition closest{std::clamp(p.x, -halfX, halfX),
                                        std::clamp(p.y, -halfY, halfY)};
            const double dx = p.x - closest.x, dy = p.y - closest.y;
            const double distance = std::hypot(dx, dy);
            const double clearance = CharacterRadius + radius;
            WorldPosition correction;
            if (distance >= clearance)
            {
                return {};
            }
            if (distance > .0000001)
            {
                correction = {dx * (clearance - distance) / distance,
                              dy * (clearance - distance) / distance};
            }
            else
            {
                // 로드/생성 시 겹쳤다면 가장 가까운 바깥 면으로 빠져나온다.
                const double x = halfX - std::abs(p.x), y = halfY - std::abs(p.y);
                if (x < y)
                    correction.x = (p.x < 0 ? -1 : 1) * (x + clearance);
                else
                    correction.y = (p.y < 0 ? -1 : 1) * (y + clearance);
            }
            return {correction.x * std::cos(angle) - correction.y * std::sin(angle),
                    correction.x * std::sin(angle) + correction.y * std::cos(angle)};
        }
    };

    inline WorldPosition Move(WorldPosition position,
                              WorldPosition displacement,
                              const std::vector<Shape>& obstacles)
    {
        // 얇은 벽을 한 프레임에 넘지 않도록 반지름보다 작은 간격으로 나눈다.
        const int steps = std::max(1, static_cast<int>(std::ceil(
                                          std::hypot(displacement.x, displacement.y) / .08)));
        for (int step = 0; step < steps; ++step)
        {
            WorldPosition candidate{position.x + displacement.x / steps,
                                    position.y + displacement.y / steps};
            for (int pass = 0; pass < 8; ++pass)
            {
                bool corrected = false;
                for (const auto& shape : obstacles)
                {
                    const auto correction = shape.Correction(candidate);
                    candidate.x += correction.x;
                    candidate.y += correction.y;
                    corrected |= std::hypot(correction.x, correction.y) > .000001;
                }
                if (!corrected)
                    break;
            }
            const bool blocked = std::any_of(obstacles.begin(), obstacles.end(),
                                            [&](const Shape& shape)
                                            {
                                                const auto c = shape.Correction(candidate);
                                                return std::hypot(c.x, c.y) > .00001;
                                            });
            if (!blocked)
                position = candidate; // 법선 방향만 밀어내 벽을 따라 이동할 수 있다.
        }
        return position;
    }
}
