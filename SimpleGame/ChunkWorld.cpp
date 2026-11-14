#include "stdafx.h"
#include "ChunkWorld.h"
#include "FaunaCatalog.h"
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

WorldChunk ProceduralChunkGenerator::Generate(std::int64_t x, std::int64_t y) const
{
    WorldChunk chunk;
    chunk.x = x;
    chunk.y = y;
    const auto region = static_cast<std::int64_t>(std::floor((double(x) + 2) / 4) +
                                                  std::floor((double(y) + 2) / 4));
    chunk.theme = static_cast<int>((region % 6 + 6) % 6);
    if (x % 3 == 0 && y % 3 == 0)
    {
        const int building =
            (x == 0 && y == 0)
                ? 0
                : static_cast<int>(
                      Mix(static_cast<std::uint64_t>(x) ^ Mix(static_cast<std::uint64_t>(y))) % 24);
        chunk.prefabs.push_back({building, {double(x) * 16 + 2, double(y) * 16 + 12}});
    }
    if (x == 0 && y == 0 && !chunk.prefabs.empty())
    {
        chunk.prefabs[0].position = {-6, -1};
    }
    if (x % 5 == 0 && y % 5 == 0)
    {
        chunk.prefabs.push_back({35 + chunk.theme % 3, {double(x) * 16 + 12, double(y) * 16 + 3}});
    }
    const auto faunaHash =
        Mix(seed ^ Mix(static_cast<std::uint64_t>(x)) ^ Mix(static_cast<std::uint64_t>(y) + 13));
    if (x == 0 && y == 0)
    {
        chunk.prefabs.push_back({FaunaCatalog::Prefab(0, 0), {-5, 5}, -.8f});
        chunk.prefabs.push_back({FaunaCatalog::Prefab(1, 1), {4, -4}, 1.2f});
    }
    else if (faunaHash % 3 == 0)
    {
        const int species = chunk.theme * 4 + static_cast<int>((faunaHash >> 4) % 4);
        const int palette = static_cast<int>((faunaHash >> 8) % 3);
        const WorldPosition position{double(x) * 16 + 10, double(y) * 16 + 10};
        // 시작 거점은 인접 청크에 걸친다. 동물이 실내 가구 위에 생성되지 않게 제외한다.
        const bool insideStarter =
            position.x > -8 && position.x < 2 && position.y > -9 && position.y < 1;
        if (!insideStarter)
        {
            chunk.prefabs.push_back({FaunaCatalog::Prefab(species, palette),
                                     position,
                                     static_cast<float>((faunaHash % 628) / 100.0)});
        }
    }
    auto state = Mix(seed ^ Mix(static_cast<std::uint64_t>(x)) ^
                     Mix(static_cast<std::uint64_t>(y) + 0x9e3779b97f4a7c15ULL));
    const auto random = [&state]()
    {
        state += 0x9e3779b97f4a7c15ULL;
        return static_cast<double>(Mix(state) >> 11) / 9007199254740992.0;
    };
    // 청크를 4×4 셀로 나눠 셀마다 하나씩 배치하면 오브젝트가 한곳에 몰리지 않는다.
    for (int row = 0; row < 4; ++row)
    {
        for (int column = 0; column < 4; ++column)
        {
            WorldProp prop;
            prop.position = {
                static_cast<double>(x) * WorldChunk::Size + column * 4 + 1 + random() * 2,
                static_cast<double>(y) * WorldChunk::Size + row * 4 + 1 + random() * 2};
            prop.kind = static_cast<PropKind>(static_cast<int>(random() * 3));
            prop.scale = static_cast<float>(.55 + random() * .3);
            prop.angle = static_cast<float>(random() * 6.283185307);
            // 건물 바닥 안에 무작위 나무와 광석이 겹치지 않도록 비워 둔다.
            const double localX = prop.position.x - double(x) * 16,
                         localY = prop.position.y - double(y) * 16;
            if (x % 3 == 0 && y % 3 == 0 && localX < 10 && localY > 4 && localY < 14)
            {
                continue;
            }
            if (prop.position.x > -8 && prop.position.x < 2 && prop.position.y > -9 &&
                prop.position.y < 1)
            {
                continue;
            }
            bool overlapsFauna = false;
            for (const auto& prefab : chunk.prefabs)
            {
                if (FaunaCatalog::Species(prefab.index) >= 0 &&
                    std::hypot(prop.position.x - prefab.position.x,
                               prop.position.y - prefab.position.y) < 1.8)
                {
                    overlapsFauna = true;
                    break;
                }
            }
            // 시작 동물은 인접 청크의 식생과도 겹치지 않도록 같은 좌표로 검사한다.
            if (std::hypot(prop.position.x + 5, prop.position.y - 5) < 1.8 ||
                std::hypot(prop.position.x - 4, prop.position.y + 4) < 1.8)
            {
                overlapsFauna = true;
            }
            if (!overlapsFauna)
            {
                chunk.props.push_back(prop);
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
