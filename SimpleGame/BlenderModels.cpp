#include "stdafx.h"
#include "BlenderModels.h"
#include "BuildingCutaway.h"
#include "ChunkWorld.h"
#include "RenderProfiler.h"
#include "ModelTransform.h"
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
layout(location=6) in vec4 orientation;
layout(location=7) in vec3 skinColor;
layout(location=8) in vec3 hairColor;
layout(location=9) in vec3 primaryColor;
layout(location=10) in vec3 secondaryColor;
layout(location=11) in vec3 accentColor;
layout(location=12) in float material;
layout(location=13) in float opacity;
layout(location=14) in float glow;
layout(location=15) in vec3 sixthColor;
uniform vec2 screenOrigin;
uniform vec2 canvasSize;
uniform vec3 projectionScale;
uniform bool portrait;
out vec3 vWorld;
out vec3 vNormal;
out vec3 vColor;
out float vOpacity;
out float vGlow;
void main()
{
    vec4 q=orientation;
    vec3 scaled=position*size;
    vec3 rotated=scaled+2.*cross(q.xyz,cross(q.xyz,scaled)+q.w*scaled);
    vec3 world=rotated+location;
    vec3 rel=world; // 위치는 CPU에서 이미 카메라 상대 좌표로 변환했다.
    vec2 screen=screenOrigin+vec2((rel.x-rel.z)*projectionScale.x,
                                 (rel.x+rel.z)*projectionScale.y-rel.y*projectionScale.z);
    if(portrait) screen=screenOrigin+vec2(rel.x*projectionScale.x,-rel.y*projectionScale.z);
    vWorld=world;
    gl_Position=vec4(screen.x/(canvasSize.x*.5)-1,1-screen.y/(canvasSize.y*.5),
                     (portrait ? -rel.z : -(rel.x+rel.z+rel.y))/128,1);
    vec3 n=normal/size;
    vNormal=normalize(n+2.*cross(q.xyz,cross(q.xyz,n)+q.w*n));
    vec3 base=color;
    if(material>.5 && material<1.5) base=skinColor;
    else if(material<2.5 && material>1.5) base=hairColor;
    else if(material<3.5 && material>2.5) base=primaryColor;
    else if(material<4.5 && material>3.5) base=secondaryColor;
    else if(material<5.5 && material>4.5) base=accentColor;
    else if(material<6.5 && material>5.5) base=sixthColor;
    vColor=base*tint;
    vOpacity=opacity;
    vGlow=glow;
}
)GLSL";
    const char* FragmentSource = R"GLSL(
