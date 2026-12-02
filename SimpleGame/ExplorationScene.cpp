#include "stdafx.h"
#include "ExplorationScene.h"
#include "GameInput.h"
#include "FaunaCatalog.h"
#include <algorithm>
#include <cmath>
#include "CharacterFacing.h"

namespace
{
    const Color Panel(.018f, .025f, .04f, .94f);
    const Color Teal(.3f, .95f, .76f);
    const Color Red(1.f, .35f, .3f);
    const Color Gold(1.f, .76f, .3f);

    std::wstring LifeLabel(const Character& c)
    {
        if (c.life == LifeState::Dead)
        {
            return L"사망";
        }
        if (c.life == LifeState::Downed)
        {
            return L"기절 / 남은 시간 " + std::to_wstring(static_cast<int>(c.bleedRemaining));
        }
        return c.activity;
    }
}

ExplorationScene::ExplorationScene()
{
    camera.Follow(game.Controlled()->position);
}

void ExplorationScene::Update(double dt)
{
    if (inventoryOpen || galleryOpen)
    {
        return;
    } // 인벤토리 확인 중에는 치료·치명 타이머도 함께 멈춘다.
    const double x = double(keys['d'] || arrows[2]) - double(keys['a'] || arrows[0]);
    const double y = double(keys['s'] || arrows[3]) - double(keys['w'] || arrows[1]);
    game.Update(dt, {x + y, y - x});
    if (inspected.kind == InspectedKind::Character && game.FindCorpse(inspected.id))
    {
        inspected.kind = InspectedKind::Corpse;
    }
    if (!ObjectInspector::IsVisible(game, inspected))
    {
        inspected = {};
    }
    if (const auto* actor = game.Controlled())
    {
        camera.Follow(actor->position);
    }
}

void ExplorationScene::Render(Renderer& renderer)
{
    if (galleryOpen)
    {
        RenderGallery(renderer);
        return;
    }
    RenderWorld(renderer);
    renderer.BeginOverlay();
    RenderCharacterHud(renderer);
    RenderHud(renderer);
    RenderPortraits(renderer);
    RenderInspector(renderer);
    renderer.End();
}

void ExplorationScene::RenderWorld(Renderer& renderer)
{
    renderer.Begin({.025f, .04f, .055f});
    models.Begin(camera, nightView ? .65f : 0.f);
    for (const auto& entry : game.World().Chunks())
    {
        RenderChunk(entry.second);
    }
    for (const auto& c : game.Characters())
    {
        // 같은 외형에 정적 기절 자세를 적용한다. 사망 외형은 아래 시체 목록에서 표시한다.
        if (!c.discovered || !c.Alive() || !game.IsPositionVisible(c.position))
        {
            continue;
        }
        const auto screen = camera.Project(c.position);
        if (screen.x < -180 || screen.x > 1460 || screen.y < -180 || screen.y > 1000)
        {
            continue;
        }
        if (c.visualPrefab >= 0)
        {
            models.AddPrefab(c.visualPrefab, c.position, .02f, 1, c.heading, false, !c.Conscious());
        }
        else
        {
            const int equipment = c.patient >= 0                                   ? 22
                                  : c.activity.find(L"나무") != std::wstring::npos ? 3
                                  : c.activity.find(L"광물") != std::wstring::npos ? 16
                                  : c.slot == 1                                    ? 11
                                                                                   : 8;
            models.AddResident(
                c.appearance, c.position, .02f, c.heading, !c.Conscious(), equipment);
        }
    }
    for (const auto& corpse : game.Corpses())
    {
        if (!game.IsPositionVisible(corpse.position))
        {
            continue;
        }
        const auto p = camera.Project(corpse.position);
        if (p.x < -200 || p.x > 1480 || p.y < -200 || p.y > 1000)
        {
            continue;
        }
        if (corpse.visualPrefab >= 0)
        {
            models.AddPrefab(
                corpse.visualPrefab, corpse.position, .02f, 1, corpse.heading, false, true);
        }
        else
        {
            models.AddResident(corpse.appearance, corpse.position, .02f, corpse.heading, true, -1);
        }
    }
    for (const auto& drop : game.Drops())
    {
        if (!game.IsPositionVisible(drop.position))
        {
            continue;
        }
        const int item = drop.kind == ItemKind::Food ? 0 : drop.label == L"목재" ? 6 : 7;
        models.Add(BlenderAssets::ITEM + item, drop.position, .03f, 1, 1, 1);
    }
    for (const auto& bullet : game.Projectiles())
    {
        if (!game.IsPositionVisible(bullet.position))
        {
            continue;
        }
        models.Add(BlenderAssets::PROJECTILE + 1,
                   bullet.position,
                   .9f,
                   1.5f,
                   1.5f,
                   2.5f,
                   {},
                   CharacterFacing::Yaw(bullet.direction));
    }
    models.Draw();
    for (const auto& bullet : game.Projectiles())
    {
        if (!game.IsPositionVisible(bullet.position))
        {
            continue;
        }
        const auto p = camera.Project(bullet.position, .9);
        const WorldPosition tail{bullet.position.x - bullet.direction.x * .65,
                                 bullet.position.y - bullet.direction.y * .65};
        const auto q = camera.Project(tail, .9);
        renderer.Line(
            {float(q.x), float(q.y)}, {float(p.x), float(p.y)}, 2.5f, {1.f, .75f, .3f, .95f, 5.f});
    }
}

