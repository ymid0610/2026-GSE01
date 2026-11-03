/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)

This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/
#include "stdafx.h"
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#include "Dependencies/glew.h"
#include "GlfwInput.h"
#include "Renderer.h"
#include "LevelOne.h"
#include "OpenWorld.h"
#include "RenderProfiler.h"
#include "MonitoringServer.h"
#include <chrono>
#include <iostream>
#include <memory>
#include <algorithm>
#include <fstream>
#include <cstring>
#include <cstdlib>

namespace
{
    using Clock = std::chrono::steady_clock;
    std::unique_ptr<Renderer> renderer;
    GLFWwindow* window = nullptr;
    GlfwInput::State input;

    class TimerResolution
    {
    public:
        ~TimerResolution()
        {
            Set(false);
        }

        void Set(bool enabled)
        {
            if (enabled && !active)
            {
                active = timeBeginPeriod(1) == TIMERR_NOERROR;
            }
            else if (!enabled && active)
            {
                timeEndPeriod(1);
                active = false;
            }
        }

    private:
        bool active = false;
    } timerResolution;

    struct GameModes
    {
        LevelOne quarry;
        OpenWorld colony;
        bool legacy = false;

        void Update(double dt)
        {
            if (legacy)
            {
                quarry.Update(dt);
            }
            else
            {
                colony.Update(dt);
            }
        }

        void Render(Renderer& r)
        {
            if (legacy)
            {
                quarry.Render(r);
            }
            else
            {
                colony.Render(r);
            }
        }

        void Key(unsigned char key, bool down)
        {
            if (legacy)
            {
                quarry.Key(key, down);
            }
            else
            {
                colony.Key(key, down);
            }
        }

        void Arrow(int key, bool down)
        {
            if (key == GameKey::F8 && down)
            {
                ResetInput();
                legacy = !legacy;
                return;
            }
            if (legacy)
            {
                quarry.Arrow(key, down);
            }
            else
            {
                colony.Arrow(key, down);
            }
        }

        void ResetInput()
        {
            quarry.ResetInput();
            colony.ResetInput();
            input.Reset();
        }
    };

    GameModes prototype;
    Monitoring::Server monitor;
    unsigned short monitorPort = 8765;
    bool monitorEnabled = true, visible = true, smoke = false, windowTest = false;
    bool benchmarkMoving = false;
    int benchmarkFrames = 0, renderedFrames = 0, swapInterval = 1;
    constexpr int BenchmarkWarmup = 120;
    int framebufferWidth = 1280, framebufferHeight = 800;
    int windowTestStage = 0;
    Clock::time_point iconifiedAt;
    std::string monitorSession;
    std::uint64_t monitorSequence = 0;
    Clock::time_point lastPublish;
    double accumulator = 0;

    void ErrorCallback(int code, const char* description)
    {
        std::cerr << "[GLFW] " << code << ": " << description << '\n';
    }

    void PublishMonitoring()
    {
        monitor.Publish(prototype.colony.MonitoringJson(
            monitorSession, ++monitorSequence, !prototype.legacy, visible));
    }

    void CaptureSmokeFrame()
    {
        const int stride = (framebufferWidth * 3 + 3) & ~3;
        std::vector<unsigned char> pixels(static_cast<std::size_t>(stride) * framebufferHeight);
        glReadBuffer(GL_BACK);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glReadPixels(
            0, 0, framebufferWidth, framebufferHeight, GL_BGR, GL_UNSIGNED_BYTE, pixels.data());
        BITMAPFILEHEADER file = {};
        BITMAPINFOHEADER info = {};
        file.bfType = 0x4d42;
        file.bfOffBits = sizeof(file) + sizeof(info);
        file.bfSize = file.bfOffBits + static_cast<DWORD>(pixels.size());
        info.biSize = sizeof(info);
        info.biWidth = framebufferWidth;
        info.biHeight = framebufferHeight;
        info.biPlanes = 1;
        info.biBitCount = 24;
        info.biSizeImage = static_cast<DWORD>(pixels.size());
        std::ofstream output("open-world-preview.bmp", std::ios::binary);
        output.write(reinterpret_cast<const char*>(&file), sizeof(file));
        output.write(reinterpret_cast<const char*>(&info), sizeof(info));
        output.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
        std::cout << "[Smoke] OpenGL frame captured: " << (output.good() ? "OK" : "FAILED") << '\n';
    }

