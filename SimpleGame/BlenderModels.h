#pragma once
#include "Renderer.h"
#include "WorldTypes.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Blender 데이터 로딩과 3D 모델 인스턴스 그리기를 담당한다. 게임의 생존·경제 규칙은 모른다.
class BlenderModels
{
public:
    // 기존 models.bin의 인덱스와 연결된다. 순서를 바꿀 때는 준비 스크립트도 함께 바꿔야 한다.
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
        Habitat,
        Facility,
        Canopy,
        Sapling,
        Grass,
        Shrub,
        Boulder,
        Rocks,
        Resource,
        Pillar,
        GroundTile,
        Beacon,
        Count
    };

    enum class Facility
    {
        Market,
        PostOffice,
        Observatory,
        Greenhouse,
        OxygenGenerator,
        BatteryBank,
        SolarArray,
        WindTurbine,
        FuelGenerator,
        GeothermalGenerator,
        Workshop,
        MedicalStation,
        StorageCrate,
        CoreGenerator,
        TetherPost,
        AirlockCorridor,
        Count
    };

    enum Model
    {
        PartBegin = 0,
        PartEnd = PartBegin + 37,
        EnvironmentBegin = PartEnd,
        SharedBegin = EnvironmentBegin + int(Region::Count) * int(Scenery::Count),
        FieldRelay = SharedBegin + int(Facility::Count),
        LanternVine,
        RootGate,
        OxygenCache,
        Beast,
        Terrain,
        Road,
        TownFoundation,
        TownLane,
        Count
    };

    static constexpr Model Environment(Region region, Scenery scenery)
    {
        return static_cast<Model>(EnvironmentBegin + int(region) * int(Scenery::Count) +
                                  int(scenery));
    }

    ~BlenderModels();
    // 프레임마다 Begin → Add/AddResident → Draw 순서로 사용한다.
    void Begin(WorldPosition camera, bool night);
    void Add(Model model,
             WorldPosition position,
             float height,
             float sx,
             float sy,
             float sz,
             Color tint = {},
             float angle = 0);
    void Draw();
    void Release();
    void AddResident(int agentId, WorldPosition position, float height, float angle);

    bool Ready() const
    {
        return program != 0;
    }

private:
    // 아래 구조체의 필드 순서·크기는 바이너리 파일과 셰이더의 메모리 배치에 대응한다.
    struct Vertex
    {
        float x, y, z, nx, ny, nz, r, g, b;
        float material, opacity, glow;
    };

    struct Instance
    {
        float x, y, z, sx, sy, sz, r, g, b, angle;
        std::array<float, 15> palette;
    };

    struct Mesh
    {
        GLint first = 0;
        GLsizei count = 0;
    };

    struct Appearance
    {
        std::array<std::int32_t, 9> parts;
        std::array<float, 15> palette;
    };

    std::array<Mesh, Count> ranges = {};
    std::array<std::vector<Instance>, Count> instances; // 같은 모델끼리 모아 한 번에 그린다.
    std::array<Appearance, 211> appearances = {};
    GLuint program = 0, vao = 0, vertices = 0, objects = 0, depth = 0;
    int depthWidth = 0, depthHeight = 0;
    bool attempted = false;
    WorldPosition camera;
    bool night = false;
    bool Initialize();
};
