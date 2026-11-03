#include "../SimpleGame/OpenWorldModel.h"
#include <iostream>
#include <set>
#include <stdexcept>
using namespace Colony;

void Check(bool value, const char* message)
{
    if (!value)
    {
        throw std::runtime_error(message);
    }
}

int main()
{
    World world;
    const auto initial = world.trees;
    Check(!initial.empty(), "world contains trees");
    std::set<std::pair<int, int>> positions;
    for (const Vec p : initial)
    {
        Check(std::abs(p.x) <= WorldExtent && std::abs(p.y) <= WorldExtent,
              "tree within world bounds");
        Check(world.TownAt(p) < 0, "no trees generated inside towns");
        Check(static_cast<int>(p.x) % 3 == 0 && static_cast<int>(p.y) % 3 == 0,
              "grid anchored at world origin");
        Check(positions.insert({static_cast<int>(p.x), static_cast<int>(p.y)}).second,
              "unique tree position");
    }
    World repeated;
    Check(repeated.trees.size() == initial.size(), "repeatable tree count");
    for (std::size_t i = 0; i < initial.size(); ++i)
    {
        Check(Distance(initial[i], repeated.trees[i]) == 0, "repeatable tree positions");
    }
    // Cross both positive and negative integer boundaries that shifted the old camera lattice.
    const Vec samples[] = {{.9, .9}, {1.1, 1.1}, {-.9, -.9}, {-1.1, -1.1}, {30, -16}, {-40, -69}};
    for (Vec focus : samples)
    {
        world.agents[0].p = focus;
        world.Tick(.05);
        Check(world.trees.size() == initial.size(), "moving must not create or delete trees");
        for (std::size_t i = 0; i < initial.size(); ++i)
        {
            Check(Distance(initial[i], world.trees[i]) == 0, "moving must not reposition trees");
        }
    }
    std::cout << "PASS: " << initial.size()
              << " world-fixed trees, deterministic placement, town exclusion, positive/negative "
                 "boundary movement\n";
}