    void Display()
    {
        RenderProfiler::BeginFrame();
        if (benchmarkFrames > 0)
        {
            if (benchmarkMoving)
            {
                const bool right = renderedFrames % 480 < 240;
                prototype.Key('d', right);
                prototype.Key('a', !right);
            }
            RenderProfiler::Scope update(RenderProfiler::Cpu::Update);
            prototype.Update(1.0 / 60.0);
        }
        prototype.Render(*renderer);
        RenderProfiler::EndRender();
        ++renderedFrames;
        if (smoke && renderedFrames == 90)
        {
            CaptureSmokeFrame();
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }
        glfwSwapBuffers(window);
        RenderProfiler::EndFrame();
        if (benchmarkFrames > 0 && renderedFrames >= benchmarkFrames + BenchmarkWarmup)
        {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }
    }

    void KeyDown(unsigned char key)
    {
        if (key == 27)
        {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
            return;
        }
        if (renderer && (key == '[' || key == ']'))
        {
            auto& effects = renderer->Effects();
            effects.exposure =
                std::max(.4f, std::min(2.5f, effects.exposure + (key == ']' ? .1f : -.1f)));
            RenderProfiler::Event("exposure", std::to_string(effects.exposure));
            return;
        }
        prototype.Key(key, true);
    }

    void ArrowDown(int key)
    {
        auto& effects = renderer->Effects();
        switch (key)
        {
            case GameKey::F2:
                effects.enabled = !effects.enabled;
                break;
            case GameKey::F3:
                effects.vignetteStrength = effects.vignetteStrength > 0 ? 0.f : .26f;
                break;
            case GameKey::F4:
                effects.edgeBlurStrength = effects.edgeBlurStrength > 0 ? 0.f : .65f;
                break;
            case GameKey::F5:
                effects.bloomStrength =
                    effects.bloomStrength > 0 ? 0.f : PostProcessSettings{}.bloomStrength;
                break;
            case GameKey::F6:
                effects = PostProcessSettings{};
                break;
            case GameKey::F7:
                effects.compact = !effects.compact;
                RenderProfiler::Event("post_mode", effects.compact ? "compact" : "reference");
                return;
            default:
                prototype.Arrow(key, true);
                return;
        }
        RenderProfiler::Event("post_setting", "F" + std::to_string(key));
    }

    void KeyCallback(GLFWwindow*, int key, int, int action, int mods)
    {
        const auto event = input.Translate(key, action, mods);
        if (!event.valid)
        {
            return;
        }
        if (event.special)
        {
            if (event.down)
            {
                ArrowDown(event.special);
            }
            else
            {
                prototype.Arrow(event.special, false);
            }
        }
        else if (event.down)
        {
            KeyDown(event.character);
        }
        else
        {
            prototype.Key(event.character, false);
        }
    }

    void RefreshVisibility()
    {
        const bool next = glfwGetWindowAttrib(window, GLFW_VISIBLE) == GLFW_TRUE &&
                          glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_FALSE &&
                          framebufferWidth > 0 && framebufferHeight > 0;
        // Match the old FreeGLUT scheduler precision without keeping it while minimized.
        timerResolution.Set(next);
        if (visible != next)
        {
            visible = next;
            prototype.ResetInput();
            accumulator = 0;
            RenderProfiler::Reset();
        }
    }

    void FramebufferCallback(GLFWwindow*, int width, int height)
    {
        framebufferWidth = width;
        framebufferHeight = height;
        RefreshVisibility();
        if (renderer && width > 0 && height > 0)
        {
            renderer->Resize(width, height);
        }
    }

    void IconifyCallback(GLFWwindow*, int)
    {
        RefreshVisibility();
    }

    void FocusCallback(GLFWwindow*, int focused)
    {
        if (!focused)
        {
            prototype.ResetInput();
        }
    }

    void CursorCallback(GLFWwindow*, int entered)
    {
        if (!entered)
        {
            prototype.ResetInput();
        }
    }

