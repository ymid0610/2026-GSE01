#include "stdafx.h"
#include "ChunkWorld.h"
#include "FaunaCatalog.h"
#include "BuildingGeometry.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace
{
    // 좌표와 시드를 섞는 정수 해시다. 전역 난수 상태를 쓰지 않아 로드 순서에 영향받지 않는다.
    std::uint64_t Mix(std::uint64_t value)
    {
        value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
        value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
        return value ^ (value >> 31);
    }
}

ProceduralChunkGenerator::ProceduralChunkGenerator(std::uint64_t seed)
    : seed(seed)
{
}

std::uint64_t ProceduralChunkGenerator::Hash(std::int64_t x, std::int64_t y, int salt) const
{
    return Mix(seed ^ Mix(static_cast<std::uint64_t>(x)) ^
               Mix(static_cast<std::uint64_t>(y) + 0x9e3779b97f4a7c15ULL) ^ Mix(salt));
}

double ProceduralChunkGenerator::Street(std::int64_t index, bool horizontal) const
{
    // 행·열이 공유하는 도로 좌표: 인접 마을의 길이 청크 경계에서도 끊어지지 않는다.
    const double offset = horizontal ? 2 : 8;
    return double(index) * 128 + offset +
           (index == 0 ? 0 : double(Hash(index, horizontal ? 1 : 0, 41) % 21) - 10);
}

std::vector<WorldPrefab> ProceduralChunkGenerator::Village(std::int64_t x, std::int64_t y) const
{
    std::vector<WorldPrefab> buildings;
    const double cx = Street(x, false), cy = Street(y, true);
    const int archetypes[] = {0, 1, 2, 4, 3, 5, 8, 6};
    const double lots[] = {-11, -23, 11, 23};
    for (int row = 0; row < 2; ++row)
    {
        for (int lot = 0; lot < 4; ++lot)
        {
            const int slot = row * 4 + lot;
            const int type = slot == 0 ? int(Hash(x, y, 71) % 6) + 16 : archetypes[slot];
            WorldPrefab building;
            building.index = x == 0 && y == 0 && slot == 0 ? 0 : type;
            building.angle = row == 0 ? 0.f : 3.14159265358979323846f;
            const auto& door = BlenderCollision::Doors[building.index].closed;
            const auto offset =
                BuildingGeometry::ToWorld(building, {(door.minX + door.maxX) * .5, 0});
            building.position = {cx + lots[lot] - offset.x, cy + (row == 0 ? -3 : 3)};
            buildings.push_back(building);
        }
    }
    return buildings;
}

std::vector<WorldRoad> ProceduralChunkGenerator::RoadsNear(WorldPosition position) const
{
    std::vector<WorldRoad> roads;
    const auto mx = static_cast<std::int64_t>(std::floor(position.x / 128));
    const auto my = static_cast<std::int64_t>(std::floor(position.y / 128));
    for (auto y = my - 1; y <= my + 1; ++y)
    {
        roads.push_back({{position.x - 256, Street(y, true) - 1.8}, 512, 3.6});
        for (auto x = mx - 1; x <= mx + 1; ++x)
        {
            if (y == my)
            {
                roads.push_back({{Street(x, false) - 1.8, position.y - 256}, 3.6, 512});
            }
            for (const auto& building : Village(x, y))
            {
                const auto door = BuildingGeometry::DoorPosition(building);
                const double road = Street(y, true);
                roads.push_back(
                    {{door.x - .8, std::min(door.y, road)}, 1.6, std::abs(road - door.y)});
            }
        }
    }
    return roads;
}

bool ProceduralChunkGenerator::RoadAt(WorldPosition position, double margin) const
{
    for (const auto& road : RoadsNear(position))
    {
        if (position.x >= road.corner.x - margin &&
            position.x <= road.corner.x + road.width + margin &&
            position.y >= road.corner.y - margin &&
            position.y <= road.corner.y + road.depth + margin)
        {
            return true;
        }
    }
    return false;
}