void ExplorationScene::RenderChunk(const WorldChunk& chunk)
{
    const auto region = static_cast<BlenderModels::Region>(chunk.theme);
    models.AddGround(region, {double(chunk.x) * 16, double(chunk.y) * 16}, WorldChunk::Size);
    for (std::size_t i = 0; i < chunk.prefabs.size(); ++i)
    {
        const auto& prefab = chunk.prefabs[i];
        if (prefab.index >= 24 && !game.IsPositionVisible(prefab.position))
        {
            continue;
        }
        const auto screen = camera.Project(prefab.position);
        if (screen.x > -400 && screen.x < 1680 && screen.y > -100 && screen.y < 1300)
        {
            const ResourceKey key{chunk.x, chunk.y, static_cast<int>(i)};
            models.AddPrefab(prefab.index,
                             prefab.position,
                             .02f,
                             1,
                             prefab.angle,
                             prefab.index >= 24 || game.BuildingInteriorVisible(key),
                             false,
                             game.DoorOpen(key));
        }
    }
    for (std::size_t i = 0; i < chunk.props.size(); ++i)
    {
        const auto& prop = chunk.props[i];
        if (!game.IsPositionVisible(prop.position))
        {
            continue;
        }
        if (prop.kind != PropKind::Grass &&
            game.ResourceHealth({chunk.x, chunk.y, static_cast<int>(i)}) <= 0)
        {
            continue;
        }
        const auto screen = camera.Project(prop.position);
        if (screen.x < -180 || screen.x > IsometricCamera::CanvasWidth + 180 || screen.y < -180 ||
            screen.y > IsometricCamera::CanvasHeight + 200)
        {
            continue;
        }
        const auto scenery = prop.kind == PropKind::Tree   ? BlenderModels::Scenery::Canopy
                             : prop.kind == PropKind::Rock ? BlenderModels::Scenery::Boulder
                                                           : BlenderModels::Scenery::Grass;
        models.Add(BlenderModels::Environment(region, scenery),
                   prop.position,
                   0,
                   prop.scale,
                   prop.scale,
                   prop.scale,
                   {},
                   prop.angle);
    }
}

