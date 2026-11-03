#include "stdafx.h"
#include "OpenWorldModel.h"

namespace Colony
{
    namespace
    {
        void Learn(std::vector<std::uint64_t>& memory, std::uint64_t id)
        {
            if (std::find(memory.begin(), memory.end(), id) == memory.end())
            {
                memory.push_back(id);
                if (memory.size() > 32)
                {
                    memory.erase(memory.begin());
                }
            }
        }
    }

    void World::InitializeSettlements()
    {
        const wchar_t* names[] = {L"아르카 정착지",
                                  L"협곡 교역소",
                                  L"새벽 관측촌",
                                  L"청림 개척촌",
                                  L"해오름 항구",
                                  L"백야 공방촌",
                                  L"별샘 연구촌"};
        for (int i = 0; i < TownCount; ++i)
        {
            Town t;
            t.name = names[i];
            const double angle = (i - 1) * 3.141592653589793 / 3;
            t.p =
                i == 0 ? Vec{} : Vec{std::cos(angle) * TownSpacing, std::sin(angle) * TownSpacing};
            t.money = 5400;
            t.food = 480;
            t.cargo = 120;
            t.power = 1800;
            t.oxygen = 3600;
            t.bid = i == 0 ? 7 : 12 + i;
            t.ask = t.bid + 3;
            towns.push_back(t);
            ruins.push_back({t.p.x + 17, t.p.y - 16});
            for (int row = 0; row < 6; ++row)
            {
                for (int col = 0; col < 6; ++col)
                {
                    const double x = (col - 2.5) * 2.6;
                    House h;
                    h.id = static_cast<int>(houses.size());
                    h.town = i;
                    h.p = {t.p.x + x, t.p.y + (row - 2.5) * 2.6};
                    houses.push_back(h);
                }
            }
        }
        Agent player;
        player.name = L"나";
        player.job = Job::Player;
        player.p = {0, 1};
        player.money = 100;
        agents.push_back(player);
        const Job roles[] = {
            Job::Hunter,  Job::Hunter, Job::Hunter,   Job::Raider, Job::Merchant, Job::Merchant,
            Job::Seeker,  Job::Guard,  Job::Courier,  Job::Hunter, Job::Hunter,   Job::Merchant,
            Job::Seeker,  Job::Raider, Job::Guard,    Job::Hunter, Job::Merchant, Job::Seeker,
            Job::Courier, Job::Hunter, Job::Hunter,   Job::Raider, Job::Merchant, Job::Seeker,
            Job::Guard,   Job::Hunter, Job::Merchant, Job::Seeker, Job::Raider,   Job::Hunter};
        for (int t = 0; t < TownCount; ++t)
        {
            for (int j = 0; j < ResidentsPerTown; ++j)
            {
                Agent a;
                a.id = static_cast<int>(agents.size());
                a.home = t;
                a.house = t * 36 + j;
                houses[a.house].occupant = a.id;
                a.p = {houses[a.house].p.x, houses[a.house].p.y + 1.1};
                a.job = roles[j];
                a.name = std::wstring(JobName(a.job)) + L" " + std::to_wstring(a.id);
                a.destination = NearestNeighbor(t, j % 2);
                a.greed = a.job == Job::Raider ? .92 : .05 + (a.id % 5) * .09;
                a.caution = .2 + (a.id * 7 % 8) * .1;
                a.ambition = a.job == Job::Merchant ? .95 : .2 + (a.id % 7) * .1;
                a.curiosity = a.job == Job::Seeker ? .95 : .1 + (a.id * 3 % 8) * .1;
                a.migrationCooldown = 65 + a.id % 30;
                a.homeTimer = 45 + a.id % 60;
                a.money = a.job == Job::Merchant ? 240 : 60;
                a.cargo = a.job == Job::Merchant ? 4 : 0;
                if (a.job == Job::Guard)
                {
                    a.hp = a.maximum = 150;
                }
                agents.push_back(a);
            }
        }
        for (int i = 0; i < TownCount * BeastsPerTown; ++i)
        {
            Agent a;
            a.id = static_cast<int>(agents.size());
            a.name = L"돌껍질 야수";
            a.job = Job::Beast;
            a.home = i / BeastsPerTown;
            const double radius = 18 + i % 7;
            a.p = {towns[a.home].p.x + std::cos(i * 2.4) * radius,
                   towns[a.home].p.y + std::sin(i * 2.4) * radius};
            a.hp = a.maximum = 48;
            a.money = 0;
            a.food = 0;
            agents.push_back(a);
        }
        // Generate the complete fixed field once. Rendering only culls this list.
        for (int y = -static_cast<int>(WorldExtent); y <= WorldExtent; y += 3)
        {
            for (int x = -static_cast<int>(WorldExtent); x <= WorldExtent; x += 3)
            {
                const Vec p = {static_cast<double>(x), static_cast<double>(y)};
                const unsigned hash =
                    static_cast<unsigned>(x) * 73856093u ^ static_cast<unsigned>(y) * 19349663u;
                if (TownAt(p) < 0 && hash % 5 == 0)
                {
                    trees.push_back(p);
                }
            }
        }
        PublishNews();
    }

