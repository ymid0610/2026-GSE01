#include "stdafx.h"
#include "ExpeditionUi.h"
#include "FaunaCatalog.h"
#include <cmath>
#include <cwchar>

namespace
{
    using Action = ExpeditionAction;
    constexpr float CanvasWidth = IsometricCamera::CanvasWidth;
    constexpr float CanvasHeight = IsometricCamera::CanvasHeight;
    const Color Ink(.033f, .060f, .067f, .97f);
    const Color Raised(.076f, .111f, .113f, .98f);
    const Color Slot(.043f, .078f, .086f);
    const Color Line(.22f, .33f, .33f);
    const Color Text(.94f, .95f, .90f);
    const Color Muted(.65f, .75f, .73f);
    const Color Mint(.56f, .88f, .78f);
    const Color Amber(1.f, .76f, .42f);
    const Color Danger(1.f, .48f, .40f);
    const Color Dim(.43f, .53f, .51f);

    const Character* Member(const GameSession& game, int slot)
    {
        for (const auto& c : game.Characters())
        {
            if (c.slot == slot && c.discovered)
            {
                return &c;
            }
        }
        return nullptr;
    }

    std::wstring Count(int value)
    {
        return std::to_wstring(value);
    }

    std::wstring Signed(int value)
    {
        return value > 0 ? L"+" + Count(value) : Count(value);
    }

    std::wstring Timecode(double seconds)
    {
        const auto value = static_cast<long long>(seconds);
        const auto minutes = value / 60;
        const auto remainder = value % 60;
        return (minutes < 10 ? L"0" : L"") + std::to_wstring(minutes) +
               (remainder < 10 ? L":0" : L":") + std::to_wstring(remainder);
    }

    std::wstring Order(CompanionOrder order)
    {
        switch (order)
        {
            case CompanionOrder::Hold:
                return L"대기";
            case CompanionOrder::Gather:
                return L"채집";
            default:
                return L"따라오기";
        }
    }

    std::wstring Condition(const Character& c)
    {
        if (c.life == LifeState::Dead)
        {
            return L"사망";
        }
        if (c.life == LifeState::Downed)
        {
            return L"기절 · " + Count(int(std::ceil(c.bleedRemaining))) + L"초";
        }
        return c.activity;
    }

    std::wstring RegionAt(const GameSession& game, WorldPosition position)
    {
        const auto x = static_cast<std::int64_t>(std::floor(position.x / WorldChunk::Size));
        const auto y = static_cast<std::int64_t>(std::floor(position.y / WorldChunk::Size));
        const auto& chunks = game.World().Chunks();
        const auto chunk = chunks.find({x, y});
        const wchar_t* regions[] = {L"베르다 삼림권",
                                    L"니바 동결지",
                                    L"솔카 황무지",
                                    L"마이코라 균사권",
                                    L"오르비스 폐허",
                                    L"넥서스 산업권"};
        return chunk == chunks.end() ? L"미탐사 구역" : regions[chunk->second.theme];
    }

    void Meter(Renderer& r, float x, float y, float width, float height, double ratio, Color tint)
    {
        r.Rect(x, y, width, height, Line);
        r.Rect(x, y, width * float(std::clamp(ratio, 0.0, 1.0)), height, tint);
    }

    void Fit(Renderer& r, float x, float y, std::wstring value, float size, float width, Color tint)
    {
        if (r.TextWidth(value, size) > width)
        {
            const float dots = r.TextWidth(L"…", size);
            while (!value.empty() && r.TextWidth(value, size) + dots > width)
            {
                value.pop_back();
            }
            value += L"…";
        }
        r.Text(x, y, value, size, tint);
    }

    void Sprite(Renderer& r,
                UiImage image,
                int left,
                int top,
                int right,
                int bottom,
                float x,
                float y,
                float width,
                float height)
    {
        const float sourceWidth = image == UiImage::Passion ? 2172.f : 1448.f;
        const float sourceHeight = image == UiImage::Passion ? 724.f : 1086.f;
        const float scale = std::min(width / (right - left), height / (bottom - top));
        const float w = (right - left) * scale, h = (bottom - top) * scale;
        r.Image(
            image,
            x + (width - w) / 2,
            y + (height - h) / 2,
            w,
            h,
            {left / sourceWidth, top / sourceHeight, right / sourceWidth, bottom / sourceHeight});
    }

    void Icon(Renderer& r, float x, float y, bool food, Color)
    {
        if (food)
        {
            Sprite(r, UiImage::Icons, 150, 431, 337, 661, x, y, 20, 20);
        }
        else
        {
            Sprite(r, UiImage::Icons, 433, 450, 693, 644, x, y, 20, 20);
        }
    }

    void Interest(Renderer& r, int level, float x, float y, float width, float height)
    {
        constexpr int bounds[][4] = {
            {281, 325, 534, 408}, {956, 199, 1196, 525}, {1538, 216, 2000, 514}};
        const auto& box = bounds[std::clamp(level, 0, 2)];
        Sprite(r, UiImage::Passion, box[0], box[1], box[2], box[3], x, y, width, height);
    }

    void PanelArt(Renderer& r, float x, float y, float width, float height, Color tint)
    {
        const float cap = std::min(13.f, std::min(width, height) / 3);
        const float u[] = {0, .035f, .965f, 1};
        const float xs[] = {x, x + cap, x + width - cap, x + width};
        const float ys[] = {y, y + cap, y + height - cap, y + height};
        for (int row = 0; row < 3; ++row)
        {
            for (int col = 0; col < 3; ++col)
            {
                if (!r.Image(UiImage::Panel,
                             xs[col],
                             ys[row],
                             xs[col + 1] - xs[col],
                             ys[row + 1] - ys[row],
                             {u[col], u[row], u[col + 1], u[row + 1]},
                             tint))
                {
                    r.Rect(x, y, width, height, Line);
                    r.Rect(x + 1, y + 1, width - 2, height - 2, Ink);
                    return;
                }
            }
        }
    }

    void Traits(Renderer& r, float x, float y, const ExpeditionProfile::Record& profile)
    {
        const auto field = ExpeditionProfile::FieldTraits[profile.fieldTrait];
        const auto support = ExpeditionProfile::SupportTraits[profile.supportTrait];
        r.Text(x,
               y,
               field.name + std::wstring(L"  /  ") + ExpeditionProfile::Skills[field.skill] +
                   L" +1",
               15,
               Amber);
        r.Text(x,
               y + 23,
               support.name + std::wstring(L"  /  ") + ExpeditionProfile::Skills[support.skill] +
                   L" +1",
               15,
               Amber);
    }