void ExplorationScene::RenderCharacterHud(Renderer& r)
{
    if (const auto* actor = game.Controlled(); actor && actor->Conscious())
    {
        // 원형 사거리를 등각 투영하면 타원이 된다. 전투와 동일한 월드 단위를 사용한다.
        const auto center = camera.Project(actor->position);
        const float radius = static_cast<float>(actor->attackRange) * 1.41421356f;
        r.Ellipse({float(center.x), float(center.y)},
                  radius * IsometricCamera::HorizontalScale,
                  radius * IsometricCamera::DepthScale,
                  1.5f,
                  {.3f, .95f, .76f, .5f});
    }
    for (const auto& c : game.Characters())
    {
        if (!c.discovered || !c.Alive() || !game.IsPositionVisible(c.position))
        {
            continue;
        }
        const auto point = camera.Project(c.position, c.Conscious() ? 2.1 : .25);
        const float x = static_cast<float>(point.x), y = static_cast<float>(point.y);
        if (x < -100 || x > 1380 || y < -100 || y > 900)
        {
            continue;
        }
        const Color tint = c.allegiance == Allegiance::Enemy ? Red
                           : c.life == LifeState::Downed     ? Gold
                                                             : Teal;
        if (!c.Conscious())
        {
            r.Rect(x - 6, y - 2, 12, 4, tint);
            r.Rect(x - 2, y - 6, 4, 12, tint);
            r.Text(x + 10, y - 10, c.name + L" / " + LifeLabel(c), 13, tint);
            continue;
        }
        r.Rect(x - 23, y, 46, 5, Panel);
        r.Rect(x - 23,
               y,
               46 * static_cast<float>(c.hp / c.maximumHp),
               5,
               c.hurtFlash > 0 ? Red : tint);
        if (c.allegiance != Allegiance::Enemy)
        {
            r.Text(x - 30, y - 20, c.name, 13, {});
            if (c.patient >= 0)
            {
                r.Rect(x - 23, y + 7, 46 * static_cast<float>(c.treatment / 2.3), 3, Gold);
            }
        }
        if (c.id == game.Party().ControlledId() || c.attackFlash > 0)
        {
            const auto feet = camera.Project(c.position);
            r.Rect(static_cast<float>(feet.x) - 15,
                   static_cast<float>(feet.y) + 2,
                   30,
                   3,
                   c.attackFlash > 0 ? Gold : Teal);
        }
    }
    for (const auto& corpse : game.Corpses())
    {
        // 3D 시체 위에 수색 여부를 UI로 표시한다.
        if (!game.IsPositionVisible(corpse.position))
        {
            continue;
        }
        const auto point = camera.Project(corpse.position, .1);
        if (point.x < -80 || point.x > 1360 || point.y < -30 || point.y > 830)
        {
            continue;
        }
        const float x = static_cast<float>(point.x), y = static_cast<float>(point.y);
        const Color tint = corpse.loot.Total() > 0 ? Gold : Color(.55f, .57f, .6f);
        r.Rect(x - 18, y - 5, 36, 10, {.24f, .1f, .09f, .95f});
        r.Text(x + 22,
               y - 13,
               corpse.name + L" 시체 / " + (corpse.loot.Total() > 0 ? L"수색 가능" : L"수색 완료"),
               13,
               tint);
    }
    for (const auto& drop : game.Drops())
    {
        // 모델이 없는 아이템은 간단한 UI 표지만 표시한다. 수집·잔량은 게임 세션이 관리한다.
        if (!game.IsPositionVisible(drop.position))
        {
            continue;
        }
        const auto p = camera.Project(drop.position, .15);
        r.Rect(static_cast<float>(p.x) - 4,
               static_cast<float>(p.y) - 4,
               8,
               8,
               drop.kind == ItemKind::Food ? Teal : Gold);
        r.Text(static_cast<float>(p.x) + 6,
               static_cast<float>(p.y) - 12,
               drop.label + L" x" + std::to_wstring(drop.amount),
               12,
               Gold);
    }
    for (const auto& resource : game.Resources())
    {
        const double hp = game.ResourceHealth(resource.key);
        if (hp <= 0 || hp >= 3 || !game.IsPositionVisible(resource.position))
        {
            continue;
        }
        const auto p = camera.Project(resource.position, 1);
        r.Rect(static_cast<float>(p.x) - 15, static_cast<float>(p.y), 30, 4, Panel);
        r.Rect(static_cast<float>(p.x) - 15,
               static_cast<float>(p.y),
               10 * static_cast<float>(hp),
               4,
               Gold);
    }
}

