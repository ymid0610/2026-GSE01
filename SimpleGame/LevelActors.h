#pragma once
#include "Actor.h"
#include "Renderer.h"
#include "LevelArt.h"
#include "LevelBalance.h"
#include <functional>

struct ActorRenderContext
{
    Renderer& renderer;
    ActorPosition camera;
    ActorPosition player;
    float time = 0;
    Point Project(ActorPosition position, float height = 0) const;
    static Point ProjectAt(ActorPosition position, ActorPosition camera, float height = 0);
};

namespace LevelVisuals
{
    const Color Teal(.48f, .85f, .79f);
    const Color Cream(.89f, .85f, .72f);
    const Color Gold(.94f, .64f, .29f);
    const Color Red(.94f, .34f, .27f);
    const Color Muted(.48f, .56f, .58f);

    inline Color Glow(Color color, float emission)
    {
        color.emission = emission;
        return color;
    }
}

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

// Callback-backed actors adapt level-specific ground marks and screen-space UI.
class PresentationActor : public Actor
{
public:
    PresentationActor(const char* name,
                      ActorLayer layer,
                      std::function<void(ActorRenderContext&)> draw);
    void Render(ActorRenderContext& context) const override;

private:
    std::function<void(ActorRenderContext&)> draw;
};

class SpriteActor : public Actor
{
public:
    SpriteActor(const char* name,
                ActorPosition position,
                LevelArt::Sprite sprite,
                float scale = 2.5f);
    void Update(float dt) override;
    void Render(ActorRenderContext& context) const override;
    LevelArt::Sprite sprite;
    float scale;
    float flash = 0;

protected:
    virtual bool FacingLeft(const ActorRenderContext& context) const;
    virtual float Bob() const;
};

class PlayerActor : public SpriteActor
{
public:
    explicit PlayerActor(ActorPosition position);
    bool FacingLeft(const ActorRenderContext& context) const override;
    float Bob() const override;
    void Update(float dt) override;
    ActorPosition facing = {0, -1};
    float health = 100;
    float oxygen = 100;
    float hunger = 100;
    float animation = 0;
    float invulnerability = 0;
    float shotTimer = 0;
    bool moving = false;
    LevelBalance::Stats stats;
};

class WeaponActor : public Actor
{
public:
    WeaponActor();
    void Render(ActorRenderContext& context) const override;
};

class ResourceActor : public SpriteActor
{
public:
    ResourceActor(ActorPosition position, NodeKind kind, int health, float flash = 0);
    void Render(ActorRenderContext& context) const override;
    NodeKind kind;
    int health;
};

class EnemyActor : public SpriteActor
{
public:
    EnemyActor(ActorPosition position,
               float health,
               float maxHealth,
               float attackTimer,
               float flash,
               bool boss);
    void Render(ActorRenderContext& context) const override;
    float health;
    float maxHealth;
    float attackTimer;
    bool boss;
};

class HealthBarActor : public Actor
{
public:
    HealthBarActor();
    void Render(ActorRenderContext& context) const override;
};

class ProjectileActor : public Actor
{
public:
    ProjectileActor(
        ActorPosition position, ActorPosition velocity, float range, float damage, bool hostile);
    void Render(ActorRenderContext& context) const override;
    ActorPosition velocity;
    float remainingDistance;
    float damage;
    bool hostile;
};

class DropActor : public Actor
{
public:
    DropActor(ActorPosition position, Material material, int count);
    void Render(ActorRenderContext& context) const override;
    Material material;
    int count;
};

class ParticleActor : public Actor
{
public:
    ParticleActor(ActorPosition position, ActorPosition velocity, float life, Color color);
    void Update(float dt) override;
    void Render(ActorRenderContext& context) const override;
    ActorPosition velocity;
    float life;
    Color color;
};

class TileActor : public Actor
{
public:
    TileActor(ActorPosition position, unsigned variation, bool border, bool road);
    void Render(ActorRenderContext& context) const override;

private:
    unsigned variation;
    bool border;
    bool road;
};
