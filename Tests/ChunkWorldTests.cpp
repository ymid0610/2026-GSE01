#include "../SimpleGame/ChunkWorld.h"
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
    if (a.x != b.x || a.y != b.y || a.props.size() != b.props.size())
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
    return true;
}

int main()
{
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