    void Skills(
        Renderer& r, float x, float y, float width, const ExpeditionProfile::Record& profile)
    {
        r.Text(x + 12, y, L"능력치", 14, Muted);
        r.Text(x + width - 360, y, L"관심도", 14, Muted);
        r.Text(x + width - 230, y, L"2D6", 14, Muted);
        r.Text(x + width - 150, y, L"종족", 14, Muted);
        r.Text(x + width - 91, y, L"특성", 14, Muted);
        r.Text(x + width - 42, y, L"합계", 14, Mint);
        for (int skill = 0; skill < 8; ++skill)
        {
            const float top = y + 25 + skill * 32.f;
            r.Rect(x, top, width, 29, skill % 2 == 0 ? Raised : Slot);
            r.Text(x + 12, top + 3, ExpeditionProfile::Skills[skill], 16, Text);
            Interest(r, profile.passions[skill], x + width - 364, top + 4, 49, 21);
            const auto dice = profile.dice[skill];
            r.Text(x + width - 230, top + 4, Count(dice[0]) + L" + " + Count(dice[1]), 14, Muted);
            r.Text(x + width - 146, top + 4, Signed(profile.Origin().modifiers[skill]), 14, Text);
            r.Text(x + width - 87, top + 4, Signed(profile.TraitBonus(skill)), 14, Amber);
            r.Text(x + width - 37, top + 2, Count(profile.Score(skill)), 18, Mint);
        }
    }
}

bool ExpeditionUi::Bounds::Contains(double px, double py) const
{
    return px >= x && px < x + width && py >= y && py < y + height;
}

void ExpeditionUi::BeginFrame()
{
    buttons.clear();
    panels.clear();
}

void ExpeditionUi::PointAt(Point position)
{
    pointer = position;
}

ExpeditionCommand ExpeditionUi::Hit(double x, double y) const
{
    for (auto hit = buttons.rbegin(); hit != buttons.rend(); ++hit)
    {
        if (hit->rectangle.Contains(x, y))
        {
            return hit->command;
        }
    }
    return {};
}

bool ExpeditionUi::Blocks(double x, double y) const
{
    return std::any_of(panels.begin(),
                       panels.end(),
                       [&](const Bounds& panel)
                       {
                           return panel.Contains(x, y);
                       });
}

void ExpeditionUi::Surface(Renderer& r, Bounds area, Color accent)
{
    panels.push_back(area);
    r.Rect(area.x + 3, area.y + 4, area.width, area.height, {0, 0, 0, .32f});
    PanelArt(r, area.x, area.y, area.width, area.height, {});
    r.Rect(area.x, area.y, std::min(32.f, area.width), 2, accent);
}

void ExpeditionUi::Button(Renderer& r,
                          Bounds area,
                          const std::wstring& label,
                          const wchar_t* key,
                          ExpeditionAction action,
                          int argument,
                          bool enabled,
                          bool active)
{
    const bool hovered = enabled && area.Contains(pointer.x, pointer.y);
    const Color tint = !enabled ? Dim : active || hovered ? Mint : Text;
    const Color art = !enabled            ? Color(.59f, .63f, .66f)
                      : hovered || active ? Color(.78f, 1.58f, 1.52f)
                                          : Color(1.08f, 1.13f, 1.13f);
    PanelArt(r, area.x, area.y, area.width, area.height, art);
    const float size = area.height <= 32 ? 14.f : 16.f;
    const float top = area.y + (area.height - size * 1.24f) * .5f;
    const float keyWidth = r.TextWidth(key, 12);
    Fit(r, area.x + 10, top, label, size, area.width - keyWidth - 24, tint);
    r.Text(area.x + area.width - keyWidth - 9, top + 3, key, 12, enabled ? Muted : Dim);
    if (enabled)
    {
        buttons.push_back({area, {action, argument}});
    }
}

void ExpeditionUi::Dialog(Renderer& r, Bounds area, const std::wstring& title)
{
    BeginFrame();
    r.Rect(0, 0, CanvasWidth, CanvasHeight, {.012f, .024f, .028f, .74f});
    Surface(r, area, Mint);
    r.Text(area.x + 25, area.y + 22, title, 28, Text);
    Button(r, {area.x + area.width - 122, area.y + 20, 97, 32}, L"닫기", L"ESC", Action::Back);
    r.Rect(area.x + 24, area.y + 69, area.width - 48, 1, Line);
}

void ExpeditionUi::Title(Renderer& r)
{
    r.Rect(0, 0, CanvasWidth, CanvasHeight, {.016f, .035f, .039f, .26f});
    Surface(r, {60, 108, 488, 564}, Amber);
    r.Text(92, 143, L"외곽 개척권  /  생존 원정", 16, Mint);
    r.Text(87, 174, L"LOST ORBIT", 59, Text);
    r.Text(94, 260, L"로스트 오빗", 28, Amber);
    r.Rect(95, 327, 410, 1, Line);
    r.Text(95, 352, L"버려진 개척지를 수색하고 생존자를 구조하세요.", 17, Text);
    r.Text(95, 380, L"신뢰를 얻은 동료가 다음 원정을 이어갑니다.", 17, Muted);
    Button(r, {94, 444, 420, 52}, L"새 원정 준비", L"ENTER", Action::Prepare, 0, true, true);
    Button(r, {94, 510, 264, 42}, L"모델 기록 보관소", L"V", Action::Gallery);
    Button(r, {372, 510, 142, 42}, L"종료", L"ESC", Action::Exit);
    r.Line({603, 670}, {1220, 670}, 1, Line);
    r.Text(914, 685, L"지표 영상   /   외곽 개척지", 16, Text);
}

void ExpeditionUi::Setup(Renderer& r,
                         BlenderModels& models,
                         const ExpeditionProfile::Record& profile,
                         int callsign,
                         int appearance)
{
    Dialog(r, {86, 62, 1108, 676}, L"원정 인원 배치");
    r.Text(111, 152, L"개척자 신원", 16, Mint);
    r.Rect(111, 186, 334, 237, Slot);
    r.Ellipse({278, 330}, 117, 55, 1, Line);
    r.Ellipse({278, 330}, 86, 40, 1, Line);
    r.FlushBatch();
    models.Begin(IsometricCamera{}, 0);
    models.AddPreview(
        BlenderModels::CatalogKind::Appearance, appearance, {278, 297}, 178, 188, -.4f, false);
    models.Draw(BlenderModels::DrawMode::Preview);
    r.Text(123, 387, L"외형 " + Count(appearance + 1) + L" / 128", 14, Text);
    Button(r, {338, 379, 40, 32}, L"<", L"", Action::Appearance, -1);
    Button(r, {390, 379, 40, 32}, L">", L"", Action::Appearance, 1);
    r.Text(111, 444, L"호출명", 14, Muted);
    r.Text(112, 466, ExpeditionProfile::Callsigns[callsign], 24, Text);
    Button(r, {338, 463, 92, 32}, L"변경", L"", Action::Name);
    r.Text(111, 515, L"종족", 14, Muted);
    r.Text(112, 536, profile.Origin().name, 22, Text);
    Button(r, {338, 534, 40, 32}, L"<", L"", Action::Lineage, -1);
    Button(r, {390, 534, 40, 32}, L">", L"", Action::Lineage, 1);
    Fit(r, 112, 576, profile.Origin().history, 15, 332, Muted);
    r.Text(112,
           608,
           L"최대 체력 " + Count(profile.Origin().maximumHp) +
               (profile.Origin().breathes ? L"     호흡형" : L"     비호흡형"),
           16,
           Mint);

    Skills(r, 485, 157, 683, profile);
    r.Text(485, 470, L"개인 특성", 16, Mint);
    Traits(r, 485, 502, profile);
    r.Text(485, 584, L"재굴림은 주사위와 개인 특성을 새로 정합니다.", 15, Muted);
    r.Rect(111, 648, 1057, 1, Line);
    Button(r, {485, 671, 213, 42}, L"다시 굴리기", L"R", Action::Roll);
    Button(
        r, {714, 671, 454, 42}, L"배치 확정 · 원정 출발", L"ENTER", Action::Deploy, 0, true, true);
}

