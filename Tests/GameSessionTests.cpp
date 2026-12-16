#include "../SimpleGame/GameSession.h"
#include "../SimpleGame/ObjectInspector.h"
#include "../SimpleGame/WorldCollision.h"
#include "../SimpleGame/BlenderCollisionData.h"
#include "../SimpleGame/BuildingGeometry.h"
#include "../SimpleGame/BuildingCutaway.h"
#include "../SimpleGame/FaunaCatalog.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <chrono>
#include <algorithm>
#include <cstring>

void Check(bool value, const char* message)
{
    if (!value)
    {
        std::cerr << "FAIL: " << message << std::endl;
        throw std::runtime_error(message);
    }
}

void Advance(GameSession& game, double seconds, WorldPosition movement = {})
{
    for (int i = 0; i < static_cast<int>(seconds * 20); ++i)
    {
        game.Update(.05, movement);
    }
}

void Solo(GameSession& game)
{
    game.Find(2)->life = LifeState::Dead;
    game.Find(3)->life = LifeState::Dead;
}

void MoveToForestResource(GameSession& game)
{
    Check(!game.Resources().empty(), "loaded forest has harvestable resources");
    const auto node = game.Resources().front();
    game.Find(1)->position = {node.position.x + 1.2, node.position.y};
    game.Update(.01);
}

void ExpeditionProfilePersists()
{
    std::mt19937 random(2026);
    ExpeditionProfile::Record draft;
    draft.lineage = 2;
    draft.Roll(random);
    draft.Roll(random);
    Check(draft.lineage == 2, "reroll keeps the selected lineage");
    for (int skill = 0; skill < 8; ++skill)
    {
        const auto dice = draft.dice[skill];
        Check(dice[0] >= 1 && dice[0] <= 6 && dice[1] >= 1 && dice[1] <= 6,
              "every skill uses two six-sided dice");
        const int sum =
            dice[0] + dice[1] + draft.Origin().modifiers[skill] + draft.TraitBonus(skill);
        Check(draft.Score(skill) == std::clamp(sum, 1, 15), "record shows adjusted skill total");
    }

    GameSession game(false);
    game.StartExpedition(draft, 19, L"등대");
    Check(game.Controlled()->name == L"등대" && game.Controlled()->appearance == 19 &&
              game.Controlled()->hp == draft.Origin().maximumHp,
          "deployment applies callsign, appearance and lineage health");
    game.Find(2)->position = {96, 0};
    Check(game.SelectSlot(1), "remote companions can take over");
    Check(game.World().Chunks().find({6, 0}) != game.World().Chunks().end() && game.Time() == 0,
          "changing control refreshes the visible region without advancing paused simulation");
    Check(game.SelectSlot(0), "players can return to their original character");
    const auto& record = *game.Controlled()->profile;
    Check(record.lineage == draft.lineage && record.dice == draft.dice &&
              record.fieldTrait == draft.fieldTrait && record.supportTrait == draft.supportTrait,
          "control changes preserve the confirmed rolls and traits");
}

void HealthAndInventory()
{
    Character c;
    c.Damage(120);
    Check(c.Alive() && !c.Conscious() && c.hp == 0, "zero HP means downed, not dead");
    c.Tick(29);
    Check(c.Alive(), "downed character has rescue time");
    Check(c.Recover(40) && c.Conscious() && c.hp == 40, "treatment restores consciousness");
    c.Damage(100);
    c.Tick(31);
    Check(!c.Alive() && !c.Recover(40), "death cannot be reversed by treatment");
    Inventory bag;
    Check(bag.Add(ItemKind::Supplies, 205) == 200 && bag.Total() == 200, "inventory capacity");
    Check(!bag.Consume(ItemKind::Supplies, 201) && bag.Count(ItemKind::Supplies) == 200,
          "failed consumption is atomic");
    Check(bag.Consume(ItemKind::Supplies, 3) && bag.Add(ItemKind::Food, 8) == 3,
          "partial stack pickup");
}

void SwitchingAndOrders()
{
    GameSession game(false);
    game.Find(3)->life = LifeState::Dead;
    const auto original = game.Find(2)->position;
    game.Find(2)->hp = 82;
    Check(game.SelectSlot(1), "second bonded character selectable");
    Check(game.Controlled()->hp == 82 && game.Controlled()->position.x == original.x,
          "switch does not reset body");
    Check(!game.SelectSlot(2), "unrecruited survivor cannot be controlled");
    game.SelectSlot(0);
    game.OrderCompanions(CompanionOrder::Hold);
    Advance(game, 2, {1, 0});
    Check(std::abs(game.Find(2)->position.x - original.x) < .01,
          "hold order survives leader movement");
    game.SelectSlot(1);
    game.SelectSlot(0);
    Check(game.Find(2)->order == CompanionOrder::Hold, "switch preserves last command");
    game.OrderCompanions(CompanionOrder::Follow);
    Advance(game, 4);
    Check(std::hypot(game.Find(2)->position.x - game.Find(1)->position.x,
                     game.Find(2)->position.y - game.Find(1)->position.y) < 4,
          "follow closes distance");
}

void RescueAndUnlock()
{
    GameSession game(false);
    Advance(game, 10);
    const auto* survivor = game.Find(3);
    Check(survivor->allegiance == Allegiance::Party && survivor->Conscious(),
          "AI rescues and recruits survivor");
    Check(!survivor->controlUnlocked && !game.SelectSlot(2),
          "recruitment alone does not unlock control");
    Check(game.Bag().Count(ItemKind::Supplies) >= 16,
          "one medic per patient avoids duplicate treatment spending");
    const double affinity = game.Find(3)->affinity;
    Advance(game, 10);
    Check(game.Find(3)->affinity == affinity, "waiting does not raise affinity");
    game.Find(3)->affinity = 90;
    Check(game.TalkToCharacter(3), "recruited follower accepts conversation");
    Advance(game, 3);
    Check(game.Find(3)->controlUnlocked && game.SelectSlot(2), "affinity max unlocks third slot");
    game.Find(3)->affinity = 20;
    Check(game.SelectSlot(2), "control unlock is permanent");
}

void SuccessionAndObservation()
{
    GameSession game(false);
    game.Find(3)->life = LifeState::Dead;
    game.Find(1)->Damage(100);
    game.Update(.05);
    Check(game.Party().ControlledId() == 2 && !game.Party().GameOver(),
          "downed leader passes control to bonded ally");
    game.Find(1)->life = LifeState::Dead;
    game.Update(.05);
    Check(game.Party().ControlledId() == 2, "death succession preserves living ally");

    GameSession rescue(false);
    rescue.Find(3)->life = LifeState::Dead;
    rescue.Find(2)->controlUnlocked = false;
    rescue.Find(2)->affinity = 0;
    rescue.Find(1)->Damage(100);
    rescue.Update(.05);
    Check(!rescue.Party().GameOver() && rescue.Party().ControlledId() == 1,
          "downed unlocked character enters observation");
    Advance(rescue, 8);
    Check(rescue.Find(1)->Conscious(), "locked AI ally can rescue the last controlled character");

    GameSession downed(false);
    downed.Find(3)->life = LifeState::Dead;
    downed.Find(1)->Damage(100);
    downed.Find(2)->Damage(100);
    downed.Update(.05);
    Check(!downed.Party().GameOver(), "all downed is not immediate game over");
    Advance(downed, 31);
    Check(downed.Party().GameOver(), "unrescued downed characters eventually die");

    GameSession locked(false);
    locked.Find(1)->life = LifeState::Dead;
    locked.Find(2)->life = LifeState::Dead;
    locked.Find(3)->allegiance = Allegiance::Party;
    locked.Find(3)->life = LifeState::Conscious;
    locked.Find(3)->hp = 40;
    locked.Update(.05);
    Check(locked.Party().GameOver(),
          "living but locked companion alone does not prevent game over");
    locked.Reset();
    Check(!locked.Party().GameOver() && locked.Controlled()->id == 1, "restart resets session");
}

void ResourcePersistenceAndLoot()
{
    GameSession game(false);
    Solo(game);
    MoveToForestResource(game);
    game.Interact();
    Advance(game, 9);
    Check(game.Bag().Count(ItemKind::Supplies) > 20, "mining drops are automatically collected");
    ResourceKey depleted;
    bool found = false;
    for (const auto& resource : game.Resources())
    {
        if (game.ResourceHealth(resource.key) <= 0)
        {
            depleted = resource.key;
            found = true;
            break;
        }
    }
    Check(found, "mining depletes a persistent resource");
    const int supplies = game.Bag().Count(ItemKind::Supplies);
    game.Find(1)->position = {200, -200};
    game.Update(.05);
    game.Find(1)->position = {};
    game.Update(.05);
    Check(game.ResourceHealth(depleted) == 0 && game.Bag().Count(ItemKind::Supplies) == supplies,
          "chunk unload cannot respawn harvested resources or duplicate loot");

    GameSession full(false);
    Solo(full);
    full.Bag().Add(ItemKind::Supplies, 1000);
    MoveToForestResource(full);
    full.Interact();
    Advance(full, 9);
    Check(full.Bag().Total() == Inventory::Capacity && !full.Drops().empty(),
          "full inventory leaves drop on ground");
    const int quantity = full.Drops().front().amount;
    full.Bag().Consume(ItemKind::Supplies, 2);
    Advance(full, 1);
    Check(full.Bag().Total() == Inventory::Capacity && full.Drops().front().amount == quantity - 2,
          "partial pickup keeps exact remainder");
}

void CombatAndHealingCosts()
{
    GameSession game(false);
    Solo(game);
    const int enemyId = game.SpawnEnemy({10, 0});
    game.Update(.1);
    Check(game.Find(enemyId)->position.x < 10, "enemy pursues party");
    Advance(game, 8);
    Check(!game.Find(enemyId) || !game.Find(enemyId)->Alive(), "automatic attack kills enemy");
    Check(game.FindCorpse(enemyId) && game.FindCorpse(enemyId)->loot.Total() == 3,
          "enemy death keeps loot inside persistent corpse");
    const int close = game.SpawnEnemy(game.Find(1)->position);
    game.Find(1)->attackCooldown = 2;
    game.Update(.05);
    Check(game.Find(1)->hp < 100, "enemy attacks cause damage");
    game.Find(close)->life = LifeState::Dead;
    game.Find(1)->hp = 50;
    const int food = game.Bag().Count(ItemKind::Food);
    game.Eat();
    Check(game.Find(1)->hp == 70 && game.Bag().Count(ItemKind::Food) == food - 1,
          "food consumption heals exactly once");

    GameSession noSupplies(false);
    noSupplies.Find(3)->life = LifeState::Dead;
    noSupplies.Bag().Consume(ItemKind::Supplies, 20);
    noSupplies.Find(2)->Damage(100);
    noSupplies.Interact();
    Advance(noSupplies, 10);
    Check(noSupplies.Find(2)->emergencyAidUsed && !noSupplies.Find(2)->Conscious(),
          "free first aid buys time without reviving");
}

void AssistedWorkAndSimultaneousLoot()
{
    GameSession gather(false);
    gather.Find(3)->life = LifeState::Dead;
    MoveToForestResource(gather);
    gather.Find(2)->position = gather.Find(1)->position;
    gather.OrderCompanions(CompanionOrder::Gather);
    Advance(gather, 12);
    Check(gather.Bag().Count(ItemKind::Supplies) > 20,
          "AI follows gather command without manual input");
    gather.OrderCompanions(CompanionOrder::Follow);
    Advance(gather, 3, {1, 0});
    Check(gather.Find(2)->order == CompanionOrder::Follow, "follow replaces autonomous work order");

    GameSession simultaneous(false);
    simultaneous.Find(3)->life = LifeState::Dead;
    const int id = simultaneous.SpawnEnemy({.2, 0});
    simultaneous.Find(id)->hp = 1;
    simultaneous.Update(.05);
    Advance(simultaneous, 1);
    Check(simultaneous.Bag().Count(ItemKind::Food) == 6 &&
              simultaneous.Bag().Count(ItemKind::Supplies) == 20 && simultaneous.FindCorpse(id) &&
              simultaneous.FindCorpse(id)->loot.Total() == 3,
          "simultaneous lethal hits create one corpse without automatic loot");
}

