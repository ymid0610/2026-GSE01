#include "stdafx.h"
#include "GameSession.h"
#include "BuildingGeometry.h"
#include <algorithm>
#include <cmath>

namespace
{
    bool Same(ResourceKey a, ResourceKey b)
    {
        return !(a < b) && !(b < a);
    }

    double Distance(WorldPosition a, WorldPosition b)
    {
        return std::hypot(a.x - b.x, a.y - b.y);
    }
}

void GameSession::SyncStations()
{
    stations.clear();
    for (const auto& entry : world.Chunks())
    {
        const auto& chunk = entry.second;
        for (std::size_t i = 0; i < chunk.prefabs.size(); ++i)
        {
            const auto& building = chunk.prefabs[i];
            if (!BuildingGeometry::IsBuilding(building))
            {
                continue;
            }
            const auto range = BlenderCollision::StationRanges[building.index];
            for (int j = 0; j < range.count; ++j)
            {
                const auto& station = BlenderCollision::Stations[range.first + j];
                stations.push_back({{{chunk.x, chunk.y, int(i)}, j},
                                    BuildingGeometry::ToWorld(building, {station.x, station.y}),
                                    static_cast<StationKind>(station.kind)});
            }
        }
    }
}

const BuildingStation* GameSession::FindStation(StationKey key) const
{
    for (const auto& station : stations)
    {
        if (Same(station.key.building, key.building) && station.key.index == key.index)
        {
            return &station;
        }
    }
    return nullptr;
}

Inventory GameSession::ContainerContents(StationKey key) const
{
    const auto found = containers.find(key);
    if (found != containers.end())
    {
        return found->second;
    }
    Inventory loot;
    const auto* station = FindStation(key);
    const auto* building = FindBuilding(key.building);
    if (!station || station->kind != StationKind::Container || !building)
    {
        return loot;
    }
    // 부호 있는 좌표도 unsigned로 섞어 오버플로 없이 동일 보관함에 동일 보상을 준다.
    const auto hash = std::uint64_t(key.building.x) * 73856093ULL ^
                      std::uint64_t(key.building.y) * 19349663ULL ^
                      std::uint64_t(building->index + key.index * 17) * 83492791ULL;
    loot.Add(ItemKind::Food, 1 + int(hash % 4));
    loot.Add(ItemKind::Supplies, 3 + int((hash >> 8) % 7));
    return loot;
}

bool GameSession::IsBase(ResourceKey building) const
{
    return bases.count(building) > 0;
}

const BaseState* GameSession::Base(ResourceKey building) const
{
    const auto found = bases.find(building);
    return found == bases.end() ? nullptr : &found->second;
}

bool GameSession::FocusBase(ResourceKey building)
{
    if (!IsBase(building))
    {
        return false;
    }
    activeBase = building;
    return true;
}

bool GameSession::BuildingSafe(ResourceKey key) const
{
    const auto* building = FindBuilding(key);
    if (!building)
    {
        return false;
    }
    const auto center = BuildingGeometry::ToWorld(*building, {3, -3});
    for (const auto& other : characters)
    {
        if (other.allegiance == Allegiance::Enemy && other.Conscious() &&
            (BuildingGeometry::Contains(*building, other.position) ||
             (Distance(other.position, center) < 12 && Visible(center, other.position))))
        {
            return false;
        }
    }
    return true;
}

bool GameSession::ClaimBase(ResourceKey key)
{
    auto* actor = Find(party.ControlledId());
    const auto* building = FindBuilding(key);
    if (!actor || !actor->Conscious() || party.GameOver() || !building ||
        !BuildingGeometry::Contains(*building, actor->position) || !BuildingSafe(key))
    {
        return false;
    }
    if (IsBase(key))
    {
        return FocusBase(key);
    }
    if (inventory.Count(ItemKind::Supplies) < 10)
    {
        Log(L"거점 확보에는 물자 10개가 필요합니다.");
        return false;
    }
    actor->patient = -1;
    actor->treatment = 0;
    harvestTargets.erase(actor->id);
    interactions[actor->id] = {InteractionAction::ClaimBase, 0, 0, {key, 0}};
    Log(L"건물 확보 중. 3초 동안 안전을 유지하면 물자 10개로 거점을 엽니다.");
    return true;
}

