#pragma once
#include "Character.h"
#include "PartyController.h"
#include "Inventory.h"
#include "ChunkWorld.h"
#include "WorldNavigation.h"
#include "FieldConstruction.h"
#include <map>
#include <tuple>
#include <vector>
#include <set>

struct ResourceKey
{
    std::int64_t x = 0, y = 0;
    int index = 0;

    bool operator<(const ResourceKey& other) const
    {
        return std::tie(x, y, index) < std::tie(other.x, other.y, other.index);
    }
};

struct ResourceNode
{
    ResourceKey key;
    WorldPosition position;
    PropKind kind = PropKind::Tree;
    double hp = 3;
};

struct ItemDrop
{
    WorldPosition position;
    ItemKind kind = ItemKind::Supplies;
    int amount = 0;
    std::wstring label;
    int id = 0;
};

// AI와 별도로 시체를 유지한다. 수색 완료/출혈사 이후에는 지연 정리한다.
struct Corpse
{
    int appearance = 0, visualPrefab = -1;
    float heading = 0;
    int id = 0;
    std::wstring name;
    WorldPosition position;
    CreatureKind kind = CreatureKind::Humanoid;
    Inventory loot;
    double animationTime = 0;
    static constexpr double LootedLifetime = 30, BleedoutLifetime = 60;
    double cleanupRemaining = -1; // 음수는 미수색 보존, 0은 제거 대상이다.
};

// 탄환은 즉시 피해 대신 이동 경로와 남은 사거리를 가진다. 기절한 대상은 관통한다.
struct Projectile
{
    WorldPosition position, previous, direction;
    int owner = 0;
    Allegiance allegiance = Allegiance::Party; // 발사 시점의 진영을 보존한다.
    double remaining = 0;
    static constexpr double Speed = 18;
    double damage = ProgressionTuning::BaseRangedDamage;
};

enum class StationKind
{
    Container,
    Bed,
    Workbench,
    Kitchen
};

struct StationKey
{
    ResourceKey building;
    int index = 0;

    bool operator<(const StationKey& other) const
    {
        return std::tie(building, index) < std::tie(other.building, other.index);
    }
};

struct BuildingStation
{
    StationKey key;
    WorldPosition position;
    StationKind kind;
};

enum class NearbyInteractionKind
{
    None,
    Door,
    BuiltDoor,
    BuildingCache,
    Patient,
    Companion,
    Station,
    Corpse,
    Animal,
    Resource
};

// UI와 입력이 같은 근접 대상을 사용한다. 렌더링 좌표나 키 표시는 씬에서 정한다.
struct NearbyInteraction
{
    NearbyInteractionKind kind = NearbyInteractionKind::None;
    WorldPosition position;
    int id = -1;
    ResourceKey resource;
    StationKey station;
};

struct BaseState
{
    WorldPrefab building;
    Inventory storage;
};

enum class InteractionAction
{
    Talk,
    GiveFood,
    Execute,
    Loot,
    SearchBuilding,
    Rest,
    Maintain,
    Cook,
    ClaimBase,
    Search,
    Bandage,
    FeedAnimal
};

struct PendingInteraction
{
    InteractionAction action;
    int target;
    double progress = 0;
    StationKey station;
    ResourceKey building{};
    BodyPart part = BodyPart::Torso;
};

// OpenGL과 무관한 게임 상태다. 씬 교체·카메라·청크 언로드가 인물과 보상을 초기화하지 않는다.
class GameSession
{
public:
    explicit GameSession(bool enemyWaves = true, std::unique_ptr<ChunkGenerator> generator = {});
    void Update(double dt, WorldPosition movement = {});
    bool SelectSlot(int slot);
    void OrderCompanions(CompanionOrder order);
    bool SetDrafted(bool drafted);
    void ToggleFireAtWill();
    bool OrderMove(WorldPosition destination);
    bool OrderAttack(int target);
    void StopOrder();
    bool SearchBuilding(ResourceKey building);
    const Inventory* BuildingLoot(ResourceKey building) const;
    bool AtBuildingCache(ResourceKey building) const;
    int TakeBuildingLoot(ResourceKey building, ItemKind kind);
    double SearchProgress(ResourceKey building) const;
    bool BandageCharacter(int id, BodyPart part);
    bool CanPlace(const PlacedStructure& structure) const;
    bool PlaceStructure(const PlacedStructure& structure);
    bool ToggleBuiltDoor(int index);
    int NearbyBuiltDoor() const;