void ExpeditionUi::PortraitStrip(Renderer& r,
                                 BlenderModels& models,
                                 const GameSession& game,
                                 const InspectedObject& selected)
{
    std::array<const Character*, PartyController::MaximumSlots> members{};
    for (int slot = 0; slot < PartyController::MaximumSlots; ++slot)
    {
        const float x = 24 + slot * 102.f;
        const Bounds area{x, 86, 94, 113};
        const auto* c = members[slot] = Member(game, slot);
        const bool controlled = c && c->id == game.Party().ControlledId();
        const bool inspected =
            c && selected.kind == InspectedKind::Character && selected.id == c->id;
        const bool hovered = c && area.Contains(pointer.x, pointer.y);
        const Color tint = !c                   ? Dim
                           : !c->Alive()        ? Danger
                           : !c->Conscious()    ? Amber
                           : c->controlUnlocked ? Mint
                                                : Muted;
        Surface(r, area, controlled || inspected || hovered ? tint : Line);
        r.Rect(x + 5, 92, 84, 52, controlled || hovered ? Color(.11f, .22f, .22f) : Slot);
        if (c)
        {
            buttons.push_back({area, {Action::InspectSlot, slot}});
        }
        else
        {
            r.Text(x + 42, 104, L"·", 26, Dim);
        }
    }
    r.FlushBatch();
    models.Begin(IsometricCamera{}, 0);
    for (int slot = 0; slot < PartyController::MaximumSlots; ++slot)
    {
        if (const auto* c = members[slot])
        {
            models.AddPortrait(c->appearance, {71.f + slot * 102.f, 117.f});
        }
    }
    models.Draw(BlenderModels::DrawMode::Portrait);
    for (int slot = 0; slot < PartyController::MaximumSlots; ++slot)
    {
        const float x = 24 + slot * 102.f;
        const auto* c = members[slot];
        r.Rect(x + 5, 92, 21, 20, Ink);
        r.Text(x + 11, 93, Count(slot + 1), 13, Muted);
        r.Rect(x + 1, 143, 92, 55, Ink);
        if (!c)
        {
            r.Text(x + 10, 160, L"미발견", 14, Dim);
            continue;
        }
        const bool controlled = c->id == game.Party().ControlledId();
        Fit(r, x + 8, 145, c->name, 14, 78, Text);
        const Color tint = !c->Alive() ? Danger : !c->Conscious() ? Amber : Mint;
        Meter(r, x + 8, 167, 78, 3, c->hp / c->maximumHp, tint);
        const std::wstring state = !c->Conscious()      ? Condition(*c)
                                   : controlled         ? L"직접 조종"
                                   : c->controlUnlocked ? L"조종 가능"
                                                        : L"친밀 " + Count(int(c->affinity));
        Fit(r, x + 8, 175, state, 12, 78, c->controlUnlocked || !c->Conscious() ? tint : Muted);
    }
}

void ExpeditionUi::Field(Renderer& r,
                         BlenderModels& models,
                         const GameSession& game,
                         const InspectedObject& selected,
                         bool paused,
                         bool night)
{
    const auto* actor = game.Controlled();
    const bool canAct = actor && actor->Conscious() && !game.Party().GameOver();
    const int food = game.Bag().Count(ItemKind::Food);
    const int supplies = game.Bag().Count(ItemKind::Supplies);
    const auto position = actor ? actor->position : WorldPosition{};

    Surface(r, {24, 18, 1232, 54}, Amber);
    r.Text(41, 28, L"LOST ORBIT", 25, Text);
    r.Rect(217, 30, 1, 28, Line);
    r.Text(237, 33, RegionAt(game, position), 18, Mint);
    r.Text(429,
           36,
           L"X " + std::to_wstring(std::llround(position.x)) + L"   Y " +
               std::to_wstring(std::llround(position.y)),
           14,
           Muted);
    r.Text(725, 36, L"원정 " + Timecode(game.Time()), 14, Muted);
    Button(r, {879, 29, 107, 32}, night ? L"야간" : L"주간", L"N", Action::Light);
    Button(r,
           {994, 29, 121, 32},
           paused ? L"정지 중" : L"실시간",
           L"SPACE",
           Action::Pause,
           0,
           true,
           paused);
    Button(r, {1123, 29, 116, 32}, L"메뉴", L"ESC", Action::Settings);

    PortraitStrip(r, models, game, selected);
    Surface(r, {951, 86, 305, 113}, Mint);
    r.Text(969, 99, L"공용 화물", 16, Muted);
    Button(r, {1140, 96, 100, 29}, L"열기", L"I", Action::Cargo);
    Icon(r, 971, 140, true, Mint);
    r.Text(996, 134, L"음식  " + Count(food), 18, food == 0 ? Danger : Text);
    Icon(r, 1108, 140, false, Amber);
    r.Text(1132, 134, L"물자  " + Count(supplies), 18, supplies < 2 ? Amber : Text);
    Meter(r, 970, 172, 189, 5, double(game.Bag().Total()) / Inventory::Capacity, Mint);
    r.Text(1167, 165, Count(game.Bag().Total()) + L"/" + Count(Inventory::Capacity), 12, Muted);

    if (selected.kind != InspectedKind::None && ObjectInspector::IsVisible(game, selected))
    {
        Inspect(r, models, game, selected);
    }
    else
    {
        Surface(r, {1023, 216, 233, 244}, Mint);
        r.Text(1039, 227, L"근거리 탐사 지도", 16, Text);
        Radar(r, {1065, 266, 150, 150}, game);
        Button(r, {1039, 425, 201, 27}, L"지도 확대", L"M", Action::Map);
    }

    const Character* casualty = nullptr;
    int enemies = 0;
    for (const auto& c : game.Characters())
    {
        if (!c.discovered)
        {
            continue;
        }
        if (c.life == LifeState::Downed && c.allegiance != Allegiance::Enemy && c.slot >= 0 &&
            (!casualty || c.bleedRemaining < casualty->bleedRemaining))
        {
            casualty = &c;
        }
        if (c.Conscious() && c.allegiance == Allegiance::Enemy &&
            std::hypot(c.position.x - position.x, c.position.y - position.y) <= 11)
        {
            ++enemies;
        }
    }

    if (casualty || enemies || !models.Ready())
    {
        Surface(r, {24, 216, 236, 62}, casualty ? Amber : Danger);
        if (!models.Ready())
        {
            r.Text(37, 232, L"모델 데이터 로딩 실패", 16, Danger);
        }
        else if (casualty)
        {
            Fit(r, 38, 222, L"구조 신호 · " + casualty->name, 14, 207, Amber);
            Button(r,
                   {37, 247, 207, 24},
                   Condition(*casualty),
                   L"조사",
                   Action::InspectSlot,
                   casualty->slot);
        }
        else
        {
            r.Text(38, 226, L"위험 신호", 14, Danger);
            r.Text(38, 248, L"근접 적대 개체  " + Count(enemies), 16, Text);
        }
    }

    Surface(r, {24, 625, 585, 37}, Line);
    const auto& messages = game.Messages();
    if (!messages.empty())
    {
        Fit(r, 38, 633, messages.back(), 15, 557, Text);
    }

    Surface(r, {24, 672, 1232, 108}, Amber);
    r.Text(40, 686, L"현장 지시", 15, Muted);
    const bool drafted = actor && actor->drafted;
    Fit(r,
        138,
        685,
        actor ? actor->name + L"  /  " + Condition(*actor) : L"조종 인원 없음",
        16,
        drafted ? 218.f : 388.f,
        canAct ? Mint : Amber);
    ResourceKey door;
    const auto builtDoor = game.NearbyBuiltDoor();
    const bool nearDoor = builtDoor >= 0 || game.NearbyDoor(door);
    const bool doorOpen = builtDoor >= 0 ? game.Structures()[builtDoor].open : game.DoorOpen(door);
    Button(r,
           {40, 721, 118, 42},
           nearDoor ? (doorOpen ? L"문 닫기" : L"문 열기") : L"상호작용",
           L"E",
           Action::Interact,
           0,
           canAct);
    Button(r, {166, 721, 111, 42}, L"따라오기", L"F", Action::Follow, 0, canAct);
    Button(r, {285, 721, 88, 42}, L"대기", L"H", Action::Hold, 0, canAct);
    Button(r, {381, 721, 88, 42}, L"채집", L"G", Action::Gather, 0, canAct);
    Button(r,
           {477, 721, 87, 42},
           L"식사",
           L"B",
           Action::Eat,
           0,
           canAct && food > 0 && actor->hp < actor->maximumHp);
    r.Rect(588, 686, 1, 78, Line);
    if (drafted)
    {
        r.Text(375, 685, L"우클릭 이동 / 집중 사격", 14, Muted);
    }
    Button(r,
           {610, 680, 143, 32},
           drafted ? L"전술 해제" : L"전술 소집",
           L"Z",
           Action::Draft,
           0,
           canAct,
           drafted);
    Button(r,
           {761, 680, 150, 32},
           drafted && !actor->fireAtWill ? L"사격 금지" : L"자유 사격",
           L"",
           Action::FireAtWill,
           0,
           canAct && drafted);
    Button(r, {919, 680, 95, 32}, L"정지", L"", Action::StopOrder, 0, canAct && drafted);
    Button(r, {1022, 680, 104, 32}, L"건축", L"P", Action::BuildingMode, 0, canAct);
    Button(r, {1134, 680, 104, 32}, L"치료", L"O", Action::Health);
    Button(r, {610, 721, 117, 42}, L"대원", L"TAB", Action::Crew);
    Button(r, {735, 721, 117, 42}, L"화물", L"I", Action::Cargo);
    Button(r, {860, 721, 117, 42}, L"지도", L"M", Action::Map);
    Button(r, {985, 721, 117, 42}, L"기록", L"J", Action::Log);
    Button(r, {1110, 721, 128, 42}, L"조작 안내", L"F1", Action::Help);

    if (actor && !actor->Conscious() && !game.Party().GameOver())
    {
        Surface(r, {416, 480, 424, 66}, Amber);
        r.Text(434, 492, L"구조 신호 송신 중", 20, Amber);
        r.Text(434, 520, L"의식 있는 동료의 처치를 기다리는 중입니다.", 15, Text);
    }
}

