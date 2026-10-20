#include "stdafx.h"
#include "OpenWorld.h"
#include "Dependencies/freeglut.h"
#include "MonitoringSnapshot.h"

using namespace Colony;

std::string OpenWorld::MonitoringJson(const std::string& session,
                                      std::uint64_t sequence,
                                      bool active,
                                      bool visible) const
{
    Monitoring::Runtime runtime;
    runtime.session = session;
    runtime.sequence = sequence;
    runtime.active = active;
    runtime.visible = visible;
    runtime.paused = paused;
    runtime.speed = speed;
    runtime.initialMoney = initialMoney;
    return Monitoring::Snapshot(world, runtime);
}

namespace
{
    const Color Ink(.025f, .045f, .062f, .96f);
    const Color Cream(.86f, .92f, .87f);
    const Color Muted(.48f, .64f, .65f);
    const Color Teal(.3f, .88f, .76f);
    const Color Gold(1.f, .69f, .3f);
    const Color Red(.96f, .35f, .33f);

    Color JobColor(Job job)
    {
        switch (job)
        {
            case Job::Hunter:
                return {.5f, .82f, .44f};
            case Job::Raider:
                return Red;
            case Job::Merchant:
                return Gold;
            case Job::Seeker:
                return {.7f, .58f, .98f};
            case Job::Guard:
                return {.35f, .67f, 1.f};
            case Job::Courier:
                return {.95f, .68f, .88f};
            case Job::Beast:
                return {.63f, .51f, .36f};
            default:
                return Cream;
        }
    }

    std::wstring Number(double n)
    {
        return std::to_wstring(static_cast<int>(n));
    }
}

Point OpenWorld::Project(Vec p, float height) const
{
    return {530 + static_cast<float>((p.x - camera.x - p.y + camera.y) * 32),
            390 + static_cast<float>((p.x - camera.x + p.y - camera.y) * 18.475) - height};
}

void OpenWorld::ResetInput()
{
    keys.fill(false);
    arrows.fill(false);
}

void OpenWorld::Arrow(int key, bool down)
{
    if (key >= GLUT_KEY_LEFT && key <= GLUT_KEY_DOWN)
    {
        arrows[key - GLUT_KEY_LEFT] = down;
    }
}

void OpenWorld::Key(unsigned char key, bool down)
{
    if (key >= 'A' && key <= 'Z')
    {
        key += 'a' - 'A';
    }
    const bool pressed = down && !keys[key];
    keys[key] = down;
    if (!pressed)
    {
        return;
    }
    if (key == 'p')
    {
        paused = !paused;
        accumulator = 0;
    }
    if (key == 'm')
    {
        showMap = !showMap;
    }
    if (key == 'h')
    {
        help = !help;
    }
    if (key == 'n')
    {
        selected = selected % (TownCount * ResidentsPerTown) + 1;
    }
    if (key == 'v')
    {
        speed = speed == 1 ? 3 : 1;
    }
    if (key == 'b')
    {
        pk = !pk;
        world.Log(pk ? L"PK 활성: 가까운 주민도 공격 대상입니다." : L"PK 해제: 야수만 공격합니다.");
    }
    if (key == '+' || key == '=' || key == '-')
    {
        auto& npc = world.agents[selected];
        npc.greed = std::max(0.0, std::min(1.0, npc.greed + (key == '-' ? -.1 : .1)));
        world.Log(npc.name + L" 약탈 weight: " + Number(npc.greed * 100) + L"%");
    }
    auto& a = world.agents[0];
    if (paused || !a.Alive())
    {
        return;
    }
    if (key == 'e')
    {
        const bool sold = world.Trade(a);
        const bool bought = world.BuyFood(a);
        world.Log(sold || bought
                      ? L"거래 완료. 자원 판매 / 식량 구매(4 C)."
                      : L"거래 불가: 마을 범위·보유 자원·식량 3개 상한·자금을 확인하세요.");
    }
    if (key == 'q')
    {
        world.Log(world.Eat(a) ? L"보존식 섭취: 허기 +35" : L"식량이 없거나 아직 배부릅니다.");
    }
    if (key == 't')
    {
        world.Log(world.Train(a) ? L"훈련 완료: 30 C 지불, 최대 체력 +5"
                                 : L"마을에서 30 C로 훈련할 수 있습니다. 최대 체력 상한 180.");
    }
}

