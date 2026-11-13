#include "stdafx.h"
#include "BlenderModels.h"
#include "RenderProfiler.h"
#include <fstream>
#include <iostream>
#include <cstddef>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <windows.h>

namespace
{
    const char* VertexSource = R"GLSL(
#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 color;
layout(location=3) in vec3 location;
layout(location=4) in vec3 size;
layout(location=5) in vec3 tint;
layout(location=6) in float angle;
layout(location=7) in vec3 skinColor;
layout(location=8) in vec3 hairColor;
layout(location=9) in vec3 primaryColor;
layout(location=10) in vec3 secondaryColor;
layout(location=11) in vec3 accentColor;
layout(location=12) in float material;
layout(location=13) in float opacity;
layout(location=14) in float glow;
out vec3 vNormal;
out vec3 vColor;
out float vOpacity;
out float vGlow;
void main()
{
    float c=cos(angle),s=sin(angle);
    mat3 rotation=mat3(c,0,s, 0,1,0, -s,0,c);
    vec3 world=rotation*(position*size)+location;
    vec3 rel=world; // 위치는 CPU에서 이미 카메라 상대 좌표로 변환했다.
    vec2 screen=vec2(530+(rel.x-rel.z)*32,390+(rel.x+rel.z)*18.475-rel.y*36.95);
    gl_Position=vec4(screen.x/640-1,1-screen.y/400,-(rel.x+rel.z+rel.y)/128,1);
    vNormal=normalize(rotation*(normal/size));
    vec3 base=color;
    if(material>.5 && material<1.5) base=skinColor;
    else if(material<2.5 && material>1.5) base=hairColor;
    else if(material<3.5 && material>2.5) base=primaryColor;
    else if(material<4.5 && material>3.5) base=secondaryColor;
    else if(material<5.5 && material>4.5) base=accentColor;
    vColor=base*tint;
    vOpacity=opacity;
    vGlow=glow;
}
)GLSL";
    const char* FragmentSource = R"GLSL(
#version 330 core
in vec3 vNormal;
in vec3 vColor;
in float vOpacity;
in float vGlow;
uniform float night;
layout(location=0) out vec4 scene;
layout(location=1) out vec4 emission;
void main()
{
    // 투명도를 규칙적인 픽셀 패턴으로 표현해 모델별 정렬 없이 바이저 속 얼굴을 드러낸다.
    if(vOpacity<1.)
    {
        const int bayer[16]=int[16](0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5);
        ivec2 pixel=ivec2(gl_FragCoord.xy)%4;
        if(vOpacity<(float(bayer[pixel.y*4+pixel.x])+.5)/16.) discard;
    }
    vec3 n=normalize(vNormal);
    float sun=max(dot(n,normalize(vec3(-.45,1,.35))),0);
    float rim=max(dot(n,normalize(vec3(1,.2,-1))),0);
    vec3 light=mix(vec3(.36,.43,.43)+sun*vec3(.8,.77,.62),
                   vec3(.19,.26,.34)+sun*vec3(.24,.3,.35),night);
    vec3 rgb=vColor*light+rim*.05;
    vec3 glow=pow(max(vColor,vec3(0)),vec3(2.2))*vGlow;
    scene=vec4(pow(max(rgb,vec3(0)),vec3(2.2))+glow,1);
    emission=vec4(glow,1);
}
)GLSL";

    GLuint Shader(GLenum type, const char* code)
    {
        GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &code, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok)
        {
            char log[4096] = {};
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::cerr << "[Models] " << log << '\n';
            glDeleteShader(shader);
            return 0;
        }
        return shader;
    }

    std::wstring Directory()
    {
        wchar_t path[32768] = {};
        GetModuleFileNameW(nullptr, path, 32768);
        std::wstring directory(path);
        return directory.substr(0, directory.find_last_of(L"\\/") + 1);
    }
}

BlenderModels::~BlenderModels()
{
    Release();
}

