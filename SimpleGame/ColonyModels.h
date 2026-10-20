#pragma once
#include "Renderer.h"
#include "OpenWorldModel.h"
#include <array>
#include <vector>

class ColonyModels
{
public:
    enum Model
    {
        Astronaut,
        Beast,
        House,
        Market,
        PostOffice,
        Observatory,
        Tree,
        Cube,
        Count
    };

    ~ColonyModels();
    void Begin(Colony::Vec camera, bool night);
    void Add(Model model,
             Colony::Vec position,
             float height,
             float sx,
             float sy,
             float sz,
             Color tint = {},
             float angle = 0);
    void Draw();
    void Release();

    bool Ready() const
    {
        return program != 0;
    }

private:
    struct Vertex
    {
        float x, y, z, nx, ny, nz, r, g, b;
    };

    struct Instance
    {
        float x, y, z, sx, sy, sz, r, g, b, angle;
    };

    struct Mesh
    {
        GLint first = 0;
        GLsizei count = 0;
    };

    std::array<Mesh, Count> ranges = {};
    std::array<std::vector<Instance>, Count> instances;
    GLuint program = 0, vao = 0, vertices = 0, objects = 0, depth = 0;
    int depthWidth = 0, depthHeight = 0;
    bool attempted = false;
    Colony::Vec camera;
    bool night = false;
    bool Initialize();
};