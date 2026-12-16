#include "stdafx.h"
#include "GameSession.h"
#include "CharacterFacing.h"
#include "WorldCollision.h"
#include "BlenderCollisionData.h"
#include "BuildingGeometry.h"
#include "FaunaCatalog.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
    using namespace ExpeditionProfile;
    using namespace ProgressionTuning;

    void AssignProfile(Character& character)
    {
        std::mt19937 random(static_cast<unsigned int>(character.id));
        character.profile.emplace().Roll(random);
        character.profile->lineage = std::clamp(character.appearance, 0, 127) / 16;
    }

    double Distance(WorldPosition a, WorldPosition b)
    {
        return std::hypot(a.x - b.x, a.y - b.y);
    }

    WorldPosition CachePosition(const WorldPrefab& prefab)
    {
        const auto& floor = BlenderCollision::Interiors[prefab.index];
        return BuildingGeometry::ToWorld(
            prefab, {(floor.minX + floor.maxX) * .5, (floor.minY + floor.maxY) * .5});
    }

    bool Occupies(const WorldCollision::Shape& shape, WorldPosition position)
    {
        const auto correction = shape.Correction(position);
        return std::hypot(correction.x, correction.y) > .00001;
    }
}

GameSession::GameSession(bool enemyWaves, std::unique_ptr<ChunkGenerator> generator)
    : world(generator ? std::move(generator)
                      : std::unique_ptr<ChunkGenerator>(new ProceduralChunkGenerator())),
      enemyWaves(enemyWaves)
{
    Reset();
}

void GameSession::Reset()
{
    characters.clear();
    characters.reserve(32);
    party = PartyController();
    inventory = Inventory();
    inventory.Add(ItemKind::Food, 6);
    inventory.Add(ItemKind::Supplies, 20);
    drops.clear();
    corpses.clear();
    animalTrust.clear();
    projectiles.clear();
    interactions.clear();
    nextDropId = 1;
    resources.clear();
    resourceChanges.clear();
    harvestTargets.clear();
    obstacles.clear();
    obstacleRevision = 0;
    navigationSearches = 0;
    navigationSearchesThisUpdate = 0;
    routes.clear();
    unreachableTargets.clear();
    openDoors.clear();
    stations.clear();
    containers.clear();
    bases.clear();
    activeBase.reset();
    buildingLoot.clear();
    structures.clear();
    messages.clear();
    time = 0;
    nextWave = 8;
    nextEnemyId = 100;
    nextRaiderFaction = 0;
    lineageReputation.fill(0);
    for (int i = 0; i < 3; ++i)
    {
        Character c;
        c.id = i + 1;
        c.appearance = i == 0 ? 0 : i * 17;
        c.slot = i;
        c.name = i == 0 ? L"개척자" : i == 1 ? L"경비 동료" : L"부상한 생존자";
        c.position = i == 0   ? WorldPosition{0, 0}
                     : i == 1 ? WorldPosition{-1.5, 1}
                              : WorldPosition{4, 1};
        c.affinity = i < 2 ? 100 : 0;
        c.controlUnlocked = i < 2;
        AssignProfile(c);
        if (i == 2)
        {
            c.Play(CharacterAction::Fall, CharacterAnimation::Duration(CharacterAction::Fall));
            c.allegiance = Allegiance::Neutral;
            c.life = LifeState::Downed;
            c.hp = 0;
            c.discovered = false;
            c.bleedRemaining = 45;
        }
        characters.push_back(c);
    }
    world.Update({});
    SyncResources();
    SyncObstacles();
    if (enemyWaves)
    {
        // 탐사 중 추가 동료를 만날 수 있다. 발견 전에는 출혈 시간이 흐르지 않는다.
        constexpr int additionalSurvivors = PartyController::MaximumSlots - 3;
        for (int i = 0; i < additionalSurvivors; ++i)
        {
            const double angle = i * 6.283185307 / additionalSurvivors;
            SpawnSurvivor({std::cos(angle) * (26 + i * 5), std::sin(angle) * (26 + i * 5)},
                          (i + 3) * 13);
        }
        SpawnEnemy({10, -1});
        SpawnEnemy({9, 5}, CreatureKind::Humanoid);
    }
    Log(L"1~9/0 조종 전환 · Q 구르기 · C 넘기 · T 무기 전환 · E 상호작용 · F 보조 선택");
    Log(L"3번 생존자를 치료하면 영입됩니다. 친밀도 100에서 조종이 해금됩니다.");
}

void GameSession::StartExpedition(ExpeditionProfile::Record profile,
                                  int appearance,
                                  std::wstring name)
{
    Reset();
    auto& pioneer = characters.front();
    pioneer.profile = profile;
    pioneer.appearance = std::clamp(appearance, 0, 127);
    pioneer.name = std::move(name);
    pioneer.maximumHp = profile.Origin().maximumHp + profile.GrowthHpBonus();
    pioneer.hp = pioneer.maximumHp;
}

Character* GameSession::Find(int id)
{
    for (auto& c : characters)
    {
        if (c.id == id)
        {
            return &c;
        }
    }
    return nullptr;
}

const Character* GameSession::Find(int id) const
{
    for (const auto& c : characters)
    {
        if (c.id == id)
        {
            return &c;
        }
    }
    return nullptr;
}

const Character* GameSession::Controlled() const
{
    return Find(party.ControlledId());
}

void GameSession::Log(const std::wstring& message)
{
    messages.push_back(message);
    if (messages.size() > 48)
    {
        messages.erase(messages.begin());
    }
}

bool GameSession::SelectSlot(int slot)
{
    if (!party.Select(slot, characters))
    {
        Log(L"전환 불가: 영입·친밀도 100·의식이 있는 인물인지 확인하세요.");
        return false;
    }
    const auto* selected = Controlled();
    world.Update(selected->position);
    SyncResources();
    SyncObstacles();
    Log(selected->name + L" 조종 중. 비조종 동료는 마지막 지시를 유지합니다.");
    return true;
}

void GameSession::OrderCompanions(CompanionOrder order)
{
    if (party.GameOver())
    {
        return;
    }
    for (auto& c : characters)
    {
        if (c.allegiance != Allegiance::Party || !c.Alive() || c.id == party.ControlledId() ||
            c.order == CompanionOrder::AtBase)
        {
            continue;
        }
        c.order = order;
        c.holdPosition = c.position;
        harvestTargets.erase(c.id);
    }
    Log(order == CompanionOrder::Follow ? L"동료 지시: 따라오기 + 전투/채집 보조"
        : order == CompanionOrder::Hold ? L"동료 지시: 현재 위치 대기 (응급 치료는 수행)"
                                        : L"동료 지시: 주변 자원 자동 채집");
}

void GameSession::GainExperience(Character& actor, Skill skill, double amount)
{
    if (actor.allegiance != Allegiance::Party || !actor.profile)
    {
        return;
    }
    const double before = actor.profile->GrowthHpBonus();
    if (!actor.profile->GainExperience(skill, amount))
    {
        return;
    }
    const double extraHp = actor.profile->GrowthHpBonus() - before;
    actor.maximumHp += extraHp;
    if (actor.Conscious())
    {
        // 최대 체력이 오를 때 기존에 입은 피해량은 보존한다.
        actor.hp += extraHp;
    }
    Log(actor.name + L" · " + Skills[skill] + L" 성장: " +
        std::to_wstring(actor.profile->Score(skill)));
}

void GameSession::CancelWork(Character& actor)
{
    actor.patient = -1;
    actor.treatment = 0;
    actor.moveOrder.reset();
    actor.focusTarget = -1;
    interactions.erase(actor.id);
    harvestTargets.erase(actor.id);
    routes.erase(actor.id);
    if (actor.animation == CharacterAction::Mine)
    {
        actor.animation = CharacterAction::None;
    }
}

bool GameSession::SetDrafted(bool drafted)
{
    auto* actor = Find(party.ControlledId());
    if (!actor || !actor->Conscious() || party.GameOver())
    {
        return false;
    }
    CancelWork(*actor);
    actor->drafted = drafted;
    actor->activity = drafted ? L"전술 대기" : L"직접 조종";
    return true;
}

void GameSession::ToggleFireAtWill()
{
    auto* actor = Find(party.ControlledId());
    if (actor && actor->Conscious() && actor->drafted)
    {
        actor->fireAtWill = !actor->fireAtWill;
    }
}

bool GameSession::OrderMove(WorldPosition destination)
{
    auto* actor = Find(party.ControlledId());
    if (!actor || !actor->Conscious() || !actor->drafted || party.GameOver() ||
        !(Distance(actor->position, destination) <= 45))
    {
        return false;
    }
    CancelWork(*actor);
    actor->moveOrder = destination;
    actor->activity = L"지정 위치 이동";
    return true;
}

bool GameSession::OrderAttack(int targetId)
{
    auto* actor = Find(party.ControlledId());
    const auto* target = Find(targetId);
    if (!actor || !actor->Conscious() || !actor->drafted || party.GameOver() || !target ||
        !target->Conscious() || target->allegiance != Allegiance::Enemy || !target->discovered ||
        !IsPositionVisible(target->position))
    {
        return false;
    }
    CancelWork(*actor);
    actor->focusTarget = targetId;
    actor->activity = L"지정 목표 조준";
    return true;
}

void GameSession::StopOrder()
{
    if (auto* actor = Find(party.ControlledId()); actor && actor->Conscious())
    {
        CancelWork(*actor);
        actor->activity = actor->drafted ? L"전술 대기" : L"직접 조종";
    }
}

void GameSession::UpdateDrafted(Character& actor, double dt)
{
    if (actor.moveOrder)
    {
        const auto destination = *actor.moveOrder;
        if (Distance(actor.position, destination) <= .25 || !Move(actor, destination, dt, .2))
        {
            actor.moveOrder.reset();
        }
        actor.activity = actor.moveOrder ? L"지정 위치 이동" : L"전술 대기";
        return;
    }
    const auto* target = Find(actor.focusTarget);
    if (!target || target->allegiance != Allegiance::Enemy || !target->Conscious())
    {
        actor.focusTarget = -1;
        actor.activity = L"전술 대기";
        return;
    }
    const bool clear = Visible(actor.position, target->position);
    if (!clear || Distance(actor.position, target->position) >= actor.AttackReach())
    {
        actor.activity = actor.rangedWeapon ? L"사격 위치 이동" : L"격투 위치 이동";
        if (!Move(actor, target->position, dt, clear ? actor.AttackReach() * .86 : 0))
        {
            actor.focusTarget = -1;
        }
    }
    else
    {
        actor.activity = L"지정 목표 조준";
    }
}

bool GameSession::SearchBuilding(ResourceKey building)
{
    auto* actor = Find(party.ControlledId());
    const auto* prefab = FindBuilding(building);
    if (!actor || !actor->Conscious() || !prefab || party.GameOver())
    {
        return false;
    }
    const auto target = CachePosition(*prefab);
    if (ClosedDoorSeparates(actor->position, target))
    {
        Log(L"수색하려면 먼저 건물 문을 여세요.");
        return false;
    }
    const auto old = interactions.find(actor->id);
    if (old != interactions.end() && old->second.action == InteractionAction::Search &&
        !(building < old->second.building) && !(old->second.building < building))
    {
        return true;
    }
    CancelWork(*actor);
    interactions[actor->id] = {InteractionAction::Search, 0, 0, {}, building};
    Log(L"시설 보급함 수색을 시작합니다.");
    return true;
}

