#include "stdafx.h"
#include "LevelOne.h"
#include <algorithm>
#include <cmath>
using namespace LevelVisuals;

void LevelOne::Burst(Position position, Color color)
{
    for (int i = 0; i < 8; ++i)
    {
        const float angle = Random(0, 628) * .01f;
        scene.Spawn<Particle>(*particleGroup,
                              position,
                              Position{std::cos(angle) * 1.8f, std::sin(angle) * 1.8f},
                              .4f,
                              color);
    }
}

void LevelOne::Fire()
{
    targetId = InvalidActorId;
    float nearest = playerActor->stats.range;
    for (const Enemy& enemy : scene.Query<Enemy>(*enemyGroup))
    {
        const float distance = Distance(playerActor->WorldPosition(), enemy.WorldPosition());
        if (enemy.health > 0 && (!enemy.boss || bossAwake) && distance <= nearest &&
            ClearShot(playerActor->WorldPosition(), enemy.WorldPosition()))
        {
            nearest = distance;
            targetId = enemy.Id();
        }
    }
    const Enemy* target = scene.Find<Enemy>(targetId);
    if (!autoFire || !target || playerActor->shotTimer > 0)
    {
        return;
    }
    playerActor->facing = Normalize({target->WorldPosition().x - playerActor->WorldPosition().x,
                                     target->WorldPosition().y - playerActor->WorldPosition().y});
    scene.Spawn<Projectile>(*projectileGroup,
                            playerActor->WorldPosition(),
                            Position{playerActor->facing.x * LevelBalance::ProjectileSpeed,
                                     playerActor->facing.y * LevelBalance::ProjectileSpeed},
                            playerActor->stats.range,
                            playerActor->stats.damage,
                            false);
    playerActor->shotTimer = playerActor->stats.shotInterval;
}

void LevelOne::Defeat(Enemy& enemy)
{
    enemy.Destroy();
    Burst(enemy.WorldPosition(), enemy.boss ? Gold : Teal);
    ++kills;
    GrantExperience(enemy.boss ? 150 : 12);
    SpawnDrop(enemy.WorldPosition(), Material::Metal, enemy.boss ? 8 : 1);
    SpawnDrop(enemy.WorldPosition(), Material::Parts, enemy.boss ? 8 : 1);
    if (enemy.boss)
    {
        bossDefeated = true;
        bossAwake = false;
        bossWindup = 0;
        SpawnDrop(enemy.WorldPosition(), Material::Core, 1);
        SpawnDrop(enemy.WorldPosition(), Material::Crystal, 5);
        SpawnDrop(enemy.WorldPosition(), Material::Medkit, 1);
        Notify(L"수호기 정지 / 코어를 E로 회수하세요.");
    }
    else if (Random(0, 4) == 0)
    {
        SpawnDrop(enemy.WorldPosition(), Random(0, 1) ? Material::Oxygen : Material::Medkit, 1);
    }
}

void LevelOne::UpdateBoss(Enemy& boss, float dt)
{
    if (!bossAwake)
    {
        if (Distance(playerActor->WorldPosition(), arena) < 8)
        {
            bossAwake = true;
            boss.attackTimer = 1.8f;
            Notify(L"채굴장 수호기 / 접근자 식별 실패\n붉은 예고선을 피하세요. 체력 50% 이하에서는 "
                   L"공격이 빨라집니다.");
        }
        return;
    }
    if (Distance(playerActor->WorldPosition(), arena) > 14)
    {
        bossAwake = false;
        bossWindup = 0;
        boss.health = boss.maxHealth;
        boss.SetWorldPosition(arena);
        for (Projectile& item : scene.Query<Projectile>(*projectileGroup))
        {
            if (item.hostile)
            {
                item.Destroy();
            }
        }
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
                const Position direction = Normalize(
                    {bossAim.x - boss.WorldPosition().x, bossAim.y - boss.WorldPosition().y});
                const float angle = std::atan2(direction.y, direction.x);
                for (int i = -1; i <= 1; ++i)
                {
                    const float heading = angle + i * .2f;
                    scene.Spawn<Projectile>(
                        *projectileGroup,
                        boss.WorldPosition(),
                        Position{std::cos(heading) * 5.f, std::sin(heading) * 5.f},
                        12,
                        16,
                        true);
                }
            }
            else
            {
                Burst(bossAim, Red);
                if (Distance(playerActor->WorldPosition(), bossAim) < 2.f)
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
        bossAim = playerActor->WorldPosition();
        bossWindup = enraged ? .65f : 1.f;
        return;
    }
    if (Distance(boss.WorldPosition(), playerActor->WorldPosition()) > 3.8f)
    {
        const Position direction =
            Normalize({playerActor->WorldPosition().x - boss.WorldPosition().x,
                       playerActor->WorldPosition().y - boss.WorldPosition().y});
        const Position next = {boss.WorldPosition().x + direction.x * dt,
                               boss.WorldPosition().y + direction.y * dt};
        if (Distance(next, arena) < 5)
        {
            Move(boss, {direction.x * dt, direction.y * dt}, .6f);
        }
    }
    if (Distance(playerActor->WorldPosition(), boss.WorldPosition()) < 1)
    {
        Hurt(12);
    }
}

void LevelOne::UpdateEnemies(float dt)
{
    for (Enemy& enemy : scene.Query<Enemy>(*enemyGroup))
    {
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
        const float distance = Distance(playerActor->WorldPosition(), enemy.WorldPosition());
        if (distance > 10 || Distance(playerActor->WorldPosition(), camp) < 3)
        {
            continue;
        }
        Position target = playerActor->WorldPosition();
        if (!ClearPath(enemy.WorldPosition(), playerActor->WorldPosition(), .26f))
        {
            const int x = static_cast<int>(std::floor(enemy.WorldPosition().x + .5f));
            const int y = static_cast<int>(std::floor(enemy.WorldPosition().y + .5f));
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
        if (!ClearPath(enemy.WorldPosition(), target, .26f))
        {
            // Align to the current cell before turning around a blocked corner.
            target = {std::floor(enemy.WorldPosition().x + .5f),
                      std::floor(enemy.WorldPosition().y + .5f)};
        }
        const Position direction =
            Normalize({target.x - enemy.WorldPosition().x, target.y - enemy.WorldPosition().y});
        if (distance > .55f)
        {
            Move(enemy, {direction.x * 1.5f * dt, direction.y * 1.5f * dt}, .25f);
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
    for (Projectile& projectile : scene.Query<Projectile>(*projectileGroup))
    {
        if (projectile.hostile && bossDefeated)
        {
            projectile.remainingDistance = 0;
            continue;
        }
        const Position start = projectile.WorldPosition();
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
            if (SegmentDistance(playerActor->WorldPosition(), start, end) < .34f)
            {
                Hurt(projectile.damage);
                projectile.remainingDistance = 0;
            }
        }
        else
        {
            Enemy* hit = nullptr;
            float closest = 1000;
            for (Enemy& enemy : scene.Query<Enemy>(*enemyGroup))
            {
                if (enemy.health <= 0 || (enemy.boss && !bossAwake))
                {
                    continue;
                }
                const float along = Distance(enemy.WorldPosition(), start);
                if (SegmentDistance(enemy.WorldPosition(), start, end) <
                        (enemy.boss ? .75f : .38f) &&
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
        projectile.SetWorldPosition(end);
        if (wall)
        {
            projectile.remainingDistance = 0;
        }
    }
    for (Projectile& item : scene.Query<Projectile>(*projectileGroup))
    {
        if (item.remainingDistance <= 0)
        {
            item.Destroy();
        }
    }
}