void DownedChoiceAndCorpses()
{
    Character beast;
    beast.kind = CreatureKind::Monster;
    beast.Damage(100);
    Check(beast.life == LifeState::Dead && !beast.Recover(40),
          "monster dies directly without downed state");

    GameSession simultaneous(false);
    simultaneous.Find(3)->life = LifeState::Dead;
    const int humanoid = simultaneous.SpawnEnemy({.2, 0}, CreatureKind::Humanoid);
    simultaneous.Find(humanoid)->hp = 1;
    simultaneous.Update(.05);
    Check(simultaneous.Find(humanoid)->life == LifeState::Downed &&
              simultaneous.Find(humanoid)->bleedRemaining == 30,
          "same tick queued shots cannot finish a downed humanoid");
    Advance(simultaneous, 1);
    Check(simultaneous.Find(humanoid)->life == LifeState::Downed &&
              simultaneous.Find(humanoid)->bleedRemaining > 28.9,
          "party stops automatic attacks on unconscious enemies");

    GameSession mercy(false);
    mercy.Find(3)->life = LifeState::Dead;
    const int spared = mercy.SpawnEnemy({1, 0}, CreatureKind::Humanoid);
    mercy.Find(spared)->Damage(100);
    Check(mercy.RescueCharacter(spared), "explicit choice starts hostile rescue");
    Advance(mercy, 4);
    Check(mercy.Find(spared)->Conscious() &&
              mercy.Find(spared)->allegiance == Allegiance::Neutral &&
              mercy.Find(spared)->slot == -1 && !mercy.FindCorpse(spared),
          "saved hostile becomes neutral instead of automatically joining or being shot again");

    GameSession monster(false);
    Solo(monster);
    monster.Find(1)->Damage(100);
    monster.SpawnEnemy({.1, 0});
    monster.Update(.05);
    Check(monster.Find(1)->life == LifeState::Downed && monster.Find(1)->bleedRemaining > 29.9,
          "monsters neither chase nor automatically finish unconscious party members");

    GameSession execute(false);
    Solo(execute);
    const int victim = execute.SpawnEnemy({.5, 0}, CreatureKind::Humanoid);
    const auto originalVictim = *execute.Find(victim);
    execute.Find(victim)->Damage(100);
    Check(execute.ExecuteCharacter(victim), "explicit execution choice");
    Advance(execute, 1.2);
    Check(execute.FindCorpse(victim) && execute.FindCorpse(victim)->loot.Total() == 5 &&
              execute.Bag().Count(ItemKind::Supplies) == 20,
          "execution leaves corpse with owned loot");
    Check(execute.FindCorpse(victim)->appearance == originalVictim.appearance &&
              execute.FindCorpse(victim)->visualPrefab == originalVictim.visualPrefab,
          "corpse keeps the same Blender appearance/prefab as its living actor");
    Check(execute.LootCorpse(victim), "request corpse search");
    Advance(execute, 1.2);
    Check(execute.Bag().Count(ItemKind::Food) == 7 &&
              execute.Bag().Count(ItemKind::Supplies) == 24 &&
              execute.FindCorpse(victim)->loot.Total() == 0,
          "search transfers items exactly once");
    Check(!execute.LootCorpse(victim), "empty corpse cannot grant duplicate loot");
    execute.Find(1)->position = {200, -200};
    execute.Update(.05);
    Check(execute.FindCorpse(victim) && execute.FindCorpse(victim)->loot.Total() == 0,
          "looted corpse remains after leaving the chunk");

    GameSession full(false);
    Solo(full);
    full.Bag().Add(ItemKind::Supplies, 1000);
    const int dead = full.SpawnEnemy({.5, 0});
    full.Find(dead)->Damage(100);
    full.Update(.05);
    Check(!full.LootCorpse(dead) && full.FindCorpse(dead)->loot.Total() == 3,
          "full bag leaves corpse inventory intact");
    full.Bag().Consume(ItemKind::Supplies, 2);
    Check(full.LootCorpse(dead), "search after freeing space");
    Advance(full, 1.2);
    Check(full.Bag().Total() == Inventory::Capacity && full.FindCorpse(dead)->loot.Total() == 1,
          "partial corpse search preserves remaining items");
}

void ObjectPicking()
{
    GameSession game(false);
    Solo(game);
    game.Update(.05);
    IsometricCamera camera;
    const auto body = camera.Project(game.Find(1)->position, .9);
    const auto actor = ObjectInspector::Pick(game, camera, body.x, body.y);
    Check(actor.kind == InspectedKind::Character && actor.id == 1,
          "clicking torso inspects character");
    const int id = game.SpawnEnemy({8, -8});
    game.Find(id)->Damage(100);
    game.Update(.05);
    const auto point = camera.Project(game.FindCorpse(id)->position, .1);
    const auto corpse = ObjectInspector::Pick(game, camera, point.x, point.y);
    Check(corpse.kind == InspectedKind::Corpse && corpse.id == id,
          "corpse marker has a stable identity");
    bool pickedResource = false;
    for (const auto& resource : game.Resources())
    {
        const auto p = camera.Project(resource.position, .4);
        if (ObjectInspector::Pick(game, camera, p.x, p.y).kind == InspectedKind::Resource)
        {
            pickedResource = true;
            break;
        }
    }
    Check(pickedResource, "resource mesh area can be inspected");
    Check(ObjectInspector::Pick(game, camera, -100000, -100000).kind == InspectedKind::None,
          "empty clicks clear selection");
    const int underfoot = game.SpawnEnemy(game.Find(1)->position);
    game.Find(underfoot)->Damage(100);
    game.Update(.05);
    const auto underfootPoint = camera.Project(game.FindCorpse(underfoot)->position, .1);
    const auto underfootPick =
        ObjectInspector::Pick(game, camera, underfootPoint.x, underfootPoint.y);
    Check(underfootPick.kind == InspectedKind::Corpse && underfootPick.id == underfoot,
          "corpse can be selected even while standing above it");

    GameSession drops(false);
    Solo(drops);
    drops.Bag().Add(ItemKind::Supplies, 1000);
    MoveToForestResource(drops);
    drops.Interact();
    Advance(drops, 9);
    Check(!drops.Drops().empty(), "full bag creates a visible drop to inspect");
    const auto drop = drops.Drops().front();
    camera.Follow(drop.position);
    const auto dropPoint = camera.Project(drop.position, .15);
    const auto pickedDrop = ObjectInspector::Pick(drops, camera, dropPoint.x, dropPoint.y);
    Check(pickedDrop.kind == InspectedKind::Drop && pickedDrop.id == drop.id && drop.id > 0,
          "drops have stable IDs and can be selected near characters");
}

void TenSlotsAndSocialActions()
{
    GameSession game(false);
    for (int slot = 3; slot < PartyController::MaximumSlots; ++slot)
    {
        const int id = game.SpawnSurvivor({100.0 + slot, 100}, slot * 13);
        Check(id == slot + 1, "survivor reserves next free portrait slot");
        auto* c = game.Find(id);
        c->allegiance = Allegiance::Party;
        c->Recover(100);
        c->Bond(100);
        Check(game.SelectSlot(slot), "slots four through ten selectable after bonding");
    }
    Check(game.SpawnSurvivor({}, 0) == -1 && !game.SelectSlot(PartyController::MaximumSlots) &&
              !game.SelectSlot(-1),
          "party capacity is exactly ten");
    game.SelectSlot(0);
    Advance(game, 8);
    auto* c = game.Find(3);
    c->hp = 100;
    c->affinity = 45;
    c->controlUnlocked = false;
    c->position = {1, 0};
    Check(!game.TalkToCharacter(1), "cannot farm affinity by talking to oneself");
    const int food = game.Bag().Count(ItemKind::Food);
    Check(game.GiveFoodToCharacter(3), "food gift accepted");
    Advance(game, 2);
    Check(c->affinity == 65 && game.Bag().Count(ItemKind::Food) == food - 1,
          "gift consumes one food and grants twenty affinity on completion");
    Check(!game.GiveFoodToCharacter(3), "gift cooldown blocks rapid repetition");
    Check(game.TalkToCharacter(3), "conversation has separate cooldown");
    Advance(game, 2);
    Check(c->affinity == 75 && !game.TalkToCharacter(3),
          "conversation grants ten and has cooldown");
    Advance(game, 5);
    Check(game.GiveFoodToCharacter(3), "gift available after cooldown");
    game.Update(.05, {1, 0});
    Advance(game, 1);
    Check(c->affinity == 75 && game.Bag().Count(ItemKind::Food) == food - 1,
          "moving cancels gift without spending food");
    game.Bag().Consume(ItemKind::Food, game.Bag().Count(ItemKind::Food));
    Check(!game.GiveFoodToCharacter(3), "empty inventory cannot grant free gifts");
}

void InterruptedConversationAllowsRescue()
{
    GameSession game(false);
    game.Find(2)->life = LifeState::Dead;
    auto* follower = game.Find(3);
    follower->allegiance = Allegiance::Party;
    follower->discovered = true;
    follower->Recover(100);
    follower->position = {1, 0};
    follower->affinity = 45;
    Check(game.TalkToCharacter(3), "conversation starts with locked follower");
    game.Find(1)->Damage(100);
    Advance(game, 5);
    Check(game.Find(1)->Conscious() && follower->affinity == 45,
          "downed speaker cancels conversation so locked companion can rescue them");
}

void TravellingProjectiles()
{
    GameSession game(false);
    Solo(game);
    const int id = game.SpawnEnemy({5, 0}, CreatureKind::Humanoid);
    game.Update(.01);
    Check(!game.Projectiles().empty() && game.Find(id)->hp == 55,
          "ranged attack creates travelling bullet before damage");
    Advance(game, .4);
    Check(game.Find(id)->hp == 36, "projectile applies damage when path reaches target");
    game.Find(id)->life = LifeState::Downed;
    game.Find(id)->hp = 0;
    game.Find(id)->bleedRemaining = 100;
    Advance(game, 2);
    Check(game.Find(id)->life == LifeState::Downed && game.Find(id)->hp == 0,
          "downed humanoid receives no automatic projectile hits");
    Advance(game, 1);
    Check(game.Projectiles().empty(), "bullets expire at maximum range");
    game.Reset();
    Check(game.Projectiles().empty(), "reset removes in-flight bullets");
    Solo(game);
    const int downed = game.SpawnEnemy({5, 0}, CreatureKind::Humanoid);
    game.Update(.01);
    Check(!game.Projectiles().empty(), "bullet launched before target goes down");
    game.Find(downed)->Damage(100);
    Advance(game, .4);
    Check(game.Find(downed)->life == LifeState::Downed && game.Projectiles().empty(),
          "in-flight bullet ignores newly unconscious target and expires");
    GameSession miss(false);
    Solo(miss);
    const int runner = miss.SpawnEnemy({5, 0});
    miss.Update(.01);
    miss.Find(runner)->position = {30, 30};
    Advance(miss, .4);
    Check(miss.Find(runner)->hp == 55 && miss.Projectiles().empty(),
          "bullets do not home and miss when target leaves trajectory");
}

void MovementCollisions()
{
    using namespace WorldCollision;
    const std::vector<Shape> wall = {{{0, 0}, .08, 5}};
    const auto stopped = Move({-2, 0}, {4, 0}, wall);
    Check(stopped.x <= -.3599, "long movement cannot tunnel through thin wall");
    const auto sliding = Move({-.36, 0}, {1, 1}, wall);
    Check(sliding.x <= -.3599 && sliding.y > .99, "collision preserves movement along wall");
    const std::vector<Shape> rotated = {{{0, 0}, .08, 5, .7853981633974483}};
    const auto diagonal = Move({-2, -2}, {4, 4}, rotated);
    Check(diagonal.x + diagonal.y < -.5, "rotated wall blocks in local coordinates");

    for (const auto kind : {PropKind::Tree, PropKind::Rock})
    {
        GameSession game(false);
        Solo(game);
        const ResourceNode* target = nullptr;
        for (const auto& node : game.Resources())
        {
            if (node.kind == kind)
            {
                target = &node;
                break;
            }
        }
        Check(target != nullptr, "collision fixture contains both tree and rock");
        const auto key = target->key;
        const auto center = target->position;
        const WorldPosition start{center.x - 1.3, center.y};
        game.Find(1)->position = start;
        Advance(game, .4, {1, 0});
        Check(game.Controlled()->position.x < center.x - CharacterRadius,
              "standing resource blocks manual movement");
        Check(game.HarvestResource(key), "blocked resource remains harvestable");
        Advance(game, 4);
        Check(game.ResourceHealth(key) == 0, "collision does not prevent harvesting");
        game.Find(1)->position = {200, -200};
        game.Update(.05);
        game.Find(1)->position = start;
        game.Update(.05);
        Advance(game, .4, {1, 0});
        Check(game.Controlled()->position.x > center.x + .3,
              "depleted resource stays passable after chunk reload");
    }

    GameSession building(false);
    Solo(building);
    building.Find(1)->position = {-5, .5};
    Advance(building, 1, {0, -1});
    Check(building.Controlled()->position.y > -.61,
          "starter building wall blocks despite cutaway rendering");
    building.Find(1)->position = {-3, .5};
    Check(building.ToggleNearbyDoor(), "E opens starter building door before entry");
    Advance(building, .8, {0, -1});
    Check(building.Controlled()->position.y < -3,
          "building doorway and interior remain accessible");
    Advance(building, .8, {0, 1});
    Check(building.Controlled()->position.y > .49, "doorway allows exiting as well");

    GameSession ai(false);
    ai.Find(3)->life = LifeState::Dead;
    ai.Find(1)->position = {-5, -3};
    ai.Find(1)->attackCooldown = 100;
    ai.Find(2)->position = {-5, .5};
    ai.Find(2)->attackCooldown = 100;
    ai.OrderCompanions(CompanionOrder::Hold);
    ai.Find(2)->holdPosition = {-5, -4};
    const int enemy = ai.SpawnEnemy({-4.5, .5});
    Advance(ai, .1);
    Check(ai.Find(2)->position.y > -.61 && ai.Find(enemy)->position.y > -.61,
          "companion and enemy AI use the same wall collision as manual movement");

    // 풀 통과만 검사한다. 절차 생성 맵의 이웃 나무·건물에 결과가 좌우되지 않게 한다.
    class GrassOnlyWorld final : public ChunkGenerator
    {
    public:
        WorldChunk Generate(std::int64_t x, std::int64_t y) const override
        {
            WorldChunk chunk;
            chunk.x = x;
            chunk.y = y;
            if (x == 0 && y == 0)
            {
                chunk.props.push_back({{}, PropKind::Grass});
            }
            return chunk;
        }
    };

    GameSession grass(false, std::make_unique<GrassOnlyWorld>());
    Solo(grass);
    const WorldPosition grassSpot{};
    grass.Find(1)->position = {grassSpot.x - .5, grassSpot.y};
    Advance(grass, .2, {1, 0});
    const bool crossedGrass = grass.Controlled()->position.x > grassSpot.x + .49;
    Check(crossedGrass, "grass stays passable");

    // 프리팹 24종의 실제 벽 단면 데이터가 모두 생성되었는지 확인한다.
    for (const auto& range : BlenderCollision::Buildings)
    {
        Check(range.count >= 4, "every building has structural colliders");
    }

    GameSession party(false);
    party.Find(3)->life = LifeState::Dead;
    party.Find(2)->position = {};
    party.OrderCompanions(CompanionOrder::Hold);
    party.Find(1)->position = {-1, 0};
    Advance(party, .4, {1, 0});
    Check(std::abs(party.Controlled()->position.x - 1) < .001 &&
              std::hypot(party.Find(2)->position.x, party.Find(2)->position.y) < .001,
          "player passes through waiting companion without pushing");
}