void ExpeditionUi::Inspect(Renderer& r,
                           BlenderModels& models,
                           const GameSession& game,
                           const InspectedObject& selected)
{
    const auto* actor = game.Controlled();
    const bool canAct = actor && actor->Conscious();
    Surface(r, {951, 216, 305, 364}, Amber);
    r.Text(971, 230, L"현장 조사", 15, Mint);
    Button(r, {1155, 225, 85, 29}, L"닫기", L"X", Action::CloseInspector);
    r.Rect(969, 266, 270, 1, Line);
    const auto title = [&](const std::wstring& name, const std::wstring& detail)
    {
        Fit(r, 971, 283, name, 23, 269, Text);
        Fit(r, 972, 321, detail, 14, 267, Muted);
    };

    switch (selected.kind)
    {
        case InspectedKind::Character:
        {
            const auto* c = game.Find(selected.id);
            if (!c)
            {
                title(L"신호 소실", L"이 인물의 위치를 확인할 수 없습니다.");
                return;
            }
            const auto relation = c->allegiance == Allegiance::Party   ? L"원정대"
                                  : c->allegiance == Allegiance::Enemy ? L"적대"
                                                                       : L"중립";
            title(c->name,
                  std::wstring(relation) +
                      (c->kind == CreatureKind::Monster ? L"  /  야수" : L"  /  인격체"));
            r.Text(972,
                   355,
                   L"체력  " + Count(int(c->hp)) + L" / " + Count(int(c->maximumHp)),
                   15,
                   Text);
            Meter(r, 973, 384, 263, 5, c->hp / c->maximumHp, c->Conscious() ? Mint : Danger);
            Fit(r, 972, 404, Condition(*c), 16, 266, c->Conscious() ? Mint : Amber);
            if (c->life == LifeState::Downed)
            {
                const int supplies = game.Bag().Count(ItemKind::Supplies);
                const bool treatable = supplies >= 2 || !c->emergencyAidUsed;
                Button(
                    r, {972, 444, 264, 32}, L"구조", L"T", Action::Rescue, 0, canAct && treatable);
                if (c->allegiance != Allegiance::Party)
                {
                    Button(r, {972, 520, 264, 31}, L"처형", L"K", Action::Execute, 0, canAct);
                }
                const wchar_t* help = supplies >= 2 ? L"치료에 물자 2개를 사용합니다."
                                      : treatable   ? L"물자 부족 · 응급 지혈 가능"
                                                    : L"물자 부족 · 치료에는 물자 2개 필요";
                Fit(r, 972, 553, help, 14, 264, Amber);
            }
            else if (c->Conscious() && c->allegiance == Allegiance::Enemy)
            {
                Button(r,
                       {972, 477, 264, 38},
                       L"집중 사격",
                       L"우클릭",
                       Action::FocusFire,
                       0,
                       canAct && actor->drafted,
                       actor && actor->focusTarget == c->id);
            }
            else if (c->Conscious() && c->allegiance == Allegiance::Party)
            {
                r.Text(972,
                       434,
                       L"친밀도 " + Count(int(c->affinity)) + L" / 100  ·  " +
                           (c->controlUnlocked ? L"조종 해금" : L"조종 잠김"),
                       14,
                       Amber);
                if (c->id != game.Party().ControlledId())
                {
                    const int food = game.Bag().Count(ItemKind::Food);
                    const int talkDelay = int(std::ceil(c->nextConversation - game.Time()));
                    const int giftDelay = int(std::ceil(c->nextFoodGift - game.Time()));
                    Button(r,
                           {972, 477, 125, 38},
                           talkDelay > 0 ? Count(talkDelay) + L"초" : L"대화",
                           L"Y",
                           Action::Talk,
                           0,
                           canAct && talkDelay <= 0);
                    Button(r,
                           {1106, 477, 130, 38},
                           giftDelay > 0 ? Count(giftDelay) + L"초" : L"음식 선물",
                           L"U",
                           Action::Gift,
                           0,
                           canAct && food > 0 && giftDelay <= 0);
                    r.Text(972,
                           533,
                           food ? L"대화 +10   /   음식 1개 +20" : L"선물할 음식이 없습니다.",
                           14,
                           food ? Muted : Amber);
                }
            }
            return;
        }
        case InspectedKind::Corpse:
        {
            const auto* corpse = game.FindCorpse(selected.id);
            if (!corpse)
            {
                title(L"신호 소실", L"시체 위치를 확인할 수 없습니다.");
                return;
            }
            const bool hasLoot = corpse->loot.Total() > 0;
            const bool hasRoom = game.Bag().Total() < Inventory::Capacity;
            title(corpse->name, hasLoot ? L"시체  /  수색 가능" : L"시체  /  수색 완료");
            r.Text(972, 363, L"음식  " + Count(corpse->loot.Count(ItemKind::Food)), 18, Mint);
            r.Text(972, 401, L"물자  " + Count(corpse->loot.Count(ItemKind::Supplies)), 18, Amber);
            Button(r,
                   {972, 477, 264, 38},
                   L"소지품 수색",
                   L"L",
                   Action::Loot,
                   0,
                   canAct && hasLoot && hasRoom);
            if (!hasRoom && hasLoot)
            {
                r.Text(972, 535, L"공용 화물이 가득 찼습니다.", 14, Amber);
            }
            return;
        }
        case InspectedKind::Resource:
        {
            const auto* prop = ObjectInspector::FindProp(game, selected.resource);
            if (!prop)
            {
                title(L"신호 소실", L"현재 탐사 범위를 벗어났습니다.");
                return;
            }
            const bool tree = prop->kind == PropKind::Tree;
            const bool harvestable = prop->kind != PropKind::Grass;
            const double hp = game.ResourceHealth(selected.resource);
            title(tree          ? L"개척지 수목"
                  : harvestable ? L"광물 노두"
                                : L"지표 식생",
                  tree          ? L"획득물  /  목재"
                  : harvestable ? L"획득물  /  광물"
                                : L"환경 식생");
            if (harvestable)
            {
                r.Text(972, 366, L"채집 잔량  " + Count(int(std::ceil(hp))) + L" / 3", 16, Text);
                Meter(r, 973, 399, 263, 5, hp / 3, Amber);
                Button(r,
                       {972, 477, 264, 38},
                       L"자원 채집",
                       L"E",
                       Action::Harvest,
                       0,
                       canAct && hp > 0);
            }
            return;
        }
        case InspectedKind::Prefab:
        {
            const auto* prefab = ObjectInspector::FindPrefab(game, selected.resource);
            if (!prefab)
            {
                title(L"신호 소실", L"현재 탐사 범위를 벗어났습니다.");
                return;
            }
            const int species = FaunaCatalog::Species(prefab->index);
            const auto type = species >= 0          ? L"지역 동물  /  중립"
                              : prefab->index < 24  ? L"개척지 시설"
                              : prefab->index >= 35 ? L"탐사 차량"
                                                    : L"환경 생물";
            title(models.Label(BlenderModels::CatalogKind::Prefab, prefab->index), type);
            Fit(r, 972, 366, RegionAt(game, prefab->position), 16, 265, Mint);
            if (prefab->index < 24)
            {
                const auto* contents = game.BuildingLoot(selected.resource);
                const auto progress = game.SearchProgress(selected.resource);
                if (progress >= 0)
                {
                    r.Text(
                        972, 391, progress == 0 ? L"보급함 접근 중" : L"보급함 수색 중", 15, Mint);
                    Meter(r, 972, 421, 264, 5, progress, Mint);
                }
                else if (!contents)
                {
                    r.Text(972, 404, L"보급함 미확인", 15, Muted);
                    Button(r, {972, 477, 264, 38}, L"시설 수색", L"E", Action::Search, 0, canAct);
                }
                else
                {
                    const bool nearby = game.AtBuildingCache(selected.resource);
                    const bool room = game.Bag().Total() < Inventory::Capacity;
                    const int food = contents->Count(ItemKind::Food);
                    const int supplies = contents->Count(ItemKind::Supplies);
                    Fit(r,
                        972,
                        402,
                        L"보급함 · 식량 " + Count(food) + L"   물자 " + Count(supplies),
                        15,
                        264,
                        Mint);
                    r.Text(972,
                           435,
                           !room                ? L"공용 화물 가득 참"
                           : !contents->Total() ? L"보급함이 비었습니다."
                                                : L"선택한 물품을 공용 화물로 이동",
                           14,
                           Muted);
                    if (nearby)
                    {
                        Button(r,
                               {972, 477, 126, 38},
                               L"식량 회수",
                               L"",
                               Action::TakeFood,
                               0,
                               canAct && room && food > 0);
                        Button(r,
                               {1107, 477, 129, 38},
                               L"물자 회수",
                               L"",
                               Action::TakeSupplies,
                               0,
                               canAct && room && supplies > 0);
                    }
                    else
                    {
                        Button(r,
                               {972, 477, 264, 38},
                               L"보급함 접근",
                               L"E",
                               Action::Search,
                               0,
                               canAct && contents->Total() > 0);
                    }
                }
                return;
            }
            Button(r, {972, 477, 264, 38}, L"모델 기록 보관소", L"V", Action::Gallery);
            return;
        }
        case InspectedKind::Construction:
        {
            if (selected.id < 0 ||
                static_cast<std::size_t>(selected.id) >= game.Structures().size())
            {
                return;
            }
            const auto& piece = game.Structures()[selected.id];
            title(piece.kind == BuildKind::Floor  ? L"조립식 바닥"
                  : piece.kind == BuildKind::Wall ? L"조립식 벽"
                                                  : L"조립식 문",
                  L"원정대 건축");
            if (piece.kind == BuildKind::Door)
            {
                Button(r,
                       {972, 477, 264, 38},
                       piece.open ? L"문 닫기" : L"문 열기",
                       L"E",
                       Action::ToggleBuiltDoor,
                       selected.id,
                       canAct && std::hypot(actor->position.x - piece.center.x,
                                            actor->position.y - piece.center.y) < 1.8);
            }
            return;
        }
        case InspectedKind::Drop:
        {
            for (const auto& drop : game.Drops())
            {
                if (drop.id == selected.id)
                {
                    title(drop.label,
                          drop.kind == ItemKind::Food ? L"회수품  /  음식" : L"회수품  /  물자");
                    r.Text(972, 371, L"수량  " + Count(drop.amount), 18, Amber);
                    r.Text(972, 413, L"의식 있는 대원이 가까이서 회수합니다.", 14, Muted);
                    return;
                }
            }
            title(L"회수 완료", L"이 물품은 현장에 남아 있지 않습니다.");
            return;
        }
        default:
            return;
    }
}