#version 330 core
in vec3 vWorld;
in vec3 vNormal;
in vec3 vColor;
in float vOpacity;
in float vGlow;
uniform float night;
uniform bool previewLighting;
uniform float glowGain;
uniform int lightCount;
uniform vec4 lightPositionRadius[16];
uniform vec3 lightColor[16];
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
    if(previewLighting)
    {
        scene=vec4(vColor*(.68+.32*max(dot(n,normalize(vec3(-.3,.5,1))),0)),1);
        emission=vec4(0);
        return;
    }
    vec3 rgb=vColor*light+rim*.05;
    vec3 illumination=vec3(0);
    for(int i=0;i<lightCount;++i)
    {
        vec3 delta=lightPositionRadius[i].xyz-vWorld;
        float distance=length(delta);
        float falloff=max(0.,1.-distance/lightPositionRadius[i].w);
        float diffuse=max(dot(n,delta/max(distance,.001)),0.);
        illumination+=lightColor[i]*falloff*falloff*(.12+diffuse);
    }
    vec3 glow=pow(max(vColor,vec3(0)),vec3(2.2))*vGlow*glowGain;
    scene=vec4(pow(max(rgb,vec3(0)),vec3(2.2))+pow(max(vColor,vec3(0)),vec3(2.2))*illumination+glow,1);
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
    static_assert(sizeof(Vertex) == 48 && sizeof(Instance) == 124, "GPU layout");
    static_assert(sizeof(Appearance) == 136 && sizeof(Metadata) == 100, "asset layout");
    static_assert(sizeof(Prefab) == 32 && sizeof(Component) == 120, "prefab layout");
    std::ifstream file((Directory() + L"Assets/Models/BlenderRuntime/models.bin").c_str(),
                       std::ios::binary);
    char magic[4] = {};
    std::array<unsigned int, 6> header = {};
    file.read(magic, 4);
    file.read(reinterpret_cast<char*>(header.data()), sizeof(header));
    if (!file || std::memcmp(magic, "LOV4", 4) != 0 || header[0] != 4 || header[1] != Count ||
        header[2] == 0 || header[2] > 2000000 || header[3] != appearances.size() ||
        header[4] != prefabs.size() || header[5] > 10000)
    {
        std::cerr << "[Models] Invalid v4 data. Run node Tools/PrepareBlenderModels.mjs\n";
        return false;
    }
    geometry.resize(header[2]);
    components.resize(header[5]);
    file.read(reinterpret_cast<char*>(ranges.data()), sizeof(ranges));
    file.read(reinterpret_cast<char*>(geometry.data()), geometry.size() * sizeof(Vertex));
    file.read(reinterpret_cast<char*>(appearances.data()), sizeof(appearances));
    file.read(reinterpret_cast<char*>(metadata.data()), sizeof(metadata));
    file.read(reinterpret_cast<char*>(prefabs.data()), sizeof(prefabs));
    file.read(reinterpret_cast<char*>(components.data()), components.size() * sizeof(Component));
    const auto text = [&file](std::wstring& result)
    {
        unsigned short bytes = 0;
        file.read(reinterpret_cast<char*>(&bytes), 2);
        if (!file || bytes == 0 || bytes > 512)
        {
            return false;
        }
        std::string utf8(bytes, '\0');
        file.read(&utf8[0], bytes);
        wchar_t wide[512] = {};
        const int count =
            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), bytes, wide, 512);
        if (!file || count == 0)
        {
            return false;
        }
        result.assign(wide, count);
        return true;
    };
    for (int i = 0; i < Count; ++i)
    {
        if (!text(labels[i]) || !text(names[i]))
        {
            return false;
        }
    }
    for (std::size_t i = 0; i < prefabs.size(); ++i)
    {
        if (!text(prefabLabels[i]) || !text(prefabNames[i]))
        {
            return false;
        }
    }
    if (!file || file.peek() != std::char_traits<char>::eof())
    {
        return false;
    }
    std::size_t end = 0;
    for (const auto& range : ranges)
    {
        if (range.first < 0 || std::size_t(range.first) != end || range.count <= 0 ||
            range.count % 3 != 0 || std::size_t(range.count) > geometry.size() - end)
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
        for (float value : values)
        {
            if (!std::isfinite(value))
            {
                return false;
            }
        }
        if (vertex.material < 0 || vertex.material > 6 || vertex.opacity < 0 || vertex.opacity > 1)
        {
            return false;
        }
    }
    for (std::size_t i = 0; i < appearances.size(); ++i)
    {
        const auto& a = appearances[i];
        for (int part : a.parts)
        {
            if (part < -1 || part >= PartEnd)
            {
                return false;
            }
        }
        for (float value : a.palette)
        {
            if (!std::isfinite(value) || value < 0 || value > 1)
            {
                return false;
            }
        }
        if (!std::isfinite(a.width) || a.width <= 0 || a.mainHand < -1 || a.mainHand >= 28 ||
            a.offHand < -1 || a.offHand >= 28 || a.race < 0 || a.race >= 8)
        {
            return false;
        }
        const wchar_t* species[] = {L"일반 인류",
                                    L"공학 개조인",
                                    L"전투 개조인",
                                    L"지하 적응인",
                                    L"오염 적응인",
                                    L"한랭 적응인",
                                    L"재생 개조인",
                                    L"합성인"};
        appearanceLabels[i] = L"NPC " + std::to_wstring(i) + L" / " + species[a.race];
        const auto profileId = std::to_wstring(i);
        appearanceNames[i] = L"LO2_NPC_" + std::wstring(4 - profileId.size(), L'0') + profileId;
    }
    for (const auto& m : metadata)
    {
        for (float v : m.bounds)
        {
            if (!std::isfinite(v))
            {
                return false;
            }
        }
        for (float v : m.palette)
        {
            if (!std::isfinite(v) || v < 0 || v > 1)
            {
                return false;
            }
        }
    }
    for (const auto& p : prefabs)
    {
        if (p.first > components.size() || p.count > components.size() - p.first)
        {
            return false;
        }
    }
    for (const auto& c : components)
    {
        if (c.model < 0 || c.model >= Count)
        {
            return false;
        }
        float length = 0;
        for (float v : c.position)
        {
            if (!std::isfinite(v))
            {
                return false;
            }
        }
        for (float v : c.scale)
        {
            if (!std::isfinite(v) || v <= 0)
            {
                return false;
            }
        }
        for (float v : c.rotation)
        {
            if (!std::isfinite(v))
            {
                return false;
            }
            length += v * v;
        }
        for (float v : c.palette)
        {
            if (!std::isfinite(v) || v < 0 || v > 1)
            {
                return false;
            }
        }
        if (std::abs(length - 1) > .01f)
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
    animations.Load(std::filesystem::path(Directory()) /
                    L"Assets/Models/BlenderRuntime/character-animations.bin");
    for (int i = 0; animations.Ready() && i < 64; ++i)
    {
        if (animations.weights[i].size() != static_cast<std::size_t>(ranges[i].count))
        {
            return false;
        }
    }
    sourceGeometry = geometry;
    animatedFirst = geometry.size();
    glBufferData(GL_ARRAY_BUFFER,
                 (animatedFirst + AnimatedCapacity) * sizeof(Vertex),
                 nullptr,
                 GL_DYNAMIC_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, geometry.size() * sizeof(Vertex), geometry.data());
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
            i == 3 ? 4 : 3,
            GL_FLOAT,
            GL_FALSE,
            sizeof(Instance),
            reinterpret_cast<void*>(static_cast<std::size_t>(i) * 3 * sizeof(float)));
        glVertexAttribDivisor(i + 3, 1);
    }
    for (int i = 0; i < 6; ++i)
    {
        // 12~14번은 정점 재질·투명도·발광 속성이다. 여섯 번째 색은 비어 있는 15번에 연결한다.
        const GLuint attribute = i == 5 ? 15 : 7 + i;
        glEnableVertexAttribArray(attribute);
        glVertexAttribPointer(
            attribute,
            3,
            GL_FLOAT,
            GL_FALSE,
            sizeof(Instance),
            reinterpret_cast<void*>(offsetof(Instance, palette) + i * 3 * sizeof(float)));
        glVertexAttribDivisor(attribute, 1);
    }
    glGenRenderbuffers(1, &depth);
    RenderProfiler::Upload(geometry.size() * sizeof(Vertex), true);
    std::cout << "[Models] Loaded Blender exports: " << Count << " shared meshes; 128 appearances; "
              << prefabs.size() << " prefabs; 24 fauna species, " << geometry.size() / 3
              << " triangles\n";
    return true;
}

