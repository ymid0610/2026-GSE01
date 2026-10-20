#pragma once
#include "OpenWorldModel.h"
#include <string>
#include <cstdint>

namespace Monitoring
{
    struct Runtime
    {
        std::string session;
        std::uint64_t sequence = 0;
        bool active = true, paused = false, visible = true;
        int speed = 1;
        double initialMoney = 0;
    };

    std::string Snapshot(const Colony::World& world, const Runtime& runtime);
}