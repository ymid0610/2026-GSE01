#pragma once
#include "Renderer.h"

namespace LevelArt
{
    enum Sprite
    {
        Astronaut,
        Drone,
        Guardian,
        Ore,
        Salvage,
        Plant,
        Rock,
        Habitat,
        Beacon,
        Loot
    };

    void Draw(Renderer& renderer,
              Sprite sprite,
              Point feet,
              float pixel = 2.2f,
              bool flip = false,
              float flash = 0);
    void Disc(Renderer& renderer, Point center, float rx, float ry, Color color);
}
