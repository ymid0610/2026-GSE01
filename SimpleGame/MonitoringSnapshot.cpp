#include "stdafx.h"
#include "MonitoringSnapshot.h"
#include <sstream>
#include <iomanip>
#include <locale>
#include <codecvt>
#include <chrono>

namespace Monitoring
{
    namespace
    {
        std::string Quote(const std::string& text)
        {
            std::ostringstream out;
            out << '"';
            for (unsigned char c : text)
            {
                switch (c)
                {
                    case '"':
                        out << "\\\"";
                        break;
                    case '\\':
                        out << "\\\\";
                        break;
                    case '\n':
                        out << "\\n";
                        break;
                    case '\r':
                        out << "\\r";
                        break;
                    case '\t':
                        out << "\\t";
                        break;
                    default:
                        if (c < 32)
                        {
                            out << "\\u" << std::hex << std::setw(4) << std::setfill('0') << int(c)
                                << std::dec;
                        }
                        else
                        {
                            out << c;
                        }
                }
            }
            out << '"';
            return out.str();
        }

        std::string Quote(const std::wstring& text)
        {
            std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
            return Quote(converter.to_bytes(text));
        }

        const char* Role(Colony::Job role)
        {
            const char* roles[] = {
                "player", "hunter", "raider", "merchant", "seeker", "guard", "beast", "courier"};
            return roles[static_cast<int>(role)];
        }

        const char* Goal(Colony::Job role)
        {
            switch (role)
            {
                case Colony::Job::Hunter:
                    return "사냥 / 신체 성장";
                case Colony::Job::Raider:
                    return "약탈 / 부의 축적";
                case Colony::Job::Merchant:
                    return "교역 / 부의 축적";
                case Colony::Job::Seeker:
                    return "관측 / 깨달음";
                case Colony::Job::Guard:
                    return "마을 보호";
                case Colony::Job::Courier:
                    return "우편 / 소식 전달";
                case Colony::Job::Beast:
                    return "서식 / 반격";
                default:
                    return "개척 / 생존";
            }
        }
    }

