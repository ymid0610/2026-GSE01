#include "stdafx.h"
#include "RenderProfiler.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace
{
    using Clock = std::chrono::steady_clock;
    constexpr std::size_t PassCount = static_cast<std::size_t>(RenderProfiler::Pass::Count);
    constexpr std::size_t CpuCount = static_cast<std::size_t>(RenderProfiler::Cpu::Count);

    struct Frame
    {
        std::array<std::uint64_t, PassCount> calls = {};
        std::array<double, CpuCount> cpu = {};
        std::uint64_t dynamicBytes = 0, staticBytes = 0, objects = 0, triangles = 0;
        std::uint64_t cacheHits = 0, cacheLoads = 0, cacheBuilds = 0, cacheVertices = 0;
        double cacheMs = 0;
        bool hdr = false, enabled = false, compact = false;
        float exposure = 0, bloom = 0, edge = 0, vignette = 0;
        int width = 0, height = 0;
    };

    struct Query
    {
        GLuint id = 0;
        std::uint64_t frame = 0;
        bool pending = false;
    };

    struct State
    {
        Frame frame;
        std::array<double, CpuCount> pendingCpu = {};
        std::array<Query, 8> queries;
        std::ofstream frames, events, gpu;
        Clock::time_point origin = Clock::now(), windowStart, frameStart, renderEnd, previousEnd;
        std::uint64_t frameId = 0, windowFrames = 0, totalCalls = 0, minCalls = 0, maxCalls = 0;
        double latestGpuMs = -1;
        std::uint64_t latestGpuFrame = 0;
        RenderProfiler::Pass pass = RenderProfiler::Pass::World;
        int activeQuery = -1;
        bool initialized = false, active = false, rendered = false, windowStarted = false,
             previousValid = false;
    };

    State& Data()
    {
        static State state;
        return state;
    }

    double Milliseconds(Clock::time_point first, Clock::time_point last)
    {
        return std::chrono::duration<double, std::milli>(last - first).count();
    }

    void PollGpu()
    {
        auto& s = Data();
        for (auto& query : s.queries)
        {
            if (!query.pending)
            {
                continue;
            }
            GLint available = GL_FALSE;
            glGetQueryObjectiv(query.id, GL_QUERY_RESULT_AVAILABLE, &available);
            if (!available)
            {
                continue;
            }
            GLuint64 nanoseconds = 0;
            glGetQueryObjectui64v(query.id, GL_QUERY_RESULT, &nanoseconds);
            const double ms = static_cast<double>(nanoseconds) / 1000000.0;
            if (query.frame >= s.latestGpuFrame)
            {
                s.latestGpuFrame = query.frame;
                s.latestGpuMs = ms;
            }
            if (s.gpu)
            {
                s.gpu << query.frame << ',' << ms << '\n';
            }
            query.pending = false;
        }
    }
}

RenderProfiler::Scope::Scope(Cpu value)
    : section(value),
      start(Clock::now())
{
}

RenderProfiler::Scope::~Scope()
{
    CpuTime(section, Milliseconds(start, Clock::now()));
}

void RenderProfiler::Initialize()
{
    auto& s = Data();
    if (s.initialized)
    {
        return;
    }
    s.initialized = true;
    wchar_t executable[32768] = {};
    GetModuleFileNameW(nullptr, executable, 32768);
    std::wstring folder(executable);
    folder = folder.substr(0, folder.find_last_of(L"\\/") + 1) + L"Profiling";
    CreateDirectoryW(folder.c_str(), nullptr);
    SYSTEMTIME now;
    GetLocalTime(&now);
    std::wostringstream name;
    name << folder << L"/render_" << now.wYear << std::setfill(L'0') << std::setw(2) << now.wMonth
         << std::setw(2) << now.wDay << L'_' << std::setw(2) << now.wHour << std::setw(2)
         << now.wMinute << std::setw(2) << now.wSecond << L'_' << GetCurrentProcessId();
    s.frames.open((name.str() + L"_frames.csv").c_str());
    s.events.open((name.str() + L"_events.log").c_str());
    s.gpu.open((name.str() + L"_gpu.csv").c_str());
    if (!s.frames || !s.events || !s.gpu)
    {
        std::cerr << "[Profile] File logging unavailable; check executable/Profiling permissions. "
                     "Console logging remains active.\n";
    }
    else
    {
        std::cout << "[Profile] Session CSVs and event log: executable/Profiling/\n";
    }
    s.frames
        << "frame,elapsed_ms,frame_interval_ms,cpu_render_ms,swap_ms,update_ms,scene_update_ms,"
           "scene_render_ms,post_cpu_ms,draw_total,world,hud,bloom_extract,bloom_blur,bloom_wide,"
           "edge_blur,composite,dynamic_upload_bytes,static_upload_bytes,mesh_objects,triangle_"
           "instances,cache_hits,cache_loads,cache_builds,cache_vertices,cache_ms,hdr,post_enabled,"
           "compact,exposure,bloom,edge,vignette,viewport_width,viewport_height\n";
    s.gpu << "frame,gpu_render_ms\n";
    for (auto& query : s.queries)
    {
        glGenQueries(1, &query.id);
    }
    const auto info = [](GLenum key) -> std::string
    {
        const GLubyte* value = glGetString(key);
        return value ? reinterpret_cast<const char*>(value) : "unavailable";
    };
    Event("session",
          "pipeline=ordered-mesh-instancing-v1 schema=1 window_backend=glfw fixed_update_hz=60");
    Event("gl_vendor", info(GL_VENDOR));
    Event("gl_renderer", info(GL_RENDERER));
    Event("gl_version", info(GL_VERSION));
    Event("compiled_at", __DATE__ " " __TIME__);
    Event("process_bits", std::to_string(sizeof(void*) * 8));
#ifdef _DEBUG
    Event("build", "Debug");
#else
    Event("build", "Release");
#endif
}