    void WindowTestStep()
    {
        if (windowTestStage == 0 && renderedFrames >= 10)
        {
            glfwSetWindowSize(window, 1237, 773);
            windowTestStage = 1;
            std::cout << "[WindowTest] odd-size framebuffer resize requested\n";
        }
        else if (windowTestStage == 1 && renderedFrames >= 20)
        {
            glfwIconifyWindow(window);
            iconifiedAt = Clock::now();
            windowTestStage = 2;
        }
        else if (windowTestStage == 2 &&
                 Clock::now() - iconifiedAt > std::chrono::milliseconds(150))
        {
            glfwRestoreWindow(window);
            windowTestStage = 3;
            std::cout << "[WindowTest] iconify/restore completed\n";
        }
        else if (windowTestStage == 3 && renderedFrames >= 30)
        {
            glfwSetWindowSize(window, 1280, 800);
            windowTestStage = 4;
        }
    }

    void Close()
    {
        timerResolution.Set(false);
        monitor.Stop();
        prototype.colony.ReleaseGraphics();
        renderer.reset();
        RenderProfiler::Shutdown();
    }

    bool Integer(const char* text, long low, long high, long& value)
    {
        char* end = nullptr;
        value = std::strtol(text, &end, 10);
        return end != text && *end == '\0' && value >= low && value <= high;
    }

    bool Arguments(int argc, char** argv)
    {
        bool explicitSwap = false;
        for (int i = 1; i < argc; ++i)
        {
            if (std::strcmp(argv[i], "--smoke") == 0)
            {
                smoke = true;
            }
            else if (std::strcmp(argv[i], "--window-test") == 0)
            {
                smoke = windowTest = true;
            }
            else if (std::strcmp(argv[i], "--no-monitor") == 0)
            {
                monitorEnabled = false;
            }
            else if (std::strcmp(argv[i], "--quarry") == 0)
            {
                prototype.legacy = true;
            }
            else if (std::strcmp(argv[i], "--benchmark-moving") == 0)
            {
                benchmarkMoving = true;
            }
            else if (std::strcmp(argv[i], "--benchmark") == 0)
            {
                long count = 0;
                if (++i >= argc || !Integer(argv[i], 1, 100000, count))
                {
                    return false;
                }
                benchmarkFrames = static_cast<int>(count);
            }
            else if (std::strcmp(argv[i], "--monitor-port") == 0)
            {
                long port = 0;
                if (++i >= argc || !Integer(argv[i], 1024, 65535, port))
                {
                    return false;
                }
                monitorPort = static_cast<unsigned short>(port);
            }
            else if (std::strcmp(argv[i], "--vsync") == 0)
            {
                long interval = 0;
                if (++i >= argc || !Integer(argv[i], 0, 1, interval))
                {
                    return false;
                }
                swapInterval = static_cast<int>(interval);
                explicitSwap = true;
            }
            else
            {
                return false;
            }
        }
        if (benchmarkMoving && benchmarkFrames == 0)
        {
            return false;
        }
        if (benchmarkFrames > 0 && !explicitSwap)
        {
            swapInterval = 0;
        }
        return true;
    }
}

