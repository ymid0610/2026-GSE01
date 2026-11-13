#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

// 정점 하나를 RGBA32F 텍셀 3개로 표현한다. InstancedMesh.vs의 배치와 같아야 한다.
struct MeshVertex
{
    float x = 0, y = 0, u = -1, v = -1;
    float r = 1, g = 1, b = 1, a = 1;
    float emission = 0, reserved0 = 0, reserved1 = 0, reserved2 = 0;
};

using MeshData = std::vector<MeshVertex>;
using MeshHandle = std::uint32_t;
constexpr MeshHandle InvalidMesh = ~MeshHandle{0};

struct MeshRange
{
    std::uint32_t firstVertex = 0;
    std::uint32_t vertexCount = 0;
};

// 정적 UI 메시를 메모리와 디스크에 재사용한다. 키가 같으면 정점 생성을 반복하지 않는다.
class MeshCache
{
public:
    using Builder = std::function<MeshData()>;
    MeshCache();
    MeshHandle Get(const std::string& key, const Builder& builder);
    MeshRange Range(MeshHandle handle) const;
    const MeshData& Vertices() const;
    void SetVertexLimit(std::size_t count);
    static std::uint64_t Hash(const void* bytes, std::size_t count);

private:
    bool Read(const std::wstring& path, const std::string& key, MeshData& data);
    bool Write(const std::wstring& path, const std::string& key, const MeshData& data);
    bool Validate(const MeshData& data) const;
    std::wstring directory;
    std::unordered_map<std::string, MeshHandle> handles;
    std::vector<MeshRange> ranges;
    MeshData vertices;
    std::size_t vertexLimit = 1000000;
};