const Inventory* GameSession::BuildingLoot(ResourceKey building) const
{
    const auto loot = buildingLoot.find(building);
    return loot == buildingLoot.end() ? nullptr : &loot->second;
}

bool GameSession::AtBuildingCache(ResourceKey building) const
{
    const auto* actor = Controlled();
    const auto* prefab = FindBuilding(building);
    return actor && actor->Conscious() && !party.GameOver() && prefab &&
           BuildingGeometry::Contains(*prefab, actor->position) &&
           Distance(actor->position, CachePosition(*prefab)) <= 1.7;
}

int GameSession::TakeBuildingLoot(ResourceKey building, ItemKind kind)
{
    const auto loot = buildingLoot.find(building);
    if (!AtBuildingCache(building) || loot == buildingLoot.end() ||
        (kind != ItemKind::Food && kind != ItemKind::Supplies))
    {
        return 0;
    }
    const int transferred = inventory.Add(kind, loot->second.Count(kind));
    loot->second.Consume(kind, transferred);
    if (transferred > 0)
    {
        Log(std::wstring(kind == ItemKind::Food ? L"식량 " : L"물자 ") +
            std::to_wstring(transferred) + L"개를 공용 화물로 옮겼습니다.");
    }
    return transferred;
}

double GameSession::SearchProgress(ResourceKey building) const
{
    const auto it = interactions.find(party.ControlledId());
    if (it == interactions.end() || it->second.action != InteractionAction::Search ||
        building < it->second.building || it->second.building < building)
    {
        return -1;
    }
    return it->second.progress / 1.5;
}

bool GameSession::PerformSearch(Character& actor, PendingInteraction& task, double dt)
{
    const auto* prefab = FindBuilding(task.building);
    if (!prefab)
    {
        return false;
    }
    const auto position = CachePosition(*prefab);
    if (!BuildingGeometry::Contains(*prefab, actor.position) ||
        Distance(actor.position, position) > 1.5 || !Visible(actor.position, position))
    {
        actor.activity = L"보급함 접근";
        task.progress = 0;
        return Move(actor, position, dt, Visible(actor.position, position) ? .8 : 0);
    }
    actor.activity = L"시설 수색 중";
    if (actor.hurtFlash > 0)
    {
        task.progress = 0;
        return true;
    }
    task.progress += dt * (1 + actor.SkillLevels(Research) * SurveySpeedPerLevel);
    if (task.progress < 1.5)
    {
        return true;
    }
    const auto [it, inserted] = buildingLoot.try_emplace(task.building);
    if (inserted)
    {
        const auto seed = (static_cast<std::uint64_t>(task.building.x) * 0x9E3779B9u) ^
                          (static_cast<std::uint64_t>(task.building.y) * 0x85EBCA77u) ^
                          static_cast<std::uint64_t>(prefab->index + task.building.index);
        it->second.Add(ItemKind::Food, 2 + static_cast<int>(seed % 4));
        it->second.Add(ItemKind::Supplies, 4 + static_cast<int>((seed >> 2) % 7));
        GainExperience(actor, Research, SurveyXp);
    }
    Log(L"시설 수색 완료. 조사 창에서 회수할 물품을 선택하세요.");
    return false;
}

bool GameSession::BandageCharacter(int id, BodyPart part)
{
    const int index = static_cast<int>(part);
    auto* actor = Find(party.ControlledId());
    const auto* target = Find(id);
    if (!actor || !actor->Conscious() || !target || !target->Alive() ||
        target->allegiance != Allegiance::Party || party.GameOver() || index < 0 ||
        index >= static_cast<int>(BodyPart::Count) || target->wounds[index].damage <= 0 ||
        target->wounds[index].bandaged || inventory.Count(ItemKind::Supplies) < 1)
    {
        return false;
    }
    const auto current = interactions.find(actor->id);
    if (current != interactions.end() && current->second.action == InteractionAction::Bandage &&
        current->second.target == id && current->second.part == part)
    {
        return true;
    }
    CancelWork(*actor);
    interactions[actor->id] = {InteractionAction::Bandage, id, 0, {}, {}, part};
    Log(target->name + L"의 " + BodyPartLabels[index] + L" 상처를 처치합니다.");
    return true;
}

bool GameSession::PerformBandage(Character& actor, PendingInteraction& task, double dt)
{
    auto* target = Find(task.target);
    if (!target || !target->Alive())
    {
        return false;
    }
    auto& wound = target->wounds[static_cast<int>(task.part)];
    if (wound.damage <= 0 || wound.bandaged)
    {
        return false;
    }
    actor.activity = L"붕대 감는 중";
    if (Distance(actor.position, target->position) > 1.5 ||
        !Visible(actor.position, target->position))
    {
        task.progress = 0;
        return Move(
            actor, target->position, dt, Visible(actor.position, target->position) ? 1.1 : 0);
    }
    if (actor.hurtFlash > 0)
    {
        task.progress = 0;
        return true;
    }
    task.progress += dt * (1 + actor.SkillLevels(Medicine) * MedicalSpeedPerLevel);
    if (task.progress < 1.15)
    {
        return true;
    }
    if (inventory.Consume(ItemKind::Supplies, 1))
    {
        wound.bandaged = true;
        if (target->life == LifeState::Downed && !target->emergencyAidUsed)
        {
            target->bleedRemaining += 8;
            target->emergencyAidUsed = true;
        }
        GainExperience(actor, Medicine, BandageXp);
        Log(target->name + L" 붕대 처치 완료 (물자 -1)");
    }
    return false;
}

bool GameSession::CanPlace(const PlacedStructure& structure) const
{
    const auto* actor = Controlled();
    if (!actor || !actor->Conscious() || party.GameOver() ||
        !(Distance(actor->position, structure.center) <= 8) ||
        inventory.Count(ItemKind::Supplies) < structure.Cost() ||
        !Visible(actor->position, structure.center))
    {
        return false;
    }
    const bool floor = structure.kind == BuildKind::Floor;
    for (const auto& placed : structures)
    {
        if ((placed.kind == BuildKind::Floor) == floor &&
            Distance(placed.center, structure.center) < .1)
        {
            return false;
        }
    }
    const WorldPosition samples[] = {structure.center,
                                     structure.Along(-.82),
                                     structure.Along(.82),
                                     {structure.center.x, structure.center.y - .82},
                                     {structure.center.x, structure.center.y + .82}};
    for (int i = 0; i < (floor ? 5 : 3); ++i)
    {
        if (std::any_of(obstacles.begin(),
                        obstacles.end(),
                        [&](const auto& shape)
                        {
                            return std::isfinite(
                                WorldCollision::FirstHit(shape, samples[i], samples[i], .04));
                        }))
        {
            return false;
        }
        for (const auto& entry : world.Chunks())
        {
            const auto& chunk = entry.second;
            if (std::any_of(chunk.prefabs.begin(),
                            chunk.prefabs.end(),
                            [&](const auto& prefab)
                            {
                                return BuildingGeometry::Contains(prefab, samples[i]);
                            }))
            {
                return false;
            }
        }
    }
    return floor ||
           std::none_of(characters.begin(),
                        characters.end(),
                        [&](const Character& c)
                        {
                            return c.Alive() && Occupies(structure.Shape(0, 2), c.position);
                        });
}

bool GameSession::PlaceStructure(const PlacedStructure& structure)
{
    if (!CanPlace(structure) || !inventory.Consume(ItemKind::Supplies, structure.Cost()))
    {
        Log(L"배치 불가. 거리, 겹침, 물자를 확인하세요.");
        return false;
    }
    structures.push_back(structure);
    GainExperience(*Find(party.ControlledId()), Labor, BuildXp);
    SyncObstacles();
    Log(L"건축 완료 (물자 -" + std::to_wstring(structure.Cost()) + L")");
    return true;
}

int GameSession::NearbyBuiltDoor() const
{
    const auto* actor = Controlled();
    if (!actor || !actor->Conscious() || party.GameOver())
    {
        return -1;
    }
    int chosen = -1;
    double best = 1.8;
    for (std::size_t i = 0; i < structures.size(); ++i)
    {
        const auto& structure = structures[i];
        const double distance = Distance(actor->position, structure.center);
        if (structure.kind == BuildKind::Door && distance < best)
        {
            best = distance;
            chosen = static_cast<int>(i);
        }
    }
    return chosen;
}

bool GameSession::ToggleBuiltDoor(int index)
{
    const auto* actor = Controlled();
    if (!actor || !actor->Conscious() || party.GameOver() || index < 0 ||
        static_cast<std::size_t>(index) >= structures.size())
    {
        return false;
    }
    auto& door = structures[index];
    if (door.kind != BuildKind::Door || Distance(actor->position, door.center) >= 1.8)
    {
        return false;
    }
    const auto leaf = door.DoorLeaf(!door.open);
    if (std::any_of(characters.begin(),
                    characters.end(),
                    [&](const auto& c)
                    {
                        return c.Alive() && Occupies(leaf, c.position);
                    }))
    {
        Log(L"문이 움직일 자리에 인물이 있습니다.");
        return false;
    }
    door.open = !door.open;
    SyncObstacles();
    Log(door.open ? L"설치한 문을 열었습니다." : L"설치한 문을 닫았습니다.");
    return true;
}

void GameSession::Interact()
{
    auto* actor = Find(party.ControlledId());
    if (!actor || !actor->Conscious() || party.GameOver())
    {
        return;
    }
    CancelWork(*actor);
    Character* patient = nullptr;
    double best = 12;
    for (auto& c : characters)
    {
        if (c.id == actor->id || c.allegiance == Allegiance::Enemy || !c.Alive() || !c.discovered ||
            (c.Conscious() && c.hp >= c.maximumHp * .7))
        {
            continue;
        }
        const double d = Distance(actor->position, c.position);
        if (d < best)
        {
            best = d;
            patient = &c;
        }
    }
    if (patient)
    {
        actor->patient = patient->id;
        actor->treatment = 0;
        harvestTargets.erase(actor->id);
        Log(patient->name + L"에게 접근해 치료합니다. 이동하면 취소됩니다.");
        return;
    }
    const ResourceNode* nearest = nullptr;
    best = 10;
    for (const auto& node : resources)
    {
        const double d = Distance(actor->position, node.position);
        if (node.hp > 0 && d < best)
        {
            best = d;
            nearest = &node;
        }
    }
    if (nearest)
    {
        actor->patient = -1;
        harvestTargets[actor->id] = nearest->key;
        Log(nearest->kind == PropKind::Tree ? L"나무 채집 시작. 목재는 기본 물자로 수집됩니다."
                                            : L"광물 채굴 시작. 광물은 기본 물자로 수집됩니다.");
    }
    else
    {
        Log(L"가까운 구조 대상이나 채집 자원이 없습니다.");
    }
}

