#include "stdafx.h"
#include "LevelOne.h"
#include "RenderProfiler.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <queue>
using namespace LevelVisuals;

float LevelOne::Distance(Position a, Position b)
{
    const float x = a.x - b.x;
    const float y = a.y - b.y;
    return std::sqrt(x * x + y * y);
}

LevelOne::Position LevelOne::Normalize(Position direction)
{
    const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);
    if (length < .0001f)
    {
        return {0, 0};
    }
    return {direction.x / length, direction.y / length};
}

float LevelOne::SegmentDistance(Position point, Position start, Position end)
{
    const float x = end.x - start.x;
    const float y = end.y - start.y;
    const float length = x * x + y * y;
    if (length < .00001f)
    {
        return Distance(point, start);
    }
    float t = ((point.x - start.x) * x + (point.y - start.y) * y) / length;
    t = (std::max)(0.f, (std::min)(1.f, t));
    return Distance(point, {start.x + t * x, start.y + t * y});
}

unsigned LevelOne::NewSeed() const
{
    return static_cast<unsigned>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count());
}

int LevelOne::Random(int minimum, int maximum)
{
    return std::uniform_int_distribution<int>(minimum, maximum)(random);
}

int LevelOne::Index(int x, int y) const
{
    return y * Size + x;
}

bool LevelOne::IsOpen(int x, int y) const
{
    return x >= 0 && x < Size && y >= 0 && y < Size && !tiles[Index(x, y)].blocked;
}

bool LevelOne::Protected(int x, int y) const
{
    return (x >= 20 && x <= 24) ||
           Distance({static_cast<float>(x), static_cast<float>(y)}, camp) < 4.5f ||
           (x >= 15 && x <= 29 && y >= 2 && y <= 14);
}

bool LevelOne::Connected() const
{
    std::array<bool, Size * Size> visited = {};
    std::queue<int> frontier;
    const int start = Index(static_cast<int>(camp.x), static_cast<int>(camp.y));
    frontier.push(start);
    visited[start] = true;
    int reached = 0;
    const int dx[] = {1, -1, 0, 0};
    const int dy[] = {0, 0, 1, -1};
    while (!frontier.empty())
    {
        const int current = frontier.front();
        frontier.pop();
        ++reached;
        for (int direction = 0; direction < 4; ++direction)
        {
            const int x = current % Size + dx[direction];
            const int y = current / Size + dy[direction];
            if (IsOpen(x, y) && !visited[Index(x, y)])
            {
                visited[Index(x, y)] = true;
                frontier.push(Index(x, y));
            }
        }
    }
    int open = 0;
    for (const Tile& tile : tiles)
    {
        if (!tile.blocked)
        {
            ++open;
        }
    }
    return reached == open;
}

void LevelOne::BuildScene()
{
    scene.Clear();
    Actor& root = scene.Root();
    terrainGroup = &scene.Spawn<Actor>(root, "Terrain");
    resourceGroup = &scene.Spawn<Actor>(root, "Resources");
    enemyGroup = &scene.Spawn<Actor>(root, "Enemies");
    projectileGroup = &scene.Spawn<Actor>(root, "Projectiles");
    dropGroup = &scene.Spawn<Actor>(root, "Drops");
    particleGroup = &scene.Spawn<Actor>(root, "Particles");
    Actor& campGroup = scene.Spawn<Actor>(root, "Camp", camp);
    scene.Spawn<SpriteActor>(
        campGroup, "RestorationRoom", Position{-1.5f, -1.5f}, LevelArt::Habitat, 3.8f);
    scene.Spawn<SpriteActor>(campGroup, "Beacon", Position{2, 0}, LevelArt::Beacon);
    scene.Spawn<SpriteActor>(campGroup, "Beacon", Position{0, 2}, LevelArt::Beacon);
    playerActor = &scene.Spawn<PlayerActor>(root, camp);
    scene.Spawn<WeaponActor>(*playerActor);
    scene.Spawn<PresentationActor>(root,
                                   "Stars",
                                   ActorLayer::Background,
                                   [this](ActorRenderContext& context)
                                   {
                                       DrawBackground(context.renderer);
                                   });
    scene.Spawn<PresentationActor>(root,
                                   "GroundMarks",
                                   ActorLayer::GroundMarks,
                                   [this](ActorRenderContext& context)
                                   {
                                       DrawGroundMarks(context.renderer);
                                   });
    scene.Spawn<PresentationActor>(root,
                                   "Target",
                                   ActorLayer::WorldOverlay,
                                   [this](ActorRenderContext& context)
                                   {
                                       DrawTarget(context.renderer);
                                   });
    Actor& ui = scene.Spawn<Actor>(root, "UI");
    scene.Spawn<PresentationActor>(ui,
                                   "InteractionHints",
                                   ActorLayer::Overlay,
                                   [this](ActorRenderContext& context)
                                   {
                                       DrawInteractionHints(context.renderer);
                                   });
    scene.Spawn<PresentationActor>(ui,
                                   "HUD",
                                   ActorLayer::Overlay,
                                   [this](ActorRenderContext& context)
                                   {
                                       DrawHud(context.renderer);
                                   });
    targetId = InvalidActorId;
    bossId = InvalidActorId;
}

