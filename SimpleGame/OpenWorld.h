#pragma once
#include "OpenWorldModel.h"
#include "Renderer.h"
#include <array>
#include "ColonyModels.h"

class OpenWorld
{
public:
    void Update(double dt);
    void Render(Renderer& r);
    void Key(unsigned char key, bool down);
    void Arrow(int key, bool down);
    void ResetInput();

    void ReleaseGraphics()
    {
        models.Release();
    }

    std::string MonitoringJson(const std::string& session,
                               std::uint64_t sequence,
                               bool active,
                               bool visible) const;

private:
    Colony::World world;
    ColonyModels models;
    double initialMoney = world.TotalMoney();
    Colony::Vec camera;
    std::array<bool, 256> keys = {};
    std::array<bool, 4> arrows = {};
    int selected = 1;
    bool pk = false, paused = false, help = false, showMap = false;
    int speed = 1;
    double accumulator = 0;
    float slash = 0;
    Point Project(Colony::Vec p, float height = 0) const;
};