NearbyInteraction GameSession::FindNearbyInteraction() const
{
    NearbyInteraction result;
    const auto* actor = Controlled();
    if (!actor || !actor->Conscious() || actor->Traversing() || party.GameOver())
    {
        return result;
    }
    const int builtDoor = NearbyBuiltDoor();
    if (builtDoor >= 0)
    {
        result.kind = NearbyInteractionKind::BuiltDoor;
        result.id = builtDoor;
        result.position = structures[builtDoor].center;
        return result;
    }
    ResourceKey door;
    if (NearbyDoor(door))
    {
        result.kind = NearbyInteractionKind::Door;
        result.resource = door;
        result.position = BuildingGeometry::DoorPosition(*FindBuilding(door));
        return result;
    }
    constexpr double Reach = 2.2;
    double nearest = Reach;
    int priority = 4;
    const auto consider = [&](NearbyInteraction candidate, int rank)
    {
        const double distance = Distance(actor->position, candidate.position);
        // 벽 뒤나 닫힌 건물 안의 대상은 가까워도 안내하지 않는다.
        if (distance > Reach || !IsPositionVisible(candidate.position) ||
            !Visible(actor->position, candidate.position))
        {
            return;
        }
        if (rank < priority || (rank == priority && distance < nearest))
        {
            result = candidate;
            priority = rank;
            nearest = distance;
        }
    };
    for (const auto& c : characters)
    {
        if (c.id == actor->id || !c.Alive() || !c.discovered || c.kind != CreatureKind::Humanoid)
        {
            continue;
        }
        NearbyInteraction candidate;
        candidate.id = c.id;
        candidate.position = c.position;
        if (!c.Conscious() || (c.hp < c.maximumHp * .7 && c.allegiance != Allegiance::Enemy))
        {
            candidate.kind = NearbyInteractionKind::Patient;
            consider(candidate, 0);
        }
        else if (c.Conscious() && c.allegiance == Allegiance::Party)
        {
            candidate.kind = NearbyInteractionKind::Companion;
            consider(candidate, 2);
        }
    }
    for (const auto& station : stations)
    {
        const auto* building = FindBuilding(station.key.building);
        if (!building || !BuildingGeometry::Contains(*building, actor->position))
        {
            continue;
        }
        if (station.kind == StationKind::Container && ContainerContents(station.key).Total() == 0)
        {
            continue;
        }
        NearbyInteraction candidate;
        candidate.kind = NearbyInteractionKind::Station;
        candidate.position = station.position;
        candidate.station = station.key;
        consider(candidate, 1);
    }
    for (const auto& entry : world.Chunks())
    {
        for (std::size_t i = 0; i < entry.second.prefabs.size(); ++i)
        {
            const auto& building = entry.second.prefabs[i];
            if (FaunaCatalog::Species(building.index) >= 0)
            {
                const ResourceKey key{entry.second.x, entry.second.y, static_cast<int>(i)};
                if (AnimalTrust(key) < AnimalTrustRequired)
                {
                    NearbyInteraction candidate;
                    candidate.kind = NearbyInteractionKind::Animal;
                    candidate.position = building.position;
                    candidate.resource = key;
                    consider(candidate, 1);
                }
                continue;
            }
            if (!BuildingGeometry::IsBuilding(building) ||
                !BuildingGeometry::Contains(building, actor->position))
            {
                continue;
            }
            const ResourceKey key{entry.second.x, entry.second.y, static_cast<int>(i)};
            const auto* loot = BuildingLoot(key);
            if (loot && loot->Total() == 0)
            {
                continue;
            }
            NearbyInteraction candidate;
            candidate.kind = NearbyInteractionKind::BuildingCache;
            candidate.resource = key;
            candidate.position = CachePosition(building);
            consider(candidate, 1);
        }
    }
    for (const auto& corpse : corpses)
    {
        if (corpse.loot.Total() == 0)
        {
            continue;
        }
        NearbyInteraction candidate;
        candidate.kind = NearbyInteractionKind::Corpse;
        candidate.position = corpse.position;
        candidate.id = corpse.id;
        consider(candidate, 1);
    }
    for (const auto& node : resources)
    {
        if (node.hp <= 0)
        {
            continue;
        }
        NearbyInteraction candidate;
        candidate.kind = NearbyInteractionKind::Resource;
        candidate.position = node.position;
        candidate.resource = node.key;
        consider(candidate, 1);
    }
    return result;
}

bool GameSession::InteractNearby()
{
    const auto target = FindNearbyInteraction();
    switch (target.kind)
    {
        case NearbyInteractionKind::BuiltDoor:
            ToggleBuiltDoor(target.id);
            break;
        case NearbyInteractionKind::BuildingCache:
            if (BuildingLoot(target.resource) && AtBuildingCache(target.resource))
            {
                TakeBuildingLoot(target.resource, ItemKind::Food);
                TakeBuildingLoot(target.resource, ItemKind::Supplies);
            }
            else
            {
                SearchBuilding(target.resource);
            }
            break;
        case NearbyInteractionKind::Door:
            ToggleDoor(target.resource);
            break;
        case NearbyInteractionKind::Patient:
            RescueCharacter(target.id);
            break;
        case NearbyInteractionKind::Companion:
            TalkToCharacter(target.id);
            break;
        case NearbyInteractionKind::Station:
            UseStation(target.station);
            break;
        case NearbyInteractionKind::Corpse:
            LootCorpse(target.id);
            break;
        case NearbyInteractionKind::Animal:
            FeedAnimal(target.resource);
            break;
        case NearbyInteractionKind::Resource:
            HarvestResource(target.resource);
            break;
        case NearbyInteractionKind::None:
            return false;
    }
    // 실패 사유가 있더라도 표시한 키가 다른 대상의 채집/치료로 넘어가지 않게 한다.
    return true;
}

bool GameSession::SecondaryInteractNearby()
{
    const auto target = FindNearbyInteraction();
    if (target.kind == NearbyInteractionKind::Companion)
    {
        return GiveFoodToCharacter(target.id);
    }
    if (target.kind == NearbyInteractionKind::Patient)
    {
        const auto* patient = Find(target.id);
        if (patient && !patient->Conscious() && patient->allegiance != Allegiance::Party)
        {
            return ExecuteCharacter(target.id);
        }
    }
    return false;
}

void GameSession::Eat()
{
    auto* actor = Find(party.ControlledId());
    if (actor && actor->Conscious() && actor->hp < actor->maximumHp &&
        inventory.Consume(ItemKind::Food, 1))
    {
        actor->Recover(20);
        Log(L"음식 1개를 사용해 체력 20 회복");
    }
}

bool GameSession::Dodge(WorldPosition direction)
{
    auto* actor = Find(party.ControlledId());
    if (!actor || !actor->Conscious() || actor->Traversing() || actor->actionCooldown > 0 ||
        party.GameOver())
    {
        return false;
    }
    const double length = std::hypot(direction.x, direction.y);
    actor->actionDirection =
        length > .001 ? WorldPosition{direction.x / length, direction.y / length}
                      : WorldPosition{-std::sin(actor->heading), std::cos(actor->heading)};
    actor->heading = CharacterFacing::Yaw(actor->actionDirection);
    actor->Play(CharacterAction::Roll);
    actor->actionCooldown = RollCooldown;
    CancelWork(*actor);
    return true;
}

bool GameSession::Vault(WorldPosition direction)
{
    auto* actor = Find(party.ControlledId());
    if (!actor || !actor->Conscious() || actor->Traversing() || actor->actionCooldown > 0 ||
        party.GameOver())
    {
        return false;
    }
    const double length = std::hypot(direction.x, direction.y);
    direction = length > .001 ? WorldPosition{direction.x / length, direction.y / length}
                              : WorldPosition{-std::sin(actor->heading), std::cos(actor->heading)};
    const double travel = CharacterAnimation::RootMotion(
        CharacterAction::Vault, CharacterAnimation::Duration(CharacterAction::Vault));
    const auto origin = actor->position;
    const WorldPosition landing{origin.x + direction.x * travel, origin.y + direction.y * travel};
    const WorldCollision::Shape* obstacle = nullptr;
    double first = 1;
    for (const auto& shape : obstacles)
    {
        if (!shape.vaultable || Occupies(shape, landing))
        {
            continue;
        }
        // 정면의 구조물만 선택한다. 옆으로 스친 장애물은 넘을 대상으로 삼지 않는다.
        const double hit = WorldCollision::FirstHit(shape, origin, landing);
        if (hit < first)
        {
            first = hit;
            obstacle = &shape;
        }
    }
    if (!obstacle)
    {
        Log(L"이동하거나 바라보는 방향에 넘을 수 있는 창문·낮은 벽·바위가 없습니다.");
        return false;
    }
    for (const auto& shape : obstacles)
    {
        if (&shape != obstacle &&
            std::isfinite(WorldCollision::FirstHit(
                shape, origin, landing, WorldCollision::CharacterRadius - .00001)))
        {
            Log(L"넘는 경로나 착지 공간이 막혀 있습니다.");
            return false;
        }
    }
    CancelWork(*actor);
    actor->Play(CharacterAction::Vault);
    actor->actionDirection = direction;
    actor->heading = CharacterFacing::Yaw(direction);
    actor->traversalOrigin = origin;
    actor->vaultedObstacle = *obstacle;
    if (obstacle->radius == 0)
    {
        // 벽에 바짝 붙어서 시작해도 도약 자세가 나오기 전에 벽을 통과하지 않게 한다.
        const auto from = obstacle->Local(origin);
        const auto to = obstacle->Local(landing);
        const double start = obstacle->halfX > obstacle->halfY ? from.y : from.x;
        const double end = obstacle->halfX > obstacle->halfY ? to.y : to.x;
        if (start * end < 0)
        {
            actor->vaultContactDistance = travel * start / (start - end);
        }
    }
    actor->actionCooldown = VaultCooldown;
    return true;
}

bool GameSession::ToggleCombatWeapon()
{
    auto* actor = Find(party.ControlledId());
    if (!actor || !actor->Conscious() || actor->Traversing() || party.GameOver())
    {
        return false;
    }
    actor->rangedWeapon = !actor->rangedWeapon;
    if (actor->animation == CharacterAction::Fire)
    {
        actor->Play(CharacterAction::None);
    }
    Log(actor->rangedWeapon ? L"소총 전투로 전환" : L"근접 전투로 전환");
    return true;
}

void GameSession::AdvanceCorpseAnimations(double dt)
{
    dt = std::max(0.0, dt);
    for (auto& corpse : corpses)
    {
        corpse.animationTime = std::min(CharacterAnimation::Duration(CharacterAction::Fall),
                                        corpse.animationTime + dt);
        if (corpse.cleanupRemaining >= 0)
        {
            corpse.cleanupRemaining = std::max(0.0, corpse.cleanupRemaining - dt);
        }
    }
    // 화면 밖에서도 같은 시간으로 정리한다. 사망한 인물 기록은 승계/HUD에 남긴다.
    for (auto it = interactions.begin(); it != interactions.end();)
    {
        const auto* corpse = FindCorpse(it->second.target);
        if (it->second.action == InteractionAction::Loot && corpse && corpse->cleanupRemaining == 0)
        {
            it = interactions.erase(it);
        }
        else
        {
            ++it;
        }
    }
    corpses.erase(std::remove_if(corpses.begin(),
                                 corpses.end(),
                                 [](const Corpse& corpse)
                                 {
                                     return corpse.cleanupRemaining == 0;
                                 }),
                  corpses.end());
}