bool ProceduralChunkGenerator::SettlementAt(WorldPosition position, double margin) const
{
    const auto mx = static_cast<std::int64_t>(std::floor(position.x / 128));
    const auto my = static_cast<std::int64_t>(std::floor(position.y / 128));
    for (auto y = my - 1; y <= my + 1; ++y)
    {
        for (auto x = mx - 1; x <= mx + 1; ++x)
        {
            if (std::abs(position.x - Street(x, false)) < 32 + margin &&
                std::abs(position.y - Street(y, true)) < 12 + margin)
            {
                return true;
            }
        }
    }
    return false;
}

double ProceduralChunkGenerator::ForestDensity(WorldPosition position) const
{
    // 64m 영역에 씨앗 숲을 두고 겹치는 타원형 수관을 합친다. 청크 단위 난수와 분리한다.
    const auto cellX = static_cast<std::int64_t>(std::floor(position.x / 64));
    const auto cellY = static_cast<std::int64_t>(std::floor(position.y / 64));
    double density = 0;
    for (auto y = cellY - 1; y <= cellY + 1; ++y)
    {
        for (auto x = cellX - 1; x <= cellX + 1; ++x)
        {
            const auto h = Hash(x, y, 101);
            const double cx = double(x) * 64 + 8 + (h % 49);
            const double cy = double(y) * 64 + 8 + ((h >> 8) % 49);
            const double rx = 20 + double((h >> 16) % 15), ry = 18 + double((h >> 24) % 15);
            const double dx = (position.x - cx) / rx, dy = (position.y - cy) / ry;
            const double ripple = .07 * std::sin(position.x * .19 + position.y * .13);
            density = std::max(density, std::clamp(1 - dx * dx - dy * dy + ripple, 0.0, 1.0));
        }
    }
    return density;
}

WorldChunk ProceduralChunkGenerator::Generate(std::int64_t x, std::int64_t y) const
{
    WorldChunk chunk;
    chunk.x = x;
    chunk.y = y;
    const double left = double(x) * WorldChunk::Size, top = double(y) * WorldChunk::Size;
    const auto region = static_cast<std::int64_t>(std::floor((double(x) + 2) / 4) +
                                                  std::floor((double(y) + 2) / 4));
    chunk.theme = static_cast<int>((region % 6 + 6) % 6);
    const WorldPosition center{left + 8, top + 8};
    const auto owns = [&](WorldPosition p)
    {
        return p.x >= left && p.x < left + 16 && p.y >= top && p.y < top + 16;
    };
    // 시작 건물의 기존 ID를 보존하고, 청크에 걸친 건물도 한 번만 생성한다.
    if (x == 0 && y == 0)
    {
        chunk.prefabs.push_back(Village(0, 0).front());
    }
    const auto mx = static_cast<std::int64_t>(std::floor(center.x / 128));
    const auto my = static_cast<std::int64_t>(std::floor(center.y / 128));
    for (auto vy = my - 1; vy <= my + 1; ++vy)
    {
        for (auto vx = mx - 1; vx <= mx + 1; ++vx)
        {
            const auto buildings = Village(vx, vy);
            for (std::size_t i = 0; i < buildings.size(); ++i)
            {
                if (vx == 0 && vy == 0 && i == 0)
                {
                    continue;
                }
                if (owns(buildings[i].position))
                {
                    chunk.prefabs.push_back(buildings[i]);
                }
            }
        }
    }
    const auto roads = RoadsNear(center);
    for (const auto& road : roads)
    {
        const double minX = std::max(left, road.corner.x), minY = std::max(top, road.corner.y);
        const double maxX = std::min(left + 16, road.corner.x + road.width);
        const double maxY = std::min(top + 16, road.corner.y + road.depth);
        if (maxX > minX && maxY > minY)
        {
            chunk.roads.push_back({{minX, minY}, maxX - minX, maxY - minY});
        }
    }
    // 3.2m 공통 격자에 작은 위치 편차만 준다. 숲 밀도가 나무 수를 결정하고 광석은 숲 가장자리에 모인다.
    constexpr double spacing = 3.2;
    const auto firstX = static_cast<std::int64_t>(std::floor(left / spacing)) - 1;
    const auto firstY = static_cast<std::int64_t>(std::floor(top / spacing)) - 1;
    for (auto gy = firstY; gy <= firstY + 7; ++gy)
    {
        for (auto gx = firstX; gx <= firstX + 7; ++gx)
        {
            const auto h = Hash(gx, gy, 201);
            const WorldPosition p{double(gx) * spacing + 1.1 + double(h % 1000) / 1000,
                                  double(gy) * spacing + 1.1 + double((h >> 10) % 1000) / 1000};
            if (!owns(p) || SettlementAt(p, 1.2))
            {
                continue;
            }
            bool onRoad = false;
            for (const auto& road : roads)
            {
                if (p.x > road.corner.x - 1 && p.x < road.corner.x + road.width + 1 &&
                    p.y > road.corner.y - 1 && p.y < road.corner.y + road.depth + 1)
                {
                    onRoad = true;
                    break;
                }
            }
            if (onRoad)
            {
                continue;
            }
            const double density = ForestDensity(p), roll = double((h >> 20) % 1000) / 1000;
            PropKind kind;
            if (density > .35 && roll < density * .86)
            {
                kind = PropKind::Tree;
            }
            else if (density > .08 && density < .8 && roll > .83)
            {
                kind = PropKind::Rock;
            }
            else if (roll < .17)
            {
                kind = PropKind::Grass;
            }
            else
            {
                continue;
            }
            chunk.props.push_back({p,
                                   kind,
                                   float(.65 + double((h >> 32) % 200) / 1000),
                                   float(double((h >> 40) % 628) / 100)});
        }
    }
    const auto h = Hash(x, y, 303);
    if (h % 3 == 0)
    {
        for (int attempt = 0; attempt < 4; ++attempt)
        {
            const auto a = Mix(h + attempt);
            const WorldPosition p{left + 2 + (a % 120) / 10.0, top + 2 + ((a >> 8) % 120) / 10.0};
            if (SettlementAt(p, 1) || RoadAt(p, 1))
            {
                continue;
            }
            bool occupied = false;
            for (const auto& prop : chunk.props)
            {
                if (std::hypot(p.x - prop.position.x, p.y - prop.position.y) < 1.8)
                {
                    occupied = true;
                    break;
                }
            }
            if (!occupied)
            {
                chunk.prefabs.push_back(
                    {FaunaCatalog::Prefab(chunk.theme * 4 + int((h >> 4) % 4), int((h >> 8) % 3)),
                     p,
                     float((h % 628) / 100.0)});
                break;
            }
        }
    }
    return chunk;
}

