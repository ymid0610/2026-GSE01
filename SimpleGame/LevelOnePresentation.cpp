#include "stdafx.h"
#include "LevelOne.h"
#include <algorithm>
#include <cmath>
using namespace LevelVisuals;

Point LevelOne::Project(Position position, float height) const
{
    return ActorRenderContext::ProjectAt(position, camera, height);
}

void LevelOne::DrawBackground(Renderer& renderer)
{
    // Small cold stars remain visible beyond the edges of this first landing sector.
    for (unsigned i = 0; i < 110; ++i)
    {
        const unsigned hash = (i * 7919u + seed) * 1664525u + 1013904223u;
        const float x = static_cast<float>(hash % 1280);
        const float y = static_cast<float>((hash / 1280) % 800);
        renderer.Rect(x, y, i % 9 == 0 ? 2.f : 1.f, 1, {.35f, .48f, .52f});
    }
}

void LevelOne::DrawGroundMarks(Renderer& renderer)
{
    const Point base = Project(camp);
    renderer.Ring(base, 150, 75, 2, {.36f, .61f, .57f, .4f});
    const Point bossFloor = Project(arena);
    renderer.Ring(bossFloor, 230, 115, 3, {.55f, .38f, .26f, .6f});
    renderer.Ring(bossFloor, 210, 105, 1, {.4f, .34f, .26f, .5f});
    if (bossWindup > 0 && bossAwake && scene.Find<Enemy>(bossId))
    {
        const Point aim = Project(bossAim);
        const float pulse = .5f + .3f * std::sin(time * 18);
        if (bossPattern % 2 == 0)
        {
            const Enemy& boss = *scene.Find<Enemy>(bossId);
            const Position delta =
                Normalize({bossAim.x - boss.WorldPosition().x, bossAim.y - boss.WorldPosition().y});
            const float angle = std::atan2(delta.y, delta.x);
            for (int i = -1; i <= 1; ++i)
            {
                const Position end = {boss.WorldPosition().x + std::cos(angle + i * .2f) * 12.f,
                                      boss.WorldPosition().y + std::sin(angle + i * .2f) * 12.f};
                renderer.Line(
                    Project(boss.WorldPosition()), Project(end), 3, {.92f, .24f, .17f, pulse});
            }
        }
        else
        {
            renderer.Ellipse(aim, 102, 51, {.8f, .18f, .12f, .15f});
            renderer.Ring(aim, 102, 51, 3, {.95f, .3f, .18f, pulse});
            renderer.Line({aim.x - 9, aim.y}, {aim.x + 9, aim.y}, 2, Red);
            renderer.Line({aim.x, aim.y - 5}, {aim.x, aim.y + 5}, 2, Red);
        }
    }
}

void LevelOne::DrawMap(Renderer& renderer)
{
    const float left = 1070;
    const float top = 23;
    renderer.Rect(left - 12, top - 10, 208, 168, {.025f, .045f, .055f, .92f});
    renderer.Text(left, top, L"SECTOR 01", 13, Cream);
    const auto map = [&](Position position) -> Point
    {
        return {left + 92 + (position.x - position.y) * 2.f,
                top + 31 + (position.x + position.y) * 1.f};
    };
    for (int y = 0; y < Size; ++y)
    {
        for (int x = 0; x < Size; ++x)
        {
            const Point p = map({static_cast<float>(x), static_cast<float>(y)});
            renderer.Rect(p.x,
                          p.y,
                          2,
                          2,
                          tiles[Index(x, y)].blocked ? Color(.12f, .18f, .20f)
                                                     : Color(.30f, .38f, .39f));
        }
    }
    const Point home = map(camp);
    const Point boss = map(arena);
    const Point self = map(playerActor->WorldPosition());
    renderer.Rect(home.x - 3, home.y - 3, 6, 6, Teal);
    if (!complete)
    {
        renderer.Rect(boss.x - 3, boss.y - 3, 6, 6, Gold);
    }
    renderer.Rect(self.x - 2, self.y - 2, 5, 5, Cream);
    const Point center = {left + 164, top + 23};
    renderer.Line({center.x - 11, center.y + 6}, {center.x + 10, center.y - 6}, 1, Cream);
    renderer.Triangle({center.x + 10, center.y - 6},
                      {center.x + 3, center.y - 5},
                      {center.x + 7, center.y},
                      Teal);
    renderer.Text(center.x + 9, center.y - 20, L"N", 11, Teal);
    renderer.Text(left, top + 127, L"청록: 복원실   황색: 코어", 11, Muted);
    renderer.Text(left, top + 144, L"SEED " + std::to_wstring(seed), 10, Muted);
}

