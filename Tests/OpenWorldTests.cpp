#include "../SimpleGame/OpenWorldModel.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace Colony;

void Require(bool value, const char* message)
{
    if (!value)
    {
        throw std::runtime_error(message);
    }
}

int main()
{
    World w;
    auto& p = w.agents[0];
    const double money = w.TotalMoney();
    p.cargo = 3;
    Require(w.Trade(p), "sale at town");
    Require(p.cargo == 0 && p.money == 121, "actual inventory transfer");
    Require(w.TotalMoney() == money, "trade conserves money");
    p.p = {55, 55};
    p.cargo = 2;
    Require(!w.Trade(p), "no remote trading");
    auto& victim = w.agents[1];
    victim.p = p.p;
    victim.hp = 1;
    victim.cargo = 4;
    const double balance = victim.money;
    Require(w.Strike(p, victim), "PK hit");
    Require(!victim.Alive(), "death");
    Require(victim.money == balance - std::floor(balance * .5), "loot victim loss");
    Require(p.cargo == 6 && victim.cargo == 0, "loot cargo transfer");
    Require(w.TotalMoney() == money, "PK conserves money");
    Require(!w.Strike(p, victim), "no repeated corpse loot");
    p.p = w.ruins[0];
    for (int i = 0; i < 202; ++i)
    {
        w.Study(p, .05);
    }
    Require(p.discoveries == 1 && p.maximum == 102, "study milestone");
    World recovery;
    auto& injured = recovery.agents[1];
    injured.p = {20, 20};
    injured.hp = 10;
    recovery.Tick(.05);
    Require(injured.state == L"긴급 귀환", "survival interrupts job");
    World guard;
    auto& aggressor = guard.agents[0];
    aggressor.p = guard.agents[8].p;
    aggressor.crime = 20;
    double initialHp = aggressor.hp;
    for (int i = 0; i < 30; ++i)
    {
        guard.Tick(.05);
    }
    Require(aggressor.hp < initialHp, "guard responds to crime");
    World weights;
    for (auto& a : weights.agents)
    {
        if (a.id != 0 && a.id != 4)
        {
            a.respawn = 100;
        }
    }
    auto& raider = weights.agents[4];
    raider.p = {10, 0};
    weights.agents[0].p = {12, 0};
    weights.agents[0].money = 1000;
    raider.greed = .1;
    weights.tree.Tick(weights, raider, .05);
    Require(raider.state != L"약탈 표적 추적", "low greed rejects raid");
    raider.greed = .95;
    weights.tree.Tick(weights, raider, .05);
    Require(raider.state == L"약탈 표적 추적", "high greed chooses wealthy target");
    World poor;
    auto& seeker = poor.agents[7];
    seeker.p = poor.towns[0].p;
    seeker.hunger = 10;
    seeker.food = 0;
    seeker.money = 0;
    for (int i = 0; i < 500; ++i)
    {
        poor.Tick(.05);
    }
    Require(seeker.hunger > 65, "poor resident works for food and recovers");
    World sim;
    const double initialMoney = sim.TotalMoney();
    for (int i = 0; i < 36000; ++i)
    {
        sim.Tick(.05);
        for (const auto& a : sim.agents)
        {
            Require(std::isfinite(a.hp) && a.hp >= 0 && a.hp <= a.maximum, "bounded health");
            Require(a.money >= 0 && a.food >= 0 && a.cargo >= 0, "nonnegative inventory");
            Require(a.oxygen >= 0 && a.oxygen <= 100, "bounded oxygen");
        }
        for (const auto& t : sim.towns)
        {
            Require(t.money >= 0 && t.food >= 0 && t.cargo >= 0 && t.oxygen >= 0, "town stock");
        }
        Require(std::abs(sim.TotalMoney() - initialMoney) < .001, "global economy conservation");
    }
    Require(sim.counts.hunts > 10, "autonomous hunting");
    Require(sim.counts.trades > 10, "autonomous trading");
    Require(sim.counts.raids > 0, "autonomous raiding");
    Require(sim.counts.studies > 0, "autonomous study");
    Require(sim.agents[7].insight > 10, "offscreen seeker update");
    Require(sim.counts.migrations > 0, "autonomous migration on delivered news");
    Require(sim.counts.mailDelivered > 0 && sim.counts.courierDelivered > 0,
            "autonomous postal and NPC communication");
    for (int town = 0; town < TownCount; ++town)
    {
        int residents = 0;
        for (const auto& a : sim.agents)
        {
            if (a.job == Job::Player || a.job == Job::Beast)
            {
                continue;
            }
            Require(a.house >= 0 && sim.houses[a.house].occupant == a.id,
                    "house ownership survives simulation");
            if (a.home == town)
            {
                ++residents;
            }
        }
        Require(residents >= 25 && residents <= 36, "village population stays near 30");
    }
    std::cout
        << "PASS: transactions, PK, survival priority, guards, study, 1800s expanded simulation\n"
        << "hunts=" << sim.counts.hunts << " trades=" << sim.counts.trades
        << " raids=" << sim.counts.raids << " studies=" << sim.counts.studies
        << " migrations=" << sim.counts.migrations << " mail=" << sim.counts.mailDelivered
        << " courier=" << sim.counts.courierDelivered << "\n";
}