bool BlenderModels::Initialize()
{
    attempted = true;
    std::vector<Vertex> geometry;
    static_assert(sizeof(Vertex) == 48, "Blender vertex format");
    static_assert(sizeof(Instance) == 100, "Blender instance format");
    static_assert(sizeof(Mesh) == 8, "Blender mesh range format");
    static_assert(sizeof(Appearance) == 96, "Blender appearance format");
    std::ifstream file((Directory() + L"Assets/Models/BlenderRuntime/models.bin").c_str(),
                       std::ios::binary);
    char magic[4] = {};
    std::uint32_t header[4] = {};
    file.read(magic, sizeof(magic));
    file.read(reinterpret_cast<char*>(header), sizeof(header));
    if (!file || std::memcmp(magic, "LOBM", 4) != 0 || header[0] != 2 || header[1] != Count ||
        header[2] == 0 || header[2] > 1000000 || header[3] != appearances.size())
    {
        std::cerr << "[Models] Missing/invalid BlenderRuntime/models.bin. "
                     "Prepare with node Tools/PrepareBlenderModels.mjs, then rebuild.\n";
        return false;
    }
    // 파일을 그대로 구조체에 읽으므로 헤더와 각 배열 범위를 검증한 후 GPU에 업로드한다.
    geometry.resize(header[2]);
    file.read(reinterpret_cast<char*>(ranges.data()), sizeof(ranges));
    file.read(reinterpret_cast<char*>(geometry.data()), geometry.size() * sizeof(Vertex));
    file.read(reinterpret_cast<char*>(appearances.data()), sizeof(appearances));
    // 바이너리 v2의 모델 이름도 끝까지 읽어 형식과 UTF-8 데이터가 올바른지 검사한다.
    for (int i = 0; i < Count; ++i)
    {
        std::uint8_t bytes = 0;
        std::array<char, 128> utf8;
        std::array<wchar_t, 128> wide;
        file.read(reinterpret_cast<char*>(&bytes), sizeof(bytes));
        if (!file || bytes == 0 || bytes > utf8.size() || !file.read(utf8.data(), bytes))
        {
            std::cerr << "[Models] Missing model label data\n";
            return false;
        }
        const int length = MultiByteToWideChar(CP_UTF8,
                                               MB_ERR_INVALID_CHARS,
                                               utf8.data(),
                                               bytes,
                                               wide.data(),
                                               static_cast<int>(wide.size()));
        if (length == 0)
        {
            std::cerr << "[Models] Invalid model label data\n";
            return false;
        }
    }
    if (!file || file.peek() != std::char_traits<char>::eof())
    {
        std::cerr << "[Models] Truncated or incompatible Blender model data\n";
        return false;
    }
    std::size_t end = 0;
    for (const auto& range : ranges)
    {
        if (range.first < 0 || static_cast<std::size_t>(range.first) != end || range.count <= 0 ||
            range.count % 3 != 0 || static_cast<std::size_t>(range.count) > geometry.size() - end)
        {
            return false;
        }
        end += range.count;
    }
    if (end != geometry.size())
    {
        return false;
    }
    for (const auto& vertex : geometry)
    {
        const float values[] = {vertex.x,
                                vertex.y,
                                vertex.z,
                                vertex.nx,
                                vertex.ny,
                                vertex.nz,
                                vertex.r,
                                vertex.g,
                                vertex.b,
                                vertex.material,
                                vertex.opacity,
                                vertex.glow};
        if (!std::all_of(std::begin(values),
                         std::end(values),
                         [](float v)
                         {
                             return std::isfinite(v);
                         }) ||
            vertex.material < 0 || vertex.material > 5 || vertex.opacity < 0 || vertex.opacity > 1)
        {
            return false;
        }
    }
    for (const auto& appearance : appearances)
    {
        for (const int part : appearance.parts)
        {
            if (part != -1 && (part < PartBegin || part >= PartEnd))
            {
                return false;
            }
        }
        for (const float value : appearance.palette)
        {
            if (!std::isfinite(value) || value < 0 || value > 1)
            {
                return false;
            }
        }
    }
    GLuint vs = Shader(GL_VERTEX_SHADER, VertexSource),
           fs = Shader(GL_FRAGMENT_SHADER, FragmentSource);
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
        return false;
    }
    program = glCreateProgram();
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
        std::cerr << "[Models] Shader link failed: " << log << '\n';
        Release();
        return false;
    }
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vertices);
    glBindBuffer(GL_ARRAY_BUFFER, vertices);
    glBufferData(
        GL_ARRAY_BUFFER, geometry.size() * sizeof(Vertex), geometry.data(), GL_STATIC_DRAW);
    for (int i = 0; i < 3; ++i)
    {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(
            i,
            3,
            GL_FLOAT,
            GL_FALSE,
            sizeof(Vertex),
            reinterpret_cast<void*>(static_cast<std::size_t>(i) * 3 * sizeof(float)));
    }
    for (int i = 0; i < 3; ++i)
    {
        glEnableVertexAttribArray(12 + i);
        glVertexAttribPointer(12 + i,
                              1,
                              GL_FLOAT,
                              GL_FALSE,
                              sizeof(Vertex),
                              reinterpret_cast<void*>((9 + i) * sizeof(float)));
    }
    glGenBuffers(1, &objects);
    glBindBuffer(GL_ARRAY_BUFFER, objects);
    for (int i = 0; i < 4; ++i)
    {
        glEnableVertexAttribArray(i + 3);
        glVertexAttribPointer(
            i + 3,
            i == 3 ? 1 : 3,
            GL_FLOAT,
            GL_FALSE,
            sizeof(Instance),
            reinterpret_cast<void*>(static_cast<std::size_t>(i) * 3 * sizeof(float)));
        glVertexAttribDivisor(i + 3, 1);
    }
    for (int i = 0; i < 5; ++i)
    {
        glEnableVertexAttribArray(7 + i);
        glVertexAttribPointer(
            7 + i,
            3,
            GL_FLOAT,
            GL_FALSE,
            sizeof(Instance),
            reinterpret_cast<void*>(offsetof(Instance, palette) + i * 3 * sizeof(float)));
        glVertexAttribDivisor(7 + i, 1);
    }
    glGenRenderbuffers(1, &depth);
    RenderProfiler::Upload(geometry.size() * sizeof(Vertex), true);
    std::cout << "[Models] Loaded Blender exports: " << Count
              << " authored meshes; 210 resident appearances, " << geometry.size() / 3
              << " triangles\n";
    return true;
}

