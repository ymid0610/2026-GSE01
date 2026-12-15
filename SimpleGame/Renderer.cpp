#include "stdafx.h"
#include "RenderProfiler.h"
#include "Renderer.h"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowscodecs.lib")
#include <algorithm>
#include <fstream>
#include <iterator>
#include <iostream>
#include <cstddef>
#include <cmath>

namespace
{
    std::array<GLuint, 4> LoadUiImages()
    {
        using Microsoft::WRL::ComPtr;
        std::array<GLuint, 4> textures{};
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(com) && com != RPC_E_CHANGED_MODE)
        {
            return textures;
        }

        wchar_t executable[32768] = {};
        GetModuleFileNameW(nullptr, executable, 32768);
        const std::wstring path(executable);
        const auto directory = path.substr(0, path.find_last_of(L"\\/") + 1);
        const wchar_t* files[] = {L"terminal-panel-v2.png",
                                  L"interface-icons-v1.png",
                                  L"passion-badges-v1.png",
                                  L"terminal-button-v2.png"};
        {
            ComPtr<IWICImagingFactory> factory;
            if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,
                                           nullptr,
                                           CLSCTX_INPROC_SERVER,
                                           IID_PPV_ARGS(factory.GetAddressOf()))))
            {
                for (std::size_t i = 0; i < textures.size(); ++i)
                {
                    const auto file = directory + L"Assets/UI/LostOrbit/Sprites/" + files[i];
                    ComPtr<IWICBitmapDecoder> decoder;
                    ComPtr<IWICBitmapFrameDecode> frame;
                    ComPtr<IWICFormatConverter> converter;
                    UINT width = 0, height = 0;
                    if (FAILED(factory->CreateDecoderFromFilename(file.c_str(),
                                                                  nullptr,
                                                                  GENERIC_READ,
                                                                  WICDecodeMetadataCacheOnLoad,
                                                                  &decoder)) ||
                        FAILED(decoder->GetFrame(0, &frame)) ||
                        FAILED(frame->GetSize(&width, &height)) || !width || !height ||
                        width > 8192 || height > 8192 ||
                        FAILED(factory->CreateFormatConverter(&converter)) ||
                        FAILED(converter->Initialize(frame.Get(),
                                                     GUID_WICPixelFormat32bppRGBA,
                                                     WICBitmapDitherTypeNone,
                                                     nullptr,
                                                     0,
                                                     WICBitmapPaletteTypeCustom)))
                    {
                        std::wcerr << L"[UI] Texture unavailable: " << file << L'\n';
                        continue;
                    }
                    std::vector<unsigned char> pixels(width * height * 4);
                    if (FAILED(converter->CopyPixels(
                            nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data())))
                    {
                        continue;
                    }
                    glGenTextures(1, &textures[i]);
                    glBindTexture(GL_TEXTURE_2D, textures[i]);
                    glTexImage2D(GL_TEXTURE_2D,
                                 0,
                                 GL_RGBA8,
                                 width,
                                 height,
                                 0,
                                 GL_RGBA,
                                 GL_UNSIGNED_BYTE,
                                 pixels.data());
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                    glGenerateMipmap(GL_TEXTURE_2D);
                }
            }
        }
        if (SUCCEEDED(com))
        {
            CoUninitialize();
        }
        return textures;
    }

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
    static_assert(sizeof(Instance) == 64, "Instance TBO must contain four RGBA32F texels");
    static_assert(sizeof(TriangleInstance) == 8,
                  "Triangle references must contain two uint32 values");
    Resize(width, height);
    GLuint vs = Compile(GL_VERTEX_SHADER, ReadShader(L"InstancedMesh.vs"));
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
    glUniform1i(glGetUniformLocation(program, "u_Panel"), 3);
    glUniform1i(glGetUniformLocation(program, "u_Icons"), 4);
    glUniform1i(glGetUniformLocation(program, "u_Passion"), 5);
    glUniform1i(glGetUniformLocation(program, "u_Button"), 6);
    uiImages = LoadUiImages();
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glEnableVertexAttribArray(0);
    glVertexAttribIPointer(0, 2, GL_UNSIGNED_INT, sizeof(TriangleInstance), nullptr);
    glVertexAttribDivisor(0, 1);
    glGenBuffers(1, &meshBuffer);
    glGenTextures(1, &meshTexture);
    glGenBuffers(1, &instanceBuffer);
    glGenTextures(1, &instanceTexture);
    glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &maximumBufferTexels);
    RenderProfiler::Event("gpu_limit",
                          "max_texture_buffer_texels=" + std::to_string(maximumBufferTexels));
    meshes.SetVertexLimit(static_cast<std::size_t>(maximumBufferTexels) / 3);
    glUniform1i(glGetUniformLocation(program, "u_Mesh"), 1);
    glUniform1i(glGetUniformLocation(program, "u_Instances"), 2);
    unitQuad = meshes.Get("unit-quad:v1",
                          []
                          {
                              MeshData data;
                              AppendQuad(data, {0, 0}, {1, 0}, {1, 1}, {0, 1});
                              return data;
                          });
    glGenTextures(1, &atlas);
    glBindTexture(GL_TEXTURE_2D, atlas);
    std::vector<unsigned char> empty(2048 * 2048, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 2048, 2048, 0, GL_RED, GL_UNSIGNED_BYTE, empty.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 3);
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
    // 시스템 설치 없이 이 프로세스에만 공식 배포 TTF를 등록한다.
    wchar_t executable[32768] = {};
    GetModuleFileNameW(nullptr, executable, 32768);
    const std::wstring executablePath(executable);
    privateFontPath = executablePath.substr(0, executablePath.find_last_of(L"\\/") + 1) +
                      L"Assets/Fonts/GyeonggiTitleMedium.ttf";
    const bool bundledFont = AddFontResourceExW(privateFontPath.c_str(), FR_PRIVATE, nullptr) > 0;
    if (!bundledFont)
    {
        std::wcerr << L"[UI] Bundled font unavailable: " << privateFontPath << L'\n';
        privateFontPath.clear();
    }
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
                             bundledFont ? L"경기천년제목 Medium" : L"Malgun Gothic");
    if (!dc || !fontBitmap || !fontHandle)
    {
        return;
    }
    oldBitmap = SelectObject(dc, static_cast<HBITMAP>(fontBitmap));
    oldFont = SelectObject(dc, static_cast<HFONT>(fontHandle));
    wchar_t selectedFace[LF_FACESIZE] = {};
    GetTextFaceW(dc, LF_FACESIZE, selectedFace);
    std::cout << "[UI] Font: "
              << (std::wstring(selectedFace) == L"경기천년제목 Medium" ? "GyeonggiTitle Medium"
                                                                       : "fallback")
              << '\n';
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkColor(dc, RGB(0, 0, 0));
    SetBkMode(dc, OPAQUE);
    instances.reserve(8192);
    triangles.reserve(65536);
    initialized = vao && buffer && atlas && meshBuffer && instanceBuffer && meshTexture &&
                  instanceTexture && unitQuad != InvalidMesh && post.IsInitialized();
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
    if (!privateFontPath.empty())
    {
        RemoveFontResourceExW(privateFontPath.c_str(), FR_PRIVATE, nullptr);
    }
    glDeleteTextures(static_cast<GLsizei>(uiImages.size()), uiImages.data());
    if (atlas)
    {
        glDeleteTextures(1, &atlas);
    }
    if (meshTexture)
    {
        glDeleteTextures(1, &meshTexture);
    }
    if (instanceTexture)
    {
        glDeleteTextures(1, &instanceTexture);
    }
    if (meshBuffer)
    {
        glDeleteBuffers(1, &meshBuffer);
    }
    if (instanceBuffer)
    {
        glDeleteBuffers(1, &instanceBuffer);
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
    RenderProfiler::Event("viewport",
                          std::to_string(viewportWidth) + "x" + std::to_string(viewportHeight));
}

