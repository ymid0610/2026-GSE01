#include "stdafx.h"
#include "RenderProfiler.h"
#include "PostProcess.h"
#include <windows.h>
#include <string>
#include <fstream>
#include <iterator>
#include <iostream>
#include <algorithm>

namespace
{
    std::string Load(const wchar_t* name)
    {
        wchar_t executable[32768] = {};
        GetModuleFileNameW(nullptr, executable, 32768);
        std::wstring directory(executable);
        directory = directory.substr(0, directory.find_last_of(L"\\/") + 1);
        const std::wstring candidates[] = {directory + L"Shaders/" + name,
                                           std::wstring(L"Shaders/") + name,
                                           std::wstring(L"SimpleGame/Shaders/") + name};
        for (const auto& path : candidates)
        {
            std::ifstream input(path.c_str(), std::ios::binary);
            if (input)
            {
                return std::string(std::istreambuf_iterator<char>(input),
                                   std::istreambuf_iterator<char>());
            }
        }
        std::wcerr << L"Post-processing shader missing: " << name << L'\n';
        return {};
    }

    GLuint Shader(GLenum type, const wchar_t* name)
    {
        std::string source = Load(name);
        if (source.empty())
        {
            return 0;
        }
        GLuint shader = glCreateShader(type);
        if (!shader)
        {
            return 0;
        }
        const char* data = source.c_str();
        glShaderSource(shader, 1, &data, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok)
        {
            char log[4096] = {};
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::cerr << log << '\n';
            glDeleteShader(shader);
            return 0;
        }
        return shader;
    }

    GLuint Program(const wchar_t* fragment)
    {
        GLuint vs = Shader(GL_VERTEX_SHADER, L"Fullscreen.vs"),
               fs = Shader(GL_FRAGMENT_SHADER, fragment);
        if (!vs || !fs)
        {
            if (vs)
            {
                glDeleteShader(vs);
            }
            if (fs)
            {
                glDeleteShader(fs);
            }
            return 0;
        }
        GLuint program = glCreateProgram();
        if (!program)
        {
            glDeleteShader(vs);
            glDeleteShader(fs);
            return 0;
        }
        glAttachShader(program, vs);
        glAttachShader(program, fs);
        glLinkProgram(program);
        glDeleteShader(vs);
        glDeleteShader(fs);
        GLint ok = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok)
        {
            char log[4096] = {};
            glGetProgramInfoLog(program, sizeof(log), nullptr, log);
            std::cerr << log << '\n';
            glDeleteProgram(program);
            return 0;
        }
        return program;
    }

    void Bind(GLuint texture, int unit)
    {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, texture);
    }
}

PostProcess::PostProcess()
{
    extractProgram = Program(L"BloomExtract.fs");
    blurProgram = Program(L"GaussianBlur.fs");
    compositeProgram = Program(L"Composite.fs");
    if (!extractProgram || !blurProgram || !compositeProgram)
    {
        return;
    }
    glGenVertexArrays(1, &fullscreenVAO);
    glUseProgram(extractProgram);
    glUniform1i(glGetUniformLocation(extractProgram, "u_Source"), 0);
    thresholdLocation = glGetUniformLocation(extractProgram, "u_Threshold");
    glUseProgram(blurProgram);
    glUniform1i(glGetUniformLocation(blurProgram, "u_Source"), 0);
    directionLocation = glGetUniformLocation(blurProgram, "u_Direction");
    glUseProgram(compositeProgram);
    glUniform1i(glGetUniformLocation(compositeProgram, "u_Scene"), 0);
    glUniform1i(glGetUniformLocation(compositeProgram, "u_Bloom"), 1);
    glUniform1i(glGetUniformLocation(compositeProgram, "u_SoftScene"), 2);
    glUniform1i(glGetUniformLocation(compositeProgram, "u_WideBloom"), 3);
    enabledLocation = glGetUniformLocation(compositeProgram, "u_Enabled");
    exposureLocation = glGetUniformLocation(compositeProgram, "u_Exposure");
    bloomLocation = glGetUniformLocation(compositeProgram, "u_BloomStrength");
    vignetteLocation = glGetUniformLocation(compositeProgram, "u_Vignette");
    edgeLocation = glGetUniformLocation(compositeProgram, "u_EdgeBlur");
    compactLocation = glGetUniformLocation(compositeProgram, "u_Compact");
    initialized = fullscreenVAO != 0;
}

PostProcess::~PostProcess()
{
    ReleaseTargets();
    if (fullscreenVAO)
    {
        glDeleteVertexArrays(1, &fullscreenVAO);
    }
    if (extractProgram)
    {
        glDeleteProgram(extractProgram);
    }
    if (blurProgram)
    {
        glDeleteProgram(blurProgram);
    }
    if (compositeProgram)
    {
        glDeleteProgram(compositeProgram);
    }
}

void PostProcess::ReleaseTargets()
{
    Target* targets[] = {&scene,
                         &emission,
                         &bloom[0],
                         &bloom[1],
                         &wideBloom[0],
                         &wideBloom[1],
                         &softScene[0],
                         &softScene[1]};
    for (Target* target : targets)
    {
        if (target->fbo)
        {
            glDeleteFramebuffers(1, &target->fbo);
        }
        if (target->texture)
        {
            glDeleteTextures(1, &target->texture);
        }
        *target = Target{};
    }
    targetsReady = false;
}

bool PostProcess::Allocate(Target& target, int width, int height)
{
    glGenTextures(1, &target.texture);
    Bind(target.texture, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &target.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.texture, 0);
    GLenum attachment = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &attachment);
    return target.texture && target.fbo &&
           glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