int GameSession::SpawnEnemy(WorldPosition position, CreatureKind kind)
{
    if (kind == CreatureKind::Humanoid)
    {
        const auto faction = static_cast<Faction>(nextRaiderFaction++ % int(Faction::Count));
        return SpawnRaider(position, faction);
    }
    Character c;
    c.id = nextEnemyId++;
    c.rangedWeapon = false;
    c.attackRange = 1.5;
    c.kind = kind;
    const int monsterPrefabs[] = {24, 25, 26, 29, 31, 32, 33, 34};
    c.visualPrefab = monsterPrefabs[c.id % 8];
    c.name = c.visualPrefab <= 27 ? L"방위 기계" : L"감염 생물";
    c.appearance = 51;
    c.belongings.Add(ItemKind::Food, 1);
    c.belongings.Add(ItemKind::Supplies, 2);
    c.position = position;
    c.allegiance = Allegiance::Enemy;
    c.hp = c.maximumHp = 55;
    characters.push_back(c);
    return c.id;
}

int GameSession::SpawnRaider(WorldPosition position, Faction faction)
{
    if (!Factions::Valid(faction))
    {
        return -1;
    }
    Character c;
    c.id = nextEnemyId++;
    c.faction = faction;
    c.allegiance = Allegiance::Enemy;
    c.position = position;
    const auto& definition = Factions::All[int(faction)];
    const int lineage = definition.lineages[(c.id / int(Faction::Count)) % 2];
    c.appearance = lineage * 16 + c.id % 16;
    AssignProfile(c);
    c.name = std::wstring(definition.name) + L" 사수";
    c.hp = c.maximumHp = 55;
    c.attackRange = 6.5;
    c.belongings.Add(ItemKind::Food, 1);
    c.belongings.Add(ItemKind::Supplies, 4);
    characters.push_back(c);
    return c.id;
}

int GameSession::LineageReputation(int lineage) const
{
    return lineage >= 0 && lineage < Factions::LineageCount ? lineageReputation[lineage] : 0;
}

void GameSession::ChangeReputation(const Character& target, int amount, const wchar_t* reason)
{
    if (target.kind != CreatureKind::Humanoid || !target.profile)
    {
        return;
    }
    const int lineage = target.profile->lineage;
    if (lineage < 0 || lineage >= Factions::LineageCount)
    {
        return;
    }
    auto& score = lineageReputation[lineage];
    const int previous = score;
    score = std::clamp(score + amount, -100, 100);
    const int delta = score - previous;
    Log(std::wstring(ExpeditionProfile::Lineages[lineage].name) + L" 호감도 " +
        (delta >= 0 ? L"+" : L"") + std::to_wstring(delta) + L" (" + reason + L") / " +
        std::to_wstring(score));
}

void GameSession::ApplyDamage(Character& target, double amount, Allegiance source, BodyPart part)
{
    const bool conscious = target.Conscious();
    const auto vaultOrigin =
        target.vaultedObstacle && Occupies(*target.vaultedObstacle, target.position)
            ? std::optional<WorldPosition>{target.traversalOrigin}
            : std::nullopt;
    target.Damage(amount, part);
    if (vaultOrigin && !target.Conscious())
    {
        target.position = *vaultOrigin;
    }
    if (conscious && !target.Conscious())
    {
        target.downedByParty = source == Allegiance::Party;
    }
}

void GameSession::SpawnWave(double dt)
{
    const auto* leader = Controlled();
    const WorldPosition focus = leader ? leader->position : WorldPosition{};
    // 사망자는 시체로 옮긴 뒤 AI 목록에서 제거한다. 기절자는 멀어져도 치명 시간을 유지한다.
    characters.erase(
        std::remove_if(characters.begin(),
                       characters.end(),
                       [&](const Character& c)
                       {
                           return c.allegiance == Allegiance::Enemy &&
                                  ((!c.Alive() && c.corpseCreated) ||
                                   (c.Conscious() && Distance(c.position, focus) > 80));
                       }),
        characters.end());
    if (!enemyWaves)
    {
        return;
    }
    nextWave -= dt;
    const auto count = std::count_if(characters.begin(),
                                     characters.end(),
                                     [](const Character& c)
                                     {
                                         return c.allegiance == Allegiance::Enemy && c.Conscious();
                                     });
    if (nextWave <= 0)
    {
        nextWave = 8;
        for (int i = 0; i < 2 && count + i < 12; ++i)
        {
            const double angle = nextEnemyId * 2.39996;
            SpawnEnemy({focus.x + std::cos(angle) * 14, focus.y + std::sin(angle) * 14},
                       nextEnemyId % 3 == 0 ? CreatureKind::Humanoid : CreatureKind::Monster);
        }
    }
}

double GameSession::ResourceHealth(ResourceKey key) const
{
    const auto it = resourceChanges.find(key);
    return it == resourceChanges.end() ? 3.0 : it->second;
}

void GameSession::SyncResources()
{
    SyncStations();
    resources.clear();
    for (const auto& entry : world.Chunks())
    {
        const auto& chunk = entry.second;
        for (std::size_t i = 0; i < chunk.props.size(); ++i)
        {
            const auto& prop = chunk.props[i];
            if (prop.kind == PropKind::Grass)
            {
                continue;
            }
            const ResourceKey key{chunk.x, chunk.y, static_cast<int>(i)};
            resources.push_back({key, prop.position, prop.kind, ResourceHealth(key)});
        }
    }
}

void GameSession::SyncObstacles()
{
    std::vector<WorldCollision::Shape> next;
    const auto appendBuilding = [&](const WorldPrefab& prefab, ResourceKey key)
    {
        const auto range = BlenderCollision::Buildings[prefab.index];
        const double cosine = std::cos(prefab.angle), sine = std::sin(prefab.angle);
        for (int i = range.first; i < range.first + range.count; ++i)
        {
            const auto& box = BlenderCollision::Walls[i];
            const double x = (box.minX + box.maxX) * .5, y = (box.minY + box.maxY) * .5;
            next.push_back({{prefab.position.x + x * cosine - y * sine,
                             prefab.position.y + x * sine + y * cosine},
                            (box.maxX - box.minX) * .5,
                            (box.maxY - box.minY) * .5,
                            prefab.angle,
                            0,
                            true,
                            box.vaultable});
        }
        next.push_back(BuildingGeometry::DoorShape(prefab, DoorOpen(key)));
    };
    for (const auto& entry : world.Chunks())
    {
        const auto& chunk = entry.second;
        for (std::size_t i = 0; i < chunk.props.size(); ++i)
        {
            const auto& prop = chunk.props[i];
            if (prop.kind != PropKind::Grass &&
                ResourceHealth({chunk.x, chunk.y, static_cast<int>(i)}) > 0)
            {
                next.push_back(
                    {prop.position,
                     0,
                     0,
                     0,
                     WorldCollision::PropRadius(prop.kind == PropKind::Tree, prop.scale),
                     false,
                     prop.kind == PropKind::Rock && prop.scale <= MaximumVaultRockScale});
            }
        }
        for (std::size_t prefabIndex = 0; prefabIndex < chunk.prefabs.size(); ++prefabIndex)
        {
            const auto& prefab = chunk.prefabs[prefabIndex];
            if (prefab.index < 0 || prefab.index >= 24)
            {
                continue;
            }
            appendBuilding(prefab, {chunk.x, chunk.y, static_cast<int>(prefabIndex)});
        }
    }
    // 거점 동료가 화면 밖에서 닫힌 문과 벽을 통과하지 않도록 확보한 건물의 충돌은 유지한다.
    for (const auto& entry : bases)
    {
        if (world.Chunks().count({entry.first.x, entry.first.y}) == 0)
        {
            appendBuilding(entry.second.building, entry.first);
        }
    }
    for (const auto& structure : structures)
    {
        if (structure.kind == BuildKind::Wall || structure.kind == BuildKind::LowWall)
        {
            next.push_back(structure.Shape(0, 2));
        }
        else if (structure.kind == BuildKind::Door)
        {
            next.push_back(structure.Shape(-.775, .45));
            next.push_back(structure.Shape(.775, .45));
            next.push_back(structure.DoorLeaf(structure.open));
        }
    }
    if (next != obstacles)
    {
        obstacles = std::move(next);
        ++obstacleRevision;
    }
}

const WorldPrefab* GameSession::FindBuilding(ResourceKey key) const
{
    const auto chunk = world.Chunks().find({key.x, key.y});
    if (chunk == world.Chunks().end())
    {
        const auto found = bases.find(key);
        return found == bases.end() ? nullptr : &found->second.building;
    }
    if (key.index < 0 || static_cast<std::size_t>(key.index) >= chunk->second.prefabs.size())
    {
        return nullptr;
    }
    const auto& prefab = chunk->second.prefabs[key.index];
    return BuildingGeometry::IsBuilding(prefab) ? &prefab : nullptr;
}

bool GameSession::DoorOpen(ResourceKey building) const
{
    return openDoors.count(building) != 0;
}

bool GameSession::NearbyDoor(ResourceKey& building) const
{
    const auto* actor = Controlled();
    if (!actor || !actor->Conscious() || party.GameOver())
    {
        return false;
    }
    double nearest = 1.8;
    bool found = false;
    for (const auto& entry : world.Chunks())
    {
        const auto& chunk = entry.second;
        for (std::size_t i = 0; i < chunk.prefabs.size(); ++i)
        {
            const auto& prefab = chunk.prefabs[i];
            if (!BuildingGeometry::IsBuilding(prefab))
            {
                continue;
            }
            const double d = Distance(actor->position, BuildingGeometry::DoorPosition(prefab));
            if (d < nearest)
            {
                nearest = d;
                building = {chunk.x, chunk.y, static_cast<int>(i)};
                found = true;
            }
        }
    }
    return found;
}

bool GameSession::ToggleNearbyDoor()
{
    ResourceKey building;
    if (!NearbyDoor(building))
    {
        return false;
    }
    ToggleDoor(building);
    return true; // 닫기가 막혔을 때 E가 채집/치료로 이어지지 않게 한다.
}

bool GameSession::ToggleDoor(ResourceKey building)
{
    auto* actor = Find(party.ControlledId());
    const auto* prefab = FindBuilding(building);
    if (!actor || !actor->Conscious() || party.GameOver() || !prefab ||
        Distance(actor->position, BuildingGeometry::DoorPosition(*prefab)) >= 1.8)
    {
        return false;
    }
    const bool opening = !DoorOpen(building);
    const auto panel = BuildingGeometry::DoorShape(*prefab, opening);
    for (const auto& c : characters)
    {
        const auto correction = panel.Correction(c.position);
        if (c.Alive() && std::hypot(correction.x, correction.y) > .00001)
        {
            Log(opening ? L"문이 열릴 자리에 인물이 있습니다."
                        : L"출입구에 인물이 있어 문을 닫을 수 없습니다.");
            return false;
        }
    }
    if (opening)
    {
        openDoors.insert(building);
    }
    else
    {
        openDoors.erase(building);
    }
    actor->patient = -1;
    actor->treatment = 0;
    harvestTargets.erase(actor->id);
    interactions.erase(actor->id);
    routes.erase(actor->id);
    SyncObstacles();
    Log(opening ? L"문을 열었습니다. E로 닫을 수 있습니다."
                : L"문을 닫았습니다. E로 열 수 있습니다.");
    return true;
}