void TreatmentAfterRescueStopsMoving()
{
    GameSession game(false);
    game.Find(2)->life = LifeState::Dead;
    Check(game.RescueCharacter(3), "manual rescue starts");
    Advance(game, 4);
    Check(game.Find(3)->allegiance == Allegiance::Party && game.Find(3)->hp == 40 &&
              game.Find(1)->profile->experience[ExpeditionProfile::Medicine] > 0,
          "rescued companion follows with low health");
    game.Find(1)->position = {};
    game.Find(3)->position = {3, 0};
    const int supplies = game.Bag().Count(ItemKind::Supplies);
    game.Interact();
    Advance(game, 4);
    Check(game.Find(3)->hp >= 70 && game.Find(1)->patient == -1 &&
              game.Bag().Count(ItemKind::Supplies) == supplies - 2,
          "E after rescue completes treatment instead of endlessly chasing follower");
    const auto position = game.Controlled()->position;
    Advance(game, 2);
    Check(std::hypot(position.x - game.Controlled()->position.x,
                     position.y - game.Controlled()->position.y) < .00001,
          "controlled character stops when treatment finishes");
    game.Find(3)->hp = 40;
    game.Find(3)->position = {3, 0};
    game.Interact();
    game.Update(.05, {0, 1});
    Check(game.Find(1)->patient == -1 && game.Find(1)->treatment == 0,
          "manual movement cancels repeat treatment");
}

class NavigationTestGenerator final : public ChunkGenerator
{
public:
    explicit NavigationTestGenerator(bool sealed = false)
        : sealed(sealed)
    {
    }

    WorldChunk Generate(std::int64_t x, std::int64_t y) const override
    {
        WorldChunk chunk;
        chunk.x = x;
        chunk.y = y;
        if (x == 0 && y == 0)
        {
            chunk.prefabs.push_back({0, {0, 0}});
            if (sealed)
            {
                chunk.props.push_back({{3, 0}, PropKind::Rock, 1});
                chunk.props.push_back({{4, -3}, PropKind::Tree, .7f});
            }
        }
        return chunk;
    }

private:
    bool sealed;
};

GameSession NavigationGame(bool sealed = false)
{
    GameSession game(false, std::make_unique<NavigationTestGenerator>(sealed));
    game.Find(1)->position = {3, 1};
    Check(game.ToggleDoor({0, 0, 0}), "navigation fixture opens its door explicitly");
    return game;
}

void ClosedDoorBenchmark()
{
    auto game = NavigationGame();
    for (int slot = 3; slot < PartyController::MaximumSlots; ++slot)
    {
        game.SpawnSurvivor({1.0 + slot * .55, 2}, 0);
    }
    for (int id = 1; id <= PartyController::MaximumSlots; ++id)
    {
        auto* c = game.Find(id);
        c->allegiance = Allegiance::Party;
        c->life = LifeState::Conscious;
        c->hp = c->maximumHp = 100;
        c->discovered = true;
        c->attackCooldown = 1000;
        c->position = {1.0 + (id - 1) * .55, 2};
    }
    game.Find(1)->position = {3, -1.2};
    for (int i = 0; i < 12; ++i)
    {
        const int id = game.SpawnEnemy({1.0 + (i % 6) * .7, -8.0 - (i / 6) * .6});
        game.Find(id)->attackCooldown = 1000;
    }
    const auto before = std::chrono::steady_clock::now();
    Check(game.ToggleDoor({0, 0, 0}), "benchmark closes door from inside");
    const double closeMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before)
            .count();
    std::vector<double> timings;
    double total = 0;
    std::uint64_t maximumSearches = 0;
    for (int frame = 0; frame < 360; ++frame)
    {
        // 실내를 계속 움직여 AI 목적지도 바뀌는 상황을 재현한다.
        game.Find(1)->position = {3 + .6 * std::sin(frame * .07), -3 + .6 * std::cos(frame * .07)};
        const auto start = std::chrono::steady_clock::now();
        const auto searches = game.NavigationSearchCount();
        game.Update(1.0 / 60);
        maximumSearches = std::max(maximumSearches, game.NavigationSearchCount() - searches);
        const double ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                .count();
        timings.push_back(ms);
        total += ms;
    }
    std::sort(timings.begin(), timings.end());
    std::cout << "DOOR BENCHMARK: 8 companions + 12 enemies, moving player in closed room; "
              << "close_ms=" << closeMs << " avg_update_ms=" << total / timings.size()
              << " p95_update_ms=" << timings[timings.size() * 95 / 100]
              << " max_update_ms=" << timings.back()
              << " path_searches=" << game.NavigationSearchCount()
              << " max_searches_per_update=" << maximumSearches << '\n';
    Check(maximumSearches <= 2, "door benchmark respects per-update path planning budget");
}

void NavigationWorkIsSpreadAcrossUpdates()
{
    auto game = NavigationGame();
    game.Find(3)->life = LifeState::Dead;
    game.Find(1)->position = {1, -3};
    game.Find(1)->attackCooldown = 1000;
    game.Find(2)->position = {1, 2};
    game.Find(2)->attackCooldown = 1000;
    std::vector<int> enemies;
    for (int i = 0; i < 8; ++i)
    {
        const int id = game.SpawnEnemy({1.0 + i * .1, -8});
        game.Find(id)->attackCooldown = 1000;
        enemies.push_back(id);
    }
    for (int frame = 0; frame < 420; ++frame)
    {
        const auto before = game.NavigationSearchCount();
        game.Update(1.0 / 60);
        Check(game.NavigationSearchCount() - before <= 2,
              "simultaneous route invalidations never run all AI searches in one update");
    }
    Check(game.Find(2)->position.y < 0,
          "deferred companion path resumes and passes through the open doorway");
    for (int id : enemies)
    {
        Check(game.Find(id)->position.y > -6,
              "every deferred enemy path eventually resumes without starvation");
    }
}

void ClosedDoorDoesNotRepeatUnreachableSearch()
{
    auto game = NavigationGame();
    game.Find(3)->life = LifeState::Dead;
    game.Find(1)->position = {3, -1.2};
    game.Find(2)->position = {1, 2};
    Check(game.ToggleDoor({0, 0, 0}), "close door before following performance regression");
    const auto searches = game.NavigationSearchCount();
    for (int frame = 0; frame < 240; ++frame)
    {
        game.Find(1)->position = {3 + .6 * std::sin(frame * .07), -3 + .6 * std::cos(frame * .07)};
        game.Update(1.0 / 60);
    }
    Check(game.NavigationSearchCount() == searches && game.Find(2)->position.y > 0,
          "moving indoor target behind closed door never triggers repeated full path searches");

    game.Find(1)->position = {3, -1.2};
    Check(game.ToggleDoor({0, 0, 0}), "reopen door after blocked follow");
    game.Find(1)->position = {3, -3};
    Advance(game, 3);
    Check(game.NavigationSearchCount() > searches && game.Find(2)->position.y < -.5,
          "opening door immediately restores reachable follow path");

    game.Find(1)->position = {3, -1.2};
    game.Find(2)->position = {3, -3};
    Check(game.ToggleDoor({0, 0, 0}), "close door with both party members inside");
    game.Find(2)->position = {1, -4};
    const auto before = game.Find(2)->position;
    Advance(game, 1);
    Check(std::hypot(game.Find(2)->position.x - before.x, game.Find(2)->position.y - before.y) > .5,
          "closed exterior door does not stop ordinary movement within same room");

    Check(game.SelectSlot(1), "switch control for reverse closed-door regression");
    game.Find(2)->position = {1, 2};
    game.Find(1)->position = {3, -3};
    const auto reverseSearches = game.NavigationSearchCount();
    Advance(game, 1);
    Check(game.NavigationSearchCount() == reverseSearches && game.Find(1)->position.y < 0,
          "closed door also prevents repeated escape searches from inside to outside");
}

void ClosedDoorsAndInteriorVisibility()
{
    const ResourceKey key{0, 0, 0};
    GameSession game(false, std::make_unique<NavigationTestGenerator>());
    game.Find(2)->life = LifeState::Dead;
    game.Find(1)->position = {3, 1};
    game.Find(3)->position = {3, -3};
    game.Find(3)->discovered = false;
    Check(!game.DoorOpen(key) && !game.BuildingInteriorVisible(key) &&
              !game.IsPositionVisible({3, -3}),
          "building starts closed and conceals its interior from outside");
    const double bleeding = game.Find(3)->bleedRemaining;
    Advance(game, 1);
    Check(!game.Find(3)->discovered && game.Find(3)->bleedRemaining == bleeding,
          "undiscovered indoor survivor is not revealed or bled out from outside");
    IsometricCamera camera;
    camera.Follow(game.Controlled()->position);
    const auto p = camera.Project(game.Find(3)->position, .1);
    Check(ObjectInspector::Pick(game, camera, p.x, p.y).kind != InspectedKind::Character &&
              !ObjectInspector::IsVisible(game, {InspectedKind::Character, 3, {}}),
          "hidden interior occupants cannot be selected or inspected");
    Advance(game, .5, {0, -1});
    Check(game.Controlled()->position.y > .42 && !game.BuildingInteriorVisible(key),
          "closed door prevents entry");
    Check(game.ToggleNearbyDoor() && game.DoorOpen(key),
          "nearby door opens on explicit interaction");
    Check(!game.IsPositionVisible({3, -3}), "open door alone does not reveal whole interior");
    Advance(game, .5, {0, -1});
    Check(game.BuildingInteriorVisible(key) && game.IsPositionVisible({3, -3}) &&
              game.Find(3)->discovered,
          "entering reveals interior objects and discovers occupants");
    Advance(game, .5, {0, 1});
    Check(!game.BuildingInteriorVisible(key) && !game.IsPositionVisible({3, -3}),
          "exiting restores roof and hides interior markers again");

    game.Find(1)->position = {3, 0};
    Check(!game.ToggleDoor(key) && game.DoorOpen(key), "door cannot close on controlled character");
    game.Find(1)->position = {3, 1};
    game.Find(3)->position = {3, 0};
    Check(!game.ToggleDoor(key) && game.DoorOpen(key), "door cannot close on downed occupant");
    game.Find(3)->position = {3, -3};
    Check(game.ToggleDoor(key) && !game.DoorOpen(key), "door closes after passage is clear");
    game.Find(1)->position = {3, -1};
    Advance(game, .5, {0, 1});
    Check(game.Controlled()->position.y < -.3, "closed door prevents exit from inside too");
    game.Find(1)->position = {20, 20};
    Check(!game.ToggleDoor(key), "door cannot be operated remotely");

    game.Find(1)->position = {3, 1};
    Check(game.ToggleDoor(key), "door opens before chunk unload");
    game.Find(1)->position = {200, 200};
    game.Update(.05);
    game.Find(1)->position = {3, 1};
    game.Update(.05);
    Check(game.DoorOpen(key), "door state survives chunk unload and return");
    game.Find(2)->life = LifeState::Conscious;
    game.Find(2)->position = {3, -3};
    Check(game.SelectSlot(1) && game.BuildingInteriorVisible(key),
          "visibility follows controlled character when switching party member");
    game.Reset();
    Check(!game.DoorOpen(key), "new session resets doors");

    const WorldPrefab rotated{0, {100000000, -100000000}, 1.57079632679f};
    const auto interior = BuildingGeometry::ToWorld(rotated, {3, -3});
    Check(BuildingGeometry::Contains(rotated, interior),
          "rotated buildings retain interior bounds at large world coordinates");
    const auto closed = BuildingGeometry::DoorShape(rotated, false);
    const auto open = BuildingGeometry::DoorShape(rotated, true);
    Check(std::abs(open.angle - closed.angle - 1.5707963267948966) < .000001,
          "door collision rotates around same hinge as its rendered model");
    for (int index = 0; index < 24; ++index)
    {
        const WorldPrefab building{index, {}, .7f};
        const auto& b = BlenderCollision::Doors[index].closed;
        const double x = (b.minX + b.maxX) * .5, y = (b.minY + b.maxY) * .5;
        const auto outside = BuildingGeometry::ToWorld(building, {x, y + 1});
        const auto inside = BuildingGeometry::ToWorld(building, {x, y - 1});
        Check(
            std::isfinite(WorldCollision::FirstHit(
                BuildingGeometry::DoorShape(building, false), outside, inside)) &&
                !std::isfinite(WorldCollision::FirstHit(BuildingGeometry::DoorShape(building, true),
                                                        outside,
                                                        inside,
                                                        WorldCollision::CharacterRadius)),
            "all 24 building doors block closed and clear passage when open");
    }
}

