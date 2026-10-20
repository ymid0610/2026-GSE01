#include "../SimpleGame/OpenWorldModel.h"
#include <iostream>
#include <stdexcept>
#include <set>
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
    World w;
    Check(w.towns.size() == 7, "seven villages");
    Check(w.houses.size() == 252, "36 houses per village");
    std::set<int> owners;
    for (int t = 0; t < 7; ++t)
    {
        int residents = 0;
        for (const auto& a : w.agents)
        {
            if (a.job == Job::Player || a.job == Job::Beast || a.home != t)
            {
                continue;
            }
            ++residents;
            Check(a.house >= 0 && w.houses[a.house].occupant == a.id, "every NPC owns a house");
            Check(w.houses[a.house].town == t, "house matches home");
            Check(owners.insert(a.house).second, "unique ownership");
        }
        Check(residents == 30, "30 residents per village");
        Check(std::abs(Distance(w.towns[t].p, w.towns[w.NearestNeighbor(t)].p) / WalkSpeed - 20) <
                  .001,
              "20 second neighbor spacing");
    }
    Agent walker;
    walker.p = w.towns[0].p;
    for (int i = 0; i < 400; ++i)
    {
        w.Move(walker, w.towns[1].p, .05, WalkSpeed);
    }
    Check(Distance(walker.p, w.towns[1].p) < .25, "walk reaches neighbor in 20 seconds");
    auto& a = w.agents[5];
    a.migrationCooldown = 0;
    a.knownNews = {w.news[0].id};
    Check(!w.ConsiderMigration(a), "cannot move on unknown remote facts");
    a.migrationCooldown = 0;
    a.knownNews = {w.news[0].id, w.news[6].id};
    a.ambition = a.curiosity = 1;
    const int oldHouse = a.house;
    const double money = w.TotalMoney();
    Check(w.ConsiderMigration(a), "known attractive report triggers migration");
    const int target = a.migrationTarget, newHouse = a.reservedHouse;
    Check(w.houses[newHouse].reservedFor == a.id && w.houses[oldHouse].occupant == a.id,
          "reservation retains current home");
    for (int i = 0; i < 2000 && a.migrationTarget >= 0; ++i)
    {
        w.MigrationStep(a, .05);
    }
    Check(a.home == target && a.house == newHouse, "physical arrival commits migration");
    Check(w.houses[oldHouse].occupant < 0 && w.houses[newHouse].occupant == a.id,
          "atomic house ownership transfer");
    Check(w.TotalMoney() == money, "migration does not create money");
    World killed;
    auto& mover = killed.agents[5];
    mover.migrationCooldown = 0;
    mover.knownNews = {killed.news[0].id, killed.news[6].id};
    mover.ambition = mover.curiosity = 1;
    Check(killed.ConsiderMigration(mover), "prepare interrupted migration");
    const int reserve = mover.reservedHouse, home = mover.home;
    killed.Hurt(mover, 1000);
    Check(mover.migrationTarget < 0 && mover.home == home && killed.houses[reserve].reservedFor < 0,
          "death releases reservation without losing home");
    World post;
    for (int i = 0; i < 380; ++i)
    {
        post.Tick(.05);
    }
    Check(post.counts.mailDelivered == 0, "no instant inter-village mail");
    for (int i = 0; i < 25; ++i)
    {
        post.Tick(.05);
    }
    Check(post.counts.mailDelivered >= 14, "scheduled postal arrival");
    World carrier;
    auto& courier = carrier.agents[9];
    for (int i = 0; i < 1600 && carrier.counts.courierDelivered == 0; ++i)
    {
        carrier.CourierWork(courier, .05);
    }
    Check(carrier.counts.courierDelivered > 0, "physical courier delivery");
    World full;
    for (auto& h : full.houses)
    {
        if (h.occupant < 0)
        {
            h.reservedFor = 999;
        }
    }
    auto& blocked = full.agents[5];
    blocked.migrationCooldown = 0;
    blocked.ambition = blocked.curiosity = 1;
    blocked.knownNews = {full.news[0].id, full.news[6].id};
    Check(!full.ConsiderMigration(blocked), "no migration without available housing");
    World simultaneous;
    int planned = 0;
    for (int i = 1; i <= ResidentsPerTown; ++i)
    {
        auto& a = simultaneous.agents[i];
        a.migrationCooldown = 0;
        a.ambition = a.curiosity = 1;
        a.knownNews = {simultaneous.news[0].id, simultaneous.news[6].id};
        planned += simultaneous.ConsiderMigration(a);
    }
    Check(planned <= 5, "pending departures respect source population floor");
    Check(!simultaneous.CanStand(simultaneous.houses[0].p), "house walls collide");
    Check(simultaneous.CanStand(simultaneous.HomePosition(simultaneous.agents[1])),
          "house doorway remains accessible");
    World expired;
    expired.time = 181;
    expired.UpdateSociety(.05);
    Check(expired.mail[0].expired && !expired.mail[0].delivered,
          "undelivered letters expire without false arrival");
    std::cout << "PASS: 7 villages, 210 homes, 20s walk, delayed mail, physical couriers, "
                 "evidence-based migration, reservations and interruption\n";
}