bool GameSession::BuildingInteriorVisible(ResourceKey building) const
{
    const auto* prefab = FindBuilding(building);
    const auto* actor = Controlled();
    return prefab && actor && BuildingGeometry::Contains(*prefab, actor->position);
}

bool GameSession::IsPositionVisible(WorldPosition position) const
{
    const auto* actor = Controlled();
    for (const auto& entry : world.Chunks())
    {
        for (const auto& prefab : entry.second.prefabs)
        {
            if (BuildingGeometry::Contains(prefab, position) &&
                (!actor || !BuildingGeometry::Contains(prefab, actor->position)))
            {
                return false;
            }
        }
    }
    return true;
}

bool GameSession::Visible(WorldPosition from, WorldPosition to) const
{
    return !std::isfinite(WorldCollision::FirstHit(obstacles, from, to, 0, true));
}

bool GameSession::ClosedDoorSeparates(WorldPosition from, WorldPosition to) const
{
    // 현재 건물 24종은 출입구가 하나다. 닫힌 문을 사이에 둔 실내/실외는 연결되지 않는다.
    // 목적지가 움직여도 이 사실은 그대로이므로 막힌 실내까지 A*를 반복하지 않는다.
    for (const auto& entry : world.Chunks())
    {
        const auto& chunk = entry.second;
        for (std::size_t i = 0; i < chunk.prefabs.size(); ++i)
        {
            const auto& prefab = chunk.prefabs[i];
            if (BuildingGeometry::IsBuilding(prefab) &&
                !DoorOpen({chunk.x, chunk.y, static_cast<int>(i)}) &&
                BuildingGeometry::Contains(prefab, from) != BuildingGeometry::Contains(prefab, to))
            {
                return true;
            }
        }
    }
    return false;
}

bool GameSession::RecentlyUnreachable(int id, WorldPosition target) const
{
    const auto found = unreachableTargets.find(id);
    if (found == unreachableTargets.end())
    {
        return false;
    }
    return std::any_of(found->second.begin(),
                       found->second.end(),
                       [&](const UnreachableTarget& failed)
                       {
                           return failed.until > time && failed.revision == obstacleRevision &&
                                  Distance(failed.position, target) < .4;
                       });
}

bool GameSession::CannotReach(Character& c, WorldPosition target)
{
    if (!RecentlyUnreachable(c.id, target))
    {
        unreachableTargets[c.id].push_back({target, time + 3, obstacleRevision});
        if (c.id == party.ControlledId())
        {
            Log(L"대상에게 접근할 수 없어 작업을 중단했습니다.");
        }
    }
    routes.erase(c.id);
    c.activity = L"접근 불가";
    return false;
}

bool GameSession::Move(Character& c, WorldPosition target, double dt, double stop, bool navigate)
{
    if (dt <= 0)
    {
        return true;
    }
    std::vector<WorldCollision::Shape> nearby;
    for (const auto& shape : obstacles)
    {
        if (shape.Near(c.position, 1))
        {
            nearby.push_back(shape);
        }
    }
    c.position = WorldCollision::Move(c.position, {}, nearby);
    const double distance = Distance(c.position, target);
    if (distance <= stop + .00001)
    {
        return true;
    }
    WorldPosition destination{target.x + (c.position.x - target.x) * stop / distance,
                              target.y + (c.position.y - target.y) * stop / distance};
    if (!navigate)
    {
        routes.erase(c.id);
    }
    else
    {
        if (RecentlyUnreachable(c.id, target))
        {
            c.activity = L"접근 불가";
            return false;
        }
        if (ClosedDoorSeparates(c.position, target))
        {
            return CannotReach(c, target);
        }
        auto& route = routes[c.id];
        if (WorldCollision::Clear(obstacles, c.position, destination))
        {
            route.points.clear();
            route.stalled = 0;
        }
        else
        {
            const bool expired =
                route.next >= route.points.size() || route.revision != obstacleRevision ||
                route.stop != stop ||
                (Distance(route.target, target) > .6 && time >= route.nextPlan) ||
                !WorldCollision::Clear(obstacles, c.position, route.points[route.next]);
            if (expired)
            {
                // 문/청크 변화로 여러 AI의 경로가 동시에 무효화돼도 한 틱에 몰아서 탐색하지 않는다.
                // 예산 대기는 접근 실패와 다르다. 치료/채집 명령을 유지하고 다음 틱에 재개한다.
                if (navigationSearchesThisUpdate >= 2)
                {
                    c.activity = L"경로 대기";
                    return true;
                }
                ++navigationSearchesThisUpdate;
                ++navigationSearches;
                if (!WorldNavigation::FindPath(c.position, target, stop, obstacles, route.points))
                {
                    return CannotReach(c, target);
                }
                route.target = target;
                route.stop = stop;
                route.revision = obstacleRevision;
                route.next = 0;
                route.nextPlan = time + .35;
            }
            while (route.next < route.points.size() &&
                   Distance(c.position, route.points[route.next]) < .00001)
            {
                ++route.next;
            }
            if (route.next == route.points.size())
            {
                return true;
            }
            destination = route.points[route.next];
        }
    }
    const WorldPosition direction{destination.x - c.position.x, destination.y - c.position.y};
    const double d = Distance(c.position, destination);
    if (d < .00001)
    {
        return true;
    }
    const double speed = c.allegiance == Allegiance::Enemy ? 2.4 : 5;
    const double step = std::min(d, speed * dt) / d;
    const auto previous = c.position;
    c.position = WorldCollision::Move(c.position, {direction.x * step, direction.y * step}, nearby);
    const WorldPosition displacement{c.position.x - previous.x, c.position.y - previous.y};
    const double moved = std::hypot(displacement.x, displacement.y);
    c.walking = moved > .0001;
    if (c.walking)
    {
        const double duration = CharacterAnimation::Duration(CharacterAction::Walk);
        c.walkTime = std::fmod(
            c.walkTime + moved * duration / CharacterAnimation::WalkCycleDistance, duration);
    }
    c.heading = CharacterFacing::Yaw(c.walking ? displacement : direction);
    if (navigate)
    {
        auto& route = routes[c.id];
        route.stalled = Distance(previous, c.position) < .0001 ? route.stalled + dt : 0;
        if (route.stalled > 1)
        {
            return CannotReach(c, target);
        }
    }
    return true;
}

bool GameSession::Treat(Character& medic, Character& patient, double dt)
{
    if (medic.id == patient.id || !patient.Alive() ||
        (patient.Conscious() && patient.hp >= patient.maximumHp * .7))
    {
        return false;
    }
    medic.patient = patient.id;
    if (medic.treatmentCooldown > 0)
    {
        medic.treatment = 0;
        medic.activity = L"치료 준비";
        return true;
    }
    const bool visible = Visible(medic.position, patient.position);
    if (Distance(medic.position, patient.position) > 1.5 || !visible)
    {
        medic.activity = L"치료 접근";
        medic.treatment = 0;
        if (!Move(medic, patient.position, dt, visible ? 1.3 : 0))
        {
            medic.patient = -1;
            return false;
        }
        return true;
    }
    medic.activity = L"치료 중";
    const Skill skill =
        patient.profile && !patient.profile->Origin().breathes ? Crafting : Medicine;
    const int level = medic.SkillLevels(skill);
    const double speed = skill == Crafting ? CraftingSpeedPerLevel : MedicalSpeedPerLevel;
    medic.treatment += dt * (1 + level * speed);
    if (medic.treatment < 2.3)
    {
        return true;
    }
    medic.treatment = 0;
    medic.patient = -1;
    medic.treatmentCooldown = 1;
    if (inventory.Consume(ItemKind::Supplies, 2))
    {
        const bool sparedEnemy = patient.allegiance == Allegiance::Enemy;
        const bool recruit = patient.allegiance == Allegiance::Neutral && patient.slot >= 0;
        const bool rescued = patient.life == LifeState::Downed;
        const double recovery =
            40 + level * (skill == Crafting ? RepairPerLevel : TreatmentPerLevel);
        patient.Recover(recovery);
        if (rescued && !patient.rescueReputationGranted)
        {
            patient.rescueReputationGranted = true;
            ChangeReputation(patient, Factions::RescueReward, L"구조");
        }
        else if (!rescued && !patient.healingReputationGranted)
        {
            patient.healingReputationGranted = true;
            ChangeReputation(patient, Factions::HealReward, L"치료");
        }
        patient.HealWounds(recovery);
        GainExperience(medic, skill, TreatXp);
        if (sparedEnemy)
        {
            patient.allegiance = Allegiance::Neutral;
            patient.activity = L"구조됨 / 중립";
            Log(patient.name + L"을 살렸습니다. 중립으로 전환되어 자동 공격 대상에서 제외됩니다.");
        }
        else if (recruit)
        {
            patient.allegiance = Allegiance::Party;
            patient.name = L"구조한 동료";
            patient.order = CompanionOrder::Follow;
            patient.Bond(45);
            Log(L"생존자 영입! " + std::to_wstring(patient.slot + 1) +
                L"번 슬롯 / 대화·음식 선물로 친밀도 100에서 조종 해금");
        }
        else
        {
            Log(patient.name + L" 치료 완료 (물자 -2)");
        }
    }
    else if (patient.life == LifeState::Downed && !patient.emergencyAidUsed)
    {
        // 물자가 없어도 한 번의 무료 지혈로 구조 시간을 벌지만 의식을 되돌리지는 않는다.
        patient.emergencyAidUsed = true;
        patient.bleedRemaining += 8;
        GainExperience(medic, Medicine, StabilizeXp);
        Log(L"물자 부족: 응급 지혈로 8초 확보. 회복에는 물자가 필요합니다.");
    }
    return true;
}

void GameSession::Gather(Character& c, double dt)
{
    auto target = harvestTargets.find(c.id);
    if (target == harvestTargets.end())
    {
        return;
    }
    auto node = std::find_if(resources.begin(),
                             resources.end(),
                             [&](const ResourceNode& resource)
                             {
                                 return !(resource.key < target->second) &&
                                        !(target->second < resource.key);
                             });
    if (node == resources.end() || ResourceHealth(node->key) <= 0)
    {
        harvestTargets.erase(c.id);
        return;
    }
    c.activity = node->kind == PropKind::Tree ? L"나무 채집" : L"광물 채굴";
    const bool visible = Visible(c.position, node->position);
    if (Distance(c.position, node->position) > 1.5 || !visible)
    {
        if (!Move(c, node->position, dt, visible ? 1.3 : .9))
        {
            harvestTargets.erase(c.id);
        }
        return;
    }
    if (c.attackCooldown > 0 && c.animation != CharacterAction::Mine)
    {
        return;
    }
    c.heading =
        CharacterFacing::Yaw({node->position.x - c.position.x, node->position.y - c.position.y});
    if (c.animation != CharacterAction::Mine)
    {
        c.Play(CharacterAction::Mine);
        c.attackCooldown = CharacterAnimation::Duration(CharacterAction::Mine);
        return;
    }
    if (c.animationTime < 19.0 / 30 || c.harvestImpact)
    {
        return;
    }
    c.harvestImpact = true;
    c.attackFlash = .16;
    const double power = 1 + c.SkillLevels(Labor) * HarvestPowerPerLevel;
    const double hp = std::max(0.0, ResourceHealth(node->key) - power);
    GainExperience(c, Labor, HarvestXp);
    resourceChanges[node->key] = hp;
    node->hp = hp;
    if (hp <= 0)
    {
        drops.push_back({node->position,
                         ItemKind::Supplies,
                         node->kind == PropKind::Tree ? 4 : 6,
                         node->kind == PropKind::Tree ? L"목재" : L"광물",
                         nextDropId++});
        harvestTargets.erase(c.id);
        SyncObstacles();
    }
}

