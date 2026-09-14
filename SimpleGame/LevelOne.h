#pragma once
#include "Renderer.h"
#include "LevelBalance.h"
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
    struct Position
    {
        float x = 0;
        float y = 0;
    };

    enum class Material
    {
        Metal,
        Parts,
        Crystal,
        Fiber,
        Food,
        Oxygen,
        Medkit,
        Core,
        Count
    };

    enum class NodeKind
    {
        Ore,
        Salvage,
        Plant,
        Rock
    };

    struct Tile
    {
        bool blocked = false;
        unsigned variation = 0;
    };

    struct Node
    {
        Position position;
        NodeKind kind = NodeKind::Ore;
        int health = 3;
        float flash = 0;
    };

    struct Enemy
    {
        Position position;
        float health = 36;
        float maxHealth = 36;
        float attackTimer = 0;
        float flash = 0;
        bool boss = false;
    };

    struct Projectile
    {
        Position position;
        Position velocity;
        float remainingDistance = 0;
        float damage = 0;
        bool hostile = false;
    };

    struct Drop
    {
        Position position;
        Material material = Material::Metal;
        int count = 1;
    };

    struct Particle
    {
        Position position;
        Position velocity;
        float life = 0;
        Color color;
    };

    static constexpr int Size = LevelBalance::MapSize;
    std::array<Tile, Size * Size> tiles = {};
    std::array<int, Size * Size> navigation = {};
    std::array<bool, 256> keys = {};
    std::array<bool, 4> arrows = {};
    std::array<int, static_cast<int>(Material::Count)> inventory = {};
    std::vector<Node> nodes;
    std::vector<Enemy> enemies;
    std::vector<Projectile> projectiles;
    std::vector<Drop> drops;
    std::vector<Particle> particles;
    std::mt19937 random;
    unsigned seed = 0;
    Position player = {22, 34};
    Position camera = {22, 34};
    Position facing = {0, -1};
    const Position camp = {22, 34};
    const Position arena = {22, 8};
    Position bossAim;
    LevelBalance::StatModifiers modifiers;
    LevelBalance::Stats stats;
    int level = 1;
    int experience = 0;
    int skillPoints = 0;
    int kills = 0;
    int harvested = 0;
    int deaths = 0;
    unsigned memory = 0;
    unsigned backupMemory = 0;
    float health = 100;
    float oxygen = 100;
    float hunger = 100;
    float shotTimer = 0;
    float harvestTimer = 0;
    float invulnerability = 0;
    float navigationTimer = 0;
    float time = 0;
    float animation = 0;
    float messageTime = 0;
    float resetConfirm = 0;
    float bossWindup = 0;
    float survivalWarning = 0;
    int targetIndex = -1;
    int bossPattern = 0;
    bool initialized = false;
    bool autoFire = true;
    bool moving = false;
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
    void Move(Position& position, Position movement, float radius);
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
    void DrawGround(Renderer& renderer);
    void DrawActor(Renderer& renderer, Position position, int kind, float flash = 0);
    void DrawHud(Renderer& renderer);
    void DrawMap(Renderer& renderer);
};