void LevelOne::CreateTerrain()
{
    for (int y = 0; y < Size; ++y)
    {
        for (int x = 0; x < Size; ++x)
        {
            const Position position{static_cast<float>(x), static_cast<float>(y)};
            const bool border = x == 0 || y == 0 || x == Size - 1 || y == Size - 1;
            const bool road = x >= 21 && x <= 23 && y >= 14 && y <= 33;
            Actor& tile = scene.Spawn<TileActor>(
                *terrainGroup, position, tiles[Index(x, y)].variation, border, road);
            if (border)
            {
                scene.Spawn<SpriteActor>(tile, "BoundaryRock", Position{}, LevelArt::Rock, 3.f);
            }
        }
    }
}

void LevelOne::Generate(unsigned worldSeed)
{
    seed = worldSeed;
    RenderProfiler::Event("level_seed", std::to_string(seed));
    random.seed(seed);
    BuildScene();
    inventory.fill(0);
    inventory[static_cast<int>(Material::Food)] = 2;
    inventory[static_cast<int>(Material::Oxygen)] = 2;
    inventory[static_cast<int>(Material::Medkit)] = 1;
    playerActor->SetWorldPosition(camp);
    camera = camp;
    level = 1;
    experience = 0;
    skillPoints = 0;
    kills = 0;
    harvested = 0;
    deaths = 0;
    memory = 0;
    backupMemory = 0;
    modifiers = {};
    playerActor->stats = LevelBalance::Calculate(level, modifiers);
    playerActor->health = playerActor->stats.maxHealth;
    playerActor->oxygen = 100;
    playerActor->hunger = 100;
    dead = false;
    bossAwake = false;
    bossDefeated = false;
    complete = false;
    showInventory = false;
    showHelp = false;
    autoFire = true;
    bossWindup = 0;
    bossPattern = 0;
    playerActor->shotTimer = 0;
    harvestTimer = 0;
    playerActor->invulnerability = 0;
    targetId = InvalidActorId;
    resetConfirm = 0;
    navigationTimer = 0;
    ResetInput();
    for (int y = 0; y < Size; ++y)
    {
        for (int x = 0; x < Size; ++x)
        {
            tiles[Index(x, y)] = {x == 0 || y == 0 || x == Size - 1 || y == Size - 1, random()};
        }
    }
    // Each accepted obstacle preserves connectivity of every remaining floor cell.
    // The five-cell spine, spawn area and boss arena remain obstacle-free.
    for (int attempt = 0; attempt < 1600 && scene.Query<Node>(*resourceGroup).size() < 170;
         ++attempt)
    {
        const int x = Random(2, Size - 3);
        const int y = Random(2, Size - 3);
        if (!IsOpen(x, y) || Protected(x, y))
        {
            continue;
        }
        tiles[Index(x, y)].blocked = true;
        if (!Connected())
        {
            tiles[Index(x, y)].blocked = false;
            continue;
        }
        const auto kind = static_cast<NodeKind>(scene.Query<Node>(*resourceGroup).size() % 4);
        scene.Spawn<Node>(*resourceGroup,
                          Position{static_cast<float>(x), static_cast<float>(y)},
                          kind,
                          kind == NodeKind::Rock    ? 4
                          : kind == NodeKind::Plant ? 2
                                                    : 3,
                          0);
    }
    // Guarantee accessible starter resources outside the camp, independent of the random seed.
    const Position starter[] = {{18, 33}, {26, 33}, {18, 36}};
    for (int i = 0; i < 3; ++i)
    {
        for (Node& node : scene.Query<Node>(*resourceGroup))
        {
            if (Distance(node.WorldPosition(), starter[i]) < .5f)
            {
                node.health = 0;
                node.Destroy();
            }
        }
        tiles[Index(static_cast<int>(starter[i].x), static_cast<int>(starter[i].y))].blocked =
            false;
        scene.Spawn<Node>(*resourceGroup, starter[i], static_cast<NodeKind>(i), i == 2 ? 2 : 3, 0);
        // Starter nodes are decorative collision-free resources, so they cannot cut a path.
    }
    for (int attempt = 0; attempt < 2000 && scene.Query<Enemy>(*enemyGroup).size() < 28; ++attempt)
    {
        const Position spawn = {static_cast<float>(Random(3, Size - 4)),
                                static_cast<float>(Random(15, Size - 4))};
        if (!CanStand(spawn, .3f) || Distance(spawn, camp) < 9)
        {
            continue;
        }
        bool occupied = false;
        for (const Enemy& enemy : scene.Query<Enemy>(*enemyGroup))
        {
            if (Distance(enemy.WorldPosition(), spawn) < 2)
            {
                occupied = true;
            }
        }
        if (!occupied)
        {
            SpawnEnemy(spawn, 36, 36, .5f, 0, false);
        }
    }
    SpawnEnemy(arena, LevelBalance::BossHealth, LevelBalance::BossHealth, 2.f, 0, true);
    CreateTerrain();
    RebuildNavigation();
    initialized = true;
    Notify(L"제01 구역 / 고요한 채굴장\nQ로 채집하고 E로 줍기. 성장한 뒤 북쪽 수호기의 코어를 "
           L"회수하세요.");
}