void BlenderModels::Begin(WorldPosition focus, bool dark)
{
    camera = focus;
    night = dark;
    if (!attempted)
    {
        Initialize();
    }
    for (auto& list : instances)
    {
        list.clear();
    }
}

void BlenderModels::Add(Model model,
                        WorldPosition p,
                        float height,
                        float sx,
                        float sy,
                        float sz,
                        Color tint,
                        float angle)
{
    // 큰 월드 좌표에서 float 정밀도가 떨어지지 않도록 double 상태에서 카메라 위치를 뺀다.
    instances[model].push_back({static_cast<float>(p.x - camera.x),
                                height,
                                static_cast<float>(p.y - camera.y),
                                sx,
                                sy,
                                sz,
                                .5f + .5f * tint.r,
                                .5f + .5f * tint.g,
                                .5f + .5f * tint.b,
                                angle,
                                {}});
}

void BlenderModels::AddResident(int agentId, WorldPosition p, float height, float angle)
{
    if (!Ready())
    {
        return;
    }
    // 외형 ID는 Blender 카탈로그의 항목이다. NPC 직업이나 게임 규칙과는 연결하지 않는다.
    const auto& appearance = appearances[agentId >= 0 && agentId < 211 ? agentId : 0];
    for (std::size_t slot = 0; slot < appearance.parts.size(); ++slot)
    {
        const int part = appearance.parts[slot];
        // 현재 캐릭터 에셋은 헬멧을 사용하므로 머리카락 파츠를 숨긴다.
        if (slot == 1 || part < 0)
        {
            continue;
        }
        auto& list = instances[part];
        list.push_back({static_cast<float>(p.x - camera.x),
                        height,
                        static_cast<float>(p.y - camera.y),
                        1,
                        1,
                        1,
                        1,
                        1,
                        1,
                        angle,
                        appearance.palette});
    }
}

void BlenderModels::Draw()
{
    if (!program)
    {
        return;
    }
    GLint viewport[4], framebuffer = 0;
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
    if (framebuffer != 0)
    {
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        if (depthWidth != viewport[2] || depthHeight != viewport[3])
        {
            depthWidth = viewport[2];
            depthHeight = viewport[3];
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, depthWidth, depthHeight);
        }
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    }
    // 3D 깊이 테스트로 앞의 모델이 뒤의 모델을 가리게 해 2.5D 장면의 겹침을 처리한다.
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glClearDepth(1);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_BLEND);
    glUseProgram(program);
    glUniform1f(glGetUniformLocation(program, "night"), night ? 1.f : 0.f);
    glBindVertexArray(vao);
    for (int i = 0; i < Count; ++i)
    {
        const auto& list = instances[i];
        if (list.empty())
        {
            continue;
        }
        glBindBuffer(GL_ARRAY_BUFFER, objects);
        glBufferData(GL_ARRAY_BUFFER, list.size() * sizeof(Instance), list.data(), GL_STREAM_DRAW);
        RenderProfiler::Upload(list.size() * sizeof(Instance), false);
        RenderProfiler::DrawArraysInstanced(
            GL_TRIANGLES, ranges[i].first, ranges[i].count, static_cast<GLsizei>(list.size()));
    }
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void BlenderModels::Release()
{
    if (depth)
    {
        glDeleteRenderbuffers(1, &depth);
    }
    if (objects)
    {
        glDeleteBuffers(1, &objects);
    }
    if (vertices)
    {
        glDeleteBuffers(1, &vertices);
    }
    if (vao)
    {
        glDeleteVertexArrays(1, &vao);
    }
    if (program)
    {
        glDeleteProgram(program);
    }
    depth = objects = vertices = vao = program = 0;
}
