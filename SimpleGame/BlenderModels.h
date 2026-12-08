#pragma once
#include "Renderer.h"
#include "IsometricCamera.h"
#include "BlenderAssetIds.h"
#include "CharacterAnimation.h"
#include <array>
#include <string>
#include <vector>

struct WorldRoad;

// Blender v2의 공유 메시·12슬롯 외형·프리팹을 인스턴스로 표시한다.
class BlenderModels
{
public:
    using Model = int;
    enum class Region
    {
        Verda,
        Niva,
        Solka,
        Mycora,
        Orbis,
        Nexus,
        Count
    };
    enum class Scenery
    {
        Canopy,
        Sapling,
        Grass,
        Shrub,
        Boulder,
        Rocks,
        Resource,
        GroundTile,
        Count
    };
    enum class CatalogKind
    {
        Mesh,
        Appearance,
        Prefab,
        Animation
    };
    static constexpr int Count = BlenderAssets::MeshCount;
    static constexpr int PartBegin = 0, PartEnd = BlenderAssets::PartCount;
    static constexpr Model Beast = BlenderAssets::CREATURE + 7;
    static constexpr Model Terrain = BlenderAssets::ENV_VER + 7;

    static constexpr Model Environment(Region region, Scenery scenery)
    {
        return BlenderAssets::ENV_VER + int(region) * 8 + int(scenery);
    }

    ~BlenderModels();
    void Begin(const IsometricCamera& camera, float night);
    void AddPortrait(int profile, Point anchor);
    void Add(Model model,
             WorldPosition position,
             float height,
             float sx,
             float sy,
             float sz,
             Color tint = {},
             float angle = 0);
    void AddGround(Region region, WorldPosition corner, float span);
    void AddRoad(const WorldRoad& road);
    void AddAnimatedResident(int profile,
                             WorldPosition position,
                             float height,
                             float angle,
                             CharacterAction action,
                             double time,
                             int equipment = -2);
    void AddResident(int profile,
                     WorldPosition position,
                     float height,
                     float angle,
                     bool downed = false,
                     int equipment = -2);
    void AddPrefab(int prefab,
                   WorldPosition position,
                   float height = 0,
                   float scale = 1,
                   float angle = 0,
                   bool cutaway = true,
                   bool fallen = false,
                   bool doorOpen = false);
    void AddPreview(CatalogKind kind,
                    int index,
                    Point anchor,
                    float width,
                    float height,
                    float angle,
                    bool cutaway,
                    double animationTime = 0);
    const std::wstring& Label(CatalogKind kind, int index) const;
    const std::wstring& AssetName(CatalogKind kind, int index) const;
    int Race(int profile) const;
    enum class DrawMode
    {
        World,
        Preview,
        Portrait
    };
    void Draw(DrawMode mode = DrawMode::World);
    void Release();

    bool Ready() const
    {
        return program != 0;
    }

private:
    struct Vertex
    {
        float x, y, z, nx, ny, nz, r, g, b, material, opacity, glow;
    };

    struct Instance
    {
        float x, y, z, sx, sy, sz, r, g, b;
        std::array<float, 4> rotation;
        std::array<float, 18> palette;
    };

    struct Mesh
    {
        GLint first = 0;
        GLsizei count = 0;
    };

    struct Appearance
    {
        std::array<int, 12> parts;
        std::array<float, 18> palette;
        float width;
        int mainHand, offHand, race;
    };

    struct Metadata
    {
        std::array<float, 6> bounds;
        std::array<float, 18> palette;
        int group;
    };

    struct Prefab
    {
        unsigned int first, count;
        std::array<float, 6> bounds;
    };

    struct Component
    {
        int model;
        unsigned int flags;
        std::array<float, 3> position;
        std::array<float, 4> rotation;
        std::array<float, 3> scale;
        std::array<float, 18> palette;
    };

    std::array<Mesh, Count> ranges = {};
    std::array<std::vector<Instance>, Count> instances;
    std::array<Metadata, Count> metadata = {};
    std::array<Appearance, BlenderAssets::AppearanceCount> appearances = {};
    std::array<Prefab, BlenderAssets::PrefabCount> prefabs = {};
    std::vector<Component> components;
    CharacterAnimation::Library animations;
    std::vector<Vertex> sourceGeometry, animatedGeometry;
    std::vector<std::pair<Mesh, Instance>> animatedDraws;
    static constexpr std::size_t AnimatedCapacity = 262144;
    std::size_t animatedFirst = 0;
    std::array<std::wstring, Count> labels, names;
    std::array<std::wstring, BlenderAssets::PrefabCount> prefabLabels, prefabNames;
    std::array<std::wstring, BlenderAssets::AppearanceCount> appearanceLabels, appearanceNames;
    GLuint program = 0, vao = 0, vertices = 0, objects = 0, depth = 0;
    int depthWidth = 0, depthHeight = 0;
    bool attempted = false;
    float night = 0;

    struct PointLight
    {
        std::array<float, 4> positionRadius;
        std::array<float, 3> color;
    };

    std::vector<PointLight> lights;
    IsometricCamera camera;
    bool Initialize();
    void Submit(Model model,
                const std::array<float, 3>& position,
                const std::array<float, 3>& scale,
                const std::array<float, 4>& rotation,
                const std::array<float, 18>& palette,
                Color tint = {});
};
