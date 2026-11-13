#pragma once
#include "Scene.h"
#include "ChunkWorld.h"
#include "BlenderModels.h"
#include <array>

// 기본 탐색 씬: 이동·월드·모델 표시를 조합한다. 새 세계관은 생성기와 모델 매핑으로 확장한다.
class ExplorationScene final : public Scene
{
public:
    ExplorationScene();
    void Update(double dt) override;
    void Render(Renderer& renderer) override;
    void Key(unsigned char key, bool down) override;
    void Arrow(int key, bool down) override;
    void ResetInput() override;
    void ReleaseGraphics() override;

private:
    void UpdatePlayer(double dt);
    void RenderWorld(Renderer& renderer);
    void RenderChunk(const WorldChunk& chunk);
    void RenderHud(Renderer& renderer);

    // 씬이 아래 객체를 소유하므로 다른 씬으로 교체해도 상태가 섞이지 않는다.
    ChunkWorld world;
    BlenderModels models;
    WorldPosition player, camera;
    std::array<bool, 256> keys = {};
    std::array<bool, 4> arrows = {};
    float heading = 0; // 캐릭터가 바라보는 월드 방향, 라디안 단위
};
