#pragma once
#include "Dependencies/glew.h"

struct PostProcessSettings
{
    bool enabled = true;
    bool compact = true; // F7로 간소화 경로와 비교용 경로를 전환한다.
    float exposure = 1.15f;
    float bloomStrength = .45f;
    float bloomThreshold = .15f;
    float vignetteStrength = .26f;
    float edgeBlurStrength = .65f;
};

// HDR 월드에 블룸·주변부 블러를 적용하고 SDR 화면으로 톤 매핑한다. HUD는 이후에 그린다.
class PostProcess
{
public:
    PostProcess();
    ~PostProcess();
    PostProcess(const PostProcess&) = delete;
    PostProcess& operator=(const PostProcess&) = delete;

    bool IsInitialized() const
    {
        return initialized;
    }

    bool IsReady() const
    {
        return targetsReady;
    }

    void Resize(int width, int height);
    void BeginScene();
    void Composite(int x, int y, int width, int height);
    PostProcessSettings settings;

private:
    // 화면 대신 그릴 텍스처와 프레임 버퍼를 한 쌍으로 관리한다.
    struct Target
    {
        GLuint fbo = 0, texture = 0;
    };

    Target scene, emission, bloom[2], wideBloom[2], softScene[2];
    GLuint fullscreenVAO = 0, extractProgram = 0, blurProgram = 0, compositeProgram = 0;
    GLint thresholdLocation = -1, directionLocation = -1;
    GLint enabledLocation = -1, exposureLocation = -1, bloomLocation = -1;
    GLint vignetteLocation = -1, edgeLocation = -1, compactLocation = -1;
    int targetWidth = 0, targetHeight = 0, halfWidth = 0, halfHeight = 0, quarterWidth = 0,
        quarterHeight = 0;
    bool initialized = false, targetsReady = false;
    bool Allocate(Target& target, int width, int height);
    void ReleaseTargets();
    void Pass(const Target& destination, GLuint shader, int width = 0, int height = 0);
    void Blur(GLuint source, Target& destination, float x, float y, int width = 0, int height = 0);
};