void RenderProfiler::Shutdown()
{
    auto& s = Data();
    if (!s.initialized)
    {
        return;
    }
    if (s.activeQuery >= 0)
    {
        glEndQuery(GL_TIME_ELAPSED);
        s.activeQuery = -1;
    }
    PollGpu();
    for (auto& query : s.queries)
    {
        if (query.pending)
        {
            Event("gpu_pending_at_exit", std::to_string(query.frame));
        }
        if (query.id)
        {
            glDeleteQueries(1, &query.id);
            query.id = 0;
        }
    }
    Event("session_end", "completed_frames=" + std::to_string(s.frameId));
    s.frames.close();
    s.events.close();
    s.gpu.close();
    s.initialized = false;
}

void RenderProfiler::Event(const std::string& category, const std::string& message)
{
    auto& s = Data();
    if (s.events)
    {
        s.events << Milliseconds(s.origin, Clock::now()) << " frame=" << s.frameId << " ["
                 << category << "] " << message << '\n';
    }
}

void RenderProfiler::Reset()
{
    auto& s = Data();
    s.windowStarted = false;
    s.windowFrames = s.totalCalls = s.minCalls = s.maxCalls = 0;
    s.pendingCpu.fill(0);
    s.previousValid = false;
    Event("visibility_reset", "FPS window restarted");
}

void RenderProfiler::BeginFrame()
{
    auto& s = Data();
    PollGpu();
    s.frame = Frame{};
    s.frame.cpu = s.pendingCpu;
    s.pendingCpu.fill(0);
    ++s.frameId;
    s.active = true;
    s.rendered = false;
    s.frameStart = Clock::now();
    if (!s.windowStarted)
    {
        s.windowStart = s.frameStart;
        s.windowStarted = true;
    }
    s.activeQuery = -1;
    for (std::size_t i = 0; i < s.queries.size(); ++i)
    {
        auto& query = s.queries[i];
        if (query.id && !query.pending)
        {
            s.activeQuery = static_cast<int>(i);
            query.frame = s.frameId;
            glBeginQuery(GL_TIME_ELAPSED, query.id);
            break;
        }
    }
    if (s.activeQuery < 0)
    {
        Event("gpu_sample_skipped", "No free query; CPU never waits for GPU results");
    }
}

void RenderProfiler::EndRender()
{
    auto& s = Data();
    if (s.activeQuery >= 0)
    {
        glEndQuery(GL_TIME_ELAPSED);
        s.queries[s.activeQuery].pending = true;
        s.activeQuery = -1;
    }
    s.renderEnd = Clock::now();
    s.rendered = true;
}

void RenderProfiler::SetPass(Pass pass)
{
    Data().pass = pass;
}

void RenderProfiler::RecordDraw()
{
    auto& s = Data();
    if (s.active)
    {
        ++s.frame.calls[static_cast<std::size_t>(s.pass)];
    }
}

void RenderProfiler::DrawArrays(GLenum mode, GLint first, GLsizei count)
{
    glDrawArrays(mode, first, count);
    RecordDraw();
}

void RenderProfiler::DrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices)
{
    glDrawElements(mode, count, type, indices);
    RecordDraw();
}

void RenderProfiler::DrawArraysInstanced(GLenum mode, GLint first, GLsizei count, GLsizei instances)
{
    glDrawArraysInstanced(mode, first, count, instances);
    RecordDraw();
}