    int World::NearestNeighbor(int town, int variant) const
    {
        std::vector<std::pair<double, int>> neighbors;
        for (int i = 0; i < static_cast<int>(towns.size()); ++i)
        {
            if (i != town)
            {
                neighbors.push_back({Distance(towns[town].p, towns[i].p), i});
            }
        }
        std::sort(neighbors.begin(),
                  neighbors.end(),
                  [](const std::pair<double, int>& a, const std::pair<double, int>& b)
                  {
                      return std::abs(a.first - b.first) > .01 ? a.first < b.first
                                                               : a.second < b.second;
                  });
        return neighbors[variant % neighbors.size()].second;
    }

    Vec World::HomePosition(const Agent& a) const
    {
        if (a.house >= 0 && a.house < static_cast<int>(houses.size()))
        {
            return {houses[a.house].p.x, houses[a.house].p.y + 1.1};
        }
        return towns[a.home].p;
    }

    void World::PublishNews()
    {
        for (int i = 0; i < static_cast<int>(towns.size()); ++i)
        {
            auto& t = towns[i];
            News n;
            n.id = nextNewsId++;
            n.origin = i;
            n.created = time;
            n.safety = std::max(0.0, 1 - t.danger * .12);
            n.prosperity = t.bid / 18.0 * .6 + std::min(1.0, t.food / 480.0) * .4;
            n.discovery = .25 + i * .1;
            n.message = t.name + (n.safety < .65 ? L": 치안 주의 / " : L": 정착 소식 / ") +
                        L"주택·시장·관측소 운영 안내";
            news.push_back(n);
            Learn(t.receivedNews, n.id);
            Record("news_published", n.message, -1, -1, t.p, 0, n.id);
            for (int route = 0; route < 2; ++route)
            {
                Mail m;
                m.id = nextMailId++;
                m.news = n.id;
                m.from = i;
                m.to = NearestNeighbor(i, route);
                m.sent = time;
                m.eta = time + Distance(t.p, towns[m.to].p) / WalkSpeed;
                m.channel = L"우편";
                mail.push_back(m);
                Record("mail_sent",
                       t.name + L" → " + towns[m.to].name + L" 우편 발송",
                       -1,
                       -1,
                       t.p,
                       0,
                       n.id);
            }
            const int next = NearestNeighbor(i, 1);
            const bool pending = std::any_of(mail.begin(),
                                             mail.end(),
                                             [i](const Mail& m)
                                             {
                                                 return m.channel == L"NPC" && m.from == i &&
                                                        !m.delivered && !m.expired;
                                             });
            if (!pending)
            {
                Mail m;
                m.id = nextMailId++;
                m.news = n.id;
                m.from = i;
                m.to = next;
                m.sent = time;
                m.channel = L"NPC";
                mail.push_back(m);
            }
        }
        while (news.size() > 256)
        {
            const auto id = news.front().id;
            // Only retire a bulletin once no outstanding letter references it.
            if (std::any_of(mail.begin(),
                            mail.end(),
                            [id](const Mail& m)
                            {
                                return !m.delivered && !m.expired && m.news == id;
                            }))
            {
                break;
            }
            news.erase(news.begin());
            for (auto& a : agents)
            {
                a.knownNews.erase(std::remove(a.knownNews.begin(), a.knownNews.end(), id),
                                  a.knownNews.end());
            }
            for (auto& t : towns)
            {
                t.receivedNews.erase(std::remove(t.receivedNews.begin(), t.receivedNews.end(), id),
                                     t.receivedNews.end());
            }
        }
        while (mail.size() > 256)
        {
            const auto it = std::find_if(mail.begin(),
                                         mail.end(),
                                         [](const Mail& m)
                                         {
                                             return m.delivered || m.expired;
                                         });
            if (it == mail.end())
            {
                break;
            }
            mail.erase(it);
        }
    }

