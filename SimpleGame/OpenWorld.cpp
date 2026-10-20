#include "stdafx.h"
#include "OpenWorld.h"
#include "LevelArt.h"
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
    return {530 + static_cast<float>((p.x - camera.x - p.y + camera.y) * 36),
            390 + static_cast<float>((p.x - camera.x + p.y - camera.y) * 18) - height};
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
    if (key == 'h')
    {
        help = !help;
    }
    if (key == 'n')
    {
        selected = selected % 24 + 1;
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
                           keys['r'] ? 6 : 4);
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
    for (int y = static_cast<int>(camera.y) - 26; y <= camera.y + 26; ++y)
    {
        for (int x = static_cast<int>(camera.x) - 26; x <= camera.x + 26; ++x)
        {
            if (std::abs(x) > 60 || std::abs(y) > 60)
            {
                continue;
            }
            const Point p = Project({double(x), double(y)});
            if (p.x < -80 || p.x > 1360 || p.y < -50 || p.y > 850)
            {
                continue;
            }
            const unsigned h =
                (static_cast<unsigned>(x) * 73856093u) ^ (static_cast<unsigned>(y) * 19349663u);
            const float v = .08f + (h % 7) * .004f;
            const bool town = world.TownAt({double(x), double(y)}) >= 0;
            const bool road = std::abs(y + x * .53) < .7 || std::abs(y - x * .92) < .7;
            const float light = night ? .7f : 1.f;
            Color c = town   ? Color(.13f, .21f, .22f)
                      : road ? Color(.19f, .21f, .2f)
                             : Color(v, v * 1.65f, v * 1.6f);
            c.r *= light;
            c.g *= light;
            c.b *= light;
            r.Quad({p.x, p.y - 18}, {p.x + 35, p.y}, {p.x, p.y + 17}, {p.x - 35, p.y}, c);
            if (!town && !road && h % 31 == 0)
            {
                r.Ellipse(p, 5, 2, {.19f, .31f, .28f}, 8);
            }
        }
    }
    for (const auto& t : world.towns)
    {
        const Point p = Project(t.p);
        r.Ring(p, 305, 152, 1.5f, {.27f, .66f, .62f, .45f});
        r.Text(p.x - 80, p.y + 120, t.name, 18, Teal);
    }
    for (int i = 0; i < 3; ++i)
    {
        const Point p = Project(world.ruins[i]);
        r.Ring(p, 85, 42, 1, {.6f, .48f, .9f, .6f});
        LevelArt::Draw(r, LevelArt::Beacon, p, 2.8f);
        r.Text(p.x - 50, p.y + 14, L"관측 유적 [F]", 13, {.75f, .65f, 1.f});
    }

    struct DrawItem
    {
        double depth;
        int agent;
        Vec position;
        int sprite;
    };

    std::vector<DrawItem> draw;
    for (const auto& t : world.towns)
    {
        for (int k = 0; k < 4; ++k)
        {
            Vec p = {t.p.x + (k % 2 == 0 ? -3.3 : 3.3), t.p.y + (k < 2 ? -3.3 : 3.3)};
            draw.push_back({p.x + p.y, -1, p, k == 3 ? LevelArt::Beacon : LevelArt::Habitat});
        }
    }
    for (const auto& a : world.agents)
    {
        if (a.Alive())
        {
            draw.push_back({a.p.x + a.p.y,
                            a.id,
                            a.p,
                            a.job == Job::Beast ? LevelArt::Drone : LevelArt::Astronaut});
        }
    }
    std::sort(draw.begin(),
              draw.end(),
              [](const DrawItem& a, const DrawItem& b)
              {
                  return a.depth < b.depth;
              });
    for (const auto& item : draw)
    {
        const Point p = Project(item.position);
        if (p.x < -100 || p.x > 1380 || p.y < -100 || p.y > 950)
        {
            continue;
        }
        if (item.agent < 0)
        {
            LevelArt::Draw(r, static_cast<LevelArt::Sprite>(item.sprite), p, 2.5f);
            continue;
        }
        const auto& a = world.agents[item.agent];
        const Color c = JobColor(a.job);
        r.Ellipse(p, 13, 6, {.01f, .02f, .03f, .7f}, 12);
        if (a.id == selected || a.id == 0)
        {
            r.Ring(p, 19, 9, 2, a.id == 0 ? Cream : c);
        }
        LevelArt::Draw(r,
                       static_cast<LevelArt::Sprite>(item.sprite),
                       p,
                       a.id == 0 ? 1.8f : 1.5f,
                       a.id % 2 == 0,
                       a.cooldown > .65 ? .45f : 0);
        r.Rect(p.x - 14, p.y - 49, 28, 3, Ink);
        r.Rect(p.x - 14, p.y - 49, static_cast<float>(28 * a.hp / a.maximum), 3, c);
        if (a.job != Job::Beast)
        {
            r.Text(p.x - 25, p.y + 9, a.id == 0 ? L"나" : a.name, 10, c);
        }
    }
    if (slash > 0)
    {
        r.Ring(Project(player.p), 76, 38, 3, pk ? Red : Gold);
    }
    r.BeginOverlay();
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
        return {1104 + static_cast<float>(p.x * 2.1), 211 + static_cast<float>(p.y * 2.1)};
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
    r.Text(966, 363, npc.name + L"  /  " + world.towns[npc.home].name, 14, JobColor(npc.job));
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
           L"깨달음 " + Number(world.counts.studies) + L"   구조/재생 " +
               Number(world.counts.deaths),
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
    r.Text(966, 735, L"[H] 도움말   [F8] 기존 채석장", 12, Muted);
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
            L"7. N: 관찰할 NPC 변경. 멀리 있는 주민도 계속 생활합니다.",
            L"8. P: 전체 일시정지 / V: 시뮬레이션 배속 / H: 도움말 닫기.",
            L"현재는 단일 행성의 세션형 프로토타입입니다. 종료 시 초기화됩니다."};
        for (int i = 0; i < static_cast<int>(lines.size()); ++i)
        {
            r.Text(128, 225 + i * 31.f, lines[i], 16, Cream);
        }
    }
    r.End();
}
