#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct ActorPosition
{
    float x = 0;
    float y = 0;
};

using ActorId = std::uint64_t;
constexpr ActorId InvalidActorId = 0;
struct ActorRenderContext;
class SceneGraph;

enum class ActorLayer
{
    Background,
    Terrain,
    GroundMarks,
    GroundItems,
    World,
    Effects,
    WorldOverlay,
    Overlay
};

// An Actor owns its local state. Only SceneGraph may change ownership or hierarchy.
class Actor
{
public:
    explicit Actor(std::string name = "Actor", ActorPosition position = {});
    virtual ~Actor() = default;
    Actor(const Actor&) = delete;
    Actor& operator=(const Actor&) = delete;
    Actor(Actor&&) = delete;
    Actor& operator=(Actor&&) = delete;

    ActorId Id() const;
    const std::string& Name() const;
    const Actor* Parent() const;
    ActorPosition LocalPosition() const;
    ActorPosition WorldPosition() const;
    void SetLocalPosition(ActorPosition position);
    void SetWorldPosition(ActorPosition position);
    bool IsActiveInHierarchy() const;
    bool IsVisibleInHierarchy() const;
    bool IsPendingDestroy() const;
    void Destroy();
    virtual void Update(float deltaTime);
    virtual void Render(ActorRenderContext& context) const;

    bool active = true;
    bool visible = true;
    ActorLayer layer = ActorLayer::World;

private:
    friend class SceneGraph;
    ActorId id = InvalidActorId;
    std::string name;
    ActorPosition localPosition;
    Actor* parent = nullptr;
    bool pendingDestroy = false;
    std::vector<std::unique_ptr<Actor>> children;
};