void ExplorationScene::RenderHud(Renderer& r)
{
    for (int slot = 0; slot < PartyController::MaximumSlots; ++slot)
    {
        const float x = 16 + slot * 102.f;
        const Character* member = nullptr;
        for (const auto& c : game.Characters())
        {
            if (c.slot == slot && c.discovered)
            {
                member = &c;
                break;
            }
        }
        const bool selected = member && member->id == game.Party().ControlledId();
        const Color accent = !member                   ? Color(.3f, .37f, .42f)
                             : !member->Alive()        ? Red
                             : member->controlUnlocked ? Teal
                                                       : Gold;
        r.Rect(x, 16, 96, 138, selected ? Color(.06f, .19f, .19f, .96f) : Panel);
        r.Rect(x, 16, 96, selected ? 3.f : 1.f, accent);
        r.Rect(x + 8, 27, 80, 62, {.07f, .1f, .13f});
        r.Text(x + 5, 20, std::to_wstring(slot + 1), 16, accent);
        if (!member)
        {
            r.Text(x + 37, 47, L"?", 28, accent);
            r.Text(x + 20, 99, L"미발견", 16, accent);
            continue;
        }
        r.Text(x + 7, 91, member->name.substr(0, 5), 15, {});
        r.Rect(x + 8, 115, 80, 4, {.16f, .18f, .2f});
        r.Rect(x + 8,
               115,
               80 * float(member->hp / member->maximumHp),
               4,
               member->Conscious() ? Teal : Red);
        const std::wstring state =
            !member->Alive()          ? L"사망"
            : !member->Conscious()    ? L"기절"
            : selected                ? L"조종 중"
            : member->controlUnlocked ? L"조종 가능"
                                      : L"친밀 " + std::to_wstring(int(member->affinity)) + L"/100";
        r.Text(x + 7, 126, state, 13, accent);
    }
    r.Rect(944, 16, 320, 92, Panel);
    r.Text(960, 24, L"공유 인벤토리 [I]", 19, Teal);
    r.Text(960,
           56,
           L"음식 " + std::to_wstring(game.Bag().Count(ItemKind::Food)) + L"   물자 " +
               std::to_wstring(game.Bag().Count(ItemKind::Supplies)) + L"   " +
               std::to_wstring(game.Bag().Total()) + L"/200",
           16,
           {});
    r.Text(960,
           80,
           nightView ? L"N 주간 전환 / F5 블룸 비교" : L"N 야간 전환 / F5 블룸 비교",
           13,
           Gold);
    r.Rect(16, 651, 1248, 133, Panel);
    int row = 0;
    const auto& messages = game.Messages();
    const std::size_t firstMessage = messages.size() > 4 ? messages.size() - 4 : 0;
    for (std::size_t i = firstMessage; i < messages.size(); ++i)
    {
        r.Text(30, 658 + row++ * 21.f, messages[i], 16, {.75f, .82f, .84f});
    }
    r.Text(
        30,
        755,
        L"WASD 이동 | 1~9 전환 | E 문·구조·채집 | F 따라오기 | H 대기 | G 동료 채집 | B 식사 | I "
        L"가방 | V 모델",
        15,
        Teal);
    ResourceKey door;
    if (!inventoryOpen && game.NearbyDoor(door))
    {
        r.Rect(20, 608, 290, 34, Panel);
        r.Text(30, 614, game.DoorOpen(door) ? L"[E] 문 닫기" : L"[E] 문 열기", 18, Gold);
    }
    if (!models.Ready())
    {
        r.Text(340, 20, L"Blender 모델 파일을 확인하세요.", 18, Red);
    }
    if (inventoryOpen)
    {
        r.Rect(400, 230, 480, 300, Panel);
        r.Text(425, 250, L"공유 인벤토리 / 일시정지", 25, Teal);
        r.Text(425, 300, L"음식 x" + std::to_wstring(game.Bag().Count(ItemKind::Food)), 23, {});
        r.Text(425,
               340,
               L"기본 물자 x" + std::to_wstring(game.Bag().Count(ItemKind::Supplies)),
               23,
               Gold);
        r.Text(425, 390, L"목재·광물·전리품은 기본 물자로 합산합니다.", 16, {});
        r.Text(425, 425, L"치료: 물자 2 / 식사: B로 음식 1", 17, {});
        r.Text(425, 470, L"I를 눌러 돌아가기", 17, Teal);
    }
    else if (game.Party().GameOver())
    {
        r.Rect(395, 290, 490, 180, Panel);
        r.Text(440, 312, L"GAME OVER", 38, Red);
        r.Text(425, 375, L"살아 있는 조종 해금 인물이 없습니다.", 20, {});
        r.Text(425, 420, L"R: 새로운 원정 시작", 22, Teal);
    }
    else if (game.Controlled() && !game.Controlled()->Conscious())
    {
        r.Rect(410, 485, 460, 76, Panel);
        r.Text(430, 500, L"구조 관찰 중 / AI 동료가 치료를 시도합니다.", 18, Gold);
        r.Text(430, 530, L"기절은 사망이 아닙니다. 치명 경과를 확인하세요.", 15, {});
    }
}

