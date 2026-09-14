#include "stdafx.h"
#include "Prototype.h"
#include "Dependencies/freeglut.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace
{
    const Color Cyan(.38f, .86f, .88f), Ink(.025f, .046f, .068f), Muted(.46f, .59f, .64f);
    const Color White(.85f, .91f, .90f), Amber(.98f, .66f, .34f);
    const unsigned RelayMemory = 1, EchoMemory = 2;
    const float Pi = 3.14159265359f;

    double Distance(WorldPoint a, WorldPoint b)
    {
        double x = a.x - b.x, y = a.y - b.y;
        return std::sqrt(x * x + y * y);
    }

    Color Glow(Color c, float intensity)
    {
        c.emission = intensity;
        return c;
    }

    Color Shade(Color c, float v)
    {
        return {c.r * v, c.g * v, c.b * v, c.a};
    }

    unsigned Hash(long long x, long long y)
    {
        std::uint64_t h = static_cast<std::uint64_t>(x) * 0x9e3779b185ebca87ULL;
        h ^= static_cast<std::uint64_t>(y) * 0xc2b2ae3d27d4eb4fULL + 20260908ULL;
        h ^= h >> 30;
        h *= 0xbf58476d1ce4e5b9ULL;
        h ^= h >> 27;
        return static_cast<unsigned>(h ^ (h >> 32));
    }

    int Count(unsigned bits)
    {
        int n = 0;
        while (bits)
        {
            n += bits & 1;
            bits >>= 1;
        }
        return n;
    }
}

Point Prototype::Project(WorldPoint p, float height) const
{
    double x = p.x - camera.x, y = p.y - camera.y;
    return {640 + static_cast<float>((x - y) * 48),
            400 + static_cast<float>((x + y) * 24) - height};
}

void Prototype::Notify(const std::wstring& who, const std::wstring& text)
{
    speaker = who;
    message = text;
    messageTime = 10;
}

void Prototype::ResetInput()
{
    keys.fill(false);
    arrows.fill(false);
}

void Prototype::Key(unsigned char key, bool down)
{
    if (key >= 'A' && key <= 'Z')
    {
        key = static_cast<unsigned char>(key - 'A' + 'a');
    }
    bool pressed = down && !keys[key];
    keys[key] = down;
    if (!pressed)
    {
        return;
    }
    if (key == 9)
    {
        showHud = !showHud;
    }
    if (key == 'e')
    {
        Interact();
    }
    if (key == 'f')
    {
        Talk();
    }
    if (key == 'c')
    {
        following = !following;
        Notify(L"동료 / 윤",
               following ? L"같이 가지. 이번엔 통신을 켜둘게."
                         : L"여기서 기다릴게. 너무 멀리 가지 마.");
    }
    if (key == ' ')
    {
        scan = 0;
        if (Distance(player, {7, -3}) < 7)
        {
            echoFound = true;
            memory |= EchoMemory;
            Notify(L"잔향 수신기",
                   L"설계도에 없는 열원을 감지했다. 동쪽 외곽의 작은 정원.\n발견은 세계에 남지만, "
                   L"이 기억은 아직 백업되지 않았다.");
        }
        else
        {
            Notify(L"잔향 수신기",
                   L"약한 열원이 동쪽 외곽에서 감지된다.\n중계기 너머에서 다시 스캔해 보자.");
        }
    }
    if (key == 'k')
    {
        Restore();
    }
    if (key == 'h')
    {
        player = {0, 1};
        companion = {1.3, 2.3};
        camera = player;
        Notify(L"탐험 지원", L"거주구로 돌아왔다. 기억과 세계의 상태는 유지된다.");
    }
}

void Prototype::Arrow(int key, bool down)
{
    if (key == GLUT_KEY_F1 && down)
    {
        showHelp = !showHelp;
    }
    if (key == GLUT_KEY_LEFT)
    {
        arrows[0] = down;
    }
    if (key == GLUT_KEY_RIGHT)
    {
        arrows[1] = down;
    }
    if (key == GLUT_KEY_UP)
    {
        arrows[2] = down;
    }
    if (key == GLUT_KEY_DOWN)
    {
        arrows[3] = down;
    }
}

void Prototype::Stream()
{
    long long cx = static_cast<long long>(std::floor(player.x / 8));
    long long cy = static_cast<long long>(std::floor(player.y / 8));
    for (auto it = chunks.begin(); it != chunks.end();)
    {
        if (std::abs(it->first.first - cx) > 2 || std::abs(it->first.second - cy) > 2)
        {
            it = chunks.erase(it);
        }
        else
        {
            ++it;
        }
    }
    for (long long x = cx - 2; x <= cx + 2; ++x)
    {
        for (long long y = cy - 2; y <= cy + 2; ++y)
        {
            ChunkKey key = {x, y};
            if (chunks.find(key) != chunks.end())
            {
                continue;
            }
            Chunk chunk;
            unsigned chunkSeed = Hash(x, y);
            WorldPoint craterCenter = {static_cast<double>(x * 8 + 4),
                                       static_cast<double>(y * 8 + 4)};
            // Keep the authored hub, its paths and garden clear of generated depressions.
            if ((std::abs(craterCenter.x) > 12 || std::abs(craterCenter.y) > 12) &&
                std::abs(craterCenter.y) > 4)
            {
                chunk.craters.push_back({craterCenter, 1.1f + (chunkSeed % 11) * .09f, chunkSeed});
            }
            for (int i = 0; i < 64; ++i)
            {
                long long tx = x * 8 + i % 8, ty = y * 8 + i / 8;
                unsigned h = Hash(tx, ty);
                chunk.terrain[i] = h;
                if (std::abs(tx) < 10 && std::abs(ty) < 8)
                {
                    continue;
                }
                bool craterFloor = false;
                for (const auto& crater : chunk.craters)
                {
                    if (Distance({static_cast<double>(tx), static_cast<double>(ty)},
                                 crater.position) < crater.radius + .7)
                    {
                        craterFloor = true;
                    }
                }
                if (craterFloor)
                {
                    continue;
                }
                if (h % 389 == 0)
                {
                    chunk.objects.push_back(
                        {{static_cast<double>(tx), static_cast<double>(ty)}, SolarArray, 1});
                }
                else if (h % 263 == 0)
                {
                    chunk.objects.push_back(
                        {{static_cast<double>(tx), static_cast<double>(ty)}, Dish, 1});
                }
                else if (h % 43 == 0)
                {
                    chunk.objects.push_back({{static_cast<double>(tx), static_cast<double>(ty)},
                                             Rock,
                                             .6f + (h % 7) * .12f});
                }
                else if (h % 157 == 0)
                {
                    chunk.objects.push_back(
                        {{static_cast<double>(tx), static_cast<double>(ty)}, Beacon, 1});
                }
            }
            chunks.emplace(key, std::move(chunk));
        }
    }
}