void DoorsBlockProjectilesAndInvalidateRoutes()
{
    const ResourceKey key{0, 0, 0};
    GameSession game(false, std::make_unique<NavigationTestGenerator>());
    Solo(game);
    game.Find(1)->position = {3, 1};
    const int enemy = game.SpawnEnemy({3, -2});
    game.Update(.01);
    Check(game.Projectiles().empty() && game.Find(enemy)->hp == 55,
          "closed doorway blocks automatic targeting");
    Check(game.ToggleDoor(key), "player opens door for firing");
    game.Update(.01);
    Check(!game.Projectiles().empty(), "opening door immediately restores line of sight");
    Check(game.ToggleDoor(key), "player closes door after launching bullet");
    Advance(game, .2);
    Check(game.Projectiles().empty() && game.Find(enemy)->hp == 55,
          "door closed during flight stops bullet before target");

    auto rescue = GameSession(false, std::make_unique<NavigationTestGenerator>());
    rescue.Find(2)->life = LifeState::Dead;
    rescue.Find(1)->position = {3, 1};
    rescue.Find(3)->position = {3, -3};
    rescue.Find(3)->discovered = true;
    Check(rescue.RescueCharacter(3), "rescue can be requested behind a closed door");
    Advance(rescue, .1);
    Check(rescue.Find(1)->patient == -1 && rescue.Bag().Count(ItemKind::Supplies) == 20,
          "closed door makes unreachable treatment stop without cost");
    Check(rescue.ToggleDoor(key) && rescue.RescueCharacter(3),
          "opening door permits immediate retry of failed task");
    Advance(rescue, 4);
    Check(rescue.Find(3)->Conscious(), "door state change invalidates failed path cache");
}

void AuthoredAnimationsAndTraversal()
{
    CharacterAnimation::Library library;
    const auto asset = std::filesystem::path(__FILE__).parent_path().parent_path() /
                       "SimpleGame/Assets/Models/BlenderRuntime/character-animations.bin";
    Check(library.Load(asset), "all authored animation tracks and part weights load");
    std::size_t weights = 0;
    for (const auto& part : library.weights)
    {
        weights += part.size();
    }
    Check(weights > 10000, "animation data includes retargeted shared character meshes");
    for (int i = 0; i < CharacterAnimation::ClipCount; ++i)
    {
        const auto action = static_cast<CharacterAction>(i);
        const auto a = library.Sample(action, 0),
                   b = library.Sample(action, CharacterAnimation::Duration(action) * .5);
        double difference = 0;
        for (int j = 0; j < 21; ++j)
        {
            for (int k = 0; k < 16; ++k)
            {
                difference += std::abs(a[j][k] - b[j][k]);
            }
        }
        Check(difference > .01, "every authored action has changing skeletal poses");
        Check(std::abs(b[0][12]) < .001 && std::abs(b[0][14]) < .001,
              "skin root translation is removed to avoid double movement");
    }
    const double walkDuration = CharacterAnimation::Duration(CharacterAction::Walk);
    const auto walkStart = library.Sample(CharacterAction::Walk, 0);
    const auto walkEnd = library.Sample(CharacterAction::Walk, walkDuration - .00001);
    double gap = 0;
    for (std::size_t bone = 0; bone < walkStart.size(); ++bone)
    {
        for (std::size_t value = 0; value < walkStart[bone].size(); ++value)
        {
            gap += std::abs(walkStart[bone][value] - walkEnd[bone][value]);
        }
    }
    Check(gap < .01, "authored walk poses join smoothly at the loop seam");
    Check(std::abs(CharacterAnimation::RootMotion(CharacterAction::Roll, .8) - 2.22) < .001,
          "roll physics follows authored root displacement");
    GameSession roll(false);
    Solo(roll);
    Check(roll.Dodge({1, 0}) && !roll.Dodge({1, 0}),
          "roll starts once and respects action cooldown");
    Advance(roll, 1);
    Check(std::abs(roll.Controlled()->position.x - 2.22) < .001 && !roll.Controlled()->Traversing(),
          "roll moves once and returns to normal control");
    auto wall = NavigationGame();
    Solo(wall);
    wall.Find(1)->position = {1, 1};
    Check(wall.Dodge({0, -1}), "roll toward building wall starts");
    Advance(wall, 1);
    Check(wall.Controlled()->position.y > .39, "roll cannot tunnel through structural walls");
    auto vault = NavigationGame(true);
    Solo(vault);
    vault.Find(1)->position = {3, -1.2};
    vault.Find(1)->heading = 0;
    Check(vault.Vault(), "open doorway permits vault over its low rock");
    Advance(vault, 1.3);
    Check(std::abs(vault.Controlled()->position.y - 1.46) < .02,
          "vault lands at authored displacement");
    auto closed = NavigationGame(true);
    Solo(closed);
    closed.Find(1)->position = {3, -1.2};
    closed.Find(1)->heading = 0;
    Check(closed.ToggleDoor({0, 0, 0}) && !closed.Vault(),
          "vault cannot bypass a closed building door");
    Character fallen;
    fallen.Damage(100);
    Check(fallen.animation == CharacterAction::Fall, "downing starts authored collapse");
    fallen.Tick(.4);
    Check(fallen.animationTime > .3, "collapse advances with simulation time");
    fallen.Recover(40);
    Check(fallen.animation == CharacterAction::None, "treatment restores standing animation state");
    GameSession mining(false);
    Solo(mining);
    const auto node = *std::find_if(mining.Resources().begin(),
                                    mining.Resources().end(),
                                    [](const ResourceNode& n)
                                    {
                                        return n.kind == PropKind::Tree;
                                    });
    mining.Find(1)->position = {node.position.x + 1.2, node.position.y};
    Check(mining.HarvestResource(node.key), "animated mining starts");
    Advance(mining, .5);
    Check(mining.ResourceHealth(node.key) == 3 &&
              mining.Find(1)->animation == CharacterAction::Mine,
          "mining windup does not apply damage before the authored impact");
    Advance(mining, .3);
    Check(mining.ResourceHealth(node.key) == 2 &&
              mining.Controlled()->profile->experience[ExpeditionProfile::Labor] > 0,
          "one authored mining impact damages resource and trains labor");
    mining.Update(.05, {1, 0});
    Advance(mining, 1);
    Check(mining.ResourceHealth(node.key) == 2,
          "movement cancels animation and future mining hits");
}

void PathsAndLineIntersections()
{
    using namespace WorldCollision;
    const Shape wall{{0, 0}, .05, 2, 0, 0, true};
    Check(std::abs(FirstHit(wall, {-3, 0}, {3, 0}) - 2.95 / 6) < .000001,
          "swept ray finds thin wall before the end of a long step");
    Check(FirstHit(wall, {0, 0}, {3, 0}) == 0, "ray born inside a wall stops immediately");
    const Shape rotated{{0, 0}, .05, 2, .7853981633974483, 0, true};
    Check(std::isfinite(FirstHit(rotated, {-2, -2}, {2, 2})),
          "projectile trace supports rotated walls");

    std::vector<Shape> building;
    const auto range = BlenderCollision::Buildings[0];
    for (int i = range.first; i < range.first + range.count; ++i)
    {
        const auto& b = BlenderCollision::Walls[i];
        building.push_back({{(b.minX + b.maxX) / 2, (b.minY + b.maxY) / 2},
                            (b.maxX - b.minX) / 2,
                            (b.maxY - b.minY) / 2,
                            0,
                            0,
                            true});
    }
    std::vector<WorldPosition> path;
    Check(WorldNavigation::FindPath({1, 2}, {1, -3}, .2, building, path),
          "path enters building through its narrow doorway");
    WorldPosition previous{1, 2};
    bool wentToDoor = false;
    for (const auto point : path)
    {
        Check(Clear(building, previous, point),
              "every smoothed path segment clears the body radius");
        const auto reached = Move(previous, {point.x - previous.x, point.y - previous.y}, building);
        Check(std::hypot(reached.x - point.x, reached.y - point.y) < .0001,
              "planned path can actually be traversed by collision movement");
        wentToDoor |= point.x > 2.4;
        previous = point;
    }
    Check(wentToDoor && std::hypot(previous.x - 1, previous.y + 3) < .201,
          "detour reaches target instead of cutting across wall");
    building.push_back({{3, 0}, .6, .15, 0, 0, true});
    Check(!WorldNavigation::FindPath({1, 2}, {1, -3}, .2, building, path) && path.empty(),
          "sealed room returns unreachable with no partial path");

    const std::vector<Shape> tree = {{{0, 0}, 0, 0, 0, .3}};
    Check(WorldNavigation::FindPath({-2, 0}, {2, 0}, 0, tree, path) && path.size() > 1,
          "path steers around a resource trunk");
    const std::vector<Shape> stagedTree = {{{16, 0}, 0, 0, 0, .6}};
    Check(WorldNavigation::FindPath({0, 0}, {40, 0}, 0, stagedTree, path) && path.back().x > 14 &&
              path.back().x < 40,
          "blocked temporary waypoint still permits progress toward a distant target");
    const double distant = 100000000;
    const std::vector<Shape> distantWall = {{{distant, -distant}, .1, 2}};
    Check(WorldNavigation::FindPath(
              {distant - 2, -distant}, {distant + 2, -distant}, 0, distantWall, path),
          "navigation retains double precision far from world origin");
}

void CompanionsAndEnemiesUseDoors()
{
    auto follow = NavigationGame();
    follow.Find(3)->life = LifeState::Dead;
    follow.Find(1)->position = {1, -3};
    follow.Find(2)->position = {1, 2};
    Advance(follow, 4);
    Check(follow.Find(2)->position.y < -1 &&
              std::hypot(follow.Find(2)->position.x - 1, follow.Find(2)->position.y + 3) < 2,
          "following companion enters through door instead of pushing wall");
    follow.Find(1)->position = {5, -5};
    Advance(follow, 2);
    Check(std::hypot(follow.Find(2)->position.x - 5, follow.Find(2)->position.y + 5) < 2.5,
          "cached follow path updates when leader moves");

    auto pursuit = NavigationGame();
    Solo(pursuit);
    pursuit.Find(1)->position = {1, -3};
    pursuit.Find(1)->attackCooldown = 100;
    const int enemy = pursuit.SpawnEnemy({1, 2});
    Advance(pursuit, 5);
    Check(pursuit.Find(enemy)->position.y < -1 && pursuit.Find(1)->hp < 100,
          "enemy goes through doorway before melee attack");

    auto treatment = NavigationGame();
    treatment.Find(2)->life = LifeState::Dead;
    treatment.Find(1)->position = {1, 1};
    treatment.Find(3)->position = {1, -1};
    treatment.Find(3)->discovered = true;
    Check(treatment.RescueCharacter(3), "rescue across wall is accepted");
    Advance(treatment, .5);
    Check(!treatment.Find(3)->Conscious() && treatment.Bag().Count(ItemKind::Supplies) == 20,
          "treatment does not begin through a wall at close range");
    Advance(treatment, 5);
    Check(treatment.Find(3)->Conscious() && treatment.Find(3)->allegiance == Allegiance::Party,
          "medic reaches patient through doorway and completes rescue");

    auto cancelled = NavigationGame();
    cancelled.Find(2)->life = LifeState::Dead;
    cancelled.Find(1)->position = {1, 1};
    cancelled.Find(3)->position = {1, -3};
    Check(cancelled.RescueCharacter(3), "rescue path starts before manual cancellation");
    Advance(cancelled, .1);
    cancelled.Update(.05, {-1, 0});
    const auto stopped = cancelled.Controlled()->position;
    Advance(cancelled, 1);
    Check(cancelled.Find(1)->patient == -1 &&
              std::hypot(stopped.x - cancelled.Controlled()->position.x,
                         stopped.y - cancelled.Controlled()->position.y) < .001,
          "manual input cancels cached task route without resuming it later");
}

