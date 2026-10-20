#include "stdafx.h"
#include "ColonyModels.h"
#include "RenderProfiler.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <cstddef>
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
uniform vec2 camera;
out vec3 vNormal;
out vec3 vColor;
out float vHeight;
void main()
{
    float c=cos(angle),s=sin(angle);
    mat3 rotation=mat3(c,0,s, 0,1,0, -s,0,c);
    vec3 world=rotation*(position*size)+location;
    vec3 rel=world-vec3(camera.x,0,camera.y);
    vec2 screen=vec2(530+(rel.x-rel.z)*32,390+(rel.x+rel.z)*18.475-rel.y*36.95);
    gl_Position=vec4(screen.x/640-1,1-screen.y/400,-(rel.x+rel.z+rel.y)/128,1);
    vNormal=normalize(rotation*(normal/size));
    vColor=color*mix(vec3(1),tint,.5);
    vHeight=world.y;
}
)GLSL";
    const char* FragmentSource = R"GLSL(
#version 330 core
in vec3 vNormal;
in vec3 vColor;
in float vHeight;
uniform float night;
layout(location=0) out vec4 scene;
layout(location=1) out vec4 emission;
void main()
{
    vec3 n=normalize(vNormal);
    float sun=max(dot(n,normalize(vec3(-.45,1,.35))),0);
    float rim=max(dot(n,normalize(vec3(1,.2,-1))),0);
    vec3 light=mix(vec3(.36,.43,.43)+sun*vec3(.8,.77,.62),
                   vec3(.19,.26,.34)+sun*vec3(.24,.3,.35),night);
    vec3 rgb=vColor*light+rim*.05;
    bool windowLight=vColor.r>.7 && vColor.g>.45 && vColor.b<.6;
    vec3 glow=windowLight ? vColor*.5 : vec3(0);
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

ColonyModels::~ColonyModels()
{
    Release();
}

bool ColonyModels::Initialize()
{
    attempted = true;
    std::vector<Vertex> geometry;
    const wchar_t* names[] = {L"Astronaut",
                              L"Beast",
                              L"House",
                              L"Market",
                              L"PostOffice",
                              L"Observatory",
                              L"Tree",
                              L"Cube"};
    for (int model = 0; model < Count; ++model)
    {
        std::ifstream file((Directory() + L"Assets/Models/" + names[model] + L".obj").c_str());
        if (!file)
        {
            std::cerr << "[Models] Missing OBJ asset\n";
            return false;
        }
        std::vector<Vertex> source;
        std::vector<std::array<float, 3>> normals;
        ranges[model].first = static_cast<GLint>(geometry.size());
        std::string line;
        while (std::getline(file, line))
        {
            std::istringstream stream(line);
            std::string tag;
            stream >> tag;
            if (tag == "v")
            {
                Vertex v = {};
                stream >> v.x >> v.y >> v.z >> v.r >> v.g >> v.b;
                source.push_back(v);
            }
            else if (tag == "vn")
            {
                std::array<float, 3> n;
                stream >> n[0] >> n[1] >> n[2];
                normals.push_back(n);
            }
            else if (tag == "f")
            {
                std::string token;
                for (int j = 0; j < 3; ++j)
                {
                    stream >> token;
                    const auto split = token.find("//");
                    if (split == std::string::npos)
                    {
                        return false;
                    }
                    const int index = std::stoi(token.substr(0, split)) - 1;
                    const int ni = std::stoi(token.substr(split + 2)) - 1;
                    if (index < 0 || index >= static_cast<int>(source.size()) || ni < 0 ||
                        ni >= static_cast<int>(normals.size()))
                    {
                        return false;
                    }
                    Vertex v = source[index];
                    v.nx = normals[ni][0];
                    v.ny = normals[ni][1];
                    v.nz = normals[ni][2];
                    geometry.push_back(v);
                }
            }
        }
        ranges[model].count = static_cast<GLsizei>(geometry.size()) - ranges[model].first;
        if (ranges[model].count == 0)
        {
            return false;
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
    glGenRenderbuffers(1, &depth);
    RenderProfiler::Upload(geometry.size() * sizeof(Vertex), true);
    std::cout << "[Models] Loaded 8 OBJ assets with normals and depth lighting\n";
    return true;
}

void ColonyModels::Begin(Colony::Vec focus, bool dark)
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

void ColonyModels::Add(
    Model model, Colony::Vec p, float height, float sx, float sy, float sz, Color tint, float angle)
{
    instances[model].push_back({static_cast<float>(p.x),
                                height,
                                static_cast<float>(p.y),
                                sx,
                                sy,
                                sz,
                                tint.r,
                                tint.g,
                                tint.b,
                                angle});
}

void ColonyModels::Draw()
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
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glClearDepth(1);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_BLEND);
    glUseProgram(program);
    glUniform2f(glGetUniformLocation(program, "camera"),
                static_cast<float>(camera.x),
                static_cast<float>(camera.y));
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

void ColonyModels::Release()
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
