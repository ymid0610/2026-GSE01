#include "../SimpleGame/GameSession.h"
#include "../SimpleGame/ObjectInspector.h"
#include "../SimpleGame/WorldCollision.h"
#include "../SimpleGame/BlenderCollisionData.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

void Check(bool value, const char* message)
{
    if (!value)
    {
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
              simultaneous.Bag().Count(ItemKind::Supplies) == 20 &&
              simultaneous.FindCorpse(id) && simultaneous.FindCorpse(id)->loot.Total() == 3,
          "simultaneous lethal hits create one corpse without automatic loot");
}

void DownedChoiceAndCorpses()
{
    Character beast;
    beast.kind = CreatureKind::Monster; beast.Damage(100);
    Check(beast.life == LifeState::Dead && !beast.Recover(40), "monster dies directly without downed state");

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
    Check(mercy.Find(spared)->Conscious() && mercy.Find(spared)->allegiance == Allegiance::Neutral &&
              mercy.Find(spared)->slot == -1 && !mercy.FindCorpse(spared),
          "saved hostile becomes neutral instead of automatically joining or being shot again");

    GameSession monster(false); Solo(monster);
    monster.Find(1)->Damage(100);
    monster.SpawnEnemy({.1, 0});
    monster.Update(.05);
    Check(monster.Find(1)->life == LifeState::Downed && monster.Find(1)->bleedRemaining > 29.9,
          "monsters neither chase nor automatically finish unconscious party members");

    GameSession execute(false); Solo(execute);
    const int victim = execute.SpawnEnemy({.5, 0}, CreatureKind::Humanoid);
    execute.Find(victim)->Damage(100);
    Check(execute.ExecuteCharacter(victim), "explicit execution choice");
    Advance(execute, 1.2);
    Check(execute.FindCorpse(victim) && execute.FindCorpse(victim)->loot.Total() == 5 &&
              execute.Bag().Count(ItemKind::Supplies) == 20, "execution leaves corpse with owned loot");
    Check(execute.FindCorpse(victim)->appearance == 51 && execute.FindCorpse(victim)->visualPrefab == 40,
          "corpse keeps the same Blender appearance/prefab as its living actor");
    Check(execute.LootCorpse(victim), "request corpse search");
    Advance(execute, 1.2);
    Check(execute.Bag().Count(ItemKind::Food) == 7 && execute.Bag().Count(ItemKind::Supplies) == 24 &&
              execute.FindCorpse(victim)->loot.Total() == 0, "search transfers items exactly once");
    Check(!execute.LootCorpse(victim), "empty corpse cannot grant duplicate loot");
    execute.Find(1)->position = {200, -200}; execute.Update(.05);
    Check(execute.FindCorpse(victim) && execute.FindCorpse(victim)->loot.Total() == 0,
          "looted corpse remains after leaving the chunk");

    GameSession full(false); Solo(full);
    full.Bag().Add(ItemKind::Supplies, 1000);
    const int dead = full.SpawnEnemy({.5, 0});
    full.Find(dead)->Damage(100); full.Update(.05);
    Check(!full.LootCorpse(dead) && full.FindCorpse(dead)->loot.Total() == 3, "full bag leaves corpse inventory intact");
    full.Bag().Consume(ItemKind::Supplies, 2);
    Check(full.LootCorpse(dead), "search after freeing space");
    Advance(full, 1.2);
    Check(full.Bag().Total() == Inventory::Capacity && full.FindCorpse(dead)->loot.Total() == 1,
          "partial corpse search preserves remaining items");
}

void ObjectPicking()
{
    GameSession game(false); Solo(game);
    game.Update(.05);
    IsometricCamera camera;
    const auto body = camera.Project(game.Find(1)->position, .9);
    const auto actor = ObjectInspector::Pick(game, camera, body.x, body.y);
    Check(actor.kind == InspectedKind::Character && actor.id == 1, "clicking torso inspects character");
    const int id = game.SpawnEnemy({8, -8});
    game.Find(id)->Damage(100); game.Update(.05);
    const auto point = camera.Project(game.FindCorpse(id)->position, .1);
    const auto corpse = ObjectInspector::Pick(game, camera, point.x, point.y);
    Check(corpse.kind == InspectedKind::Corpse && corpse.id == id, "corpse marker has a stable identity");
    bool pickedResource = false;
    for (const auto& resource : game.Resources())
    {
        const auto p = camera.Project(resource.position, .4);
        if (ObjectInspector::Pick(game, camera, p.x, p.y).kind == InspectedKind::Resource)
        { pickedResource = true; break; }
    }
    Check(pickedResource, "resource mesh area can be inspected");
    Check(ObjectInspector::Pick(game, camera, -100000, -100000).kind == InspectedKind::None,
          "empty clicks clear selection");
    const int underfoot = game.SpawnEnemy(game.Find(1)->position);
    game.Find(underfoot)->Damage(100); game.Update(.05);
    const auto underfootPoint = camera.Project(game.FindCorpse(underfoot)->position, .1);
    const auto underfootPick = ObjectInspector::Pick(game, camera, underfootPoint.x, underfootPoint.y);
    Check(underfootPick.kind == InspectedKind::Corpse && underfootPick.id == underfoot,
          "corpse can be selected even while standing above it");

    GameSession drops(false); Solo(drops);
    drops.Bag().Add(ItemKind::Supplies, 1000);
    drops.Interact(); Advance(drops, 9);
    Check(!drops.Drops().empty(), "full bag creates a visible drop to inspect");
    const auto drop = drops.Drops().front();
    camera.Follow(drop.position);
    const auto dropPoint = camera.Project(drop.position, .15);
    const auto pickedDrop = ObjectInspector::Pick(drops, camera, dropPoint.x, dropPoint.y);
    Check(pickedDrop.kind == InspectedKind::Drop && pickedDrop.id == drop.id && drop.id > 0,
          "drops have stable IDs and can be selected near characters");

}