void BlenderModels::Begin(const IsometricCamera& focus, float dark)
{
    camera = focus;
    night = dark;
    lights.clear();
    animatedGeometry.clear();
    animatedDraws.clear();
    if (!attempted)
    {
        Initialize();
    }
    for (auto& list : instances)
    {
        list.clear();
    }
}

void BlenderModels::Submit(Model model,
                           const std::array<float, 3>& p,
                           const std::array<float, 3>& scale,
                           const std::array<float, 4>& rotation,
                           const std::array<float, 18>& palette,
                           Color tint)
{
    if (model < 0 || model >= Count)
    {
        return;
    }
    // 공용 캠프 조명과 경광등의 위치도 프리팹 변환 결과를 사용한다.
    if (model == BlenderAssets::PROP + 25 || model == BlenderAssets::PROP + 26)
    {
        const bool beacon = model == BlenderAssets::PROP + 26;
        const auto offset =
            ModelTransform::Rotate(rotation, {0, (beacon ? .85f : 1.35f) * scale[1], 0});
        const auto emitter = ModelTransform::Add(p, offset);
        const auto screen =
            camera.Project({camera.Position().x + p[0], camera.Position().y + p[2]});
        if (screen.x > -160 && screen.x < 1440 && screen.y > -160 && screen.y < 960)
        {
            lights.push_back({{emitter[0], emitter[1], emitter[2], 5.5f},
                              beacon ? std::array<float, 3>{5.f, .65f, .2f}
                                     : std::array<float, 3>{1.5f, 4.5f, 3.f}});
        }
    }
    instances[model].push_back({p[0],
                                p[1],
                                p[2],
                                scale[0],
                                scale[1],
                                scale[2],
                                tint.r,
                                tint.g,
                                tint.b,
                                rotation,
                                palette});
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
    if (!Ready() || model < 0 || model >= Count)
    {
        return;
    }
    Submit(model,
           {static_cast<float>(p.x - camera.Position().x),
            height,
            static_cast<float>(p.y - camera.Position().y)},
           {sx, sy, sz},
           ModelTransform::Yaw(angle),
           metadata[model].palette,
           tint);
}