    void World::Deliver(Mail& m)
    {
        if (m.delivered || m.expired)
        {
            return;
        }
        m.delivered = true;
        Learn(towns[m.to].receivedNews, m.news);
        if (m.channel == L"NPC")
        {
            ++counts.courierDelivered;
        }
        else
        {
            ++counts.mailDelivered;
        }
        Record(m.channel == L"NPC" ? "courier_delivered" : "mail_delivered",
               towns[m.from].name + L" → " + towns[m.to].name + L" " + m.channel + L" 소식 도착",
               m.carrier,
               -1,
               towns[m.to].p,
               0,
               m.news);
    }

    bool World::CourierWork(Agent& a, double dt)
    {
        Mail* task = nullptr;
        for (auto& m : mail)
        {
            if (!m.delivered && !m.expired && m.channel == L"NPC" && m.carrier == a.id)
            {
                task = &m;
                break;
            }
        }
        if (!task)
        {
            const int town = TownAt(a.p);
            for (auto& m : mail)
            {
                if (!m.delivered && !m.expired && m.channel == L"NPC" && m.carrier < 0 &&
                    m.from == town)
                {
                    if (Distance(a.p, towns[town].p) > 1)
                    {
                        a.state = L"우체국 집하";
                        Move(a, towns[town].p, dt, 3.4);
                        return true;
                    }
                    m.carrier = a.id;
                    m.eta = time + Distance(a.p, towns[m.to].p) / 3.4;
                    task = &m;
                    Learn(a.knownNews, m.news);
                    Record(
                        "courier_departed", a.name + L" 소식 운송 출발", a.id, -1, a.p, 0, m.news);
                    break;
                }
            }
        }
        if (task)
        {
            a.state = L"소식 운송 / " + towns[task->to].name;
            if (Move(a, towns[task->to].p, dt, 3.4))
            {
                Deliver(*task);
            }
        }
        else
        {
            a.state = L"우편 대기 / 귀가";
            Move(a, HomePosition(a), dt);
        }
        return true;
    }

    bool World::ConsiderMigration(Agent& a)
    {
        if (a.job == Job::Player || a.job == Job::Beast || !a.Alive() || a.migrationTarget >= 0 ||
            a.migrationCooldown > 0 || a.hp < a.maximum * .8 || a.oxygen < 80 || a.hunger < 55 ||
            a.attacker >= 0)
        {
            return false;
        }
        if (a.job == Job::Courier && std::any_of(mail.begin(),
                                                 mail.end(),
                                                 [&a](const Mail& m)
                                                 {
                                                     return !m.delivered && !m.expired &&
                                                            m.carrier == a.id;
                                                 }))
        {
            return false;
        }
        const int residents =
            static_cast<int>(std::count_if(agents.begin(),
                                           agents.end(),
                                           [&a](const Agent& b)
                                           {
                                               return b.home == a.home && b.migrationTarget < 0 &&
                                                      b.job != Job::Player && b.job != Job::Beast;
                                           }));
        if (residents <= 25)
        {
            return false;
        }
        const News* latest[TownCount] = {};
        for (auto id : a.knownNews)
        {
            const auto it = std::find_if(news.begin(),
                                         news.end(),
                                         [id](const News& n)
                                         {
                                             return n.id == id;
                                         });
            if (it != news.end() && time - it->created < 180 &&
                (!latest[it->origin] || latest[it->origin]->id < it->id))
            {
                latest[it->origin] = &*it;
            }
        }
        if (!latest[a.home])
        {
            return false;
        }
        auto score = [&a](const News& n)
        {
            return a.caution * n.safety * 2 + a.ambition * n.prosperity + a.curiosity * n.discovery;
        };
        double fear = 0;
        for (auto id : a.knownRumors)
        {
            auto r = std::find_if(rumors.begin(),
                                  rumors.end(),
                                  [id](const Rumor& r)
                                  {
                                      return r.id == id;
                                  });
            if (r != rumors.end() && r->town == a.home && time - r->time < 180)
            {
                fear += .1;
            }
        }
        double best = score(*latest[a.home]) - a.caution * std::min(.6, fear) + .18;
        const News* choice = nullptr;
        int vacant = -1;
        for (int i = 0; i < TownCount; ++i)
        {
            if (i == a.home || !latest[i] || score(*latest[i]) <= best)
            {
                continue;
            }
            const auto h =
                std::find_if(houses.begin(),
                             houses.end(),
                             [i](const House& h)
                             {
                                 return h.town == i && h.occupant < 0 && h.reservedFor < 0;
                             });
            if (h == houses.end())
            {
                continue;
            }
            best = score(*latest[i]);
            choice = latest[i];
            vacant = h->id;
        }
        a.migrationCooldown = 30;
        if (!choice)
        {
            return false;
        }
        a.migrationTarget = choice->origin;
        a.reservedHouse = vacant;
        a.migrationNews = choice->id;
        a.migrationReason = a.caution > .7 && (fear > 0 || choice->safety > latest[a.home]->safety)
                                ? L"치안 소식"
                            : a.curiosity > a.ambition ? L"관측·탐사 소식"
                                                       : L"교역·정착 소식";
        houses[vacant].reservedFor = a.id;
        Record("migration_started",
               a.name + L": " + a.migrationReason + L"에 따라 " + towns[a.home].name + L" → " +
                   towns[a.migrationTarget].name + L" 이주 출발",
               a.id,
               -1,
               a.p,
               0,
               choice->id);
        return true;
    }

