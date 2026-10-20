#include "stdafx.h"
#include "OpenWorldModel.h"

namespace Colony
{
    Status Node::Tick(World& w, Agent& a, double dt) const
    {
        if (type == NodeType::Leaf)
        {
            return action(w, a, dt);
        }
        for (const auto& child : children)
        {
            const auto result = child.Tick(w, a, dt);
            if (type == NodeType::Selector && result != Status::Failure)
            {
                return result;
            }
            if (type == NodeType::Sequence && result != Status::Success)
            {
                return result;
            }
        }
        return type == NodeType::Sequence ? Status::Success : Status::Failure;
    }

    const wchar_t* JobName(Job job)
    {
        static const wchar_t* names[] = {
            L"개척자", L"사냥꾼", L"약탈자", L"상인", L"탐구자", L"경비병", L"야수", L"전령"};
        return names[static_cast<int>(job)];
    }

    namespace
    {
        Node Leaf(std::function<Status(World&, Agent&, double)> fn)
        {
            Node n;
            n.action = fn;
            return n;
        }

        Node Branch(NodeType type, std::initializer_list<Node> children)
        {
            Node n;
            n.type = type;
            n.children = children;
            return n;
        }

        Node Role(Job job, Node action)
        {
            return Branch(NodeType::Sequence,
                          {Leaf(
                               [job](World&, Agent& a, double)
                               {
                                   return a.job == job ? Status::Success : Status::Failure;
                               }),
                           action});
        }

        Status Travel(World& w, Agent& a, Vec target, double dt, const wchar_t* label)
        {
            a.state = label;
            return w.Move(a, target, dt) ? Status::Success : Status::Running;
        }

        Status Hunt(World& w, Agent& a, double dt)
        {
            int target = w.FindTarget(a, true, 200);
            if (target < 0)
            {
                return Status::Failure;
            }
            a.state = L"야수 추적 / 사냥";
            auto& b = w.agents[target];
            if (Distance(a.p, b.p) > 1.8)
            {
                w.Move(a, b.p, dt);
            }
            else
            {
                w.Strike(a, b);
            }
            return Status::Running;
        }
    }