void ExplorationScene::Key(unsigned char key, bool down)
{
    const bool pressed = down && !keys[key];
    keys[key] = down;
    if (!pressed)
    {
        return;
    }
    if (key == 'v')
    {
        galleryOpen = !galleryOpen;
        ResetInput();
        return;
    }
    if (galleryOpen)
    {
        if (key >= '1' && key <= '6')
        {
            galleryTab = key - '1';
            galleryPage = 0;
        }
        if (key == 'q' || key == 'e')
        {
            galleryAngle += key == 'q' ? -.35f : .35f;
        }
        if (key == 'c')
        {
            galleryCutaway = !galleryCutaway;
        }
        return;
    }
    if (key == 'i')
    {
        inventoryOpen = !inventoryOpen;
        return;
    }
    if (inventoryOpen)
    {
        return;
    }
    if (key >= '1' && key <= '9')
    {
        game.SelectSlot(key - '1');
    }
    if (key == 'e')
    {
        if (game.ToggleNearbyDoor())
        {
            return;
        }
        if (inspected.kind == InspectedKind::Corpse)
        {
            InspectAction('l');
        }
        else if (inspected.kind == InspectedKind::Resource)
        {
            InspectAction('e');
        }
        else if (inspected.kind == InspectedKind::Character && game.Find(inspected.id) &&
                 game.Find(inspected.id)->life == LifeState::Downed)
        {
            InspectAction('t');
        }
        else
        {
            game.Interact();
        }
    }
    if (key == 't' || key == 'k' || key == 'l')
    {
        InspectAction(key);
    }
    if (key == 'x')
    {
        inspected = {};
    }
    if (key == 'f')
    {
        game.OrderCompanions(CompanionOrder::Follow);
    }
    if (key == 'h')
    {
        game.OrderCompanions(CompanionOrder::Hold);
    }
    if (key == 'g')
    {
        game.OrderCompanions(CompanionOrder::Gather);
    }
    if (key == 'y' || key == 'u')
    {
        InspectAction(key);
    }
    if (key == 'n')
    {
        nightView = !nightView;
    }
    if (key == 'b')
    {
        game.Eat();
    }
    if (key == 'r' && game.Party().GameOver())
    {
        game.Reset();
        inspected = {};
        ResetInput();
    }
}

void ExplorationScene::Arrow(int key, bool down)
{
    if (galleryOpen && down)
    {
        const int pages = static_cast<int>((GalleryEntries().size() + 5) / 6);
        if (key == GameKey::Left)
        {
            galleryPage = (galleryPage + pages - 1) % pages;
        }
        if (key == GameKey::Right)
        {
            galleryPage = (galleryPage + 1) % pages;
        }
        return;
    }
    if (key >= GameKey::Left && key <= GameKey::Down)
    {
        arrows[key - GameKey::Left] = down;
    }
}

void ExplorationScene::ResetInput()
{
    keys.fill(false);
    arrows.fill(false);
}

void ExplorationScene::ReleaseGraphics()
{
    models.Release();
}

void ExplorationScene::InspectAction(char action)
{
    if (inspected.kind == InspectedKind::Character)
    {
        if (action == 'y')
        {
            game.TalkToCharacter(inspected.id);
        }
        if (action == 'u')
        {
            game.GiveFoodToCharacter(inspected.id);
        }
        if (action == 't')
        {
            game.RescueCharacter(inspected.id);
        }
        if (action == 'k')
        {
            game.ExecuteCharacter(inspected.id);
        }
    }
    if (inspected.kind == InspectedKind::Corpse && action == 'l')
    {
        game.LootCorpse(inspected.id);
    }
    if (inspected.kind == InspectedKind::Resource && action == 'e')
    {
        game.HarvestResource(inspected.resource);
    }
}