void ExpeditionUi::Radar(Renderer& r, Bounds area, const GameSession& game)
{
    r.Rect(area.x, area.y, area.width, area.height, Slot);
    const auto* actor = game.Controlled();
    const auto pos = actor ? actor->position : WorldPosition{};
    const double span = (2 * ChunkWorld::LoadRadius + 1) * WorldChunk::Size;
    const double left =
        (std::floor(pos.x / WorldChunk::Size) - ChunkWorld::LoadRadius) * WorldChunk::Size;
    const double top =
        (std::floor(pos.y / WorldChunk::Size) - ChunkWorld::LoadRadius) * WorldChunk::Size;
    const auto project = [&](WorldPosition position) -> Point
    {
        return {area.x + area.width * float((position.x - left) / span),
                area.y + area.height * float((position.y - top) / span)};
    };
    const Color terrain[] = {{.13f, .23f, .19f},
                             {.14f, .22f, .28f},
                             {.27f, .20f, .13f},
                             {.25f, .17f, .24f},
                             {.19f, .22f, .23f},
                             {.19f, .19f, .27f}};
    const float cell = area.width / (2 * ChunkWorld::LoadRadius + 1);
    for (const auto& entry : game.World().Chunks())
    {
        const auto& chunk = entry.second;
        const auto point =
            project({double(chunk.x) * WorldChunk::Size, double(chunk.y) * WorldChunk::Size});
        if (area.Contains(point.x, point.y))
        {
            r.Rect(point.x + 1, point.y + 1, cell - 2, cell - 2, terrain[chunk.theme]);
            for (const auto& prefab : chunk.prefabs)
            {
                if (prefab.index < 24)
                {
                    const Point landmark = project(prefab.position);
                    if (area.Contains(landmark.x, landmark.y))
                    {
                        r.Rect(landmark.x - 1, landmark.y - 1, 3, 3, Muted);
                    }
                }
            }
        }
    }
    for (const auto& c : game.Characters())
    {
        const Point point = project(c.position);
        if (!c.discovered || !c.Alive() || !game.IsPositionVisible(c.position) ||
            !area.Contains(point.x, point.y))
        {
            continue;
        }
        const bool controlled = c.id == game.Party().ControlledId();
        const Color tint = c.life == LifeState::Downed         ? Amber
                           : c.allegiance == Allegiance::Enemy ? Danger
                                                               : Mint;
        if (controlled)
        {
            r.Ellipse(point, 8, 8, 1.5f, tint);
        }
        r.Rect(point.x - 2, point.y - 2, 5, 5, tint);
    }
    r.Rect(area.x, area.y, area.width, 1, Line);
    r.Rect(area.x, area.y + area.height - 1, area.width, 1, Line);
    r.Rect(area.x, area.y, 1, area.height, Line);
    r.Rect(area.x + area.width - 1, area.y, 1, area.height, Line);
}