    World::World()
    {
        InitializeSettlements();
        tree = Branch(
            NodeType::Selector,
            {// Reactive priority: survival interrupts any economic activity.
             Leaf(
                 [](World& w, Agent& a, double dt)
                 {
                     if (a.hunger < 65 && w.Eat(a))
                     {
                         a.state = L"식사";
                         return Status::Success;
                     }
                     if (a.hp >= a.maximum * .38 && a.oxygen > 28 && a.hunger > 22 && a.rest <= 0)
                     {
                         return Status::Failure;
                     }
                     a.rest = 1;
                     if (Distance(a.p, w.HomePosition(a)) > 1)
                     {
                         return Travel(w, a, w.HomePosition(a), dt, L"긴급 귀환");
                     }
                     if (a.food == 0 && a.money < 4)
                     {
                         a.work += dt;
                         auto& town = w.towns[a.home];
                         a.state = L"배급소 근로";
                         if (a.work >= 6 && town.money >= 4)
                         {
                             a.work = 0;
                             town.money -= 4;
                             a.money += 4;
                         }
                     }
                     w.BuyFood(a);
                     w.Eat(a);
                     a.state = L"거점 회복";
                     if (a.hp >= a.maximum * .9 && a.oxygen > 85 && a.hunger > 65)
                     {
                         a.rest = 0;
                     }
                     return Status::Running;
                 }),
             Leaf(
                 [](World& w, Agent& a, double dt)
                 {
                     if (a.attacker < 0)
                     {
                         return Status::Failure;
                     }
                     auto& enemy = w.agents[a.attacker];
                     if (!enemy.Alive() || Distance(a.p, enemy.p) > 9)
                     {
                         a.attacker = -1;
                         return Status::Failure;
                     }
                     if (a.job == Job::Merchant || a.job == Job::Seeker || a.job == Job::Courier)
                     {
                         return Travel(w, a, w.towns[a.home].p, dt, L"피습 / 도주");
                     }
                     a.state = L"정당방위";
                     if (Distance(a.p, enemy.p) > 1.8)
                     {
                         w.Move(a, enemy.p, dt);
                     }
                     else
                     {
                         w.Strike(a, enemy);
                     }
                     return Status::Running;
                 }),
             Leaf(
                 [](World& w, Agent& a, double dt)
                 {
                     if (a.migrationTarget < 0)
                     {
                         w.ConsiderMigration(a);
                     }
                     return w.MigrationStep(a, dt) ? Status::Running : Status::Failure;
                 }),
             Role(Job::Courier,
                  Leaf(
                      [](World& w, Agent& a, double dt)
                      {
                          w.CourierWork(a, dt);
                          return Status::Running;
                      })),
             Leaf(
                 [](World& w, Agent& a, double dt)
                 {
                     if (a.homeTimer > 0)
                     {
                         return Status::Failure;
                     }
                     a.state = L"내 집으로 귀가";
                     if (w.Move(a, w.HomePosition(a), dt))
                     {
                         a.homeTimer = 55 + a.id % 40;
                         w.BuyFood(a);
                     }
                     return Status::Running;
                 }),
             Role(Job::Guard,
                  Leaf(
                      [](World& w, Agent& a, double dt)
                      {
                          for (auto& b : w.agents)
                          {
                              if (b.Alive() && b.crime > 0 &&
                                  Distance(b.p, w.towns[a.home].p) < TownRadius + 3)
                              {
                                  a.state = L"범죄자 진압";
                                  if (Distance(a.p, b.p) > 1.8)
                                  {
                                      w.Move(a, b.p, dt, 3.8);
                                  }
                                  else
                                  {
                                      w.Strike(a, b);
                                  }
                                  return Status::Running;
                              }
                          }
                          return Travel(w,
                                        a,
                                        {w.towns[a.home].p.x + std::cos(w.time * .15) * 9,
                                         w.towns[a.home].p.y + std::sin(w.time * .15) * 9},
                                        dt,
                                        L"마을 순찰");
                      })),
             // Greed is a utility threshold, shared by every civilian profession.
             Leaf(
                 [](World& w, Agent& a, double dt)
                 {
                     if (a.greed < .6 || a.job == Job::Guard)
                     {
                         return Status::Failure;
                     }
                     int target = w.FindTarget(a, false, 18);
                     if (target < 0)
                     {
                         return Status::Failure;
                     }
                     auto& b = w.agents[target];
                     const double score = a.greed * (b.money + b.cargo * 8) / (b.hp + 20);
                     if (score < .45 || w.TownAt(b.p) >= 0)
                     {
                         return Status::Failure;
                     }
                     a.state = L"약탈 표적 추적";
                     if (Distance(a.p, b.p) > 1.8)
                     {
                         w.Move(a, b.p, dt, 3.5);
                     }
                     else
                     {
                         w.Strike(a, b);
                     }
                     return Status::Running;
                 }),
             Role(
                 Job::Merchant,
                 Leaf(
                     [](World& w, Agent& a, double dt)
                     {
                         // Buy at the source, sell at the high-price outpost, then return.
                         const int t = w.TownAt(a.p);
                         if (t != a.destination)
                         {
                             return Travel(w, a, w.towns[a.destination].p, dt, L"교역로 운송");
                         }
                         w.Trade(a);
                         w.BuyFood(a);
                         if (t == 0 && a.cargo < 6)
                         {
                             auto& town = w.towns[t];
                             while (a.cargo < 6 && town.cargo > 0 && a.money >= town.ask)
                             {
                                 a.money -= town.ask;
                                 town.money += town.ask;
                                 --town.cargo;
                                 ++a.cargo;
                                 ++w.counts.trades;
                                 w.Record(
                                     "trade", a.name + L" 시장 자원 매입", a.id, -1, a.p, town.ask);
                             }
                         }
                         a.destination = t == 0 ? std::max(1, a.home) : 0;
                         a.state = L"시장 매입 / 정산";
                         return Status::Success;
                     })),
             Role(Job::Seeker,
                  Leaf(
                      [](World& w, Agent& a, double dt)
                      {
                          const Vec site = w.ruins[a.home];
                          if (Distance(a.p, site) > 2)
                          {
                              return Travel(w, a, site, dt, L"유적 탐사");
                          }
                          a.state = L"관측 / 깨달음";
                          w.Study(a, dt);
                          return Status::Running;
                      })),
             Leaf(
                 [](World& w, Agent& a, double dt)
                 {
                     if (a.cargo < 3)
                     {
                         return Status::Failure;
                     }
                     if (w.TownAt(a.p) < 0)
                     {
                         return Travel(w, a, w.towns[a.home].p, dt, L"전리품 운반");
                     }
                     a.state = L"전리품 판매 / 훈련";
                     w.Trade(a);
                     w.BuyFood(a);
                     w.Train(a);
                     return Status::Success;
                 }),
             Leaf(Hunt),
             Leaf(
                 [](World& w, Agent& a, double dt)
                 {
                     return Travel(w, a, w.towns[a.home].p, dt, L"거점 대기");
                 })});
        Log(L"개척지 가동. 사냥·교역·탐사와 약탈이 실시간으로 진행됩니다.");
    }

