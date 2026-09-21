#include "stdafx.h"
#include "LevelOne.h"
#include <algorithm>
using namespace LevelVisuals;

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

void LevelOne::SpawnDrop(Position position, Material material, int count)
{
    for (Drop& drop : scene.Query<Drop>(*dropGroup))
    {
        if (drop.material == material && Distance(drop.WorldPosition(), position) < .6f)
        {
            drop.count += count;
            return;
        }
    }
    scene.Spawn<Drop>(*dropGroup, position, material, count);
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
        playerActor->stats = LevelBalance::Calculate(level, modifiers);
        playerActor->health = (std::min)(playerActor->stats.maxHealth, playerActor->health + 25.f);
        Burst(playerActor->WorldPosition(), Teal);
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
    for (Node& node : scene.Query<Node>(*resourceGroup))
    {
        const float distance = Distance(playerActor->WorldPosition(), node.WorldPosition());
        // Resources occupy a blocked cell: check the approach, not the cell center.
        const Position direction =
            Normalize({node.WorldPosition().x - playerActor->WorldPosition().x,
                       node.WorldPosition().y - playerActor->WorldPosition().y});
        const Position approach = {node.WorldPosition().x - direction.x * .8f,
                                   node.WorldPosition().y - direction.y * .8f};
        if (node.health > 0 && distance < range &&
            (distance < .8f || ClearShot(playerActor->WorldPosition(), approach)))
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
    playerActor->facing = Normalize({nearest->WorldPosition().x - playerActor->WorldPosition().x,
                                     nearest->WorldPosition().y - playerActor->WorldPosition().y});
    Burst(nearest->WorldPosition(), Cream);
    if (nearest->health > 0)
    {
        return;
    }
    nearest->Destroy();
    ++harvested;
    const Position position = nearest->WorldPosition();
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
    for (Drop& drop : scene.Query<Drop>(*dropGroup))
    {
        if (drop.count > 0 &&
            Distance(playerActor->WorldPosition(), drop.WorldPosition()) <=
                LevelBalance::PickupRange &&
            ClearShot(playerActor->WorldPosition(), drop.WorldPosition()))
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
    for (Drop& item : scene.Query<Drop>(*dropGroup))
    {
        if (item.count == 0)
        {
            item.Destroy();
        }
    }
    if (collected > 0)
    {
        Notify(complete ? L"제01 구역 완료 / 수호기 코어 회수\n남은 자원을 탐사할 수 있습니다. N "
                          L"두 번: 새로운 구역으로 재시작"
                        : L"물자 " + std::to_wstring(collected) + L"개 회수 / I: 가방");
    }
    else if (Distance(playerActor->WorldPosition(), camp) < 2.5f)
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
    float& meter = material == Material::Medkit ? playerActor->health
                   : material == Material::Food ? playerActor->hunger
                                                : playerActor->oxygen;
    const float maximum = material == Material::Medkit ? playerActor->stats.maxHealth : 100.f;
    if (count <= 0 || meter >= maximum)
    {
        Notify(count <= 0 ? L"해당 소모품이 없습니다." : L"이미 충분합니다.");
        return;
    }
    --count;
    meter = (std::min)(maximum, meter + 45.f);
    Notify(std::wstring(MaterialName(material)) + L" 사용");
}

void LevelOne::Hurt(float damage)
{
    if (dead || (damage > 0 && playerActor->invulnerability > 0))
    {
        return;
    }
    playerActor->health -= damage;
    if (damage > 0)
    {
        playerActor->invulnerability = .65f;
        Burst(playerActor->WorldPosition(), Red);
    }
    if (playerActor->health > 0)
    {
        return;
    }
    playerActor->health = 0;
    dead = true;
    ++deaths;
    for (int i = 0; i <= static_cast<int>(Material::Fiber); ++i)
    {
        if (inventory[i] > 0)
        {
            SpawnDrop(playerActor->WorldPosition(), static_cast<Material>(i), inventory[i]);
            inventory[i] = 0;
        }
    }
    memory = backupMemory;
    ResetInput();
}

void LevelOne::Restore()
{
    playerActor->SetWorldPosition(camp);
    camera = camp;
    playerActor->health = playerActor->stats.maxHealth;
    playerActor->oxygen = 75;
    playerActor->hunger = 75;
    dead = false;
    playerActor->invulnerability = 3;
    bossAwake = false;
    bossWindup = 0;
    targetId = InvalidActorId;
    for (Projectile& projectile : scene.Query<Projectile>(*projectileGroup))
    {
        projectile.Destroy();
    }
    for (Enemy& enemy : scene.Query<Enemy>(*enemyGroup))
    {
        if (enemy.boss && enemy.health > 0)
        {
            enemy.SetWorldPosition(arena);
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
    playerActor->hunger = (std::max)(0.f, playerActor->hunger - .05f * dt);
    playerActor->oxygen = (std::max)(
        0.f, playerActor->oxygen - (keys['r'] && playerActor->moving ? .22f : .09f) * dt);
    if (Distance(playerActor->WorldPosition(), camp) < 3.f)
    {
        playerActor->oxygen = (std::min)(100.f, playerActor->oxygen + 20.f * dt);
        playerActor->health =
            (std::min)(playerActor->stats.maxHealth, playerActor->health + 4.f * dt);
    }
    playerActor->health -=
        ((playerActor->hunger <= 0 ? 2.f : 0.f) + (playerActor->oxygen <= 0 ? 5.f : 0.f)) * dt;
    if (playerActor->health <= 0)
    {
        Hurt(0);
    }
    if ((playerActor->hunger < 20 || playerActor->oxygen < 20) && survivalWarning <= 0)
    {
        Notify(L"생존 수치 경고 / 2: 식량, 3: 산소. 복원실에서 산소를 보충하세요.");
        survivalWarning = 20;
    }
}