void BlenderModels::AddGround(Region region, WorldPosition corner, float span)
{
    if (!Ready())
    {
        return;
    }
    const int model = Environment(region, Scenery::GroundTile);
    const auto& bounds = metadata[model].bounds;
    // 원본의 베벨이 2m 경계 밖으로 조금 돌출된다. 실제 경계를 맞춰 청크 간 겹침을 없앤다.
    const float sx = span / (bounds[3] - bounds[0]), sz = span / (bounds[5] - bounds[2]);
    Add(model, {corner.x - bounds[0] * sx, corner.y - bounds[2] * sz}, -bounds[4], sx, 1, sz);
}

void BlenderModels::AddRoad(const WorldRoad& road)
{
    if (!Ready())
    {
        return;
    }
    const int model = Environment(Region::Solka, Scenery::GroundTile);
    const auto& bounds = metadata[model].bounds;
    const float sx = float(road.width) / (bounds[3] - bounds[0]);
    const float sz = float(road.depth) / (bounds[5] - bounds[2]);
    Add(model,
        {road.corner.x - bounds[0] * sx, road.corner.y - bounds[2] * sz},
        .012f - bounds[4],
        sx,
        1,
        sz,
        {1.1f, 1.0f, .85f});
}

void BlenderModels::AddResident(
    int profile, WorldPosition p, float height, float angle, bool downed, int equipment)
{
    if (!Ready())
    {
        return;
    }
    profile = std::max(0, std::min(profile, int(appearances.size()) - 1));
    const auto& a = appearances[profile];
    const auto rotation = downed ? ModelTransform::Multiply(ModelTransform::Yaw(angle),
                                                            {-.70710678f, 0, 0, .70710678f})
                                 : ModelTransform::Yaw(angle);
    const std::array<float, 3> base{static_cast<float>(p.x - camera.Position().x),
                                    height + (downed ? .29f : 0),
                                    static_cast<float>(p.y - camera.Position().y)};
    const bool sealed =
        a.parts[9] >= BlenderAssets::CHR_HEADGEAR && a.parts[9] < BlenderAssets::CHR_HEADGEAR + 4;
    for (std::size_t slot = 0; slot < a.parts.size(); ++slot)
    {
        const int part = a.parts[slot];
        if (part < 0 || (sealed && (slot == 3 || slot == 4)))
        {
            continue;
        }
        Submit(part, base, {a.width, 1, 1}, rotation, a.palette);
    }
    if (downed)
    {
        return;
    }
    const int main = equipment == -2 ? a.mainHand : equipment;
    for (int hand = 0; hand < 2; ++hand)
    {
        const int item = hand == 0 ? main : a.offHand;
        if (item < 0 || item >= 28)
        {
            continue;
        }
        const auto offset = ModelTransform::Rotate(
            rotation, {(hand == 0 ? .476f : -.476f) * a.width, .695f, .018f});
        const auto location = ModelTransform::Add(base, offset);
        Submit(BlenderAssets::EQUIPMENT + item,
               location,
               {a.width, 1, 1},
               rotation,
               metadata[BlenderAssets::EQUIPMENT + item].palette);
    }
}

