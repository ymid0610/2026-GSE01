#pragma once
#include "Scene.h"
#include "GameSession.h"
#include "ObjectInspector.h"
#include "BlenderModels.h"
#include <array>

// 씬은 입력을 게임 세션에 전달하고 결과를 그린다. 게임 규칙은 GameSession에 모아 둔다.
class ExplorationScene final : public Scene
{
public:
    ExplorationScene();
    void Update(double dt) override;
    void Render(Renderer& renderer) override;
    void Key(unsigned char key, bool down) override;
    void Arrow(int key, bool down) override;
    void Click(double x, double y) override;
    void ResetInput() override;
    void ReleaseGraphics() override;

private:
    void RenderWorld(Renderer& renderer);
    void RenderChunk(const WorldChunk& chunk);
    void RenderHud(Renderer& renderer);
    void RenderPortraits(Renderer& renderer);
    void RenderCharacterHud(Renderer& renderer);
    void RenderInspector(Renderer& renderer);
    void RenderGallery(Renderer& renderer);
    std::vector<std::pair<BlenderModels::CatalogKind, int>> GalleryEntries() const;
    void InspectAction(char action);
    InspectedObject inspected;
    GameSession game;
    BlenderModels models;
    IsometricCamera camera;
    std::array<bool, 256> keys = {};
    std::array<bool, 4> arrows = {};
    bool inventoryOpen = false, galleryOpen = false, galleryCutaway = true;
    bool nightView = true;
    int galleryTab = 0, galleryPage = 0;
    float galleryAngle = -.4f;
};
