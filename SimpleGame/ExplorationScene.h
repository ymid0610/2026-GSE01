#pragma once
#include "Scene.h"
#include "ExpeditionUi.h"

// 씬은 원정 단말기의 조작을 게임 세션에 전달하고 화면을 그린다.
class ExplorationScene final : public Scene
{
public:
    explicit ExplorationScene(PostProcessSettings& effects, bool startInField);
    void Update(double dt) override;
    void Render(Renderer& renderer) override;
    void Key(unsigned char key, bool down) override;
    void Arrow(int key, bool down) override;
    void Click(double x, double y) override;
    void RightClick(double x, double y) override;
    void MouseMove(double x, double y) override;
    bool WantsExit() const override;
    void ResetInput() override;
    void ReleaseGraphics() override;

private:
    void RenderWorld(Renderer& renderer);
    void RenderChunk(const WorldChunk& chunk);
    void RenderCharacterHud(Renderer& renderer);
    void RenderInteractionPrompt(Renderer& renderer);
    void RenderFieldOrders(Renderer& renderer);
    void RenderStructures();
    std::vector<std::pair<BlenderModels::CatalogKind, int>> GalleryEntries() const;
    void SetView(ExpeditionView next);
    void Dispatch(ExpeditionCommand command);
    void TogglePanel(ExpeditionView panel);
    void InspectAction(ExpeditionAction action);
    void NearbyAction(ExpeditionAction action);
    void InspectSlot(int slot, bool control = true);
    void Interact();

    ExpeditionUi ui;
    InspectedObject inspected;
    GameSession game;
    BlenderModels models;
    IsometricCamera camera;
    PostProcessSettings& effects;
    ExpeditionView view, galleryOrigin = ExpeditionView::Field, setupOrigin = ExpeditionView::Title;
    ExpeditionProfile::Record draft;
    std::mt19937 random{std::random_device{}()};
    std::array<bool, 256> keys = {};
    std::array<bool, 4> arrows = {};
    bool paused = false, nightView = true, exitRequested = false, galleryCutaway = true;
    int callsign = 0, appearance = 0, crewSlot = 0, logPage = 0, galleryTab = 0, galleryPage = 0;
    float galleryAngle = -.4f;
    double animationPreviewTime = 0;
    int medicalPatient = -1;
    bool buildingMode = false, buildRotated = false;
    BuildKind buildKind = BuildKind::Floor;
    Point pointer{-1, -1};
};
