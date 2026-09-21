// Standalone CPU-only regression suite. Not part of the game's main() target.
#include "../SimpleGame/SceneGraph.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

// The graph only forwards this context; no renderer or GL context is needed here.
struct ActorRenderContext
{
};

namespace
{
    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    void ExpectPosition(ActorPosition actual, float x, float y)
    {
        Require(std::abs(actual.x - x) < .0001f && std::abs(actual.y - y) < .0001f,
                "Unexpected actor transform");
    }

    class Probe : public Actor
    {
    public:
        Probe(int& count, std::vector<int>& order, int label)
            : Actor("Probe"),
              updates(count),
              order(order),
              label(label)
        {
        }

        void Update(float) override
        {
            ++updates;
            if (action)
            {
                action();
            }
        }

        void Render(ActorRenderContext&) const override
        {
            order.push_back(label);
        }

        std::function<void()> action;

    private:
        int& updates;
        std::vector<int>& order;
        int label;
    };

    void Hierarchy()
    {
        SceneGraph scene;
        Actor& first = scene.Spawn<Actor>(scene.Root(), "First", ActorPosition{10, 20});
        Actor& second = scene.Spawn<Actor>(scene.Root(), "Second", ActorPosition{-4, 3});
        Actor& child = scene.Spawn<Actor>(first, "Child", ActorPosition{2, 5});
        ExpectPosition(child.WorldPosition(), 12, 25);
        first.SetLocalPosition({20, 30});
        ExpectPosition(child.WorldPosition(), 22, 35);
        child.SetWorldPosition({23, 37});
        ExpectPosition(child.LocalPosition(), 3, 7);
        Require(scene.Reparent(child, second), "Reparent must succeed");
        ExpectPosition(child.WorldPosition(), 23, 37);
        ExpectPosition(child.LocalPosition(), 27, 34);
        Require(!scene.Reparent(second, child), "A hierarchy cycle must be rejected");
        Require(!scene.Reparent(child, child), "Self parenting must be rejected");
        Require(!scene.Reparent(scene.Root(), child), "Root cannot be reparented");
        Require(scene.Reparent(child, first, false), "Local-preserving reparent must succeed");
        ExpectPosition(child.LocalPosition(), 27, 34);
        ExpectPosition(child.WorldPosition(), 47, 64);
        SceneGraph other;
        Require(!scene.Reparent(child, other.Root()), "Cross-scene parent must be rejected");
        bool rejected = false;
        try
        {
            scene.Spawn<Actor>(other.Root(), "Invalid");
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }
        Require(rejected, "Cross-scene spawn must be rejected");
    }

    void LifetimeAndHandles()
    {
        SceneGraph scene;
        Actor& parent = scene.Spawn<Actor>(scene.Root(), "Parent");
        Actor& child = scene.Spawn<Actor>(parent, "Child");
        const ActorId parentId = parent.Id();
        const ActorId childId = child.Id();
        parent.Destroy();
        Require(!scene.Find(parentId) && !scene.Find(childId),
                "Pending subtrees cannot be resolved");
        Require(scene.Query<Actor>(scene.Root()).size() == 1, "Pending actors cannot be queried");
        scene.FlushDestroyed();
        Require(!scene.Find(childId), "Child lifetime follows its parent");
        const ActorId fresh = scene.Spawn<Actor>(scene.Root(), "Fresh").Id();
        Require(fresh > childId, "Actor ids must not be recycled");
        scene.Clear();
        Require(!scene.Find(fresh), "Clear must invalidate old handles");
        Require(scene.Spawn<Actor>(scene.Root(), "AfterClear").Id() > fresh,
                "Clear cannot reset ids");
    }

    void UpdateSnapshot()
    {
        SceneGraph scene;
        int parentUpdates = 0;
        int childUpdates = 0;
        std::vector<int> order;
        Probe& parent = scene.Spawn<Probe>(scene.Root(), parentUpdates, order, 1);
        bool spawned = false;
        parent.action = [&]
        {
            if (!spawned)
            {
                scene.Spawn<Probe>(parent, childUpdates, order, 2);
                spawned = true;
            }
        };
        scene.Update(.1f);
        Require(parentUpdates == 1 && childUpdates == 0,
                "Actors spawned during update begin next frame");
        scene.Update(.1f);
        Require(parentUpdates == 2 && childUpdates == 1, "Actors update once per traversal");
        parent.active = false;
        scene.Update(.1f);
        Require(parentUpdates == 2 && childUpdates == 1, "Inactive parents suspend children");
        Require(scene.Query<Probe>(scene.Root()).empty(),
                "Inactive subtrees are excluded from gameplay queries");
        parent.active = true;
        const ActorId id = parent.Id();
        parent.action = [&]
        {
            parent.Destroy();
            scene.FlushDestroyed();
        };
        scene.Update(.1f);
        Require(parentUpdates == 3 && childUpdates == 1,
                "Destroy must skip children without freeing an active stack frame");
        Require(!scene.Find(id), "Update must collect pending actors");
    }

    void RenderOrderAndVisibility()
    {
        SceneGraph scene;
        int updates = 0;
        std::vector<int> order;
        auto& far = scene.Spawn<Probe>(scene.Root(), updates, order, 1);
        auto& near = scene.Spawn<Probe>(scene.Root(), updates, order, 2);
        auto& overlay = scene.Spawn<Probe>(scene.Root(), updates, order, 3);
        far.SetLocalPosition({5, 5});
        near.SetLocalPosition({1, 1});
        overlay.layer = ActorLayer::Overlay;
        ActorRenderContext context;
        scene.Render(context, false);
        Require(order == std::vector<int>({2, 1}), "World actors must be depth sorted");
        order.clear();
        scene.Render(context, true);
        Require(order == std::vector<int>({3}), "HUD must use a separate overlay pass");
        Require(scene.Reparent(near, far), "Attach render child");
        far.visible = false;
        order.clear();
        scene.Render(context, false);
        Require(order.empty(), "Hidden parents hide all descendants");
        scene.Update(.1f);
        Require(updates == 3, "Hidden actors still update; active controls simulation");
        far.visible = true;
        far.Destroy();
        order.clear();
        scene.Render(context, false);
        Require(order.empty(), "Pending subtrees must not render");
    }
}

int main()
{
    try
    {
        Hierarchy();
        LifetimeAndHandles();
        UpdateSnapshot();
        RenderOrderAndVisibility();
        std::cout << "SceneGraph regression checks passed.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