void BlenderModels::AddAnimatedResident(int profile,
                                        WorldPosition p,
                                        float height,
                                        float angle,
                                        CharacterAction action,
                                        double time,
                                        int equipment)
{
    if (!Ready())
    {
        return;
    }
    if (action == CharacterAction::None || !animations.Ready())
    {
        AddResident(profile, p, height, angle, action == CharacterAction::Fall, equipment);
        return;
    }
    profile = std::clamp(profile, 0, int(appearances.size()) - 1);
    const auto& a = appearances[profile];
    const auto pose = animations.Sample(action, time);
    const int animatedEquipment = action == CharacterAction::Mine ? (equipment == 3 ? 3 : 16) : 11;
    const bool walking = action == CharacterAction::Walk;
    const int carried[] = {equipment == -2 ? a.mainHand : equipment, a.offHand};
    std::size_t needed = 0;
    for (int model : a.parts)
    {
        if (model >= 0)
        {
            needed += ranges[model].count;
        }
    }
    if (action == CharacterAction::Fire || action == CharacterAction::Mine)
    {
        needed += ranges[BlenderAssets::EQUIPMENT + animatedEquipment].count;
    }
    if (walking)
    {
        for (int item : carried)
        {
            if (item >= 0 && item < 28)
            {
                needed += ranges[BlenderAssets::EQUIPMENT + item].count;
            }
        }
    }
    if (animatedGeometry.size() + needed > AnimatedCapacity)
    {
        AddResident(profile, p, height, angle, action == CharacterAction::Fall, equipment);
        return;
    }
    const auto first = animatedGeometry.size();
    const bool sealed =
        a.parts[9] >= BlenderAssets::CHR_HEADGEAR && a.parts[9] < BlenderAssets::CHR_HEADGEAR + 4;
    const auto append = [&](int model, int slot, int socket, const std::array<float, 3>& rest)
    {
        const auto range = ranges[model];
        if (animatedGeometry.size() + range.count > AnimatedCapacity)
        {
            return;
        }
        for (int i = 0; i < range.count; ++i)
        {
            Vertex v = sourceGeometry[range.first + i];
            const auto w = slot >= 0
                               ? animations.weights[model][i]
                               : CharacterAnimation::Weight{static_cast<std::uint16_t>(socket),
                                                            static_cast<std::uint16_t>(socket),
                                                            1};
            const float point[3] = {v.x + rest[0], v.y + rest[1], v.z + rest[2]},
                        normal[3] = {v.nx, v.ny, v.nz};
            float position[3]{}, direction[3]{};
            for (int blend = 0; blend < 2; ++blend)
            {
                const float amount = blend == 0 ? w.amount : 1 - w.amount;
                const auto& m = pose[blend == 0 ? w.a : w.b];
                for (int r = 0; r < 3; ++r)
                {
                    position[r] += amount * (m[r] * point[0] + m[r + 4] * point[1] +
                                             m[r + 8] * point[2] + m[r + 12]);
                    direction[r] +=
                        amount * (m[r] * normal[0] + m[r + 4] * normal[1] + m[r + 8] * normal[2]);
                }
            }
            v.x = position[0];
            v.y = position[1];
            v.z = position[2];
            v.nx = direction[0];
            v.ny = direction[1];
            v.nz = direction[2];
            if (slot < 0 && v.material >= 1 && v.material <= 6)
            {
                const int role = static_cast<int>(v.material) - 1;
                v.r = metadata[model].palette[role * 3];
                v.g = metadata[model].palette[role * 3 + 1];
                v.b = metadata[model].palette[role * 3 + 2];
                v.material = 0;
            }
            animatedGeometry.push_back(v);
        }
    };
    for (int slot = 0; slot < 12; ++slot)
    {
        const int model = a.parts[slot];
        if (model < 0 || (sealed && (slot == 3 || slot == 4)))
        {
            continue;
        }
        append(model, slot, 0, {0, 0, 0});
    }
    if (action == CharacterAction::Fire || action == CharacterAction::Mine)
    {
        const bool mining = action == CharacterAction::Mine;
        append(BlenderAssets::EQUIPMENT + animatedEquipment,
               -1,
               mining ? AnimationData::PickaxeSocket : AnimationData::RifleSocket,
               animations.socketRest[mining ? 1 : 0]);
    }
    if (walking)
    {
        // 걷기에는 전용 도구 소켓 대신 원래 장착 중인 물건을 움직이는 손에 붙인다.
        for (int hand = 0; hand < 2; ++hand)
        {
            if (carried[hand] >= 0 && carried[hand] < 28)
            {
                auto grip = animations.socketRest[0];
                if (hand == 1)
                {
                    grip[0] = -grip[0];
                }
                append(BlenderAssets::EQUIPMENT + carried[hand],
                       -1,
                       hand == 0 ? AnimationData::RightHand : AnimationData::LeftHand,
                       grip);
            }
        }
    }
    animatedDraws.push_back({{static_cast<GLint>(animatedFirst + first),
                              static_cast<GLsizei>(animatedGeometry.size() - first)},
                             {static_cast<float>(p.x - camera.Position().x),
                              height,
                              static_cast<float>(p.y - camera.Position().y),
                              a.width,
                              1,
                              1,
                              1,
                              1,
                              1,
                              ModelTransform::Yaw(angle),
                              a.palette}});
}