    std::string Snapshot(const Colony::World& w, const Runtime& runtime)
    {
        using namespace Colony;
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << std::fixed << std::setprecision(3);
        const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::system_clock::now().time_since_epoch())
                             .count();
        int npcAlive = 0, npcTotal = 0, mobAlive = 0, mobTotal = 0, critical = 0, criminals = 0;
        for (const auto& a : w.agents)
        {
            if (a.job == Job::Beast)
            {
                ++mobTotal;
                mobAlive += a.Alive();
            }
            else if (a.job != Job::Player)
            {
                ++npcTotal;
                npcAlive += a.Alive();
            }
            if (a.job != Job::Beast && a.Alive())
            {
                critical += a.hp < a.maximum * .38 || a.oxygen <= 28 || a.hunger <= 22;
                criminals += a.crime > 0;
            }
        }
        out << "{\"schemaVersion\":1,\"type\":\"world_snapshot\",\"sessionId\":"
            << Quote(runtime.session) << ",\"sequence\":" << runtime.sequence
            << ",\"publishedAtMs\":" << now << ",\"worldTime\":" << w.time
            << ",\"runtime\":{\"active\":" << (runtime.active ? "true" : "false")
            << ",\"paused\":" << (runtime.paused ? "true" : "false")
            << ",\"visible\":" << (runtime.visible ? "true" : "false")
            << ",\"speed\":" << runtime.speed << ",\"intervalMs\":500}"
            << ",\"summary\":{\"npcTotal\":" << npcTotal << ",\"npcAlive\":" << npcAlive
            << ",\"mobTotal\":" << mobTotal << ",\"mobAlive\":" << mobAlive
            << ",\"critical\":" << critical << ",\"criminals\":" << criminals
            << ",\"moneyTotal\":" << w.TotalMoney()
            << ",\"moneyDrift\":" << w.TotalMoney() - runtime.initialMoney
            << ",\"daylight\":" << (std::fmod(w.time, 120.0) < 75 ? "true" : "false") << "}"
            << ",\"counters\":{\"trades\":" << w.counts.trades << ",\"hunts\":" << w.counts.hunts
            << ",\"raids\":" << w.counts.raids << ",\"studies\":" << w.counts.studies
            << ",\"deaths\":" << w.counts.deaths << ",\"murders\":" << w.counts.murders
            << ",\"mailDelivered\":" << w.counts.mailDelivered
            << ",\"courierDelivered\":" << w.counts.courierDelivered
            << ",\"migrations\":" << w.counts.migrations
            << ",\"rumorSpreads\":" << w.counts.rumorSpreads << "},\"agents\":[";
        bool first = true;
        for (const auto& a : w.agents)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            const bool alive = a.Alive();
            out << "{\"id\":" << a.id << ",\"name\":" << Quote(a.name)
                << ",\"role\":" << Quote(std::string(Role(a.job)))
                << ",\"job\":" << Quote(std::wstring(JobName(a.job)))
                << ",\"goal\":" << Quote(std::string(Goal(a.job))) << ",\"home\":" << a.home
                << ",\"town\":" << w.TownAt(a.p) << ",\"destination\":" << a.destination
                << ",\"x\":" << a.p.x << ",\"y\":" << a.p.y
                << ",\"alive\":" << (alive ? "true" : "false") << ",\"state\":" << Quote(a.state)
                << ",\"hp\":" << a.hp << ",\"maxHp\":" << a.maximum << ",\"oxygen\":" << a.oxygen
                << ",\"hunger\":" << a.hunger << ",\"money\":" << a.money << ",\"food\":" << a.food
                << ",\"cargo\":" << a.cargo << ",\"insight\":" << a.insight
                << ",\"weight\":" << a.greed << ",\"crimeSeconds\":" << a.crime
                << ",\"respawnSeconds\":" << a.respawn << ",\"attacker\":" << a.attacker
                << ",\"kills\":" << a.kills << ",\"discoveries\":" << a.discoveries
                << ",\"house\":" << a.house << ",\"migrationTarget\":" << a.migrationTarget
                << ",\"migrationNews\":" << a.migrationNews
                << ",\"migrationReason\":" << Quote(a.migrationReason)
                << ",\"caution\":" << a.caution << ",\"ambition\":" << a.ambition
                << ",\"curiosity\":" << a.curiosity << ",\"knownNews\":[";
            for (std::size_t j = 0; j < a.knownNews.size(); ++j)
            {
                if (j)
                {
                    out << ',';
                }
                out << a.knownNews[j];
            }
            out << "],\"rumors\":[";
            for (std::size_t i = 0; i < a.knownRumors.size(); ++i)
            {
                if (i)
                {
                    out << ',';
                }
                out << a.knownRumors[i];
            }
            out << "]}";
        }
        out << "],\"towns\":[";
        for (std::size_t i = 0; i < w.towns.size(); ++i)
        {
            if (i)
            {
                out << ',';
            }
            const auto& t = w.towns[i];
            int residents = 0, aliveResidents = 0, present = 0, crime = 0, danger = 0;
            double hp = 0, oxygen = 0, hunger = 0, wealth = 0;
            for (const auto& a : w.agents)
            {
                if (a.job == Job::Beast)
                {
                    continue;
                }
                if (a.Alive() && w.TownAt(a.p) == static_cast<int>(i))
                {
                    ++present;
                    crime += a.crime > 0;
                }
                if (a.job == Job::Player || a.home != static_cast<int>(i))
                {
                    continue;
                }
                ++residents;
                wealth += a.money;
                if (a.Alive())
                {
                    ++aliveResidents;
                    hp += a.hp / a.maximum * 100;
                    oxygen += a.oxygen;
                    hunger += a.hunger;
                    danger += a.hp < a.maximum * .38 || a.oxygen <= 28 || a.hunger <= 22;
                }
            }
            const double divisor = std::max(1, aliveResidents);
            int incidents = 0;
            for (const auto& e : w.history)
            {
                if (e.town == static_cast<int>(i) && (e.type == "kill" || e.type == "murder") &&
                    w.time - e.time <= 60)
                {
                    ++incidents;
                }
            }
            out << "{\"id\":" << i << ",\"name\":" << Quote(t.name) << ",\"x\":" << t.p.x
                << ",\"y\":" << t.p.y << ",\"residents\":" << residents
                << ",\"aliveResidents\":" << aliveResidents << ",\"present\":" << present
                << ",\"criminalsPresent\":" << crime << ",\"criticalResidents\":" << danger
                << ",\"recentViolence\":" << incidents << ",\"averageHpPercent\":" << hp / divisor
                << ",\"averageOxygen\":" << oxygen / divisor
                << ",\"averageHunger\":" << hunger / divisor << ",\"residentMoney\":" << wealth
                << ",\"money\":" << t.money << ",\"oxygen\":" << t.oxygen
                << ",\"power\":" << t.power << ",\"food\":" << t.food << ",\"cargo\":" << t.cargo
                << ",\"capacity\":36,\"danger\":" << t.danger
                << ",\"receivedNewsCount\":" << t.receivedNews.size()
                << ",\"radius\":" << TownRadius << ",\"bid\":" << t.bid << ",\"ask\":" << t.ask
                << "}";
        }
        out << "],\"ruins\":[";
        for (std::size_t i = 0; i < w.ruins.size(); ++i)
        {
            if (i)
            {
                out << ',';
            }
            out << "{\"x\":" << w.ruins[i].x << ",\"y\":" << w.ruins[i].y << "}";
        }
        out << "],\"eventWindow\":{\"firstId\":" << (w.history.empty() ? 0 : w.history.front().id)
            << ",\"lastId\":" << (w.nextEventId - 1) << ",\"capacity\":512},\"events\":[";
        first = true;
        for (const auto& e : w.history)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"id\":" << e.id << ",\"time\":" << e.time << ",\"type\":" << Quote(e.type)
                << ",\"actor\":" << e.actor << ",\"target\":" << e.target << ",\"town\":" << e.town
                << ",\"x\":" << e.position.x << ",\"y\":" << e.position.y
                << ",\"amount\":" << e.amount << ",\"source\":" << e.source
                << ",\"message\":" << Quote(e.message) << "}";
        }
        out << "],\"rumors\":[";
        first = true;
        for (const auto& r : w.rumors)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"id\":" << r.id << ",\"sourceEvent\":" << r.sourceEvent
                << ",\"time\":" << r.time << ",\"actor\":" << r.actor << ",\"target\":" << r.target
                << ",\"witnesses\":" << r.witnesses << ",\"message\":" << Quote(r.message)
                << ",\"holders\":[";
            for (std::size_t i = 0; i < r.holders.size(); ++i)
            {
                if (i)
                {
                    out << ',';
                }
                out << r.holders[i];
            }
            out << "]}";
        }
        out << "],\"houses\":[";
        first = true;
        for (const auto& h : w.houses)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"id\":" << h.id << ",\"town\":" << h.town << ",\"occupant\":" << h.occupant
                << ",\"reservedFor\":" << h.reservedFor << ",\"x\":" << h.p.x << ",\"y\":" << h.p.y
                << "}";
        }
        out << "],\"news\":[";
        first = true;
        for (const auto& n : w.news)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"id\":" << n.id << ",\"origin\":" << n.origin << ",\"created\":" << n.created
                << ",\"safety\":" << n.safety << ",\"prosperity\":" << n.prosperity
                << ",\"discovery\":" << n.discovery << ",\"message\":" << Quote(n.message) << "}";
        }
        out << "],\"mail\":[";
        first = true;
        for (const auto& m : w.mail)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"id\":" << m.id << ",\"news\":" << m.news << ",\"from\":" << m.from
                << ",\"to\":" << m.to << ",\"carrier\":" << m.carrier << ",\"sent\":" << m.sent
                << ",\"eta\":" << m.eta << ",\"channel\":" << Quote(m.channel)
                << ",\"expired\":" << (m.expired ? "true" : "false")
                << ",\"delivered\":" << (m.delivered ? "true" : "false") << "}";
        }
        out << "],\"world\":{\"extent\":" << WorldExtent << ",\"townRadius\":" << TownRadius
            << ",\"walkSpeed\":" << WalkSpeed << ",\"neighborDistance\":" << TownSpacing << "}}";

        return out.str();
    }
}