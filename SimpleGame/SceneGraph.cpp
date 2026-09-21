#include "stdafx.h"
#include "SceneGraph.h"
#include <algorithm>

SceneGraph::SceneGraph()
    : root("Scene")
{
    root.id = nextId++;
    actors.emplace(root.Id(), &root);
}

Actor& SceneGraph::Root()
{
    return root;
}

Actor* SceneGraph::Find(ActorId id) const
{
    const auto found = actors.find(id);
    if (found == actors.end())
    {
        return nullptr;
    }
    Actor* actor = found->second;
    for (const Actor* current = actor; current; current = current->Parent())
    {
        if (current->IsPendingDestroy())
        {
            return nullptr;
        }
    }
    return actor;
}

void SceneGraph::Visit(const Actor& actor, const std::function<void(const Actor&)>& visitor)
{
    visitor(actor);
    for (const auto& child : actor.children)
    {
        Visit(*child, visitor);
    }
}

bool SceneGraph::Reparent(Actor& actor, Actor& parent, bool preserveWorldPosition)
{
    if (rendering || &actor == &root || !actor.parent || Find(actor.Id()) != &actor ||
        Find(parent.Id()) != &parent)
    {
        return false;
    }
    for (const Actor* ancestor = &parent; ancestor; ancestor = ancestor->Parent())
    {
        if (ancestor == &actor)
        {
            return false;
        }
    }
    if (actor.parent == &parent)
    {
        return true;
    }
    const ActorPosition position = actor.WorldPosition();
    parent.children.reserve(parent.children.size() + 1);
    auto& siblings = actor.parent->children;
    const auto found = std::find_if(siblings.begin(),
                                    siblings.end(),
                                    [&](const std::unique_ptr<Actor>& item)
                                    {
                                        return item.get() == &actor;
                                    });
    auto ownership = std::move(*found);
    siblings.erase(found);
    actor.parent = &parent;
    parent.children.push_back(std::move(ownership));
    if (preserveWorldPosition)
    {
        actor.SetWorldPosition(position);
    }
    return true;
}

void SceneGraph::RemoveIndex(const Actor& actor)
{
    for (const auto& child : actor.children)
    {
        RemoveIndex(*child);
    }
    actors.erase(actor.Id());
}

void SceneGraph::CollectDestroyed(Actor& actor)
{
    auto& children = actor.children;
    for (auto it = children.begin(); it != children.end();)
    {
        if ((*it)->pendingDestroy)
        {
            RemoveIndex(**it);
            it = children.erase(it);
        }
        else
        {
            CollectDestroyed(**it);
            ++it;
        }
    }
}

void SceneGraph::FlushDestroyed()
{
    if (!updating && !rendering)
    {
        CollectDestroyed(root);
    }
}

void SceneGraph::Clear()
{
    if (updating || rendering)
    {
        throw std::logic_error("Clear must run outside scene traversal");
    }
    for (auto& child : root.children)
    {
        child->Destroy();
    }
    FlushDestroyed();
    root.active = true;
    root.visible = true;
    root.pendingDestroy = false;
    root.SetLocalPosition({});
}

void SceneGraph::Update(float deltaTime)
{
    if (updating || rendering)
    {
        throw std::logic_error("Recursive scene traversal is not allowed");
    }
    updateQueue.clear();
    updateQueue.reserve(actors.size());
    Visit(root,
          [&](const Actor& actor)
          {
              updateQueue.push_back(actor.Id());
          });
    updating = true;
    try
    {
        for (ActorId id : updateQueue)
        {
            Actor* actor = Find(id);
            if (actor && actor->IsActiveInHierarchy())
            {
                actor->Update(deltaTime);
            }
        }
    }
    catch (...)
    {
        updating = false;
        throw;
    }
    updating = false;
    FlushDestroyed();
}

void SceneGraph::Render(ActorRenderContext& context, bool overlay) const
{
    if (rendering || updating)
    {
        throw std::logic_error("Recursive scene traversal is not allowed");
    }
    renderQueue.clear();
    renderQueue.reserve(actors.size());
    Visit(root,
          [&](const Actor& actor)
          {
              if (actor.IsVisibleInHierarchy() && (actor.layer == ActorLayer::Overlay) == overlay)
              {
                  const ActorPosition position = actor.WorldPosition();
                  renderQueue.push_back({&actor, actor.layer, position.x + position.y});
              }
          });
    std::stable_sort(renderQueue.begin(),
                     renderQueue.end(),
                     [](const RenderEntry& a, const RenderEntry& b)
                     {
                         if (a.layer != b.layer)
                         {
                             return a.layer < b.layer;
                         }
                         return a.depth < b.depth;
                     });
    rendering = true;
    try
    {
        for (const RenderEntry& entry : renderQueue)
        {
            if (entry.actor->IsVisibleInHierarchy())
            {
                entry.actor->Render(context);
            }
        }
    }
    catch (...)
    {
        rendering = false;
        throw;
    }
    rendering = false;
}
