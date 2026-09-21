#include "stdafx.h"
#include "RenderProfiler.h"
#include "Renderer.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <iostream>
#include <cstddef>

namespace
{
    const float Pi = 3.14159265359f;

    std::string ReadShader(const wchar_t* name)
    {
        wchar_t executable[32768] = {};
        GetModuleFileNameW(nullptr, executable, 32768);
        std::wstring directory(executable);
        directory = directory.substr(0, directory.find_last_of(L"\\/") + 1);
        const std::wstring candidates[] = {directory + L"Shaders/" + name,
                                           std::wstring(L"Shaders/") + name,
                                           std::wstring(L"SimpleGame/Shaders/") + name};
        for (const auto& path : candidates)
        {
            std::ifstream input(path.c_str(), std::ios::binary);
            if (input)
            {
                return std::string(std::istreambuf_iterator<char>(input),
                                   std::istreambuf_iterator<char>());
            }
        }
        std::wcerr << L"Shader missing: " << name << L"\n";
        return {};
    }
}

GLuint Renderer::Compile(GLenum type, const std::string& source)
{
    if (source.empty())
    {
        return 0;
    }
    GLuint shader = glCreateShader(type);
    if (!shader)
    {
        return 0;
    }
    const char* data = source.c_str();
    glShaderSource(shader, 1, &data, nullptr);
    glCompileShader(shader);
    GLint success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        char log[4096] = {};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::cerr << log << '\n';
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

Renderer::Renderer(int width, int height)
{
    Resize(width, height);
    GLuint vs = Compile(GL_VERTEX_SHADER, ReadShader(L"SolidRect.vs"));
    GLuint fs = Compile(GL_FRAGMENT_SHADER, ReadShader(L"SolidRect.fs"));
    if (!vs || !fs)
    {
        if (vs)
        {
            glDeleteShader(vs);
        }
        if (fs)
        {
            glDeleteShader(fs);
        }
        return;
    }
    program = glCreateProgram();
    if (!program)
    {
        glDeleteShader(vs);
        glDeleteShader(fs);
        return;
    }
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked)
    {
        char log[4096] = {};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        std::cerr << log << '\n';
        return;
    }
    linearLocation = glGetUniformLocation(program, "u_Linearize");
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "u_Font"), 0);
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(
        0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, x)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(
        1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, r)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(
        2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, u)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3,
                          1,
                          GL_FLOAT,
                          GL_FALSE,
                          sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, emission)));
    glGenTextures(1, &atlas);
    glBindTexture(GL_TEXTURE_2D, atlas);
    std::vector<unsigned char> empty(2048 * 2048, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 2048, 2048, 0, GL_RED, GL_UNSIGNED_BYTE, empty.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    HDC dc = CreateCompatibleDC(nullptr);
    fontDC = dc;
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = 64;
    info.bmiHeader.biHeight = -48;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    fontBitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &fontPixels, nullptr, 0);
    fontHandle = CreateFontW(-32,
                             0,
                             0,
                             0,
                             FW_NORMAL,
                             FALSE,
                             FALSE,
                             FALSE,
                             DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY,
                             DEFAULT_PITCH,
                             L"Malgun Gothic");
    if (!dc || !fontBitmap || !fontHandle)
    {
        return;
    }
    oldBitmap = SelectObject(dc, static_cast<HBITMAP>(fontBitmap));
    oldFont = SelectObject(dc, static_cast<HFONT>(fontHandle));
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkColor(dc, RGB(0, 0, 0));
    SetBkMode(dc, OPAQUE);
    vertices.reserve(200000);
    initialized = vao && buffer && atlas && post.IsInitialized();
    GetGlyph(L'?');
}

Renderer::~Renderer()
{
    HDC dc = static_cast<HDC>(fontDC);
    if (dc && oldFont)
    {
        SelectObject(dc, static_cast<HFONT>(oldFont));
    }
    if (dc && oldBitmap)
    {
        SelectObject(dc, static_cast<HBITMAP>(oldBitmap));
    }
    if (fontHandle)
    {
        DeleteObject(static_cast<HFONT>(fontHandle));
    }
    if (fontBitmap)
    {
        DeleteObject(static_cast<HBITMAP>(fontBitmap));
    }
    if (dc)
    {
        DeleteDC(dc);
    }
    if (atlas)
    {
        glDeleteTextures(1, &atlas);
    }
    if (buffer)
    {
        glDeleteBuffers(1, &buffer);
    }
    if (vao)
    {
        glDeleteVertexArrays(1, &vao);
    }
    if (program)
    {
        glDeleteProgram(program);
    }
}

void Renderer::Resize(int width, int height)
{
    width = (std::max)(width, 1);
    height = (std::max)(height, 1);
    float scale = (std::min)(width / 1280.f, height / 800.f);
    viewportWidth = (std::max)(1, static_cast<int>(1280 * scale));
    viewportHeight = (std::max)(1, static_cast<int>(800 * scale));
    viewportX = (width - viewportWidth) / 2;
    viewportY = (height - viewportHeight) / 2;
    post.Resize(viewportWidth, viewportHeight);
}

