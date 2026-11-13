#include "stdafx.h"
#include "ChunkWorld.h"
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
            chunk.props.push_back(prop);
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
