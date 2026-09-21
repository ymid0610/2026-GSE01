#pragma once
#include "Actor.h"
#include <functional>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>
#include <utility>

class SceneGraph
{
public:
    SceneGraph();
    SceneGraph(const SceneGraph&) = delete;
    SceneGraph& operator=(const SceneGraph&) = delete;
    Actor& Root();
    Actor* Find(ActorId id) const;

    template <class T, class... Args> T& Spawn(Actor& parent, Args&&... args)
    {
        static_assert(std::is_base_of<Actor, T>::value, "Scene objects must derive from Actor");
        if (Find(parent.Id()) != &parent || parent.IsPendingDestroy())
        {
            throw std::invalid_argument("Parent does not belong to this scene");
        }
        auto child = std::make_unique<T>(std::forward<Args>(args)...);
        T& result = *child;
        result.id = nextId++;
        result.parent = &parent;
        parent.children.push_back(std::move(child));
        actors.emplace(result.Id(), &result);
        return result;
    }

    template <class T> T* Find(ActorId id) const
    {
        return dynamic_cast<T*>(Find(id));
    }

    // Non-owning snapshots. Do not retain references across FlushDestroyed/Clear.
    template <class T> std::vector<std::reference_wrapper<T>> Query(const Actor& group) const
    {
        std::vector<std::reference_wrapper<T>> result;
        if (Find(group.Id()) != &group)
        {
            return result;
        }
        Visit(group,
              [&](const Actor& actor)
              {
                  if (actor.IsActiveInHierarchy())
                  {
                      if (auto* typed = dynamic_cast<T*>(Find(actor.Id())))
                      {
                          result.emplace_back(*typed);
                      }
                  }
              });
        return result;
    }

    bool Reparent(Actor& actor, Actor& parent, bool preserveWorldPosition = true);
    void Clear();
    void FlushDestroyed();
    void Update(float deltaTime);
    void Render(ActorRenderContext& context, bool overlay) const;

private:
    static void Visit(const Actor& actor, const std::function<void(const Actor&)>& visitor);
    void RemoveIndex(const Actor& actor);
    void CollectDestroyed(Actor& actor);

    struct RenderEntry
    {
        const Actor* actor;
        ActorLayer layer;
        float depth;
    };

    std::vector<ActorId> updateQueue;
    mutable std::vector<RenderEntry> renderQueue;
    Actor root;
    ActorId nextId = 1;
    std::unordered_map<ActorId, Actor*> actors;
    bool updating = false;
    mutable bool rendering = false;
};