void ExpeditionUi::Panel(Renderer& r,
                         const GameSession& game,
                         ExpeditionView view,
                         int crewSlot,
                         int logPage,
                         const PostProcessSettings& effects,
                         bool night)
{
    switch (view)
    {
        case ExpeditionView::Crew:
            Crew(r, game, crewSlot);
            return;
        case ExpeditionView::Cargo:
            Cargo(r, game);
            return;
        case ExpeditionView::Help:
            Help(r);
            return;
        case ExpeditionView::Log:
            Log(r, game, logPage);
            return;
        case ExpeditionView::Pause:
            Pause(r, effects, night);
            return;
        case ExpeditionView::Map:
        {
            Dialog(r, {242, 69, 796, 662}, L"탐사 지도");
            Radar(r, {283, 164, 516, 516}, game);
            const auto* actor = game.Controlled();
            const auto pos = actor ? actor->position : WorldPosition{};
            r.Text(825, 174, L"현재 탐사 권역", 17, Text);
            Fit(r, 825, 206, RegionAt(game, pos), 17, 172, Mint);
            r.Text(825, 244, L"X  " + std::to_wstring(std::llround(pos.x)), 16, Muted);
            r.Text(825, 272, L"Y  " + std::to_wstring(std::llround(pos.y)), 16, Muted);
            r.Rect(825, 316, 165, 1, Line);
            const wchar_t* legend[] = {L"원정대", L"기절 인원", L"적대 개체", L"시설"};
            const Color colors[] = {Mint, Amber, Danger, Muted};
            for (int i = 0; i < 4; ++i)
            {
                const float y = 344 + i * 39.f;
                r.Rect(826, y + 9, 8, 8, colors[i]);
                r.Text(850, y, legend[i], 16, Text);
            }
            r.Text(825, 647, L"일시정지", 15, Amber);
            return;
        }
        default:
            return;
    }
}

void ExpeditionUi::Crew(Renderer& r, const GameSession& game, int selectedSlot)
{
    Dialog(r, {108, 83, 1064, 634}, L"원정대 명부");
    for (int slot = 0; slot < PartyController::MaximumSlots; ++slot)
    {
        const float y = 172 + slot * 52.f;
        const auto* member = Member(game, slot);
        const std::wstring status = !member                   ? L""
                                    : !member->Alive()        ? L"사망"
                                    : !member->Conscious()    ? L"기절"
                                    : member->controlUnlocked ? L"해금"
                                                              : L"잠김";
        Button(r,
               {132, y, 298, 43},
               Count(slot + 1) + L"   " + (member ? member->name : L"미발견"),
               status.c_str(),
               Action::DossierSlot,
               slot,
               member != nullptr,
               slot == selectedSlot);
    }
    const auto* member = Member(game, selectedSlot);
    if (!member)
    {
        r.Text(465, 184, L"탐사 중 발견한 인원이 명부에 등록됩니다.", 18, Muted);
        return;
    }
    Fit(r, 465, 170, member->name, 25, 450, Text);
    const bool controlled = member->id == game.Party().ControlledId();
    Button(r,
           {983, 171, 165, 36},
           controlled ? L"직접 조종 중" : L"조종 전환",
           L"",
           Action::ControlSlot,
           selectedSlot,
           !controlled && member->Conscious() && member->controlUnlocked);
    const bool party = member->allegiance == Allegiance::Party;
    r.Text(466,
           216,
           (party ? L"원정대" : L"구조 대상") + std::wstring(L"   /   ") + Condition(*member),
           16,
           member->Conscious() ? Mint : Amber);
    const std::wstring order = !party ? L"구조 대기" : controlled ? L"수동" : Order(member->order);
    r.Text(466,
           249,
           L"체력  " + Count(int(member->hp)) + L" / " + Count(int(member->maximumHp)) +
               L"      친밀도  " + Count(int(member->affinity)) + L" / 100" + L"      지시  " +
               order,
           16,
           Text);
    if (member->profile)
    {
        const auto& profile = *member->profile;
        r.Text(466,
               288,
               std::wstring(profile.Origin().name) +
                   (profile.Origin().breathes ? L"   /   호흡형" : L"   /   비호흡형"),
               16,
               Muted);
        Skills(r, 465, 327, 683, profile);
        Traits(r, 466, 622, profile);
        Interest(r, 0, 783, 628, 30, 17);
        r.Text(817, 625, L"관심 없음", 13, Muted);
        Interest(r, 1, 901, 627, 30, 18);
        r.Text(934, 625, L"관심", 13, Muted);
        Interest(r, 2, 986, 627, 41, 18);
        r.Text(1030, 625, L"열정", 13, Muted);
    }
}