void UnreachableWorkAndReplanning()
{
    auto harvesting = NavigationGame(true);
    Solo(harvesting);
    harvesting.Find(1)->position = {3, 2};
    const ResourceKey inside{0, 0, 1}, blocker{0, 0, 0};
    Check(harvesting.HarvestResource(inside), "resource in sealed building can be selected");
    Advance(harvesting, .5);
    Check(harvesting.ResourceHealth(inside) == 3 &&
              std::hypot(harvesting.Controlled()->position.x - 3,
                         harvesting.Controlled()->position.y - 2) < .001,
          "unreachable harvest cancels without walking forever or damaging resource");
    Check(harvesting.Messages().back().find(L"접근할 수 없어") != std::wstring::npos,
          "unreachable manual work reports why it stopped");
    Check(harvesting.HarvestResource(blocker), "door-blocking rock can be harvested");
    Advance(harvesting, 4);
    Check(harvesting.ResourceHealth(blocker) == 0, "harvest opens the doorway");
    Check(harvesting.HarvestResource(inside), "retry selects formerly unreachable resource");
    Advance(harvesting, 6);
    Check(harvesting.ResourceHealth(inside) == 0 && harvesting.Controlled()->position.y < -.5,
          "obstacle removal invalidates failed route and permits resource access");

    auto rescue = NavigationGame(true);
    rescue.Find(2)->life = LifeState::Dead;
    rescue.Find(1)->position = {3, 2};
    rescue.Find(3)->position = {1, -3};
    rescue.Find(3)->discovered = true;
    Check(rescue.RescueCharacter(3), "sealed-room rescue can be requested");
    Advance(rescue, .5);
    Check(rescue.Find(1)->patient == -1 && rescue.Find(1)->treatment == 0 &&
              rescue.Find(3)->hp == 0 && rescue.Bag().Count(ItemKind::Supplies) == 20,
          "unreachable treatment cancels without consuming supplies");

    auto otherPatient = NavigationGame(true);
    otherPatient.Find(1)->position = {3, 2};
    otherPatient.Find(2)->position = {1, 2};
    otherPatient.Find(3)->position = {1, -3};
    otherPatient.Find(3)->discovered = true;
    const int reachable = otherPatient.SpawnSurvivor({9, 2}, 0);
    Advance(otherPatient, 5.5);
    Check(otherPatient.Find(reachable)->Conscious() && !otherPatient.Find(3)->Conscious(),
          "medic skips inaccessible patient and rescues another reachable survivor");

    auto social = NavigationGame(true);
    social.Find(3)->life = LifeState::Dead;
    social.Find(1)->position = {3, 2};
    social.Find(2)->position = {1, -3};
    social.OrderCompanions(CompanionOrder::Hold);
    const int food = social.Bag().Count(ItemKind::Food);
    Check(social.GiveFoodToCharacter(2), "gift to inaccessible companion starts");
    Advance(social, .5);
    Check(social.Bag().Count(ItemKind::Food) == food && social.Find(2)->activity != L"대화 기다림",
          "unreachable social interaction releases waiting target without spending food");
}

void WallsBlockAttacksAndProjectiles()
{
    auto covered = NavigationGame();
    Solo(covered);
    covered.Find(1)->position = {1, .4};
    const int hidden = covered.SpawnEnemy({1, -.6});
    covered.Update(.01);
    Check(covered.Projectiles().empty() && covered.Find(hidden)->hp == 55 &&
              covered.Find(1)->hp == 100,
          "wall blocks both automatic targeting and melee through cover");

    const int alternate = covered.SpawnEnemy({-2, 1});
    covered.Update(.01);
    Check(!covered.Projectiles().empty() && covered.Projectiles().back().direction.x < -.9,
          "automatic targeting chooses visible enemy instead of nearer enemy behind wall");
    covered.Find(hidden)->attackCooldown = 100;
    Advance(covered, .2);
    Check(covered.Find(alternate)->hp == 36 && covered.Find(hidden)->hp == 55,
          "visible alternative receives damage while covered enemy stays safe");

    auto flying = NavigationGame();
    Solo(flying);
    flying.Find(1)->position = {1, -3};
    const int runner = flying.SpawnEnemy({1, -1});
    flying.Update(.01);
    Check(!flying.Projectiles().empty(), "shot launches toward visible enemy inside building");
    flying.Find(runner)->position = {1, .8};
    flying.Find(1)->attackCooldown = 10;
    Advance(flying, .2);
    Check(flying.Projectiles().empty() && flying.Find(runner)->hp == 55,
          "in-flight shot hits wall before reaching enemy beyond it");

    auto doorway = NavigationGame();
    Solo(doorway);
    doorway.Find(1)->position = {3, 1};
    const int visible = doorway.SpawnEnemy({3, -2});
    doorway.Update(.01);
    Check(!doorway.Projectiles().empty(), "doorway permits automatic firing");
    Advance(doorway, .2);
    Check(doorway.Find(visible)->hp == 36, "shot through open doorway damages enemy");

    auto beforeWall = NavigationGame();
    Solo(beforeWall);
    beforeWall.Find(1)->position = {1, -3};
    const int close = beforeWall.SpawnEnemy({1, -1});
    Advance(beforeWall, .2);
    Check(beforeWall.Find(close)->hp == 36, "enemy in front of wall receives projectile damage");
}

class FacilityTestGenerator final : public ChunkGenerator
{
public:
    explicit FacilityTestGenerator(int type)
        : type(type)
    {
    }

    WorldChunk Generate(std::int64_t x, std::int64_t y) const override
    {
        WorldChunk chunk;
        chunk.x = x;
        chunk.y = y;
        if (x == 0 && y == 0)
        {
            chunk.prefabs.push_back({type, {0, 0}});
        }
        return chunk;
    }

private:
    int type;
};

GameSession FacilityGame(int type = 0)
{
    GameSession game(false, std::make_unique<FacilityTestGenerator>(type));
    Solo(game);
    game.Find(1)->position = {3, -2};
    game.Update(.01);
    return game;
}

BuildingStation Facility(const GameSession& game, StationKind kind)
{
    for (const auto& station : game.Stations())
    {
        if (station.kind == kind)
        {
            return station;
        }
    }
    throw std::runtime_error("fixture facility missing");
}

void BuildingSearchAndBases()
{
    const ResourceKey building{0, 0, 0};
    auto game = FacilityGame();
    const auto container = Facility(game, StationKind::Container);
    const auto original = game.ContainerContents(container.key);
    Check(original.Total() > 0 && !game.ActiveBase(), "unsearched building contains finite loot");
    game.Find(1)->position = {3, 2};
    Check(!game.UseStation(container.key) && !game.ClaimBase(building),
          "exterior player cannot search or claim a hidden interior");
    const InspectedObject selected{InspectedKind::Station, container.key.index, building};
    Check(!ObjectInspector::IsVisible(game, selected), "interior station is hidden from outside");
    game.Find(1)->position = container.position;
    Check(game.UseStation(container.key), "visible container starts a timed search");
    Advance(game, .5);
    game.Update(.05, {1, 0});
    Advance(game, 2);
    Check(game.Bag().Total() == 26 &&
              game.ContainerContents(container.key).Total() == original.Total(),
          "moving cancels search without granting loot");
    game.Find(1)->position = container.position;
    game.Bag().Add(ItemKind::Supplies, Inventory::Capacity - game.Bag().Total() - 1);
    Check(game.UseStation(container.key), "search accepts partially full inventory");
    Advance(game, 1.6);
    Check(game.Bag().Total() == Inventory::Capacity &&
              game.ContainerContents(container.key).Total() == original.Total() - 1,
          "partial search preserves every uncollected item");
    Check(!game.UseStation(container.key), "full inventory cannot start another search");
    const auto remaining = game.ContainerContents(container.key).Total();
    game.Find(1)->position = {400, 400};
    game.Update(.05);
    game.Find(1)->position = container.position;
    game.Update(.05);
    Check(game.ContainerContents(container.key).Total() == remaining,
          "container remainder survives chunk eviction");
    game.Bag().Consume(ItemKind::Supplies, 30);
    Check(game.UseStation(container.key), "container can be revisited after freeing capacity");
    Advance(game, 1.6);
    Check(game.ContainerContents(container.key).Total() == 0 && !game.UseStation(container.key),
          "fully searched container cannot duplicate rewards");

    auto base = FacilityGame();
    const auto bed = Facility(base, StationKind::Bed);
    base.Find(1)->hp = 50;
    Check(!base.UseStation(bed.key), "unclaimed bed cannot be used as a base facility");
    Check(base.ClaimBase(building), "safe room begins base claim");
    Advance(base, 1);
    base.Update(.05, {1, 0});
    Advance(base, 3);
    Check(!base.IsBase(building) && base.Bag().Count(ItemKind::Supplies) == 20,
          "interrupted claim does not charge supplies");
    Check(base.ClaimBase(building), "claim can restart after interruption");
    Advance(base, 3.2);
    Check(base.IsBase(building) && base.ActiveBase() && base.Bag().Count(ItemKind::Supplies) == 10,
          "completed claim opens a base and consumes ten supplies exactly once");
    Check(base.ClaimBase(building) && base.Bag().Count(ItemKind::Supplies) == 10,
          "already claimed base only changes focus");
    Check(base.TransferBaseItem(ItemKind::Food, 10) == 6 && base.Bag().Count(ItemKind::Food) == 0 &&
              base.Base(building)->storage.Count(ItemKind::Food) == 6,
          "base deposit clamps to carried quantity");
    Check(base.TransferBaseItem(ItemKind::Food, -10) == 6 && base.Bag().Count(ItemKind::Food) == 6,
          "base withdrawal conserves resource totals");
    base.TransferBaseItem(ItemKind::Supplies, 10);
    base.Find(1)->position = {400, 400};
    base.Update(.05);
    Check(base.TransferBaseItem(ItemKind::Supplies, -10) == 0,
          "base storage cannot be accessed remotely");
    base.Find(1)->position = bed.position;
    base.Update(.05);
    Check(base.IsBase(building) && base.Base(building)->storage.Count(ItemKind::Supplies) == 10,
          "claimed base and stored supplies survive eviction");
    base.TransferBaseItem(ItemKind::Supplies, -10);
    Check(base.UseStation(bed.key), "base bed allows rest");
    Advance(base, 5.2);
    Check(base.Find(1)->hp == 75 && base.Bag().Count(ItemKind::Food) == 5,
          "five second rest consumes food and recovers bounded health");
    const auto kitchen = Facility(base, StationKind::Kitchen);
    base.Find(1)->position = kitchen.position;
    Check(base.UseStation(kitchen.key), "claimed kitchen prepares food");
    Advance(base, 3.2);
    Check(base.Bag().Count(ItemKind::Supplies) == 8 && base.Bag().Count(ItemKind::Food) == 6,
          "kitchen exchanges two supplies for one food only after work completes");
    auto* companion = base.Find(2);
    companion->life = LifeState::Conscious;
    companion->hp = 100;
    companion->position = {2, -2};
    Check(base.StationCompanion(1), "companion may stay in the current base");
    base.OrderCompanions(CompanionOrder::Follow);
    Check(base.Find(2)->order == CompanionOrder::AtBase,
          "follow order does not pull base crew away");
    base.Find(1)->position = {80, 80};
    Advance(base, 2);
    Check(base.Find(2)->position.x < 7 && base.Find(2)->position.y < 0,
          "stationed companion stays at base while leader leaves");
    Check(base.RecallCompanion(1) && base.Find(2)->order == CompanionOrder::Follow,
          "explicit recall restores following");
    Advance(base, 3);
    Check(base.Find(2)->position.x > .25 && base.Find(2)->position.x < 5.75 &&
              base.Find(2)->position.y > -5.75 && base.Find(2)->position.y < -.25,
          "closed base walls and doors still block off-screen recalled companions");
    base.Reset();
    Check(!base.ActiveBase() && !base.IsBase(building) &&
              base.ContainerContents(container.key).Total() == original.Total(),
          "new expedition resets base and building search state");

    auto workshop = FacilityGame(4);
    Check(workshop.ClaimBase(building), "workshop can be claimed");
    Advance(workshop, 3.2);
    const auto bench = Facility(workshop, StationKind::Workbench);
    workshop.Find(1)->position = bench.position;
    workshop.Find(1)->hp = 40;
    Check(workshop.UseStation(bench.key), "workbench supports self maintenance");
    Advance(workshop, 3.2);
    Check(workshop.Find(1)->hp == 80 && workshop.Bag().Count(ItemKind::Supplies) == 8 &&
              workshop.Find(1)->profile->experience[ExpeditionProfile::Crafting] > 0,
          "self maintenance consumes supplies and heals after three seconds");
    auto unsafe = FacilityGame();
    unsafe.SpawnRaider({4, -3}, Faction::Frontier);
    Check(!unsafe.ClaimBase(building), "hostile occupant blocks base claim");
}