bool Prototype::Blocked(WorldPoint p) const
{
    for (const auto& object : authored)
    {
        if (object.kind == Gate)
        {
            continue;
        }
        double radius =
            (object.kind == Shelter || object.kind == SolarArray || object.kind == Lander) ? .9
                                                                                           : .5;
        if (Distance(p, object.position) < radius + .2)
        {
            return true;
        }
    }
    for (const auto& pair : chunks)
    {
        for (const auto& object : pair.second.objects)
        {
            double radius = object.kind == SolarArray ? 1.1 : .3 + object.size * .28;
            if (Distance(p, object.position) < radius)
            {
                return true;
            }
        }
    }
    return false;
}

void Prototype::Update(double dt)
{
    elapsed += dt;
    messageTime = (std::max)(0.f, messageTime - static_cast<float>(dt));
    if (scan >= 0)
    {
        scan += static_cast<float>(dt);
        if (scan > 2.3f)
        {
            scan = -1;
        }
    }
    Stream();
    double horizontal = (keys['d'] || arrows[1] ? 1. : 0.) - (keys['a'] || arrows[0] ? 1. : 0.);
    double vertical = (keys['s'] || arrows[3] ? 1. : 0.) - (keys['w'] || arrows[2] ? 1. : 0.);
    // Convert screen directions to the diamond plane, then normalize world speed.
    double dx = horizontal + vertical, dy = vertical - horizontal,
           len = std::sqrt(dx * dx + dy * dy);
    moving = false;
    if (len > 0)
    {
        heading = {dx / len, dy / len};
        double speed = keys['r'] ? 4.6 : 2.8;
        dx = dx / len * speed * dt;
        dy = dy / len * speed * dt;
        WorldPoint next = {player.x + dx, player.y};
        if (!Blocked(next))
        {
            player.x = next.x;
            moving = true;
        }
        next = {player.x, player.y + dy};
        if (!Blocked(next))
        {
            player.y = next.y;
            moving = true;
        }
    }
    if (moving)
    {
        step += static_cast<float>(dt) * 11;
    }
    if (following && Distance(player, companion) > 1.35)
    {
        double d = Distance(player, companion), amount = (std::min)(3.5 * dt, d - 1.35);
        WorldPoint next = {companion.x + (player.x - companion.x) / d * amount, companion.y};
        if (!Blocked(next))
        {
            companion.x = next.x;
        }
        next = {companion.x, companion.y + (player.y - companion.y) / d * amount};
        if (!Blocked(next))
        {
            companion.y = next.y;
        }
    }
    double follow = 1 - std::exp(-5 * dt);
    camera.x += (player.x - camera.x) * follow;
    camera.y += (player.y - camera.y) * follow;
}

void Prototype::Interact()
{
    for (auto it = chips.begin(); it != chips.end(); ++it)
    {
        if (Distance(player, it->position) < 1.5)
        {
            memory |= it->memory;
            chips.erase(it);
            Notify(L"기억 칩 / 회수",
                   L"이전 신체의 기록을 현재 기억과 병합했다.\n복원실에서 백업하면 다음 복원에도 "
                   L"남는다.");
            return;
        }
    }
    const Object* nearest = nullptr;
    double distance = 1.8;
    for (const auto& object : authored)
    {
        double d = Distance(player, object.position);
        if (d < distance)
        {
            distance = d;
            nearest = &object;
        }
    }
    for (const auto& pair : chunks)
    {
        for (const auto& object : pair.second.objects)
        {
            if (object.kind == Rock)
            {
                continue;
            }
            double d = Distance(player, object.position);
            if (d < distance)
            {
                distance = d;
                nearest = &object;
            }
        }
    }
    if (nearest)
    {
        switch (nearest->kind)
        {
            case BackupPod:
                backupMemory = memory;
                Notify(L"복원실 / 기억 백업",
                       L"현재 기억을 칩에 저장했다.\n복원은 기억만 되돌린다. 세계와 다른 사람은 "
                       L"되돌아가지 않는다.");
                return;
            case Relay:
                if (relayOnline)
                {
                    Notify(L"중계기 / 정상 작동",
                           (memory & RelayMemory)
                               ? L"내가 복구한 중계기다. 거주구에 전력을 보내고 있다."
                               : L"전력이 연결되어 있다. 누가 복구했는지는 기억나지 "
                                 L"않는다.\n윤에게 물어보거나 이전 신체의 칩을 찾아보자.");
                    return;
                }
                relayOnline = true;
                memory |= RelayMemory;
                if (Distance(companion, nearest->position) < 5)
                {
                    companionSawRepair = true;
                }
                Notify(L"중계기 / 외부 전력 연결",
                       L"전력이 복구되었다. 거주구에 온기가 돌아온다.\n복원실로 돌아가 이 기억을 "
                       L"백업할 수 있다.");
                return;
            case Shelter:
                Notify(
                    L"거주구 / 남겨진 메모",
                    L"돌아올 사람이 있어서 난방을 끄지 않았습니다.\n필요하면 잠시 쉬었다 가세요.");
                return;
            case Beacon:
                Notify(L"항로 표지",
                       L"표지등이 조용히 깜박인다. 지도에서 거주구 방향을 확인할 수 있다.");
                return;
            case SolarArray:
                Notify(L"태양광 발전기",
                       L"먼지가 덮인 패널이 별빛 아래 놓여 있다.\n거주구의 작은 불빛도 이 설비에 "
                       L"기대고 있다.");
                return;
            case Dish:
                Notify(L"심우주 통신 접시",
                       L"안테나는 지구 대신 먼 중계 위성을 향하고 있다.\n복귀 신호는 아직 수신되지 "
                       L"않았다.");
                return;
            case Lander:
                Notify(L"착륙대 / 무인 운반선",
                       L"오래된 운반선과 착륙 흔적.\n이곳을 지나간 사람들은 어디로 갔을까.");
                return;
            case Gate:
                Notify(L"문턱 / 외곽 항로",
                       L"이 통로 너머도 걸어서 탐험할 수 있다.\n아직 지도에 없는 곳이다. 통신이 "
                       L"닿는 동안 더 나아가 보자.");
                return;
            default:
                Notify(L"보급함", L"오래된 정비 자재. 아직 누군가 물건을 정리하고 있다.");
                return;
        }
    }
    if (echoFound && Distance(player, {7, -3}) < 2)
    {
        memory |= EchoMemory;
        Notify(L"숨겨진 정원",
               L"수년간 유지된 난방 아래 작은 식물이 살아남았다.\n누군가 떠난 뒤에도, 이곳은 계속 "
               L"따뜻했던 모양이다.");
    }
    else
    {
        Notify(L"항로 복구사", L"조사할 시설이나 기억 칩 가까이에서 E를 누르자.");
    }
}

