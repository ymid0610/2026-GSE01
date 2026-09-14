#pragma once
#include <string>
#include <vector>
#include <map>
#include "Dependencies/glew.h"
#include "PostProcess.h"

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

// Painter-ordered triangle batch in a 1280 x 800 logical canvas.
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
    void BeginOverlay(); // Resolve the world before drawing sharp UI.
    void End();

    PostProcessSettings& Effects()
    {
        return post.settings;
    }

    bool EffectsAvailable() const
    {
        return post.IsReady();
    }

    void SetTransform(float scale = 1.f, Point offset = {0, 0});
    void Triangle(Point a, Point b, Point c, Color color);
    void Quad(Point a, Point b, Point c, Point d, Color color);
    void Rect(float x, float y, float width, float height, Color color);
    void Line(Point a, Point b, float width, Color color);
    void Ellipse(Point center, float rx, float ry, Color color, int segments = 40);
    void Ring(Point center, float rx, float ry, float width, Color color);
    void Text(
        float x, float y, const std::wstring& text, float size, Color color, float maxWidth = 0);
    void DrawSolidRect(float x, float y, float z, float size, float r, float g, float b, float a);

private:
    struct Vertex
    {
        float x, y, r, g, b, a, u, v, emission;
    };

    struct Glyph
    {
        float u, v, advance;
    };

    void Add(Point p, Color color, float u = -1, float v = -1);
    Glyph GetGlyph(wchar_t character);
    GLuint Compile(GLenum type, const std::string& source);
    void Flush();
    PostProcess post;
    bool initialized = false, overlayPhase = false, linearBatch = false;
    GLint linearLocation = -1;
    float canvasScale = 1.f;
    Point canvasOffset = {0, 0};
    GLuint program = 0, buffer = 0, vao = 0, atlas = 0;
    int viewportX = 0, viewportY = 0, viewportWidth = 1280, viewportHeight = 800;
    std::vector<Vertex> vertices;
    std::map<wchar_t, Glyph> glyphs;
    void* fontDC = nullptr;
    void* fontBitmap = nullptr;
    void* fontHandle = nullptr;
    void* oldBitmap = nullptr;
    void* oldFont = nullptr;
    void* fontPixels = nullptr;
};