void BlenderModels::AddPrefab(int index,
                              WorldPosition p,
                              float height,
                              float scale,
                              float angle,
                              bool cutaway,
                              bool fallen,
                              bool doorOpen)
{
    if (!Ready() || index < 0 || index >= int(prefabs.size()))
    {
        return;
    }
    auto root = ModelTransform::Yaw(angle);
    if (fallen)
    {
        root = ModelTransform::Multiply(root, {.70710678f, 0, 0, .70710678f});
    }
    const auto& prefab = prefabs[index];
    if (fallen)
    {
        float lowest = 0;
        for (int mask = 0; mask < 8; ++mask)
        {
            const auto v = ModelTransform::Rotate(root,
                                                  {prefab.bounds[mask & 1 ? 3 : 0],
                                                   prefab.bounds[mask & 2 ? 4 : 1],
                                                   prefab.bounds[mask & 4 ? 5 : 2]});
            lowest = std::min(lowest, v[1]);
        }
        height -= lowest * scale;
    }
    const std::array<float, 3> base{static_cast<float>(p.x - camera.Position().x),
                                    height,
                                    static_cast<float>(p.y - camera.Position().y)};
    for (unsigned int i = 0; i < prefab.count; ++i)
    {
        const auto& c = components[prefab.first + i];
        // 넘을 수 있는 창에는 개구부와 아래턱 메시만 표시한다.
        if ((c.flags & BuildingCutaway::OpenWindowInsert) ||
            (cutaway && BuildingCutaway::Hidden(c.flags, angle)))
        {
            continue;
        }
        if (!cutaway && (c.flags & 4))
        {
            continue; // 실외에서는 유리창 너머로도 내부 가구를 노출하지 않는다.
        }
        auto offset = c.position;
        for (auto& v : offset)
        {
            v *= scale;
        }
        const auto location = ModelTransform::Add(base, ModelTransform::Rotate(root, offset));
        auto size = c.scale;
        for (auto& v : size)
        {
            v *= scale;
        }
        const auto rotation =
            doorOpen && (c.flags & 2)
                ? ModelTransform::Multiply(c.rotation, ModelTransform::Yaw(1.57079633f))
                : c.rotation;
        Submit(c.model, location, size, ModelTransform::Multiply(root, rotation), c.palette);
    }
}

int BlenderModels::Race(int profile) const
{
    return appearances[std::max(0, std::min(profile, 127))].race;
}

const std::wstring& BlenderModels::Label(CatalogKind kind, int index) const
{
    static const std::array<std::wstring, CharacterAnimation::ClipCount> actions = {
        L"구르기", L"쓰러짐", L"펄스 소총 발사", L"낮은 장애물 넘기", L"곡괭이 채굴", L"걷기"};
    if (kind == CatalogKind::Animation && index >= 0 && index < CharacterAnimation::ClipCount)
    {
        return actions[index];
    }
    static const std::wstring empty;
    if (index < 0)
    {
        return empty;
    }
    if (kind == CatalogKind::Mesh && index < Count)
    {
        return labels[index];
    }
    if (kind == CatalogKind::Prefab && index < static_cast<int>(prefabs.size()))
    {
        return prefabLabels[index];
    }
    if (kind == CatalogKind::Appearance && index < 128)
    {
        return appearanceLabels[index];
    }
    return empty;
}

const std::wstring& BlenderModels::AssetName(CatalogKind kind, int index) const
{
    static const std::array<std::wstring, CharacterAnimation::ClipCount> actions = {
        L"Dodge_Roll",
        L"Death_Fall",
        L"Fire_Pulse_Rifle",
        L"Vault_Low_Wall",
        L"Mine_Pickaxe",
        L"Walk_Forward"};
    if (kind == CatalogKind::Animation && index >= 0 && index < CharacterAnimation::ClipCount)
    {
        return actions[index];
    }
    static const std::wstring empty;
    if (index < 0)
    {
        return empty;
    }
    if (kind == CatalogKind::Mesh && index < Count)
    {
        return names[index];
    }
    if (kind == CatalogKind::Prefab && index < static_cast<int>(prefabs.size()))
    {
        return prefabNames[index];
    }
    if (kind == CatalogKind::Appearance && index < 128)
    {
        return appearanceNames[index];
    }
    return empty;
}