void GameSession::UpdateParty(Character& c,
                              WorldPosition movement,
                              double dt,
                              std::vector<int>& claimedPatients)
{
    if (!c.Conscious())
    {
        return;
    }
    if (c.Traversing())
    {
        double progress = CharacterAnimation::RootMotion(c.animation, c.animationTime);
        if (c.vaultContactDistance > 0)
        {
            constexpr auto vault = CharacterAction::Vault;
            const double contact =
                CharacterAnimation::RootMotion(vault, CharacterAnimation::VaultContactTime);
            const double travel =
                CharacterAnimation::RootMotion(vault, CharacterAnimation::Duration(vault));
            progress = progress <= contact
                           ? progress * c.vaultContactDistance / contact
                           : c.vaultContactDistance + (progress - contact) *
                                                          (travel - c.vaultContactDistance) /
                                                          (travel - contact);
        }
        const double step = progress - c.traversalProgress;
        const WorldPosition displacement{c.actionDirection.x * step, c.actionDirection.y * step};
        std::vector<WorldCollision::Shape> blockers;
        for (const auto& shape : obstacles)
        {
            if (c.vaultedObstacle && shape == *c.vaultedObstacle)
            {
                continue;
            }
            if (shape.Near(c.position, 1))
            {
                blockers.push_back(shape);
            }
        }
        if (c.vaultedObstacle)
        {
            const WorldPosition next{c.position.x + displacement.x, c.position.y + displacement.y};
            if (!WorldCollision::Clear(blockers, c.position, next))
            {
                // 동작 도중 출입문 등이 닫히면 장애물 안에 남지 않도록 시작점으로 돌아간다.
                c.position = c.traversalOrigin;
                c.Play(CharacterAction::None);
                return;
            }
            c.position = next;
        }
        else
        {
            c.position = WorldCollision::Move(c.position, displacement, blockers);
        }
        c.traversalProgress = progress;
        c.activity = c.animation == CharacterAction::Roll ? L"구르기" : L"낮은 장애물 넘기";
        if (c.animationTime >= CharacterAnimation::Duration(c.animation))
        {
            c.Play(CharacterAction::None);
        }
        return;
    }
    const auto* leader = Controlled();
    const bool manual = c.id == party.ControlledId();
    const double length = std::hypot(movement.x, movement.y);
    if (manual && length > 0)
    {
        if (c.animation == CharacterAction::Mine)
        {
            c.animation = CharacterAction::None;
        }
        CancelWork(c);
        c.activity = L"직접 이동";
        Move(c,
             {c.position.x + movement.x / length, c.position.y + movement.y / length},
             dt,
             0,
             false);
        return;
    }
    // 구조 직후 HP 40인 동료를 다시 치료할 때도 접근 대상이 따라오지 않게 한다.
    if (!manual && c.hp < c.maximumHp * .7 &&
        std::any_of(
            characters.begin(),
            characters.end(),
            [&](const Character& medic)
            {
                return medic.id != c.id && medic.allegiance == Allegiance::Party &&
                       medic.Conscious() && medic.patient == c.id && medic.treatmentCooldown <= 0;
            }))
    {
        c.patient = -1;
        c.treatment = 0;
        c.activity = L"치료 기다림";
        return;
    }
    // 대화 상대가 계속 따라 움직여 접근을 끝내지 못하는 것을 방지한다.
    for (const auto& task : interactions)
    {
        if (task.second.target == c.id &&
            (task.second.action == InteractionAction::Talk ||
             task.second.action == InteractionAction::GiveFood ||
             (task.second.action == InteractionAction::Bandage && task.first != c.id)))
        {
            c.activity = L"대화 기다림";
            return;
        }
    }
    if (PerformInteraction(c, dt))
    {
        return;
    }
    // 환자별 치료 담당자를 한 명으로 제한한다. 미해금 동료도 같은 구조 규칙을 사용한다.
    Character* patient = Find(c.patient);
    if (patient && std::find(claimedPatients.begin(), claimedPatients.end(), patient->id) !=
                       claimedPatients.end())
    {
        patient = nullptr;
        c.patient = -1;
        c.treatment = 0;
    }
    if (!manual && !c.drafted &&
        (!patient || !patient->Alive() ||
         (patient->Conscious() && patient->hp >= patient->maximumHp * .7)))
    {
        patient = nullptr;
        double priority = std::numeric_limits<double>::max();
        for (auto& other : characters)
        {
            if (other.id == c.id || other.allegiance == Allegiance::Enemy ||
                (other.allegiance == Allegiance::Neutral && other.slot < 0) || !other.Alive() ||
                !other.discovered || RecentlyUnreachable(c.id, other.position) ||
                (other.Conscious() && other.hp >= other.maximumHp * .55) ||
                std::find(claimedPatients.begin(), claimedPatients.end(), other.id) !=
                    claimedPatients.end())
            {
                continue;
            }
            const double d = Distance(c.position, other.position);
            if (d > 14)
            {
                continue;
            }
            const double score = d + (other.life == LifeState::Downed ? -100 : 0);
            if (score < priority)
            {
                priority = score;
                patient = &other;
            }
        }
        if (c.patient != (patient ? patient->id : -1))
        {
            c.treatment = 0;
        }
    }
    if (patient && Treat(c, *patient, dt))
    {
        claimedPatients.push_back(patient->id);
        return;
    }
    c.patient = -1;
    c.treatment = 0;
    if (c.drafted && harvestTargets.count(c.id) == 0)
    {
        UpdateDrafted(c, dt);
        return;
    }
    if (!manual && !c.drafted)
    {
        if (c.order == CompanionOrder::Follow && leader)
        {
            // 따라오기 상태의 동료는 조종 인물의 채집 대상을 공유해 행동을 보조한다.
            const auto leaderTarget = harvestTargets.find(leader->id);
            if (leaderTarget != harvestTargets.end())
            {
                harvestTargets[c.id] = leaderTarget->second;
            }
            else
            {
                harvestTargets.erase(c.id);
            }
        }
        if (c.order == CompanionOrder::Gather && harvestTargets.find(c.id) == harvestTargets.end())
        {
            double best = 10;
            for (const auto& node : resources)
            {
                const double d = Distance(c.position, node.position);
                if (ResourceHealth(node.key) > 0 && d < best &&
                    !RecentlyUnreachable(c.id, node.position))
                {
                    best = d;
                    harvestTargets[c.id] = node.key;
                }
            }
        }
    }
    const bool threat =
        std::any_of(characters.begin(),
                    characters.end(),
                    [&](const Character& other)
                    {
                        return other.allegiance == Allegiance::Enemy && other.Conscious() &&
                               Distance(c.position, other.position) < c.AttackReach() &&
                               Visible(c.position, other.position);
                    });
    if (!threat && harvestTargets.find(c.id) != harvestTargets.end())
    {
        Gather(c, dt);
        return;
    }
    if (manual)
    {
        c.activity = L"직접 조종 / 자동 전투";
        return;
    }
    if (c.order == CompanionOrder::Hold || c.order == CompanionOrder::AtBase)
    {
        c.activity = c.order == CompanionOrder::AtBase ? L"거점 대기" : L"지정 위치 대기";
        Move(c, c.holdPosition, dt, .2);
    }
    else if (leader)
    {
        c.activity = c.order == CompanionOrder::Gather ? L"주변 자원 탐색" : L"따라오기";
        const double angle = c.slot * 2.39996323;
        const double radius = 1.8 + (c.slot / 3) * .65;
        const WorldPosition offset{std::cos(angle) * radius, std::sin(angle) * radius};
        const WorldPosition formation{leader->position.x + offset.x, leader->position.y + offset.y};
        if (!Visible(leader->position, formation) || !Move(c, formation, dt, .5))
        {
            Move(c, leader->position, dt, 1.3);
        }
    }
}

void GameSession::UpdateEnemy(Character& c, double dt)
{
    if (!c.Conscious())
    {
        return;
    }
    const Character* target = nullptr;
    double nearest = 60;
    for (const auto& other : characters)
    {
        if (other.allegiance != Allegiance::Party || !other.Conscious() ||
            RecentlyUnreachable(c.id, other.position))
        {
            continue;
        }
        const double d = Distance(c.position, other.position);
        if (d < nearest)
        {
            nearest = d;
            target = &other;
        }
    }
    if (target)
    {
        const bool visible = Visible(c.position, target->position);
        c.activity = c.rangedWeapon ? L"사격 위치 확보" : L"추적";
        Move(c, target->position, dt, visible ? (c.rangedWeapon ? c.attackRange * .8 : 1.1) : 0);
    }
}

void GameSession::Combat()
{
    struct Hit
    {
        int target;
        double amount;
        Allegiance source;
        int owner;
    };

    std::vector<Hit> damage;
    for (auto& attacker : characters)
    {
        if (!attacker.Conscious() || attacker.allegiance == Allegiance::Neutral ||
            attacker.attackCooldown > 0 || attacker.patient >= 0 ||
            interactions.count(attacker.id) > 0 || attacker.Traversing())
        {
            continue;
        }
        Character* target = nullptr;
        const bool enemy = attacker.allegiance == Allegiance::Enemy;
        const bool focused = attacker.drafted && attacker.focusTarget >= 0;
        if (attacker.drafted && !focused && !attacker.fireAtWill)
        {
            continue;
        }
        double nearest = attacker.AttackReach();
        for (auto& other : characters)
        {
            if ((focused && other.id != attacker.focusTarget) || !other.Conscious() ||
                (enemy ? other.allegiance != Allegiance::Party
                       : other.allegiance != Allegiance::Enemy))
            {
                continue;
            }
            const double d = Distance(attacker.position, other.position);
            if (d < nearest && Visible(attacker.position, other.position))
            {
                nearest = d;
                target = &other;
            }
        }
        if (!target)
        {
            continue;
        }
        attacker.heading = CharacterFacing::Yaw(
            {target->position.x - attacker.position.x, target->position.y - attacker.position.y});
        attacker.attackCooldown = enemy ? 1.1 : .75;
        attacker.attackFlash = .18;
        attacker.combatRemaining = 3;
        if (attacker.allegiance == Allegiance::Party)
        {
            attacker.activity = focused ? L"지정 목표 공격" : L"자동 공격";
        }
        if (!attacker.rangedWeapon)
        {
            damage.push_back(
                {target->id, attacker.AttackDamage(), attacker.allegiance, attacker.id});
        }
        else
        {
            attacker.Play(CharacterAction::Fire, 7.0 / 30);
            const double length = std::max(.0001, Distance(attacker.position, target->position));
            const WorldPosition direction{(target->position.x - attacker.position.x) / length,
                                          (target->position.y - attacker.position.y) / length};
            projectiles.push_back({attacker.position,
                                   attacker.position,
                                   direction,
                                   attacker.id,
                                   attacker.allegiance,
                                   attacker.attackRange,
                                   attacker.AttackDamage()});
            GainExperience(attacker, Shooting, ShotXp);
            attacker.activity = enemy ? L"원거리 사격" : L"자동 사격";
        }
    }
    // 이번 틱의 공격을 모두 정한 뒤 피해를 적용해 순회 순서에 따른 선공 이득을 줄인다.
    for (const auto& hit : damage)
    {
        auto* target = Find(hit.target);
        // 같은 틱에 여러 공격이 예약돼도 첫 공격으로 기절한 대상에게 추가 공격하지 않는다.
        if (!target || !target->Conscious())
        {
            continue;
        }
        if (!target->Dodging())
        {
            ApplyDamage(*target, hit.amount, hit.source);
            GainExperience(*Find(hit.owner), Melee, MeleeXp);
        }
    }
}