void PostProcess::Resize(int width, int height)
{
    if (!initialized)
    {
        return;
    }
    width = (std::max)(1, width);
    height = (std::max)(1, height);
    if (targetWidth == width && targetHeight == height && targetsReady)
    {
        return;
    }
    ReleaseTargets();
    targetWidth = width;
    targetHeight = height;
    halfWidth = (std::max)(1, width / 2);
    halfHeight = (std::max)(1, height / 2);
    quarterWidth = (std::max)(1, width / 4);
    quarterHeight = (std::max)(1, height / 4);
    bool ok = Allocate(scene, width, height) && Allocate(emission, width, height);
    for (int i = 0; i < 2 && ok; ++i)
    {
        ok = Allocate(bloom[i], halfWidth, halfHeight) &&
             Allocate(softScene[i], halfWidth, halfHeight);
    }
    for (int i = 0; i < 2 && ok; ++i)
    {
        ok = Allocate(wideBloom[i], quarterWidth, quarterHeight);
    }
    if (ok)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, scene.fbo);
        glFramebufferTexture2D(
            GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, emission.texture, 0);
        const GLenum attachments[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, attachments);
        ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    if (!ok)
    {
        std::cerr << "HDR framebuffer allocation failed; using direct rendering.\n";
        ReleaseTargets();
    }
    else
    {
        targetsReady = true;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
}

void PostProcess::BeginScene()
{
    glBindFramebuffer(GL_FRAMEBUFFER, scene.fbo);
    glViewport(0, 0, targetWidth, targetHeight);
    const GLfloat black[] = {0, 0, 0, 0};
    glClearBufferfv(GL_COLOR, 0, black);
    glClearBufferfv(GL_COLOR, 1, black);
}

void PostProcess::Pass(const Target& destination, GLuint shader, int width, int height)
{
    glBindFramebuffer(GL_FRAMEBUFFER, destination.fbo);
    glViewport(0, 0, width > 0 ? width : halfWidth, height > 0 ? height : halfHeight);
    glUseProgram(shader);
    glBindVertexArray(fullscreenVAO);
}

void PostProcess::Blur(GLuint source, Target& destination, float x, float y, int width, int height)
{
    Pass(destination, blurProgram, width, height);
    Bind(source, 0);
    glUniform2f(directionLocation, x, y);
    RenderProfiler::DrawArrays(GL_TRIANGLES, 0, 3);
}

void PostProcess::Composite(int x, int y, int width, int height)
{
    RenderProfiler::Scope cpu(RenderProfiler::Cpu::PostProcess);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    if (settings.enabled && settings.bloomStrength > 0)
    {
        RenderProfiler::SetPass(RenderProfiler::Pass::BloomExtract);
        Pass(bloom[0], extractProgram);
        Bind(emission.texture, 0);
        glUniform1f(thresholdLocation, settings.bloomThreshold);
        RenderProfiler::DrawArrays(GL_TRIANGLES, 0, 3);
        RenderProfiler::SetPass(RenderProfiler::Pass::BloomBlur);
        const int iterations = settings.compact ? 1 : 2;
        for (int i = 0; i < iterations; ++i)
        {
            Blur(bloom[0].texture, bloom[1], 2.f / 1280.f, 0);
            Blur(bloom[1].texture, bloom[0], 0, 2.f / 800.f);
        }
    }
    if (settings.enabled && settings.bloomStrength > 0)
    {
        RenderProfiler::SetPass(RenderProfiler::Pass::BloomWide);
        // A second, wider lobe comes from the same visible emission, never a scene-space halo.
        Blur(bloom[0].texture, wideBloom[0], 9.f / 1280.f, 0, quarterWidth, quarterHeight);
        Blur(wideBloom[0].texture, wideBloom[1], 0, 9.f / 800.f, quarterWidth, quarterHeight);
    }
    if (settings.enabled && settings.edgeBlurStrength > 0 && !settings.compact)
    {
        RenderProfiler::SetPass(RenderProfiler::Pass::EdgeBlur);
        // Radius is in logical canvas pixels, independent of the physical window size.
        Blur(scene.texture, softScene[0], 2.5f / 1280.f, 0);
        Blur(softScene[0].texture, softScene[1], 0, 2.5f / 800.f);
    }
    RenderProfiler::SetPass(RenderProfiler::Pass::Composite);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(x, y, width, height);
    glUseProgram(compositeProgram);
    glBindVertexArray(fullscreenVAO);
    Bind(scene.texture, 0);
    Bind(settings.enabled && settings.bloomStrength > 0 ? bloom[0].texture : scene.texture, 1);
    Bind(settings.enabled && settings.edgeBlurStrength > 0 ? softScene[1].texture : scene.texture,
         2);
    Bind(settings.enabled && settings.bloomStrength > 0 ? wideBloom[1].texture : scene.texture, 3);
    glUniform1i(enabledLocation, settings.enabled ? 1 : 0);
    glUniform1i(compactLocation, settings.compact ? 1 : 0);
    glUniform1f(exposureLocation, settings.exposure);
    glUniform1f(bloomLocation, settings.bloomStrength);
    glUniform1f(vignetteLocation, settings.vignetteStrength);
    glUniform1f(edgeLocation, settings.edgeBlurStrength);
    RenderProfiler::DrawArrays(GL_TRIANGLES, 0, 3);
    glActiveTexture(GL_TEXTURE0);
}