void ExplorationScene::Click(double x, double y)
{
    if (galleryOpen)
    {
        if (y >= 72 && y < 110 && x >= 20 && x < 1240)
        {
            galleryTab = std::min(5, static_cast<int>((x - 20) / 203));
            galleryPage = 0;
        }
        if (y >= 710 && y < 755)
        {
            const int pages = static_cast<int>((GalleryEntries().size() + 5) / 6);
            if (x >= 930 && x < 1050)
            {
                galleryPage = (galleryPage + pages - 1) % pages;
            }
            if (x >= 1080 && x < 1230)
            {
                galleryPage = (galleryPage + 1) % pages;
            }
        }
        return;
    }
    if (inventoryOpen || game.Party().GameOver())
    {
        return;
    }
    if (x >= 16 && x < 934 && y >= 16 && y < 154)
    {
        const int slot = static_cast<int>((x - 16) / 102);
        for (const auto& c : game.Characters())
        {
            if (c.slot == slot && c.discovered)
            {
                inspected = {};
                inspected.kind = InspectedKind::Character;
                inspected.id = c.id;
                if (c.controlUnlocked && c.Conscious())
                {
                    game.SelectSlot(slot);
                }
                break;
            }
        }
        return;
    }
    if (x >= 944 && y >= 16 && y < 108)
    {
        inventoryOpen = true;
        return;
    }
    if (inspected.kind != InspectedKind::None && x >= 914 && x < 1264 && y >= 166 && y < 606)
    {
        if (x >= 1220 && y < 206)
        {
            inspected = {};
            return;
        }
        if (y >= 438 && y < 484)
        {
            if (inspected.kind == InspectedKind::Character)
            {
                const auto* c = game.Find(inspected.id);
                if (c)
                {
                    InspectAction(c->Conscious() ? (x < 1090 ? 'y' : 'u') : (x < 1090 ? 't' : 'k'));
                }
            }
            if (inspected.kind == InspectedKind::Corpse)
            {
                InspectAction('l');
            }
            if (inspected.kind == InspectedKind::Resource)
            {
                InspectAction('e');
            }
        }
        return;
    }
    if ((x >= 16 && x < 934 && y >= 16 && y < 154) || y >= 651)
    {
        return;
    }
    inspected = ObjectInspector::Pick(game, camera, x, y);
}

