#include "stdafx.h"
#include "LevelActors.h"
#include <algorithm>
#include <cmath>
#include <utility>
using namespace LevelVisuals;

Point ActorRenderContext::Project(ActorPosition position, float height) const
{
    return ProjectAt(position, camera, height);
}

Point ActorRenderContext::ProjectAt(ActorPosition position, ActorPosition camera, float height)
{
    const float x = position.x - camera.x;
    const float y = position.y - camera.y;
    return {640 + (x - y) * 36, 420 + (x + y) * 18 - height};
}

PresentationActor::PresentationActor(const char* name,
                                     ActorLayer drawLayer,
                                     std::function<void(ActorRenderContext&)> callback)
    : Actor(name),
      draw(std::move(callback))
{
    layer = drawLayer;
}

void PresentationActor::Render(ActorRenderContext& context) const
{
    draw(context);
}

SpriteActor::SpriteActor(const char* name,
                         ActorPosition position,
                         LevelArt::Sprite image,
                         float pixelScale)
    : Actor(name, position),
      sprite(image),
      scale(pixelScale)
{
}

void SpriteActor::Update(float dt)
{
    flash = (std::max)(0.f, flash - dt);
}

bool SpriteActor::FacingLeft(const ActorRenderContext& context) const
{
    return WorldPosition().x > context.player.x;
}

float SpriteActor::Bob() const
{
    return 0;
}

void SpriteActor::Render(ActorRenderContext& context) const
{
    Point feet = context.Project(WorldPosition());
    if (feet.x < -120 || feet.x > 1400 || feet.y < -30 || feet.y > 960)
    {
        return;
    }
    LevelArt::Disc(
        context.renderer, {feet.x, feet.y + 2}, scale * 6, scale * 2.2f, {.025f, .04f, .045f, .6f});
    feet.y -= Bob();
    LevelArt::Draw(context.renderer, sprite, feet, scale, FacingLeft(context), flash);
}

PlayerActor::PlayerActor(ActorPosition position)
    : SpriteActor("Player", position, LevelArt::Astronaut)
{
}

bool PlayerActor::FacingLeft(const ActorRenderContext&) const
{
    return facing.x - facing.y < 0;
}

float PlayerActor::Bob() const
{
    return moving ? std::abs(std::sin(animation)) * 3 : 0;
}

void PlayerActor::Update(float dt)
{
    invulnerability -= dt;
    shotTimer -= dt;
    if (moving)
    {
        animation += dt * 12;
    }
    flash = invulnerability > 0 && static_cast<int>(invulnerability * 12) % 2 == 0 ? .1f : 0;
}

WeaponActor::WeaponActor()
    : Actor("Weapon")
{
}

void WeaponActor::Render(ActorRenderContext& context) const
{
    const auto* player = dynamic_cast<const PlayerActor*>(Parent());
    if (!player)
    {
        return;
    }
    const ActorPosition position = WorldPosition();
    Point feet = context.Project(position);
    if (feet.x < -120 || feet.x > 1400 || feet.y < -30 || feet.y > 960)
    {
        return;
    }
    feet.y -= player->Bob();
    const Point aim = context.Project(
        {position.x + player->facing.x * .5f, position.y + player->facing.y * .5f}, 24);
    const Point grip = {feet.x, feet.y - 24};
    context.renderer.Line(grip, aim, 8, {.05f, .07f, .08f});
    context.renderer.Line(grip, aim, 4, {.4f, .46f, .45f});
    context.renderer.Rect(
        aim.x - 2,
        aim.y - 2,
        4,
        4,
        Glow(Gold, player->shotTimer > player->stats.shotInterval - .08f ? 2.f : .2f));
}

ResourceActor::ResourceActor(ActorPosition position,
                             NodeKind resourceKind,
                             int durability,
                             float hitFlash)
    : SpriteActor("Resource",
                  position,
                  static_cast<LevelArt::Sprite>(LevelArt::Ore + static_cast<int>(resourceKind))),
      kind(resourceKind),
      health(durability)
{
    flash = hitFlash;
}

void ResourceActor::Render(ActorRenderContext& context) const
{
    if (health > 0)
    {
        SpriteActor::Render(context);
    }
}

EnemyActor::EnemyActor(ActorPosition position,
                       float hitPoints,
                       float maximum,
                       float cooldown,
                       float hitFlash,
                       bool isBoss)
    : SpriteActor(isBoss ? "Guardian" : "Drone",
                  position,
                  isBoss ? LevelArt::Guardian : LevelArt::Drone,
                  isBoss ? 4.6f : 2.5f),
      health(hitPoints),
      maxHealth(maximum),
      attackTimer(cooldown),
      boss(isBoss)
{
    flash = hitFlash;
}

void EnemyActor::Render(ActorRenderContext& context) const
{
    if (health > 0)
    {
        SpriteActor::Render(context);
    }
}