void ExpeditionUi::Medical(Renderer& r, const GameSession& game, int patient)
{
    Dialog(r, {276, 128, 728, 514}, L"부상과 치료");
    const auto* c = game.Find(patient);
    const auto* medic = game.Controlled();
    if (!c || !c->Alive())
    {
        r.Text(301, 228, L"치료할 수 있는 대원을 선택하세요.", 17, Muted);
        return;
    }
    Sprite(r, UiImage::Icons, 770, 435, 997, 655, 302, 226, 46, 46);
    Fit(r, 362, 221, c->name, 22, 297, Text);
    Fit(r, 362, 255, Condition(*c), 15, 338, Amber);
    r.Text(725, 221, L"체력 " + Count(int(c->hp)) + L" / " + Count(int(c->maximumHp)), 16, Mint);
    Meter(r, 726, 257, 230, 5, c->hp / c->maximumHp, Mint);
    const int supply = game.Bag().Count(ItemKind::Supplies);
    const bool canTreat = medic && medic->Conscious() && !game.Party().GameOver();
    for (int index = 0; index < static_cast<int>(BodyPart::Count); ++index)
    {
        const float y = 294.f + index * 53;
        const auto& wound = c->wounds[index];
        r.Rect(302, y, 676, 46, index % 2 == 0 ? Slot : Raised);
        r.Text(316, y + 11, BodyPartLabels[index], 16, Text);
        r.Text(465,
               y + 12,
               wound.damage <= 0 ? L"이상 없음"
               : wound.bandaged  ? L"붕대 감음"
                                 : L"열린 상처",
               15,
               wound.damage <= 0 || wound.bandaged ? Mint : Danger);
        Button(r,
               {804, y + 5, 157, 36},
               L"붕대 감기",
               L"물자 1",
               Action::Bandage,
               index,
               canTreat && supply > 0 && wound.damage > 0 && !wound.bandaged);
    }
    r.Text(304, 534, L"공용 물자 " + Count(supply) + L"개", 16, Amber);
    const bool needsAid = !c->Conscious() || c->hp < c->maximumHp * .7;
    Button(r,
           {704, 520, 274, 42},
           L"치료 요청",
           L"물자 2",
           Action::Rescue,
           0,
           canTreat && medic != c && needsAid && (supply >= 2 || !c->emergencyAidUsed));
    Fit(r,
        304,
        582,
        L"대원을 지정해 처치를 요청합니다. 붕대는 상처를 감싸고 기절 대원의 시간을 벌어 줍니다.",
        15,
        670,
        Muted);
}

void ExpeditionUi::BuildMenu(Renderer& r, const GameSession& game, BuildKind kind, bool rotated)
{
    Surface(r, {24, 292, 238, 245}, Amber);
    r.Text(40, 305, L"현장 건축", 20, Text);
    static constexpr const wchar_t* labels[] = {L"바닥", L"벽", L"문"};
    for (int i = 0; i < 3; ++i)
    {
        const auto piece = static_cast<BuildKind>(i);
        const int cost = PlacedStructure{piece, {}}.Cost();
        Button(r,
               {40, 348.f + i * 38, 206, 34},
               labels[i] + std::wstring(L" · 물자 ") + Count(cost),
               Count(i + 1).c_str(),
               Action::BuildPiece,
               i,
               true,
               piece == kind);
    }
    Button(r,
           {40, 466, 206, 32},
           rotated ? L"세로 배치" : L"가로 배치",
           L"R",
           Action::BuildRotate,
           0,
           kind != BuildKind::Floor);
    r.Text(40, 505, L"좌클릭 배치 · 우클릭 종료", 14, Muted);
    r.Text(150, 309, L"물자 " + Count(game.Bag().Count(ItemKind::Supplies)), 14, Amber);
}

void ExpeditionUi::Cargo(Renderer& r, const GameSession& game)
{
    Dialog(r, {284, 153, 712, 494}, L"공용 화물");
    const auto& bag = game.Bag();
    r.Text(310, 247, L"적재량", 16, Muted);
    r.Text(787, 239, Count(bag.Total()) + L" / " + Count(Inventory::Capacity), 23, Text);
    Meter(r,
          310,
          283,
          660,
          8,
          double(bag.Total()) / Inventory::Capacity,
          bag.Total() == Inventory::Capacity ? Amber : Mint);
    r.Rect(310, 322, 660, 78, Raised);
    Icon(r, 332, 343, true, Mint);
    r.Text(365, 331, L"음식", 20, Text);
    r.Text(365, 368, L"식사에 1개를 사용해 체력 20을 회복", 15, Muted);
    r.Text(758, 347, Count(bag.Count(ItemKind::Food)), 23, Mint);
    const auto* actor = game.Controlled();
    Button(r,
           {832, 341, 120, 38},
           L"식사",
           L"B",
           Action::Eat,
           0,
           actor && actor->Conscious() && actor->hp < actor->maximumHp &&
               bag.Count(ItemKind::Food) > 0);
    r.Rect(310, 414, 660, 78, Raised);
    Icon(r, 332, 435, false, Amber);
    r.Text(365, 423, L"기본 물자", 20, Text);
    r.Text(365, 460, L"목재·광물·전리품으로 보충 · 치료 1회에 2개", 15, Muted);
    r.Text(758, 439, Count(bag.Count(ItemKind::Supplies)), 23, Amber);
    if (bag.Total() == Inventory::Capacity)
    {
        r.Text(310, 532, L"적재 한도 도달 · 남은 회수품은 현장에 있습니다.", 15, Amber);
    }
    r.Text(310, 594, L"화물 확인 중에는 원정 시간이 흐르지 않습니다.", 15, Muted);
}

void ExpeditionUi::Log(Renderer& r, const GameSession& game, int page)
{
    Dialog(r, {215, 111, 850, 578}, L"원정 기록");
    const auto& messages = game.Messages();
    constexpr int perPage = LogPageSize;
    const int count = static_cast<int>(messages.size());
    const int last = std::max(0, count - page * perPage);
    for (int i = last - 1, row = 0; i >= std::max(0, last - perPage); --i, ++row)
    {
        const float y = 200.f + row * 36.f;
        r.Rect(241, y, 798, 32, row % 2 ? Slot : Raised);
        r.Rect(251, y + 13, 5, 5, row == 0 && page == 0 ? Amber : Mint);
        Fit(r, 269, y + 5, messages[i], 16, 745, Text);
    }
    if (messages.empty())
    {
        r.Text(251, 210, L"아직 기록된 사건이 없습니다.", 16, Muted);
    }
    const int pages = std::max(1, (count + perPage - 1) / perPage);
    r.Text(241, 631, L"최근 기록  " + Count(page + 1) + L" / " + Count(pages), 16, Muted);
    Button(r, {743, 624, 142, 39}, L"더 최근", L"<", Action::LogPage, -1, page > 0);
    Button(r, {897, 624, 142, 39}, L"더 이전", L">", Action::LogPage, 1, page + 1 < pages);
}

