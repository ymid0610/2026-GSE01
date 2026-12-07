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
#include "ExplorationScene.h"
#include "RenderProfiler.h"
#include "CanvasCoordinates.h"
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

    // 창이 화면에 표시될 때만 Windows 타이머 정밀도를 높이고 종료 시 원래대로 돌린다.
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

    // 앱은 구체적인 게임 규칙 대신 Scene 인터페이스를 통해 현재 씬을 실행한다.
    std::unique_ptr<Scene> scene;
    bool visible = true, smoke = false, windowTest = false;
    bool benchmarkMoving = false;
    int benchmarkFrames = 0, renderedFrames = 0, swapInterval = 1, assetGallery = 0, assetPage = 1;
    constexpr int BenchmarkWarmup = 120;
    int framebufferWidth = 1280, framebufferHeight = 800;
    int windowTestStage = 0;
    Clock::time_point iconifiedAt;
    double accumulator = 0;

    void ErrorCallback(int code, const char* description)
    {
        std::cerr << "[GLFW] " << code << ": " << description << '\n';
    }

    void ResetInput()
    {
        scene->ResetInput();
        input.Reset();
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
        std::ofstream output("sandbox-preview.bmp", std::ios::binary);
        output.write(reinterpret_cast<const char*>(&file), sizeof(file));
        output.write(reinterpret_cast<const char*>(&info), sizeof(info));
        output.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
        std::cout << "[Smoke] OpenGL frame captured: " << (output.good() ? "OK" : "FAILED") << '\n';
    }

    // 업데이트와 별개로 한 프레임을 그리고 화면에 표시한다.
    void Display()
    {
        RenderProfiler::BeginFrame();
        if (benchmarkFrames > 0)
        {
            if (benchmarkMoving)
            {
                const bool right = renderedFrames % 480 < 240;
                scene->Key('d', right);
                scene->Key('a', !right);
            }
            RenderProfiler::Scope update(RenderProfiler::Cpu::Update);
            scene->Update(1.0 / 60.0);
        }
        scene->Render(*renderer);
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
        if (renderer && (key == '[' || key == ']'))
        {
            auto& effects = renderer->Effects();
            effects.exposure =
                std::max(.4f, std::min(2.5f, effects.exposure + (key == ']' ? .1f : -.1f)));
            RenderProfiler::Event("exposure", std::to_string(effects.exposure));
            return;
        }
        scene->Key(key, true);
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
                scene->Arrow(key, true);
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
                scene->Arrow(event.special, false);
            }
        }
        else if (event.down)
        {
            KeyDown(event.character);
        }
        else
        {
            scene->Key(event.character, false);
        }
    }

    void MouseMoveCallback(GLFWwindow* target, double x, double y)
    {
        if (!scene)
        {
            return;
        }
        double canvasX = -1, canvasY = -1;
        int width = 0, height = 0;
        glfwGetWindowSize(target, &width, &height);
        CanvasCoordinates::FromWindow(
            x, y, width, height, framebufferWidth, framebufferHeight, canvasX, canvasY);
        scene->MouseMove(canvasX, canvasY);
    }

    void MouseButtonCallback(GLFWwindow* target, int button, int action, int)
    {
        if (!scene || (button != GLFW_MOUSE_BUTTON_LEFT && button != GLFW_MOUSE_BUTTON_RIGHT) ||
            action != GLFW_PRESS)
        {
            return;
        }
        double x = 0, y = 0, canvasX = 0, canvasY = 0;
        int width = 0, height = 0;
        glfwGetCursorPos(target, &x, &y);
        glfwGetWindowSize(target, &width, &height);
        if (CanvasCoordinates::FromWindow(
                x, y, width, height, framebufferWidth, framebufferHeight, canvasX, canvasY))
        {
            scene->MouseMove(canvasX, canvasY);
            if (button == GLFW_MOUSE_BUTTON_LEFT)
            {
                scene->Click(canvasX, canvasY);
            }
            else
            {
                scene->ContextClick(canvasX, canvasY);
            }
        }
    }

    void RefreshVisibility()
    {
        const bool next = glfwGetWindowAttrib(window, GLFW_VISIBLE) == GLFW_TRUE &&
                          glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_FALSE &&
                          framebufferWidth > 0 && framebufferHeight > 0;
        // 최소화 중에는 정밀 타이머를 해제해 불필요한 CPU 사용을 줄인다.
        timerResolution.Set(next);
        if (visible != next)
        {
            visible = next;
            ResetInput();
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
            ResetInput();
        }
    }

    void CursorCallback(GLFWwindow*, int entered)
    {
        if (!entered)
        {
            scene->MouseMove(-1, -1);
            ResetInput();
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

    // 씬 → HUD 렌더러 → 측정 쿼리 순서로 GPU 자원을 정리한다.
    void Close()
    {
        timerResolution.Set(false);
        if (scene)
        {
            scene->ReleaseGraphics();
            scene.reset();
        }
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

            else if (std::strcmp(argv[i], "--asset-page") == 0)
            {
                long page = 0;
                if (++i >= argc || !Integer(argv[i], 1, 100, page))
                {
                    return false;
                }
                assetPage = static_cast<int>(page);
            }
            else if (std::strcmp(argv[i], "--asset-gallery") == 0)
            {
                long category = 0;
                if (++i >= argc || !Integer(argv[i], 1, 7, category))
                {
                    return false;
                }
                assetGallery = static_cast<int>(category);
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
        std::cerr << "Options: --smoke --window-test "
                     "--vsync <0|1> --benchmark <frames> --benchmark-moving --asset-gallery <1..7> "
                     "--asset-page <1..100>\n";
        return 1;
    }
    // 1. 창과 OpenGL 컨텍스트를 만든 뒤 GLEW로 OpenGL 함수 주소를 불러온다.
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
    window = glfwCreateWindow(1280, 800, "Lost Orbit", nullptr, nullptr);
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
    // 2. 컨텍스트가 준비된 이후에만 GPU를 사용하는 객체를 생성한다.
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
    // 다른 게임씬을 시작하려면 이 생성 지점에서 Scene 구현체를 교체한다.
    scene.reset(new ExplorationScene(renderer->Effects(),
                                     smoke || benchmarkFrames > 0 || assetGallery > 0));
    scene->Update(0);
    if (assetGallery > 0)
    {
        scene->Key('v', true);
        scene->Key('v', false);
        scene->Key(static_cast<unsigned char>('0' + assetGallery), true);
        scene->Key(static_cast<unsigned char>('0' + assetGallery), false);
        for (int page = 1; page < assetPage; ++page)
        {
            scene->Arrow(GameKey::Right, true);
            scene->Arrow(GameKey::Right, false);
        }
    }

    PIXELFORMATDESCRIPTOR pixelFormat = {};
    const HDC contextDC = wglGetCurrentDC();
    DescribePixelFormat(contextDC, GetPixelFormat(contextDC), sizeof(pixelFormat), &pixelFormat);
    std::cout << "[Window] pixel format RGB=" << int(pixelFormat.cRedBits) << "/"
              << int(pixelFormat.cGreenBits) << "/" << int(pixelFormat.cBlueBits)
              << " alpha=" << int(pixelFormat.cAlphaBits)
              << " depth=" << int(pixelFormat.cDepthBits)
              << " stencil=" << int(pixelFormat.cStencilBits) << '\n';

    std::cout << "[Window] GLFW " << glfwGetVersionString() << " | vsync=" << swapInterval
              << " | fixed update=60 Hz\n";
    glfwSetKeyCallback(window, KeyCallback);
    glfwSetMouseButtonCallback(window, MouseButtonCallback);
    glfwSetCursorPosCallback(window, MouseMoveCallback);
    glfwSetFramebufferSizeCallback(window, FramebufferCallback);
    glfwSetWindowIconifyCallback(window, IconifyCallback);
    glfwSetWindowFocusCallback(window, FocusCallback);
    glfwSetCursorEnterCallback(window, CursorCallback);
    auto lastTick = Clock::now();
    RefreshVisibility();
    // 3. 이벤트 처리 → 고정 간격 업데이트 → 그리기를 반복한다.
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
        if (glfwWindowShouldClose(window) || scene->WantsExit())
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
        if (visible && benchmarkFrames == 0)
        {
            // 렌더링 FPS와 이동 속도를 분리하고, 긴 지연 뒤 업데이트가 폭주하지 않게 제한한다.
            accumulator += std::min(delta, .1);
            constexpr double timestep = 1.0 / 60.0;
            while (accumulator >= timestep)
            {
                RenderProfiler::Scope update(RenderProfiler::Cpu::Update);
                scene->Update(timestep);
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
    // 4. GPU 자원을 모두 해제한 다음 컨텍스트와 창을 닫는다.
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
