#include "stdafx.h"
#include "MeshCache.h"
#include "RenderProfiler.h"
#include <windows.h>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <limits>

namespace
{
    constexpr std::uint32_t CacheVersion = 1;
    constexpr std::uint32_t CacheMagic = 0x4853454d;

    template <class T> bool ReadValue(std::ifstream& stream, T& value)
    {
        return static_cast<bool>(stream.read(reinterpret_cast<char*>(&value), sizeof(value)));
    }

    template <class T> void WriteValue(std::ofstream& stream, const T& value)
    {
        stream.write(reinterpret_cast<const char*>(&value), sizeof(value));
    }
}

static_assert(sizeof(MeshVertex) == 48,
              "GPU/cache vertex layout changed: bump cache version and shader layout");

MeshCache::MeshCache()
{
    wchar_t path[32768] = {};
    GetModuleFileNameW(nullptr, path, 32768);
    directory = path;
    directory = directory.substr(0, directory.find_last_of(L"\\/") + 1) + L"MeshCache";
    if (!CreateDirectoryW(directory.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
    {
        RenderProfiler::Event("cache_io",
                              "Cache directory is not writable; memory cache remains available");
    }
}

std::uint64_t MeshCache::Hash(const void* bytes, std::size_t count)
{
    const auto* data = static_cast<const unsigned char*>(bytes);
    std::uint64_t hash = 14695981039346656037ull;
    for (std::size_t i = 0; i < count; ++i)
    {
        hash = (hash ^ data[i]) * 1099511628211ull;
    }
    return hash;
}

std::string MeshCache::GeometryKey(const std::string& name, const std::vector<float>& parameters)
{
    std::ostringstream key;
    key << name << ":v1:" << std::hexfloat;
    for (float value : parameters)
    {
        key << value << ':';
    }
    return key.str();
}

void MeshCache::SetVertexLimit(std::size_t count)
{
    vertexLimit = count;
}

const MeshData& MeshCache::Vertices() const
{
    return vertices;
}

MeshRange MeshCache::Range(MeshHandle handle) const
{
    return handle < ranges.size() ? ranges[handle] : MeshRange{};
}

bool MeshCache::Validate(const MeshData& data) const
{
    if (data.empty() || data.size() % 3 != 0 || data.size() > vertexLimit)
    {
        return false;
    }
    for (const MeshVertex& vertex : data)
    {
        const float values[] = {vertex.x,
                                vertex.y,
                                vertex.u,
                                vertex.v,
                                vertex.r,
                                vertex.g,
                                vertex.b,
                                vertex.a,
                                vertex.emission};
        for (float value : values)
        {
            if (!std::isfinite(value))
            {
                return false;
            }
        }
        if (std::abs(vertex.x) > 1000000 || std::abs(vertex.y) > 1000000 || vertex.r < 0 ||
            vertex.r > 1 || vertex.g < 0 || vertex.g > 1 || vertex.b < 0 || vertex.b > 1 ||
            vertex.a < 0 || vertex.a > 1 || vertex.emission < 0 || vertex.emission > 1000)
        {
            return false;
        }
    }
    return true;
}

bool MeshCache::Read(const std::wstring& path, const std::string& key, MeshData& data)
{
    std::ifstream input(path.c_str(), std::ios::binary);
    if (!input)
    {
        return false;
    }
    std::uint32_t magic = 0, version = 0, stride = 0, keySize = 0, count = 0;
    std::uint64_t checksum = 0;
    if (!ReadValue(input, magic) || !ReadValue(input, version) || !ReadValue(input, stride) ||
        !ReadValue(input, keySize) || !ReadValue(input, count) || !ReadValue(input, checksum) ||
        magic != CacheMagic || version != CacheVersion || stride != sizeof(MeshVertex) ||
        keySize != key.size() || keySize == 0 || keySize > 4096 || count == 0 || count > 1000000 ||
        count > vertexLimit || count % 3 != 0)
    {
        RenderProfiler::Event("cache_reject", key + " invalid header/version");
        return false;
    }
    std::string storedKey(keySize, '\0');
    if (!input.read(&storedKey[0], keySize) || storedKey != key)
    {
        return false;
    }
    const auto payloadStart = input.tellg();
    input.seekg(0, std::ios::end);
    const auto payloadEnd = input.tellg();
    if (payloadEnd - payloadStart != static_cast<std::streamoff>(count) * sizeof(MeshVertex))
    {
        RenderProfiler::Event("cache_reject", key + " file size mismatch");
        return false;
    }
    input.seekg(payloadStart);
    data.resize(count);
    if (!input.read(reinterpret_cast<char*>(data.data()), count * sizeof(MeshVertex)) ||
        input.peek() != std::char_traits<char>::eof() ||
        Hash(data.data(), data.size() * sizeof(MeshVertex)) != checksum || !Validate(data))
    {
        data.clear();
        RenderProfiler::Event("cache_reject", key + " invalid payload/checksum");
        return false;
    }
    return true;
}

bool MeshCache::Write(const std::wstring& path, const std::string& key, const MeshData& data)
{
    const std::wstring temporary = path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream output(temporary.c_str(), std::ios::binary | std::ios::trunc);
    if (!output)
    {
        return false;
    }
    WriteValue(output, CacheMagic);
    WriteValue(output, CacheVersion);
    WriteValue(output, static_cast<std::uint32_t>(sizeof(MeshVertex)));
    WriteValue(output, static_cast<std::uint32_t>(key.size()));
    WriteValue(output, static_cast<std::uint32_t>(data.size()));
    WriteValue(output, Hash(data.data(), data.size() * sizeof(MeshVertex)));
    output.write(key.data(), key.size());
    output.write(reinterpret_cast<const char*>(data.data()), data.size() * sizeof(MeshVertex));
    output.flush();
    const bool written = static_cast<bool>(output);
    output.close();
    if (!written || !MoveFileExW(temporary.c_str(),
                                 path.c_str(),
                                 MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        DeleteFileW(temporary.c_str());
        return false;
    }
    return true;
}

MeshHandle MeshCache::Get(const std::string& key, const Builder& builder)
{
    if (key.empty() || key.size() > 4096)
    {
        RenderProfiler::Event("cache_error", "Invalid mesh key length");
        return InvalidMesh;
    }
    const auto existing = handles.find(key);
    if (existing != handles.end())
    {
        RenderProfiler::CacheHit();
        return existing->second;
    }
    const auto start = std::chrono::steady_clock::now();
    std::wostringstream filename;
    filename << directory << L'/' << std::hex << Hash(key.data(), key.size()) << L".mesh";
    MeshData data;
    const bool loaded = Read(filename.str(), key, data);
    if (!loaded)
    {
        data = builder();
        if (!Validate(data))
        {
            RenderProfiler::Event("cache_error", key + " builder returned invalid geometry");
            return InvalidMesh;
        }
        if (!Write(filename.str(), key, data))
        {
            RenderProfiler::Event("cache_io", key + " write failed; using memory copy");
        }
    }
    if (vertices.size() > vertexLimit || data.size() > vertexLimit - vertices.size())
    {
        RenderProfiler::Event("cache_error", key + " exceeds GPU mesh atlas capacity");
        handles.emplace(key, InvalidMesh);
        return InvalidMesh;
    }
    const MeshHandle handle = static_cast<MeshHandle>(ranges.size());
    ranges.push_back(
        {static_cast<std::uint32_t>(vertices.size()), static_cast<std::uint32_t>(data.size())});
    vertices.insert(vertices.end(), data.begin(), data.end());
    handles.emplace(key, handle);
    const double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    RenderProfiler::CacheResult(loaded, data.size(), ms);
    RenderProfiler::Event(loaded ? "cache_load" : "cache_build",
                          key + " vertices=" + std::to_string(data.size()) +
                              " ms=" + std::to_string(ms));
    return handle;
}
