#include "stdafx.h"
#include "ObjectInspector.h"
#include "BuildingGeometry.h"
#include <cmath>
#include <limits>

bool ObjectInspector::IsVisible(const GameSession& game, const InspectedObject& object)
{
    if (object.kind == InspectedKind::Character)
    {
        const auto* c = game.Find(object.id);
        return c && game.IsPositionVisible(c->position);
    }
    if (object.kind == InspectedKind::Corpse)
    {
        const auto* c = game.FindCorpse(object.id);
        return c && game.IsPositionVisible(c->position);
    }
    if (object.kind == InspectedKind::Resource)
    {
        const auto* prop = FindProp(game, object.resource);
        return prop && game.IsPositionVisible(prop->position);
    }
    if (object.kind == InspectedKind::Drop)
    {
        for (const auto& drop : game.Drops())
        {
            if (drop.id == object.id)
            {
                return game.IsPositionVisible(drop.position);
            }
        }
        return false;
    }
    if (object.kind == InspectedKind::Station)
    {
        const auto* station = game.FindStation({object.resource, object.id});
        return station && game.BuildingInteriorVisible(object.resource);
    }
    if (object.kind == InspectedKind::Construction)
    {
        return object.id >= 0 && static_cast<std::size_t>(object.id) < game.Structures().size() &&
               game.IsPositionVisible(game.Structures()[object.id].center);
    }
    if (object.kind == InspectedKind::Prefab)
    {
        const auto* prefab = FindPrefab(game, object.resource);
        return prefab && (prefab->index < 24 || game.IsPositionVisible(prefab->position));
    }
    return true;
}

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
        if (!game.IsPositionVisible(drop.position))
        {
            continue;
        }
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
        if (!game.IsPositionVisible(corpse.position))
        {
            continue;
        }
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
        if (!c.discovered || !c.Alive() || !game.IsPositionVisible(c.position))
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
    for (const auto& station : game.Stations())
    {
        if (!game.BuildingInteriorVisible(station.key.building))
        {
            continue;
        }
        const auto point = camera.Project(station.position, .65);
        const double score = std::hypot((x - point.x) / 22, (y - point.y) / 18);
        if (score < 1 && score < nearest)
        {
            nearest = score;
            result = {InspectedKind::Station, station.key.index, station.key.building};
        }
    }
    for (std::size_t i = 0; i < game.Structures().size(); ++i)
    {
        const auto& piece = game.Structures()[i];
        const double height = piece.kind == BuildKind::Floor     ? .03
                              : piece.kind == BuildKind::LowWall ? .45
                                                                 : 1.3;
        const auto p = camera.Project(piece.center, height);
        const auto score = std::hypot((x - p.x) / 43, (y - p.y) / 52);
        if (score < 1 && score < nearest && game.IsPositionVisible(piece.center))
        {
            nearest = score;
            result = {InspectedKind::Construction, static_cast<int>(i), {}};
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
            if (!building && !game.IsPositionVisible(prefab.position))
            {
                continue;
            }
            WorldPosition center = prefab.position;
            if (building)
            {
                const auto& limits = BlenderCollision::Interiors[prefab.index];
                center = BuildingGeometry::ToWorld(
                    prefab, {(limits.minX + limits.maxX) * .5, (limits.minY + limits.maxY) * .5});
            }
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
            if (!game.IsPositionVisible(prop.position))
            {
                continue;
            }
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