    const std::vector<PlacedStructure>& Structures() const
    {
        return structures;
    }

    void Interact();
    NearbyInteraction FindNearbyInteraction() const;
    bool InteractNearby();
    bool SecondaryInteractNearby();
    bool NearbyDoor(ResourceKey& building) const;
    bool ToggleNearbyDoor();
    bool ToggleDoor(ResourceKey building);
    bool DoorOpen(ResourceKey building) const;
    bool BuildingInteriorVisible(ResourceKey building) const;
    bool IsPositionVisible(WorldPosition position) const;
    void Reset();
    void StartExpedition(ExpeditionProfile::Record profile, int appearance, std::wstring name);
    void Eat();

    const std::vector<BuildingStation>& Stations() const
    {
        return stations;
    }

    const BuildingStation* FindStation(StationKey key) const;
    Inventory ContainerContents(StationKey key) const;
    bool UseStation(StationKey key);
    bool ClaimBase(ResourceKey building);
    bool IsBase(ResourceKey building) const;
    bool FocusBase(ResourceKey building);

    const std::optional<ResourceKey>& ActiveBase() const
    {
        return activeBase;
    }

    const BaseState* Base(ResourceKey building) const;
    bool CanUseBaseStorage() const;
    int TransferBaseItem(ItemKind kind, int amount); // 양수 입고, 음수 출고
    bool StationCompanion(int slot);
    bool RecallCompanion(int slot);
    bool Dodge(WorldPosition direction = {});
    bool Vault(WorldPosition direction = {});
    bool ToggleCombatWeapon();
    bool FeedAnimal(ResourceKey key);
    int AnimalTrust(ResourceKey key) const;
    void AdvanceCorpseAnimations(double dt);
    int SpawnEnemy(WorldPosition position, CreatureKind kind = CreatureKind::Monster);
    int SpawnRaider(WorldPosition position, Faction faction);
    int LineageReputation(int lineage) const;
    bool RescueCharacter(int id);
    bool TalkToCharacter(int id);
    bool GiveFoodToCharacter(int id);
    int SpawnSurvivor(WorldPosition position, int appearance);

    const std::vector<Projectile>& Projectiles() const
    {
        return projectiles;
    }

    bool ExecuteCharacter(int id);
    bool LootCorpse(int id);
    bool HarvestResource(ResourceKey key);
    const Corpse* FindCorpse(int id) const;

    const std::vector<Corpse>& Corpses() const
    {
        return corpses;
    }

    Character* Find(int id);
    const Character* Find(int id) const;
    const Character* Controlled() const;

    const std::vector<Character>& Characters() const
    {
        return characters;
    }

    const std::vector<ItemDrop>& Drops() const
    {
        return drops;
    }

    const std::vector<ResourceNode>& Resources() const
    {
        return resources;
    }

    const ChunkWorld& World() const
    {
        return world;
    }

    const PartyController& Party() const
    {
        return party;
    }

    Inventory& Bag()
    {
        return inventory;
    }

    const Inventory& Bag() const
    {
        return inventory;
    }

    const std::vector<std::wstring>& Messages() const
    {
        return messages;
    }

    double Time() const
    {
        return time;
    }

    double ResourceHealth(ResourceKey key) const;