void LevelOne::DrawHud(Renderer& renderer)
{
    const auto bar = [&](float x, float y, float width, float value, float maximum, Color color)
    {
        renderer.Rect(x, y, width, 5, {.08f, .12f, .14f});
        renderer.Rect(x, y, width * (std::max)(0.f, (std::min)(1.f, value / maximum)), 5, color);
    };
    if (showHud)
    {
        renderer.Rect(18, 16, 255, 140, {.025f, .045f, .055f, .9f});
        renderer.Text(32, 25, L"월음 / 생존 등급 " + std::to_wstring(level), 17, Cream);
        const wchar_t* names[] = {L"체력", L"산소", L"허기"};
        const float values[] = {playerActor->health, playerActor->oxygen, playerActor->hunger};
        const Color colors[] = {Red, Teal, Gold};
        for (int i = 0; i < 3; ++i)
        {
            const float y = 56.f + i * 24.f;
            renderer.Text(32, y - 3, names[i], 12, Muted);
            bar(73, y + 3, 124, values[i], i == 0 ? playerActor->stats.maxHealth : 100, colors[i]);
            renderer.Text(
                208, y - 3, std::to_wstring(static_cast<int>(std::ceil(values[i]))), 12, colors[i]);
        }
        bar(32,
            137,
            222,
            static_cast<float>(experience),
            static_cast<float>(LevelBalance::RequiredExperience(level)),
            Teal);
        DrawMap(renderer);
        renderer.Rect(18, 728, 810, 55, {.025f, .045f, .055f, .88f});
        renderer.Text(32,
                      738,
                      L"WASD 이동   R 달리기   Q 채집   E 줍기 / 백업   1 의료   2 식량   3 산소",
                      13,
                      Cream);
        renderer.Text(32,
                      759,
                      std::wstring(L"SPACE 자동 사격 ") + (autoFire ? L"ON" : L"OFF") +
                          L"   I 가방   F1 도움말   TAB HUD   N 새 구역",
                      12,
                      Muted);
        renderer.Text(32,
                      167,
                      complete       ? L"목표 완료 / 수호기 코어 회수"
                      : bossDefeated ? L"목표 / 쓰러진 수호기의 코어를 E로 회수"
                                     : L"목표 / 채집 · 성장 후 북쪽 수호기 처치",
                      13,
                      complete ? Teal : Cream);
        if (bossAwake && scene.Find<Enemy>(bossId) != nullptr)
        {
            const Enemy& boss = *scene.Find<Enemy>(bossId);
            renderer.Rect(428, 20, 410, 56, {.055f, .035f, .03f, .94f});
            renderer.Text(445,
                          29,
                          boss.health < boss.maxHealth * .5f ? L"채굴장 수호기 / 과부하"
                                                             : L"채굴장 수호기",
                          16,
                          Gold);
            bar(445, 58, 375, boss.health, boss.maxHealth, Red);
        }
    }
    if (messageTime > 0)
    {
        renderer.Rect(330, 639, 620, 69, {.025f, .045f, .055f, .94f});
        renderer.Text(348, 650, message, 14, Cream, 585);
    }
    if (playerActor->oxygen < 20)
    {
        renderer.Text(495, 104, L"저산소 / 산소 보충 필요", 17, Red);
        renderer.Rect(0, 0, 12, 800, {.5f, .1f, .08f, .25f});
        renderer.Rect(1268, 0, 12, 800, {.5f, .1f, .08f, .25f});
    }
    if (showInventory || showHelp)
    {
        renderer.Rect(0, 0, 1280, 800, {.015f, .025f, .03f, .65f});
        renderer.Rect(320, 170, 640, 430, {.045f, .075f, .085f, .98f});
        renderer.Text(346,
                      194,
                      showHelp ? L"제01 구역 / 현장 매뉴얼" : L"회수 물자 / 조합 재료 보관함",
                      22,
                      Cream);
        renderer.Text(346, 229, L"일시 정지 중", 12, Teal);
        if (showHelp)
        {
            renderer.Text(
                346,
                264,
                L"WASD / 방향키: 화면 방향 이동   R: 달리기\nQ 누르기: 가까운 광물 · 잔해 · 식물 "
                L"채집\nE: 주변 물자 줍기 / 복원실에서 기억 백업\n사거리와 시야 안의 적에게 자동 "
                L"조준 · 사격\nSPACE: 자동 사격 전환   1 / 2 / 3: 의료 / 식량 / 산소\n처치 · "
                L"채집으로 경험치 획득. 등급 상승 시 능력치 증가\n북쪽 채굴장 보스 처치 → 코어를 "
                L"E로 회수하면 완료\n사망 시 재료를 떨어뜨립니다. ENTER: 복원실에서 복원\nF7: "
                L"후처리 비교   F2~F6: "
                L"후처리 설정   [ / ]: 노출   F1: 닫기",
                16,
                Cream,
                585);
        }
        else
        {
            for (int i = 0; i < static_cast<int>(Material::Count); ++i)
            {
                const float x = i < 4 ? 346.f : 648.f;
                const float y = 266.f + (i % 4) * 37.f;
                renderer.Text(x,
                              y,
                              std::wstring(MaterialName(static_cast<Material>(i))) + L"  " +
                                  std::to_wstring(inventory[i]),
                              17,
                              i == 7 ? Gold : Cream);
            }
            renderer.Text(
                346,
                435,
                L"공격력 " + std::to_wstring(static_cast<int>(playerActor->stats.damage)) +
                    L"   사거리 " + std::to_wstring(playerActor->stats.range).substr(0, 4) +
                    L"   발사 간격 " +
                    std::to_wstring(playerActor->stats.shotInterval).substr(0, 4) + L"초",
                15,
                Teal);
            renderer.Text(346,
                          470,
                          L"경험치 " + std::to_wstring(experience) + L" / " +
                              std::to_wstring(LevelBalance::RequiredExperience(level)) +
                              L"   보관 스킬 포인트 " + std::to_wstring(skillPoints),
                          15,
                          Cream);
            renderer.Text(346,
                          505,
                          L"기억 기록 " + std::to_wstring(memory) + L" / 백업 " +
                              std::to_wstring(backupMemory) + L"   복원 횟수 " +
                              std::to_wstring(deaths),
                          14,
                          Muted);
            renderer.Text(346, 548, L"조합 · 스킬 트리는 추후 확장됩니다. I: 닫기", 14, Muted);
        }
    }
    if (dead)
    {
        renderer.Rect(0, 0, 1280, 800, {.025f, .015f, .02f, .8f});
        renderer.Text(440, 290, L"생체 신호 소실", 34, Cream);
        renderer.Text(390,
                      355,
                      L"마지막 백업 이후의 기억을 잃었습니다.\n재료는 사망 지점에 남습니다. 등급과 "
                      L"소모품은 유지됩니다.\n\nENTER / 복원실에서 다시 깨어나기",
                      18,
                      Muted,
                      520);
    }
}

