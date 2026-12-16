#pragma once
#include "WorldTypes.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

// 이동·길찾기·탄환이 공유하는 바닥 충돌. 인물끼리는 통과한다.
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
        bool blocksProjectiles = false, vaultable = false;

        bool operator==(const Shape& other) const
        {
            return center.x == other.center.x && center.y == other.center.y &&
                   halfX == other.halfX && halfY == other.halfY && angle == other.angle &&
                   radius == other.radius && blocksProjectiles == other.blocksProjectiles &&
                   vaultable == other.vaultable;
        }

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
                {
                    correction.x = (p.x < 0 ? -1 : 1) * (x + clearance);
                }
                else
                {
                    correction.y = (p.y < 0 ? -1 : 1) * (y + clearance);
                }
            }
            return {correction.x * std::cos(angle) - correction.y * std::sin(angle),
                    correction.x * std::sin(angle) + correction.y * std::cos(angle)};
        }
    };

    // 선분에서 처음 충돌하는 위치를 0~1로 반환한다. 충돌하지 않으면 infinity다.
    inline double CircleHit(WorldPosition start, WorldPosition delta, double radius)
    {
        const double c = start.x * start.x + start.y * start.y - radius * radius;
        if (c < 0)
        {
            return 0;
        }
        const double a = delta.x * delta.x + delta.y * delta.y;
        const double b = start.x * delta.x + start.y * delta.y;
        const double discriminant = b * b - a * c;
        if (a < 1e-16 || b >= 0 || discriminant < 0)
        {
            return std::numeric_limits<double>::infinity();
        }
        const double t = (-b - std::sqrt(discriminant)) / a;
        return t >= 0 && t <= 1 ? t : std::numeric_limits<double>::infinity();
    }

    inline double BoxHit(WorldPosition start, WorldPosition delta, double halfX, double halfY)
    {
        double enter = 0, leave = 1;
        const auto axis = [&](double p, double d, double half)
        {
            if (std::abs(d) < 1e-12)
            {
                return std::abs(p) <= half;
            }
            double a = (-half - p) / d, b = (half - p) / d;
            if (a > b)
            {
                std::swap(a, b);
            }
            enter = std::max(enter, a);
            leave = std::min(leave, b);
            return enter <= leave;
        };
        return axis(start.x, delta.x, halfX) && axis(start.y, delta.y, halfY)
                   ? enter
                   : std::numeric_limits<double>::infinity();
    }

    inline double FirstHit(const Shape& shape,
                           WorldPosition start,
                           WorldPosition end,
                           double padding = 0)
    {
        // 멀리 떨어진 장애물은 회전·정밀 교차 계산 전에 제외한다.
        const double extent = shape.radius + shape.halfX + shape.halfY + padding;
        if (shape.center.x + extent < std::min(start.x, end.x) ||
            shape.center.x - extent > std::max(start.x, end.x) ||
            shape.center.y + extent < std::min(start.y, end.y) ||
            shape.center.y - extent > std::max(start.y, end.y))
        {
            return std::numeric_limits<double>::infinity();
        }
        const auto a = shape.Local(start), b = shape.Local(end);
        const WorldPosition delta{b.x - a.x, b.y - a.y};
        if (shape.radius > 0)
        {
            return CircleHit(a, delta, shape.radius + padding);
        }
        // 사각형에 원 반지름을 더한 둥근 모서리까지 정확히 검사한다.
        double hit = std::min(BoxHit(a, delta, shape.halfX + padding, shape.halfY),
                              BoxHit(a, delta, shape.halfX, shape.halfY + padding));
        if (padding > 0)
        {
            for (int x : {-1, 1})
            {
                for (int y : {-1, 1})
                {
                    hit = std::min(
                        hit,
                        CircleHit({a.x - x * shape.halfX, a.y - y * shape.halfY}, delta, padding));
                }
            }
        }
        return hit;
    }

    inline double FirstHit(const std::vector<Shape>& obstacles,
                           WorldPosition start,
                           WorldPosition end,
                           double padding = 0,
                           bool projectilesOnly = false)
    {
        double hit = std::numeric_limits<double>::infinity();
        for (const auto& shape : obstacles)
        {
            if (!projectilesOnly || shape.blocksProjectiles)
            {
                hit = std::min(hit, FirstHit(shape, start, end, padding));
            }
        }
        return hit;
    }

    inline bool Clear(const std::vector<Shape>& obstacles,
                      WorldPosition start,
                      WorldPosition end,
                      double padding = CharacterRadius)
    {
        // 이동 충돌로 벽에 정확히 접한 시작점에서도 밖으로 나올 수 있게 한다.
        return !std::isfinite(FirstHit(obstacles, start, end, std::max(0.0, padding - .00001)));
    }

    inline WorldPosition Move(WorldPosition position,
                              WorldPosition displacement,
                              const std::vector<Shape>& obstacles)
    {
        // 얇은 벽을 한 프레임에 넘지 않도록 반지름보다 작은 간격으로 나눈다.
        const int steps = std::max(
            1, static_cast<int>(std::ceil(std::hypot(displacement.x, displacement.y) / .08)));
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
                {
                    break;
                }
            }
            const bool blocked = std::any_of(obstacles.begin(),
                                             obstacles.end(),
                                             [&](const Shape& shape)
                                             {
                                                 const auto c = shape.Correction(candidate);
                                                 return std::hypot(c.x, c.y) > .00001;
                                             });
            if (!blocked)
            {
                position = candidate; // 법선 방향만 밀어내 벽을 따라 이동할 수 있다.
            }
        }
        return position;
    }
}