    // 성능 진단용 누적 탐색 횟수다. 문이 닫힌 뒤 불필요한 재탐색 여부를 확인할 때 사용한다.
    std::uint64_t NavigationSearchCount() const
    {
        return navigationSearches;
    }

private:
    struct NavigationRoute
    {
        WorldPosition target;
        std::vector<WorldPosition> points;
        std::size_t next = 0, revision = 0;
        double stop = -1, nextPlan = 0, stalled = 0;
    };

    struct UnreachableTarget
    {
        WorldPosition position;
        double until = 0;
        std::size_t revision = 0;
    };

    ChunkWorld world;
    std::vector<WorldCollision::Shape> obstacles;
    std::size_t obstacleRevision = 0;
    std::uint64_t navigationSearches = 0;
    int navigationSearchesThisUpdate = 0;
    std::map<int, NavigationRoute> routes;
    std::map<int, std::vector<UnreachableTarget>> unreachableTargets;
    std::set<ResourceKey> openDoors;
    std::vector<BuildingStation> stations;
    std::map<StationKey, Inventory> containers;
    std::map<ResourceKey, BaseState> bases;
    std::optional<ResourceKey> activeBase;
    bool PerformBuildingInteraction(Character& actor, double dt);
    bool BuildingSafe(ResourceKey building) const;
    void SyncStations();
    std::map<ResourceKey, Inventory> buildingLoot;
    std::vector<PlacedStructure> structures;
    std::vector<Character> characters;
    PartyController party;
    Inventory inventory;
    std::vector<ItemDrop> drops;
    std::vector<Corpse> corpses;
    std::map<ResourceKey, int> animalTrust;
    std::vector<Projectile> projectiles;
    std::map<int, PendingInteraction> interactions;
    int nextDropId = 1;
    std::vector<ResourceNode> resources;
    // 변경한 자원만 기록한다. 아직 방문하지 않은 무한 맵 전체를 메모리에 보관하지 않는다.
    std::map<ResourceKey, double> resourceChanges;
    std::map<int, ResourceKey> harvestTargets;
    std::vector<std::wstring> messages;
    bool enemyWaves;
    int nextEnemyId = 100;
    double time = 0, nextWave = 8;
    int nextRaiderFaction = 0;
    std::array<int, Factions::LineageCount> lineageReputation{};
    void ChangeReputation(const Character& target, int amount, const wchar_t* reason);
    void ApplyDamage(Character& target,
                     double amount,
                     Allegiance source,
                     BodyPart part = BodyPart::Torso);
    void Log(const std::wstring& message);
    void SyncResources();
    void CancelWork(Character& actor);
    void GainExperience(Character& actor, ExpeditionProfile::Skill skill, double amount);
    bool PerformAnimalFeeding(Character& actor, PendingInteraction& task, double dt);
    const WorldPrefab* FindAnimal(ResourceKey key) const;
    bool PerformSearch(Character& actor, PendingInteraction& task, double dt);
    bool PerformBandage(Character& actor, PendingInteraction& task, double dt);
    void UpdateDrafted(Character& actor, double dt);
    void SyncObstacles();
    const WorldPrefab* FindBuilding(ResourceKey building) const;
    bool Visible(WorldPosition from, WorldPosition to) const;
    bool ClosedDoorSeparates(WorldPosition from, WorldPosition to) const;
    bool RecentlyUnreachable(int id, WorldPosition target) const;
    bool CannotReach(Character& character, WorldPosition target);
    bool Move(Character& character,
              WorldPosition target,
              double dt,
              double stop = 0,
              bool navigate = true);
    bool Treat(Character& medic, Character& patient, double dt);
    void UpdateParty(Character& character,
                     WorldPosition movement,
                     double dt,
                     std::vector<int>& claimedPatients);
    void UpdateEnemy(Character& character, double dt);
    void Combat();
    void UpdateProjectiles(double dt);
    bool BeginSocialInteraction(int id, InteractionAction action);
    void ProcessDeaths();
    bool PerformInteraction(Character& character, double dt);
    void Gather(Character& character, double dt);
    void CollectDrops(double dt);
    void SpawnWave(double dt);
};