void OpenWorld::Update(double dt)
{
    if (paused)
    {
        return;
    }
    accumulator += std::min(.1, dt) * speed;
    while (accumulator >= .05)
    {
        accumulator -= .05;
        auto& a = world.agents[0];
        if (a.Alive())
        {
            const double x = double(keys['d'] || arrows[2]) - double(keys['a'] || arrows[0]);
            const double y = double(keys['s'] || arrows[3]) - double(keys['w'] || arrows[1]);
            Vec direction = {x + y, y - x};
            if (x != 0 || y != 0)
            {
                world.Move(a,
                           {a.p.x + direction.x * 10, a.p.y + direction.y * 10},
                           .05,
                           keys['r'] ? 6 : WalkSpeed);
            }
            if (keys[' '])
            {
                int target = -1;
                double nearest = 2.1;
                for (const auto& b : world.agents)
                {
                    if (b.id == 0 || !b.Alive() || (!pk && b.job != Job::Beast))
                    {
                        continue;
                    }
                    const double d = Distance(a.p, b.p);
                    if (d < nearest)
                    {
                        nearest = d;
                        target = b.id;
                    }
                }
                if (target >= 0 && world.Strike(a, world.agents[target]))
                {
                    slash = .25f;
                }
            }
            if (keys['f'])
            {
                world.Study(a, .05);
            }
        }
        world.Tick(.05);
        slash = std::max(0.f, slash - .05f);
    }
    const auto& player = world.agents[0];
    camera.x += (player.p.x - camera.x) * std::min(1.0, dt * 8);
    camera.y += (player.p.y - camera.y) * std::min(1.0, dt * 8);
}

