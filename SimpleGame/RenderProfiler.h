#pragma once
#include "Dependencies/glew.h"
#include <chrono>
#include <cstdint>
#include <string>

class RenderProfiler
{
public:
    enum class Pass
    {
        World,
        Hud,
        BloomExtract,
        BloomBlur,
        BloomWide,
        EdgeBlur,
        Composite,
        Count
    };
    enum class Cpu
    {
        Update,
        SceneUpdate,
        SceneRender,
        PostProcess,
        Count
    };

    class Scope
    {
    public:
        explicit Scope(Cpu section);
        ~Scope();
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;

    private:
        Cpu section;
        std::chrono::steady_clock::time_point start;
    };

    static void Initialize();
    static void Shutdown();
    static void BeginFrame();
    static void EndRender();
    static void EndFrame();
    static void Reset();
    static void SetPass(Pass pass);
    static void DrawArrays(GLenum mode, GLint first, GLsizei count);
    static void DrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices);
    static void DrawArraysInstanced(GLenum mode, GLint first, GLsizei count, GLsizei instances);
    static void Settings(bool hdr,
                         bool enabled,
                         bool compact,
                         float exposure,
                         float bloom,
                         float edge,
                         float vignette,
                         int width,
                         int height);
    static void Upload(std::uint64_t bytes, bool staticMesh);
    static void Batch(std::uint64_t objects, std::uint64_t triangles);
    static void CacheHit();
    static void CacheResult(bool loaded, std::uint64_t vertices, double milliseconds);
    static void Event(const std::string& category, const std::string& message);

private:
    static void RecordDraw();
    static void CpuTime(Cpu section, double milliseconds);
};
