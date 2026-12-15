#pragma once
#include <string>
#include <vector>
#include <map>
#include <array>
#include "Dependencies/glew.h"
#include "PostProcess.h"
#include "MeshCache.h"

struct Point
{
    float x, y;
};

struct Color
{
    float r, g, b, a, emission;

    Color(float red = 1, float green = 1, float blue = 1, float alpha = 1, float glow = 0)
        : r(red),
          g(green),
          b(blue),
          a(alpha),
          emission(glow)
    {
    }
};

enum class UiImage
{
    Panel = 1,
    Icons,
    Passion,
    Button
};

// 1280×800 논리 화면에 사각형과 글자를 그린다. 제출 순서대로 겹쳐 HUD를 표현한다.
class Renderer
{
public:
    Renderer(int width, int height);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool IsInitialized() const
    {
        return initialized;
    }

    void Resize(int width, int height);
    void Begin(Color background);
    void BeginOverlay(); // 월드 후처리를 먼저 합성한 뒤 선명한 HUD 그리기로 전환한다.
    void End();

    PostProcessSettings& Effects()
    {
        return post.settings;
    }

    void Rect(float x, float y, float width, float height, Color color);
    void Line(Point from, Point to, float thickness, Color color);
    void Ellipse(Point center, float rx, float ry, float thickness, Color color);

    void FlushBatch()
    {
        Flush();
    } // 3D 초상화와 HUD를 순서대로 합성할 때 사용한다.

    void Text(float x, float y, const std::wstring& text, float size, Color color);
    float TextWidth(const std::wstring& text, float size);
    bool Image(UiImage image,
               float x,
               float y,
               float width,
               float height,
               std::array<float, 4> uv = {0, 0, 1, 1},
               Color tint = {});

private:
    struct Instance
    {
        float xx, xy, yx, yy;
        float x, y, reserved, emission;
        float r, g, b, a;
        float u0, v0, u1, v1;
    };

    // 정점과 오브젝트 번호만 보내고, 실제 데이터는 GPU 텍스처 버퍼에서 찾아 사용한다.
    struct TriangleInstance
    {
        std::uint32_t vertex, object;
    };

    struct Glyph
    {
        float u, v, advance;
    };

    static void AppendQuad(MeshData& data, Point a, Point b, Point c, Point d);
    void DrawMesh(MeshHandle mesh, Point position, float scaleX, float scaleY, Color tint);
    void Submit(MeshHandle mesh, Instance instance);
    MeshCache meshes;
    MeshHandle unitQuad = InvalidMesh;
    GLuint meshBuffer = 0, meshTexture = 0, instanceBuffer = 0, instanceTexture = 0;
    std::size_t uploadedMeshVertices = 0;
    GLint maximumBufferTexels = 0;
    std::vector<Instance> instances;
    std::vector<TriangleInstance> triangles;
    Glyph GetGlyph(wchar_t character);
    GLuint Compile(GLenum type, const std::string& source);
    void Flush();
    PostProcess post;
    bool initialized = false, overlayPhase = false, linearBatch = false, atlasDirty = false;
    GLint linearLocation = -1;
    GLuint program = 0, buffer = 0, vao = 0, atlas = 0;
    std::array<GLuint, 4> uiImages = {};
    int viewportX = 0, viewportY = 0, viewportWidth = 1280, viewportHeight = 800;
    std::map<wchar_t, Glyph> glyphs;
    std::wstring privateFontPath;
    void* fontDC = nullptr;
    void* fontBitmap = nullptr;
    void* fontHandle = nullptr;
    void* oldBitmap = nullptr;
    void* oldFont = nullptr;
    void* fontPixels = nullptr;
};
