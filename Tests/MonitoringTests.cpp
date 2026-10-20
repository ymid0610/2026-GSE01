#include "../SimpleGame/MonitoringSnapshot.h"
#include "../SimpleGame/MonitoringServer.h"
#include <iostream>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <chrono>
#include <algorithm>
#include <cstring>

using namespace Colony;

void Check(bool value, const char* message)
{
    if (!value)
    {
        throw std::runtime_error(message);
    }
}

int main(int argc, char** argv)
{
    World w;
    for (auto& a : w.agents)
    {
        a.p = {-55, -55};
    }
    auto& killer = w.agents[0];
    auto& victim = w.agents[1];
    auto& witness = w.agents[2];
    auto& listener = w.agents[3];
    killer.p = victim.p = {20, 20};
    victim.hp = 1;
    witness.p = {21, 20};
    const double initialMoney = w.TotalMoney();
    Check(w.Strike(killer, victim), "murder hit");
    Check(w.counts.murders == 1, "murder classification");
    Check(w.rumors.size() == 1 && w.rumors[0].witnesses == 1, "only nearby living witness");
    Check(w.rumors[0].holders[0] == witness.id, "witness identity");
    Check(witness.knownRumors.size() == 1 && listener.knownRumors.empty(), "knowledge visibility");
    Check(w.TotalMoney() == initialMoney, "event instrumentation preserves money");
    Check(!w.Strike(killer, victim) && w.counts.murders == 1, "no duplicate death event");
    witness.p = listener.p = {0, 0};
    w.SpreadRumors();
    Check(w.counts.rumorSpreads == 1 && listener.knownRumors.size() == 1, "local rumor spread");
    for (int i = 0; i < 10; ++i)
    {
        w.SpreadRumors();
    }
    Check(w.counts.rumorSpreads == 1, "deduplicate rumor recipients");
    const auto rumorId = w.rumors[0].id;
    auto transfer = std::find_if(w.history.begin(),
                                 w.history.end(),
                                 [](const WorldEvent& e)
                                 {
                                     return e.type == "rumor_spread";
                                 });
    Check(transfer != w.history.end() && transfer->source == rumorId, "source event linkage");
    World isolated;
    for (auto& a : isolated.agents)
    {
        a.p = {-55, -55};
    }
    isolated.agents[0].p = isolated.agents[1].p = {20, 20};
    isolated.agents[1].hp = 1;
    isolated.Strike(isolated.agents[0], isolated.agents[1]);
    Check(isolated.rumors.empty(), "no invented witness");
    for (int i = 0; i < 600; ++i)
    {
        w.Record("info", L"buffer");
    }
    Check(w.history.size() == 512 && w.history.back().id == w.nextEventId - 1,
          "bounded ordered event history");
    w.Record("info", L"한국어 \"quote\" \\path\n\t\r\x0001 \U0001f680");
    Monitoring::Runtime runtime;
    runtime.session = "test-session";
    runtime.sequence = 12;
    runtime.initialMoney = initialMoney;
    runtime.paused = true;
    std::ofstream fixture("monitoring-fixture.json", std::ios::binary);
    fixture << Monitoring::Snapshot(w, runtime);
    fixture.close();
    Check(fixture.good(), "fixture file");
    std::cout << "PASS: murder, witnesses, propagation, deduplication, bounded history, snapshot "
                 "fixture\n";
    if (argc > 1 && std::strcmp(argv[1], "--serve") == 0)
    {
        Monitoring::Server server;
        World live;
        runtime.initialMoney = live.TotalMoney();
        runtime.paused = false;
        runtime.sequence = 0;
        server.Publish(Monitoring::Snapshot(live, runtime));
        Check(server.Start(18765, L"SimpleGame/Monitoring/index.html"), "server start");
        Monitoring::Server conflict;
        Check(!conflict.Start(18765, L"SimpleGame/Monitoring/index.html"),
              "occupied port fails safely");
        const int frames = argc > 2 && std::strcmp(argv[2], "--dashboard") == 0 ? 2000 : 400;
        for (int i = 0; i < frames; ++i)
        {
            for (int tick = 0; tick < 5; ++tick)
            {
                live.Tick(.05);
            }
            runtime.sequence = i + 1;
            server.Publish(Monitoring::Snapshot(live, runtime));
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        server.Stop();
        Check(server.Start(18765, L"SimpleGame/Monitoring/index.html"), "server restart");
        server.Stop();
    }
}