void Prototype::Talk()
{
    if (Distance(player, companion) > 3)
    {
        Notify(L"통신", L"윤과 너무 멀리 떨어져 있다. 가까이 가서 다시 불러보자.");
        return;
    }
    if (companionSawRepair && !(memory & RelayMemory))
    {
        Notify(L"동료 / 윤",
               L"정말 기억 안 나? 저 중계기, 네가 고쳤어.\n괜찮아. 이름부터 다시 알려줄게. 나는 "
               L"윤이야.");
    }
    else if (deaths > 0)
    {
        Notify(L"동료 / 윤", L"장비는 옆에 있어.\n...이번엔 통신 켜두고 가.");
    }
    else if (companionSawRepair)
    {
        Notify(L"동료 / 윤", L"불 들어온 거 보이지? 네가 한 일이야.\n네 방 난방도 연결해 뒀어.");
    }
    else if (relayOnline)
    {
        Notify(L"동료 / 윤", L"전력이 돌아왔네. 내가 못 본 사이에 무슨 일이 있었어?");
    }
    else
    {
        Notify(L"동료 / 윤",
               L"여기서는 지구가 뜨지 않아. 그래도 별은 잘 보이지.\n먼저 중계기를 살려보자. 내가 "
               L"같이 갈게.");
    }
}

void Prototype::Restore()
{
    // Session-only model: identity/world facts survive; personal knowledge rolls back.
    chips.push_back({player, memory});
    memory = backupMemory;
    ++deaths;
    player = {-1, -.1};
    companion = {.4, 1.2};
    camera = player;
    scan = -1;
    ResetInput();
    Notify(L"복원실 / 신체 재구성",
           L"마지막 백업 시점의 기억으로 복원되었다.\n세상은 그대로다. 윤과 대화하거나 이전 신체의 "
           L"칩을 찾아보자.");
}

void Prototype::Sky(Renderer& r)
{
    for (int y = 0; y < 800; y += 8)
    {
        float t = y / 800.f;
        r.Rect(0,
               static_cast<float>(y),
               1280,
               8,
               {.025f + t * .035f, .035f + t * .065f, .075f + t * .065f});
    }
    for (int i = 18; i > 0; --i)
    {
        float k = i / 18.f;
        r.Ellipse({865, 105}, 320 * k, 56 * k, {.18f, .25f, .40f, .015f}, 64);
        r.Ellipse({698, 150}, 210 * k, 33 * k, {.15f, .46f, .46f, .014f}, 48);
    }
    for (int i = 0; i < 170; ++i)
    {
        unsigned h = Hash(i, 17);
        float x = static_cast<float>(h % 1280), y = 20 + static_cast<float>((h >> 12) % 160);
        float light = .35f + .3f * std::sin(static_cast<float>(elapsed) * .4f + i);
        float size = h % 19 == 0 ? 2.f : 1.f;
        r.Rect(x, y, size, size, {.65f, .81f, .87f, light});
        if (h % 31 == 0)
        {
            r.Line({x - 4, y}, {x + 5, y}, .7f, {.65f, .85f, .95f, .35f});
            r.Line({x, y - 4}, {x, y + 5}, .7f, {.65f, .85f, .95f, .35f});
        }
    }
    // A faint astronomical instrument overlay; no Earth in the far-side sky.
    r.Ring({936, 109}, 44, 44, 1, {.37f, .63f, .7f, .15f});
    r.Ring({936, 109}, 53, 53, 1, {.37f, .63f, .7f, .07f});
    r.Line({874, 109}, {998, 109}, 1, {.37f, .63f, .7f, .1f});
    r.Text(854, 164, L"DEEP FIELD / NO EARTH LINK", 10, {.45f, .64f, .68f, .65f});
    for (int i = 0; i < 20; ++i)
    {
        float x = i * 70.f, ridge = 174 - static_cast<float>(Hash(i, 32) % 36);
        r.Triangle({x - 30, 202}, {x + 38, ridge}, {x + 105, 202}, {.075f, .115f, .15f});
    }
}