int main(int argc, char** argv)
{
    if (!Arguments(argc, argv))
    {
        std::cerr
            << "Options: --smoke --window-test --quarry --no-monitor --monitor-port <1024..65535> "
               "--vsync <0|1> --benchmark <frames> --benchmark-moving\n";
        return 1;
    }
    glfwSetErrorCallback(ErrorCallback);
    if (!glfwInit())
    {
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_RED_BITS, 8);
    glfwWindowHint(GLFW_GREEN_BITS, 8);
    glfwWindowHint(GLFW_BLUE_BITS, 8);
    glfwWindowHint(GLFW_ALPHA_BITS, 8);
    glfwWindowHint(GLFW_DEPTH_BITS, 24);
    glfwWindowHint(GLFW_STENCIL_BITS, 0);
    glfwWindowHint(GLFW_SAMPLES, 0);
    glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_FALSE);
    window = glfwCreateWindow(1280, 800, "LOST ORBIT | GLFW Living Colony", nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return 1;
    }
    glfwSetWindowPos(window, 80, 60);
    glfwMakeContextCurrent(window);
    glfwSwapInterval(swapInterval);
    glewExperimental = GL_TRUE;
    const GLenum result = glewInit();
    if (result != GLEW_OK || !GLEW_VERSION_3_3)
    {
        std::cerr << "OpenGL 3.3 initialization failed. Check the graphics driver.\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
    while (glGetError() != GL_NO_ERROR)
    {
    }
    glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
    RenderProfiler::Initialize();
    renderer.reset(new Renderer(framebufferWidth, framebufferHeight));
    if (!renderer->IsInitialized())
    {
        std::cerr << "Renderer initialization failed. Check the Shaders directory.\n";
        Close();
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
    prototype.Update(0);

    PIXELFORMATDESCRIPTOR pixelFormat = {};
    const HDC contextDC = wglGetCurrentDC();
    DescribePixelFormat(contextDC, GetPixelFormat(contextDC), sizeof(pixelFormat), &pixelFormat);
    std::cout << "[Window] pixel format RGB=" << int(pixelFormat.cRedBits) << "/"
              << int(pixelFormat.cGreenBits) << "/" << int(pixelFormat.cBlueBits)
              << " alpha=" << int(pixelFormat.cAlphaBits)
              << " depth=" << int(pixelFormat.cDepthBits)
              << " stencil=" << int(pixelFormat.cStencilBits) << '\n';

    monitorSession = std::to_string(GetCurrentProcessId()) + "-" +
                     std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    if (monitorEnabled)
    {
        wchar_t executable[32768] = {};
        GetModuleFileNameW(nullptr, executable, 32768);
        std::wstring directory(executable);
        directory = directory.substr(0, directory.find_last_of(L"\\/") + 1);
        PublishMonitoring();
        if (!monitor.Start(monitorPort, directory + L"Monitoring/index.html"))
        {
            std::cerr << "[Monitor] " << monitor.Error() << '\n';
            monitorEnabled = false;
        }
        else
        {
            std::cout << "[Monitor] http://127.0.0.1:" << monitorPort << "/ (JSON: /api/state)\n";
        }
    }
    std::cout << "[Window] GLFW " << glfwGetVersionString() << " | vsync=" << swapInterval
              << " | fixed update=60 Hz\n";
    glfwSetKeyCallback(window, KeyCallback);
    glfwSetFramebufferSizeCallback(window, FramebufferCallback);
    glfwSetWindowIconifyCallback(window, IconifyCallback);
    glfwSetWindowFocusCallback(window, FocusCallback);
    glfwSetCursorEnterCallback(window, CursorCallback);
    auto lastTick = Clock::now();
    lastPublish = lastTick;
    RefreshVisibility();
    while (!glfwWindowShouldClose(window))
    {
        if (visible)
        {
            glfwPollEvents();
        }
        else
        {
            glfwWaitEventsTimeout(1.0 / 60.0);
        }
        if (glfwWindowShouldClose(window))
        {
            break;
        }
        if (windowTest)
        {
            WindowTestStep();
        }
        const auto now = Clock::now();
        const double delta = std::chrono::duration<double>(now - lastTick).count();
        lastTick = now;
        if (monitorEnabled && std::chrono::duration<double>(now - lastPublish).count() >= .5)
        {
            PublishMonitoring();
            lastPublish = now;
        }
        if (benchmarkFrames == 0 && (visible || !prototype.legacy))
        {
            accumulator += std::min(delta, .1);
            constexpr double timestep = 1.0 / 60.0;
            while (accumulator >= timestep)
            {
                RenderProfiler::Scope update(RenderProfiler::Cpu::Update);
                prototype.Update(timestep);
                accumulator -= timestep;
            }
        }
        if (visible)
        {
            Display();
        }
    }
    if (windowTest)
    {
        std::cout << "[WindowTest] " << (windowTestStage == 4 ? "PASS" : "FAILED")
                  << " framebuffer=" << framebufferWidth << "x" << framebufferHeight << '\n';
    }
    const GLenum finalError = glGetError();
    Close();
    // GPU objects and timer queries must die while their context is still current.
    glfwDestroyWindow(window);
    window = nullptr;
    glfwTerminate();
    if (finalError != GL_NO_ERROR)
    {
        std::cerr << "[Window] OpenGL error before shutdown: " << finalError << '\n';
        return 1;
    }
    return windowTest && windowTestStage != 4 ? 1 : 0;
}