bool GameSession::UseStation(StationKey key)
{
    auto* actor = Find(party.ControlledId());
    const auto* station = FindStation(key);
    const auto* building = FindBuilding(key.building);
    if (!actor || !actor->Conscious() || party.GameOver() || !station || !building ||
        !BuildingGeometry::Contains(*building, actor->position))
    {
        return false;
    }
    InteractionAction action = InteractionAction::SearchBuilding;
    if (station->kind == StationKind::Container)
    {
        if (ContainerContents(key).Total() == 0 || inventory.Total() == Inventory::Capacity)
        {
            return false;
        }
    }
    else
    {
        if (!IsBase(key.building) || !BuildingSafe(key.building))
        {
            Log(L"먼저 안전한 건물을 거점으로 확보하세요.");
            return false;
        }
        action = station->kind == StationKind::Bed         ? InteractionAction::Rest
                 : station->kind == StationKind::Workbench ? InteractionAction::Maintain
                                                           : InteractionAction::Cook;
        if (action != InteractionAction::Cook && actor->hp >= actor->maximumHp)
        {
            return false;
        }
        const auto item = action == InteractionAction::Rest ? ItemKind::Food : ItemKind::Supplies;
        const int cost = action == InteractionAction::Rest ? 1 : 2;
        if (inventory.Count(item) < cost ||
            (action == InteractionAction::Cook && inventory.Total() >= Inventory::Capacity))
        {
            return false;
        }
    }
    actor->patient = -1;
    actor->treatment = 0;
    harvestTargets.erase(actor->id);
    interactions[actor->id] = {action, 0, 0, key};
    return true;
}

bool GameSession::PerformBuildingInteraction(Character& actor, double dt)
{
    auto task = interactions.find(actor.id);
    if (task == interactions.end())
    {
        return false;
    }
    const auto action = task->second.action;
    const auto key = task->second.station;
    const auto* building = FindBuilding(key.building);
    const auto* station = FindStation(key);
    if (!building || !BuildingGeometry::Contains(*building, actor.position) ||
        (action != InteractionAction::ClaimBase && !station) ||
        (action != InteractionAction::SearchBuilding && !BuildingSafe(key.building)))
    {
        interactions.erase(task);
        return false;
    }
    if (action != InteractionAction::ClaimBase)
    {
        const bool visible = Visible(actor.position, station->position);
        if (Distance(actor.position, station->position) > 1.4 || !visible)
        {
            task->second.progress = 0;
            actor.activity = L"실내 시설 접근";
            if (!Move(actor, station->position, dt, visible ? 1.1 : 0))
            {
                interactions.erase(task);
                return false;
            }
            return true;
        }
    }
    actor.activity = action == InteractionAction::SearchBuilding ? L"보관함 수색"
                     : action == InteractionAction::Rest         ? L"침상 휴식"
                     : action == InteractionAction::Maintain     ? L"작업대 자가 정비"
                     : action == InteractionAction::Cook         ? L"식량 준비"
                                                                 : L"거점 확보";
    if (actor.hurtFlash > 0)
    {
        task->second.progress = 0;
        return true;
    }
    const bool crafting =
        action == InteractionAction::Maintain || action == InteractionAction::Cook;
    const int level = crafting ? actor.SkillLevels(ExpeditionProfile::Crafting) : 0;
    task->second.progress += dt * (1 + level * ProgressionTuning::CraftingSpeedPerLevel);
    const double duration = action == InteractionAction::SearchBuilding ? 1.4
                            : action == InteractionAction::Rest         ? 5
                                                                        : 3;
    if (task->second.progress < duration)
    {
        return true;
    }
    if (action == InteractionAction::SearchBuilding)
    {
        auto loot = ContainerContents(key);
        int total = 0;
        for (int i = 0; i < int(ItemKind::Count); ++i)
        {
            const auto kind = static_cast<ItemKind>(i);
            const int amount = inventory.Add(kind, loot.Count(kind));
            loot.Consume(kind, amount);
            total += amount;
        }
        containers[key] = loot;
        Log(L"보관함 수색: " + std::to_wstring(total) + L"개 회수 / 남은 물품 " +
            std::to_wstring(loot.Total()));
    }
    else if (action == InteractionAction::ClaimBase)
    {
        if (!IsBase(key.building) && inventory.Consume(ItemKind::Supplies, 10))
        {
            BaseState state;
            state.building = *building;
            bases.emplace(key.building, state);
            activeBase = key.building;
            Log(L"거점 확보 완료! P로 창고와 거점 동료를 관리합니다. (물자 -10)");
        }
    }
    else if (IsBase(key.building))
    {
        const bool rest = action == InteractionAction::Rest;
        const bool cook = action == InteractionAction::Cook;
        if ((cook || actor.hp < actor.maximumHp) &&
            inventory.Consume(rest ? ItemKind::Food : ItemKind::Supplies, rest ? 1 : 2))
        {
            if (cook)
            {
                inventory.Add(ItemKind::Food, 1);
                GainExperience(actor, ExpeditionProfile::Crafting, ProgressionTuning::CookXp);
                Log(L"식량 준비 완료: 물자 -2 / 음식 +1");
            }
            else
            {
                const double recovery = rest ? 25 : 40 + level * ProgressionTuning::RepairPerLevel;
                actor.Recover(recovery);
                if (!rest)
                {
                    GainExperience(actor, ExpeditionProfile::Crafting, ProgressionTuning::RepairXp);
                }
                Log(rest ? L"침상 휴식: 음식 -1" : L"자가 정비: 물자 -2");
            }
        }
    }
    interactions.erase(task);
    return true;
}