    void World::Log(const std::wstring& text)
    {
        Record("info", text);
    }

    std::uint64_t World::Record(const std::string& type,
                                const std::wstring& text,
                                int actor,
                                int target,
                                Vec position,
                                double amount,
                                std::uint64_t source)
    {
        WorldEvent event;
        event.id = nextEventId++;
        event.time = time;
        event.type = type;
        event.actor = actor;
        event.target = target;
        event.position = position;
        event.town = TownAt(position);
        event.amount = amount;
        event.source = source;
        event.message = text;
        history.push_back(event);
        if (history.size() > 512)
        {
            history.erase(history.begin());
        }
        events.insert(events.begin(),
                      L"[" + std::to_wstring(static_cast<int>(time)) + L"s] " + text);
        if (events.size() > 7)
        {
            events.pop_back();
        }
        return event.id;
    }

    void World::Witness(const WorldEvent& incident)
    {
        Rumor rumor;
        rumor.id = incident.id;
        rumor.sourceEvent = incident.id;
        rumor.time = time;
        rumor.actor = incident.actor;
        rumor.town = incident.town >= 0
                         ? incident.town
                         : (incident.target >= 0 ? agents[incident.target].home : -1);
        rumor.target = incident.target;
        rumor.message = incident.message;
        for (auto& a : agents)
        {
            if (a.Alive() && a.job != Job::Beast && a.id != incident.actor &&
                Distance(a.p, incident.position) <= 12)
            {
                rumor.holders.push_back(a.id);
                a.knownRumors.push_back(rumor.id);
            }
        }
        rumor.witnesses = static_cast<int>(rumor.holders.size());
        if (rumor.witnesses == 0)
        {
            return;
        }
        rumors.push_back(rumor);
        Record("rumor_created",
               L"목격 정보 생성: " + rumor.message,
               -1,
               -1,
               incident.position,
               rumor.witnesses,
               rumor.id);
        if (rumors.size() > 128)
        {
            const auto expired = rumors.front().id;
            rumors.erase(rumors.begin());
            for (auto& a : agents)
            {
                a.knownRumors.erase(
                    std::remove(a.knownRumors.begin(), a.knownRumors.end(), expired),
                    a.knownRumors.end());
            }
        }
    }

    void World::SpreadRumors()
    {
        for (auto& rumor : rumors)
        {
            // One new listener per rumor per interval, only through a nearby living holder.
            int speaker = -1, listener = -1;
            for (int id : rumor.holders)
            {
                const auto& a = agents[id];
                const int town = TownAt(a.p);
                if (!a.Alive() || town < 0)
                {
                    continue;
                }
                for (const auto& b : agents)
                {
                    if (b.Alive() && b.job != Job::Beast && b.id != rumor.actor &&
                        TownAt(b.p) == town && Distance(a.p, b.p) < 4 &&
                        std::find(rumor.holders.begin(), rumor.holders.end(), b.id) ==
                            rumor.holders.end())
                    {
                        speaker = id;
                        listener = b.id;
                        break;
                    }
                }
                if (listener >= 0)
                {
                    break;
                }
            }
            if (listener >= 0)
            {
                rumor.holders.push_back(listener);
                agents[listener].knownRumors.push_back(rumor.id);
                ++counts.rumorSpreads;
                Record("rumor_spread",
                       agents[speaker].name + L" → " + agents[listener].name + L" 소문 전달",
                       speaker,
                       listener,
                       agents[listener].p,
                       0,
                       rumor.id);
            }
        }
    }

