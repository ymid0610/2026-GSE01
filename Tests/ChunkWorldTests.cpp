#include "../SimpleGame/ChunkWorld.h"
#include "../SimpleGame/FaunaCatalog.h"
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
    if (a.x != b.x || a.y != b.y || a.props.size() != b.props.size() || a.theme != b.theme || a.prefabs.size() != b.prefabs.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < a.props.size(); ++i)
    {
        const auto& p = a.props[i];
        const auto& q = b.props[i];
        if (p.position.x != q.position.x || p.position.y != q.position.y ||
            p.kind != q.kind || p.scale != q.scale || p.angle != q.angle)
        {
            return false;
        }
    }
    for (std::size_t i=0;i<a.prefabs.size();++i)
    {
        const auto& p=a.prefabs[i]; const auto& q=b.prefabs[i];
        if (p.index!=q.index || p.position.x!=q.position.x || p.position.y!=q.position.y || p.angle!=q.angle) { return false; }
    }
    return true;
}

int main()
{
    std::set<int> faunaIds;
    for (int species=0;species<24;++species)
    {
        for (int palette=0;palette<3;++palette)
        {
            const int id=FaunaCatalog::Prefab(species,palette);
            Check(FaunaCatalog::Species(id)==species,"fauna species/palette round trip");
            faunaIds.insert(id);
        }
    }
    Check(faunaIds.size()==72 && FaunaCatalog::Prefab(-1,0)==-1 &&
          FaunaCatalog::Prefab(24,0)==-1 && FaunaCatalog::Species(41)==-1 &&
          FaunaCatalog::Species(BlenderAssets::PrefabCount)==-1,"stable disjoint fauna IDs");
    std::set<int> spawnedSpecies;
    ProceduralChunkGenerator faunaGenerator(2026);
    for (int x=-12;x<=12;++x) for (int y=-12;y<=12;++y)
    {
        const auto chunk=faunaGenerator.Generate(x,y);
        for (const auto& prefab : chunk.prefabs)
        {
            const int species=FaunaCatalog::Species(prefab.index);
            if (species<0) { continue; }
            Check(species/4==chunk.theme,"animals only spawn in their authored theme");
            spawnedSpecies.insert(species);
        }
    }
    Check(spawnedSpecies.size()==24,"all authored animal species appear in the infinite world");
    ProceduralChunkGenerator regions(42);
    Check(regions.Generate(-1,-1).theme == 0 && regions.Generate(0,0).theme == 0,
          "starting neighborhood keeps one coherent region theme");
    for (int i=0;i<6;++i)
    { Check(regions.Generate(i*4,0).theme == i,"all six themes exist in infinite world"); }
    Check(!regions.Generate(0,0).prefabs.empty(),"starting chunk contains authored prefab placement");

    ProceduralChunkGenerator generator(42), other(43);
    const auto reference = generator.Generate(-1, -1);
    generator.Generate(900, -300);
    Check(Same(reference, generator.Generate(-1, -1)), "load-order independent generation");
    Check(!Same(reference, other.Generate(-1, -1)), "seed changes generated content");
    for (const auto& prop : reference.props)
    {
        Check(prop.position.x >= -16 && prop.position.x < 0 &&
                  prop.position.y >= -16 && prop.position.y < 0,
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
