#include "../SimpleGame/ChunkWorld.h"
#include "../SimpleGame/FaunaCatalog.h"
#include "../SimpleGame/BuildingGeometry.h"
#include <cmath>
#include <cstring>
#include <set>
#include <array>
#include <iostream>
#include <stdexcept>

void Check(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

bool Same(const WorldChunk& a, const WorldChunk& b)
{
    if (a.x != b.x || a.y != b.y || a.props.size() != b.props.size() || a.theme != b.theme ||
        a.prefabs.size() != b.prefabs.size() || a.roads.size() != b.roads.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < a.props.size(); ++i)
    {
        const auto& p = a.props[i];
        const auto& q = b.props[i];
        if (p.position.x != q.position.x || p.position.y != q.position.y || p.kind != q.kind ||
            p.scale != q.scale || p.angle != q.angle)
        {
            return false;
        }
    }
    for (std::size_t i = 0; i < a.prefabs.size(); ++i)
    {
        const auto& p = a.prefabs[i];
        const auto& q = b.prefabs[i];
        if (p.index != q.index || p.position.x != q.position.x || p.position.y != q.position.y ||
            p.angle != q.angle)
        {
            return false;
        }
    }
    for (std::size_t i = 0; i < a.roads.size(); ++i)
    {
        const auto& p = a.roads[i];
        const auto& q = b.roads[i];
        if (p.corner.x != q.corner.x || p.corner.y != q.corner.y || p.width != q.width ||
            p.depth != q.depth)
        {
            return false;
        }
    }
    return true;
}

void StructuredWorld()
{
    ProceduralChunkGenerator generator(2026);
    int trees = 0, rocks = 0, emptyChunks = 0, denseChunks = 0, starterBuildings = 0;
    std::set<std::pair<long long, long long>> anchors;
    for (int y = -8; y <= 8; ++y)
    {
        for (int x = -8; x <= 8; ++x)
        {
            const auto chunk = generator.Generate(x, y);
            int localTrees = 0;
            for (const auto& road : chunk.roads)
            {
                Check(road.width > 0 && road.depth > 0 && road.corner.x >= x * 16 &&
                          road.corner.y >= y * 16 &&
                          road.corner.x + road.width <= x * 16 + 16.00001 &&
                          road.corner.y + road.depth <= y * 16 + 16.00001,
                      "road fragments are clipped to their owning chunk");
            }
            for (const auto& prop : chunk.props)
            {
                Check(!generator.RoadAt(prop.position, .99) &&
                          !generator.SettlementAt(prop.position, 1.19),
                      "roads, entrances and village lots remain free of vegetation and rocks");
                if (prop.kind == PropKind::Tree)
                {
                    ++trees;
                    ++localTrees;
                    Check(generator.ForestDensity(prop.position) > .35,
                          "trees occur in coherent forest patches");
                }
                if (prop.kind == PropKind::Rock)
                {
                    ++rocks;
                    const auto density = generator.ForestDensity(prop.position);
                    Check(density > .08 && density < .8,
                          "rocks follow forest margins instead of empty terrain");
                }
            }
            emptyChunks += localTrees == 0;
            denseChunks += localTrees >= 8;
            for (const auto& prefab : chunk.prefabs)
            {
                if (!BuildingGeometry::IsBuilding(prefab))
                {
                    continue;
                }
                Check(anchors
                          .emplace(std::llround(prefab.position.x * 100),
                                   std::llround(prefab.position.y * 100))
                          .second,
                      "buildings spanning chunks have exactly one owner");
                const auto door = BuildingGeometry::DoorPosition(prefab);
                Check(generator.RoadAt(door, .02), "each village entrance joins its access path");
                if (std::abs(prefab.position.x) < 45 && std::abs(prefab.position.y) < 20)
                {
                    ++starterBuildings;
                }
            }
        }
    }
    Check(trees > 300 && rocks > 30 && emptyChunks > 20 && denseChunks > 15,
          "map contains dense forest, open terrain and restrained rock clusters");
    Check(starterBuildings == 8, "starter village consists of eight buildings around roads");
    for (int i = -256; i <= 256; ++i)
    {
        Check(generator.RoadAt({double(i), 2}) && generator.RoadAt({8, double(i)}),
              "village trunk roads remain connected across positive and negative chunk boundaries");
    }
}

int main(int argc, char** argv)
{
    if (argc > 1 && std::strcmp(argv[1], "--map") == 0)
    {
        ProceduralChunkGenerator generator(2026);
        std::cout << "kind,x,y,width,depth\n";
        for (int y = -4; y < 12; ++y)
        {
            for (int x = -4; x < 12; ++x)
            {
                const auto chunk = generator.Generate(x, y);
                for (const auto& road : chunk.roads)
                {
                    std::cout << "road," << road.corner.x << ',' << road.corner.y << ','
                              << road.width << ',' << road.depth << '\n';
                }
                for (const auto& prop : chunk.props)
                {
                    if (prop.kind == PropKind::Grass)
                    {
                        continue;
                    }
                    std::cout << (prop.kind == PropKind::Tree ? "tree," : "rock,")
                              << prop.position.x << ',' << prop.position.y << ",0,0\n";
                }
                for (const auto& building : chunk.prefabs)
                {
                    if (!BuildingGeometry::IsBuilding(building))
                    {
                        continue;
                    }
                    const auto& floor = BlenderCollision::Interiors[building.index];
                    const auto a = BuildingGeometry::ToWorld(building, {floor.minX, floor.minY});
                    const auto b = BuildingGeometry::ToWorld(building, {floor.maxX, floor.maxY});
                    std::cout << "building," << std::min(a.x, b.x) << ',' << std::min(a.y, b.y)
                              << ',' << std::abs(b.x - a.x) << ',' << std::abs(b.y - a.y) << '\n';
                }
            }
        }
        return 0;
    }

    StructuredWorld();
    std::set<int> faunaIds;
    for (int species = 0; species < 24; ++species)
    {
        for (int palette = 0; palette < 3; ++palette)
        {
            const int id = FaunaCatalog::Prefab(species, palette);
            Check(FaunaCatalog::Species(id) == species, "fauna species/palette round trip");
            faunaIds.insert(id);
        }
    }
    Check(faunaIds.size() == 72 && FaunaCatalog::Prefab(-1, 0) == -1 &&
              FaunaCatalog::Prefab(24, 0) == -1 && FaunaCatalog::Species(41) == -1 &&
              FaunaCatalog::Species(BlenderAssets::PrefabCount) == -1,
          "stable disjoint fauna IDs");
    std::set<int> spawnedSpecies;
    ProceduralChunkGenerator faunaGenerator(2026);
    for (int x = -12; x <= 12; ++x)
    {
        for (int y = -12; y <= 12; ++y)
        {
            const auto chunk = faunaGenerator.Generate(x, y);
            for (const auto& prefab : chunk.prefabs)
            {
                const int species = FaunaCatalog::Species(prefab.index);
                if (species < 0)
                {
                    continue;
                }
                Check(species / 4 == chunk.theme, "animals only spawn in their authored theme");
                spawnedSpecies.insert(species);
            }
        }
    }
    Check(spawnedSpecies.size() == 24, "all authored animal species appear in the infinite world");
    ProceduralChunkGenerator regions(42);
    Check(regions.Generate(-1, -1).theme == 0 && regions.Generate(0, 0).theme == 0,
          "starting neighborhood keeps one coherent region theme");
    for (int i = 0; i < 6; ++i)
    {
        Check(regions.Generate(i * 4, 0).theme == i, "all six themes exist in infinite world");
    }
    Check(!regions.Generate(0, 0).prefabs.empty(),
          "starting chunk contains authored prefab placement");

    ProceduralChunkGenerator generator(42), other(43);
    const auto reference = generator.Generate(-1, -1);
    generator.Generate(900, -300);
    Check(Same(reference, generator.Generate(-1, -1)), "load-order independent generation");
    Check(!Same(reference, other.Generate(-1, -1)), "seed changes generated content");
    for (const auto& prop : reference.props)
    {
        Check(prop.position.x >= -16 && prop.position.x < 0 && prop.position.y >= -16 &&
                  prop.position.y < 0,
              "negative chunk owns its props");
    }
    ChunkWorld world(std::unique_ptr<ChunkGenerator>(new ProceduralChunkGenerator(42)));
    world.Update({-.01, -.01});
    Check(world.Chunks().size() == 25 && world.Chunks().count({-3, -3}) == 1 &&
              world.Chunks().count({2, 2}) == 0,
          "negative positions use floor, not truncation");
    for (int i = 0; i < 100; ++i)
    {
        world.Update({i * 1337.0, -i * 157.0});
        Check(world.Chunks().size() == 25, "streaming memory stays bounded");
    }
    world.Update({-.01, -.01});
    Check(Same(reference, world.Chunks().at({-1, -1})), "evicted chunk regenerates identically");
    world.Update({16, 16});
    Check(world.Chunks().count({3, 3}) == 1 && world.Chunks().count({-2, -2}) == 0,
          "exact positive boundary enters the next chunk");
    std::cout << "PASS: seeded generation, negative boundaries, bounded streaming, regeneration\n";
}
