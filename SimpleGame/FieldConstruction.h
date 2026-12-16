#pragma once
#include "WorldCollision.h"

enum class BuildKind
{
    Floor,
    Wall,
    Door,
    LowWall
};

struct PlacedStructure
{
    BuildKind kind;
    WorldPosition center;
    bool rotated = false;
    bool open = false;

    double Angle() const
    {
        return rotated ? 1.5707963267948966 : 0;
    }

    WorldPosition Along(double offset) const
    {
        return {center.x + (rotated ? 0 : offset), center.y + (rotated ? offset : 0)};
    }

    WorldPosition ModelOrigin() const
    {
        return kind == BuildKind::Floor ? WorldPosition{center.x - 1, center.y + 1} : Along(-1);
    }

    WorldCollision::Shape Shape(double offset, double width) const
    {
        return {Along(offset), width * .5, .12, Angle(), 0, true, kind == BuildKind::LowWall};
    }

    WorldCollision::Shape DoorLeaf(bool opened) const
    {
        if (!opened)
        {
            return Shape(0, 1.1);
        }
        const auto hinge = Along(-.55);
        const WorldPosition pivot =
            rotated ? WorldPosition{hinge.x - .55, hinge.y} : WorldPosition{hinge.x, hinge.y + .55};
        return {pivot, .55, .12, Angle() + 1.5707963267948966, 0, true};
    }

    int Cost() const
    {
        return kind == BuildKind::Floor || kind == BuildKind::LowWall ? 2
               : kind == BuildKind::Wall                              ? 4
                                                                      : 6;
    }

    static PlacedStructure At(BuildKind kind, WorldPosition cursor, bool rotated)
    {
        const auto cell = [](double coordinate)
        {
            return std::floor(coordinate * .5) * 2 + 1;
        };
        const auto edge = [](double coordinate)
        {
            return std::round(coordinate * .5) * 2;
        };
        if (kind == BuildKind::Floor)
        {
            return {kind, {cell(cursor.x), cell(cursor.y)}};
        }
        return {kind,
                rotated ? WorldPosition{edge(cursor.x), cell(cursor.y)}
                        : WorldPosition{cell(cursor.x), edge(cursor.y)},
                rotated};
    }
};