    void World::CancelMigration(Agent& a)
    {
        if (a.migrationTarget >= 0)
        {
            Record("migration_cancelled", a.name + L" 이주 취소 / 구조 필요", a.id, -1, a.p);
        }
        if (a.reservedHouse >= 0)
        {
            houses[a.reservedHouse].reservedFor = -1;
        }
        a.migrationTarget = a.reservedHouse = -1;
        a.migrationCooldown = 120;
    }

    bool World::MigrationStep(Agent& a, double dt)
    {
        if (a.migrationTarget < 0)
        {
            return false;
        }
        const Vec door = {houses[a.reservedHouse].p.x, houses[a.reservedHouse].p.y + 1.1};
        a.state = L"이주 중 / " + towns[a.migrationTarget].name;
        if (Move(a, door, dt, 3.5))
        {
            const int old = a.home;
            houses[a.house].occupant = -1;
            a.home = a.migrationTarget;
            a.house = a.reservedHouse;
            houses[a.house].occupant = a.id;
            houses[a.house].reservedFor = -1;
            a.migrationTarget = a.reservedHouse = -1;
            a.migrationCooldown = 180;
            a.destination = NearestNeighbor(a.home, a.id % 2);
            a.homeTimer = 15;
            ++counts.migrations;
            Record("migration_arrived",
                   a.name + L": " + towns[old].name + L" → " + towns[a.home].name +
                       L" 입주 완료 / 주택 " + std::to_wstring(a.house),
                   a.id,
                   -1,
                   a.p,
                   0,
                   a.migrationNews);
        }
        return true;
    }

    void World::UpdateSociety(double dt)
    {
        newsTimer += dt;
        for (auto& t : towns)
        {
            t.danger = std::max(0.0, t.danger - dt * .015);
        }
        for (auto& m : mail)
        {
            if (!m.delivered && !m.expired && time - m.sent > 180)
            {
                m.expired = true;
                m.carrier = -1;
                Record(
                    "mail_expired", L"장기 미배달 소식 만료", -1, -1, towns[m.from].p, 0, m.news);
            }
            if (!m.delivered && !m.expired && m.channel == L"우편" && time >= m.eta)
            {
                Deliver(m);
            }
            if (!m.delivered && !m.expired && m.carrier >= 0 && !agents[m.carrier].Alive())
            {
                m.carrier = -1; // Return the undelivered letter to the source post office.
                m.eta = 0;
            }
        }
        for (auto& a : agents)
        {
            if (a.job == Job::Beast || a.job == Job::Player || !a.Alive())
            {
                continue;
            }
            a.migrationCooldown = std::max(0.0, a.migrationCooldown - dt);
            a.homeTimer = std::max(0.0, a.homeTimer - dt);
            const int town = TownAt(a.p);
            if (town < 0)
            {
                continue;
            }
            for (auto id : towns[town].receivedNews)
            {
                Learn(a.knownNews, id);
            }
            // A traveler carries reports across villages; only physical presence publishes them.
            for (auto id : a.knownNews)
            {
                Learn(towns[town].receivedNews, id);
            }
        }
        if (newsTimer >= 30)
        {
            newsTimer = 0;
            PublishNews();
        }
    }
}