class EmptyCombatWorld final : public ChunkGenerator
{
public:
    WorldChunk Generate(std::int64_t x, std::int64_t y) const override
    {
        WorldChunk chunk;
        chunk.x = x;
        chunk.y = y;
        return chunk;
    }
};

GameSession CombatFixture()
{
    GameSession game(false, std::make_unique<EmptyCombatWorld>());
    Solo(game);
    game.Find(1)->attackCooldown = 100;
    return game;
}

void VaultLowWallsAndRollEvasion()
{
    auto game = CombatFixture();
    game.Find(1)->position = {1, 1.2};
    Check(game.PlaceStructure({BuildKind::LowWall, {1, 0}}), "low wall available through construction");
    Advance(game, .7, {0, -1});
    Check(game.Controlled()->position.y > .39, "walking cannot cross low walls");
    Check(game.Vault({0, -1}), "vault uses held movement direction at low wall");
    Advance(game, 1.2);
    Check(game.Controlled()->position.y < -2 && !game.Controlled()->Traversing(),
          "vault passes low wall and restores input");

    auto blocked = CombatFixture();
    blocked.Find(1)->position = {1, 1.2};
    Check(blocked.PlaceStructure({BuildKind::LowWall, {1, 0}}), "place barrier");
    blocked.Find(1)->position = {2, -2};
    Check(blocked.PlaceStructure({BuildKind::Wall, {1, -1.2}}), "place landing blocker");
    blocked.Find(1)->position = {1, 1.2};
    Check(!blocked.Vault({0, -1}), "second wall blocks vault landing path");

    auto evade = CombatFixture();
    const int enemy = evade.SpawnEnemy({.3, 0});
    evade.Find(enemy)->attackCooldown = .18;
    Check(evade.Dodge({1, 0}), "active roll");
    Advance(evade, .30);
    Check(evade.Controlled()->hp == 100, "middle of roll evades melee");
    Advance(evade, .55);
    evade.Find(enemy)->position = evade.Controlled()->position;
    evade.Find(enemy)->attackCooldown = 0;
    evade.Update(.01);
    Check(evade.Controlled()->hp < 100, "roll recovery no longer evades hits");
}

void WalkingAndBuildingWindows()
{
    auto walk = CombatFixture();
    walk.Update(.05, {1, 0});
    Check(walk.Controlled()->walking && walk.Controlled()->walkTime > 0,
          "movement advances the walk phase");
    const double phase = walk.Controlled()->walkTime;
    walk.Update(.05);
    Check(!walk.Controlled()->walking && walk.Controlled()->walkTime == phase,
          "standing still does not play the walk loop");

    class WindowWorld final : public ChunkGenerator
    {
    public:
        explicit WindowWorld(float angle, int prefab = 0) : angle(angle), prefab(prefab) {}

        WorldChunk Generate(std::int64_t x, std::int64_t y) const override
        {
            WorldChunk chunk;
            chunk.x = x;
            chunk.y = y;
            if (x == 0 && y == 0)
            {
                chunk.prefabs.push_back({prefab, {0, 0}, angle});
            }
            return chunk;
        }

    private:
        float angle;
        int prefab;
    };

    const ResourceKey key{0, 0, 0};
    for (float angle : {0.f, 1.57079633f})
    {
        GameSession windows(false, std::make_unique<WindowWorld>(angle));
        Solo(windows);
        const WorldPrefab building{0, {0, 0}, angle};
        const WorldPosition inward{std::cos(angle), std::sin(angle)};
        const auto outside = BuildingGeometry::ToWorld(building, {-.5, -1});
        const auto* actor = windows.Controlled();
        windows.Find(1)->position = outside;
        Advance(windows, .4, inward);
        Check(!actor->walking && !windows.BuildingInteriorVisible(key),
              "walking stays blocked by the sill without running in place");
        Check(windows.Vault(inward), "the authored opening is traversable from outside");
        Advance(windows, 1.3);
        Check(windows.BuildingInteriorVisible(key) && !windows.DoorOpen(key),
              "vault reveals the rotated interior without opening its door");
        Advance(windows, .4);
        windows.Find(1)->position = BuildingGeometry::ToWorld(building, {.5, -1});
        Check(windows.Vault({-inward.x, -inward.y}), "window is traversable from inside");
        Advance(windows, 1.3);
        Check(!windows.BuildingInteriorVisible(key), "window exit restores the exterior");
        Advance(windows, .4);
        windows.Find(1)->position = BuildingGeometry::ToWorld(building, {-.5, -1.47});
        Check(!windows.Vault(inward), "body radius blocks a vault clipping the window jamb");
    }
    GameSession boarded(false, std::make_unique<WindowWorld>(0.f, 14));
    Solo(boarded);
    boarded.Find(1)->position = {3, -4.5};
    Check(!boarded.Vault({0, 1}), "boarded window stays closed");
}

void ActionExperienceAndStats()
{
    using namespace ExpeditionProfile;
    using namespace ProgressionTuning;
    for (int passion = 0; passion < 3; ++passion)
    {
        auto game = CombatFixture();
        auto* actor = game.Find(1);
        actor->profile->passions[Shooting] = passion;
        actor->attackCooldown = 0;
        const int enemy = game.SpawnEnemy({4, 0});
        game.Find(enemy)->attackCooldown = 100;
        game.Update(.01);
        Check(actor->profile->experience[Shooting] == ShotXp * PassionMultiplier[passion] &&
                  game.Find(enemy)->hp == 55,
              "unlanded real shot awards base, +25%, or +50% experience");
        actor->profile->experience[Shooting] = actor->profile->NextLevelXp(Shooting) - ShotXp;
        actor->attackCooldown = 0;
        game.Update(.01);
        Check(actor->SkillLevels(Shooting) == 1 &&
                  game.Projectiles().back().damage == BaseRangedDamage,
              "leveling shot keeps the damage captured on launch");
        actor->attackCooldown = 0;
        game.Update(.01);
        Check(game.Projectiles().back().damage == BaseRangedDamage + RangedDamagePerLevel,
              "later shots use the leveled damage");
        Check(actor->profile->experience[Melee] == 0, "shots never train melee");
    }

    auto melee = CombatFixture();
    auto* actor = melee.Find(1);
    actor->attackCooldown = 0;
    actor->hp = 80;
    actor->profile->experience[Melee] = actor->profile->NextLevelXp(Melee) - MeleeXp;
    const int enemy = melee.SpawnEnemy({1, 0});
    melee.Find(enemy)->attackCooldown = 100;
    Check(melee.ToggleCombatWeapon(), "player can choose melee training");
    melee.Update(.01);
    Check(actor->SkillLevels(Melee) == 1 && actor->maximumHp == 100 + MeleeHpPerLevel &&
              actor->hp == 80 + MeleeHpPerLevel && melee.Projectiles().empty(),
          "successful melee grants max HP without removing existing damage");
    actor->attackCooldown = 0;
    melee.Update(.01);
    Check(melee.Find(enemy)->hp == 55 - BaseMeleeDamage * 2 - MeleeDamagePerLevel,
          "melee growth increases subsequent hits");
    actor->profile->experience[Labor] = actor->profile->NextLevelXp(Labor) - BuildXp;
    Check(melee.PlaceStructure({BuildKind::Floor, {1, 2}}) && actor->SkillLevels(Labor) == 1 &&
              actor->maximumHp == 100 + MeleeHpPerLevel + LaborHpPerLevel,
          "construction grows labor and stacks its max HP bonus");

    auto research = FacilityGame();
    const ResourceKey building{0, 0, 0};
    const auto& floor = BlenderCollision::Interiors[0];
    research.Find(1)->position = {(floor.minX + floor.maxX) * .5, (floor.minY + floor.maxY) * .5};
    auto& scholar = *research.Find(1)->profile;
    scholar.experience[Research] = scholar.NextLevelXp(Research) - SurveyXp;
    Check(research.SearchBuilding(building), "survey starts from the facility interaction");
    Advance(research, 1.7);
    Check(scholar.levels[Research] == 1 && research.BuildingLoot(building),
          "completed first survey grants research experience");
    const double xp = scholar.experience[Research];
    research.SearchBuilding(building);
    Advance(research, 1.7);
    Check(scholar.experience[Research] == xp, "revisiting a surveyed cache cannot farm research XP");

    class AnimalWorld final : public ChunkGenerator
    {
    public:
        WorldChunk Generate(std::int64_t x, std::int64_t y) const override
        {
            WorldChunk chunk;
            chunk.x = x;
            chunk.y = y;
            if (x == 0 && y == 0)
            {
                chunk.prefabs.push_back({FaunaCatalog::Prefab(0, 0), {1, 0}});
            }
            return chunk;
        }
    };
    GameSession animals(false, std::make_unique<AnimalWorld>());
    Solo(animals);
    auto& handler = *animals.Find(1)->profile;
    handler.experience[Animals] = handler.NextLevelXp(Animals) - FeedAnimalXp;
    Check(animals.FindNearbyInteraction().kind == NearbyInteractionKind::Animal &&
              animals.InteractNearby(), "E starts animal feeding");
    Advance(animals, 1.3);
    Check(handler.levels[Animals] == 1 && animals.AnimalTrust(building) == AnimalTrustPerFood &&
              animals.Bag().Count(ItemKind::Food) == 5,
          "completed feeding spends one ration and grows handling");
    Check(animals.FeedAnimal(building), "feed again after leveling");
    Advance(animals, 1.3);
    Check(animals.AnimalTrust(building) == 2 * AnimalTrustPerFood + AnimalTrustPerLevel,
          "handling level increases trust earned per ration");
}

void RotatedBuildingCutaway()
{
    using namespace BuildingCutaway;
    const unsigned sides[] = {West, East, North, South};
    const WorldPosition normals[] = {{-1,0},{1,0},{0,-1},{0,1}};
    for (int turn = 0; turn < 8; ++turn)
    {
        const double angle = turn * 3.141592653589793 / 4;
        Check(Hidden(Roof, angle) && !Hidden(Furniture, angle), "roof hides and furniture remains inside");
        for (int side = 0; side < 4; ++side)
        {
            WorldPrefab prefab; prefab.angle = angle;
            const auto normal = BuildingGeometry::ToWorld(prefab, normals[side]);
            Check(Hidden(sides[side], angle) == (normal.x + normal.y > .0001),
                  "rotated camera-facing wall is removed while rear wall remains");
        }
        Check(Hidden(Door | South, angle) == Hidden(South, angle), "door follows its wall cutaway");
    }
}

void CorpseCleanupAndSecondaryInteraction()
{
    auto looted = CombatFixture();
    const int id = looted.SpawnEnemy({.5, 0});
    looted.Find(id)->Damage(100);
    looted.Update(0);
    Check(looted.LootCorpse(id), "begin full corpse search");
    Advance(looted, 1.2);
    Check(looted.FindCorpse(id) && looted.FindCorpse(id)->cleanupRemaining > 29,
          "full search starts thirty-second cleanup");
    looted.Find(1)->position = {200, -200};
    Advance(looted, 29);
    Check(looted.FindCorpse(id), "corpse remains until cleanup deadline even off-screen");
    Advance(looted, 1.2);
    Check(!looted.FindCorpse(id), "looted corpse expires off-screen");
    looted.Update(0);
    Check(!looted.FindCorpse(id), "expired corpse never respawns from dead actor");

    auto partial = CombatFixture();
    partial.Bag().Add(ItemKind::Supplies, 1000);
    partial.Bag().Consume(ItemKind::Supplies, 1);
    const int remaining = partial.SpawnEnemy({.5, 0});
    partial.Find(remaining)->Damage(100); partial.Update(0);
    Check(partial.LootCorpse(remaining), "begin partial search");
    Advance(partial, 62);
    Check(partial.FindCorpse(remaining) && partial.FindCorpse(remaining)->loot.Total() == 2 &&
          partial.FindCorpse(remaining)->cleanupRemaining < 0,
          "partial search preserves remaining loot without starting cleanup");

    auto bleed = CombatFixture();
    const int victim = bleed.SpawnEnemy({.5, 0}, CreatureKind::Humanoid);
    bleed.Find(victim)->Damage(100); bleed.Find(victim)->bleedRemaining = .1;
    Advance(bleed, .2);
    Check(bleed.FindCorpse(victim) && bleed.FindCorpse(victim)->cleanupRemaining > 59,
          "bleedout creates lootable corpse with sixty-second lifetime");
    Advance(bleed, 59);
    Check(bleed.FindCorpse(victim), "bleedout corpse remains before deadline");
    Advance(bleed, 1.2);
    Check(!bleed.FindCorpse(victim), "bleedout corpse expires even when unsearched");

    GameSession social(false, std::make_unique<EmptyCombatWorld>());
    social.Find(3)->life = LifeState::Dead; social.Find(2)->position = {1,0};
    social.Find(2)->affinity = 20;
    const int food = social.Bag().Count(ItemKind::Food);
    Check(social.SecondaryInteractNearby(), "secondary interaction gives food to nearby companion");
    Advance(social, 1);
    Check(social.Find(2)->affinity == 40 && social.Bag().Count(ItemKind::Food) == food - 1,
          "secondary gift consumes one food and grants affinity");
    social.Find(2)->Damage(100);
    Check(!social.SecondaryInteractNearby(), "secondary interaction cannot execute a downed ally");
    auto choice = CombatFixture();
    const int hostile = choice.SpawnEnemy({.5,0}, CreatureKind::Humanoid);
    choice.Find(hostile)->Damage(100);
    Check(choice.SecondaryInteractNearby(), "secondary interaction chooses execution of downed hostile");
    Advance(choice, 1.2);
    Check(choice.FindCorpse(hostile), "explicit secondary execution leaves a lootable corpse");
}