void Renderer::Begin(Color c)
{
    RenderProfiler::Settings(post.IsReady(),
                             post.settings.enabled,
                             post.settings.compact,
                             post.settings.exposure,
                             post.settings.bloomStrength,
                             post.settings.edgeBlurStrength,
                             post.settings.vignetteStrength,
                             viewportWidth,
                             viewportHeight);
    instances.clear();
    triangles.clear();
    RenderProfiler::SetPass(RenderProfiler::Pass::World);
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
    // 모아 둔 UI 데이터를 GPU에 한 번에 보내 드로콜 수를 줄인다.
    if (!initialized || triangles.empty())
    {
        return;
    }
    RenderProfiler::SetPass(overlayPhase ? RenderProfiler::Pass::Hud : RenderProfiler::Pass::World);
    glUseProgram(program);
    glUniform1i(linearLocation, linearBatch ? 1 : 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas);
    if (atlasDirty)
    {
        glGenerateMipmap(GL_TEXTURE_2D);
        atlasDirty = false;
    }
    for (std::size_t i = 0; i < uiImages.size(); ++i)
    {
        glActiveTexture(GL_TEXTURE3 + static_cast<GLenum>(i));
        glBindTexture(GL_TEXTURE_2D, uiImages[i]);
    }
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_BUFFER, meshTexture);
    glBindBuffer(GL_TEXTURE_BUFFER, meshBuffer);
    if (uploadedMeshVertices != meshes.Vertices().size())
    {
        const auto bytes = meshes.Vertices().size() * sizeof(MeshVertex);
        glBufferData(GL_TEXTURE_BUFFER, bytes, meshes.Vertices().data(), GL_STATIC_DRAW);
        glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, meshBuffer);
        uploadedMeshVertices = meshes.Vertices().size();
        RenderProfiler::Upload(bytes, true);
    }
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_BUFFER, instanceTexture);
    glBindBuffer(GL_TEXTURE_BUFFER, instanceBuffer);
    glBufferData(
        GL_TEXTURE_BUFFER, instances.size() * sizeof(Instance), instances.data(), GL_STREAM_DRAW);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, instanceBuffer);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER,
                 triangles.size() * sizeof(TriangleInstance),
                 triangles.data(),
                 GL_STREAM_DRAW);
    RenderProfiler::Upload(
        instances.size() * sizeof(Instance) + triangles.size() * sizeof(TriangleInstance), false);
    RenderProfiler::Batch(instances.size(), triangles.size());
    RenderProfiler::DrawArraysInstanced(GL_TRIANGLES, 0, 3, static_cast<GLsizei>(triangles.size()));
    glActiveTexture(GL_TEXTURE0);
    instances.clear();
    triangles.clear();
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
}