void BlenderModels::AddPreview(CatalogKind kind,
                               int index,
                               Point anchor,
                               float width,
                               float height,
                               float angle,
                               bool cutaway,
                               double animationTime)
{
    if (!Ready())
    {
        return;
    }
    std::array<float, 6> bounds = kind == CatalogKind::Mesh ? metadata[index].bounds
                                  : kind == CatalogKind::Prefab
                                      ? prefabs[index].bounds
                                      : std::array<float, 6>{-.7f, 0, -.5f, .7f, 2, .5f};
    float left = 1e9f, right = -1e9f, top = 1e9f, bottom = -1e9f;
    for (int mask = 0; mask < 8; ++mask)
    {
        const auto v = ModelTransform::Rotate(
            ModelTransform::Yaw(angle),
            {bounds[mask & 1 ? 3 : 0], bounds[mask & 2 ? 4 : 1], bounds[mask & 4 ? 5 : 2]});
        const float x = (v[0] - v[2]) * 32, y = (v[0] + v[2]) * 18.475f - v[1] * 36.95f;
        left = std::min(left, x);
        right = std::max(right, x);
        top = std::min(top, y);
        bottom = std::max(bottom, y);
    }
    const float scale =
        std::min(width / std::max(1.f, right - left), height / std::max(1.f, bottom - top)) * .9f;
    const auto origin = camera.ScreenOrigin();
    const double dx = (anchor.x - origin.x) / 32, sum = (anchor.y - origin.y) / 18.475;
    const auto center =
        ModelTransform::Rotate(ModelTransform::Yaw(angle),
                               {(bounds[0] + bounds[3]) * .5f, 0, (bounds[2] + bounds[5]) * .5f});
    const WorldPosition position{camera.Position().x + (sum + dx) * .5 - center[0] * scale,
                                 camera.Position().y + (sum - dx) * .5 - center[2] * scale};
    const float base = -(bounds[1] + bounds[4]) * .5f * scale;
    if (kind == CatalogKind::Mesh)
    {
        Add(index, position, base, scale, scale, scale, {}, angle);
    }
    else if (kind == CatalogKind::Prefab)
    {
        AddPrefab(index, position, base, scale, angle, cutaway);
    }
    else if (kind == CatalogKind::Animation)
    {
        const auto before = animatedDraws.size();
        const auto action = static_cast<CharacterAction>(index);
        AddAnimatedResident(
            0,
            position,
            base,
            angle,
            action,
            action == CharacterAction::Walk
                ? animationTime
                : std::fmod(animationTime, CharacterAnimation::Duration(action) + .5));
        for (std::size_t i = before; i < animatedDraws.size(); ++i)
        {
            animatedDraws[i].second.sx *= scale;
            animatedDraws[i].second.sy *= scale;
            animatedDraws[i].second.sz *= scale;
        }
    }
    else
    {
        // 캐릭터 프리뷰도 원본 공유 부품을 사용하되 화면 맞춤 배율만 적용한다.
        std::array<std::size_t, Count> before = {};
        for (int m = 0; m < Count; ++m)
        {
            before[m] = instances[m].size();
        }
        AddResident(index, position, base, angle);
        for (int model = 0; model < Count; ++model)
        {
            for (std::size_t i = before[model]; i < instances[model].size(); ++i)
            {
                auto& instance = instances[model][i];
                instance.x =
                    static_cast<float>(position.x - camera.Position().x) +
                    (instance.x - static_cast<float>(position.x - camera.Position().x)) * scale;
                instance.y = base + (instance.y - base) * scale;
                instance.z =
                    static_cast<float>(position.y - camera.Position().y) +
                    (instance.z - static_cast<float>(position.y - camera.Position().y)) * scale;
                instance.sx *= scale;
                instance.sy *= scale;
                instance.sz *= scale;
            }
        }
    }
}

