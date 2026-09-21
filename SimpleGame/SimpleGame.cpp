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
#include "RenderProfiler.h"
#include <chrono>
#include <iostream>
#include <memory>
#include <algorithm>

namespace
{
    std::unique_ptr<Renderer> renderer;
    LevelOne prototype;
    using Clock = std::chrono::steady_clock;
    Clock::time_point lastTick;
    double accumulator = 0;
    bool visible = true;

    void Display()
    {
        if (!renderer)
        {
            return;
        }
        RenderProfiler::BeginFrame();
        prototype.Render(*renderer);
        glutSwapBuffers();
        RenderProfiler::EndFrame();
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
        if (visible)
        {
            accumulator += (std::min)(delta, .1);
            const double timestep = 1.0 / 60.0;
            while (accumulator >= timestep)
            {
                prototype.Update(timestep);
                accumulator -= timestep;
            }
            glutPostRedisplay();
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
                    return;
                case GLUT_KEY_F3:
                    effects.vignetteStrength = effects.vignetteStrength > 0 ? 0.f : .26f;
                    return;
                case GLUT_KEY_F4:
                    effects.edgeBlurStrength = effects.edgeBlurStrength > 0 ? 0.f : .65f;
                    return;
                case GLUT_KEY_F5:
                    effects.bloomStrength =
                        effects.bloomStrength > 0 ? 0.f : PostProcessSettings{}.bloomStrength;
                    return;
                case GLUT_KEY_F6:
                    effects = PostProcessSettings{};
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
        renderer.reset();
    }
}

int main(int argc, char** argv)
{
    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_CORE_PROFILE);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(1280, 800);
    glutInitWindowPosition(80, 60);
    int window = glutCreateWindow("WOL-EUM | Level 01 - Silent Quarry");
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
    renderer.reset(new Renderer(1280, 800));
    if (!renderer->IsInitialized())
    {
        std::cerr << "Renderer initialization failed. Check the Shaders directory.\n";
        renderer.reset();
        glutDestroyWindow(window);
        return 1;
    }
    prototype.Update(0);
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
    glutTimerFunc(16, Timer, 0);
    glutMainLoop();
    // freeglut's close callback releases GL resources before destroying the context.
    return 0;
}
