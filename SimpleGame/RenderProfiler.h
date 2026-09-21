#pragma once
#include "Dependencies/glew.h"
#include <chrono>
#include <cstdint>

// Render-thread profiler. Route actual GL draw submissions through these wrappers.
class RenderProfiler
{
public:
    static void BeginFrame();
    static void EndFrame();
    static void Reset();
    static void DrawArrays(GLenum mode, GLint first, GLsizei count);
    static void DrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices);

private:
    using Clock = std::chrono::steady_clock;

    struct Counters
    {
        Clock::time_point windowStart;
        std::uint64_t frames = 0;
        std::uint64_t drawCalls = 0;
        std::uint64_t totalDrawCalls = 0;
        std::uint64_t minimumDrawCalls = 0;
        std::uint64_t maximumDrawCalls = 0;
        bool windowStarted = false;
        bool frameActive = false;
    };

    static Counters& State();
    static void RecordDraw();
};