void ExplorationScene::RenderInspector(Renderer& r)
{
    if (inspected.kind == InspectedKind::None || inventoryOpen || game.Party().GameOver() ||
        !ObjectInspector::IsVisible(game, inspected))
    {
        return;
    }
    r.Rect(914, 166, 350, 440, Panel);
    r.Text(932, 180, L"오브젝트 정보", 22, Teal);
    r.Text(1228, 180, L"X", 20, {});
    float row = 220;
    const auto line = [&](const std::wstring& text)
    {
        r.Text(932, row, text, 16, {});
        row += 29;
    };
    const auto button = [&](float x, float width, const std::wstring& title, Color color)
    {
        r.Rect(x, 438, width, 44, {.09f, .15f, .19f, 1});
        r.Text(x + 12, 449, title, 18, color);
    };
    if (inspected.kind == InspectedKind::Character)
    {
        const auto* c = game.Find(inspected.id);
        if (!c)
        {
            line(L"이 인물은 현재 범위에 없습니다.");
            return;
        }
        line(c->name + L"  #" + std::to_wstring(c->id));
        line(c->kind == CreatureKind::Monster ? L"분류: 몬스터" : L"분류: 인간형");
        line(c->allegiance == Allegiance::Enemy   ? L"관계: 적대"
             : c->allegiance == Allegiance::Party ? L"관계: 동료"
                                                  : L"관계: 중립");
        line(L"상태: " + LifeLabel(*c));
        line(L"체력: " + std::to_wstring(static_cast<int>(c->hp)) + L" / " +
             std::to_wstring(static_cast<int>(c->maximumHp)));
        if (c->life == LifeState::Downed)
        {
            line(L"자동 공격 대상에서 제외됩니다.");
            button(932, 148, L"살리기 [T]", Teal);
            if (c->allegiance != Allegiance::Party)
            {
                button(1090, 156, L"처형 [K]", Red);
            }
            r.Text(932, 507, L"치료: 물자 2 / 이동하면 작업 취소", 15, Gold);
            r.Text(932, 537, L"처형한 뒤 시체에서 수색할 수 있습니다.", 15, {});
        }
        else
        {
            if (c->allegiance == Allegiance::Party && c->id != game.Party().ControlledId())
            {
                line(L"친밀도 " + std::to_wstring(int(c->affinity)) + L" / 100");
                button(932, 148, L"대화 [Y]", Teal);
                button(1090, 156, L"음식 [U]", Gold);
                r.Text(932, 507, L"대화 +10 / 음식 1개 선물 +20", 16, Gold);
                r.Text(932, 537, L"재사용: 대화 8초 / 선물 4초", 15, {});
                r.Text(932, 567, L"친밀도 100 전에는 AI 동료로 동행합니다.", 15, {});
            }
            else
            {
                line(L"의식 있는 인물만 전투합니다.");
            }
        }
        return;
    }
    if (inspected.kind == InspectedKind::Corpse)
    {
        const auto* corpse = game.FindCorpse(inspected.id);
        if (!corpse)
        {
            line(L"시체를 찾을 수 없습니다.");
            return;
        }
        line(corpse->name + L"의 시체  #" + std::to_wstring(corpse->id));
        line(corpse->kind == CreatureKind::Monster ? L"분류: 몬스터 시체" : L"분류: 인간형 시체");
        line(L"음식: " + std::to_wstring(corpse->loot.Count(ItemKind::Food)));
        line(L"기본 물자: " + std::to_wstring(corpse->loot.Count(ItemKind::Supplies)));
        line(corpse->loot.Total() > 0 ? L"수색 가능한 소지품이 남아 있습니다."
                                      : L"빈 시체 / 수색 완료");
        if (corpse->loot.Total() > 0)
        {
            button(932, 314, L"시체 수색 [L / E]", Gold);
        }
        r.Text(932, 507, L"접근해 수색해야 아이템을 얻습니다.", 15, {});
        r.Text(932, 537, L"가방에 못 담은 아이템은 시체에 남습니다.", 15, {});
        return;
    }
    if (inspected.kind == InspectedKind::Resource)
    {
        const auto* prop = ObjectInspector::FindProp(game, inspected.resource);
        if (!prop)
        {
            line(L"현재 로드 범위 밖의 오브젝트입니다.");
            return;
        }
        line(prop->kind == PropKind::Tree   ? L"나무 / 목재 자원"
             : prop->kind == PropKind::Rock ? L"광석 / 광물 자원"
                                            : L"풀 / 환경 오브젝트");
        line(L"청크: " + std::to_wstring(inspected.resource.x) + L", " +
             std::to_wstring(inspected.resource.y));
        if (prop->kind == PropKind::Grass)
        {
            line(L"채집할 수 없는 환경 장식입니다.");
            return;
        }
        const double hp = game.ResourceHealth(inspected.resource);
        line(L"남은 채집 횟수: " + std::to_wstring(static_cast<int>(hp)) + L" / 3");
        line(prop->kind == PropKind::Tree ? L"획득: 목재 → 물자 4" : L"획득: 광물 → 물자 6");
        if (hp > 0)
        {
            button(932, 314, L"채집하기 [E]", Teal);
        }
        else
        {
            line(L"이미 소진된 자원입니다.");
        }
        return;
    }
    if (inspected.kind == InspectedKind::Prefab)
    {
        const auto* prefab = ObjectInspector::FindPrefab(game, inspected.resource);
        if (!prefab)
        {
            line(L"현재 로드 범위 밖의 시설입니다.");
            return;
        }
        line(models.Label(BlenderModels::CatalogKind::Prefab, prefab->index));
        const int species = FaunaCatalog::Species(prefab->index);
        line(species >= 0          ? L"지역 동물 / 중립"
             : prefab->index < 24  ? L"건물 / 출입구에서 E로 문 조작"
             : prefab->index >= 35 ? L"탐사 차량"
                                   : L"환경 생물");
        if (species >= 0)
        {
            line(L"종 인덱스: " + std::to_wstring(species) + L" / 지역별 4종");
        }
        if (prefab->index < 24)
        {
            line(game.DoorOpen(inspected.resource) ? L"문: 열림" : L"문: 닫힘");
            line(game.BuildingInteriorVisible(inspected.resource)
                     ? L"실내: 내부와 벽면 가구를 확인할 수 있습니다."
                     : L"건물 안으로 들어가면 내부가 보입니다.");
            return;
        }
        line(L"지금은 배치된 외형을 확인할 수 있습니다.");
        line(L"V 모델 라이브러리에서 전체를 볼 수 있습니다.");
        return;
    }
    for (const auto& drop : game.Drops())
    {
        if (drop.id != inspected.id)
        {
            continue;
        }
        line(drop.label);
        line(L"수량: " + std::to_wstring(drop.amount));
        line(drop.kind == ItemKind::Food ? L"종류: 음식" : L"종류: 기본 물자");
        line(L"의식 있는 동료가 접근하면 자동 수집합니다.");
        return;
    }
    line(L"이미 수집된 아이템입니다.");
}