bool GameSession::CanUseBaseStorage() const
{
    const auto* actor = Controlled();
    const auto* building = activeBase ? FindBuilding(*activeBase) : nullptr;
    return actor && actor->Conscious() && !party.GameOver() && building && IsBase(*activeBase) &&
           BuildingGeometry::Contains(*building, actor->position) && BuildingSafe(*activeBase);
}

int GameSession::TransferBaseItem(ItemKind kind, int amount)
{
    if (kind < ItemKind::Food || kind >= ItemKind::Count || amount == 0 || !CanUseBaseStorage())
    {
        return 0;
    }
    auto& storage = bases[*activeBase].storage;
    auto& source = amount > 0 ? inventory : storage;
    auto& destination = amount > 0 ? storage : inventory;
    // UI와 외부 호출 모두 한 번에 최대 200개로 제한하여 INT_MIN 부호 반전도 피한다.
    const int requested = amount > 0 ? std::min(amount, Inventory::Capacity)
                                     : -std::max(amount, -Inventory::Capacity);
    const int accepted = destination.Add(kind, std::min(requested, source.Count(kind)));
    source.Consume(kind, accepted);
    return accepted;
}

bool GameSession::StationCompanion(int slot)
{
    if (!CanUseBaseStorage())
    {
        return false;
    }
    for (auto& c : characters)
    {
        if (c.slot != slot || c.allegiance != Allegiance::Party || !c.Conscious() ||
            c.id == party.ControlledId())
        {
            continue;
        }
        const auto* building = FindBuilding(*activeBase);
        const auto& floor = BlenderCollision::Interiors[building->index];
        c.holdPosition = BuildingGeometry::ToWorld(
            *building,
            {floor.maxX * .5 + (slot % 3 - 1) * .55, floor.minY * .5 + (slot / 3 - 1) * .55});
        c.order = CompanionOrder::AtBase;
        c.patient = -1;
        c.treatment = 0;
        harvestTargets.erase(c.id);
        interactions.erase(c.id);
        routes.erase(c.id);
        Log(c.name + L"에게 거점 대기를 지시했습니다. 복귀 버튼으로 다시 동행시킬 수 있습니다.");
        return true;
    }
    return false;
}

bool GameSession::RecallCompanion(int slot)
{
    if (party.GameOver())
    {
        return false;
    }
    for (auto& c : characters)
    {
        if (c.slot == slot && c.allegiance == Allegiance::Party && c.Alive() &&
            c.order == CompanionOrder::AtBase)
        {
            c.order = CompanionOrder::Follow;
            routes.erase(c.id);
            return true;
        }
    }
    return false;
}