HealthBarActor::HealthBarActor()
    : Actor("HealthBar")
{
    layer = ActorLayer::WorldOverlay;
}

void HealthBarActor::Render(ActorRenderContext& context) const
{
    const auto* enemy = dynamic_cast<const EnemyActor*>(Parent());
    if (!enemy || enemy->boss || enemy->health <= 0 || enemy->health >= enemy->maxHealth)
    {
        return;
    }
    const Point p = context.Project(WorldPosition(), 44);
    context.renderer.Rect(p.x - 18, p.y, 36, 3, {.06f, .07f, .07f});
    context.renderer.Rect(p.x - 18, p.y, 36 * enemy->health / enemy->maxHealth, 3, Red);
}

ProjectileActor::ProjectileActor(
    ActorPosition position, ActorPosition direction, float range, float power, bool enemyShot)
    : Actor("Projectile", position),
      velocity(direction),
      remainingDistance(range),
      damage(power),
      hostile(enemyShot)
{
    layer = ActorLayer::Effects;
}

void ProjectileActor::Render(ActorRenderContext& context) const
{
    if (remainingDistance <= 0)
    {
        return;
    }
    const ActorPosition position = WorldPosition();
    const float length = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
    const float scale = length > .0001f ? .18f / length : 0;
    const Point tail =
        context.Project({position.x - velocity.x * scale, position.y - velocity.y * scale}, 24);
    context.renderer.Line(tail, context.Project(position, 24), 4, Glow(hostile ? Red : Gold, 1.8f));
}

DropActor::DropActor(ActorPosition position, Material type, int quantity)
    : Actor("Drop", position),
      material(type),
      count(quantity)
{
    layer = ActorLayer::GroundItems;
}

void DropActor::Render(ActorRenderContext& context) const
{
    if (count <= 0)
    {
        return;
    }
    const Point p = context.Project(WorldPosition());
    if (p.x < -30 || p.x > 1310 || p.y < -30 || p.y > 830)
    {
        return;
    }
    LevelArt::Disc(context.renderer, p, 9, 4, {.02f, .035f, .04f, .6f});
    LevelArt::Draw(
        context.renderer, LevelArt::Loot, {p.x, p.y - 3 - std::sin(context.time * 3) * 2}, 1.5f);
    context.renderer.Rect(
        p.x - 2, p.y - 11, 4, 4, Glow(material == Material::Core ? Gold : Teal, .9f));
}

ParticleActor::ParticleActor(ActorPosition position,
                             ActorPosition direction,
                             float duration,
                             Color tint)
    : Actor("Particle", position),
      velocity(direction),
      life(duration),
      color(tint)
{
    layer = ActorLayer::Effects;
}

void ParticleActor::Update(float dt)
{
    life -= dt;
    const ActorPosition position = WorldPosition();
    SetWorldPosition({position.x + velocity.x * dt, position.y + velocity.y * dt});
    if (life <= 0)
    {
        Destroy();
    }
}

void ParticleActor::Render(ActorRenderContext& context) const
{
    const Point p = context.Project(WorldPosition(), 12);
    context.renderer.Rect(p.x, p.y, 3, 3, Glow(color, .4f));
}

TileActor::TileActor(ActorPosition position, unsigned noise, bool edge, bool path)
    : Actor("Tile", position),
      variation(noise),
      border(edge),
      road(path)
{
    layer = ActorLayer::Terrain;
}

void TileActor::Render(ActorRenderContext& context) const
{
    auto& renderer = context.renderer;
    const Point p = context.Project(WorldPosition());
    if (p.x < -90 || p.x > 1370 || p.y < -40 || p.y > 850)
    {
        return;
    }
    const float noise = (variation % 7) * .004f;
    Color floor(.19f + noise, .23f + noise, .25f + noise);
    if (road)
    {
        floor = {.23f, .28f, .29f};
    }
    if (border)
    {
        floor = {.10f, .13f, .15f};
    }
    renderer.Quad({p.x, p.y - 18}, {p.x + 36, p.y}, {p.x, p.y + 18}, {p.x - 36, p.y}, floor);
    if (variation % 4 == 0)
    {
        LevelArt::Disc(renderer, {p.x + 4, p.y + 1}, 15, 7, {.14f, .18f, .20f});
        LevelArt::Disc(renderer, {p.x + 5, p.y + 3}, 10, 4, {.17f, .21f, .23f});
    }
    renderer.Rect(p.x - 18 + variation % 25, p.y - 5, 3, 2, {.29f, .32f, .32f});
    const ActorPosition local = LocalPosition();
    if (road && static_cast<int>(local.x) == 22 && static_cast<int>(local.y) % 2 == 0)
    {
        renderer.Line({p.x - 5, p.y - 3}, {p.x + 8, p.y + 3}, 2, {.44f, .47f, .40f});
    }
}
