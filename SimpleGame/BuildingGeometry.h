#pragma once
#include "ChunkWorld.h"
#include "BlenderCollisionData.h"
#include "WorldCollision.h"

// 표시·출입 판정·문 충돌이 같은 프리팹 좌표를 사용한다.
namespace BuildingGeometry
{
    inline bool IsBuilding(const WorldPrefab& prefab)
    {
        return prefab.index >= 0 && prefab.index < 24;
    }

    inline WorldPosition ToWorld(const WorldPrefab& prefab, WorldPosition local)
    {
        const double c = std::cos(prefab.angle), s = std::sin(prefab.angle);
        return {prefab.position.x + local.x * c - local.y * s,
                prefab.position.y + local.x * s + local.y * c};
    }

    inline bool Contains(const WorldPrefab& prefab, WorldPosition position)
    {
        if (!IsBuilding(prefab))
        {
            return false;
        }
        const WorldCollision::Shape frame{prefab.position, 0, 0, prefab.angle};
        const auto p = frame.Local(position);
        const auto& floor = BlenderCollision::Interiors[prefab.index];
        return p.x > floor.minX + .15 && p.x < floor.maxX - .15 && p.y > floor.minY + .15 &&
               p.y < floor.maxY - .15;
    }

    inline WorldPosition DoorPosition(const WorldPrefab& prefab)
    {
        const auto& b = BlenderCollision::Doors[prefab.index].closed;
        return ToWorld(prefab, {(b.minX + b.maxX) * .5, (b.minY + b.maxY) * .5});
    }

    inline WorldCollision::Shape DoorShape(const WorldPrefab& prefab, bool open)
    {
        const auto& door = BlenderCollision::Doors[prefab.index];
        const auto& b = door.closed;
        WorldPosition center{(b.minX + b.maxX) * .5, (b.minY + b.maxY) * .5};
        if (open)
        {
            center = {door.hingeX - (center.y - door.hingeY),
                      door.hingeY + (center.x - door.hingeX)};
        }
        return {ToWorld(prefab, center),
                (b.maxX - b.minX) * .5,
                (b.maxY - b.minY) * .5,
                prefab.angle + (open ? 1.5707963267948966 : 0),
                0,
                true};
    }
}