void Prototype::Ground(Renderer& r)
{
    for (const auto& pair : chunks)
    {
        for (int i = 0; i < 64; ++i)
        {
            double x = static_cast<double>(pair.first.first * 8 + i % 8),
                   y = static_cast<double>(pair.first.second * 8 + i / 8);
            Point p = Project({x, y});
            if (p.x < -65 || p.x > 1345 || p.y < 185 || p.y > 850)
            {
                continue;
            }
            unsigned hash = pair.second.terrain[i];
            bool pad = x >= -5 && x <= 5 && y >= -4 && y <= 4;
            bool path = std::abs(y) < 1 && std::abs(x) > 5;
            float n = (hash % 17) / 170.f;
            Color color = pad ? Color(.16f + n * .2f, .23f + n * .2f, .27f + n * .2f)
                              : Color(.22f + n * .45f, .245f + n * .44f, .28f + n * .46f);
            if (path)
            {
                color = {.15f, .21f, .25f};
            }
            Point a = {p.x, p.y - 24}, b = {p.x + 48, p.y}, c = {p.x, p.y + 24},
                  d = {p.x - 48, p.y};
            r.Quad(a, b, c, d, color);
            if (pad || path)
            {
                r.Line(a, b, 1, {.26f, .35f, .38f, .55f});
                r.Line(b, c, 1, {.05f, .10f, .14f, .8f});
                r.Line(c, d, 1, {.05f, .10f, .14f, .8f});
                r.Line(d, a, 1, {.26f, .35f, .38f, .35f});
                if (pad && (static_cast<int>(x) == -5 || static_cast<int>(y) == 4))
                {
                    r.Line(d, c, 2, {.62f, .64f, .45f, .7f});
                }
                if (hash % 4 == 0)
                {
                    r.Rect(p.x - 2, p.y - 1, 3, 2, {.34f, .43f, .45f, .65f});
                }
            }
            else
            {
                // Regolith: small stable grains and slanted ridges, rather than grid outlines.
                for (int grain = 0; grain < 8; ++grain)
                {
                    unsigned h = Hash(static_cast<long long>(x) * 11 + grain,
                                      static_cast<long long>(y) * 13);
                    float gx = static_cast<float>(h % 65) - 32,
                          gy = static_cast<float>((h >> 8) % 25) - 12;
                    if (std::abs(gx) / 48 + std::abs(gy) / 24 > .83f)
                    {
                        continue;
                    }
                    r.Rect(p.x + gx,
                           p.y + gy,
                           h % 7 == 0 ? 2.f : 1.f,
                           1,
                           {.54f, .55f, .56f, .15f + (h % 5) * .025f});
                }
                if (hash % 5 == 0)
                {
                    r.Ellipse(
                        {p.x + 5, p.y}, 8 + hash % 13, 3 + hash % 5, {.05f, .08f, .12f, .4f}, 12);
                    r.Line({p.x - 7, p.y + 3}, {p.x + 9, p.y + 5}, 1, {.55f, .57f, .59f, .35f});
                }
            }
        }
    }
    for (const auto& crater : landmarkCraters)
    {
        DrawCrater(r, crater);
    }
    for (const auto& pair : chunks)
    {
        for (const auto& crater : pair.second.craters)
        {
            DrawCrater(r, crater);
        }
    }
    // Wheel tracks lead from the service platform toward the eastern passage.
    for (int i = 0; i < 22; ++i)
    {
        for (int lane = -1; lane <= 1; lane += 2)
        {
            WorldPoint q = {5.5 + i * .24, lane * .14};
            Point a = Project(q), b = Project({q.x + .11, q.y + .12});
            if (a.y > 200)
            {
                r.Line(a, b, 2, {.055f, .07f, .09f, .55f});
            }
        }
    }
    // Power trunk crosses the platform and remains changed after restoration.
    Point a = Project({-2, -1}), b = Project({2, -1}), c = Project({-3, 2});
    r.Line(a, b, 6, {.035f, .07f, .09f});
    r.Line(a, c, 6, {.035f, .07f, .09f});
    Color power = relayOnline ? Glow(Cyan, 1.f) : Color(.32f, .35f, .28f);
    r.Line(a, b, 1.5f, power);
    r.Line(a, c, 1.5f, power);
    for (int j = 0; j < 10; ++j)
    {
        float t = j / 10.f;
        r.Rect(0, 180 + j * 3.f, 1280, 3, {.075f, .115f, .15f, (1 - t) * .75f});
    }
    if (scan >= 0)
    {
        Point p = Project(player);
        float radius = scan * 240;
        r.Ring(p, radius, radius * .5f, 2, {.4f, .95f, .85f, (1 - scan / 2.3f) * .65f});
    }
}

void Prototype::DrawCrater(Renderer& r, const Crater& crater)
{
    Point p = Project(crater.position);
    float rx = 67.88f * crater.radius, ry = 33.94f * crater.radius;
    if (p.x + rx < 0 || p.x - rx > 1280 || p.y - ry < 200 || p.y - ry > 800)
    {
        return;
    }
    // A recessed bowl with an irregular ejecta apron, a shaded inner wall and a lit rim.
    r.Ellipse({p.x + 7, p.y + 5}, rx * 1.1f, ry * 1.08f, {.08f, .1f, .13f, .22f}, 64);
    for (int i = 0; i < 72; ++i)
    {
        float a = 2 * Pi * i / 72, b = 2 * Pi * (i + 1) / 72;
        float irregular = .99f + .045f * std::sin(i * 2.1f + crater.seed % 31);
        float next = .99f + .045f * std::sin((i + 1) * 2.1f + crater.seed % 31);
        Point outerA = {p.x + std::cos(a) * rx * irregular, p.y + std::sin(a) * ry * irregular};
        Point outerB = {p.x + std::cos(b) * rx * next, p.y + std::sin(b) * ry * next};
        Point innerA = {p.x + std::cos(a) * rx * .75f, p.y + std::sin(a) * ry * .75f + 5};
        Point innerB = {p.x + std::cos(b) * rx * .75f, p.y + std::sin(b) * ry * .75f + 5};
        float light = .28f + .13f * (.5f + .5f * std::sin(a - 1));
        r.Quad(outerA, outerB, innerB, innerA, {light, light * 1.025f, light * 1.1f});
    }
    r.Ellipse({p.x, p.y + 5}, rx * .755f, ry * .755f, {.1f, .125f, .16f}, 64);
    r.Ellipse({p.x + rx * .09f, p.y + ry * .14f}, rx * .52f, ry * .49f, {.145f, .165f, .19f}, 56);
    r.Ellipse({p.x + rx * .12f, p.y + ry * .2f}, rx * .3f, ry * .27f, {.18f, .2f, .225f}, 40);
    for (int i = 0; i < 72; ++i)
    {
        float a = 2 * Pi * i / 72, b = 2 * Pi * (i + 1) / 72;
        float light = .35f + .22f * (.5f + .5f * std::sin(a - 1));
        r.Line({p.x + std::cos(a) * rx * .98f, p.y + std::sin(a) * ry * .98f},
               {p.x + std::cos(b) * rx * .98f, p.y + std::sin(b) * ry * .98f},
               2.5f,
               {light, light, light * 1.04f, .85f});
        if (i % 5 == 0)
        {
            r.Line({p.x + std::cos(a) * rx * 1.06f, p.y + std::sin(a) * ry * 1.06f},
                   {p.x + std::cos(a) * rx * 1.18f, p.y + std::sin(a) * ry * 1.18f},
                   1,
                   {.47f, .48f, .51f, .3f});
        }
    }
}

