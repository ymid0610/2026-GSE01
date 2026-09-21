#include "stdafx.h"
#include "Actor.h"
#include <utility>

Actor::Actor(std::string actorName, ActorPosition position)
    : name(std::move(actorName)),
      localPosition(position)
{
}

ActorId Actor::Id() const
{
    return id;
}

const std::string& Actor::Name() const
{
    return name;
}

const Actor* Actor::Parent() const
{
    return parent;
}

ActorPosition Actor::LocalPosition() const
{
    return localPosition;
}

ActorPosition Actor::WorldPosition() const
{
    const ActorPosition offset = parent ? parent->WorldPosition() : ActorPosition{};
    return {localPosition.x + offset.x, localPosition.y + offset.y};
}

void Actor::SetLocalPosition(ActorPosition position)
{
    localPosition = position;
}

void Actor::SetWorldPosition(ActorPosition position)
{
    const ActorPosition offset = parent ? parent->WorldPosition() : ActorPosition{};
    localPosition = {position.x - offset.x, position.y - offset.y};
}

bool Actor::IsActiveInHierarchy() const
{
    return active && !pendingDestroy && (!parent || parent->IsActiveInHierarchy());
}

bool Actor::IsVisibleInHierarchy() const
{
    return visible && IsActiveInHierarchy() && (!parent || parent->IsVisibleInHierarchy());
}

bool Actor::IsPendingDestroy() const
{
    return pendingDestroy;
}

void Actor::Destroy()
{
    pendingDestroy = true;
}

void Actor::Update(float)
{
}

void Actor::Render(ActorRenderContext&) const
{
}