std::vector<std::pair<BlenderModels::CatalogKind, int>> ExplorationScene::GalleryEntries() const
{
    using Kind = BlenderModels::CatalogKind;
    std::vector<std::pair<Kind, int>> result;
    const auto range = [&](Kind kind, int first, int end)
    {
        for (int i = first; i < end; ++i)
        {
            result.push_back({kind, i});
        }
    };
    if (galleryTab == 0)
    {
        range(Kind::Appearance, 0, 128);
    }
    if (galleryTab == 1)
    {
        range(Kind::Mesh, 0, 64);
    }
    if (galleryTab == 2)
    {
        range(Kind::Prefab, 0, 24);
        range(Kind::Mesh, 64, 136);
    }
    if (galleryTab == 3)
    {
        range(Kind::Mesh, 136, 188);
        range(Kind::Mesh, 256, 262);
    }
    if (galleryTab == 4)
    {
        range(Kind::Mesh, 188, 256);
        range(Kind::Prefab, 24, 42);
    }
    if (galleryTab == 5)
    {
        range(Kind::Prefab, BlenderAssets::FaunaBegin, BlenderAssets::PrefabCount);
    }
    return result;
}

void ExplorationScene::RenderGallery(Renderer& r)
{
    const auto entries = GalleryEntries();
    const int pages = static_cast<int>((entries.size() + 5) / 6);
    galleryPage = std::max(0, std::min(galleryPage, pages - 1));
    r.Begin({.018f, .026f, .04f});
    IsometricCamera reviewCamera;
    models.Begin(reviewCamera, false);
    for (int cell = 0; cell < 6; ++cell)
    {
        const int index = galleryPage * 6 + cell;
        if (index >= int(entries.size()))
        {
            break;
        }
        const auto& entry = entries[index];
        models.AddPreview(entry.first,
                          entry.second,
                          {213.f + (cell % 3) * 426.f, 235.f + (cell / 3) * 255.f},
                          350,
                          165,
                          galleryAngle,
                          galleryCutaway);
    }
    models.Draw();
    r.BeginOverlay();
    r.Text(24, 18, L"BLENDER V2 / 모델 라이브러리", 29, Teal);
    r.Text(660, 27, L"동물 24종 · 색상 72종 · 공용 부위 229개 / 일시정지", 17, {});
    const wchar_t* tabs[] = {L"1  NPC 128종",
                             L"2  공용 파트 64종",
                             L"3  건축·가구·건물",
                             L"4  장비·아이템",
                             L"5 환경·차량",
                             L"6 동물 24종"};
    for (int i = 0; i < 6; ++i)
    {
        r.Rect(20 + i * 203.f, 72, 195, 38, i == galleryTab ? Color(.09f, .25f, .24f) : Panel);
        r.Text(30 + i * 203.f, 80, tabs[i], 18, i == galleryTab ? Teal : Color{});
    }
    for (int cell = 0; cell < 6; ++cell)
    {
        const int index = galleryPage * 6 + cell;
        if (index >= int(entries.size()))
        {
            break;
        }
        const auto& entry = entries[index];
        const float x = 24 + (cell % 3) * 426.f, y = 320 + (cell / 3) * 255.f;
        r.Text(x, y, models.Label(entry.first, entry.second), 17, Teal);
        r.Text(x, y + 25, models.AssetName(entry.first, entry.second).substr(0, 45), 12, {});
    }
    r.Rect(16, 686, 1248, 98, Panel);
    r.Text(30, 701, L"방향키: 페이지 | Q/E: 회전 | C: 건물 단면/전체 | V: 게임으로", 19, {});
    r.Text(30,
           743,
           L"페이지 " + std::to_wstring(galleryPage + 1) + L" / " + std::to_wstring(pages) +
               L"   항목 " + std::to_wstring(entries.size()) +
               (galleryCutaway ? L"   단면 보기" : L"   전체 보기"),
           17,
           Gold);
    r.Rect(930, 728, 120, 40, {.08f, .16f, .19f});
    r.Text(950, 736, L"< 이전", 19, Teal);
    r.Rect(1080, 728, 150, 40, {.08f, .16f, .19f});
    r.Text(1100, 736, L"다음 >", 19, Teal);
    if (!models.Ready())
    {
        r.Text(420, 350, L"Blender 런타임 데이터 로딩 실패", 24, Red);
    }
    r.End();
}

void ExplorationScene::RenderPortraits(Renderer& renderer)
{
    renderer.FlushBatch();
    IsometricCamera portraitCamera;
    models.Begin(portraitCamera, 0);
    for (const auto& c : game.Characters())
    {
        if (c.slot >= 0 && c.slot < PartyController::MaximumSlots && c.discovered)
        {
            models.AddPortrait(c.appearance, {64.f + c.slot * 102.f, 58.f});
        }
    }
    models.Draw(true);
}