void OpenWorld::Render(Renderer& r)
{
    r.Begin({.018f, .031f, .047f});
    const auto& player = world.agents[0];
    const bool night = std::fmod(world.time, 120.0) >= 75;
    models.Begin(camera, night);
    models.Add(ColonyModels::Cube, camera, -.12f, 100, .12f, 100, {.21f, .31f, .28f});
    const Color accents[] = {{.7f, .87f, .9f},
                             {.95f, .74f, .48f},
                             {.7f, .65f, .9f},
                             {.56f, .86f, .64f},
                             {.8f, .88f, .55f},
                             {.68f, .79f, .94f},
                             {.87f, .65f, .72f}};
    const auto visible = [&](Vec p)
    {
        const Point q = Project(p);
        return q.x > -160 && q.x < 1440 && q.y > -150 && q.y < 950;
    };
    for (int i = 0; i < TownCount; ++i)
    {
        const auto& town = world.towns[i];
        for (int j = i + 1; j < TownCount; ++j)
        {
            if (Distance(town.p, world.towns[j].p) > TownSpacing + .1)
            {
                continue;
            }
            const Vec delta = {world.towns[j].p.x - town.p.x, world.towns[j].p.y - town.p.y};
            models.Add(ColonyModels::Cube,
                       {town.p.x + delta.x * .5, town.p.y + delta.y * .5},
                       -.02f,
                       static_cast<float>(Distance(town.p, world.towns[j].p)),
                       .04f,
                       1.5f,
                       {.45f, .48f, .39f},
                       static_cast<float>(std::atan2(delta.y, delta.x)));
        }
        if (Distance(town.p, camera) > 45)
        {
            continue;
        }
        models.Add(ColonyModels::Cube, town.p, -.015f, 23, .08f, 23, {.38f, .43f, .4f});
        models.Add(ColonyModels::Cube, town.p, .035f, 2, .02f, 22, {.59f, .59f, .48f});
        models.Add(ColonyModels::Market, {town.p.x, town.p.y - 9}, 0, 1, 1, 1, accents[i]);
        models.Add(ColonyModels::PostOffice, {town.p.x, town.p.y + 9}, 0, 1, 1, 1, accents[i]);
        models.Add(
            ColonyModels::Observatory, {town.p.x - 9, town.p.y - 9}, 0, .8f, .8f, .8f, accents[i]);
    }
    for (const auto& h : world.houses)
    {
        if (!visible(h.p))
        {
            continue;
        }
        const Color tint = h.occupant == selected ? Gold
                           : h.occupant < 0       ? Color(.5f, .58f, .56f)
                                                  : accents[h.town];
        models.Add(ColonyModels::House, h.p, 0, .85f, .85f, .85f, tint);
    }
    for (int y = static_cast<int>(camera.y) - 24; y <= camera.y + 24; y += 3)
    {
        for (int x = static_cast<int>(camera.x) - 24; x <= camera.x + 24; x += 3)
        {
            const Vec p = {static_cast<double>(x), static_cast<double>(y)};
            const unsigned hash =
                static_cast<unsigned>(x) * 73856093u ^ static_cast<unsigned>(y) * 19349663u;
            if (world.TownAt(p) >= 0 || hash % 5 != 0 || !visible(p))
            {
                continue;
            }
            models.Add(ColonyModels::Tree, p, 0, .8f, .8f, .8f, {.75f, .9f, .75f});
        }
    }
    for (Vec site : world.ruins)
    {
        if (visible(site))
        {
            models.Add(ColonyModels::Observatory, site, 0, 1, 1, 1, {.8f, .6f, 1});
        }
    }
    for (const auto& a : world.agents)
    {
        if (!a.Alive() || !visible(a.p))
        {
            continue;
        }
        const float heading = static_cast<float>(std::atan2(-a.facing.x, a.facing.y));
        const float bob = static_cast<float>(.025 * std::sin(world.time * 8 + a.id));
        models.Add(a.job == Job::Beast ? ColonyModels::Beast : ColonyModels::Astronaut,
                   a.p,
                   bob,
                   1,
                   1,
                   1,
                   JobColor(a.job),
                   heading);
    }
    models.Draw();
    r.BeginOverlay();
    for (const auto& a : world.agents)
    {
        if (!a.Alive() || !visible(a.p) || a.job == Job::Beast)
        {
            continue;
        }
        const Point p = Project(a.p, 70);
        if (p.x > 920 || p.y < 125 || p.y > 580)
        {
            continue;
        }
        const Color c = JobColor(a.job);
        r.Rect(p.x - 14, p.y, 28, 3, Ink);
        r.Rect(p.x - 14, p.y, static_cast<float>(28 * a.hp / a.maximum), 3, c);
        if (a.id == 0 || a.id == selected || a.job == Job::Courier)
        {
            r.Text(p.x - 24, p.y - 16, a.id == 0 ? L"나" : a.name, 11, c);
        }
        if (a.id == selected || a.id == 0)
        {
            r.Ring(Project(a.p), 19, 10, 1, c);
        }
    }
    for (const auto& t : world.towns)
    {
        if (Distance(t.p, camera) < 30)
        {
            const Point p = Project({t.p.x, t.p.y + 11});
            r.Text(p.x - 70, p.y, t.name + L" · 주택 36", 16, Teal);
        }
    }
    if (slash > 0)
    {
        r.Ring(Project(player.p), 68, 38, 2, pk ? Red : Gold);
    }
    r.Rect(18, 16, 913, 100, Ink);
    r.Text(34, 26, L"LOST ORBIT  /  살아 움직이는 개척지", 23, Cream);
    r.Text(34,
           57,
           L"체력 " + Number(player.hp) + L"/" + Number(player.maximum) + L"    산소 " +
               Number(player.oxygen) + L"    허기 " + Number(player.hunger) + L"    자산 " +
               Number(player.money) + L" C",
           17,
           Teal);
    r.Text(34,
           85,
           L"식량 " + Number(player.food) + L"  자원 " + Number(player.cargo) + L"  깨달음 " +
               Number(player.insight) + L"   |   " +
               (world.TownAt(player.p) >= 0 ? std::wstring(L"마을 공급 영역")
                                            : std::wstring(L"야외 / 개인 산소 소비")) +
               (pk ? L"   PK ON" : L"   PK OFF"),
           13,
           pk ? Gold : Muted);
    r.Rect(949, 16, 313, 745, Ink);
    r.Text(966, 29, L"VERDA / 정착권", 19, Cream);
    r.Text(966,
           58,
           Number(world.time) + L"s  ·  " + (night ? L"야간" : L"주간") + L"  ·  x" +
               Number(speed) + (paused ? L"  일시정지" : L"  실시간"),
           13,
           Gold);
    const auto map = [](Vec p) -> Point
    {
        return {1104 + static_cast<float>(p.x * 1.05), 211 + static_cast<float>(p.y * 1.05)};
    };
    r.Rect(966, 83, 279, 234, {.055f, .085f, .105f});
    for (const auto& t : world.towns)
    {
        Point p = map(t.p);
        r.Ring(p, 13, 13, 1, Teal);
        r.Text(p.x - 32, p.y + 15, t.name, 10, Teal);
    }
    for (Vec ruin : world.ruins)
    {
        Point p = map(ruin);
        r.Rect(p.x - 3, p.y - 3, 6, 6, {.7f, .58f, .98f});
    }
    for (const auto& a : world.agents)
    {
        if (a.Alive() && a.job != Job::Beast)
        {
            Point p = map(a.p);
            r.Rect(p.x - 2, p.y - 2, a.id == 0 ? 6.f : 3.f, a.id == 0 ? 6.f : 3.f, JobColor(a.job));
        }
    }
    const auto& npc = world.agents[selected];
    r.Text(966, 333, L"주민 [N]  weight [+/-]", 15, Cream);
    r.Text(966,
           363,
           npc.name + L" / " + world.towns[npc.home].name + L" #" + Number(npc.house),
           14,
           JobColor(npc.job));
    r.Text(966, 390, L"행동: " + npc.state, 14, Cream);
    r.Text(966,
           416,
           L"체력 " + Number(npc.hp) + L"/" + Number(npc.maximum) + L"  산소 " + Number(npc.oxygen),
           13,
           Muted);
    r.Text(966, 440, L"자산 " + Number(npc.money) + L" C  ·  화물 " + Number(npc.cargo), 13, Gold);
    r.Text(966,
           464,
           L"약탈 weight " + Number(npc.greed * 100) + L"%  ·  깨달음 " + Number(npc.insight),
           13,
           Muted);
    r.Text(966,
           490,
           L"목표: " + std::wstring(npc.job == Job::Seeker   ? L"관측과 깨달음"
                                    : npc.job == Job::Guard  ? L"주민 보호"
                                    : npc.job == Job::Hunter ? L"사냥과 신체 성장"
                                                             : L"부의 축적"),
           13,
           Cream);
    r.Text(966, 531, L"월드 누적 활동", 15, Cream);
    r.Text(966,
           558,
           L"사냥 " + Number(world.counts.hunts) + L"   거래 " + Number(world.counts.trades) +
               L"   제압 " + Number(world.counts.raids),
           13,
           Teal);
    r.Text(966,
           583,
           L"깨달음 " + Number(world.counts.studies) + L"   이주 " +
               Number(world.counts.migrations),
           13,
           Muted);
    const int townIndex = world.TownAt(player.p);
    const auto& town = world.towns[townIndex < 0 ? 0 : townIndex];
    r.Text(966, 622, town.name + L" / 시장", 14, Gold);
    r.Text(966,
           648,
           L"식량 " + Number(town.food) + L"   자원 " + Number(town.cargo) + L"   매입 " +
               Number(town.bid) + L" C",
           12,
           Muted);
    r.Text(966, 672, L"산소 " + Number(town.oxygen) + L"   전력 " + Number(town.power), 12, Muted);
    r.Text(966, 710, L"[P] 일시정지   [V] 1x / 3x", 13, Cream);
    r.Text(966, 735, L"[M] 마을 지도  [H] 도움말  [F8] 전환", 12, Muted);
    r.Rect(18, 606, 913, 155, Ink);
    r.Text(34, 616, L"정착권 사건 기록", 13, Teal);
    for (int i = 0; i < static_cast<int>(world.events.size()) && i < 6; ++i)
    {
        r.Text(34, 639 + i * 19.f, world.events[i], 12, i == 0 ? Cream : Muted);
    }
    r.Rect(0, 773, 1280, 27, Ink);
    r.Text(24,
           779,
           L"WASD 이동 · R 달리기 · SPACE 사냥/공격 · B PK · E 거래 · Q 식사 · T 훈련 · 유적에서 F "
           L"관측",
           13,
           Cream);
    if (player.oxygen < 25 || player.hunger < 20)
    {
        r.Text(30, 132, L"생존 경고: 지도의 청록색 마을로 귀환하세요.", 19, Gold);
    }
    if (!player.Alive())
    {
        r.Rect(240, 310, 550, 120, Ink);
        r.Text(265, 335, L"구조 대기  " + Number(player.respawn + 1) + L"초", 27, Gold);
        r.Text(
            265, 379, L"전투 패배 시 자산 일부를 빼앗깁니다. 세계는 계속 진행됩니다.", 15, Cream);
    }
    if (help)
    {
        r.Rect(100, 150, 790, 425, Ink);
        r.Text(128, 175, L"첫 원정 안내", 28, Teal);
        const std::vector<std::wstring> lines = {
            L"1. WASD / 방향키로 이동. R을 누르면 달립니다.",
            L"2. 마을 밖 야수 근처에서 SPACE: 사냥 → 화물과 식량 획득.",
            L"3. 마을 원 안에서 E: 화물 판매 + 식량 1개 구매 (4 C).",
            L"4. Q: 식사. 마을에서 쉬면 산소 충전과 체력 회복.",
            L"5. T: 30 C로 최대 체력 +5. 보라색 유적에서 F 유지: 깨달음.",
            L"6. B: PK 켜기. SPACE는 가장 가까운 주민도 공격합니다.",
            L"   주민은 반격/도주하며 경비병은 범죄자를 추적합니다.",
            L"7. N: 주민 210명 관찰 / M: 일곱 마을 지도. 선택한 주민의 집은 금색.",
            L"8. P: 전체 일시정지 / V: 시뮬레이션 배속 / H: 도움말 닫기.",
            L"현재는 단일 행성의 세션형 프로토타입입니다. 종료 시 초기화됩니다."};
        for (int i = 0; i < static_cast<int>(lines.size()); ++i)
        {
            r.Text(128, 225 + i * 31.f, lines[i], 16, Cream);
        }
    }
    r.End();
}
