#pragma once
#include "Renderer.h"
#include "LevelBalance.h"
#include "LevelActors.h"
#include "SceneGraph.h"
#include <array>
#include <random>
#include <string>
#include <vector>

class LevelOne
{
public:
    void Update(double deltaTime);
    void Render(Renderer& renderer);
    void Key(unsigned char key, bool down);
    void Arrow(int key, bool down);
    void ResetInput();

private:
    using Position = ActorPosition;
    using Node = ResourceActor;
    using Enemy = EnemyActor;
    using Projectile = ProjectileActor;
    using Drop = DropActor;
    using Particle = ParticleActor;

    struct Tile
    {
        bool blocked = false;
        unsigned variation = 0;
    };

    static constexpr int Size = LevelBalance::MapSize;
    std::array<Tile, Size * Size> tiles = {};
    std::array<int, Size * Size> navigation = {};
    std::array<bool, 256> keys = {};
    std::array<bool, 4> arrows = {};
    std::array<int, static_cast<int>(Material::Count)> inventory = {};
    SceneGraph scene;
    Actor* terrainGroup = nullptr;
    Actor* resourceGroup = nullptr;
    Actor* enemyGroup = nullptr;
    Actor* projectileGroup = nullptr;
    Actor* dropGroup = nullptr;
    Actor* particleGroup = nullptr;
    PlayerActor* playerActor = nullptr;
    ActorId targetId = InvalidActorId;
    ActorId bossId = InvalidActorId;
    std::mt19937 random;
    unsigned seed = 0;
    Position camera = {22, 34};
    const Position camp = {22, 34};
    const Position arena = {22, 8};
    Position bossAim;
    LevelBalance::StatModifiers modifiers;
    int level = 1;
    int experience = 0;
    int skillPoints = 0;
    int kills = 0;
    int harvested = 0;
    int deaths = 0;
    unsigned memory = 0;
    unsigned backupMemory = 0;
    float harvestTimer = 0;
    float navigationTimer = 0;
    float time = 0;
    float messageTime = 0;
    float resetConfirm = 0;
    float bossWindup = 0;
    float survivalWarning = 0;
    int bossPattern = 0;
    bool initialized = false;
    bool autoFire = true;
    bool dead = false;
    bool bossAwake = false;
    bool bossDefeated = false;
    bool complete = false;
    bool showHelp = false;
    bool showInventory = false;
    bool showHud = true;
    std::wstring message;

    static float Distance(Position a, Position b);
    static Position Normalize(Position direction);
    static float SegmentDistance(Position point, Position start, Position end);
    static const wchar_t* MaterialName(Material material);
    unsigned NewSeed() const;
    int Random(int minimum, int maximum);
    void Generate(unsigned worldSeed);
    bool Protected(int x, int y) const;
    int Index(int x, int y) const;
    bool IsOpen(int x, int y) const;
    bool Connected() const;
    bool CanStand(Position position, float radius) const;
    void Move(Actor& actor, Position movement, float radius);
    bool ClearShot(Position start, Position end) const;
    bool ClearPath(Position start, Position end, float radius) const;
    void RebuildNavigation();
    void UpdateEnemies(float dt);
    void UpdateProjectiles(float dt);
    void UpdateBoss(Enemy& boss, float dt);
    void UpdateSurvival(float dt);
    void Fire();
    void Harvest();
    void Interact();
    void Consume(Material material);
    void GrantExperience(int amount);
    void SpawnDrop(Position position, Material material, int count);
    void Defeat(Enemy& enemy);
    void Hurt(float damage);
    void Restore();
    void Burst(Position position, Color color);
    void Notify(const std::wstring& text);
    Point Project(Position position, float height = 0) const;
    void BuildScene();
    void CreateTerrain();
    Enemy& SpawnEnemy(
        Position position, float health, float maximum, float cooldown, float flash, bool boss);
    void DrawBackground(Renderer& renderer);
    void DrawGroundMarks(Renderer& renderer);
    void DrawInteractionHints(Renderer& renderer);
    void DrawTarget(Renderer& renderer);
    void DrawHud(Renderer& renderer);
    void DrawMap(Renderer& renderer);
};