bool LevelOne::CanStand(Position position, float radius) const
{
    const int minX = static_cast<int>(std::floor(position.x - radius + .5f));
    const int maxX = static_cast<int>(std::floor(position.x + radius + .5f));
    const int minY = static_cast<int>(std::floor(position.y - radius + .5f));
    const int maxY = static_cast<int>(std::floor(position.y + radius + .5f));
    for (int y = minY; y <= maxY; ++y)
    {
        for (int x = minX; x <= maxX; ++x)
        {
            if (!IsOpen(x, y))
            {
                return false;
            }
        }
    }
    return true;
}

void LevelOne::Move(Actor& actor, Position movement, float radius)
{
    Position position = actor.WorldPosition();
    Position next = {position.x + movement.x, position.y};
    if (CanStand(next, radius))
    {
        position = next;
    }
    next = {position.x, position.y + movement.y};
    if (CanStand(next, radius))
    {
        position = next;
    }
    actor.SetWorldPosition(position);
}

bool LevelOne::ClearShot(Position start, Position end) const
{
    return ClearPath(start, end, .025f);
}

bool LevelOne::ClearPath(Position start, Position end, float radius) const
{
    const int steps = (std::max)(1, static_cast<int>(std::ceil(Distance(start, end) / .1f)));
    for (int i = 1; i <= steps; ++i)
    {
        const float t = static_cast<float>(i) / steps;
        const Position point = {start.x + (end.x - start.x) * t, start.y + (end.y - start.y) * t};
        if (!CanStand(point, radius))
        {
            return false;
        }
    }
    return true;
}

void LevelOne::RebuildNavigation()
{
    navigation.fill(-1);
    const int x = static_cast<int>(std::floor(playerActor->WorldPosition().x + .5f));
    const int y = static_cast<int>(std::floor(playerActor->WorldPosition().y + .5f));
    if (!IsOpen(x, y))
    {
        return;
    }
    std::queue<int> frontier;
    frontier.push(Index(x, y));
    navigation[Index(x, y)] = 0;
    const int dx[] = {1, -1, 0, 0};
    const int dy[] = {0, 0, 1, -1};
    while (!frontier.empty())
    {
        const int current = frontier.front();
        frontier.pop();
        for (int i = 0; i < 4; ++i)
        {
            const int nx = current % Size + dx[i];
            const int ny = current / Size + dy[i];
            if (IsOpen(nx, ny) && navigation[Index(nx, ny)] < 0)
            {
                navigation[Index(nx, ny)] = navigation[current] + 1;
                frontier.push(Index(nx, ny));
            }
        }
    }
}

LevelOne::Enemy& LevelOne::SpawnEnemy(
    Position position, float health, float maximum, float cooldown, float flash, bool boss)
{
    Enemy& enemy =
        scene.Spawn<Enemy>(*enemyGroup, position, health, maximum, cooldown, flash, boss);
    scene.Spawn<HealthBarActor>(enemy);
    if (boss)
    {
        bossId = enemy.Id();
    }
    return enemy;
}
