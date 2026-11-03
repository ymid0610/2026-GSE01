#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>
#include <cstdint>

namespace Colony
{
    constexpr int TownCount = 7;
    constexpr int ResidentsPerTown = 30;
    constexpr int BeastsPerTown = 18;
    constexpr double TownRadius = 12;
    constexpr double WalkSpeed = 4;
    constexpr double TownSpacing = WalkSpeed * 20;
    constexpr double WorldExtent = 120;

    struct Vec
    {
        double x = 0, y = 0;
    };

    inline double Distance(Vec a, Vec b)
    {
        return std::hypot(a.x - b.x, a.y - b.y);
    }
    enum class Job
    {
        Player,
        Hunter,
        Raider,
        Merchant,
        Seeker,
        Guard,
        Beast,
        Courier
    };
    enum class Status
    {
        Failure,
        Success,
        Running
    };
    enum class NodeType
    {
        Selector,
        Sequence,
        Leaf
    };
    struct Agent;
    struct World;

    struct Node
    {
        NodeType type = NodeType::Leaf;
        std::function<Status(World&, Agent&, double)> action;
        std::vector<Node> children;
        Status Tick(World& world, Agent& agent, double dt) const;
    };

    struct Agent
    {
        int id = 0;
        std::wstring name;
        Job job = Job::Hunter;
        Vec p;
        int home = 0, destination = 0;
        double hp = 100, maximum = 100, oxygen = 100, hunger = 100;
        double money = 60, insight = 0, greed = .2;
        double cooldown = 0, rest = 0, respawn = 0, crime = 0, study = 0, work = 0;
        int food = 2, cargo = 0, attacker = -1, kills = 0, discoveries = 0;
        std::wstring state = L"준비";
        std::vector<std::uint64_t> knownRumors;
        int house = -1, migrationTarget = -1, reservedHouse = -1;
        double caution = .5, ambition = .5, curiosity = .5;
        double migrationCooldown = 60, homeTimer = 0;
        std::uint64_t migrationNews = 0;
        std::wstring migrationReason;
        std::vector<std::uint64_t> knownNews;
        Vec facing = {0, 1};
        Vec routeGoal;
        std::vector<Vec> route;

        bool Alive() const
        {
            return respawn <= 0 && hp > 0;
        }
    };

    struct Town
    {
        std::wstring name;
        Vec p;
        double money = 1800, oxygen = 1200, power = 600, production = 0;
        int food = 160, cargo = 40;
        double bid = 7, ask = 10;
        double danger = 0;
        std::vector<std::uint64_t> receivedNews;
    };

    struct House
    {
        int id = -1, town = -1, occupant = -1, reservedFor = -1;
        Vec p;
    };

    struct News
    {
        std::uint64_t id = 0;
        int origin = -1;
        double created = 0, safety = 1, prosperity = 1, discovery = 0;
        std::wstring message;
    };

    struct Mail
    {
        std::uint64_t id = 0, news = 0;
        int from = -1, to = -1, carrier = -1;
        double sent = 0, eta = 0;
        bool delivered = false;
        bool expired = false;
        std::wstring channel;
    };

    struct Counters
    {
        int trades = 0, hunts = 0, raids = 0, studies = 0, deaths = 0;
        int murders = 0, rumorSpreads = 0;
        int mailDelivered = 0, courierDelivered = 0, migrations = 0;
    };

    struct WorldEvent
    {
        std::uint64_t id = 0;
        double time = 0;
        std::string type;
        int actor = -1, target = -1, town = -1;
        Vec position;
        double amount = 0;
        std::uint64_t source = 0;
        std::wstring message;
    };

    struct Rumor
    {
        std::uint64_t id = 0, sourceEvent = 0;
        double time = 0;
        int actor = -1, target = -1, witnesses = 0, town = -1;
        std::wstring message;
        std::vector<int> holders;
    };

    struct World
    {
        std::vector<Agent> agents;
        std::vector<Town> towns;
        std::vector<Vec> ruins;
        // Static scenery belongs to the world, never to the moving camera grid.
        std::vector<Vec> trees;
        std::vector<std::wstring> events;
        std::vector<WorldEvent> history;
        std::vector<Rumor> rumors;
        std::vector<House> houses;
        std::vector<News> news;
        std::vector<Mail> mail;
        std::uint64_t nextNewsId = 1, nextMailId = 1;
        double newsTimer = 0;
        std::uint64_t nextEventId = 1;
        double rumorTimer = 0;
        Counters counts;
        double time = 0;
        Node tree;
        World();
        void Tick(double dt);
        int TownAt(Vec p) const;
        bool Move(Agent& a, Vec target, double dt, double speed = 3);
        bool CanStand(Vec p) const;
        std::vector<Vec> HouseRoute(Vec start, Vec goal, int town) const;
        int FindTarget(const Agent& a, bool beast, double range) const;
        bool Strike(Agent& a, Agent& b);
        bool Trade(Agent& a);
        bool BuyFood(Agent& a);
        bool Eat(Agent& a);
        bool Train(Agent& a);
        bool Study(Agent& a, double dt);
        void Log(const std::wstring& text);
        std::uint64_t Record(const std::string& type,
                             const std::wstring& text,
                             int actor = -1,
                             int target = -1,
                             Vec position = {},
                             double amount = 0,
                             std::uint64_t source = 0);
        void Witness(const WorldEvent& incident);
        void SpreadRumors();
        void InitializeSettlements();
        void UpdateSociety(double dt);
        void PublishNews();
        void Deliver(Mail& letter);
        bool CourierWork(Agent& agent, double dt);
        bool ConsiderMigration(Agent& agent);
        bool MigrationStep(Agent& agent, double dt);
        void CancelMigration(Agent& agent);
        Vec HomePosition(const Agent& agent) const;
        int NearestNeighbor(int town, int variant = 0) const;
        void Hurt(Agent& victim, double damage, Agent* killer = nullptr);
        double TotalMoney() const;
    };

    const wchar_t* JobName(Job job);
}
