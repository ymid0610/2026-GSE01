#include "stdafx.h"
#include "OpenWorldModel.h"
#include <array>
#include <queue>
#include <limits>

namespace Colony
{
    bool World::CanStand(Vec p) const
    {
        if (std::abs(p.x) > WorldExtent || std::abs(p.y) > WorldExtent)
        {
            return false;
        }
        const int town = TownAt(p);
        if (town < 0)
        {
            return true;
        }
        for (int i = town * 36; i < (town + 1) * 36; ++i)
        {
            const auto& h = houses[i];
            if (std::abs(p.x - h.p.x) < .98 && std::abs(p.y - h.p.y) < .87)
            {
                return false;
            }
        }
        if (std::abs(p.x - towns[town].p.x) < 1.05)
        {
            if (std::abs(p.y - towns[town].p.y - 9) < .95 ||
                std::abs(p.y - towns[town].p.y + 9) < .95)
            {
                return false;
            }
        }
        return true;
    }

    std::vector<Vec> World::HouseRoute(Vec start, Vec goal, int town) const
    {
        constexpr int Size = 25, Count = Size * Size;
        constexpr double Step = 1.3;
        const Vec center = towns[town].p;
        const double d = Distance(goal, center);
        if (d > 14)
        {
            goal = {center.x + (goal.x - center.x) * 14 / d,
                    center.y + (goal.y - center.y) * 14 / d};
        }
        auto index = [&](Vec p)
        {
            const int x = std::max(
                0,
                std::min(Size - 1,
                         static_cast<int>(std::round((p.x - center.x) / Step)) + Size / 2));
            const int y = std::max(
                0,
                std::min(Size - 1,
                         static_cast<int>(std::round((p.y - center.y) / Step)) + Size / 2));
            return y * Size + x;
        };
        auto point = [&](int i) -> Vec
        {
            return {center.x + (i % Size - Size / 2) * Step,
                    center.y + (i / Size - Size / 2) * Step};
        };
        const int first = index(start);
        int last = index(goal);
        std::array<bool, Count> clear;
        for (int i = 0; i < Count; ++i)
        {
            clear[i] = CanStand(point(i));
        }
        clear[first] = true;
        if (!clear[last])
        {
            double best = 1e9;
            for (int i = 0; i < Count; ++i)
            {
                if (clear[i] && Distance(point(i), goal) < best)
                {
                    best = Distance(point(i), goal);
                    last = i;
                }
            }
        }
        std::array<double, Count> cost;
        cost.fill(std::numeric_limits<double>::infinity());
        std::array<int, Count> parent;
        parent.fill(-1);
        using Entry = std::pair<double, int>;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
        cost[first] = 0;
        open.push({Distance(point(first), point(last)), first});
        while (!open.empty())
        {
            const int current = open.top().second;
            open.pop();
            if (current == last)
            {
                break;
            }
            for (int y = -1; y <= 1; ++y)
            {
                for (int x = -1; x <= 1; ++x)
                {
                    if (x == 0 && y == 0)
                    {
                        continue;
                    }
                    const int nx = current % Size + x, ny = current / Size + y;
                    if (nx < 0 || ny < 0 || nx >= Size || ny >= Size)
                    {
                        continue;
                    }
                    const int next = ny * Size + nx;
                    if (!clear[next])
                    {
                        continue;
                    }
                    if (x && y && (!clear[current + y * Size] || !clear[current + x]))
                    {
                        continue;
                    }
                    const double candidate = cost[current] + (x && y ? 1.41421356237 : 1);
                    if (candidate >= cost[next])
                    {
                        continue;
                    }
                    cost[next] = candidate;
                    parent[next] = current;
                    open.push({candidate + Distance(point(next), point(last)) / Step, next});
                }
            }
        }
        std::vector<Vec> path;
        if (parent[last] < 0)
        {
            return path;
        }
        for (int node = last; node != first; node = parent[node])
        {
            path.push_back(point(node));
        }
        std::reverse(path.begin(), path.end());
        return path;
    }
}