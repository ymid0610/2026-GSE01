#include "stdafx.h"
#include "LevelOne.h"
#include "LevelArt.h"
#include "Dependencies/freeglut.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <queue>

namespace
{
    const Color Teal(.48f, .85f, .79f);
    const Color Cream(.89f, .85f, .72f);
    const Color Gold(.94f, .64f, .29f);
    const Color Red(.94f, .34f, .27f);
    const Color Muted(.48f, .56f, .58f);
    constexpr float Pi = 3.14159265359f;

    Color Glow(Color color, float emission)
    {
        color.emission = emission;
        return color;
    }
}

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

const wchar_t* LevelOne::MaterialName(Material material)
{
    static const wchar_t* names[] = {L"금속 잔해",
                                     L"기계 부품",
                                     L"월석 결정",
                                     L"섬유",
                                     L"배양 식량",
                                     L"예비 산소",
                                     L"의료 팩",
                                     L"수호기 코어"};
    return names[static_cast<int>(material)];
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

void LevelOne::Generate(unsigned worldSeed)
{
    seed = worldSeed;
    random.seed(seed);
    nodes.clear();
    enemies.clear();
    projectiles.clear();
    drops.clear();
    particles.clear();
    inventory.fill(0);
    inventory[static_cast<int>(Material::Food)] = 2;
    inventory[static_cast<int>(Material::Oxygen)] = 2;
    inventory[static_cast<int>(Material::Medkit)] = 1;
    player = camp;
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
    stats = LevelBalance::Calculate(level, modifiers);
    health = stats.maxHealth;
    oxygen = 100;
    hunger = 100;
    dead = false;
    bossAwake = false;
    bossDefeated = false;
    complete = false;
    showInventory = false;
    showHelp = false;
    autoFire = true;
    bossWindup = 0;
    bossPattern = 0;
    shotTimer = 0;
    harvestTimer = 0;
    invulnerability = 0;
    targetIndex = -1;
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
    for (int attempt = 0; attempt < 1600 && nodes.size() < 170; ++attempt)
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
        const auto kind = static_cast<NodeKind>(nodes.size() % 4);
        nodes.push_back({{static_cast<float>(x), static_cast<float>(y)},
                         kind,
                         kind == NodeKind::Rock    ? 4
                         : kind == NodeKind::Plant ? 2
                                                   : 3,
                         0});
    }
    // Guarantee accessible starter resources outside the camp, independent of the random seed.
    const Position starter[] = {{18, 33}, {26, 33}, {18, 36}};
    for (int i = 0; i < 3; ++i)
    {
        for (Node& node : nodes)
        {
            if (Distance(node.position, starter[i]) < .5f)
            {
                node.health = 0;
            }
        }
        tiles[Index(static_cast<int>(starter[i].x), static_cast<int>(starter[i].y))].blocked =
            false;
        nodes.push_back({starter[i], static_cast<NodeKind>(i), i == 2 ? 2 : 3, 0});
        // Starter nodes are decorative collision-free resources, so they cannot cut a path.
    }
    for (int attempt = 0; attempt < 2000 && enemies.size() < 28; ++attempt)
    {
        const Position spawn = {static_cast<float>(Random(3, Size - 4)),
                                static_cast<float>(Random(15, Size - 4))};
        if (!CanStand(spawn, .3f) || Distance(spawn, camp) < 9)
        {
            continue;
        }
        bool occupied = false;
        for (const Enemy& enemy : enemies)
        {
            if (Distance(enemy.position, spawn) < 2)
            {
                occupied = true;
            }
        }
        if (!occupied)
        {
            enemies.push_back({spawn, 36, 36, .5f, 0, false});
        }
    }
    enemies.push_back({arena, LevelBalance::BossHealth, LevelBalance::BossHealth, 2.f, 0, true});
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

void LevelOne::Move(Position& position, Position movement, float radius)
{
    Position next = {position.x + movement.x, position.y};
    if (CanStand(next, radius))
    {
        position.x = next.x;
    }
    next = {position.x, position.y + movement.y};
    if (CanStand(next, radius))
    {
        position.y = next.y;
    }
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
    const int x = static_cast<int>(std::floor(player.x + .5f));
    const int y = static_cast<int>(std::floor(player.y + .5f));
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

void LevelOne::Notify(const std::wstring& text)
{
    message = text;
    messageTime = 5.f;
}

void LevelOne::Burst(Position position, Color color)
{
    for (int i = 0; i < 8; ++i)
    {
        const float angle = Random(0, 628) * .01f;
        particles.push_back(
            {position, {std::cos(angle) * 1.8f, std::sin(angle) * 1.8f}, .4f, color});
    }
}

void LevelOne::SpawnDrop(Position position, Material material, int count)
{
    for (Drop& drop : drops)
    {
        if (drop.material == material && Distance(drop.position, position) < .6f)
        {
            drop.count += count;
            return;
        }
    }
    drops.push_back({position, material, count});
}

void LevelOne::GrantExperience(int amount)
{
    experience += amount;
    ++memory;
    while (experience >= LevelBalance::RequiredExperience(level))
    {
        experience -= LevelBalance::RequiredExperience(level);
        ++level;
        ++skillPoints;
        stats = LevelBalance::Calculate(level, modifiers);
        health = (std::min)(stats.maxHealth, health + 25.f);
        Burst(player, Teal);
        Notify(L"생존 등급 " + std::to_wstring(level) +
               L" / 공격력 · 발사 속도 · 최대 체력 증가\n스킬 포인트를 보관했습니다. 스킬 트리는 "
               L"추후 개방됩니다.");
    }
}

void LevelOne::Harvest()
{
    if (harvestTimer > 0)
    {
        return;
    }
    Node* nearest = nullptr;
    float range = LevelBalance::HarvestRange;
    for (Node& node : nodes)
    {
        const float distance = Distance(player, node.position);
        // Resources occupy a blocked cell: check the approach, not the cell center.
        const Position direction =
            Normalize({node.position.x - player.x, node.position.y - player.y});
        const Position approach = {node.position.x - direction.x * .8f,
                                   node.position.y - direction.y * .8f};
        if (node.health > 0 && distance < range && (distance < .8f || ClearShot(player, approach)))
        {
            nearest = &node;
            range = distance;
        }
    }
    if (!nearest)
    {
        return;
    }
    harvestTimer = LevelBalance::HarvestCooldown;
    --nearest->health;
    nearest->flash = .12f;
    facing = Normalize({nearest->position.x - player.x, nearest->position.y - player.y});
    Burst(nearest->position, Cream);
    if (nearest->health > 0)
    {
        return;
    }
    ++harvested;
    const Position position = nearest->position;
    tiles[Index(static_cast<int>(position.x), static_cast<int>(position.y))].blocked = false;
    navigationTimer = 0;
    switch (nearest->kind)
    {
        case NodeKind::Ore:
            SpawnDrop(position, Material::Metal, 2);
            SpawnDrop(position, Material::Crystal, 1);
            break;
        case NodeKind::Salvage:
            SpawnDrop(position, Material::Parts, 2);
            SpawnDrop(position, Material::Metal, 1);
            if (Random(0, 3) == 0)
            {
                SpawnDrop(position, Material::Oxygen, 1);
            }
            break;
        case NodeKind::Plant:
            SpawnDrop(position, Material::Fiber, 2);
            SpawnDrop(position, Material::Food, 1);
            break;
        case NodeKind::Rock:
            SpawnDrop(position, Material::Metal, 2);
            break;
    }
    GrantExperience(6);
}

void LevelOne::Interact()
{
    int collected = 0;
    for (Drop& drop : drops)
    {
        if (drop.count > 0 && Distance(player, drop.position) <= LevelBalance::PickupRange &&
            ClearShot(player, drop.position))
        {
            inventory[static_cast<int>(drop.material)] += drop.count;
            collected += drop.count;
            if (drop.material == Material::Core)
            {
                complete = true;
            }
            drop.count = 0;
        }
    }
    drops.erase(std::remove_if(drops.begin(),
                               drops.end(),
                               [](const Drop& drop)
                               {
                                   return drop.count == 0;
                               }),
                drops.end());
    if (collected > 0)
    {
        Notify(complete ? L"제01 구역 완료 / 수호기 코어 회수\n남은 자원을 탐사할 수 있습니다. N "
                          L"두 번: 새로운 구역으로 재시작"
                        : L"물자 " + std::to_wstring(collected) + L"개 회수 / I: 가방");
    }
    else if (Distance(player, camp) < 2.5f)
    {
        backupMemory = memory;
        Notify(L"기억 칩 백업 완료 / 기록 " + std::to_wstring(backupMemory) +
               L"\n복원실 주변에서 체력과 산소가 회복됩니다.");
    }
    else
    {
        Notify(L"가까운 드랍 물자에 접근한 뒤 E로 회수하세요.");
    }
}

void LevelOne::Consume(Material material)
{
    int& count = inventory[static_cast<int>(material)];
    float& meter = material == Material::Medkit ? health
                   : material == Material::Food ? hunger
                                                : oxygen;
    const float maximum = material == Material::Medkit ? stats.maxHealth : 100.f;
    if (count <= 0 || meter >= maximum)
    {
        Notify(count <= 0 ? L"해당 소모품이 없습니다." : L"이미 충분합니다.");
        return;
    }
    --count;
    meter = (std::min)(maximum, meter + 45.f);
    Notify(std::wstring(MaterialName(material)) + L" 사용");
}

void LevelOne::Fire()
{
    targetIndex = -1;
    float nearest = stats.range;
    for (size_t i = 0; i < enemies.size(); ++i)
    {
        const Enemy& enemy = enemies[i];
        const float distance = Distance(player, enemy.position);
        if (enemy.health > 0 && (!enemy.boss || bossAwake) && distance <= nearest &&
            ClearShot(player, enemy.position))
        {
            nearest = distance;
            targetIndex = static_cast<int>(i);
        }
    }
    if (!autoFire || targetIndex < 0 || shotTimer > 0)
    {
        return;
    }
    const Enemy& target = enemies[targetIndex];
    facing = Normalize({target.position.x - player.x, target.position.y - player.y});
    projectiles.push_back(
        {player,
         {facing.x * LevelBalance::ProjectileSpeed, facing.y * LevelBalance::ProjectileSpeed},
         stats.range,
         stats.damage,
         false});
    shotTimer = stats.shotInterval;
}

void LevelOne::Defeat(Enemy& enemy)
{
    Burst(enemy.position, enemy.boss ? Gold : Teal);
    ++kills;
    GrantExperience(enemy.boss ? 150 : 12);
    SpawnDrop(enemy.position, Material::Metal, enemy.boss ? 8 : 1);
    SpawnDrop(enemy.position, Material::Parts, enemy.boss ? 8 : 1);
    if (enemy.boss)
    {
        bossDefeated = true;
        bossAwake = false;
        bossWindup = 0;
        SpawnDrop(enemy.position, Material::Core, 1);
        SpawnDrop(enemy.position, Material::Crystal, 5);
        SpawnDrop(enemy.position, Material::Medkit, 1);
        Notify(L"수호기 정지 / 코어를 E로 회수하세요.");
    }
    else if (Random(0, 4) == 0)
    {
        SpawnDrop(enemy.position, Random(0, 1) ? Material::Oxygen : Material::Medkit, 1);
    }
}

void LevelOne::Hurt(float damage)
{
    if (dead || (damage > 0 && invulnerability > 0))
    {
        return;
    }
    health -= damage;
    if (damage > 0)
    {
        invulnerability = .65f;
        Burst(player, Red);
    }
    if (health > 0)
    {
        return;
    }
    health = 0;
    dead = true;
    ++deaths;
    for (int i = 0; i <= static_cast<int>(Material::Fiber); ++i)
    {
        if (inventory[i] > 0)
        {
            SpawnDrop(player, static_cast<Material>(i), inventory[i]);
            inventory[i] = 0;
        }
    }
    memory = backupMemory;
    ResetInput();
}

void LevelOne::Restore()
{
    player = camp;
    camera = camp;
    health = stats.maxHealth;
    oxygen = 75;
    hunger = 75;
    dead = false;
    invulnerability = 3;
    bossAwake = false;
    bossWindup = 0;
    targetIndex = -1;
    projectiles.clear();
    for (Enemy& enemy : enemies)
    {
        if (enemy.boss && enemy.health > 0)
        {
            enemy.position = arena;
            enemy.health = enemy.maxHealth;
            enemy.attackTimer = 2;
        }
    }
    navigationTimer = 0;
    Notify(L"복원 완료 / 마지막 백업 이후의 기억을 잃었습니다.\n등급은 유지됩니다. 사망 지점의 "
           L"재료는 다시 회수할 수 있습니다.");
    ResetInput();
}

void LevelOne::UpdateSurvival(float dt)
{
    hunger = (std::max)(0.f, hunger - .05f * dt);
    oxygen = (std::max)(0.f, oxygen - (keys['r'] && moving ? .22f : .09f) * dt);
    if (Distance(player, camp) < 3.f)
    {
        oxygen = (std::min)(100.f, oxygen + 20.f * dt);
        health = (std::min)(stats.maxHealth, health + 4.f * dt);
    }
    health -= ((hunger <= 0 ? 2.f : 0.f) + (oxygen <= 0 ? 5.f : 0.f)) * dt;
    if (health <= 0)
    {
        Hurt(0);
    }
    if ((hunger < 20 || oxygen < 20) && survivalWarning <= 0)
    {
        Notify(L"생존 수치 경고 / 2: 식량, 3: 산소. 복원실에서 산소를 보충하세요.");
        survivalWarning = 20;
    }
}

void LevelOne::UpdateBoss(Enemy& boss, float dt)
{
    if (!bossAwake)
    {
        if (Distance(player, arena) < 8)
        {
            bossAwake = true;
            boss.attackTimer = 1.8f;
            Notify(L"채굴장 수호기 / 접근자 식별 실패\n붉은 예고선을 피하세요. 체력 50% 이하에서는 "
                   L"공격이 빨라집니다.");
        }
        return;
    }
    if (Distance(player, arena) > 14)
    {
        bossAwake = false;
        bossWindup = 0;
        boss.health = boss.maxHealth;
        boss.position = arena;
        projectiles.erase(std::remove_if(projectiles.begin(),
                                         projectiles.end(),
                                         [](const Projectile& p)
                                         {
                                             return p.hostile;
                                         }),
                          projectiles.end());
        Notify(L"수호기가 채굴장으로 복귀해 장갑을 복구했습니다.");
        return;
    }
    const bool enraged = boss.health < boss.maxHealth * .5f;
    if (bossWindup > 0)
    {
        bossWindup -= dt;
        if (bossWindup <= 0)
        {
            if (bossPattern % 2 == 0)
            {
                const Position direction =
                    Normalize({bossAim.x - boss.position.x, bossAim.y - boss.position.y});
                const float angle = std::atan2(direction.y, direction.x);
                for (int i = -1; i <= 1; ++i)
                {
                    const float heading = angle + i * .2f;
                    projectiles.push_back({boss.position,
                                           {std::cos(heading) * 5.f, std::sin(heading) * 5.f},
                                           12,
                                           16,
                                           true});
                }
            }
            else
            {
                Burst(bossAim, Red);
                if (Distance(player, bossAim) < 2.f)
                {
                    Hurt(22);
                }
            }
            ++bossPattern;
            boss.attackTimer = enraged ? 1.25f : 2.f;
        }
        return;
    }
    boss.attackTimer -= dt;
    if (boss.attackTimer <= 0)
    {
        bossAim = player;
        bossWindup = enraged ? .65f : 1.f;
        return;
    }
    if (Distance(boss.position, player) > 3.8f)
    {
        const Position direction =
            Normalize({player.x - boss.position.x, player.y - boss.position.y});
        const Position next = {boss.position.x + direction.x * dt,
                               boss.position.y + direction.y * dt};
        if (Distance(next, arena) < 5)
        {
            Move(boss.position, {direction.x * dt, direction.y * dt}, .6f);
        }
    }
    if (Distance(player, boss.position) < 1)
    {
        Hurt(12);
    }
}

void LevelOne::UpdateEnemies(float dt)
{
    for (Enemy& enemy : enemies)
    {
        enemy.flash = (std::max)(0.f, enemy.flash - dt);
        if (enemy.health <= 0)
        {
            continue;
        }
        if (enemy.boss)
        {
            UpdateBoss(enemy, dt);
            continue;
        }
        enemy.attackTimer -= dt;
        const float distance = Distance(player, enemy.position);
        if (distance > 10 || Distance(player, camp) < 3)
        {
            continue;
        }
        Position target = player;
        if (!ClearPath(enemy.position, player, .26f))
        {
            const int x = static_cast<int>(std::floor(enemy.position.x + .5f));
            const int y = static_cast<int>(std::floor(enemy.position.y + .5f));
            int best = navigation[Index(x, y)];
            target = {static_cast<float>(x), static_cast<float>(y)};
            const int dx[] = {1, -1, 0, 0};
            const int dy[] = {0, 0, 1, -1};
            for (int i = 0; i < 4; ++i)
            {
                const int nx = x + dx[i];
                const int ny = y + dy[i];
                if (IsOpen(nx, ny) && navigation[Index(nx, ny)] >= 0 &&
                    (best < 0 || navigation[Index(nx, ny)] < best))
                {
                    best = navigation[Index(nx, ny)];
                    target = {static_cast<float>(nx), static_cast<float>(ny)};
                }
            }
        }
        if (!ClearPath(enemy.position, target, .26f))
        {
            // Align to the current cell before turning around a blocked corner.
            target = {std::floor(enemy.position.x + .5f), std::floor(enemy.position.y + .5f)};
        }
        const Position direction =
            Normalize({target.x - enemy.position.x, target.y - enemy.position.y});
        if (distance > .55f)
        {
            Move(enemy.position, {direction.x * 1.5f * dt, direction.y * 1.5f * dt}, .25f);
        }
        if (distance < .8f && enemy.attackTimer <= 0)
        {
            Hurt(8);
            enemy.attackTimer = 1.f;
        }
    }
}

void LevelOne::UpdateProjectiles(float dt)
{
    for (Projectile& projectile : projectiles)
    {
        if (projectile.hostile && bossDefeated)
        {
            projectile.remainingDistance = 0;
            continue;
        }
        const Position start = projectile.position;
        const float speed = Distance({0, 0}, projectile.velocity);
        const float travel = (std::min)(projectile.remainingDistance, speed * dt);
        const Position direction = Normalize(projectile.velocity);
        Position end = {start.x + direction.x * travel, start.y + direction.y * travel};
        bool wall = false;
        // Trace the traveled segment, retaining the last open point before a wall.
        const int steps = (std::max)(1, static_cast<int>(std::ceil(travel / .05f)));
        Position open = start;
        for (int i = 1; i <= steps; ++i)
        {
            const Position sample = {start.x + (end.x - start.x) * i / steps,
                                     start.y + (end.y - start.y) * i / steps};
            if (!CanStand(sample, .025f))
            {
                wall = true;
                break;
            }
            open = sample;
        }
        end = open;
        projectile.remainingDistance -= travel;
        if (projectile.hostile)
        {
            if (SegmentDistance(player, start, end) < .34f)
            {
                Hurt(projectile.damage);
                projectile.remainingDistance = 0;
            }
        }
        else
        {
            Enemy* hit = nullptr;
            float closest = 1000;
            for (Enemy& enemy : enemies)
            {
                if (enemy.health <= 0 || (enemy.boss && !bossAwake))
                {
                    continue;
                }
                const float along = Distance(enemy.position, start);
                if (SegmentDistance(enemy.position, start, end) < (enemy.boss ? .75f : .38f) &&
                    along < closest)
                {
                    closest = along;
                    hit = &enemy;
                }
            }
            if (hit)
            {
                hit->health -= projectile.damage;
                hit->flash = .12f;
                projectile.remainingDistance = 0;
                if (hit->health <= 0)
                {
                    Defeat(*hit);
                }
            }
        }
        projectile.position = end;
        if (wall)
        {
            projectile.remainingDistance = 0;
        }
    }
    projectiles.erase(std::remove_if(projectiles.begin(),
                                     projectiles.end(),
                                     [](const Projectile& p)
                                     {
                                         return p.remainingDistance <= 0;
                                     }),
                      projectiles.end());
}

void LevelOne::ResetInput()
{
    keys.fill(false);
    arrows.fill(false);
}

void LevelOne::Key(unsigned char key, bool down)
{
    if (key >= 'A' && key <= 'Z')
    {
        key = static_cast<unsigned char>(key - 'A' + 'a');
    }
    const bool pressed = down && !keys[key];
    keys[key] = down;
    if (!pressed || !initialized)
    {
        return;
    }
    if (key == 'n')
    {
        if (resetConfirm > 0)
        {
            Generate(NewSeed());
        }
        else
        {
            resetConfirm = 4;
            Notify(L"현재 진행을 버리고 다시 시작하려면 4초 안에 N을 한 번 더 누르세요.");
        }
        return;
    }
    if (dead)
    {
        if (key == 13)
        {
            Restore();
        }
        return;
    }
    if (key == 'i')
    {
        showInventory = !showInventory;
        showHelp = false;
        ResetInput();
        return;
    }
    if (key == '\t')
    {
        showHud = !showHud;
    }
    if (showInventory || showHelp)
    {
        return;
    }
    switch (key)
    {
        case ' ':
            autoFire = !autoFire;
            break;
        case 'e':
            Interact();
            break;
        case '1':
            Consume(Material::Medkit);
            break;
        case '2':
            Consume(Material::Food);
            break;
        case '3':
            Consume(Material::Oxygen);
            break;
    }
}

void LevelOne::Arrow(int key, bool down)
{
    if (key == GLUT_KEY_F1 && down)
    {
        showHelp = !showHelp;
        showInventory = false;
        ResetInput();
    }
    if (key >= GLUT_KEY_LEFT && key <= GLUT_KEY_DOWN)
    {
        arrows[key - GLUT_KEY_LEFT] = down;
    }
}

void LevelOne::Update(double deltaTime)
{
    if (!initialized)
    {
        Generate(NewSeed());
    }
    const float dt = (std::min)(.1f, static_cast<float>(deltaTime));
    resetConfirm = (std::max)(0.f, resetConfirm - dt);
    messageTime = (std::max)(0.f, messageTime - dt);
    if (dead || showInventory || showHelp)
    {
        return;
    }
    time += dt;
    shotTimer -= dt;
    harvestTimer -= dt;
    invulnerability -= dt;
    survivalWarning -= dt;
    navigationTimer -= dt;
    const float horizontal =
        static_cast<float>(keys['d'] || arrows[2]) - static_cast<float>(keys['a'] || arrows[0]);
    const float vertical =
        static_cast<float>(keys['s'] || arrows[3]) - static_cast<float>(keys['w'] || arrows[1]);
    const Position direction = Normalize({horizontal + vertical, vertical - horizontal});
    moving = horizontal != 0 || vertical != 0;
    if (moving)
    {
        const float speed =
            keys['r'] && oxygen > 5 ? LevelBalance::SprintSpeed : LevelBalance::MoveSpeed;
        Move(player,
             {direction.x * speed * dt, direction.y * speed * dt},
             LevelBalance::PlayerRadius);
        facing = direction;
        animation += dt * 12;
    }
    camera.x += (player.x - camera.x) * (std::min)(1.f, dt * 7.f);
    camera.y += (player.y - camera.y) * (std::min)(1.f, dt * 7.f);
    if (navigationTimer <= 0)
    {
        RebuildNavigation();
        navigationTimer = .25f;
    }
    if (keys['q'])
    {
        Harvest();
    }
    for (Node& node : nodes)
    {
        node.flash = (std::max)(0.f, node.flash - dt);
    }
    UpdateEnemies(dt);
    if (dead)
    {
        return;
    }
    Fire();
    UpdateProjectiles(dt);
    if (dead)
    {
        return;
    }
    UpdateSurvival(dt);
    for (Particle& particle : particles)
    {
        particle.life -= dt;
        particle.position.x += particle.velocity.x * dt;
        particle.position.y += particle.velocity.y * dt;
    }
    particles.erase(std::remove_if(particles.begin(),
                                   particles.end(),
                                   [](const Particle& p)
                                   {
                                       return p.life <= 0;
                                   }),
                    particles.end());
}

Point LevelOne::Project(Position position, float height) const
{
    const float x = position.x - camera.x;
    const float y = position.y - camera.y;
    return {640.f + (x - y) * 36.f, 420.f + (x + y) * 18.f - height};
}

void LevelOne::DrawGround(Renderer& renderer)
{
    // Small cold stars remain visible beyond the edges of this first landing sector.
    for (unsigned i = 0; i < 110; ++i)
    {
        const unsigned hash = (i * 7919u + seed) * 1664525u + 1013904223u;
        const float x = static_cast<float>(hash % 1280);
        const float y = static_cast<float>((hash / 1280) % 800);
        renderer.Rect(x, y, i % 9 == 0 ? 2.f : 1.f, 1, {.35f, .48f, .52f});
    }
    for (int sum = 0; sum < Size * 2 - 1; ++sum)
    {
        for (int x = 0; x < Size; ++x)
        {
            const int y = sum - x;
            if (y < 0 || y >= Size)
            {
                continue;
            }
            const Point p = Project({static_cast<float>(x), static_cast<float>(y)});
            if (p.x < -90 || p.x > 1370 || p.y < -40 || p.y > 850)
            {
                continue;
            }
            const Tile& tile = tiles[Index(x, y)];
            const float noise = (tile.variation % 7) * .004f;
            const bool border = x == 0 || y == 0 || x == Size - 1 || y == Size - 1;
            const bool road = x >= 21 && x <= 23 && y >= 14 && y <= 33;
            Color floor(.19f + noise, .23f + noise, .25f + noise);
            if (road)
            {
                floor = {.23f, .28f, .29f};
            }
            if (border)
            {
                floor = {.10f, .13f, .15f};
            }
            renderer.Quad(
                {p.x, p.y - 18}, {p.x + 36, p.y}, {p.x, p.y + 18}, {p.x - 36, p.y}, floor);
            if (tile.variation % 4 == 0)
            {
                LevelArt::Disc(renderer, {p.x + 4, p.y + 1}, 15, 7, {.14f, .18f, .20f});
                LevelArt::Disc(renderer, {p.x + 5, p.y + 3}, 10, 4, {.17f, .21f, .23f});
            }
            renderer.Rect(p.x - 18 + tile.variation % 25, p.y - 5, 3, 2, {.29f, .32f, .32f});
            if (road && x == 22 && y % 2 == 0)
            {
                renderer.Line({p.x - 5, p.y - 3}, {p.x + 8, p.y + 3}, 2, {.44f, .47f, .40f});
            }
            if (border)
            {
                LevelArt::Draw(renderer, LevelArt::Rock, p, 3.f);
            }
        }
    }
    const Point base = Project(camp);
    renderer.Ring(base, 150, 75, 2, {.36f, .61f, .57f, .4f});
    const Point bossFloor = Project(arena);
    renderer.Ring(bossFloor, 230, 115, 3, {.55f, .38f, .26f, .6f});
    renderer.Ring(bossFloor, 210, 105, 1, {.4f, .34f, .26f, .5f});
    if (bossWindup > 0 && bossAwake)
    {
        const Point aim = Project(bossAim);
        const float pulse = .5f + .3f * std::sin(time * 18);
        if (bossPattern % 2 == 0)
        {
            const Enemy& boss = enemies.back();
            const Position delta =
                Normalize({bossAim.x - boss.position.x, bossAim.y - boss.position.y});
            const float angle = std::atan2(delta.y, delta.x);
            for (int i = -1; i <= 1; ++i)
            {
                const Position end = {boss.position.x + std::cos(angle + i * .2f) * 12.f,
                                      boss.position.y + std::sin(angle + i * .2f) * 12.f};
                renderer.Line(Project(boss.position), Project(end), 3, {.92f, .24f, .17f, pulse});
            }
        }
        else
        {
            renderer.Ellipse(aim, 102, 51, {.8f, .18f, .12f, .15f});
            renderer.Ring(aim, 102, 51, 3, {.95f, .3f, .18f, pulse});
            renderer.Line({aim.x - 9, aim.y}, {aim.x + 9, aim.y}, 2, Red);
            renderer.Line({aim.x, aim.y - 5}, {aim.x, aim.y + 5}, 2, Red);
        }
    }
}

void LevelOne::DrawActor(Renderer& renderer, Position position, int kind, float flash)
{
    Point feet = Project(position);
    if (feet.x < -120 || feet.x > 1400 || feet.y < -30 || feet.y > 960)
    {
        return;
    }
    const auto sprite = static_cast<LevelArt::Sprite>(kind);
    const float scale = sprite == LevelArt::Guardian  ? 4.6f
                        : sprite == LevelArt::Habitat ? 3.8f
                                                      : 2.5f;
    LevelArt::Disc(
        renderer, {feet.x, feet.y + 2}, scale * 6, scale * 2.2f, {.025f, .04f, .045f, .6f});
    if (sprite == LevelArt::Astronaut && moving)
    {
        feet.y -= std::abs(std::sin(animation)) * 3;
    }
    const bool flip =
        sprite == LevelArt::Astronaut ? facing.x - facing.y < 0 : position.x > player.x;
    LevelArt::Draw(renderer, sprite, feet, scale, flip, flash);
    if (sprite == LevelArt::Astronaut)
    {
        const Point aim = Project({position.x + facing.x * .5f, position.y + facing.y * .5f}, 24);
        const Point grip = {feet.x, feet.y - 24};
        renderer.Line(grip, aim, 8, {.05f, .07f, .08f});
        renderer.Line(grip, aim, 4, {.4f, .46f, .45f});
        renderer.Rect(aim.x - 2,
                      aim.y - 2,
                      4,
                      4,
                      Glow(Gold, shotTimer > stats.shotInterval - .08f ? 2.f : .2f));
    }
}

void LevelOne::DrawMap(Renderer& renderer)
{
    const float left = 1070;
    const float top = 23;
    renderer.Rect(left - 12, top - 10, 208, 168, {.025f, .045f, .055f, .92f});
    renderer.Text(left, top, L"SECTOR 01", 13, Cream);
    const auto map = [&](Position position) -> Point
    {
        return {left + 92 + (position.x - position.y) * 2.f,
                top + 31 + (position.x + position.y) * 1.f};
    };
    for (int y = 0; y < Size; ++y)
    {
        for (int x = 0; x < Size; ++x)
        {
            const Point p = map({static_cast<float>(x), static_cast<float>(y)});
            renderer.Rect(p.x,
                          p.y,
                          2,
                          2,
                          tiles[Index(x, y)].blocked ? Color(.12f, .18f, .20f)
                                                     : Color(.30f, .38f, .39f));
        }
    }
    const Point home = map(camp);
    const Point boss = map(arena);
    const Point self = map(player);
    renderer.Rect(home.x - 3, home.y - 3, 6, 6, Teal);
    if (!complete)
    {
        renderer.Rect(boss.x - 3, boss.y - 3, 6, 6, Gold);
    }
    renderer.Rect(self.x - 2, self.y - 2, 5, 5, Cream);
    const Point center = {left + 164, top + 23};
    renderer.Line({center.x - 11, center.y + 6}, {center.x + 10, center.y - 6}, 1, Cream);
    renderer.Triangle({center.x + 10, center.y - 6},
                      {center.x + 3, center.y - 5},
                      {center.x + 7, center.y},
                      Teal);
    renderer.Text(center.x + 9, center.y - 20, L"N", 11, Teal);
    renderer.Text(left, top + 127, L"청록: 복원실   황색: 코어", 11, Muted);
    renderer.Text(left, top + 144, L"SEED " + std::to_wstring(seed), 10, Muted);
}

void LevelOne::DrawHud(Renderer& renderer)
{
    const auto bar = [&](float x, float y, float width, float value, float maximum, Color color)
    {
        renderer.Rect(x, y, width, 5, {.08f, .12f, .14f});
        renderer.Rect(x, y, width * (std::max)(0.f, (std::min)(1.f, value / maximum)), 5, color);
    };
    if (showHud)
    {
        renderer.Rect(18, 16, 255, 140, {.025f, .045f, .055f, .9f});
        renderer.Text(32, 25, L"월음 / 생존 등급 " + std::to_wstring(level), 17, Cream);
        const wchar_t* names[] = {L"체력", L"산소", L"허기"};
        const float values[] = {health, oxygen, hunger};
        const Color colors[] = {Red, Teal, Gold};
        for (int i = 0; i < 3; ++i)
        {
            const float y = 56.f + i * 24.f;
            renderer.Text(32, y - 3, names[i], 12, Muted);
            bar(73, y + 3, 124, values[i], i == 0 ? stats.maxHealth : 100, colors[i]);
            renderer.Text(
                208, y - 3, std::to_wstring(static_cast<int>(std::ceil(values[i]))), 12, colors[i]);
        }
        bar(32,
            137,
            222,
            static_cast<float>(experience),
            static_cast<float>(LevelBalance::RequiredExperience(level)),
            Teal);
        DrawMap(renderer);
        renderer.Rect(18, 728, 810, 55, {.025f, .045f, .055f, .88f});
        renderer.Text(32,
                      738,
                      L"WASD 이동   R 달리기   Q 채집   E 줍기 / 백업   1 의료   2 식량   3 산소",
                      13,
                      Cream);
        renderer.Text(32,
                      759,
                      std::wstring(L"SPACE 자동 사격 ") + (autoFire ? L"ON" : L"OFF") +
                          L"   I 가방   F1 도움말   TAB HUD   N 새 구역",
                      12,
                      Muted);
        renderer.Text(32,
                      167,
                      complete       ? L"목표 완료 / 수호기 코어 회수"
                      : bossDefeated ? L"목표 / 쓰러진 수호기의 코어를 E로 회수"
                                     : L"목표 / 채집 · 성장 후 북쪽 수호기 처치",
                      13,
                      complete ? Teal : Cream);
        if (bossAwake && !enemies.empty())
        {
            const Enemy& boss = enemies.back();
            renderer.Rect(428, 20, 410, 56, {.055f, .035f, .03f, .94f});
            renderer.Text(445,
                          29,
                          boss.health < boss.maxHealth * .5f ? L"채굴장 수호기 / 과부하"
                                                             : L"채굴장 수호기",
                          16,
                          Gold);
            bar(445, 58, 375, boss.health, boss.maxHealth, Red);
        }
    }
    if (messageTime > 0)
    {
        renderer.Rect(330, 639, 620, 69, {.025f, .045f, .055f, .94f});
        renderer.Text(348, 650, message, 14, Cream, 585);
    }
    if (oxygen < 20)
    {
        renderer.Text(495, 104, L"저산소 / 산소 보충 필요", 17, Red);
        renderer.Rect(0, 0, 12, 800, {.5f, .1f, .08f, .25f});
        renderer.Rect(1268, 0, 12, 800, {.5f, .1f, .08f, .25f});
    }
    if (showInventory || showHelp)
    {
        renderer.Rect(0, 0, 1280, 800, {.015f, .025f, .03f, .65f});
        renderer.Rect(320, 170, 640, 430, {.045f, .075f, .085f, .98f});
        renderer.Text(346,
                      194,
                      showHelp ? L"제01 구역 / 현장 매뉴얼" : L"회수 물자 / 조합 재료 보관함",
                      22,
                      Cream);
        renderer.Text(346, 229, L"일시 정지 중", 12, Teal);
        if (showHelp)
        {
            renderer.Text(
                346,
                264,
                L"WASD / 방향키: 화면 방향 이동   R: 달리기\nQ 누르기: 가까운 광물 · 잔해 · 식물 "
                L"채집\nE: 주변 물자 줍기 / 복원실에서 기억 백업\n사거리와 시야 안의 적에게 자동 "
                L"조준 · 사격\nSPACE: 자동 사격 전환   1 / 2 / 3: 의료 / 식량 / 산소\n처치 · "
                L"채집으로 경험치 획득. 등급 상승 시 능력치 증가\n북쪽 채굴장 보스 처치 → 코어를 "
                L"E로 회수하면 완료\n사망 시 재료를 떨어뜨립니다. ENTER: 복원실에서 복원\nF2~F6: "
                L"후처리 설정   [ / ]: 노출   F1: 닫기",
                16,
                Cream,
                585);
        }
        else
        {
            for (int i = 0; i < static_cast<int>(Material::Count); ++i)
            {
                const float x = i < 4 ? 346.f : 648.f;
                const float y = 266.f + (i % 4) * 37.f;
                renderer.Text(x,
                              y,
                              std::wstring(MaterialName(static_cast<Material>(i))) + L"  " +
                                  std::to_wstring(inventory[i]),
                              17,
                              i == 7 ? Gold : Cream);
            }
            renderer.Text(346,
                          435,
                          L"공격력 " + std::to_wstring(static_cast<int>(stats.damage)) +
                              L"   사거리 " + std::to_wstring(stats.range).substr(0, 4) +
                              L"   발사 간격 " + std::to_wstring(stats.shotInterval).substr(0, 4) +
                              L"초",
                          15,
                          Teal);
            renderer.Text(346,
                          470,
                          L"경험치 " + std::to_wstring(experience) + L" / " +
                              std::to_wstring(LevelBalance::RequiredExperience(level)) +
                              L"   보관 스킬 포인트 " + std::to_wstring(skillPoints),
                          15,
                          Cream);
            renderer.Text(346,
                          505,
                          L"기억 기록 " + std::to_wstring(memory) + L" / 백업 " +
                              std::to_wstring(backupMemory) + L"   복원 횟수 " +
                              std::to_wstring(deaths),
                          14,
                          Muted);
            renderer.Text(346, 548, L"조합 · 스킬 트리는 추후 확장됩니다. I: 닫기", 14, Muted);
        }
    }
    if (dead)
    {
        renderer.Rect(0, 0, 1280, 800, {.025f, .015f, .02f, .8f});
        renderer.Text(440, 290, L"생체 신호 소실", 34, Cream);
        renderer.Text(390,
                      355,
                      L"마지막 백업 이후의 기억을 잃었습니다.\n재료는 사망 지점에 남습니다. 등급과 "
                      L"소모품은 유지됩니다.\n\nENTER / 복원실에서 다시 깨어나기",
                      18,
                      Muted,
                      520);
    }
}

void LevelOne::Render(Renderer& renderer)
{
    if (!initialized)
    {
        Generate(NewSeed());
    }
    renderer.Begin({.025f, .04f, .065f});
    DrawGround(renderer);
    for (const Drop& drop : drops)
    {
        const Point p = Project(drop.position);
        if (p.x < -30 || p.x > 1310 || p.y < -30 || p.y > 830)
        {
            continue;
        }
        LevelArt::Disc(renderer, p, 9, 4, {.02f, .035f, .04f, .6f});
        LevelArt::Draw(renderer, LevelArt::Loot, {p.x, p.y - 3 - std::sin(time * 3) * 2}, 1.5f);
        renderer.Rect(
            p.x - 2, p.y - 11, 4, 4, Glow(drop.material == Material::Core ? Gold : Teal, .9f));
    }

    struct Actor
    {
        Position position;
        int kind;
        float flash;
    };

    std::vector<Actor> actors;
    actors.reserve(nodes.size() + enemies.size() + 4);
    actors.push_back({{camp.x - 1.5f, camp.y - 1.5f}, LevelArt::Habitat, 0});
    actors.push_back({{camp.x + 2, camp.y}, LevelArt::Beacon, 0});
    actors.push_back({{camp.x, camp.y + 2}, LevelArt::Beacon, 0});
    for (const Node& node : nodes)
    {
        if (node.health > 0)
        {
            actors.push_back(
                {node.position, LevelArt::Ore + static_cast<int>(node.kind), node.flash});
        }
    }
    for (const Enemy& enemy : enemies)
    {
        if (enemy.health > 0)
        {
            actors.push_back(
                {enemy.position, enemy.boss ? LevelArt::Guardian : LevelArt::Drone, enemy.flash});
        }
    }
    actors.push_back({player,
                      LevelArt::Astronaut,
                      invulnerability > 0 && static_cast<int>(time * 12) % 2 == 0 ? .1f : 0});
    std::stable_sort(actors.begin(),
                     actors.end(),
                     [](const Actor& a, const Actor& b)
                     {
                         return a.position.x + a.position.y < b.position.x + b.position.y;
                     });
    for (const Actor& actor : actors)
    {
        DrawActor(renderer, actor.position, actor.kind, actor.flash);
    }
    for (const Projectile& projectile : projectiles)
    {
        const Point p = Project(projectile.position, 24);
        const Position direction = Normalize(projectile.velocity);
        const Point tail = Project({projectile.position.x - direction.x * .18f,
                                    projectile.position.y - direction.y * .18f},
                                   24);
        renderer.Line(tail, p, 4, Glow(projectile.hostile ? Red : Gold, 1.8f));
    }
    for (const Particle& particle : particles)
    {
        const Point p = Project(particle.position, 12);
        renderer.Rect(p.x, p.y, 3, 3, Glow(particle.color, .4f));
    }
    for (const Enemy& enemy : enemies)
    {
        if (enemy.health > 0 && !enemy.boss && enemy.health < enemy.maxHealth)
        {
            const Point p = Project(enemy.position, 44);
            renderer.Rect(p.x - 18, p.y, 36, 3, {.06f, .07f, .07f});
            renderer.Rect(p.x - 18, p.y, 36 * enemy.health / enemy.maxHealth, 3, Red);
        }
    }
    if (targetIndex >= 0 && targetIndex < static_cast<int>(enemies.size()) &&
        enemies[targetIndex].health > 0)
    {
        const Point p = Project(enemies[targetIndex].position);
        renderer.Ring(p, 20, 10, 1, {.8f, .65f, .3f, .7f});
    }
    // Text belongs to the sharp overlay pass; world lighting keeps emissive-only bloom.
    renderer.BeginOverlay();
    if (Distance(player, camp) < 4)
    {
        const Point p = Project(camp, 95);
        renderer.Text(p.x - 75, p.y, L"복원실 / 산소 · 체력 회복", 12, Teal);
    }
    const Drop* nearby = nullptr;
    float pickupDistance = LevelBalance::PickupRange;
    for (const Drop& drop : drops)
    {
        const float distance = Distance(player, drop.position);
        if (distance <= pickupDistance && ClearShot(player, drop.position))
        {
            nearby = &drop;
            pickupDistance = distance;
        }
    }
    if (nearby && !dead && !showInventory && !showHelp)
    {
        const Point p = Project(player, 72);
        renderer.Text(p.x - 70,
                      p.y,
                      std::wstring(L"[E] ") + MaterialName(nearby->material) + L" 외 주변 물자",
                      12,
                      Cream);
    }
    const Node* nearbyNode = nullptr;
    float harvestDistance = LevelBalance::HarvestRange;
    for (const Node& node : nodes)
    {
        const float distance = Distance(player, node.position);
        const Position direction =
            Normalize({node.position.x - player.x, node.position.y - player.y});
        const Position approach = {node.position.x - direction.x * .8f,
                                   node.position.y - direction.y * .8f};
        if (node.health > 0 && distance < harvestDistance &&
            (distance < .8f || ClearShot(player, approach)))
        {
            nearbyNode = &node;
            harvestDistance = distance;
        }
    }
    if (nearbyNode && !nearby && !dead && !showInventory && !showHelp)
    {
        static const wchar_t* nodeNames[] = {L"월석 광맥", L"기계 잔해", L"배양 식물", L"달 암석"};
        const Point p = Project(nearbyNode->position, 52);
        renderer.Text(p.x - 42,
                      p.y,
                      std::wstring(L"[Q] ") + nodeNames[static_cast<int>(nearbyNode->kind)],
                      12,
                      Cream);
        renderer.Text(
            p.x - 27, p.y + 17, L"내구도 " + std::to_wstring(nearbyNode->health), 10, Muted);
    }
    DrawHud(renderer);
    renderer.End();
}