void RenderProfiler::Settings(bool hdr,
                              bool enabled,
                              bool compact,
                              float exposure,
                              float bloom,
                              float edge,
                              float vignette,
                              int width,
                              int height)
{
    auto& f = Data().frame;
    f.hdr = hdr;
    f.enabled = enabled;
    f.compact = compact;
    f.exposure = exposure;
    f.bloom = bloom;
    f.edge = edge;
    f.vignette = vignette;
    f.width = width;
    f.height = height;
}

void RenderProfiler::Upload(std::uint64_t bytes, bool staticMesh)
{
    auto& s = Data();
    if (staticMesh)
    {
        s.frame.staticBytes += bytes;
    }
    else
    {
        s.frame.dynamicBytes += bytes;
    }
}

void RenderProfiler::Batch(std::uint64_t objects, std::uint64_t triangles)
{
    Data().frame.objects += objects;
    Data().frame.triangles += triangles;
}

void RenderProfiler::CacheHit()
{
    ++Data().frame.cacheHits;
}

void RenderProfiler::CacheResult(bool loaded, std::uint64_t vertices, double milliseconds)
{
    auto& f = Data().frame;
    if (loaded)
    {
        ++f.cacheLoads;
    }
    else
    {
        ++f.cacheBuilds;
    }
    f.cacheVertices += vertices;
    f.cacheMs += milliseconds;
}

void RenderProfiler::CpuTime(Cpu section, double milliseconds)
{
    auto& s = Data();
    (s.active ? s.frame.cpu : s.pendingCpu)[static_cast<std::size_t>(section)] += milliseconds;
}

void RenderProfiler::EndFrame()
{
    auto& s = Data();
    if (!s.active)
    {
        return;
    }
    if (!s.rendered)
    {
        EndRender();
    }
    const auto now = Clock::now();
    std::uint64_t calls = 0;
    for (auto count : s.frame.calls)
    {
        calls += count;
    }
    const double cpu = Milliseconds(s.frameStart, s.renderEnd);
    const double swap = Milliseconds(s.renderEnd, now);
    const double interval = s.previousValid ? Milliseconds(s.previousEnd, now) : -1;
    s.previousEnd = now;
    s.previousValid = true;
    s.frames << s.frameId << ',' << Milliseconds(s.origin, now) << ',' << interval << ',' << cpu
             << ',' << swap;
    for (double ms : s.frame.cpu)
    {
        s.frames << ',' << ms;
    }
    s.frames << ',' << calls;
    for (auto count : s.frame.calls)
    {
        s.frames << ',' << count;
    }
    const auto& f = s.frame;
    s.frames << ',' << f.dynamicBytes << ',' << f.staticBytes << ',' << f.objects << ','
             << f.triangles << ',' << f.cacheHits << ',' << f.cacheLoads << ',' << f.cacheBuilds
             << ',' << f.cacheVertices << ',' << f.cacheMs << ',' << f.hdr << ',' << f.enabled
             << ',' << f.compact << ',' << f.exposure << ',' << f.bloom << ',' << f.edge << ','
             << f.vignette << ',' << f.width << ',' << f.height << '\n';
    ++s.windowFrames;
    s.totalCalls += calls;
    s.minCalls = s.windowFrames == 1 ? calls : (std::min)(s.minCalls, calls);
    s.maxCalls = (std::max)(s.maxCalls, calls);
    const double seconds = Milliseconds(s.windowStart, now) / 1000.0;
    if (seconds >= 1)
    {
        std::ostringstream line;
        line << std::fixed << std::setprecision(2) << "[Render] FPS=" << s.windowFrames / seconds
             << " | frame_ms(avg)=" << seconds * 1000 / s.windowFrames
             << " | draws last/avg/min/max=" << calls << '/'
             << static_cast<double>(s.totalCalls) / s.windowFrames << '/' << s.minCalls << '/'
             << s.maxCalls << " | cpu_render_ms(last)=" << cpu << " swap_ms(last)=" << swap
             << " gpu_ms(latest)=" << s.latestGpuMs
             << " | upload_KiB(last)=" << f.dynamicBytes / 1024.0
             << " static_KiB=" << f.staticBytes / 1024.0
             << " | cache load/build(last)=" << f.cacheLoads << '/' << f.cacheBuilds << '\n';
        std::cout << line.str() << std::flush;
        s.frames.flush();
        s.events.flush();
        s.gpu.flush();
        s.windowStart = now;
        s.windowFrames = s.totalCalls = s.minCalls = s.maxCalls = 0;
    }
    s.active = false;
}