void ExpeditionUi::Help(Renderer& r)
{
    Dialog(r, {220, 109, 840, 582}, L"조작 안내");

    struct Instruction
    {
        const wchar_t* key;
        const wchar_t* description;
    };

    const Instruction instructions[] = {
        {L"WASD · 방향키", L"이동 · 직접 작업 취소"},
        {L"마우스 좌클릭", L"인물·자원·회수품 조사"},
        {L"1–9 · 상단 초상화", L"숫자 키로 조종 전환 · 초상화로 동료 조사"},
        {L"E", L"문 열기·닫기 / 선택 대상 상호작용"},
        {L"Q / C", L"구르기 / 바라보는 방향의 낮은 바위 넘기"},
        {L"T / K / L", L"치료 / 처형 / 시체 수색"},
        {L"Y / U", L"대화 / 음식 선물"},
        {L"F / H / G", L"동료 따라오기 / 대기 / 채집"},
        {L"O / P", L"부상·치료 / 바닥·벽·문 건축"},
        {L"TAB / I / M / J", L"대원 / 화물 / 지도 / 기록"},
        {L"SPACE / ESC", L"원정 일시정지 / 메뉴"},
        {L"Z / 마우스 우클릭", L"전술 소집 / 이동 지시 또는 집중 사격"}};
    for (int i = 0; i < int(std::size(instructions)); ++i)
    {
        const float y = 199 + i * 40.f;
        r.Rect(246, y, 788, 36, i % 2 ? Slot : Raised);
        r.Text(262, y + 7, instructions[i].key, 15, Mint);
        r.Text(487, y + 6, instructions[i].description, 16, Text);
    }
}

void ExpeditionUi::Pause(Renderer& r, const PostProcessSettings& effects, bool night)
{
    Dialog(r, {286, 105, 708, 590}, L"원정 일시정지");
    r.Text(312, 193, L"화면 설정", 18, Mint);
    Button(r, {312, 237, 313, 41}, night ? L"조명 · 야간" : L"조명 · 주간", L"N", Action::Light);
    Button(r,
           {641, 237, 327, 41},
           effects.enabled ? L"후처리 · 켜짐" : L"후처리 · 꺼짐",
           L"F2",
           Action::PostProcess);
    Button(r,
           {312, 293, 313, 41},
           effects.bloomStrength > 0 ? L"블룸 · 켜짐" : L"블룸 · 꺼짐",
           L"F5",
           Action::Bloom);
    Button(r,
           {641, 293, 327, 41},
           effects.vignetteStrength > 0 ? L"비네트 · 켜짐" : L"비네트 · 꺼짐",
           L"F3",
           Action::Vignette);
    Button(r,
           {312, 349, 313, 41},
           effects.edgeBlurStrength > 0 ? L"주변부 블러 · 켜짐" : L"주변부 블러 · 꺼짐",
           L"F4",
           Action::Blur);
    Button(r, {641, 349, 327, 41}, L"후처리 설정 초기화", L"F6", Action::ResetEffects);

    wchar_t exposure[24]{};
    std::swprintf(exposure, std::size(exposure), L"노출  %.2f", double(effects.exposure));
    r.Text(313, 428, exposure, 17, Text);
    Button(r, {470, 422, 68, 34}, L"−", L"[", Action::Exposure, -1);
    Button(r, {553, 422, 72, 34}, L"+", L"]", Action::Exposure, 1);

    r.Rect(312, 487, 656, 1, Line);
    Button(r, {312, 519, 656, 44}, L"원정 재개", L"ESC", Action::Back, 0, true, true);
    Button(r, {312, 581, 313, 44}, L"모델 기록 보관소", L"V", Action::Gallery);
    Button(r, {641, 581, 327, 44}, L"게임 종료", L"", Action::Exit);
}

void ExpeditionUi::Lost(Renderer& r)
{
    BeginFrame();
    r.Rect(0, 0, CanvasWidth, CanvasHeight, {.020f, .022f, .024f, .71f});
    Surface(r, {356, 240, 568, 314}, Danger);
    r.Text(389, 272, L"생존 신호 단절", 17, Danger);
    r.Text(387, 312, L"원정 종료", 39, Text);
    r.Text(389, 380, L"조종을 승계할 수 있는 생존자가 없습니다.", 17, Muted);
    Button(r, {389, 455, 300, 51}, L"새 원정 준비", L"R", Action::Prepare, 0, true, true);
    Button(r, {703, 455, 188, 51}, L"첫 화면", L"ESC", Action::Back);
}

void ExpeditionUi::Gallery(Renderer& r,
                           BlenderModels& models,
                           const std::vector<std::pair<BlenderModels::CatalogKind, int>>& entries,
                           int tab,
                           int page,
                           float angle,
                           bool cutaway,
                           double animationTime)
{
    const int pages = std::max(1, static_cast<int>((entries.size() + 5) / 6));
    Surface(r, {24, 18, 1232, 111}, Amber);
    r.Text(41, 28, L"모델 기록 보관소", 26, Text);
    r.Text(288, 39, L"블렌더 자산 열람", 15, Muted);
    Button(r, {1120, 32, 118, 34}, L"돌아가기", L"V", Action::Back);
    const wchar_t* tabs[] = {
        L"인물", L"공용 파트", L"건축·가구", L"장비·물품", L"환경·차량", L"지역 동물", L"동작"};
    for (int i = 0; i < int(std::size(tabs)); ++i)
    {
        Button(r,
               {41 + i * 171.f, 82, 160, 32},
               tabs[i],
               Count(i + 1).c_str(),
               Action::GalleryTab,
               i,
               true,
               i == tab);
    }
    for (int cell = 0; cell < 6; ++cell)
    {
        const float x = 24 + (cell % 3) * 414.f;
        const float y = 147 + (cell / 3) * 264.f;
        Surface(r, {x, y, 404, 248}, Line);
        r.Ellipse({x + 202, y + 136}, 120, 33, 1, Line);
    }
    r.FlushBatch();
    models.Begin(IsometricCamera{}, 0);
    for (int cell = 0; cell < 6 && page * 6 + cell < int(entries.size()); ++cell)
    {
        const auto& entry = entries[page * 6 + cell];
        models.AddPreview(entry.first,
                          entry.second,
                          {226 + (cell % 3) * 414.f, 245 + (cell / 3) * 264.f},
                          342,
                          168,
                          angle,
                          cutaway,
                          animationTime);
    }
    models.Draw(BlenderModels::DrawMode::Preview);
    for (int cell = 0; cell < 6 && page * 6 + cell < int(entries.size()); ++cell)
    {
        const auto& entry = entries[page * 6 + cell];
        const float x = 43 + (cell % 3) * 414.f;
        const float y = 335 + (cell / 3) * 264.f;
        Fit(r, x, y, models.Label(entry.first, entry.second), 17, 358, Text);
        Fit(r, x, y + 26, models.AssetName(entry.first, entry.second), 12, 358, Muted);
    }
    if (!models.Ready())
    {
        r.Text(472, 394, L"모델 데이터 로딩 실패", 25, Danger);
    }
    Surface(r, {24, 677, 1232, 105}, Mint);
    r.Text(42,
           692,
           L"페이지 " + Count(page + 1) + L" / " + Count(pages) + L"    ·    " +
               Count(static_cast<int>(entries.size())) + L"개 항목",
           18,
           Text);
    Button(r, {42, 730, 122, 35}, L"왼쪽 회전", L"Q", Action::Rotate, -1);
    Button(r, {177, 730, 122, 35}, L"오른쪽 회전", L"E", Action::Rotate, 1);
    Button(r, {312, 730, 171, 35}, cutaway ? L"건물 단면" : L"건물 전체", L"C", Action::Cutaway);
    Button(r, {948, 730, 135, 35}, L"이전", L"<", Action::GalleryPage, -1);
    Button(r, {1096, 730, 142, 35}, L"다음", L">", Action::GalleryPage, 1);
}
