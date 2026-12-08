#pragma once
#include "WorldTypes.h"
#include <cstdint>
#include <map>
#include <memory>
#include <utility>
#include <vector>

enum class PropKind
{
    Tree,
    Rock,
    Grass
};

// 생성 결과는 모델 ID 대신 의미(나무·바위·풀)를 저장해 Blender 에셋과 분리한다.
struct WorldProp
{
    WorldPosition position;
    PropKind kind;
    float scale = 1, angle = 0;
};

// 월드를 나누는 관리 단위다. 청크 좌표 (x, y)와 내부 오브젝트를 함께 보관한다.
struct WorldPrefab
{
    int index = 0;
    WorldPosition position;
    float angle = 0;
};

struct WorldRoad
{
    WorldPosition corner;
    double width = 0, depth = 0;
};

struct WorldChunk
{
    static constexpr int Size = 16;
    std::int64_t x = 0, y = 0;
    int theme = 0;
    std::vector<WorldRoad> roads;
    std::vector<WorldProp> props;
    std::vector<WorldPrefab> prefabs;
};

// 생성 규칙만 정의한다. 새 세계관의 생성기를 구현해 ChunkWorld에 전달할 수 있다.
class ChunkGenerator
{
public:
    virtual ~ChunkGenerator() = default;
    virtual WorldChunk Generate(std::int64_t x, std::int64_t y) const = 0;
};

// 같은 시드와 청크 좌표라면 방문 순서와 관계없이 같은 콘텐츠를 생성한다.
class ProceduralChunkGenerator final : public ChunkGenerator
{
public:
    explicit ProceduralChunkGenerator(std::uint64_t seed = 2026);
    WorldChunk Generate(std::int64_t x, std::int64_t y) const override;
    double ForestDensity(WorldPosition position) const;
    bool RoadAt(WorldPosition position, double margin = 0) const;
    bool SettlementAt(WorldPosition position, double margin = 0) const;

private:
    double Street(std::int64_t index, bool horizontal) const;
    std::vector<WorldPrefab> Village(std::int64_t x, std::int64_t y) const;
    std::vector<WorldRoad> RoadsNear(WorldPosition position) const;
    std::uint64_t Hash(std::int64_t x, std::int64_t y, int salt) const;

    std::uint64_t seed;
};

// 생성기를 소유하고 카메라 주변 청크만 유지한다. 게임 규칙과 렌더링은 담당하지 않는다.
class ChunkWorld
{
public:
    using Coordinate = std::pair<std::int64_t, std::int64_t>;
    static constexpr int LoadRadius = 2; // 중심 포함 5×5개이므로 최대 25개만 메모리에 남는다.
    explicit ChunkWorld(std::unique_ptr<ChunkGenerator> generator);
    void Update(WorldPosition focus);
    const std::map<Coordinate, WorldChunk>& Chunks() const;

private:
    std::unique_ptr<ChunkGenerator> generator;
    std::map<Coordinate, WorldChunk> chunks;
};