void RaidersAndReputation()
{
    auto game = CombatFixture();
    const int gunner = game.SpawnRaider({6, 0}, Faction::Salvagers);
    game.Update(.01);
    Check(game.Projectiles().size() == 1 && game.Projectiles()[0].owner == gunner &&
              game.Projectiles()[0].allegiance == Allegiance::Enemy,
          "armed raider fires an enemy projectile outside melee range");
    Check(game.Find(1)->hp == 100 && game.Find(gunner)->animation == CharacterAction::Fire,
          "enemy fire is animated and damage waits for bullet travel");
    Check(game.Find(gunner)->position.x > 5.9,
          "gunner stops at ranged firing distance rather than charging into melee");
    Advance(game, .4);
    Check(game.Find(1)->hp == 81, "enemy projectile damages a conscious player once");
    Check(game.Find(gunner)->hp == 55, "gunner does not hit itself");
    Advance(game, .8);
    Check(game.Find(gunner)->position.x > 4.5 && game.Find(1)->hp >= 62,
          "ranged stance and attack cooldown persist");

    auto shield = CombatFixture();
    shield.SpawnRaider({6, 0}, Faction::Frontier);
    const int ally = shield.SpawnRaider({3, 0}, Faction::Frontier);
    shield.Find(ally)->attackCooldown = 100;
    Advance(shield, .4);
    Check(shield.Find(ally)->hp == 55 && shield.Find(1)->hp == 81,
          "enemy rounds pass allies without friendly fire");
    auto evasion = CombatFixture();
    evasion.SpawnRaider({6, 0}, Faction::Frontier);
    evasion.Update(.01);
    evasion.Find(1)->position = {0, 3};
    Advance(evasion, .5);
    Check(evasion.Find(1)->hp == 100 && evasion.Projectiles().empty(),
          "enemy bullet is dodgeable and expires without homing");

    auto wall = NavigationGame();
    Solo(wall);
    wall.Find(1)->position = {1, -1};
    wall.Find(1)->attackCooldown = 100;
    wall.SpawnRaider({1, 1}, Faction::DeepClan);
    wall.Update(.01);
    Check(wall.Projectiles().empty(), "wall blocks raider target acquisition");
    auto door = NavigationGame();
    Solo(door);
    door.Find(1)->position = {3, -1.2};
    door.Find(1)->attackCooldown = 100;
    door.SpawnRaider({3, 3}, Faction::FrostNomads);
    door.Update(.01);
    Check(!door.Projectiles().empty(), "raider fires through an open doorway");
    Check(door.ToggleDoor({0, 0, 0}), "door can close in front of a travelling hostile bullet");
    Advance(door, .3);
    Check(door.Find(1)->hp == 100 && door.Projectiles().empty(),
          "closed door intercepts hostile rounds already in flight");

    auto identities = CombatFixture();
    std::array<bool, Factions::LineageCount> seen{};
    for (int i = 0; i < 16; ++i)
    {
        const int id = identities.SpawnEnemy({20, 20}, CreatureKind::Humanoid);
        const auto* raider = identities.Find(id);
        Check(raider->faction == static_cast<Faction>(i % 4),
              "raider faction rotation is balanced");
        const int race = raider->profile->lineage;
        const auto& pool = Factions::All[int(raider->faction)].lineages;
        Check((race == pool[0] || race == pool[1]) && raider->appearance / 16 == race &&
                  raider->visualPrefab == -1 && raider->rangedWeapon,
              "faction spawn uses its lineage pool and matching animated appearance");
        seen[race] = true;
    }
    Check(std::all_of(seen.begin(),
                      seen.end(),
                      [](bool value)
                      {
                          return value;
                      }),
          "raider waves can represent all eight lineages");
    Check(identities.SpawnRaider({}, Faction::None) == -1, "invalid factions do not spawn");

    auto aid = CombatFixture();
    const int patient = aid.SpawnRaider({1, 0}, Faction::Salvagers);
    aid.Find(patient)->Damage(100);
    const int lineage = aid.Find(patient)->profile->lineage;
    const auto originalFaction = aid.Find(patient)->faction;
    Check(aid.RescueCharacter(patient) && aid.LineageReputation(lineage) == 0,
          "request alone gives no reputation");
    Advance(aid, 2.6);
    Check(aid.LineageReputation(lineage) == 10 && aid.Find(patient)->Conscious() &&
              aid.Find(patient)->allegiance == Allegiance::Neutral &&
              aid.Find(patient)->faction == originalFaction && !aid.Find(patient)->downedByParty,
          "completed rescue raises the victim lineage reputation and preserves origin");
    aid.Find(patient)->Damage(20);
    Check(aid.RescueCharacter(patient), "conscious injured humanoid accepts treatment");
    Advance(aid, 3.6);
    Check(aid.LineageReputation(lineage) == 13,
          "completed conscious treatment gives separate reward");
    aid.Find(patient)->Damage(100);
    Check(aid.RescueCharacter(patient), "same patient can be rescued again");
    Advance(aid, 3.6);
    Check(aid.LineageReputation(lineage) == 13, "repeat rescue cannot farm reputation");
    aid.Find(patient)->Damage(20);
    aid.RescueCharacter(patient);
    Advance(aid, 3.6);
    Check(aid.LineageReputation(lineage) == 13, "repeat treatment cannot farm reputation");
    for (int i = 0; i < Factions::LineageCount; ++i)
    {
        Check(aid.LineageReputation(i) == (i == lineage ? 13 : 0),
              "medical aid affects only the patient's lineage");
    }
    aid.Find(patient)->Damage(100);
    Check(aid.ExecuteCharacter(patient), "rescued neutral can be explicitly executed");
    Advance(aid, 1.1);
    Check(aid.LineageReputation(lineage) == -7 && aid.FindCorpse(patient),
          "execution applies a single kill penalty");
    Advance(aid, 2);
    Check(aid.LineageReputation(lineage) == -7, "corpse updates do not repeat penalties");

    auto bleed = CombatFixture();
    const int victim = bleed.SpawnRaider({1, 0}, Faction::DeepClan);
    bleed.Find(victim)->attackCooldown = 100;
    bleed.Find(victim)->hp = 1;
    bleed.Find(1)->attackCooldown = 0;
    Advance(bleed, .1);
    Check(bleed.Find(victim)->life == LifeState::Downed && bleed.Find(victim)->downedByParty,
          "combat downing records responsibility for subsequent bleeding");
    bleed.Find(victim)->bleedRemaining = .01;
    const int victimRace = bleed.Find(victim)->profile->lineage;
    bleed.Update(.05);
    Check(bleed.LineageReputation(victimRace) == -20,
          "party-caused bleeding death reduces lineage reputation");

    auto noAid = CombatFixture();
    noAid.Bag().Consume(ItemKind::Supplies, 20);
    const int abandoned = noAid.SpawnRaider({1, 0}, Faction::Frontier);
    noAid.Find(abandoned)->Damage(100);
    noAid.RescueCharacter(abandoned);
    Advance(noAid, 2.6);
    Check(noAid.LineageReputation(noAid.Find(abandoned)->profile->lineage) == 0,
          "free bandaging without recovery gives no reputation reward");
    noAid.Find(abandoned)->bleedRemaining = .01;
    noAid.Update(.05);
    Check(noAid.LineageReputation(noAid.Find(abandoned)->profile->lineage) == 0,
          "unattributed death does not blame the player");
    auto limits = CombatFixture();
    limits.Bag().Add(ItemKind::Supplies, 100);
    for (int i = 0; i < 12; ++i)
    {
        const int id = limits.SpawnRaider({1, 0}, Faction::Frontier);
        limits.Find(id)->profile->lineage = 0;
        limits.Find(id)->Damage(100);
        limits.RescueCharacter(id);
        Advance(limits, 3.6);
    }
    Check(limits.LineageReputation(0) == 100, "aid reputation has an upper bound");
    for (int i = 0; i < 12; ++i)
    {
        const int id = limits.SpawnRaider({1, 0}, Faction::Frontier);
        limits.Find(id)->profile->lineage = 0;
        limits.Find(id)->Damage(100);
        limits.ExecuteCharacter(id);
        Advance(limits, 1.1);
    }
    Check(limits.LineageReputation(0) == -100, "kill penalties have a lower bound");
    Check(limits.LineageReputation(-1) == 0 && limits.LineageReputation(8) == 0,
          "invalid lineage queries are safe");
    Character recovered;
    recovered.Damage(100);
    recovered.downedByParty = true;
    recovered.Recover(40);
    Check(!recovered.downedByParty, "successful recovery clears prior downing responsibility");
    aid.Reset();
    for (int i = 0; i < Factions::LineageCount; ++i)
    {
        Check(aid.LineageReputation(i) == 0, "new expedition resets all lineage standings");
    }
}

void CombatIndicatorLifecycle()
{
    auto game = CombatFixture();
    auto* actor = game.Find(1);
    Check(!actor->InCombat(), "idle character does not display an attack range");
    actor->attackCooldown = 0;
    const int enemy = game.SpawnEnemy({4, 0});
    game.Update(.01);
    Check(actor->InCombat(), "automatic fire enters combat");
    game.Find(enemy)->Damage(100);
    Advance(game, 3.1);
    Check(!actor->InCombat(), "combat display ends after the last exchange");
    actor->Damage(1);
    Check(actor->InCombat(), "incoming damage enters combat");
    actor->Damage(1000);
    Check(!actor->InCombat(), "downed characters never display an attack range");
    actor->Tick(3.1);
    actor->Recover(100);
    Check(!actor->InCombat(), "recovery does not resurrect an expired combat display");
    game.Reset();
    Check(!game.Find(1)->InCombat(), "reset clears combat state");
}

