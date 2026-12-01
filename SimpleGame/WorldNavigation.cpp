#include "stdafx.h"
#include "WorldNavigation.h"
#include <queue>
#include <limits>

namespace
{
    constexpr double Cell = .4;
    constexpr double Margin = 8;

    double Distance(WorldPosition a, WorldPosition b)
    {
        return std::hypot(a.x - b.x, a.y - b.y);
    }

    WorldPosition Approach(WorldPosition from, WorldPosition target, double stop)
    {
        const double d = Distance(from, target);
        const double t = d > stop && d > .000001 ? (d - stop) / d : 0;
        return {from.x + (target.x - from.x) * t, from.y + (target.y - from.y) * t};
    }

    struct Node
    {
        double cost = std::numeric_limits<double>::infinity();
        int parent = -1;
        bool closed = false;
        signed char blocked = -1;
        std::vector<int> obstacles;
    };

    struct Candidate
    {
        double score, cost;
        int index;

        bool operator<(const Candidate& other) const
        {
            return score > other.score;
        }
    };
}

bool WorldNavigation::FindPath(WorldPosition start,
                               WorldPosition target,
                               double stop,
                               const std::vector<WorldCollision::Shape>& obstacles,
                               std::vector<WorldPosition>& path)
{
    path.clear();
    const double distance = Distance(start, target);
    const bool staged = distance > 16;
    if (staged)
    {
        target = Approach(start, target, distance - 16);
        stop = 0;
    }
    const auto finish = Approach(start, target, stop);
    if (WorldCollision::Clear(obstacles, start, finish))
    {
        path.push_back(finish);
        return true;
    }

    const WorldPosition origin{std::floor((std::min(start.x, target.x) - Margin) / Cell) * Cell,
                               std::floor((std::min(start.y, target.y) - Margin) / Cell) * Cell};
    const int width =
        static_cast<int>(std::ceil((std::max(start.x, target.x) + Margin - origin.x) / Cell)) + 1;
    const int height =
        static_cast<int>(std::ceil((std::max(start.y, target.y) + Margin - origin.y) / Cell)) + 1;
    std::vector<Node> nodes(width * height);
    const auto position = [&](int index)
    {
        return WorldPosition{origin.x + (index % width) * Cell, origin.y + (index / width) * Cell};
    };

    // 이 탐색 구간에 필요한 장애물만 셀에 연결한다. 모든 간선마다 월드 전체를 검사하지 않는다.
    for (int i = 0; i < static_cast<int>(obstacles.size()); ++i)
    {
        const auto& shape = obstacles[i];
        const double extent =
            shape.radius + shape.halfX + shape.halfY + WorldCollision::CharacterRadius + Cell;
        const int left =
            std::max(0, static_cast<int>(std::ceil((shape.center.x - extent - origin.x) / Cell)));
        const int right = std::min(
            width - 1, static_cast<int>(std::floor((shape.center.x + extent - origin.x) / Cell)));
        const int top =
            std::max(0, static_cast<int>(std::ceil((shape.center.y - extent - origin.y) / Cell)));
        const int bottom = std::min(
            height - 1, static_cast<int>(std::floor((shape.center.y + extent - origin.y) / Cell)));
        for (int y = top; y <= bottom; ++y)
        {
            for (int x = left; x <= right; ++x)
            {
                nodes[y * width + x].obstacles.push_back(i);
            }
        }
    }
    const auto blocked = [&](int index)
    {
        auto& node = nodes[index];
        if (node.blocked < 0)
        {
            node.blocked = 0;
            for (int i : node.obstacles)
            {
                const auto correction = obstacles[i].Correction(position(index));
                if (std::hypot(correction.x, correction.y) > .00001)
                {
                    node.blocked = 1;
                    break;
                }
            }
        }
        return node.blocked != 0;
    };
    const auto edgeClear = [&](int from, int to)
    {
        for (int cell : {from, to})
        {
            for (int i : nodes[cell].obstacles)
            {
                if (std::isfinite(
                        WorldCollision::FirstHit(obstacles[i],
                                                 position(from),
                                                 position(to),
                                                 WorldCollision::CharacterRadius - .00001)))
                {
                    return false;
                }
            }
        }
        return true;
    };
    const auto heuristic = [&](int index)
    {
        return std::max(0.0, Distance(position(index), target) - stop);
    };
    const auto complete = [&](int index, WorldPosition end)
    {
        std::vector<WorldPosition> reversed{end};
        for (; index >= 0; index = nodes[index].parent)
        {
            reversed.push_back(position(index));
        }
        // 보이는 다음 지점까지 연결해 격자 모양의 잔떨림을 줄인다.
        WorldPosition previous = start;
        for (int next = static_cast<int>(reversed.size()) - 1; next >= 0;)
        {
            int furthest = next;
            for (int i = next - 1; i >= 0; --i)
            {
                if (WorldCollision::Clear(obstacles, previous, reversed[i]))
                {
                    furthest = i;
                }
            }
            path.push_back(reversed[furthest]);
            previous = path.back();
            next = furthest - 1;
        }
        return true;
    };

    std::priority_queue<Candidate> open;
    const int startX = static_cast<int>(std::round((start.x - origin.x) / Cell));
    const int startY = static_cast<int>(std::round((start.y - origin.y) / Cell));
    // 시작점을 가상 노드로 연결해 격자 반올림으로 벽 안에 놓이는 문제를 피한다.
    for (int y = startY - 1; y <= startY + 1; ++y)
    {
        for (int x = startX - 1; x <= startX + 1; ++x)
        {
            if (x < 0 || y < 0 || x >= width || y >= height)
            {
                continue;
            }
            const int index = y * width + x;
            if (!blocked(index) && WorldCollision::Clear(obstacles, start, position(index)))
            {
                nodes[index].cost = Distance(start, position(index));
                open.push({nodes[index].cost + heuristic(index), nodes[index].cost, index});
            }
        }
    }

    int closest = -1;
    while (!open.empty())
    {
        const auto current = open.top();
        open.pop();
        auto& node = nodes[current.index];
        if (node.closed || current.cost > node.cost + .000001)
        {
            continue;
        }
        node.closed = true;
        if (closest < 0 || heuristic(current.index) < heuristic(closest))
        {
            closest = current.index;
        }
        const auto here = position(current.index);
        const auto end = Approach(here, target, stop);
        if (Distance(here, target) <= stop + Cell * 2 &&
            WorldCollision::Clear(obstacles, here, end))
        {
            return complete(current.index, end);
        }
        const int cx = current.index % width, cy = current.index / width;
        for (int y = cy - 1; y <= cy + 1; ++y)
        {
            for (int x = cx - 1; x <= cx + 1; ++x)
            {
                if (x < 0 || y < 0 || x >= width || y >= height || (x == cx && y == cy))
                {
                    continue;
                }
                const int next = y * width + x;
                if (nodes[next].closed || blocked(next))
                {
                    continue;
                }
                const double cost = node.cost + Distance(here, position(next));
                if (cost >= nodes[next].cost || !edgeClear(current.index, next))
                {
                    continue;
                }
                nodes[next].cost = cost;
                nodes[next].parent = current.index;
                open.push({cost + heuristic(next), cost, next});
            }
        }
    }
    // 먼 목표의 임시 분할점이 나무/벽 안에 걸려도 원래 목표까지 막혔다고 판단하지 않는다.
    // 이번 구간에서 가까워진 지점까지 진행한 뒤 다음 구간에서 다시 탐색한다.
    if (staged && closest >= 0 && heuristic(closest) < Distance(start, target) - Cell)
    {
        return complete(closest, position(closest));
    }
    return false;
}