void GameSession::CollectDrops(double dt)
{
    for (auto& drop : drops)
    {
        const Character* nearest = nullptr;
        double distance = 4.5;
        for (const auto& c : characters)
        {
            if (c.allegiance != Allegiance::Party || !c.Conscious())
            {
                continue;
            }
            const double d = Distance(c.position, drop.position);
            if (d < distance)
            {
                distance = d;
                nearest = &c;
            }
        }
        if (!nearest || inventory.Total() >= Inventory::Capacity)
        {
            continue;
        }
        if (distance < .7)
        {
            const int accepted = inventory.Add(drop.kind, drop.amount);
            drop.amount -= accepted;
            if (accepted > 0)
            {
                Log(drop.label + L" 자동 수집 +" + std::to_wstring(accepted));
            }
        }
        else
        {
            const double step = std::min(distance, 8 * dt) / distance;
            drop.position.x += (nearest->position.x - drop.position.x) * step;
            drop.position.y += (nearest->position.y - drop.position.y) * step;
        }
    }
    drops.erase(std::remove_if(drops.begin(),
                               drops.end(),
                               [](const ItemDrop& d)
                               {
                                   return d.amount <= 0;
                               }),
                drops.end());
}

void GameSession::Update(double dt, WorldPosition movement)
{
    if (party.GameOver())
    {
        return;
    }
    dt = std::max(0.0, std::min(dt, .1));
    AdvanceCorpseAnimations(dt);
    navigationSearchesThisUpdate = 0;
    time += dt;
    SpawnWave(dt);
    const auto* leader = Controlled();
    const WorldPosition focus = leader ? leader->position : WorldPosition{};
    world.Update(focus);
    SyncResources();
    SyncObstacles();
    // 실패한 작업은 잠시 제외하되, 지형 변화나 대상 이동 후에는 다시 시도할 수 있다.
    for (auto it = unreachableTargets.begin(); it != unreachableTargets.end();)
    {
        auto& failed = it->second;
        failed.erase(std::remove_if(failed.begin(),
                                    failed.end(),
                                    [&](const UnreachableTarget& target)
                                    {
                                        return target.until <= time ||
                                               target.revision != obstacleRevision;
                                    }),
                     failed.end());
        if (!Find(it->first) || failed.empty())
        {
            it = unreachableTargets.erase(it);
        }
        else
        {
            ++it;
        }
    }
    for (auto it = routes.begin(); it != routes.end();)
    {
        const auto* actor = Find(it->first);
        if (!actor || !actor->Conscious())
        {
            it = routes.erase(it);
        }
        else
        {
            ++it;
        }
    }
    for (auto& c : characters)
    {
        if (!c.discovered && Distance(c.position, focus) < 12 && IsPositionVisible(c.position))
        {
            c.discovered = true;
            Log(L"부상한 생존자 발견! E로 구조하거나 동료의 자동 치료를 기다리세요.");
        }
        c.walking = false;
        c.Tick(dt);
        if (!c.Conscious())
        {
            // 교류 도중 쓰러진 인물 때문에 상대 AI가 대화 대기에 갇히지 않게 한다.
            interactions.erase(c.id);
        }
    }
    std::vector<int> claimedPatients;
    // 직접 선택한 치료를 먼저 배정한다. 이후 AI가 같은 환자에게 물자를 이중 지출하지 않는다.
    if (auto* actor = Find(party.ControlledId()); actor && actor->Conscious())
    {
        UpdateParty(*actor, movement, dt, claimedPatients);
    }
    for (auto& c : characters)
    {
        if (c.allegiance == Allegiance::Party && c.id != party.ControlledId())
        {
            UpdateParty(c, {}, dt, claimedPatients);
        }
        else if (c.allegiance == Allegiance::Enemy)
        {
            UpdateEnemy(c, dt);
        }
    }
    Combat();
    UpdateProjectiles(dt);
    ProcessDeaths();
    CollectDrops(dt);
    const int previous = party.ControlledId();
    party.Resolve(characters); // 피해·치료 결과를 확정한 뒤 승계와 게임오버를 한 번만 판정한다.
    if (previous != party.ControlledId())
    {
        Log(L"조종 인물의 기절/사망으로 살아 있는 결속 동료에게 승계했습니다.");
    }
    if (party.GameOver())
    {
        Log(L"게임오버: 살아 있는 조종 해금 인물이 없습니다. R로 새로 시작");
    }
}

const Corpse* GameSession::FindCorpse(int id) const
{
    for (const auto& corpse : corpses)
    {
        if (corpse.id == id)
        {
            return &corpse;
        }
    }
    return nullptr;
}

bool GameSession::RescueCharacter(int id)
{
    auto* actor = Find(party.ControlledId());
    auto* target = Find(id);
    if (party.GameOver() || !actor || !actor->Conscious() || !target || !target->Alive() ||
        target->id == actor->id || (target->Conscious() && target->hp >= target->maximumHp * .7) ||
        target->kind != CreatureKind::Humanoid)
    {
        return false;
    }
    CancelWork(*actor);
    actor->patient = id;
    actor->treatment = 0;
    Log(target->name + L" 치료를 선택했습니다. 접근 후 물자 2개로 치료합니다.");
    return true;
}

bool GameSession::ExecuteCharacter(int id)
{
    auto* actor = Find(party.ControlledId());
    const auto* target = Find(id);
    if (party.GameOver() || !actor || !actor->Conscious() || !target ||
        target->life != LifeState::Downed || target->kind != CreatureKind::Humanoid ||
        target->allegiance == Allegiance::Party)
    {
        return false;
    }
    actor->patient = -1;
    actor->treatment = 0;
    harvestTargets.erase(actor->id);
    interactions[actor->id] = {InteractionAction::Execute, id, 0};
    Log(target->name + L" 처형을 선택했습니다. 접근 후 실행합니다. 이동하면 취소됩니다.");
    return true;
}

bool GameSession::LootCorpse(int id)
{
    auto* actor = Find(party.ControlledId());
    const auto* target = FindCorpse(id);
    if (party.GameOver() || !actor || !actor->Conscious() || !target)
    {
        return false;
    }
    if (target->loot.Total() <= 0)
    {
        Log(L"이미 수색한 빈 시체입니다.");
        return false;
    }
    if (inventory.Total() >= Inventory::Capacity)
    {
        Log(L"가방이 가득 찼습니다. 시체의 아이템은 유지됩니다.");
        return false;
    }
    actor->patient = -1;
    actor->treatment = 0;
    harvestTargets.erase(actor->id);
    interactions[actor->id] = {InteractionAction::Loot, id, 0};
    Log(target->name + L" 시체 수색을 시작합니다. 이동하면 취소됩니다.");
    return true;
}

bool GameSession::HarvestResource(ResourceKey key)
{
    auto* actor = Find(party.ControlledId());
    if (party.GameOver() || !actor || !actor->Conscious())
    {
        return false;
    }
    const auto node = std::find_if(resources.begin(),
                                   resources.end(),
                                   [&](const ResourceNode& n)
                                   {
                                       return !(key < n.key) && !(n.key < key);
                                   });
    if (node == resources.end() || ResourceHealth(key) <= 0)
    {
        return false;
    }
    CancelWork(*actor);
    harvestTargets[actor->id] = key;
    Log(L"선택한 자원을 채집합니다. 이동하면 취소됩니다.");
    return true;
}

const WorldPrefab* GameSession::FindAnimal(ResourceKey key) const
{
    const auto chunk = world.Chunks().find({key.x, key.y});
    if (chunk == world.Chunks().end() || key.index < 0 ||
        static_cast<std::size_t>(key.index) >= chunk->second.prefabs.size())
    {
        return nullptr;
    }
    const auto& prefab = chunk->second.prefabs[key.index];
    return FaunaCatalog::Species(prefab.index) >= 0 ? &prefab : nullptr;
}

int GameSession::AnimalTrust(ResourceKey key) const
{
    const auto found = animalTrust.find(key);
    return found == animalTrust.end() ? 0 : found->second;
}

bool GameSession::FeedAnimal(ResourceKey key)
{
    auto* actor = Find(party.ControlledId());
    const auto* animal = FindAnimal(key);
    if (!actor || !actor->Conscious() || actor->Traversing() || party.GameOver() || !animal ||
        AnimalTrust(key) >= AnimalTrustRequired || !IsPositionVisible(animal->position))
    {
        return false;
    }
    if (inventory.Count(ItemKind::Food) == 0)
    {
        Log(L"동물에게 줄 음식이 없습니다.");
        return false;
    }
    const auto task = interactions.find(actor->id);
    if (task != interactions.end() && task->second.action == InteractionAction::FeedAnimal &&
        !(task->second.building < key) && !(key < task->second.building))
    {
        return true;
    }
    CancelWork(*actor);
    PendingInteraction feeding{InteractionAction::FeedAnimal, 0, 0};
    feeding.building = key;
    interactions[actor->id] = feeding;
    return true;
}

bool GameSession::PerformAnimalFeeding(Character& actor, PendingInteraction& task, double dt)
{
    const auto* animal = FindAnimal(task.building);
    if (!animal || AnimalTrust(task.building) >= AnimalTrustRequired ||
        inventory.Count(ItemKind::Food) == 0)
    {
        return false;
    }
    const bool visible = Visible(actor.position, animal->position);
    if (!visible || Distance(actor.position, animal->position) > AnimalFeedReach)
    {
        task.progress = 0;
        actor.activity = L"동물에게 접근";
        return Move(actor, animal->position, dt, visible ? AnimalFeedReach - .3 : 0);
    }
    actor.activity = L"동물 길들이는 중";
    if (actor.hurtFlash > 0)
    {
        task.progress = 0;
        return true;
    }
    task.progress += dt;
    if (task.progress < AnimalFeedDuration)
    {
        return true;
    }
    if (inventory.Consume(ItemKind::Food, 1))
    {
        auto& trust = animalTrust[task.building];
        trust =
            std::min(AnimalTrustRequired,
                     trust + AnimalTrustPerFood + actor.SkillLevels(Animals) * AnimalTrustPerLevel);
        GainExperience(actor, Animals, FeedAnimalXp);
        Log(trust == AnimalTrustRequired ? L"동물 길들이기 완료"
                                         : L"동물 신뢰도 " + std::to_wstring(trust));
    }
    return false;
}

