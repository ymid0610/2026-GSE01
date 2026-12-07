#pragma once

class Renderer;

// 모든 씬의 공통 계약이다. 앱은 창과 OpenGL 컨텍스트, 씬은 콘텐츠와 입력 상태를 소유한다.
class Scene
{
public:
    virtual ~Scene() = default;
    // dt는 초 단위다. 앱의 고정 시간 간격으로 게임 상태를 갱신한다.
    virtual void Update(double dt) = 0;
    virtual void Render(Renderer& renderer) = 0;
    virtual void Key(unsigned char key, bool down) = 0;
    virtual void Arrow(int key, bool down) = 0;
    virtual void Click(double x, double y) = 0; // 1280×800 논리 화면 좌표

    virtual void ContextClick(double, double)
    {
    }

    virtual void MouseMove(double, double)
    {
    }

    virtual bool WantsExit() const
    {
        return false;
    }

    // 포커스를 잃었을 때 눌린 키 상태를 비워 이동이 계속되는 현상을 막는다.
    virtual void ResetInput() = 0;
    // GPU 자원은 창을 닫기 전, OpenGL 컨텍스트가 유효할 때 해제한다.
    virtual void ReleaseGraphics() = 0;
};