    int World::TownAt(Vec p) const
    {
        for (int i = 0; i < static_cast<int>(towns.size()); ++i)
        {
            if (Distance(p, towns[i].p) < TownRadius)
            {
                return i;
            }
        }
        return -1;
    }

    bool World::Move(Agent& a, Vec target, double dt, double speed)
    {
        if (Distance(a.p, target) < .25)
        {
            return true;
        }
        if (Distance(a.routeGoal, target) > 3)
        {
            a.route.clear();
            a.routeGoal = target;
        }
        while (!a.route.empty() && Distance(a.p, a.route.front()) < .15)
        {
            a.route.erase(a.route.begin());
        }
        Vec goal = a.route.empty() ? target : a.route.front();
        auto nextPoint = [&](Vec to)
        {
            const double d = Distance(a.p, to), step = std::min(d, speed * dt);
            return d < .0001
                       ? a.p
                       : Vec{a.p.x + (to.x - a.p.x) / d * step, a.p.y + (to.y - a.p.y) / d * step};
        };
        Vec next = nextPoint(goal);
        if (!CanStand(next) && a.job != Job::Player && a.route.empty())
        {
            const int town = TownAt(a.p);
            if (town >= 0)
            {
                a.route = HouseRoute(a.p, target, town);
                a.routeGoal = target;
                if (!a.route.empty())
                {
                    next = nextPoint(a.route.front());
                }
            }
        }
        if (!CanStand(next))
        {
            if (CanStand({next.x, a.p.y}))
            {
                next.y = a.p.y;
            }
            else if (CanStand({a.p.x, next.y}))
            {
                next.x = a.p.x;
            }
            else
            {
                return false;
            }
        }
        const double d = Distance(a.p, next);
        if (d > .0001)
        {
            a.facing = {(next.x - a.p.x) / d, (next.y - a.p.y) / d};
        }
        a.p = next;
        return Distance(a.p, target) < .25;
    }

    int World::FindTarget(const Agent& a, bool beast, double range) const
    {
        int result = -1;
        double best = range;
        for (const auto& b : agents)
        {
            if (b.id == a.id || !b.Alive() || (b.job == Job::Beast) != beast)
            {
                continue;
            }
            if (!beast && (b.job == Job::Guard || b.job == Job::Raider || TownAt(b.p) >= 0))
            {
                continue;
            }
            const double d = Distance(a.p, b.p);
            if (d < best)
            {
                best = d;
                result = b.id;
            }
        }
        return result;
    }

    bool World::Eat(Agent& a)
    {
        if (!a.Alive() || a.food <= 0 || a.hunger > 80)
        {
            return false;
        }
        --a.food;
        a.hunger = std::min(100.0, a.hunger + 35);
        return true;
    }

    bool World::BuyFood(Agent& a)
    {
        const int t = TownAt(a.p);
        if (t < 0 || a.food >= 3 || a.money < 4 || towns[t].food <= 0)
        {
            return false;
        }
        a.money -= 4;
        towns[t].money += 4;
        --towns[t].food;
        ++a.food;
        ++counts.trades;
        Record("trade", a.name + L" 식량 구매", a.id, -1, a.p, 4);
        return true;
    }