void BlenderModels::Draw(DrawMode mode)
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
    // CPU의 화면 밖 판정과 같은 카메라 설정을 셰이더에 전달한다.
    const auto origin = camera.ScreenOrigin();
    glUniform2f(glGetUniformLocation(program, "screenOrigin"),
                static_cast<float>(origin.x),
                static_cast<float>(origin.y));
    glUniform2f(glGetUniformLocation(program, "canvasSize"),
                IsometricCamera::CanvasWidth,
                IsometricCamera::CanvasHeight);
    glUniform3f(glGetUniformLocation(program, "projectionScale"),
                IsometricCamera::HorizontalScale,
                IsometricCamera::DepthScale,
                IsometricCamera::HeightScale);
    glUniform1f(glGetUniformLocation(program, "night"), night);
    glUniform1i(glGetUniformLocation(program, "portrait"), mode == DrawMode::Portrait ? 1 : 0);
    glUniform1i(glGetUniformLocation(program, "previewLighting"), mode != DrawMode::World ? 1 : 0);
    // 화면 중심에 가까운 광원부터 전달해 긴 무한 맵에서도 셰이더 비용을 제한한다.
    std::stable_sort(lights.begin(),
                     lights.end(),
                     [](const PointLight& a, const PointLight& b)
                     {
                         return a.positionRadius[0] * a.positionRadius[0] +
                                    a.positionRadius[2] * a.positionRadius[2] <
                                b.positionRadius[0] * b.positionRadius[0] +
                                    b.positionRadius[2] * b.positionRadius[2];
                     });
    const int count = mode == DrawMode::World ? std::min(16, static_cast<int>(lights.size())) : 0;
    glUniform1i(glGetUniformLocation(program, "lightCount"), count);
    for (int i = 0; i < count; ++i)
    {
        glUniform4fv(glGetUniformLocation(
                         program, ("lightPositionRadius[" + std::to_string(i) + "]").c_str()),
                     1,
                     lights[i].positionRadius.data());
        glUniform3fv(
            glGetUniformLocation(program, ("lightColor[" + std::to_string(i) + "]").c_str()),
            1,
            lights[i].color.data());
    }
    glBindVertexArray(vao);
    if (!animatedGeometry.empty())
    {
        glBindBuffer(GL_ARRAY_BUFFER, vertices);
        glBufferSubData(GL_ARRAY_BUFFER,
                        animatedFirst * sizeof(Vertex),
                        animatedGeometry.size() * sizeof(Vertex),
                        animatedGeometry.data());
        RenderProfiler::Upload(animatedGeometry.size() * sizeof(Vertex), false);
    }
    for (int i = 0; i < Count; ++i)
    {
        const auto& list = instances[i];
        if (list.empty())
        {
            continue;
        }
        const bool lamp = i == BlenderAssets::PROP + 25 || i == BlenderAssets::PROP + 26;
        const bool bullet = i >= BlenderAssets::PROJECTILE && i < BlenderAssets::PROJECTILE + 6;
        glUniform1f(glGetUniformLocation(program, "glowGain"), lamp ? 14.f : bullet ? 8.f : 1.5f);
        glBindBuffer(GL_ARRAY_BUFFER, objects);
        glBufferData(GL_ARRAY_BUFFER, list.size() * sizeof(Instance), list.data(), GL_STREAM_DRAW);
        RenderProfiler::Upload(list.size() * sizeof(Instance), false);
        RenderProfiler::DrawArraysInstanced(
            GL_TRIANGLES, ranges[i].first, ranges[i].count, static_cast<GLsizei>(list.size()));
    }
    glUniform1f(glGetUniformLocation(program, "glowGain"), 1.5f);
    for (const auto& draw : animatedDraws)
    {
        glBindBuffer(GL_ARRAY_BUFFER, objects);
        glBufferData(GL_ARRAY_BUFFER, sizeof(Instance), &draw.second, GL_STREAM_DRAW);
        RenderProfiler::DrawArraysInstanced(GL_TRIANGLES, draw.first.first, draw.first.count, 1);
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

void BlenderModels::AddPortrait(int profile, Point anchor)
{
    if (!Ready() || profile < 0 || profile >= int(appearances.size()))
    {
        return;
    }
    const auto& a = appearances[profile];
    const bool sealed =
        a.parts[9] >= BlenderAssets::CHR_HEADGEAR && a.parts[9] < BlenderAssets::CHR_HEADGEAR + 4;
    std::vector<int> parts;
    for (int slot : {1, 2, 3, 4, 9})
    {
        if (a.parts[slot] >= 0 && !(sealed && (slot == 3 || slot == 4)))
        {
            parts.push_back(a.parts[slot]);
        }
    }
    float left = 1e9f, right = -1e9f, top = 1e9f, bottom = -1e9f;
    for (int part : parts)
    {
        const auto& b = metadata[part].bounds;
        left = std::min(left, b[0] * a.width);
        right = std::max(right, b[3] * a.width);
        top = std::min(top, b[1]);
        bottom = std::max(bottom, b[4]);
    }
    const float scale = std::min(72.f / std::max(1.f, (right - left) * 32),
                                 56.f / std::max(1.f, (bottom - top) * 36.95f));
    const auto origin = camera.ScreenOrigin();
    const std::array<float, 3> base{
        (anchor.x - float(origin.x)) / 32 - (left + right) * .5f * scale,
        (float(origin.y) - anchor.y) / 36.95f - (top + bottom) * .5f * scale,
        0};
    // 원본의 정면(+Z)을 그대로 사용해 머리와 얼굴을 정면 투영한다.
    for (int part : parts)
    {
        Submit(part, base, {scale * a.width, scale, scale}, {0, 0, 0, 1}, a.palette);
    }
}