void NearbyInteractionTargets()
{
    using Kind = NearbyInteractionKind;
    auto empty = CombatFixture();
    Check(empty.FindNearbyInteraction().kind == Kind::None && !empty.InteractNearby(),
          "empty surroundings have no interaction hint");

    GameSession social(false, std::make_unique<EmptyCombatWorld>());
    social.Find(3)->life = LifeState::Dead;
    social.Find(2)->position = {1.5, 0};
    social.Find(2)->affinity = 20;
    social.Find(2)->controlUnlocked = false;
    auto target = social.FindNearbyInteraction();
    Check(target.kind == Kind::Companion && target.id == 2,
          "nearby companion offers conversation without inspecting first");
    Check(social.InteractNearby(), "proximity E dispatches to displayed companion");
    Advance(social, 1);
    Check(social.Find(2)->affinity == 30 &&
              social.Find(1)->profile->experience[ExpeditionProfile::Social] > 0,
          "conversation recipient gains affinity and speaker trains social");
    social.Find(2)->position = {20, 20};
    Check(social.FindNearbyInteraction().kind == Kind::None, "hint disappears outside proximity");

    class ResourceWorld final : public ChunkGenerator
    {
    public:
        WorldChunk Generate(std::int64_t x, std::int64_t y) const override
        {
            WorldChunk chunk;
            chunk.x = x;
            chunk.y = y;
            if (x == 0 && y == 0)
            {
                chunk.props.push_back({{1.8, 0}, PropKind::Tree});
            }
            return chunk;
        }
    };

    GameSession resource(false, std::make_unique<ResourceWorld>());
    resource.Find(2)->position = {.5, 0};
    resource.Find(3)->life = LifeState::Dead;
    target = resource.FindNearbyInteraction();
    Check(target.kind == Kind::Resource,
          "nearby harvestable target takes priority over idle follower");
    const auto key = target.resource;
    Check(resource.InteractNearby(), "E starts displayed resource harvest");
    Advance(resource, 5);
    Check(resource.ResourceHealth(key) == 0 &&
              resource.FindNearbyInteraction().kind != Kind::Resource,
          "depleted resource stops offering interaction");

    GameSession rescue(false, std::make_unique<ResourceWorld>());
    rescue.Find(2)->life = LifeState::Dead;
    rescue.Find(3)->position = {1.5, 0};
    rescue.Find(3)->discovered = true;
    target = rescue.FindNearbyInteraction();
    Check(target.kind == Kind::Patient && target.id == 3,
          "nearby casualty has priority over resource");
    Check(rescue.InteractNearby() && rescue.Find(1)->patient == 3,
          "displayed rescue starts without an inspector selection");
    rescue.Find(1)->Damage(1000);
    Check(rescue.FindNearbyInteraction().kind == Kind::None,
          "unconscious controlled character has no prompt");

    auto corpse = CombatFixture();
    const int dead = corpse.SpawnEnemy({1.5, 0});
    corpse.Find(dead)->Damage(100);
    corpse.Update(0);
    target = corpse.FindNearbyInteraction();
    Check(target.kind == Kind::Corpse && target.id == dead,
          "corpse with remaining loot offers search");
    const int supplies = corpse.Bag().Count(ItemKind::Supplies);
    Check(corpse.InteractNearby(), "E starts displayed corpse search");
    Advance(corpse, 1);
    Check(corpse.Bag().Count(ItemKind::Supplies) > supplies &&
              corpse.FindNearbyInteraction().kind == Kind::None,
          "search completes and empty corpse no longer offers interaction");

    auto facility = FacilityGame();
    const auto container = Facility(facility, StationKind::Container);
    facility.Find(1)->position = container.position;
    target = facility.FindNearbyInteraction();
    Check(target.kind == Kind::Station && target.station.index == container.key.index,
          "visible nearby container offers a station hint without inspection");
    const int contents = facility.ContainerContents(container.key).Total();
    Check(facility.InteractNearby(), "E starts the displayed station operation");
    Advance(facility, 1.6);
    Check(facility.ContainerContents(container.key).Total() < contents,
          "nearby container search transfers its finite contents");

    GameSession door(false);
    Solo(door);
    door.Find(1)->position = {-3, .5};
    target = door.FindNearbyInteraction();
    Check(target.kind == Kind::Door, "nearby door keeps priority over other targets");
    const bool wasOpen = door.DoorOpen(target.resource);
    Check(door.InteractNearby() && door.DoorOpen(target.resource) != wasOpen,
          "E toggles the same door that is displayed");

    GameSession hidden(false);
    Solo(hidden);
    hidden.Find(1)->position = {-5, -.3};
    const int patient = hidden.SpawnEnemy({-5, -1.5}, CreatureKind::Humanoid);
    hidden.Find(patient)->Damage(100);
    const auto hint = hidden.FindNearbyInteraction();
    Check(hint.kind != Kind::Patient || hint.id != patient,
          "closed building wall hides nearby patient interaction");
}

class EmptyFieldGenerator final : public ChunkGenerator
{
public:
    WorldChunk Generate(std::int64_t x, std::int64_t y) const override
    {
        WorldChunk chunk;
        chunk.x = x;
        chunk.y = y;
        return chunk;
    }
};

void FieldCommandWorkflows()
{
    const ResourceKey building{0, 0, 0};
    GameSession search(false, std::make_unique<NavigationTestGenerator>());
    Solo(search);
    search.Find(1)->position = {3, 1};
    Check(!search.SearchBuilding(building), "a closed building keeps its cache inaccessible");
    Check(search.ToggleDoor(building) && search.SearchBuilding(building),
          "opening the door permits a facility search");
    Advance(search, 3);
    Check(search.AtBuildingCache(building) && search.BuildingLoot(building) &&
              search.BuildingLoot(building)->Total() > 0,
          "the search walks to the cache and reveals inventory");
    const auto supply = search.BuildingLoot(building)->Count(ItemKind::Supplies);
    search.Bag().Add(ItemKind::Food, Inventory::Capacity - search.Bag().Total() - 1);
    Check(search.TakeBuildingLoot(building, ItemKind::Supplies) == 1 &&
              search.BuildingLoot(building)->Count(ItemKind::Supplies) == supply - 1,
          "partial recovery leaves overflow in the cache");
    search.Find(1)->position = {96, 96};
    search.Update(.05);
    Check(search.TakeBuildingLoot(building, ItemKind::Supplies) == 0,
          "cache cannot be looted remotely");
    search.Find(1)->position = {3, -3};
    search.Update(.05);
    Check(search.SearchBuilding(building), "a searched cache can be reopened");
    Advance(search, 2);
    Check(search.BuildingLoot(building)->Count(ItemKind::Supplies) == supply - 1,
          "searching again after chunk unload does not refill the cache");

    GameSession site(false, std::make_unique<EmptyFieldGenerator>());
    Solo(site);
    site.Find(1)->position = {1, 1.1};
    const auto floor = PlacedStructure::At(BuildKind::Floor, {1.2, 1.3}, false);
    const auto door = PlacedStructure::At(BuildKind::Door, {1.2, 0}, false);
    const auto wall = PlacedStructure::At(BuildKind::Wall, {3.4, 0}, false);
    Check(site.PlaceStructure(floor) && site.PlaceStructure(door) && site.PlaceStructure(wall),
          "floor, door and adjacent wall can form part of a room");
    const auto afterBuild = site.Bag().Count(ItemKind::Supplies);
    Check(afterBuild == 8 && !site.PlaceStructure(wall) &&
              site.Bag().Count(ItemKind::Supplies) == afterBuild,
          "completed structures cost materials and overlapping placement does not");
    Advance(site, .45, {0, -1});
    Check(site.Controlled()->position.y > .1, "a built closed door stops movement");
    Check(site.NearbyBuiltDoor() == 1 && site.ToggleBuiltDoor(1),
          "the installed door can be opened");
    Advance(site, .45, {0, -1});
    Check(site.Controlled()->position.y < -.3, "open installed door allows passage");

    GameSession aid(false, std::make_unique<EmptyFieldGenerator>());
    Solo(aid);
    auto* medic = aid.Find(1);
    medic->Damage(25, BodyPart::Leg);
    const auto index = static_cast<int>(BodyPart::Leg);
    Check(aid.BandageCharacter(1, BodyPart::Leg), "the player can bandage their own injured limb");
    Advance(aid, .4);
    aid.Update(.05, {1, 0});
    Advance(aid, 1.3);
    Check(!medic->wounds[index].bandaged && aid.Bag().Count(ItemKind::Supplies) == 20,
          "movement interrupts bandaging before material is consumed");
    Check(aid.BandageCharacter(1, BodyPart::Leg), "the injured limb can be treated again");
    Advance(aid, 1.3);
    Check(medic->wounds[index].bandaged && aid.Bag().Count(ItemKind::Supplies) == 19 &&
              !aid.BandageCharacter(1, BodyPart::Leg),
          "the bandage is applied once and updates the wound state");

    GameSession patrol(false, std::make_unique<EmptyFieldGenerator>());
    Solo(patrol);
    Check(!patrol.OrderMove({2, 0}), "a tactical order requires drafting");
    Check(patrol.SetDrafted(true) && patrol.OrderMove({2, 0}), "drafting enables point orders");
    Advance(patrol, .75);
    Check(patrol.Controlled()->position.x > 1.6 && !patrol.Controlled()->moveOrder,
          "the drafted actor reaches the commanded point");
    patrol.ToggleFireAtWill();
    const int near = patrol.SpawnEnemy({3.7, 1.8});
    const int far = patrol.SpawnEnemy({5.8, -.6});
    patrol.Update(.01);
    Check(patrol.Projectiles().empty(), "hold fire suppresses automatic acquisition");
    Check(patrol.OrderAttack(far), "a visible hostile can be marked for focused fire");
    patrol.Update(.01);
    Check(!patrol.Projectiles().empty() && patrol.Controlled()->focusTarget == far &&
              patrol.Projectiles().back().direction.y < 0 && patrol.Find(near)->hp == 55,
          "the explicit target overrides the closer hostile and hold fire");
    patrol.StopOrder();
    Check(patrol.Controlled()->focusTarget == -1, "stop clears the active tactical target");
}

void IntegratedNearbyDoorsAndCaches()
{
    GameSession built(false, std::make_unique<EmptyFieldGenerator>());
    Solo(built);
    built.Find(1)->position = {1, 1.5};
    Check(built.PlaceStructure({BuildKind::Door, {1, 0}}), "integrated constructed door fixture");
    const auto target = built.FindNearbyInteraction();
    Check(target.kind == NearbyInteractionKind::BuiltDoor && target.id == 0,
          "constructed door participates in contextual key hints");
    Check(built.InteractNearby() && built.Structures()[0].open,
          "contextual E toggles constructed door rather than unrelated work");

    auto cache = FacilityGame();
    const ResourceKey key{0, 0, 0};
    const auto& bounds = BlenderCollision::Interiors[0];
    cache.Find(1)->position = {(bounds.minX + bounds.maxX) * .5, (bounds.minY + bounds.maxY) * .5};
    Check(cache.FindNearbyInteraction().kind == NearbyInteractionKind::BuildingCache,
          "building supply cache participates in contextual key hints");
    Check(cache.InteractNearby(), "contextual E starts supply cache search");
    Advance(cache, 1.7);
    Check(cache.BuildingLoot(key) && cache.BuildingLoot(key)->Total() > 0,
          "contextual search discovers finite supply cache");
    const int before = cache.Bag().Total();
    Check(cache.InteractNearby() && cache.Bag().Total() > before,
          "contextual E retrieves discovered cache contents");
}

int main(int argc, char** argv)
{
    if (argc == 2 && std::strcmp(argv[1], "--door-benchmark") == 0)
    {
        ClosedDoorBenchmark();
        return 0;
    }
    VaultLowWallsAndRollEvasion();
    WalkingAndBuildingWindows();
    ActionExperienceAndStats();
    RotatedBuildingCutaway();
    CorpseCleanupAndSecondaryInteraction();
    IntegratedNearbyDoorsAndCaches();
    BuildingSearchAndBases();
    FieldCommandWorkflows();

    if (argc == 2 && std::strcmp(argv[1], "--ui-state") == 0)
    {
        NearbyInteractionTargets();
        CombatIndicatorLifecycle();
        TenSlotsAndSocialActions();
        std::cout << "PASS: ten slots, social interactions, combat indicator lifecycle\n";
        return 0;
    }
    NearbyInteractionTargets();
    CombatIndicatorLifecycle();
    RaidersAndReputation();
    ClosedDoorDoesNotRepeatUnreachableSearch();
    AuthoredAnimationsAndTraversal();
    NavigationWorkIsSpreadAcrossUpdates();
    ClosedDoorsAndInteriorVisibility();
    DoorsBlockProjectilesAndInvalidateRoutes();
    PathsAndLineIntersections();
    CompanionsAndEnemiesUseDoors();
    UnreachableWorkAndReplanning();
    WallsBlockAttacksAndProjectiles();
    MovementCollisions();
    TreatmentAfterRescueStopsMoving();
    TenSlotsAndSocialActions();
    InterruptedConversationAllowsRescue();
    TravellingProjectiles();
    DownedChoiceAndCorpses();
    ObjectPicking();
    HealthAndInventory();
    ExpeditionProfilePersists();
    SwitchingAndOrders();
    RescueAndUnlock();
    SuccessionAndObservation();
    ResourcePersistenceAndLoot();
    CombatAndHealingCosts();
    AssistedWorkAndSimultaneousLoot();
    std::cout
        << "PASS: integrated contextual doors/caches, construction, wounds/bandages, tactical "
           "orders, building search, finite containers, bases/storage, rest/maintenance/cooking, "
           "off-screen base collision and crew orders, ranged raiders, faction lineages, hostile "
           "projectile collisions, reputation "
           "events/caps, "
           "authored skeletal tracks, collision-safe roll/vault, timed mining impacts, "
           "closed-door search rejection/budget, interior concealment, manual doors, "
           "occupied doorway safety, door "
           "persistence/projectiles, "
           "pathfinding, doorway pursuit, unreachable task cancellation/replanning, "
           "wall targeting/projectile blocking, movement collisions, doors/sliding, resource "
           "removal, party pass-through, "
           "post-rescue treatment, ten slots, combat display lifecycle, social "
           "cooldowns/cancellation, travelling bullets, "
           "character states, expedition profile, "
           "switching/orders, rescue/recruitment, affinity, succession, "
           "observation/game-over, combat, mining persistence, auto/partial loot, inventory\n";
}
