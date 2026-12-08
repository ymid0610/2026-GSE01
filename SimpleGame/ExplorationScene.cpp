#include "stdafx.h"
#include "ExplorationScene.h"
#include "GameInput.h"
#include <algorithm>
#include <cmath>
#include "CharacterFacing.h"

namespace
{
    using Action = ExpeditionAction;
    using View = ExpeditionView;
    const Color Panel(.033f, .06f, .067f, .94f);
    const Color Teal(.56f, .88f, .78f);
    const Color Red(1.f, .48f, .4f);
    const Color Gold(1.f, .76f, .42f);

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

ExplorationScene::ExplorationScene(PostProcessSettings& effects, bool startInField)
    : effects(effects),
      view(startInField ? View::Field : View::Title)
{
    camera.Follow(game.Controlled()->position);
}

void ExplorationScene::Update(double dt)
{
    animationPreviewTime += dt;
    if (view == View::Lost)
    {
        game.AdvanceCorpseAnimations(dt);
    }
    if (view != View::Field || paused)
    {
        return;
    } // 단말기를 열면 치료와 치명 타이머도 함께 멈춘다.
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
    if (game.Party().GameOver())
    {
        SetView(View::Lost);
    }
}

void ExplorationScene::Render(Renderer& renderer)
{
    ui.BeginFrame();
    if (view == View::Gallery)
    {
        renderer.Begin({.025f, .045f, .053f});
        renderer.BeginOverlay();
        ui.Gallery(renderer,
                   models,
                   GalleryEntries(),
                   galleryTab,
                   galleryPage,
                   galleryAngle,
                   galleryCutaway,
                   animationPreviewTime);
        renderer.End();
        return;
    }

    RenderWorld(renderer);
    renderer.BeginOverlay();
    if (view == View::Title)
    {
        ui.Title(renderer);
    }
    else if (view == View::Setup)
    {
        ui.Setup(renderer, models, draft, callsign, appearance);
    }
    else
    {
        RenderCharacterHud(renderer);
        RenderInteractionPrompt(renderer);
        ui.Field(renderer,
                 models,
                 game,
                 view == View::Field ? inspected : InspectedObject{},
                 paused || view != View::Field);
        if (view == View::Lost)
        {
            ui.Lost(renderer);
        }
        else
        {
            ui.Panel(renderer, game, view, crewSlot, logPage, effects, nightView);
        }
    }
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
                                  : c.activity.find(L"광물") != std::wstring::npos
                                      ? 16
                                      : (c.rangedWeapon ? 11 : -1);
            models.AddAnimatedResident(c.appearance,
                                       c.position,
                                       .02f,
                                       c.heading,
                                       !c.Conscious() ? CharacterAction::Fall : c.animation,
                                       c.animationTime,
                                       equipment);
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
            models.AddAnimatedResident(corpse.appearance,
                                       corpse.position,
                                       .02f,
                                       corpse.heading,
                                       CharacterAction::Fall,
                                       corpse.animationTime,
                                       -1);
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
    for (const auto& road : chunk.roads)
    {
        models.AddRoad(road);
    }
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
    const wchar_t* labels[] = {L"보관함", L"침상", L"작업대", L"조리대"};
    for (const auto& station : game.Stations())
    {
        if (!game.BuildingInteriorVisible(station.key.building))
        {
            continue;
        }
        const auto p = camera.Project(station.position, .65);
        if (p.x < 0 || p.x > 1280 || p.y < 0 || p.y > 650)
        {
            continue;
        }
        const bool empty = station.kind == StationKind::Container &&
                           game.ContainerContents(station.key).Total() == 0;
        r.Rect(float(p.x) - 5, float(p.y) - 5, 10, 10, empty ? Panel : Gold);
        r.Text(float(p.x) + 8,
               float(p.y) - 8,
               empty ? L"수색 완료" : labels[int(station.kind)],
               12,
               empty ? Teal : Gold);
    }
    if (const auto* actor = game.Controlled(); actor && actor->InCombat() && view == View::Field)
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

void ExplorationScene::SetView(ExpeditionView next)
{
    view = next;
    ui.BeginFrame();
    ResetInput();
}

void ExplorationScene::TogglePanel(ExpeditionView panel)
{
    if (view == panel)
    {
        SetView(View::Field);
    }
    else if (view == View::Field || view == View::Crew || view == View::Cargo ||
             view == View::Map || view == View::Relations || view == View::Base ||
             view == View::Log || view == View::Help || view == View::Pause)
    {
        SetView(panel);
    }
}

void ExplorationScene::Dispatch(ExpeditionCommand command)
{
    const int argument = command.argument;
    switch (command.action)
    {
        case Action::Prepare:
            setupOrigin = view;
            callsign = appearance = 0;
            draft = {};
            draft.Roll(random);
            SetView(View::Setup);
            break;
        case Action::Deploy:
            game.StartExpedition(draft, appearance, ExpeditionProfile::Callsigns[callsign]);
            inspected = {};
            paused = false;
            camera.Follow(game.Controlled()->position);
            SetView(View::Field);
            break;
        case Action::Exit:
            exitRequested = true;
            break;
        case Action::Back:
            switch (view)
            {
                case View::Title:
                    exitRequested = true;
                    break;
                case View::Setup:
                    SetView(setupOrigin);
                    break;
                case View::Gallery:
                    SetView(galleryOrigin);
                    break;
                case View::Lost:
                    SetView(View::Title);
                    break;
                case View::Field:
                    SetView(View::Pause);
                    break;
                case View::Pause:
                    paused = false;
                    SetView(View::Field);
                    break;
                default:
                    SetView(View::Field);
                    break;
            }
            break;
        case Action::Name:
            callsign = (callsign + 1) % std::size(ExpeditionProfile::Callsigns);
            break;
        case Action::Appearance:
            appearance = (appearance + argument + 128) % 128;
            break;
        case Action::Lineage:
        {
            constexpr int count = static_cast<int>(std::size(ExpeditionProfile::Lineages));
            draft.lineage = (draft.lineage + argument + count) % count;
            break;
        }
        case Action::Roll:
            draft.Roll(random);
            break;
        case Action::Crew:
            if (view != View::Crew)
            {
                const auto* inspectedMember =
                    inspected.kind == InspectedKind::Character ? game.Find(inspected.id) : nullptr;
                const auto* controlled = game.Controlled();
                crewSlot = inspectedMember && inspectedMember->slot >= 0 ? inspectedMember->slot
                           : controlled                                  ? controlled->slot
                                                                         : 0;
            }
            TogglePanel(View::Crew);
            break;
        case Action::Cargo:
            TogglePanel(View::Cargo);
            break;
        case Action::Base:
            if (inspected.kind == InspectedKind::Prefab || inspected.kind == InspectedKind::Station)
            {
                game.FocusBase(inspected.resource);
            }
            TogglePanel(View::Base);
            break;
        case Action::ClaimBase:
            game.ClaimBase(inspected.resource);
            SetView(View::Field);
            break;
        case Action::UseStation:
            game.UseStation({inspected.resource, inspected.id});
            SetView(View::Field);
            break;
        case Action::DepositFood:
            game.TransferBaseItem(ItemKind::Food, 10);
            break;
        case Action::WithdrawFood:
            game.TransferBaseItem(ItemKind::Food, -10);
            break;
        case Action::DepositSupplies:
            game.TransferBaseItem(ItemKind::Supplies, 10);
            break;
        case Action::WithdrawSupplies:
            game.TransferBaseItem(ItemKind::Supplies, -10);
            break;
        case Action::StationCompanion:
            game.StationCompanion(argument);
            break;
        case Action::RecallCompanion:
            game.RecallCompanion(argument);
            break;
        case Action::Map:
            TogglePanel(View::Map);
            break;
        case Action::Relations:
            TogglePanel(View::Relations);
            break;
        case Action::Log:
            logPage = 0;
            TogglePanel(View::Log);
            break;
        case Action::Help:
            TogglePanel(View::Help);
            break;
        case Action::Settings:
            SetView(View::Pause);
            break;
        case Action::Pause:
            paused = !paused;
            ResetInput();
            break;
        case Action::Gallery:
            galleryOrigin = view;
            SetView(View::Gallery);
            break;
        case Action::GalleryTab:
            galleryTab = argument;
            galleryPage = 0;
            break;
        case Action::GalleryPage:
        {
            const int pages = std::max(1, static_cast<int>((GalleryEntries().size() + 5) / 6));
            galleryPage = (galleryPage + argument + pages) % pages;
            break;
        }
        case Action::Rotate:
            galleryAngle += argument * .35f;
            break;
        case Action::Cutaway:
            galleryCutaway = !galleryCutaway;
            break;
        case Action::LogPage:
        {
            const int last = std::max(0, static_cast<int>(game.Messages().size()) - 1) /
                             ExpeditionUi::LogPageSize;
            logPage = std::clamp(logPage + argument, 0, last);
            break;
        }
        case Action::InspectSlot:
            InspectSlot(argument);
            break;
        case Action::DossierSlot:
            crewSlot = argument;
            break;
        case Action::ControlSlot:
            if (game.SelectSlot(argument))
            {
                camera.Follow(game.Controlled()->position);
            }
            break;
        case Action::CloseInspector:
            inspected = {};
            break;
        case Action::Interact:
            Interact();
            if (view == View::Pause)
            {
                paused = false;
                SetView(View::Field);
            }
            break;
        case Action::Follow:
            game.OrderCompanions(CompanionOrder::Follow);
            if (view == View::Pause)
            {
                paused = false;
                SetView(View::Field);
            }
            break;
        case Action::Hold:
            game.OrderCompanions(CompanionOrder::Hold);
            if (view == View::Pause)
            {
                paused = false;
                SetView(View::Field);
            }
            break;
        case Action::Gather:
            game.OrderCompanions(CompanionOrder::Gather);
            if (view == View::Pause)
            {
                paused = false;
                SetView(View::Field);
            }
            break;
        case Action::Eat:
            game.Eat();
            break;
        case Action::Rescue:
        case Action::Execute:
        case Action::Loot:
        case Action::Talk:
        case Action::Gift:
        case Action::Harvest:
            InspectAction(command.action);
            break;
        case Action::Light:
            nightView = !nightView;
            break;
        case Action::PostProcess:
            effects.enabled = !effects.enabled;
            break;
        case Action::Bloom:
            effects.bloomStrength =
                effects.bloomStrength > 0 ? 0.f : PostProcessSettings{}.bloomStrength;
            break;
        case Action::Vignette:
            effects.vignetteStrength =
                effects.vignetteStrength > 0 ? 0.f : PostProcessSettings{}.vignetteStrength;
            break;
        case Action::Blur:
            effects.edgeBlurStrength =
                effects.edgeBlurStrength > 0 ? 0.f : PostProcessSettings{}.edgeBlurStrength;
            break;
        case Action::Exposure:
            effects.exposure = std::clamp(effects.exposure + argument * .1f, .4f, 2.5f);
            break;
        case Action::ResetEffects:
            effects = PostProcessSettings{};
            break;
        case Action::None:
            break;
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
    if (key == 27)
    {
        Dispatch({Action::Back});
        return;
    }

    if (view == View::Gallery)
    {
        if (key >= '1' && key <= '7')
        {
            Dispatch({Action::GalleryTab, key - '1'});
        }
        else if (key == 'q' || key == 'e')
        {
            Dispatch({Action::Rotate, key == 'q' ? -1 : 1});
        }
        else if (key == 'c')
        {
            Dispatch({Action::Cutaway});
        }
        else if (key == 'v')
        {
            Dispatch({Action::Back});
        }
        return;
    }

    if (view == View::Title || view == View::Setup || view == View::Lost || view == View::Pause)
    {
        if ((view == View::Title && key == 13) || (view == View::Lost && key == 'r'))
        {
            Dispatch({Action::Prepare});
        }
        else if ((view == View::Title || view == View::Pause) && key == 'v')
        {
            Dispatch({Action::Gallery});
        }
        else if (view == View::Setup && key == 'r')
        {
            Dispatch({Action::Roll});
        }
        else if (view == View::Setup && key == 13)
        {
            Dispatch({Action::Deploy});
        }
        else if (view == View::Pause && key == 'n')
        {
            Dispatch({Action::Light});
        }
        else if (view == View::Pause)
        {
            switch (key)
            {
                case 9:
                    Dispatch({Action::Crew});
                    break;
                case 'i':
                    Dispatch({Action::Cargo});
                    break;
                case 'm':
                    Dispatch({Action::Map});
                    break;
                case 'o':
                    Dispatch({Action::Relations});
                    break;
                case 'p':
                    Dispatch({Action::Base});
                    break;
                case 'j':
                    Dispatch({Action::Log});
                    break;
                case 'e':
                    Dispatch({Action::Interact});
                    break;
                case 'f':
                    Dispatch({Action::Follow});
                    break;
                case 'h':
                    Dispatch({Action::Hold});
                    break;
                case 'g':
                    Dispatch({Action::Gather});
                    break;
                case 'b':
                    Dispatch({Action::Eat});
                    break;
                default:
                    break;
            }
        }
        return;
    }

    switch (key)
    {
        case 9:
            Dispatch({Action::Crew});
            return;
        case 'i':
            Dispatch({Action::Cargo});
            return;
        case 'm':
            Dispatch({Action::Map});
            return;
        case 'p':
            Dispatch({Action::Base});
            return;
        case 'o':
            Dispatch({Action::Relations});
            return;
        case 'j':
            Dispatch({Action::Log});
            return;
        default:
            break;
    }

    if (view == View::Cargo && key == 'b')
    {
        Dispatch({Action::Eat});
    }
    if (view != View::Field)
    {
        return;
    }
    if (key >= '1' && key <= '9')
    {
        Dispatch({Action::ControlSlot, key - '1'});
        return;
    }
    if (key == '0')
    {
        Dispatch({Action::ControlSlot, 9});
        return;
    }
    switch (key)
    {
        case ' ':
            Dispatch({Action::Pause});
            break;
        case 'q':
        {
            const double x = double(keys['d'] || arrows[2]) - double(keys['a'] || arrows[0]);
            const double y = double(keys['s'] || arrows[3]) - double(keys['w'] || arrows[1]);
            if (!paused)
            {
                game.Dodge({x + y, y - x});
            }
            break;
        }
        case 'c':
            if (!paused)
            {
                game.Vault();
            }
            break;
        case 'v':
            Dispatch({Action::Gallery});
            break;
        case 'e':
            Dispatch({Action::Interact});
            break;
        case 't':
            NearbyAction(Action::Rescue);
            break;
        case 'k':
            NearbyAction(Action::Execute);
            break;
        case 'l':
            NearbyAction(Action::Loot);
            break;
        case 'y':
            NearbyAction(Action::Talk);
            break;
        case 'u':
            NearbyAction(Action::Gift);
            break;
        case 'x':
            Dispatch({Action::CloseInspector});
            break;
        case 'f':
            Dispatch({Action::Follow});
            break;
        case 'h':
            Dispatch({Action::Hold});
            break;
        case 'g':
            Dispatch({Action::Gather});
            break;
        case 'n':
            Dispatch({Action::Light});
            break;
        case 'b':
            Dispatch({Action::Eat});
            break;
        default:
            break;
    }
}

void ExplorationScene::Arrow(int key, bool down)
{
    if (view == View::Field && key >= GameKey::Left && key <= GameKey::Down)
    {
        arrows[key - GameKey::Left] = down;
    }
    if (!down)
    {
        return;
    }
    if (key == GameKey::F1)
    {
        Dispatch({Action::Help});
    }
    if (key == GameKey::Left || key == GameKey::Right)
    {
        const int direction = key == GameKey::Left ? -1 : 1;
        if (view == View::Gallery)
        {
            Dispatch({Action::GalleryPage, direction});
        }
        else if (view == View::Log)
        {
            Dispatch({Action::LogPage, direction});
        }
        else if (view == View::Setup)
        {
            Dispatch({Action::Appearance, direction});
        }
    }
}

void ExplorationScene::Click(double x, double y)
{
    const auto command = ui.Hit(x, y);
    if (command.action != Action::None)
    {
        Dispatch(command);
    }
    else if (view == View::Field && !ui.Blocks(x, y))
    {
        const auto picked = ObjectInspector::Pick(game, camera, x, y);
        // 인물 조사는 우클릭으로 분리한다. 자원과 시체의 기존 좌클릭 조작은 유지한다.
        inspected = picked.kind == InspectedKind::Character ? InspectedObject{} : picked;
    }
}

void ExplorationScene::MouseMove(double x, double y)
{
    ui.PointAt({static_cast<float>(x), static_cast<float>(y)});
}

bool ExplorationScene::WantsExit() const
{
    return exitRequested;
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

void ExplorationScene::RightClick(double x, double y)
{
    if (view != View::Field)
    {
        return;
    }
    const auto command = ui.Hit(x, y);
    if (command.action == Action::InspectSlot)
    {
        InspectSlot(command.argument, false);
    }
    else if (!ui.Blocks(x, y))
    {
        inspected = ObjectInspector::Pick(game, camera, x, y);
    }
}

void ExplorationScene::InspectSlot(int slot, bool control)
{
    for (const auto& c : game.Characters())
    {
        if (c.slot != slot || !c.discovered || c.allegiance != Allegiance::Party)
        {
            continue;
        }
        if (control)
        {
            if (c.controlUnlocked && c.Conscious())
            {
                Dispatch({Action::ControlSlot, slot});
            }
        }
        else
        {
            inspected = {};
            inspected.id = c.id;
            inspected.kind =
                game.FindCorpse(c.id) ? InspectedKind::Corpse : InspectedKind::Character;
        }
        break;
    }
}

void ExplorationScene::Interact()
{
    if (game.InteractNearby())
    {
        return;
    }
    if (inspected.kind == InspectedKind::Corpse)
    {
        InspectAction(Action::Loot);
    }
    else if (inspected.kind == InspectedKind::Station)
    {
        Dispatch({Action::UseStation});
    }
    else if (inspected.kind == InspectedKind::Resource)
    {
        InspectAction(Action::Harvest);
    }
    else if (inspected.kind == InspectedKind::Character && game.Find(inspected.id) &&
             game.Find(inspected.id)->life == LifeState::Downed)
    {
        InspectAction(Action::Rescue);
    }
    else
    {
        game.Interact();
    }
}

void ExplorationScene::InspectAction(ExpeditionAction action)
{
    if (inspected.kind == InspectedKind::Character)
    {
        switch (action)
        {
            case Action::Talk:
                game.TalkToCharacter(inspected.id);
                break;
            case Action::Gift:
                game.GiveFoodToCharacter(inspected.id);
                break;
            case Action::Rescue:
                game.RescueCharacter(inspected.id);
                break;
            case Action::Execute:
                game.ExecuteCharacter(inspected.id);
                break;
            default:
                break;
        }
    }
    else if (inspected.kind == InspectedKind::Corpse && action == Action::Loot)
    {
        game.LootCorpse(inspected.id);
    }
    else if (inspected.kind == InspectedKind::Resource && action == Action::Harvest)
    {
        game.HarvestResource(inspected.resource);
    }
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
    if (galleryTab == 6)
    {
        range(Kind::Animation, 0, 5);
    }
    return result;
}

void ExplorationScene::NearbyAction(ExpeditionAction action)
{
    const auto target = game.FindNearbyInteraction();
    if (action == Action::Loot && target.kind == NearbyInteractionKind::Corpse)
    {
        game.LootCorpse(target.id);
        return;
    }
    const bool character = target.kind == NearbyInteractionKind::Patient ||
                           target.kind == NearbyInteractionKind::Companion;
    if (character)
    {
        switch (action)
        {
            case Action::Rescue:
                game.RescueCharacter(target.id);
                return;
            case Action::Execute:
                game.ExecuteCharacter(target.id);
                return;
            case Action::Talk:
                game.TalkToCharacter(target.id);
                return;
            case Action::Gift:
                game.GiveFoodToCharacter(target.id);
                return;
            default:
                break;
        }
    }
    InspectAction(action);
}

void ExplorationScene::RenderInteractionPrompt(Renderer& r)
{
    if (view != View::Field || paused)
    {
        return;
    }
    const auto target = game.FindNearbyInteraction();
    if (target.kind == NearbyInteractionKind::None)
    {
        return;
    }
    using Kind = NearbyInteractionKind;
    std::wstring title, hint;
    float height = .9f;
    bool available = true;
    const auto* actor = game.Controlled();
    switch (target.kind)
    {
        case Kind::Door:
            title = L"출입문";
            hint = game.DoorOpen(target.resource) ? L"[E] 문 닫기" : L"[E] 문 열기";
            height = 1.5f;
            break;
        case Kind::Patient:
        {
            const auto* c = game.Find(target.id);
            title = c->name;
            hint = c->Conscious() ? L"[E / T] 치료" : L"[E / T] 구조";
            if (!c->Conscious() && c->allegiance != Allegiance::Party)
            {
                hint += L"   [K] 처형";
            }
            if (game.Bag().Count(ItemKind::Supplies) < 2)
            {
                available = !c->Conscious() && !c->emergencyAidUsed;
                hint += available ? L" · 응급 지혈" : L" · 물자 2 필요";
            }
            height = c->Conscious() ? 2.5f : .8f;
            break;
        }
        case Kind::Companion:
        {
            const auto* c = game.Find(target.id);
            title = c->name;
            const int delay = std::max(0, int(std::ceil(c->nextConversation - game.Time())));
            hint = delay ? L"[E / Y] 대화 · " + std::to_wstring(delay) + L"초 뒤" : L"[E / Y] 대화";
            available = delay == 0;
            if (game.Bag().Count(ItemKind::Food) > 0 && game.Time() >= c->nextFoodGift)
            {
                hint += L"   [U] 음식 선물";
                available = true;
            }
            height = 2.5f;
            break;
        }
        case Kind::Station:
        {
            const auto* station = game.FindStation(target.station);
            const wchar_t* names[] = {L"보관함", L"침상", L"작업대", L"조리대"};
            const wchar_t* actions[] = {L"[E] 수색", L"[E] 휴식", L"[E] 정비", L"[E] 조리"};
            title = names[int(station->kind)];
            hint = actions[int(station->kind)];
            if (station->kind != StationKind::Container && !game.IsBase(target.station.building))
            {
                hint += L" · 거점 확보 필요";
                available = false;
            }
            else if ((station->kind == StationKind::Container ||
                      station->kind == StationKind::Kitchen) &&
                     game.Bag().Total() == Inventory::Capacity)
            {
                hint += L" · 가방이 가득 참";
                available = false;
            }
            else if (station->kind == StationKind::Bed || station->kind == StationKind::Workbench)
            {
                if (actor->hp >= actor->maximumHp)
                {
                    hint += L" · 체력 충분";
                    available = false;
                }
                else
                {
                    const bool bed = station->kind == StationKind::Bed;
                    if (game.Bag().Count(bed ? ItemKind::Food : ItemKind::Supplies) < (bed ? 1 : 2))
                    {
                        hint += bed ? L" · 음식 1 필요" : L" · 물자 2 필요";
                        available = false;
                    }
                }
            }
            else if (station->kind == StationKind::Kitchen &&
                     game.Bag().Count(ItemKind::Supplies) < 2)
            {
                hint += L" · 물자 2 필요";
                available = false;
            }
            height = 1.3f;
            break;
        }
        case Kind::Corpse:
            title = game.FindCorpse(target.id)->name + L"의 시체";
            hint = L"[E / L] 소지품 수색";
            if (game.Bag().Total() == Inventory::Capacity)
            {
                hint += L" · 가방이 가득 참";
                available = false;
            }
            break;
        case Kind::Resource:
        {
            const auto* prop = ObjectInspector::FindProp(game, target.resource);
            title = prop->kind == PropKind::Tree ? L"나무" : L"광석";
            hint = prop->kind == PropKind::Tree ? L"[E] 목재 채집" : L"[E] 광물 채굴";
            height = 1.5f;
            break;
        }
        default:
            return;
    }
    const auto point = camera.Project(target.position, height);
    if (point.x < 0 || point.x > 1280 || point.y < 0 || point.y > 800)
    {
        return;
    }
    const float width = std::max(r.TextWidth(hint, 15), r.TextWidth(title, 12)) + 28;
    const float x = std::clamp(float(point.x) - width * .5f, 12.f, 1268.f - width);
    const float y = std::clamp(float(point.y) - 68, 140.f, 720.f);
    // 한 대상만 안내해 키가 겹치지 않게 하고, 하단 고정 HUD 없이 대상 위치를 따라간다.
    r.Line({float(point.x), float(point.y)}, {x + width * .5f, y + 55}, 1, Teal);
    r.Rect(x, y, width, 55, Panel);
    r.Rect(x, y, width, 2, available ? Teal : Gold);
    r.Text(x + 14, y + 7, title, 12, {.7f, .79f, .78f});
    r.Text(x + 14, y + 28, hint, 15, available ? Teal : Gold);
}