bool GameSession::PerformInteraction(Character& actor, double dt)
{
    auto task = interactions.find(actor.id);
    if (task == interactions.end())
    {
        return false;
    }
    const auto action = task->second.action;
    if (action == InteractionAction::Search || action == InteractionAction::Bandage ||
        action == InteractionAction::FeedAnimal)
    {
        const bool active =
            action == InteractionAction::Search    ? PerformSearch(actor, task->second, dt)
            : action == InteractionAction::Bandage ? PerformBandage(actor, task->second, dt)
                                                   : PerformAnimalFeeding(actor, task->second, dt);
        if (!active)
        {
            interactions.erase(task);
        }
        return true;
    }
    if (task->second.action >= InteractionAction::SearchBuilding &&
        task->second.action <= InteractionAction::ClaimBase)
    {
        return PerformBuildingInteraction(actor, dt);
    }
    WorldPosition targetPosition;
    const bool social = task->second.action == InteractionAction::Talk ||
                        task->second.action == InteractionAction::GiveFood;
    if (social)
    {
        const auto* target = Find(task->second.target);
        const bool food = task->second.action == InteractionAction::GiveFood;
        if (!target || !target->Conscious() || target->allegiance != Allegiance::Party ||
            time < (food ? target->nextFoodGift : target->nextConversation))
        {
            interactions.erase(task);
            return false;
        }
        targetPosition = target->position;
        actor.activity = food ? L"음식 선물" : L"대화 중";
    }
    else if (task->second.action == InteractionAction::Execute)
    {
        const auto* target = Find(task->second.target);
        if (!target || target->life != LifeState::Downed || target->allegiance == Allegiance::Party)
        {
            interactions.erase(task);
            return false;
        }
        targetPosition = target->position;
        actor.activity = L"처형 접근/실행";
    }
    else
    {
        const auto* target = FindCorpse(task->second.target);
        if (!target || target->loot.Total() <= 0)
        {
            interactions.erase(task);
            return false;
        }
        targetPosition = target->position;
        actor.activity = L"시체 수색";
    }
    const bool visible = Visible(actor.position, targetPosition);
    if (Distance(actor.position, targetPosition) > 1.7 || !visible)
    {
        task->second.progress = 0;
        if (!Move(actor, targetPosition, dt, visible ? 1.4 : 0))
        {
            interactions.erase(task);
            return false;
        }
        return true;
    }
    task->second.progress += dt;
    if (task->second.progress < .7)
    {
        return true;
    }
    if (social)
    {
        auto* target = Find(task->second.target);
        const bool food = task->second.action == InteractionAction::GiveFood;
        if (!food || inventory.Consume(ItemKind::Food, 1))
        {
            const bool wasUnlocked = target->controlUnlocked;
            const double affinity = (food ? 20 : 10) + actor.SkillLevels(Social) * AffinityPerLevel;
            const int gained = static_cast<int>(std::min(100.0 - target->affinity, affinity));
            target->Bond(affinity);
            GainExperience(actor, Social, food ? GiftXp : TalkXp);
            if (food)
            {
                target->nextFoodGift = time + 4;
                target->Recover(10);
            }
            else
            {
                target->nextConversation = time + 8;
            }
            Log(target->name + (food ? L" 음식 선물 +" : L" 대화 +") + std::to_wstring(gained) +
                L" / 친밀도 " + std::to_wstring(static_cast<int>(target->affinity)));
            if (!wasUnlocked && target->controlUnlocked)
            {
                Log(L"친밀도 100! " + std::to_wstring(target->slot + 1) +
                    L"번 키로 조종할 수 있습니다.");
            }
        }
        else
        {
            Log(L"선물할 음식이 없습니다.");
        }
    }
    else if (task->second.action == InteractionAction::Execute)
    {
        auto* target = Find(task->second.target);
        target->hp = 0;
        target->life = LifeState::Dead;
        target->downedByParty = true;
        target->activity = L"사망";
        Log(target->name + L" 처형 완료. 시체를 선택해 아이템을 수색할 수 있습니다.");
    }
    else
    {
        for (auto& corpse : corpses)
        {
            if (corpse.id != task->second.target)
            {
                continue;
            }
            int total = 0;
            for (int i = 0; i < static_cast<int>(ItemKind::Count); ++i)
            {
                const auto kind = static_cast<ItemKind>(i);
                const int accepted = inventory.Add(kind, corpse.loot.Count(kind));
                corpse.loot.Consume(kind, accepted);
                total += accepted;
            }
            if (corpse.loot.Total() == 0)
            {
                corpse.cleanupRemaining =
                    corpse.cleanupRemaining < 0
                        ? Corpse::LootedLifetime
                        : std::min(corpse.cleanupRemaining, Corpse::LootedLifetime);
            }
            Log(L"시체 수색: 아이템 " + std::to_wstring(total) + L"개 획득. 잔량 " +
                std::to_wstring(corpse.loot.Total()) + L"개");
            break;
        }
    }
    actor.attackCooldown = .7;
    interactions.erase(task);
    return true;
}

void GameSession::ProcessDeaths()
{
    for (auto& c : characters)
    {
        if (c.Alive() || c.corpseCreated)
        {
            continue;
        }
        if (c.downedByParty)
        {
            ChangeReputation(c, Factions::KillPenalty, L"살해");
        }
        Corpse corpse;
        corpse.appearance = c.appearance;
        corpse.visualPrefab = c.visualPrefab;
        corpse.heading = c.heading;
        corpse.id = c.id;
        corpse.name = c.name;
        corpse.position = c.position;
        corpse.kind = c.kind;
        corpse.loot = c.belongings;
        corpse.animationTime = c.animation == CharacterAction::Fall ? c.animationTime : 0;
        if (c.bleedRemaining <= 0)
        {
            corpse.cleanupRemaining = Corpse::BleedoutLifetime;
        }
        if (corpse.loot.Total() == 0)
        {
            corpse.cleanupRemaining = Corpse::LootedLifetime;
        }
        c.belongings = Inventory();
        c.corpseCreated = true;
        corpses.push_back(corpse); // 보상을 바닥에 생성하지 않고 시체 내부에 한 번만 보관한다.
        interactions.erase(c.id);
        harvestTargets.erase(c.id);
    }
}

int GameSession::SpawnSurvivor(WorldPosition position, int appearance)
{
    for (int slot = 0; slot < PartyController::MaximumSlots; ++slot)
    {
        const bool occupied = std::any_of(characters.begin(),
                                          characters.end(),
                                          [slot](const Character& c)
                                          {
                                              return c.slot == slot;
                                          });
        if (occupied)
        {
            continue;
        }
        Character c;
        c.id = slot + 1;
        c.slot = slot;
        c.appearance = std::max(0, std::min(appearance, 127));
        c.name = L"부상한 생존자 " + std::to_wstring(slot + 1);
        AssignProfile(c);
        c.position = position;
        c.allegiance = Allegiance::Neutral;
        c.life = LifeState::Downed;
        c.Play(CharacterAction::Fall, CharacterAnimation::Duration(CharacterAction::Fall));
        c.hp = 0;
        c.discovered = false;
        c.bleedRemaining = 45;
        characters.push_back(c);
        return c.id;
    }
    return -1;
}

bool GameSession::BeginSocialInteraction(int id, InteractionAction action)
{
    auto* actor = Find(party.ControlledId());
    const auto* target = Find(id);
    const bool food = action == InteractionAction::GiveFood;
    if (party.GameOver() || !actor || !actor->Conscious() || !target || target->id == actor->id ||
        !target->Conscious() || target->allegiance != Allegiance::Party)
    {
        return false;
    }
    if (time < (food ? target->nextFoodGift : target->nextConversation))
    {
        Log(L"잠시 뒤 다시 교류할 수 있습니다.");
        return false;
    }
    if (food && inventory.Count(ItemKind::Food) == 0)
    {
        Log(L"선물할 음식이 없습니다.");
        return false;
    }
    actor->patient = -1;
    actor->treatment = 0;
    harvestTargets.erase(actor->id);
    interactions[actor->id] = {action, id, 0};
    return true;
}

bool GameSession::TalkToCharacter(int id)
{
    return BeginSocialInteraction(id, InteractionAction::Talk);
}

bool GameSession::GiveFoodToCharacter(int id)
{
    return BeginSocialInteraction(id, InteractionAction::GiveFood);
}

void GameSession::UpdateProjectiles(double dt)
{
    for (auto& bullet : projectiles)
    {
        bullet.previous = bullet.position;
        const double step = std::min(bullet.remaining, Projectile::Speed * dt);
        if (step <= 0)
        {
            continue;
        }
        Character* hit = nullptr;
        const WorldPosition end{bullet.position.x + bullet.direction.x * step,
                                bullet.position.y + bullet.direction.y * step};
        const double wall = WorldCollision::FirstHit(obstacles, bullet.position, end, 0, true);
        double first = std::isfinite(wall) ? wall * step : step + 1;
        // 선분-원 교차로 빠른 탄환도 뚫고 지나가지 않는다. 기절·시체·아군은 제외한다.
        for (auto& target : characters)
        {
            const bool hostile = bullet.allegiance == Allegiance::Enemy
                                     ? target.allegiance == Allegiance::Party
                                     : bullet.allegiance == Allegiance::Party &&
                                           target.allegiance == Allegiance::Enemy;
            if (!target.Conscious() || target.Dodging() || !hostile || target.id == bullet.owner)
            {
                continue;
            }
            const double dx = target.position.x - bullet.position.x;
            const double dy = target.position.y - bullet.position.y;
            const double along = dx * bullet.direction.x + dy * bullet.direction.y;
            const double perpendicular = dx * dx + dy * dy - along * along;
            if (perpendicular > .16)
            {
                continue;
            }
            const double radius = std::sqrt(std::max(0.0, .16 - perpendicular));
            const double enter = std::max(0.0, along - radius);
            if (along + radius >= 0 && enter <= step && enter < first)
            {
                first = enter;
                hit = &target;
            }
        }
        const double travel = std::min(first, step);
        bullet.position.x += bullet.direction.x * travel;
        bullet.position.y += bullet.direction.y * travel;
        bullet.remaining -= travel;
        if (hit)
        {
            const auto part = static_cast<BodyPart>((static_cast<unsigned>(bullet.owner) +
                                                     static_cast<unsigned>(hit->id) +
                                                     static_cast<unsigned>(time * 4)) %
                                                    4);
            ApplyDamage(*hit, bullet.damage, bullet.allegiance, part);
        }
        if (hit || std::isfinite(wall))
        {
            bullet.remaining = 0;
        }
    }
    projectiles.erase(std::remove_if(projectiles.begin(),
                                     projectiles.end(),
                                     [](const Projectile& p)
                                     {
                                         return p.remaining <= .00001;
                                     }),
                      projectiles.end());
}
