#include "stdafx.h"
#include "ObjectInspector.h"
#include <cmath>
#include <limits>

const WorldProp* ObjectInspector::FindProp(const GameSession& game, ResourceKey key)
{
    const auto chunk = game.World().Chunks().find({key.x, key.y});
    if (chunk == game.World().Chunks().end() || key.index < 0 ||
        static_cast<std::size_t>(key.index) >= chunk->second.props.size())
    {
        return nullptr;
    }
    return &chunk->second.props[key.index];
}

InspectedObject ObjectInspector::Pick(const GameSession& game,
                                      const IsometricCamera& camera,
                                      double x,
                                      double y)
{
    InspectedObject result;
    double nearest = std::numeric_limits<double>::max();
    // 작은 드롭·시체 표지를 먼저 검사해 인물이 위에 서 있어도 선택할 수 있게 한다.
    for (const auto& drop : game.Drops())
    {
        const auto point = camera.Project(drop.position, .15);
        const double score = std::hypot(x - point.x, y - point.y);
        if (score < 13 && score < nearest)
        {
            nearest = score;
            result = {InspectedKind::Drop, drop.id, {}};
        }
    }
    if (result.kind != InspectedKind::None)
    {
        return result;
    }
    for (const auto& corpse : game.Corpses())
    {
        const auto point = camera.Project(corpse.position, .1);
        const double score = std::hypot((x - point.x) / 36, (y - point.y) / 16);
        if (score < 1 && score < nearest)
        {
            nearest = score;
            result = {InspectedKind::Corpse, corpse.id, {}};
        }
    }
    if (result.kind != InspectedKind::None)
    {
        return result;
    }
    // 인물의 몸과 기절 표지 안에서 클릭 중심에 가까운 대상을 찾는다.
    for (const auto& c : game.Characters())
    {
        if (!c.discovered || !c.Alive())
        {
            continue;
        }
        const auto feet = camera.Project(c.position);
        const double bodyHeight = !c.Conscious() ? 14 : c.kind == CreatureKind::Monster ? 45 : 78;
        const double centerY = feet.y - bodyHeight * .5;
        const double score = std::hypot((x - feet.x) / 28, (y - centerY) / (bodyHeight * .5 + 8));
        if (score < 1 && score < nearest)
        {
            nearest = score;
            result = {InspectedKind::Character, c.id, {}};
        }
    }
    if (result.kind != InspectedKind::None)
    {
        return result;
    }
    for (const auto& entry : game.World().Chunks())
    {
        const auto& chunk = entry.second;
        for (std::size_t i = 0; i < chunk.prefabs.size(); ++i)
        {
            const auto& prefab = chunk.prefabs[i];
            const bool building = prefab.index < 24;
            const WorldPosition center{prefab.position.x + (building ? 3 : 0),
                                       prefab.position.y - (building ? 3 : 0)};
            const auto point = camera.Project(center, building ? 1.2 : 1);
            const double score = std::hypot((x - point.x) / (building ? 100 : 60),
                                            (y - point.y) / (building ? 95 : 50));
            if (score < 1 && score < nearest)
            {
                nearest = score;
                result = {InspectedKind::Prefab, 0, {chunk.x, chunk.y, static_cast<int>(i)}};
            }
        }
    }
    if (result.kind != InspectedKind::None)
    {
        return result;
    }
    nearest = -std::numeric_limits<double>::max();
    for (const auto& entry : game.World().Chunks())
    {
        const auto& chunk = entry.second;
        for (std::size_t i = 0; i < chunk.props.size(); ++i)
        {
            const auto& prop = chunk.props[i];
            const ResourceKey key{chunk.x, chunk.y, static_cast<int>(i)};
            if (prop.kind != PropKind::Grass && game.ResourceHealth(key) <= 0)
            {
                continue;
            }
            const auto point = camera.Project(prop.position);
            const double height = prop.kind == PropKind::Tree   ? 130 * prop.scale
                                  : prop.kind == PropKind::Rock ? 30
                                                                : 18;
            const double width = prop.kind == PropKind::Tree ? 55 * prop.scale : 28;
            if (std::abs(x - point.x) < width && y >= point.y - height && y <= point.y + 10 &&
                point.y > nearest)
            {
                nearest = point.y;
                result = {InspectedKind::Resource, 0, key};
            }
        }
    }
    return result;
}

const WorldPrefab* ObjectInspector::FindPrefab(const GameSession& game, ResourceKey key)
{
    const auto chunk = game.World().Chunks().find({key.x, key.y});
    if (chunk == game.World().Chunks().end() || key.index < 0 ||
        static_cast<std::size_t>(key.index) >= chunk->second.prefabs.size())
    {
        return nullptr;
    }
    return &chunk->second.prefabs[key.index];
}