ChunkWorld::ChunkWorld(std::unique_ptr<ChunkGenerator> generator)
    : generator(std::move(generator))
{
    if (!this->generator)
    {
        throw std::invalid_argument("ChunkWorld requires a generator");
    }
}

void ChunkWorld::Update(WorldPosition focus)
{
    // 음수에서도 경계를 맞추려면 버림(floor)이 필요하다. 예: -0.1은 -1번 청크다.
    const auto x = static_cast<std::int64_t>(std::floor(focus.x / WorldChunk::Size));
    const auto y = static_cast<std::int64_t>(std::floor(focus.y / WorldChunk::Size));
    // 멀어진 청크부터 해제한다. 이동 거리가 늘어도 보관하는 청크 수는 늘지 않는다.
    for (auto it = chunks.begin(); it != chunks.end();)
    {
        if (it->first.first < x - LoadRadius || it->first.first > x + LoadRadius ||
            it->first.second < y - LoadRadius || it->first.second > y + LoadRadius)
        {
            it = chunks.erase(it);
        }
        else
        {
            ++it;
        }
    }
    // 필요한 청크가 없을 때만 생성한다. 재방문 시 같은 시드로 원래 배치를 복구한다.
    for (auto cy = y - LoadRadius; cy <= y + LoadRadius; ++cy)
    {
        for (auto cx = x - LoadRadius; cx <= x + LoadRadius; ++cx)
        {
            const Coordinate coordinate{cx, cy};
            if (chunks.find(coordinate) == chunks.end())
            {
                chunks.emplace(coordinate, generator->Generate(cx, cy));
            }
        }
    }
}

const std::map<ChunkWorld::Coordinate, WorldChunk>& ChunkWorld::Chunks() const
{
    return chunks;
}