    bool World::Trade(Agent& a)
    {
        const int t = TownAt(a.p);
        if (!a.Alive() || t < 0 || a.cargo <= 0)
        {
            return false;
        }
        // Merchants keep their outbound stock at the low-price market.
        if (a.job == Job::Merchant && t == 0)
        {
            return false;
        }
        auto& town = towns[t];
        const int quantity = std::min(a.cargo, static_cast<int>(town.money / town.bid));
        if (quantity <= 0)
        {
            return false;
        }
        a.cargo -= quantity;
        town.cargo += quantity;
        town.money -= quantity * town.bid;
        a.money += quantity * town.bid;
        ++counts.trades;
        Record("trade",
               a.name + L" → " + town.name + L" 자원 " + std::to_wstring(quantity) + L"개 판매",
               a.id,
               -1,
               a.p,
               quantity * town.bid);
        return true;
    }

    bool World::Train(Agent& a)
    {
        int t = TownAt(a.p);
        if (!a.Alive() || t < 0 || a.money < 30 || a.maximum >= 180)
        {
            return false;
        }
        a.money -= 30;
        towns[t].money += 30;
        a.maximum += 5;
        a.hp = std::min(a.maximum, a.hp + 5);
        Record("training", a.name + L" 체력 훈련", a.id, -1, a.p, 30);
        return true;
    }

    bool World::Study(Agent& a, double dt)
    {
        if (!a.Alive())
        {
            return false;
        }
        bool nearby = false;
        for (Vec p : ruins)
        {
            nearby = nearby || Distance(a.p, p) < 2.5;
        }
        if (!nearby)
        {
            a.study = 0;
            return false;
        }
        a.study += dt;
        a.insight += dt * .9;
        if (a.study >= 10)
        {
            a.study -= 10;
            ++a.discoveries;
            ++counts.studies;
            a.maximum = std::min(180.0, a.maximum + 2);
            Record("discovery", a.name + L"의 깨달음: 생존 효율과 최대 체력 향상", a.id, -1, a.p);
        }
        return true;
    }

    void World::Hurt(Agent& b, double damage, Agent* killer)
    {
        if (!b.Alive())
        {
            return;
        }
        b.hp = std::max(0.0, b.hp - damage);
        if (b.hp > 0)
        {
            return;
        }
        ++counts.deaths;
        CancelMigration(b);
        b.route.clear();
        b.respawn = b.job == Job::Beast ? 25 : 12;
        b.state = L"구조 대기";
        b.attacker = -1;
        if (killer)
        {
            ++killer->kills;
            if (b.job == Job::Beast)
            {
                killer->cargo += 2;
                ++killer->food;
                ++counts.hunts;
                Record("hunt", killer->name + L" 야수 사냥", killer->id, b.id, b.p, 2);
            }
            else
            {
                const double loot = std::floor(b.money * .5);
                b.money -= loot;
                killer->money += loot;
                killer->cargo += b.cargo;
                b.cargo = 0;
                ++counts.raids;
                towns[b.home].danger = std::min(10.0, towns[b.home].danger + 1);
                const bool murder = killer->job != Job::Beast && killer->crime > 0;
                if (murder)
                {
                    ++counts.murders;
                }
                Record(murder ? "murder" : "kill",
                       killer->name + L" → " + b.name + (murder ? L" 살인 / " : L" 전투 사망 / ") +
                           std::to_wstring(static_cast<int>(loot)) + L" C 이전",
                       killer->id,
                       b.id,
                       b.p,
                       loot);
                const WorldEvent incident = history.back();
                Witness(incident);
            }
        }
        else
        {
            Record("survival_death", b.name + L" 생존 수치 고갈", -1, b.id, b.p);
        }
        if (b.id == 0)
        {
            Log(L"쓰러졌습니다. 12초 후 거점 구조. 세계의 시간은 계속 흐릅니다.");
        }
    }

    bool World::Strike(Agent& a, Agent& b)
    {
        if (!a.Alive() || !b.Alive() || a.id == b.id || a.cooldown > 0 || Distance(a.p, b.p) > 2.1)
        {
            return false;
        }
        a.cooldown = .85;
        if (b.job != Job::Beast && b.crime <= 0 && a.attacker != b.id)
        {
            a.crime = 35;
        }
        b.attacker = a.id;
        const double damage = a.job == Job::Beast ? 7
                              : a.job == Job::Guard
                                  ? 22
                                  : 14 + (a.maximum - 100) * .12 + std::min(8.0, a.insight * .04);
        Hurt(b, damage, &a);
        return true;
    }