void Prototype::Box(Renderer& r, WorldPoint p, float sx, float sy, float height, Color top)
{
    Point a = Project({p.x - sx, p.y - sy}), b = Project({p.x + sx, p.y - sy});
    Point c = Project({p.x + sx, p.y + sy}), d = Project({p.x - sx, p.y + sy});
    Point at = {a.x, a.y - height}, bt = {b.x, b.y - height}, ct = {c.x, c.y - height},
          dt = {d.x, d.y - height};
    r.Quad(dt, ct, c, d, Shade(top, .55f));
    r.Quad(ct, bt, b, c, Shade(top, .72f));
    r.Quad(at, bt, ct, dt, top);
    r.Line(at, bt, 1, Shade(top, 1.35f));
    r.Line(at, dt, 1, Shade(top, 1.2f));
    r.Line(bt, ct, 1, Shade(top, .95f));
}

void Prototype::Suit(Renderer& r, WorldPoint position, bool isPlayer)
{
    Point p = Project(position);
    Color suit = isPlayer ? Color(.64f, .77f, .79f) : Color(.62f, .43f, .29f);
    float bob = isPlayer && moving ? std::sin(step) * 1.7f : 0;
    r.Ellipse({p.x + 4, p.y + 2}, 17, 7, {0, 0, 0, .35f});
    if (isPlayer)
    {
        r.Ring(p, 19, 9, 1, {.5f, .92f, .9f, .65f});
    }
    float stride = isPlayer && moving ? std::sin(step) * 3 : 0;
    r.Line({p.x - 5, p.y - 14}, {p.x - 6 + stride, p.y - 2}, 6, Shade(suit, .6f));
    r.Line({p.x + 5, p.y - 14}, {p.x + 6 - stride, p.y - 2}, 6, Shade(suit, .55f));
    r.Rect(p.x - 14, p.y - 34 + bob, 7, 20, Shade(suit, .5f));
    r.Rect(p.x - 10, p.y - 35 + bob, 20, 23, suit);
    r.Rect(p.x + 4, p.y - 34 + bob, 6, 21, Shade(suit, .75f));
    r.Line({p.x - 10, p.y - 30 + bob}, {p.x - 14, p.y - 17 + bob}, 6, suit);
    r.Line({p.x + 10, p.y - 30 + bob}, {p.x + 13, p.y - 16 + bob}, 6, Shade(suit, .85f));
    r.Ellipse({p.x, p.y - 43 + bob}, 11, 12, Shade(suit, 1.2f));
    r.Rect(p.x - 8, p.y - 48 + bob, 17, 9, {.035f, .13f, .18f});
    r.Rect(p.x - 6, p.y - 47 + bob, 12, 2, {.48f, .88f, .88f, .8f});
    r.Rect(p.x - 6, p.y - 30 + bob, 4, 7, Glow(isPlayer ? Cyan : Amber, 1.5f));
    r.Line({p.x + 8, p.y - 43 + bob}, {p.x + 13, p.y - 58 + bob}, 1.5f, suit);
    if (!isPlayer)
    {
        r.Text(p.x - 12, p.y - 77, L"윤", 14, Amber);
    }
}