void Renderer::End()
{
    if (!overlayPhase)
    {
        BeginOverlay();
    }
    Flush();
}

void Renderer::AppendQuad(MeshData& data, Point a, Point b, Point c, Point d)
{
    const Point points[] = {a, b, c, a, c, d};
    for (Point point : points)
    {
        MeshVertex vertex;
        vertex.x = point.x;
        vertex.y = point.y;
        data.push_back(vertex);
    }
}

void Renderer::Submit(MeshHandle mesh, Instance instance)
{
    const MeshRange range = meshes.Range(mesh);
    if (range.vertexCount == 0)
    {
        return;
    }
    if ((instances.size() + 1) * 4 > static_cast<std::size_t>(maximumBufferTexels))
    {
        RenderProfiler::Event("batch_split", "Instance texture buffer capacity reached");
        Flush();
    }
    const auto object = static_cast<std::uint32_t>(instances.size());
    instances.push_back(instance);
    // 반투명 UI의 겹침이 달라지지 않도록 제출 순서를 유지한다.
    for (std::uint32_t vertex = 0; vertex < range.vertexCount; vertex += 3)
    {
        triangles.push_back({range.firstVertex + vertex, object});
    }
}

void Renderer::DrawMesh(MeshHandle mesh, Point position, float scaleX, float scaleY, Color tint)
{
    Submit(mesh,
           {scaleX,
            0,
            0,
            scaleY,
            position.x,
            position.y,
            0,
            tint.emission,
            tint.r,
            tint.g,
            tint.b,
            tint.a,
            -1,
            -1,
            -1,
            -1});
}

void Renderer::Rect(float x, float y, float w, float h, Color color)
{
    DrawMesh(unitQuad, {x, y}, w, h, color);
}

Renderer::Glyph Renderer::GetGlyph(wchar_t character)
{
    // Windows 글꼴로 문자를 만든 뒤 아틀라스에 캐시해 같은 글자를 다시 만들지 않는다.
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
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, 64, 48, GL_RED, GL_UNSIGNED_BYTE, alpha);
    Glyph glyph = {x / 2048.f, y / 2048.f, static_cast<float>(extent.cx)};
    glyphs.emplace(character, glyph);
    atlasDirty = true;
    return glyph;
}

bool Renderer::Image(UiImage image,
                     float x,
                     float y,
                     float width,
                     float height,
                     std::array<float, 4> uv,
                     Color color)
{
    const auto texture = static_cast<int>(image);
    if (!uiImages[texture - 1])
    {
        return false;
    }
    Submit(unitQuad,
           {width,
            0,
            0,
            height,
            x,
            y,
            static_cast<float>(texture),
            0,
            color.r,
            color.g,
            color.b,
            color.a,
            uv[0],
            uv[1],
            uv[2],
            uv[3]});
    return true;
}

float Renderer::TextWidth(const std::wstring& text, float size)
{
    float width = 0;
    for (wchar_t character : text)
    {
        width += GetGlyph(character).advance;
    }
    return width * size / 32.f;
}

void Renderer::Text(float x, float y, const std::wstring& text, float size, Color color)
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
        float right = x + 64 * scale, bottom = y + 48 * scale, u = g.u + 64 / 2048.f,
              v = g.v + 48 / 2048.f;
        Submit(unitQuad,
               {right - x,
                0,
                0,
                bottom - y,
                x,
                y,
                0,
                color.emission,
                color.r,
                color.g,
                color.b,
                color.a,
                g.u,
                g.v,
                u,
                v});
        x += g.advance * scale;
    }
}

void Renderer::Line(Point from, Point to, float thickness, Color color)
{
    const float dx = to.x - from.x, dy = to.y - from.y;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length < .0001f)
    {
        return;
    }
    const float nx = -dy / length * thickness, ny = dx / length * thickness;
    Submit(unitQuad,
           {dx,
            nx,
            dy,
            ny,
            from.x - nx * .5f,
            from.y - ny * .5f,
            0,
            color.emission,
            color.r,
            color.g,
            color.b,
            color.a,
            -1,
            -1,
            -1,
            -1});
}

void Renderer::Ellipse(Point center, float rx, float ry, float thickness, Color color)
{
    constexpr int Segments = 96;
    Point previous{center.x + rx, center.y};
    for (int i = 1; i <= Segments; ++i)
    {
        const float angle = i * 6.283185307f / Segments;
        const Point next{center.x + std::cos(angle) * rx, center.y + std::sin(angle) * ry};
        Line(previous, next, thickness, color);
        previous = next;
    }
}