void LevelOne::DrawInteractionHints(Renderer& renderer)
{
    if (Distance(playerActor->WorldPosition(), camp) < 4)
    {
        const Point p = Project(camp, 95);
        renderer.Text(p.x - 75, p.y, L"복원실 / 산소 · 체력 회복", 12, Teal);
    }
    const Drop* nearby = nullptr;
    float pickupDistance = LevelBalance::PickupRange;
    for (const Drop& drop : scene.Query<Drop>(*dropGroup))
    {
        const float distance = Distance(playerActor->WorldPosition(), drop.WorldPosition());
        if (distance <= pickupDistance &&
            ClearShot(playerActor->WorldPosition(), drop.WorldPosition()))
        {
            nearby = &drop;
            pickupDistance = distance;
        }
    }
    if (nearby && !dead && !showInventory && !showHelp)
    {
        const Point p = Project(playerActor->WorldPosition(), 72);
        renderer.Text(p.x - 70,
                      p.y,
                      std::wstring(L"[E] ") + MaterialName(nearby->material) + L" 외 주변 물자",
                      12,
                      Cream);
    }
    const Node* nearbyNode = nullptr;
    float harvestDistance = LevelBalance::HarvestRange;
    for (const Node& node : scene.Query<Node>(*resourceGroup))
    {
        const float distance = Distance(playerActor->WorldPosition(), node.WorldPosition());
        const Position direction =
            Normalize({node.WorldPosition().x - playerActor->WorldPosition().x,
                       node.WorldPosition().y - playerActor->WorldPosition().y});
        const Position approach = {node.WorldPosition().x - direction.x * .8f,
                                   node.WorldPosition().y - direction.y * .8f};
        if (node.health > 0 && distance < harvestDistance &&
            (distance < .8f || ClearShot(playerActor->WorldPosition(), approach)))
        {
            nearbyNode = &node;
            harvestDistance = distance;
        }
    }
    if (nearbyNode && !nearby && !dead && !showInventory && !showHelp)
    {
        static const wchar_t* nodeNames[] = {L"월석 광맥", L"기계 잔해", L"배양 식물", L"달 암석"};
        const Point p = Project(nearbyNode->WorldPosition(), 52);
        renderer.Text(p.x - 42,
                      p.y,
                      std::wstring(L"[Q] ") + nodeNames[static_cast<int>(nearbyNode->kind)],
                      12,
                      Cream);
        renderer.Text(
            p.x - 27, p.y + 17, L"내구도 " + std::to_wstring(nearbyNode->health), 10, Muted);
    }
}

void LevelOne::DrawTarget(Renderer& renderer)
{
    const Enemy* target = scene.Find<Enemy>(targetId);
    if (target && target->health > 0)
    {
        const Point p = Project(target->WorldPosition());
        renderer.Ring(p, 20, 10, 1, {.8f, .65f, .3f, .7f});
    }
}