void Prototype::DrawObject(Renderer& r, const Object& object)
{
    Point p = Project(object.position);
    if (p.x < -180 || p.x > 1460 || p.y < 180 || p.y > 950)
    {
        return;
    }
    switch (object.kind)
    {
        case BackupPod:
            // The lamp halo is produced from its emissive pixels by post-processing.
            Box(r, object.position, .56f, .62f, 8, {.26f, .37f, .42f});
            Box(r, object.position, .4f, .45f, 66, {.32f, .44f, .48f});
            r.Rect(p.x - 17, p.y - 70, 29, 47, {.045f, .19f, .23f});
            r.Rect(p.x - 13, p.y - 66, 21, 36, {.16f, .5f, .55f, .7f});
            r.Line({p.x - 21, p.y - 73}, {p.x - 21, p.y - 24}, 3, Glow(Cyan, 4.f));
            r.Rect(p.x - 6, p.y - 59, 5, 21, Glow(Color(.62f, .91f, .85f, .9f), 2.8f));
            r.Text(p.x - 35, p.y - 115, L"01 / 복원실", 14, Cyan);
            break;
        case Relay:
            Box(r, object.position, .46f, .46f, 12, {.23f, .34f, .4f});
            Box(r, object.position, .26f, .26f, 68, {.25f, .37f, .43f});
            r.Rect(p.x - 18, p.y - 65, 36, 22, Ink);
            r.Rect(p.x - 14,
                   p.y - 61,
                   27,
                   12,
                   relayOnline ? Color(.1f, .4f, .4f) : Color(.4f, .24f, .13f));
            r.Line({p.x, p.y - 69}, {p.x, p.y - 117}, 3, {.37f, .49f, .54f});
            r.Line({p.x - 22, p.y - 100}, {p.x + 22, p.y - 111}, 2, {.47f, .57f, .6f});
            r.Ellipse({p.x, p.y - 120}, 3, 3, Glow(relayOnline ? Cyan : Amber, 4.f));
            r.Text(p.x - 39,
                   p.y - 147,
                   relayOnline ? L"02 / 연결됨" : L"02 / 중계기",
                   14,
                   relayOnline ? Cyan : Amber);
            break;
        case Shelter:
            Box(r, object.position, .92f, .72f, 59, {.28f, .35f, .37f});
            Box(r,
                {object.position.x - .2, object.position.y - .15},
                .57f,
                .43f,
                68,
                {.34f, .42f, .43f});
            r.Rect(p.x - 32, p.y - 36, 25, 28, {.85f, .5f, .22f, .95f});
            r.Rect(p.x - 29, p.y - 34, 18, 24, Glow(Amber, 3.6f));
            r.Line({p.x - 20, p.y - 34}, {p.x - 20, p.y - 10}, 2, {.28f, .23f, .2f});
            // No painted pool of light: bloom follows the visible window opening.
            r.Text(p.x - 42, p.y - 107, L"03 / 남은 온기", 14, Amber);
            break;
        case Gate:
            for (int side = -1; side <= 1; side += 2)
            {
                WorldPoint q = {object.position.x, object.position.y + side * .72};
                Box(r, q, .18f, .18f, 106, {.25f, .36f, .42f});
                Point end = Project(q, 102);
                r.Rect(end.x - 2, end.y, 3, 79, {.3f, .7f, .75f, .8f});
            }
            {
                Point a = Project({object.position.x, object.position.y - .72}, 106);
                Point b = Project({object.position.x, object.position.y + .72}, 106);
                r.Line(a, b, 11, {.26f, .38f, .43f});
                r.Line(a, b, 2, Glow(Cyan, 3.f));
            }
            r.Text(p.x - 32, p.y - 149, L"외곽 항로", 14, Muted);
            break;
        case Crate:
            Box(r,
                object.position,
                .42f * object.size,
                .35f * object.size,
                28 * object.size,
                {.35f, .41f, .4f});
            r.Line({p.x - 13, p.y - 20}, {p.x + 8, p.y - 10}, 3, {.68f, .6f, .36f});
            break;
        case Rock:
            r.Ellipse(
                {p.x + 9, p.y + 3}, 25 * object.size, 9 * object.size, {.025f, .045f, .07f, .4f});
            {
                float s = object.size;
                Point a = {p.x - 20 * s, p.y}, b = {p.x - 9 * s, p.y - 23 * s},
                      c = {p.x + 11 * s, p.y - 17 * s};
                Point d = {p.x + 25 * s, p.y - 2 * s}, e = {p.x + 5 * s, p.y + 8 * s};
                r.Triangle(a, b, e, {.4f, .42f, .44f});
                r.Triangle(b, c, e, {.49f, .5f, .51f});
                r.Triangle(c, d, e, {.25f, .28f, .32f});
                r.Line(a, b, 1, {.62f, .62f, .61f});
            }
            break;
        case Beacon:
            Box(r, object.position, .3f, .3f, 14, {.19f, .28f, .34f});
            r.Line(p, {p.x, p.y - 55}, 3, Muted);
            r.Ellipse({p.x, p.y - 57}, 3, 3, Glow(Cyan, 4.f));
            break;
        case SolarArray:
        {
            for (int side = -1; side <= 1; side += 2)
            {
                WorldPoint foot = {object.position.x + side * .62, object.position.y};
                Box(r, foot, .12f, .2f, 26, {.25f, .3f, .34f});
            }
            auto panel = [&](float u, float v)
            {
                return Project(
                    {object.position.x + (u - .5) * 1.9, object.position.y + (v - .5) * 1.25},
                    42 - v * 19);
            };
            r.Quad(panel(0, 0), panel(1, 0), panel(1, 1), panel(0, 1), {.065f, .12f, .2f});
            for (int row = 0; row < 3; ++row)
            {
                for (int column = 0; column < 6; ++column)
                {
                    float u = column / 6.f + .009f, v = row / 3.f + .018f;
                    r.Quad(panel(u, v),
                           panel(u + .148f, v),
                           panel(u + .148f, v + .29f),
                           panel(u, v + .29f),
                           {.11f + column * .009f, .23f + row * .018f, .37f + column * .012f});
                }
            }
            r.Line(panel(0, 0), panel(1, 0), 2, {.57f, .64f, .67f});
            r.Line(panel(1, 0), panel(1, 1), 2, {.36f, .44f, .48f});
            r.Line(panel(1, 1), panel(0, 1), 2, {.36f, .44f, .48f});
            r.Line(panel(0, 1), panel(0, 0), 2, {.57f, .64f, .67f});
            break;
        }
        case Dish:
        {
            Box(r, object.position, .47f, .4f, 12, {.29f, .34f, .38f});
            r.Line({p.x - 16, p.y - 9}, {p.x, p.y - 68}, 5, {.42f, .47f, .5f});
            r.Line({p.x + 16, p.y - 9}, {p.x, p.y - 68}, 5, {.28f, .34f, .4f});
            r.Line({p.x - 9, p.y - 31}, {p.x + 10, p.y - 33}, 2, {.5f, .55f, .59f});
            r.Ellipse({p.x, p.y - 72}, 35, 19, {.43f, .49f, .54f});
            r.Ellipse({p.x - 2, p.y - 76}, 30, 14, {.64f, .68f, .7f});
            r.Ellipse({p.x - 5, p.y - 78}, 21, 9, {.39f, .46f, .53f});
            for (int rib = -2; rib <= 2; ++rib)
            {
                r.Line(
                    {p.x + rib * 13.f, p.y - 72}, {p.x - 6, p.y - 91}, 1, {.78f, .8f, .79f, .7f});
            }
            r.Line({p.x - 6, p.y - 80}, {p.x - 12, p.y - 107}, 2, {.69f, .74f, .77f});
            r.Ellipse({p.x - 12, p.y - 109}, 3, 3, Glow(relayOnline ? Cyan : Amber, 3.f));
            break;
        }
        case Lander:
        {
            Box(r, object.position, .88f, .76f, 4, {.21f, .25f, .29f});
            for (int leg = -1; leg <= 1; leg += 2)
            {
                r.Line({p.x + leg * 15.f, p.y - 33},
                       {p.x + leg * 40.f, p.y + 1},
                       4,
                       {.56f, .53f, .43f});
                r.Rect(p.x + leg * 40.f - 9, p.y, 18, 4, {.36f, .4f, .42f});
            }
            r.Rect(p.x - 23, p.y - 49, 46, 30, {.63f, .61f, .52f});
            r.Ellipse({p.x, p.y - 49}, 23, 10, {.78f, .76f, .65f});
            r.Rect(p.x - 8, p.y - 47, 16, 22, {.17f, .25f, .3f});
            r.Rect(p.x - 5, p.y - 44, 10, 6, Glow(Cyan, 1.8f));
            r.Line({p.x + 16, p.y - 49}, {p.x + 23, p.y - 73}, 2, {.75f, .74f, .65f});
            r.Rect(p.x + 21, p.y - 75, 8, 5, Amber);
            r.Text(p.x - 11, p.y - 25, L"07", 10, Ink);
            break;
        }
        case Echo:
            Box(r, object.position, .75f, .65f, 7, {.23f, .3f, .24f});
            for (int i = 0; i < 7; ++i)
            {
                Point plant = {p.x - 27 + i * 8.f, p.y - 8 + (i % 3) * 3.f};
                r.Line(plant, {plant.x, plant.y - 15 - (i % 3) * 5.f}, 2, {.36f, .55f, .38f});
                r.Ellipse({plant.x - 4, plant.y - 11}, 6, 3, {.4f, .63f, .43f}, 12);
                r.Ellipse({plant.x + 4, plant.y - 18}, 5, 3, {.5f, .7f, .46f}, 12);
            }
            r.Text(p.x - 37, p.y - 60, L"작은 정원", 14, {.67f, .82f, .55f});
            break;
        case Player:
            Suit(r, object.position, true);
            break;
        case Companion:
            Suit(r, object.position, false);
            break;
    }
}

