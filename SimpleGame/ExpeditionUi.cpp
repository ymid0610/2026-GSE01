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
    const Color Ink(.028f, .052f, .100f, .97f);
    const Color Raised(.065f, .115f, .190f, .98f);
    const Color Slot(.040f, .075f, .130f);
    const Color Line(.19f, .32f, .45f);
    const Color Text(.94f, .95f, .90f);
    const Color Muted(.67f, .78f, .86f);
    const Color Mint(.56f, .88f, .96f);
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
            case CompanionOrder::AtBase:
                return L"거점 대기";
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

    void PanelArt(Renderer& r,
                  float x,
                  float y,
                  float width,
                  float height,
                  Color tint,
                  UiImage image = UiImage::Panel)
    {
        const float cap = std::min(13.f, std::min(width, height) / 3);
        const float inset = image == UiImage::Button ? .08f : .04f;
        const float u[] = {0, inset, 1 - inset, 1};
        const float xs[] = {x, x + cap, x + width - cap, x + width};
        const float ys[] = {y, y + cap, y + height - cap, y + height};
        for (int row = 0; row < 3; ++row)
        {
            for (int col = 0; col < 3; ++col)
            {
                if (!r.Image(image,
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

    void Skills(Renderer& r,
                float x,
                float y,
                float width,
                const ExpeditionProfile::Record& profile,
                bool showProgress = false)
    {
        r.Text(x + 12, y, L"능력치", 14, Muted);
        if (showProgress)
        {
            r.Text(x + 130, y, L"성장 · 경험치", 14, Muted);
        }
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
            if (showProgress)
            {
                const bool maxed = profile.Mastered(skill);
                const auto xp = Count(int(profile.experience[skill])) + L"/" +
                                Count(int(std::ceil(profile.NextLevelXp(skill))));
                r.Text(x + 130,
                       top + 4,
                       maxed ? L"최대" : L"+" + Count(profile.levels[skill]) + L"  ·  " + xp,
                       14,
                       Muted);
            }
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
                      : hovered || active ? Color(.85f, 1.20f, 1.18f)
                                          : Color(1.08f, 1.13f, 1.13f);
    PanelArt(r, area.x, area.y, area.width, area.height, art, UiImage::Button);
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
    std::vector<const Character*> members;
    for (int slot = 0; slot < PartyController::MaximumSlots; ++slot)
    {
        const auto* c = Member(game, slot);
        if (c && c->allegiance == Allegiance::Party)
        {
            members.push_back(c);
        }
    }
    if (members.empty())
    {
        return;
    }
    constexpr float Width = 84, Gap = 10, Top = 18, Height = 104;
    // 파티원이 추가되어도 전체 묶음의 중심이 화면 가운데에 유지된다.
    const float left = (CanvasWidth - (members.size() * (Width + Gap) - Gap)) * .5f;
    for (std::size_t index = 0; index < members.size(); ++index)
    {
        const auto* c = members[index];
        const float x = left + index * (Width + Gap);
        const Bounds area{x, Top, Width, Height};
        const bool controlled = c->id == game.Party().ControlledId();
        const bool inspected = selected.kind == InspectedKind::Character && selected.id == c->id;
        const bool hovered = area.Contains(pointer.x, pointer.y);
        const Color tint = !c->Alive()          ? Danger
                           : !c->Conscious()    ? Amber
                           : c->controlUnlocked ? Mint
                                                : Muted;
        Surface(r, area, controlled || inspected || hovered ? tint : Line);
        if (controlled)
        {
            r.Rect(x, Top, Width, 3, Mint);
        }
        r.Rect(x + 4, Top + 5, Width - 8, 57, controlled || hovered ? Raised : Slot);
        buttons.push_back({area, {Action::InspectSlot, c->slot}});
    }
    r.FlushBatch();
    models.Begin(IsometricCamera{}, 0);
    for (std::size_t index = 0; index < members.size(); ++index)
    {
        models.AddPortrait(members[index]->appearance,
                           {left + index * (Width + Gap) + Width * .5f, Top + 34});
    }
    models.Draw(BlenderModels::DrawMode::Portrait);
    for (std::size_t index = 0; index < members.size(); ++index)
    {
        const float x = left + index * (Width + Gap);
        const auto& c = *members[index];
        r.Rect(x + 4, Top + 5, 23, 18, Ink);
        r.Text(x + 9, Top + 5, Count(c.slot + 1), 13, Text);
        r.Rect(x + 1, Top + 62, Width - 2, Height - 63, Ink);
        Fit(r, x + 7, Top + 64, c.name, 13, Width - 14, Text);
        Meter(r, x + 7, Top + 86, Width - 14, 4, c.hp / c.maximumHp, c.Conscious() ? Mint : Danger);
        if (!c.Conscious())
        {
            Fit(r, x + 7, Top + 91, Condition(c), 10, Width - 14, Amber);
        }
        else if (!c.controlUnlocked)
        {
            Fit(r, x + 7, Top + 91, L"친밀 " + Count(int(c.affinity)), 10, Width - 14, Muted);
        }
    }
}

void ExpeditionUi::InteractionPrompt(Renderer& r,
                                     float x,
                                     float y,
                                     float width,
                                     const std::wstring& title,
                                     const std::wstring& hint,
                                     bool available)
{
    PanelArt(r, x, y, width, 55, {});
    r.Text(x + 14, y + 7, title, 12, Muted);
    r.Text(x + 14, y + 28, hint, 15, available ? Mint : Amber);
}

void ExpeditionUi::Field(Renderer& r,
                         BlenderModels& models,
                         const GameSession& game,
                         const InspectedObject& selected,
                         bool paused)
{
    PortraitStrip(r, models, game, selected);
    Button(r, {1150, 18, 106, 36}, paused ? L"정지 중" : L"메뉴", L"ESC", Action::Settings);
    if (selected.kind != InspectedKind::None && ObjectInspector::IsVisible(game, selected))
    {
        Inspect(r, models, game, selected);
    }
}

void ExpeditionUi::CharacterInfo(Renderer& r, const GameSession& game, const Character& c)
{
    Surface(r, {864, 142, 392, 610}, Mint);
    Fit(r, 884, 156, c.name, 24, 244, Text);
    Button(r, {1160, 153, 76, 29}, L"닫기", L"X", Action::CloseInspector);
    const wchar_t* relation = c.allegiance == Allegiance::Party   ? L"동료"
                              : c.allegiance == Allegiance::Enemy ? L"적대"
                                                                  : L"중립";
    Fit(r, 885, 190, std::wstring(relation) + L" / " + Factions::Name(c.faction), 13, 350, Muted);
    if (c.profile)
    {
        r.Text(885, 215, c.profile->Origin().name, 18, Mint);
        Fit(r, 885, 242, c.profile->Origin().history, 14, 350, Muted);
    }
    else
    {
        r.Text(885, 215, c.kind == CreatureKind::Monster ? L"비인간형 개체" : L"인격체", 18, Mint);
        r.Text(885, 242, L"종족 설명이 등록되지 않았습니다.", 14, Muted);
    }
    r.Text(885,
           274,
           L"체력  " + Count(int(std::ceil(c.hp))) + L" / " + Count(int(c.maximumHp)),
           16,
           Text);
    Meter(r, 885, 299, 350, 5, c.hp / c.maximumHp, c.Conscious() ? Mint : Danger);
    r.Text(885, 318, L"친밀도  " + Count(int(c.affinity)) + L" / 100", 15, Amber);
    Fit(r, 1076, 319, c.controlUnlocked ? L"조종 해금" : L"조종 잠김", 13, 159, Muted);
    Meter(r, 885, 343, 350, 3, c.affinity / 100, Amber);
    std::wstring injury;
    if (!c.Alive())
    {
        injury = L"사망 · 치료 불가";
    }
    else if (!c.Conscious())
    {
        injury = L"기절 · 출혈 " + Count(int(std::ceil(c.bleedRemaining))) + L"초 남음";
        if (c.emergencyAidUsed)
        {
            injury += L" / 응급 지혈 완료";
        }
    }
    else if (c.hp < c.maximumHp)
    {
        injury = L"체력 손실 " + Count(int(std::ceil(c.maximumHp - c.hp))) +
                 (c.hp < c.maximumHp * .7 ? L" · 치료 필요" : L" · 경미한 부상");
    }
    else
    {
        injury = L"부상 없음";
    }
    int wounded = 0, untreated = 0;
    for (const auto& wound : c.wounds)
    {
        if (wound.damage > 0)
        {
            ++wounded;
            if (!wound.bandaged)
            {
                ++untreated;
            }
        }
    }
    if (wounded > 0)
    {
        if (c.hp >= c.maximumHp && c.Alive())
        {
            injury = L"체력 정상";
        }
        injury += L" / 부위 상처 " + Count(wounded) + L" (미처치 " + Count(untreated) + L")";
    }
    r.Text(885, 363, L"부상 정보", 14, Muted);
    Fit(r, 885, 385, injury, 15, 350, c.hp < c.maximumHp ? Amber : Mint);
    r.Rect(885, 413, 350, 1, Line);
    r.Text(885, 426, L"능력치", 15, Mint);
    if (c.profile)
    {
        for (int skill = 0; skill < 8; ++skill)
        {
            const float x = 885 + (skill % 2) * 180.f, y = 451 + (skill / 2) * 25.f;
            r.Text(x, y, ExpeditionProfile::Skills[skill], 14, Muted);
            Interest(r, c.profile->passions[skill], x + 84, y, 24, 18);
            r.Text(x + 123, y, Count(c.profile->Score(skill)), 16, Text);
            const bool maxed = c.profile->Mastered(skill);
            Meter(r,
                  x + 39,
                  y + 18,
                  34,
                  2,
                  maxed ? 1 : c.profile->experience[skill] / c.profile->NextLevelXp(skill),
                  Mint);
        }
        r.Text(885, 555, L"특성", 14, Mint);
        r.Text(976, 555, c.rangedWeapon ? L"사격 피해" : L"격투 피해", 14, Muted);
        wchar_t damage[24]{};
        std::swprintf(damage, std::size(damage), L"%.1f", c.AttackDamage());
        r.Text(1115, 555, damage, 14, Amber);
        Traits(r, 885, 580, *c.profile);
    }
    else
    {
        r.Text(885, 459, L"능력치·특성 기록 없음", 15, Muted);
        r.Text(885, 489, L"공격 거리  " + Count(int(c.AttackReach())), 15, Text);
    }
    // 멀리 선택한 인물의 버튼은 마우스로 사용한다. 키 안내는 근접 UI와 같은 대상만 표시한다.
    const auto nearby = game.FindNearbyInteraction();
    const bool companionKey = nearby.kind == NearbyInteractionKind::Companion && nearby.id == c.id;
    const bool patientKey = nearby.kind == NearbyInteractionKind::Patient && nearby.id == c.id;
    const auto* actor = game.Controlled();
    const bool canAct =
        actor && actor->Conscious() && !game.Party().GameOver() && actor->id != c.id;
    if (c.Conscious() && c.allegiance == Allegiance::Party)
    {
        const int talkDelay = std::max(0, int(std::ceil(c.nextConversation - game.Time())));
        const int giftDelay = std::max(0, int(std::ceil(c.nextFoodGift - game.Time())));
        Button(r,
               {885, 636, 108, 34},
               talkDelay ? Count(talkDelay) + L"초" : L"대화",
               companionKey ? L"E" : L"",
               Action::Talk,
               0,
               canAct && talkDelay == 0);
        Button(r,
               {1005, 636, 110, 34},
               giftDelay ? Count(giftDelay) + L"초" : L"음식",
               companionKey ? L"F" : L"",
               Action::Gift,
               0,
               canAct && giftDelay == 0 && game.Bag().Count(ItemKind::Food) > 0);
        Button(r,
               {1127, 636, 108, 34},
               L"조종",
               c.slot == 9 ? L"0" : Count(c.slot + 1).c_str(),
               Action::ControlSlot,
               c.slot,
               canAct && c.controlUnlocked);
        Fit(r, 885, 719, L"대화·음식 선물로 친밀도 100에서 조종", 13, 350, Muted);
    }
    if (c.Alive() && c.kind == CreatureKind::Humanoid &&
        (!c.Conscious() || c.hp < c.maximumHp * .7))
    {
        const bool supplies = game.Bag().Count(ItemKind::Supplies) >= 2;
        Button(r,
               {885, 680, 228, 32},
               c.Conscious() ? L"치료" : L"구조",
               patientKey ? L"E" : L"",
               Action::Rescue,
               0,
               canAct && (supplies || (!c.Conscious() && !c.emergencyAidUsed)));
        if (!c.Conscious() && c.allegiance != Allegiance::Party)
        {
            Button(r,
                   {1127, 680, 108, 32},
                   L"처형",
                   patientKey ? L"F" : L"",
                   Action::Execute,
                   0,
                   canAct);
        }
    }
    if (c.Alive() && c.allegiance == Allegiance::Party)
    {
        Button(r, {1127, 680, 108, 32}, L"부위 정보", L"", Action::Health);
    }
    else if (c.Conscious() && c.allegiance == Allegiance::Enemy)
    {
        Button(r,
               {885, 680, 350, 32},
               !actor || actor->rangedWeapon ? L"집중 사격" : L"집중 공격",
               L"전술",
               Action::FocusFire,
               0,
               canAct && actor->drafted);
    }
}

void ExpeditionUi::Inspect(Renderer& r,
                           BlenderModels& models,
                           const GameSession& game,
                           const InspectedObject& selected)
{
    if (selected.kind == InspectedKind::Character)
    {
        if (const auto* c = game.Find(selected.id))
        {
            CharacterInfo(r, game, *c);
        }
        return;
    }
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
                   game.FindNearbyInteraction().kind == NearbyInteractionKind::Corpse &&
                           game.FindNearbyInteraction().id == corpse->id
                       ? L"E"
                       : L"",
                   Action::Loot,
                   0,
                   canAct && hasLoot && hasRoom);
            if (corpse->cleanupRemaining >= 0)
            {
                r.Text(972,
                       442,
                       Count(int(std::ceil(corpse->cleanupRemaining))) + L"초 후 정리",
                       14,
                       Muted);
            }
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
            if (species >= 0)
            {
                const int trust = game.AnimalTrust(selected.resource);
                const int required = ProgressionTuning::AnimalTrustRequired;
                r.Text(972,
                       370,
                       trust >= required ? L"길들이기 완료"
                                         : L"신뢰도  " + Count(trust) + L" / " + Count(required),
                       17,
                       Mint);
                Meter(r, 972, 404, 264, 5, double(trust) / required, Mint);
                Button(r,
                       {972, 444, 264, 36},
                       L"먹이 주기 · 음식 1",
                       L"",
                       Action::FeedAnimal,
                       0,
                       canAct && trust < required && game.Bag().Count(ItemKind::Food) > 0);
                Button(r, {972, 489, 264, 32}, L"모델 기록 보관소", L"V", Action::Gallery);
                return;
            }
            Fit(r, 972, 366, RegionAt(game, prefab->position), 16, 265, Mint);
            if (prefab->index < 24)
            {
                const bool claimed = game.IsBase(selected.resource);
                const bool inside = game.BuildingInteriorVisible(selected.resource);
                Fit(r,
                    972,
                    398,
                    claimed ? L"확보한 거점 · 창고 / 휴식 / 동료 대기"
                            : L"실내에서 가구 표지를 눌러 수색하세요.",
                    14,
                    264,
                    Amber);
                Button(r,
                       {972, 444, 264, 36},
                       claimed ? L"거점 관리" : L"거점 확보 · 물자 10",
                       L"",
                       claimed ? Action::Base : Action::ClaimBase,
                       0,
                       canAct && (claimed || inside));
            }
            else
            {
                Button(r, {972, 477, 264, 38}, L"모델 기록 보관소", L"V", Action::Gallery);
            }
            if (prefab->index < 24)
            {
                const auto* loot = game.BuildingLoot(selected.resource);
                const bool nearby = game.AtBuildingCache(selected.resource);
                const bool room = game.Bag().Total() < Inventory::Capacity;
                Button(r,
                       {972, 489, 264, 32},
                       loot ? L"보급함 접근" : L"보급함 수색",
                       L"",
                       Action::Search,
                       0,
                       canAct && (!loot || loot->Total() > 0));
                if (loot && nearby)
                {
                    Button(r,
                           {972, 529, 125, 32},
                           L"음식 " + Count(loot->Count(ItemKind::Food)),
                           L"",
                           Action::TakeFood,
                           0,
                           canAct && room && loot->Count(ItemKind::Food) > 0);
                    Button(r,
                           {1107, 529, 129, 32},
                           L"물자 " + Count(loot->Count(ItemKind::Supplies)),
                           L"",
                           Action::TakeSupplies,
                           0,
                           canAct && room && loot->Count(ItemKind::Supplies) > 0);
                }
            }
            return;
        }
        case InspectedKind::Station:
        {
            const auto* station = game.FindStation({selected.resource, selected.id});
            if (!station)
            {
                return;
            }
            const wchar_t* names[] = {L"실내 보관함", L"침상", L"작업대", L"조리대"};
            title(names[int(station->kind)],
                  game.IsBase(selected.resource) ? L"확보한 거점 시설" : L"미확보 건물 시설");
            if (station->kind == StationKind::Container)
            {
                const auto loot = game.ContainerContents(station->key);
                r.Text(972,
                       366,
                       L"음식 " + Count(loot.Count(ItemKind::Food)) + L" / 물자 " +
                           Count(loot.Count(ItemKind::Supplies)),
                       17,
                       Text);
                Fit(r, 972, 403, L"1.4초 수색 · 가득 차면 잔량은 남습니다.", 14, 264, Muted);
                Button(r,
                       {972, 477, 264, 38},
                       loot.Total() ? L"보관함 수색" : L"수색 완료",
                       L"E",
                       Action::UseStation,
                       0,
                       canAct && loot.Total() > 0 && game.Bag().Total() < Inventory::Capacity);
            }
            else
            {
                const bool rest = station->kind == StationKind::Bed;
                const bool cook = station->kind == StationKind::Kitchen;
                Fit(r,
                    972,
                    366,
                    rest   ? L"음식 1 · 5초 휴식 · 체력 +25"
                    : cook ? L"물자 2 · 3초 준비 · 음식 +1"
                           : L"물자 2 · 3초 정비 · 체력 +40",
                    15,
                    264,
                    Text);
                Button(r,
                       {972, 477, 264, 38},
                       rest   ? L"휴식"
                       : cook ? L"식량 준비"
                              : L"자가 정비",
                       L"E",
                       Action::UseStation,
                       0,
                       canAct && game.IsBase(selected.resource));
            }
            Button(r,
                   {972, 529, 264, 32},
                   game.IsBase(selected.resource) ? L"거점 관리" : L"거점 확보 · 물자 10",
                   L"",
                   game.IsBase(selected.resource) ? Action::Base : Action::ClaimBase,
                   0,
                   canAct);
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
            title(piece.kind == BuildKind::Floor     ? L"조립식 바닥"
                  : piece.kind == BuildKind::Wall    ? L"조립식 벽"
                  : piece.kind == BuildKind::LowWall ? L"낮은 벽"
                                                     : L"조립식 문",
                  L"원정대 건축");
            if (piece.kind == BuildKind::LowWall)
            {
                r.Text(972, 373, L"[C] 낮은 벽 넘기", 16, Mint);
            }
            else if (piece.kind == BuildKind::Door)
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
            for (const auto& road : chunk.roads)
            {
                const auto a = project(road.corner);
                r.Rect(a.x,
                       a.y,
                       float(road.width / span * area.width),
                       float(road.depth / span * area.height),
                       {.43f, .37f, .25f});
            }
            for (const auto& prop : chunk.props)
            {
                if (prop.kind != PropKind::Tree)
                {
                    continue;
                }
                const auto tree = project(prop.position);
                if (area.Contains(tree.x, tree.y))
                {
                    r.Rect(tree.x, tree.y, 2, 2, {.16f, .40f, .24f});
                }
            }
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
            Pause(r, game, effects, night);
            return;
        case ExpeditionView::Base:
            Base(r, game);
            return;
        case ExpeditionView::Relations:
            Relations(r, game);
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
        const float y = 170 + slot * 49.f;
        const auto* member = Member(game, slot);
        const std::wstring status = !member                   ? L""
                                    : !member->Alive()        ? L"사망"
                                    : !member->Conscious()    ? L"기절"
                                    : member->controlUnlocked ? L"해금"
                                                              : L"잠김";
        Button(r,
               {132, y, 298, 41},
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
        Skills(r, 465, 327, 683, profile, true);
        Traits(r, 466, 622, profile);
        Interest(r, 0, 783, 628, 30, 17);
        r.Text(817, 625, L"관심 없음", 13, Muted);
        Interest(r, 1, 901, 627, 30, 18);
        r.Text(934,
               625,
               Signed(int(std::lround((ProgressionTuning::PassionMultiplier[1] - 1) * 100))) + L"%",
               13,
               Muted);
        Interest(r, 2, 986, 627, 41, 18);
        r.Text(1030,
               625,
               Signed(int(std::lround((ProgressionTuning::PassionMultiplier[2] - 1) * 100))) + L"%",
               13,
               Muted);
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
    Surface(r, {24, 292, 238, 283}, Amber);
    r.Text(40, 305, L"현장 건축", 20, Text);
    static constexpr const wchar_t* labels[] = {L"바닥", L"벽", L"문", L"낮은 벽"};
    for (int i = 0; i < int(std::size(labels)); ++i)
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
           {40, 504, 206, 32},
           rotated ? L"세로 배치" : L"가로 배치",
           L"R",
           Action::BuildRotate,
           0,
           kind != BuildKind::Floor);
    r.Text(40, 543, L"좌클릭 배치 · 우클릭 종료", 14, Muted);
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

void ExpeditionUi::Base(Renderer& r, const GameSession& game)
{
    Dialog(r, {134, 74, 1012, 650}, L"거점 관리");
    const auto active = game.ActiveBase();
    const auto* base = active ? game.Base(*active) : nullptr;
    if (!base)
    {
        r.Text(164, 203, L"아직 확보한 거점이 없습니다.", 23, Amber);
        r.Text(
            164, 255, L"건물 안으로 들어가 가구나 건물을 선택하고 거점 확보를 누르세요.", 17, Text);
        r.Text(164, 296, L"안전한 실내에서 물자 10개와 3초가 필요합니다.", 17, Muted);
        return;
    }
    const bool usable = game.CanUseBaseStorage();
    r.Text(
        164, 163, L"거점 좌표  " + Count(int(active->x)) + L", " + Count(int(active->y)), 16, Mint);
    r.Text(164, 201, L"공용 창고  " + Count(base->storage.Total()) + L" / 200", 21, Text);
    r.Text(164, 243, L"음식  " + Count(base->storage.Count(ItemKind::Food)), 18, Mint);
    Button(r,
           {164, 279, 146, 36},
           L"10개 맡기기",
           L"",
           Action::DepositFood,
           0,
           usable && game.Bag().Count(ItemKind::Food) > 0);
    Button(r,
           {318, 279, 146, 36},
           L"10개 꺼내기",
           L"",
           Action::WithdrawFood,
           0,
           usable && base->storage.Count(ItemKind::Food) > 0);
    r.Text(164, 337, L"물자  " + Count(base->storage.Count(ItemKind::Supplies)), 18, Amber);
    Button(r,
           {164, 373, 146, 36},
           L"10개 맡기기",
           L"",
           Action::DepositSupplies,
           0,
           usable && game.Bag().Count(ItemKind::Supplies) > 0);
    Button(r,
           {318, 373, 146, 36},
           L"10개 꺼내기",
           L"",
           Action::WithdrawSupplies,
           0,
           usable && base->storage.Count(ItemKind::Supplies) > 0);
    r.Text(164,
           453,
           usable ? L"현재 거점에서 물자를 옮길 수 있습니다."
                  : L"물자 이동·배치는 안전한 거점 내부에서 가능합니다.",
           14,
           usable ? Mint : Amber);
    r.Text(164, 492, L"침상: 음식 1 / 5초 / 체력 +25", 15, Muted);
    r.Text(164, 525, L"작업대: 물자 2 / 3초 / 체력 +40", 15, Muted);
    r.Text(164, 558, L"조리대: 물자 2 / 3초 / 음식 +1", 15, Muted);
    r.Text(164, 601, L"현장에서 가구 표지를 눌러 시설을 사용합니다.", 14, Text);
    r.Text(575, 163, L"거점 동료 배치", 19, Mint);
    for (int slot = 0; slot < PartyController::MaximumSlots; ++slot)
    {
        const auto* member = Member(game, slot);
        const float y = 211 + slot * 42.f;
        r.Rect(575, y, 541, 41, slot % 2 ? Slot : Raised);
        Fit(r,
            586,
            y + 10,
            Count(slot + 1) + L"  " + (member ? member->name : L"미발견"),
            15,
            225,
            Text);
        const bool stationed = member && member->order == CompanionOrder::AtBase;
        Button(r,
               {821, y + 4, 139, 32},
               stationed ? L"거점 대기 중" : L"거점에 배치",
               L"",
               Action::StationCompanion,
               slot,
               usable && member && member->Conscious() && member->allegiance == Allegiance::Party &&
                   member->id != game.Party().ControlledId() && !stationed);
        Button(r,
               {968, y + 4, 137, 32},
               L"동행 복귀",
               L"",
               Action::RecallCompanion,
               slot,
               stationed && member->Alive() && member->allegiance == Allegiance::Party);
    }
    r.Text(575,
           650,
           L"거점 대기자는 동료 명령으로 불려오지 않습니다. 복귀 버튼으로 동행합니다.",
           14,
           Muted);
    r.Text(164,
           682,
           L"거점·창고·수색 상태는 현재 실행 세션 동안 유지됩니다. P 또는 ESC: 복귀",
           14,
           Muted);
}

void ExpeditionUi::Relations(Renderer& r, const GameSession& game)
{
    Dialog(r, {166, 73, 948, 646}, L"종족 관계");
    r.Text(192, 157, L"치료 +3 · 구조 +10 · 살해 -20 / 범위 -100 ~ +100", 17, Amber);
    r.Text(
        192, 186, L"치료·구조 보상은 인물별 각 1회 · 개인 친밀도와 별도로 유지됩니다.", 15, Muted);
    for (int i = 0; i < Factions::LineageCount; ++i)
    {
        const float y = 224 + i * 49.f;
        const int score = game.LineageReputation(i);
        const Color color = score < 0 ? Danger : score > 0 ? Mint : Muted;
        r.Rect(192, y, 896, 44, i % 2 ? Slot : Raised);
        r.Text(207, y + 10, ExpeditionProfile::Lineages[i].name, 17, Text);
        const wchar_t* faction = L"무소속";
        for (const auto& definition : Factions::All)
        {
            if (definition.lineages[0] == i || definition.lineages[1] == i)
            {
                faction = definition.name;
            }
        }
        r.Text(427, y + 11, faction, 15, Muted);
        r.Text(651, y + 10, score >= 25 ? L"우호" : score <= -25 ? L"불신" : L"중립", 17, color);
        Meter(r, 758, y + 19, 205, 6, (score + 100) / 200.0, color);
        r.Rect(860, y + 14, 1, 16, Text);
        r.Text(993, y + 10, (score > 0 ? L"+" : L"") + Count(score), 17, color);
    }
    r.Text(192,
           635,
           L"약탈자는 소속 진영과 종족을 유지합니다. 호감도가 높아도 현재 습격은 계속됩니다.",
           15,
           Muted);
    r.Text(192, 666, L"적을 살리면 중립으로 전환됩니다. O 또는 ESC로 현장에 복귀합니다.", 15, Mint);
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
        {L"좌클릭 / 우클릭", L"자원·시체 조사 / 캐릭터 상세 정보"},
        {L"1–9 · 0 / 초상화", L"1~10번 조종 전환 · 우클릭으로 정보"},
        {L"E", L"문 / 치료 / 수색 / 대화 / 채집 / 길들이기"},
        {L"Q / C", L"구르기 / 열린 창문·낮은 벽·바위 넘기"},
        {L"F", L"보조 선택 · 처형 / 음식 선물"},
        {L"T", L"소총 / 근접 전투 전환"},
        {L"H / G · 메뉴", L"동료 대기 / 채집 · 따라오기는 메뉴"},
        {L"ESC 메뉴", L"부상·치료 / 바닥·벽·문·낮은 벽 건축"},
        {L"TAB / I / M / J", L"대원 / 화물 / 지도 / 기록"},
        {L"SPACE / ESC", L"원정 일시정지 / 메뉴"},
        {L"Z / 빈 지면 우클릭", L"전술 소집 / 전술 이동 · 인물은 정보 확인"}};
    for (int i = 0; i < int(std::size(instructions)); ++i)
    {
        const float y = 199 + i * 40.f;
        r.Rect(246, y, 788, 36, i % 2 ? Slot : Raised);
        r.Text(262, y + 7, instructions[i].key, 15, Mint);
        r.Text(487, y + 6, instructions[i].description, 16, Text);
    }
}

void ExpeditionUi::Pause(Renderer& r,
                         const GameSession& game,
                         const PostProcessSettings& effects,
                         bool night)
{
    Dialog(r, {150, 83, 980, 634}, L"원정 메뉴 · 일시정지");
    r.Text(174, 166, L"원정 단말기", 17, Mint);

    struct Link
    {
        const wchar_t* label;
        const wchar_t* key;
        Action action;
    };

    const Link links[] = {{L"대원 명부", L"TAB", Action::Crew},
                          {L"공용 화물", L"I", Action::Cargo},
                          {L"탐사 지도", L"M", Action::Map},
                          {L"종족 관계", L"O", Action::Relations},
                          {L"거점 관리", L"P", Action::Base},
                          {L"부상·치료", L"", Action::Health},
                          {L"현장 건축", L"", Action::BuildingMode},
                          {L"원정 기록", L"J", Action::Log},
                          {L"조작 안내", L"F1", Action::Help},
                          {L"모델 기록", L"V", Action::Gallery},
                          {L"게임 종료", L"", Action::Exit}};
    for (int i = 0; i < int(std::size(links)); ++i)
    {
        Button(r, {174, 198 + i * 38.f, 238, 32}, links[i].label, links[i].key, links[i].action);
    }
    r.Rect(430, 166, 1, 459, Line);
    r.Text(450, 166, L"화면 설정", 17, Mint);
    Button(r, {450, 198, 316, 40}, night ? L"조명 · 야간" : L"조명 · 주간", L"N", Action::Light);
    Button(r,
           {780, 198, 326, 40},
           effects.enabled ? L"후처리 · 켜짐" : L"후처리 · 꺼짐",
           L"F2",
           Action::PostProcess);
    Button(r,
           {450, 250, 316, 40},
           effects.bloomStrength > 0 ? L"블룸 · 켜짐" : L"블룸 · 꺼짐",
           L"F5",
           Action::Bloom);
    Button(r,
           {780, 250, 326, 40},
           effects.vignetteStrength > 0 ? L"비네트 · 켜짐" : L"비네트 · 꺼짐",
           L"F3",
           Action::Vignette);
    Button(r,
           {450, 302, 316, 40},
           effects.edgeBlurStrength > 0 ? L"주변부 블러 · 켜짐" : L"주변부 블러 · 꺼짐",
           L"F4",
           Action::Blur);
    Button(r, {780, 302, 326, 40}, L"화면 설정 초기화", L"F6", Action::ResetEffects);
    wchar_t exposure[24]{};
    std::swprintf(exposure, std::size(exposure), L"노출  %.2f", double(effects.exposure));
    r.Text(450, 361, exposure, 17, Text);
    Button(r, {636, 354, 63, 34}, L"−", L"[", Action::Exposure, -1);
    Button(r, {713, 354, 63, 34}, L"+", L"]", Action::Exposure, 1);
    r.Rect(450, 412, 656, 1, Line);
    r.Text(450, 432, L"현장 지시", 17, Mint);
    const auto* actor = game.Controlled();
    const bool canAct = actor && actor->Conscious() && !game.Party().GameOver();
    Button(r, {450, 464, 208, 38}, L"따라오기", L"", Action::Follow, 0, canAct);
    Button(r, {672, 464, 208, 38}, L"대기", L"H", Action::Hold, 0, canAct);
    Button(r, {894, 464, 212, 38}, L"채집", L"G", Action::Gather, 0, canAct);
    ResourceKey door;
    const bool nearDoor = game.NearbyDoor(door);
    Button(r,
           {450, 514, 316, 38},
           nearDoor ? (game.DoorOpen(door) ? L"문 닫기" : L"문 열기") : L"상호작용",
           L"E",
           Action::Interact,
           0,
           canAct);
    Button(r,
           {780, 514, 326, 38},
           L"식사",
           L"B",
           Action::Eat,
           0,
           canAct && game.Bag().Count(ItemKind::Food) > 0 && actor->hp < actor->maximumHp);
    const bool drafted = actor && actor->drafted;
    Button(r,
           {450, 560, 208, 32},
           drafted ? L"전술 해제" : L"전술 소집",
           L"Z",
           Action::Draft,
           0,
           canAct);
    Button(r,
           {672, 560, 208, 32},
           drafted && !actor->fireAtWill ? L"사격 금지" : L"자유 사격",
           L"",
           Action::FireAtWill,
           0,
           canAct && drafted);
    Button(r, {894, 560, 212, 32}, L"전술 정지", L"", Action::StopOrder, 0, canAct && drafted);
    Button(r,
           {894, 600, 212, 32},
           actor && actor->rangedWeapon ? L"소총 장착 중" : L"근접 장착 중",
           L"T",
           Action::ToggleCombatWeapon,
           0,
           canAct);
    Fit(r,
        450,
        609,
        L"원정 " + Timecode(game.Time()) + L" / 음식 " + Count(game.Bag().Count(ItemKind::Food)) +
            L" · 물자 " + Count(game.Bag().Count(ItemKind::Supplies)),
        14,
        656,
        Muted);
    Button(r, {174, 651, 932, 42}, L"현장으로 돌아가기", L"ESC", Action::Back, 0, true, true);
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