void NineSlotsAndSocialActions()
{
    GameSession game(false);
    for (int slot = 3; slot < PartyController::MaximumSlots; ++slot)
    {
        const int id = game.SpawnSurvivor({100.0+slot, 100}, slot*13);
        Check(id == slot+1, "survivor reserves next free portrait slot");
        auto* c = game.Find(id);
        c->allegiance = Allegiance::Party; c->Recover(100); c->Bond(100);
        Check(game.SelectSlot(slot), "slots four through nine selectable after bonding");
    }
    Check(game.SpawnSurvivor({}, 0) == -1 && !game.SelectSlot(9) && !game.SelectSlot(-1),
          "party capacity is exactly nine");
    game.SelectSlot(0);
    Advance(game, 8);
    auto* c = game.Find(3);
    c->hp = 100; c->affinity = 45; c->controlUnlocked = false;
    c->position = {1, 0};
    Check(!game.TalkToCharacter(1), "cannot farm affinity by talking to oneself");
    const int food = game.Bag().Count(ItemKind::Food);
    Check(game.GiveFoodToCharacter(3), "food gift accepted");
    Advance(game, 2);
    Check(c->affinity == 65 && game.Bag().Count(ItemKind::Food) == food-1,
          "gift consumes one food and grants twenty affinity on completion");
    Check(!game.GiveFoodToCharacter(3), "gift cooldown blocks rapid repetition");
    Check(game.TalkToCharacter(3), "conversation has separate cooldown");
    Advance(game, 2);
    Check(c->affinity == 75 && !game.TalkToCharacter(3), "conversation grants ten and has cooldown");
    Advance(game, 5);
    Check(game.GiveFoodToCharacter(3), "gift available after cooldown");
    game.Update(.05, {1, 0});
    Advance(game, 1);
    Check(c->affinity == 75 && game.Bag().Count(ItemKind::Food) == food-1,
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
    GameSession game(false); Solo(game);
    const int id = game.SpawnEnemy({5, 0}, CreatureKind::Humanoid);
    game.Update(.01);
    Check(!game.Projectiles().empty() && game.Find(id)->hp == 55,
          "ranged attack creates travelling bullet before damage");
    Advance(game, .4);
    Check(game.Find(id)->hp == 36, "projectile applies damage when path reaches target");
    game.Find(id)->life = LifeState::Downed; game.Find(id)->hp = 0;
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
    GameSession miss(false); Solo(miss);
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
            if (node.kind == kind && node.key.x == 0 && node.key.y == 0)
            {
                target = &node;
                break;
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
    Advance(ai, 2);
    Check(ai.Find(2)->position.y > -.61 && ai.Find(enemy)->position.y > -.61,
          "companion and enemy AI use the same wall collision as manual movement");

    GameSession grass(false);
    Solo(grass);
    bool crossedGrass = false;
    for (const auto& entry : grass.World().Chunks())
    {
        if (entry.first != ChunkWorld::Coordinate{0, 0})
            continue;
        for (const auto& prop : entry.second.props)
        {
            if (prop.kind != PropKind::Grass)
                continue;
            grass.Find(1)->position = {prop.position.x - .5, prop.position.y};
            Advance(grass, .2, {1, 0});
            crossedGrass = grass.Controlled()->position.x > prop.position.x + .49;
            break;
        }
    }
    Check(crossedGrass, "grass stays passable");

    // 프리팹 24종의 실제 벽 단면 데이터가 모두 생성되었는지 확인한다.
    for (const auto& range : BlenderCollision::Buildings)
        Check(range.count >= 4, "every building has structural colliders");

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
    Check(game.Find(3)->allegiance == Allegiance::Party && game.Find(3)->hp == 40,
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

int main()
{
    MovementCollisions();
    TreatmentAfterRescueStopsMoving();
    NineSlotsAndSocialActions();
    InterruptedConversationAllowsRescue();
    TravellingProjectiles();
    DownedChoiceAndCorpses();
    ObjectPicking();
    HealthAndInventory();
    SwitchingAndOrders();
    RescueAndUnlock();
    SuccessionAndObservation();
    ResourcePersistenceAndLoot();
    CombatAndHealingCosts();
    AssistedWorkAndSimultaneousLoot();
    std::cout
        << "PASS: movement collisions, doors/sliding, resource removal, party pass-through, "
           "post-rescue treatment, nine slots, social cooldowns/cancellation, travelling bullets, character states, "
           "switching/orders, rescue/recruitment, affinity, succession, "
           "observation/game-over, combat, mining persistence, auto/partial loot, inventory\n";
}
