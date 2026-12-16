#pragma once
#include "BlenderModels.h"
#include "ObjectInspector.h"

enum class ExpeditionView
{
    Title,
    Setup,
    Field,
    Crew,
    Cargo,
    Health,
    Map,
    Relations,
    Base,
    Log,
    Help,
    Pause,
    Gallery,
    Lost
};

enum class ExpeditionAction
{
    None,
    Prepare,
    Deploy,
    Back,
    Exit,
    Name,
    Appearance,
    Lineage,
    Roll,
    Crew,
    Cargo,
    Map,
    Relations,
    Base,
    Log,
    Help,
    Pause,
    Settings,
    Gallery,
    InspectSlot,
    DossierSlot,
    ControlSlot,
    CloseInspector,
    Interact,
    Follow,
    Hold,
    Gather,
    Eat,
    Rescue,
    Execute,
    Loot,
    Talk,
    Gift,
    Harvest,
    Light,
    PostProcess,
    Bloom,
    Vignette,
    Blur,
    Exposure,
    ResetEffects,
    LogPage,
    GalleryTab,
    GalleryPage,
    Rotate,
    Cutaway,
    ClaimBase,
    UseStation,
    FeedAnimal,
    ToggleCombatWeapon,
    DepositFood,
    WithdrawFood,
    DepositSupplies,
    WithdrawSupplies,
    StationCompanion,
    RecallCompanion,
    Health,
    Bandage,
    Search,
    TakeFood,
    TakeSupplies,
    BuildingMode,
    BuildPiece,
    BuildRotate,
    ToggleBuiltDoor,
    Draft,
    FocusFire,
    FireAtWill,
    StopOrder
};

struct ExpeditionCommand
{
    ExpeditionAction action = ExpeditionAction::None;
    int argument = 0;
};

class ExpeditionUi
{
public:
    static constexpr int LogPageSize = 11;
    void BeginFrame();
    void PointAt(Point position);
    ExpeditionCommand Hit(double x, double y) const;
    bool Blocks(double x, double y) const;

    void Title(Renderer& renderer);
    void Setup(Renderer& renderer,
               BlenderModels& models,
               const ExpeditionProfile::Record& profile,
               int callsign,
               int appearance);
    void InteractionPrompt(Renderer& renderer,
                           float x,
                           float y,
                           float width,
                           const std::wstring& title,
                           const std::wstring& hint,
                           bool available);
    void Field(Renderer& renderer,
               BlenderModels& models,
               const GameSession& game,
               const InspectedObject& selected,
               bool paused);
    void Panel(Renderer& renderer,
               const GameSession& game,
               ExpeditionView view,
               int crewSlot,
               int logPage,
               const PostProcessSettings& effects,
               bool night);
    void Lost(Renderer& renderer);
    void Medical(Renderer& renderer, const GameSession& game, int patient);
    void BuildMenu(Renderer& renderer, const GameSession& game, BuildKind kind, bool rotated);
    void Gallery(Renderer& renderer,
                 BlenderModels& models,
                 const std::vector<std::pair<BlenderModels::CatalogKind, int>>& entries,
                 int tab,
                 int page,
                 float angle,
                 bool cutaway,
                 double animationTime);

private:
    struct Bounds
    {
        float x, y, width, height;

        bool Contains(double px, double py) const;
    };

    struct ButtonHit
    {
        Bounds rectangle;
        ExpeditionCommand command;
    };

    std::vector<ButtonHit> buttons;
    std::vector<Bounds> panels;
    Point pointer{-1, -1};

    void Surface(Renderer& r, Bounds area, Color accent);
    void Button(Renderer& r,
                Bounds area,
                const std::wstring& text,
                const wchar_t* key,
                ExpeditionAction action,
                int argument = 0,
                bool enabled = true,
                bool active = false);
    void Dialog(Renderer& r, Bounds area, const std::wstring& title);
    void PortraitStrip(Renderer& r,
                       BlenderModels& models,
                       const GameSession& game,
                       const InspectedObject& selected);
    void Inspect(Renderer& r,
                 BlenderModels& models,
                 const GameSession& game,
                 const InspectedObject& selected);
    void CharacterInfo(Renderer& r, const GameSession& game, const Character& character);
    void Radar(Renderer& r, Bounds area, const GameSession& game);
    void Crew(Renderer& r, const GameSession& game, int selectedSlot);
    void Cargo(Renderer& r, const GameSession& game);
    void Relations(Renderer& r, const GameSession& game);
    void Base(Renderer& r, const GameSession& game);
    void Log(Renderer& r, const GameSession& game, int page);
    void Help(Renderer& r);
    void Pause(Renderer& r,
               const GameSession& game,
               const PostProcessSettings& effects,
               bool night);
};
