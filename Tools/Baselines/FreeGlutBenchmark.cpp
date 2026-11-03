/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)

This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/
#include "stdafx.h"
#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "LevelOne.h"
#include "OpenWorld.h"
#include "RenderProfiler.h"
#include <chrono>
#include <iostream>
#include <memory>
#include <algorithm>
#include <fstream>
#include <cstring>
#include <cstdlib>
#include "MonitoringServer.h"

namespace
{
    std::unique_ptr<Renderer> renderer;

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
            if (key == GLUT_KEY_F8 && down)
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
        }
    };

    GameModes prototype;
    using Clock = std::chrono::steady_clock;
    Clock::time_point lastTick;
    double accumulator = 0;
    bool visible = true;
    bool smoke = false;
    int smokeFrames = 0;
    int benchmarkFrames = 0;
    constexpr int BenchmarkWarmup = 120;
    int renderedFrames = 0;
    bool benchmarkMoving = false;
    Monitoring::Server monitor;
    unsigned short monitorPort = 8765;
    bool monitorEnabled = true;
    std::string monitorSession;
    std::uint64_t monitorSequence = 0;
    Clock::time_point lastPublish;

    void PublishMonitoring()
    {
        monitor.Publish(prototype.colony.MonitoringJson(
            monitorSession, ++monitorSequence, !prototype.legacy, visible));
    }

    void CaptureSmokeFrame()
    {
        const int width = 1280, height = 800;
        std::vector<unsigned char> pixels(width * height * 3);
        glReadBuffer(GL_BACK);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glReadPixels(0, 0, width, height, GL_BGR, GL_UNSIGNED_BYTE, pixels.data());
        BITMAPFILEHEADER file = {};
        BITMAPINFOHEADER info = {};
        file.bfType = 0x4d42;
        file.bfOffBits = sizeof(file) + sizeof(info);
        file.bfSize = file.bfOffBits + static_cast<DWORD>(pixels.size());
        info.biSize = sizeof(info);
        info.biWidth = width;
        info.biHeight = height;
        info.biPlanes = 1;
        info.biBitCount = 24;
        std::ofstream output("open-world-preview.bmp", std::ios::binary);
        output.write(reinterpret_cast<const char*>(&file), sizeof(file));
        output.write(reinterpret_cast<const char*>(&info), sizeof(info));
        output.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
        std::cout << "[Smoke] OpenGL frame captured: " << (output.good() ? "OK" : "FAILED") << '\n';
    }

    void Display()
    {
        if (!renderer)
        {
            return;
        }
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
        if (smoke && ++smokeFrames == 90)
        {
            CaptureSmokeFrame();
            glutLeaveMainLoop();
        }
        glutSwapBuffers();
        RenderProfiler::EndFrame();
        if (benchmarkFrames > 0 && ++renderedFrames >= benchmarkFrames + BenchmarkWarmup)
        {
            glutLeaveMainLoop();
        }
    }

    void Timer(int)
    {
        if (!renderer)
        {
            return;
        }
        auto now = Clock::now();
        double delta = std::chrono::duration<double>(now - lastTick).count();
        lastTick = now;
        if (monitorEnabled && std::chrono::duration<double>(now - lastPublish).count() >= .5)
        {
            PublishMonitoring();
            lastPublish = now;
        }
        if (visible || !prototype.legacy)
        {
            accumulator += (std::min)(delta, .1);
            const double timestep = 1.0 / 60.0;
            while (benchmarkFrames == 0 && accumulator >= timestep)
            {
                {
                    RenderProfiler::Scope cpu(RenderProfiler::Cpu::Update);
                    prototype.Update(timestep);
                }
                accumulator -= timestep;
            }
            if (visible)
            {
                glutPostRedisplay();
            }
        }
        glutTimerFunc(16, Timer, 0);
    }

    void KeyDown(unsigned char key, int, int)
    {
        if (key == 27)
        {
            glutLeaveMainLoop();
            return;
        }
        if (renderer && (key == '[' || key == ']'))
        {
            auto& effects = renderer->Effects();
            effects.exposure =
                (std::max)(.4f, (std::min)(2.5f, effects.exposure + (key == ']' ? .1f : -.1f)));
            RenderProfiler::Event("exposure", std::to_string(effects.exposure));
            return;
        }
        prototype.Key(key, true);
    }

    void KeyUp(unsigned char key, int, int)
    {
        prototype.Key(key, false);
    }

    void ArrowDown(int key, int, int)
    {
        if (renderer)
        {
            auto& effects = renderer->Effects();
            switch (key)
            {
                case GLUT_KEY_F2:
                    effects.enabled = !effects.enabled;
                    RenderProfiler::Event("post_setting", "F2");
                    return;
                case GLUT_KEY_F3:
                    effects.vignetteStrength = effects.vignetteStrength > 0 ? 0.f : .26f;
                    RenderProfiler::Event("post_setting", "F3");
                    return;
                case GLUT_KEY_F4:
                    effects.edgeBlurStrength = effects.edgeBlurStrength > 0 ? 0.f : .65f;
                    RenderProfiler::Event("post_setting", "F4");
                    return;
                case GLUT_KEY_F5:
                    effects.bloomStrength =
                        effects.bloomStrength > 0 ? 0.f : PostProcessSettings{}.bloomStrength;
                    RenderProfiler::Event("post_setting", "F5");
                    return;
                case GLUT_KEY_F7:
                    effects.compact = !effects.compact;
                    RenderProfiler::Event("post_mode", effects.compact ? "compact" : "reference");
                    std::cout << "[Render] Post-processing mode: "
                              << (effects.compact ? "compact" : "reference") << '\n';
                    return;
                case GLUT_KEY_F6:
                    effects = PostProcessSettings{};
                    RenderProfiler::Event("post_setting", "F6");
                    return;
            }
        }
        prototype.Arrow(key, true);
    }

    void ArrowUp(int key, int, int)
    {
        prototype.Arrow(key, false);
    }

    void Reshape(int width, int height)
    {
        if (renderer)
        {
            renderer->Resize(width, height);
        }
    }

    void Visibility(int state)
    {
        RenderProfiler::Reset();
        visible = state == GLUT_VISIBLE;
        if (!visible)
        {
            prototype.ResetInput();
            accumulator = 0;
        }
    }

    void Entry(int state)
    {
        if (state == GLUT_LEFT)
        {
            prototype.ResetInput();
        }
    }

    void Close()
    {
        monitor.Stop();
        prototype.colony.ReleaseGraphics();
        renderer.reset();
        RenderProfiler::Shutdown();
    }
}

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--monitor-port") == 0)
        {
            if (i + 1 >= argc)
            {
                std::cerr << "--monitor-port requires a port between 1024 and 65535.\n";
                return 1;
            }
            char* end = nullptr;
            const long port = std::strtol(argv[i + 1], &end, 10);
            if (*end != '\0' || port < 1024 || port > 65535)
            {
                std::cerr << "Invalid monitoring port.\n";
                return 1;
            }
            monitorPort = static_cast<unsigned short>(port);
            for (int j = i; j + 2 < argc; ++j)
            {
                argv[j] = argv[j + 2];
            }
            argc -= 2;
            --i;
            continue;
        }
        if (std::strcmp(argv[i], "--benchmark") == 0)
        {
            if (i + 1 >= argc)
            {
                std::cerr << "--benchmark requires a positive sample-frame count.\n";
                return 1;
            }
            char* end = nullptr;
            const long count = std::strtol(argv[i + 1], &end, 10);
            if (*end || count < 1 || count > 100000)
            {
                return 1;
            }
            benchmarkFrames = static_cast<int>(count);
            for (int j = i; j + 2 < argc; ++j)
            {
                argv[j] = argv[j + 2];
            }
            argc -= 2;
            --i;
            continue;
        }
        if (std::strcmp(argv[i], "--benchmark-moving") == 0 ||
            std::strcmp(argv[i], "--quarry") == 0)
        {
            if (std::strcmp(argv[i], "--quarry") == 0)
            {
                prototype.legacy = true;
            }
            else
            {
                benchmarkMoving = true;
            }
            for (int j = i; j + 1 < argc; ++j)
            {
                argv[j] = argv[j + 1];
            }
            --argc;
            --i;
            continue;
        }
        if (std::strcmp(argv[i], "--no-monitor") == 0)
        {
            monitorEnabled = false;
            for (int j = i; j + 1 < argc; ++j)
            {
                argv[j] = argv[j + 1];
            }
            --argc;
            --i;
            continue;
        }
        if (std::strcmp(argv[i], "--smoke") == 0)
        {
            smoke = true;
            for (int j = i; j + 1 < argc; ++j)
            {
                argv[j] = argv[j + 1];
            }
            --argc;
            --i;
        }
    }
    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_CORE_PROFILE);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH);
    glutInitWindowSize(1280, 800);
    glutInitWindowPosition(80, 60);
    int window = glutCreateWindow("LOST ORBIT | Living Colony Prototype");
    if (window <= 0)
    {
        return 1;
    }
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glewExperimental = GL_TRUE;
    GLenum result = glewInit();
    if (result != GLEW_OK || !GLEW_VERSION_3_3)
    {
        std::cerr << "OpenGL 3.3 initialization failed. Check the graphics driver.\n";
        glutDestroyWindow(window);
        return 1;
    }
    // Some GLEW versions probe deprecated enums in a core context.
    while (glGetError() != GL_NO_ERROR)
    {
    }
    RenderProfiler::Initialize();
    renderer.reset(new Renderer(1280, 800));
    if (!renderer->IsInitialized())
    {
        std::cerr << "Renderer initialization failed. Check the Shaders directory.\n";
        renderer.reset();
        RenderProfiler::Shutdown();
        glutDestroyWindow(window);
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
    std::cout << "[Render] Profiling enabled: 1-second FPS and GL draw calls/frame (world + HUD + "
                 "post-processing).\n";
    glutIgnoreKeyRepeat(1);
    glutDisplayFunc(Display);
    glutReshapeFunc(Reshape);
    glutKeyboardFunc(KeyDown);
    glutKeyboardUpFunc(KeyUp);
    glutSpecialFunc(ArrowDown);
    glutSpecialUpFunc(ArrowUp);
    glutVisibilityFunc(Visibility);
    glutEntryFunc(Entry);
    glutCloseFunc(Close);
    lastTick = Clock::now();
    lastPublish = lastTick;
    glutTimerFunc(16, Timer, 0);
    if (benchmarkFrames > 0)
    {
        glutIdleFunc(Display);
    }
    glutMainLoop();
    // freeglut's close callback releases GL resources before destroying the context.
    return 0;
}