void Renderer::Begin(Color c)
{
    vertices.clear();
    SetTransform();
    overlayPhase = false;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glClearColor(c.r, c.g, c.b, c.a);
    glClear(GL_COLOR_BUFFER_BIT);
    linearBatch = post.IsReady();
    if (linearBatch)
    {
        post.BeginScene();
    }
    else
    {
        glViewport(viewportX, viewportY, viewportWidth, viewportHeight);
    }
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::Flush()
{
    if (!initialized || vertices.empty())
    {
        return;
    }
    glUseProgram(program);
    glUniform1i(linearLocation, linearBatch ? 1 : 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(
        GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STREAM_DRAW);
    RenderProfiler::DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
    vertices.clear();
}

void Renderer::BeginOverlay()
{
    if (overlayPhase)
    {
        return;
    }
    Flush();
    if (post.IsReady())
    {
        post.Composite(viewportX, viewportY, viewportWidth, viewportHeight);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(viewportX, viewportY, viewportWidth, viewportHeight);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    linearBatch = false;
    overlayPhase = true;
    SetTransform();
}

void Renderer::End()
{
    if (!overlayPhase)
    {
        BeginOverlay();
    }
    Flush();
}

void Renderer::SetTransform(float scale, Point offset)
{
    canvasScale = scale;
    canvasOffset = offset;
}

void Renderer::Add(Point p, Color c, float u, float v)
{
    vertices.push_back({p.x * canvasScale + canvasOffset.x,
                        p.y * canvasScale + canvasOffset.y,
                        c.r,
                        c.g,
                        c.b,
                        c.a,
                        u,
                        v,
                        c.emission});
}

void Renderer::Triangle(Point a, Point b, Point c, Color color)
{
    Add(a, color);
    Add(b, color);
    Add(c, color);
}

void Renderer::Quad(Point a, Point b, Point c, Point d, Color color)
{
    Triangle(a, b, c, color);
    Triangle(a, c, d, color);
}

void Renderer::Rect(float x, float y, float w, float h, Color c)
{
    Quad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, c);
}

void Renderer::Line(Point a, Point b, float width, Color color)
{
    float dx = b.x - a.x, dy = b.y - a.y;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < .001f)
    {
        return;
    }
    float nx = -dy / len * width / 2, ny = dx / len * width / 2;
    Quad({a.x + nx, a.y + ny},
         {b.x + nx, b.y + ny},
         {b.x - nx, b.y - ny},
         {a.x - nx, a.y - ny},
         color);
}

void Renderer::Ellipse(Point p, float rx, float ry, Color color, int segments)
{
    for (int i = 0; i < segments; ++i)
    {
        float a = 2 * Pi * i / segments, b = 2 * Pi * (i + 1) / segments;
        Triangle(p,
                 {p.x + std::cos(a) * rx, p.y + std::sin(a) * ry},
                 {p.x + std::cos(b) * rx, p.y + std::sin(b) * ry},
                 color);
    }
}

void Renderer::Ring(Point p, float rx, float ry, float width, Color color)
{
    for (int i = 0; i < 64; ++i)
    {
        float a = 2 * Pi * i / 64, b = 2 * Pi * (i + 1) / 64;
        Line({p.x + std::cos(a) * rx, p.y + std::sin(a) * ry},
             {p.x + std::cos(b) * rx, p.y + std::sin(b) * ry},
             width,
             color);
    }
}

Renderer::Glyph Renderer::GetGlyph(wchar_t character)
{
    auto existing = glyphs.find(character);
    if (existing != glyphs.end())
    {
        return existing->second;
    }
    if (glyphs.size() >= 32 * 42)
    {
        return glyphs.at(L'?');
    }
    HDC dc = static_cast<HDC>(fontDC);
    PatBlt(dc, 0, 0, 64, 48, BLACKNESS);
    TextOutW(dc, 1, 0, &character, 1);
    GdiFlush();
    SIZE extent = {};
    GetTextExtentPoint32W(dc, &character, 1, &extent);
    unsigned char* pixels = static_cast<unsigned char*>(fontPixels);
    unsigned char alpha[64 * 48];
    for (int i = 0; i < 64 * 48; ++i)
    {
        alpha[i] = (std::max)(pixels[i * 4], (std::max)(pixels[i * 4 + 1], pixels[i * 4 + 2]));
    }
    int index = static_cast<int>(glyphs.size()), x = (index % 32) * 64, y = (index / 32) * 48;
    glBindTexture(GL_TEXTURE_2D, atlas);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, 64, 48, GL_RED, GL_UNSIGNED_BYTE, alpha);
    Glyph glyph = {x / 2048.f, y / 2048.f, static_cast<float>(extent.cx)};
    glyphs.emplace(character, glyph);
    return glyph;
}

void Renderer::Text(
    float x, float y, const std::wstring& text, float size, Color color, float maxWidth)
{
    float scale = size / 32.f, left = x;
    for (wchar_t c : text)
    {
        if (c == L'\n')
        {
            x = left;
            y += size * 1.5f;
            continue;
        }
        Glyph g = GetGlyph(c);
        if (maxWidth > 0 && x > left && x + g.advance * scale > left + maxWidth)
        {
            x = left;
            y += size * 1.5f;
        }
        float right = x + 64 * scale, bottom = y + 48 * scale, u = g.u + 64 / 2048.f,
              v = g.v + 48 / 2048.f;
        Add({x, y}, color, g.u, g.v);
        Add({right, y}, color, u, g.v);
        Add({right, bottom}, color, u, v);
        Add({x, y}, color, g.u, g.v);
        Add({right, bottom}, color, u, v);
        Add({x, bottom}, color, g.u, v);
        x += g.advance * scale;
    }
}

void Renderer::DrawSolidRect(
    float x, float y, float, float size, float r, float g, float b, float a)
{
    Rect(640 + x - size / 2, 400 - y - size / 2, size, size, {r, g, b, a});
}