void Prototype::Minimap(Renderer& r)
{
    r.SetTransform(.8f, {258.f, -77.2f});
    const Point center = {1126, 250};
    const float scale = 5.5f;
    const double range = 11;
    // Identical orientation to Project(): north=-Y is upper-right; east=+X is lower-right.
    auto mapPoint = [&](WorldPoint p)
    {
        double x = p.x - player.x, y = p.y - player.y;
        return Point{center.x + static_cast<float>((x - y) * scale),
                     center.y + static_cast<float>((x + y) * scale * .5)};
    };
    r.Rect(1008, 124, 237, 242, {.02f, .035f, .055f, .94f});
    r.Line({1008, 124}, {1245, 124}, 1, {.38f, .56f, .6f, .8f});
    r.Text(1023, 135, L"제07 구역 / 지형", 16, White);
    r.Text(1023, 161, L"북쪽 고정 / 화면 기준", 13, Muted);
    r.Ellipse(center, 91, 48, {.12f, .145f, .17f}, 64);
    for (int line = -3; line <= 3; ++line)
    {
        double offset = line * 2.5;
        double span = std::sqrt(range * range - offset * offset);
        r.Line(mapPoint({player.x + offset, player.y - span}),
               mapPoint({player.x + offset, player.y + span}),
               1,
               {.37f, .43f, .46f, .2f});
        r.Line(mapPoint({player.x - span, player.y + offset}),
               mapPoint({player.x + span, player.y + offset}),
               1,
               {.37f, .43f, .46f, .2f});
    }
    auto craterMarker = [&](const Crater& crater)
    {
        if (Distance(player, crater.position) + crater.radius > range)
        {
            return;
        }
        Point p = mapPoint(crater.position);
        float rx = crater.radius * scale * 1.4142f, ry = rx * .5f;
        r.Ellipse(p, rx, ry, {.045f, .065f, .09f}, 24);
        r.Ring(p, rx, ry, 1, {.55f, .57f, .59f, .8f});
    };
    for (const auto& crater : landmarkCraters)
    {
        craterMarker(crater);
    }
    for (const auto& pair : chunks)
    {
        for (const auto& crater : pair.second.craters)
        {
            craterMarker(crater);
        }
    }
    auto objectMarker = [&](const Object& object)
    {
        if (Distance(player, object.position) > range - .6 || object.kind == Rock)
        {
            return;
        }
        Point p = mapPoint(object.position);
        Color color = object.kind == BackupPod ? Cyan
                      : object.kind == Shelter ? Amber
                                               : Color(.67f, .73f, .75f);
        if (object.kind == Gate)
        {
            r.Ring(p, 4, 3, 1, color);
        }
        else
        {
            r.Rect(p.x - 2, p.y - 2, 4, 4, color);
        }
    };
    for (const auto& object : authored)
    {
        objectMarker(object);
    }
    for (const auto& pair : chunks)
    {
        for (const auto& object : pair.second.objects)
        {
            objectMarker(object);
        }
    }
    if (echoFound && Distance(player, {7, -3}) < range)
    {
        Point p = mapPoint({7, -3});
        r.Ellipse(p, 3, 2, {.6f, .85f, .5f}, 12);
    }
    if (Distance(player, companion) < range)
    {
        Point p = mapPoint(companion);
        r.Ellipse(p, 2.5f, 2.5f, Amber, 12);
    }
    for (const auto& chip : chips)
    {
        if (Distance(player, chip.position) < range)
        {
            Point p = mapPoint(chip.position);
            r.Rect(p.x - 2, p.y - 2, 4, 4, {.8f, .65f, .96f});
        }
    }
    // Compass points are projected from the same world axes as buildings and movement.
    const WorldPoint directions[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    const wchar_t* labels[] = {L"N 북", L"E 동", L"S 남", L"W 서"};
    r.Ring(center, 93, 47, 1, {.4f, .54f, .57f, .6f});
    for (int i = 0; i < 4; ++i)
    {
        Point tip = mapPoint({player.x + directions[i].x * 12, player.y + directions[i].y * 12});
        Point inner =
            mapPoint({player.x + directions[i].x * 10.8, player.y + directions[i].y * 10.8});
        Color color = i == 0 ? Color(1, .49f, .38f) : Muted;
        r.Line(inner, tip, 2, color);
        float x = tip.x + (directions[i].x - directions[i].y > 0 ? 4 : -30);
        r.Text(x, tip.y - 8, labels[i], 14, color);
        if (i == 0)
        {
            r.Triangle(tip, {tip.x - 7, tip.y + 1}, {tip.x - 3, tip.y + 7}, color);
        }
    }
    float dx = static_cast<float>(heading.x - heading.y),
          dy = static_cast<float>((heading.x + heading.y) * .5);
    float length = std::sqrt(dx * dx + dy * dy);
    dx /= length;
    dy /= length;
    r.Ellipse(center, 6, 6, {.025f, .06f, .08f, .9f}, 16);
    r.Triangle({center.x + dx * 8, center.y + dy * 8},
               {center.x - dx * 4 - dy * 4, center.y - dy * 4 + dx * 4},
               {center.x - dx * 4 + dy * 4, center.y - dy * 4 - dx * 4},
               Cyan);
    double bearing = std::atan2(heading.x, -heading.y) * 180 / 3.141592653589793;
    if (bearing < 0)
    {
        bearing += 360;
    }
    int degrees = static_cast<int>(std::round(bearing)) % 360;
    std::wstring formatted = std::to_wstring(degrees);
    while (formatted.size() < 3)
    {
        formatted = L"0" + formatted;
    }
    r.Text(1023, 308, L"진행 방위 " + formatted + L"°  /  N = 000°", 14, Cyan);
    r.Text(1023, 331, L"○ 지형   ■ 시설   ▲ 나", 13, Muted);
    // Point home when the hub has moved off the local chart.
    if (Distance(player, {0, 0}) > range)
    {
        Point home = mapPoint({0, 0});
        float x = home.x - center.x, y = home.y - center.y;
        float norm = std::sqrt(x * x / (82 * 82) + y * y / (41 * 41));
        Point edge = {center.x + x / norm, center.y + y / norm};
        r.Ellipse(edge, 3, 3, Amber, 12);
    }
    r.SetTransform();
}

void Prototype::Hud(Renderer& r)
{
    // Helmet telemetry: small corner modules, no permanent full-width panels.
    r.Rect(22, 20, 2, 38, {.38f, .86f, .88f, .85f});
    r.Text(34, 17, L"월음", 24, White);
    r.Text(95, 23, L"제07 거주구  /  달 뒷면", 12, Muted);
    r.Text(35,
           49,
           relayOnline ? L"● 항로 연결됨" : L"● 외부 중계기 오프라인",
           11,
           relayOnline ? Cyan : Amber);
    r.Text(35,
           76,
           !relayOnline ? L"중계기를 조사하세요  [E]"
           : !echoFound ? L"동쪽 외곽의 열원을 탐색하세요  [SPACE]"
                        : L"외곽 항로 탐험",
           12,
           White);
    Minimap(r);

    Point pp = Project(player);
    bool nearby = false;
    for (const auto& object : authored)
    {
        if (Distance(player, object.position) < 1.8)
        {
            nearby = true;
        }
    }
    for (const auto& pair : chunks)
    {
        for (const auto& object : pair.second.objects)
        {
            if (object.kind != Rock && Distance(player, object.position) < 1.8)
            {
                nearby = true;
            }
        }
    }
    for (const auto& chip : chips)
    {
        if (Distance(player, chip.position) < 1.5)
        {
            nearby = true;
        }
    }
    if (echoFound && Distance(player, {7, -3}) < 2)
    {
        nearby = true;
    }
    if (nearby)
    {
        r.Rect(pp.x - 38, pp.y + 22, 76, 23, {.015f, .05f, .07f, .72f});
        r.Text(pp.x - 30, pp.y + 24, L"E  상호작용", 11, Cyan);
    }
    if (messageTime > 0)
    {
        float alpha = (std::min)(1.f, messageTime / 1.f);
        r.Rect(244, 666, 792, 94, {.012f, .025f, .038f, .84f * alpha});
        Color accent = speaker.find(L"윤") != std::wstring::npos ? Amber : Cyan;
        accent.a = alpha;
        r.Rect(244, 666, 2, 94, accent);
        r.Text(260, 674, speaker, 12, accent);
        r.Text(260, 697, message, 13, {White.r, White.g, White.b, alpha}, 756);
    }
    r.Text(24,
           775,
           L"신체 " + std::to_wstring(deaths + 1) + L"  /  기억 " + std::to_wstring(Count(memory)) +
               L"  /  백업 " + std::to_wstring(Count(backupMemory)),
           11,
           Muted);
    r.Text(1056, 775, L"F1 도움말   TAB HUD", 11, Muted);
    if (showHelp)
    {
        r.Rect(26, 116, 374, 298, {.013f, .028f, .043f, .94f});
        r.Line({26, 116}, {400, 116}, 1, Cyan);
        r.Text(42, 129, L"헬멧 인터페이스 / 조작", 16, White);
        r.Text(
            42,
            161,
            L"WASD / 방향키  이동    R 유지  빠르게\nE  조사    F  동료 대화    C  대기\nSPACE  "
            L"스캔    K  복원    H  거주구 귀환\n\nF2  후처리 비교    [ / ]  노출 조절\nF3  비넷   "
            L" F4  가장자리 흐림\nF5  블룸    F6  효과 기본값\nTAB  HUD 숨김    ESC  종료",
            12,
            Muted,
            343);
        const auto& effects = r.Effects();
        int exposure = static_cast<int>(effects.exposure * 100 + .5f);
        r.Text(42,
               370,
               r.EffectsAvailable() ? (effects.enabled ? L"효과 켜짐" : L"효과 꺼짐 / 비교")
                                    : L"효과 사용 불가",
               12,
               Cyan);
        r.Text(227, 370, L"노출 " + std::to_wstring(exposure) + L"%", 12, Cyan);
    }
}

void Prototype::Render(Renderer& r)
{
    r.Begin(Ink);
    Sky(r);
    Ground(r);
    std::vector<Object> objects = authored;
    for (const auto& pair : chunks)
    {
        objects.insert(objects.end(), pair.second.objects.begin(), pair.second.objects.end());
    }
    if (echoFound)
    {
        objects.push_back({{7, -3}, Echo, 1});
    }
    for (const auto& chip : chips)
    {
        Point p = Project(chip.position);
        if (p.y > 190 && p.y < 790 && p.x > 0 && p.x < 1280)
        {
            r.Ring(p, 22, 11, 1.5f, {.76f, .61f, .93f, .8f});
            r.Quad({p.x, p.y - 8},
                   {p.x + 6, p.y - 3},
                   {p.x, p.y + 2},
                   {p.x - 6, p.y - 3},
                   {.76f, .61f, .93f});
        }
    }
    objects.push_back({player, Player, 1});
    objects.push_back({companion, Companion, 1});
    std::stable_sort(objects.begin(),
                     objects.end(),
                     [](const Object& a, const Object& b)
                     {
                         return a.position.x + a.position.y < b.position.x + b.position.y;
                     });
    for (const auto& object : objects)
    {
        DrawObject(r, object);
    }
    r.BeginOverlay();
    if (showHud)
    {
        Hud(r);
    }
    r.End();
}
