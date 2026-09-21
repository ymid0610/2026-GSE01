#include "stdafx.h"
#include "RenderProfiler.h"
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <sstream>

RenderProfiler::Counters& RenderProfiler::State()
{
    static Counters counters;
    return counters;
}

void RenderProfiler::Reset()
{
    State() = Counters{};
}

void RenderProfiler::BeginFrame()
{
    auto& counters = State();
    if (!counters.windowStarted)
    {
        counters.windowStart = Clock::now();
        counters.windowStarted = true;
    }
    counters.drawCalls = 0;
    counters.frameActive = true;
}

void RenderProfiler::RecordDraw()
{
    auto& counters = State();
    if (counters.frameActive)
    {
        ++counters.drawCalls;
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

void RenderProfiler::EndFrame()
{
    auto& counters = State();
    if (!counters.frameActive)
    {
        return;
    }
    counters.frameActive = false;
    ++counters.frames;
    counters.totalDrawCalls += counters.drawCalls;
    counters.minimumDrawCalls = counters.frames == 1
                                    ? counters.drawCalls
                                    : (std::min)(counters.minimumDrawCalls, counters.drawCalls);
    counters.maximumDrawCalls = (std::max)(counters.maximumDrawCalls, counters.drawCalls);

    const auto now = Clock::now();
    const double seconds = std::chrono::duration<double>(now - counters.windowStart).count();
    if (seconds < 1.0)
    {
        return;
    }
    // Wall-clock FPS includes update, timer wait and buffer swap, not GPU execution time.
    std::ostringstream log;
    log << std::fixed << std::setprecision(1) << "[Render] FPS=" << counters.frames / seconds
        << " | frame_ms(avg)=" << seconds * 1000.0 / counters.frames
        << " | draw_calls/frame last=" << counters.drawCalls
        << " avg=" << static_cast<double>(counters.totalDrawCalls) / counters.frames
        << " min=" << counters.minimumDrawCalls << " max=" << counters.maximumDrawCalls
        << " | frames=" << counters.frames << '\n';
    std::cout << log.str() << std::flush;

    // Keep this boundary so logging overhead is reflected in the next FPS sample.
    counters = Counters{};
    counters.windowStart = now;
    counters.windowStarted = true;
}