    void World::Tick(double dt)
    {
        if (!(dt > 0) || dt > .25)
        {
            return;
        }
        time += dt;
        UpdateSociety(dt);
        rumorTimer += dt;
        for (auto& town : towns)
        {
            const bool daylight = std::fmod(time, 120.0) < 75;
            town.power = std::min(1800.0, std::max(0.0, town.power + (daylight ? 24 : -9) * dt));
            if (town.power > 1)
            {
                town.oxygen = std::min(3600.0, town.oxygen + 72 * dt);
                town.production += dt;
                if (town.production >= 8)
                {
                    town.production -= 8;
                    town.food = std::min(540, town.food + 2);
                    if (town.cargo > 0 && town.food < 525)
                    {
                        --town.cargo;
                        town.food = std::min(540, town.food + 3);
                    }
                }
            }
        }
        for (auto& a : agents)
        {
            a.cooldown = std::max(0.0, a.cooldown - dt);
            a.crime = std::max(0.0, a.crime - dt);
            if (a.respawn > 0)
            {
                a.respawn = std::max(0.0, a.respawn - dt);
                if (a.respawn == 0)
                {
                    a.p = HomePosition(a);
                    if (a.job == Job::Beast)
                    {
                        a.p.x += std::cos(a.id * 2.4) * 22;
                        a.p.y += std::sin(a.id * 2.4) * 22;
                    }
                    a.hp = a.maximum;
                    a.oxygen = a.hunger = 75;
                    a.crime = 0;
                    a.rest = 0;
                    Record("respawn", a.name + L" 구조 / 재생", a.id, -1, a.p);
                    a.state = L"구조 복귀";
                }
                continue;
            }
            if (a.job == Job::Beast)
            {
                if (a.attacker >= 0 && agents[a.attacker].Alive() &&
                    Distance(a.p, agents[a.attacker].p) < 8)
                {
                    auto& b = agents[a.attacker];
                    a.state = L"야수 반격";
                    if (Distance(a.p, b.p) > 1.7)
                    {
                        Move(a, b.p, dt, 2.5);
                    }
                    else
                    {
                        Strike(a, b);
                    }
                }
                else
                {
                    a.attacker = -1;
                    a.state = L"서식지 배회";
                    Move(a,
                         {towns[a.home].p.x + std::cos(a.id * 2.4) * 22,
                          towns[a.home].p.y + std::sin(a.id * 2.4) * 22},
                         dt,
                         1);
                }
                continue;
            }
            a.hunger = std::max(0.0, a.hunger - dt * .22);
            const int t = TownAt(a.p);
            if (t >= 0 && towns[t].oxygen > 0)
            {
                auto& town = towns[t];
                const double supplied =
                    std::min(town.oxygen, (1 + std::min(100 - a.oxygen, 8.0)) * dt);
                town.oxygen -= supplied;
                a.oxygen = std::min(100.0, a.oxygen + supplied - dt);
                if (a.hunger > 30 && a.attacker < 0 && a.crime <= 0)
                {
                    a.hp = std::min(a.maximum, a.hp + 5 * dt);
                }
            }
            else
            {
                a.oxygen -= dt * (.65 / (1 + std::min(a.insight, 100.0) * .005));
            }
            a.oxygen = std::max(0.0, a.oxygen);
            if (a.oxygen <= 0 || a.hunger <= 0)
            {
                Hurt(a, 6 * dt);
            }
            if (a.Alive() && a.job != Job::Player)
            {
                tree.Tick(*this, a, dt);
            }
            if (a.attacker >= 0 &&
                (!agents[a.attacker].Alive() || Distance(a.p, agents[a.attacker].p) > 9))
            {
                a.attacker = -1;
            }
        }
        if (rumorTimer >= 3)
        {
            rumorTimer = 0;
            SpreadRumors();
        }
    }

    double World::TotalMoney() const
    {
        double total = 0;
        for (const auto& a : agents)
        {
            total += a.money;
        }
        for (const auto& t : towns)
        {
            total += t.money;
        }
        return total;
    }
}
