#pragma once
#include "Renderer.h"
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

struct WorldPoint
{
    double x = 0, y = 0;
};

class Prototype
{
public:
    void Update(double dt);
    void Render(Renderer& renderer);
    void Key(unsigned char key, bool down);
    void Arrow(int key, bool down);
    void ResetInput();

private:
    using ChunkKey = std::pair<long long, long long>;

    enum Kind
    {
        BackupPod,
        Relay,
        Shelter,
        Gate,
        Crate,
        Rock,
        Beacon,
        SolarArray,
        Dish,
        Lander,
        Echo,
        Player,
        Companion
    };

    struct Object
    {
        WorldPoint position;
        Kind kind;
        float size;
    };

    struct Crater
    {
        WorldPoint position;
        float radius;
        unsigned seed;
    };

    struct Chunk
    {
        std::array<unsigned, 64> terrain;
        std::vector<Object> objects;
        std::vector<Crater> craters;
    };

    struct Chip
    {
        WorldPoint position;
        unsigned memory;
    };

    WorldPoint player = {0, 1}, companion = {1.3, 2.3}, camera = {0, 0};
    WorldPoint heading = {0, -1}; // North is -Y, east is +X.
    std::vector<Crater> landmarkCraters = {
        {{8, -1}, 1.8f, 37}, {{0, 7}, 2.f, 83}, {{-7, 3}, 1.5f, 129}};
    std::array<bool, 256> keys = {};
    std::array<bool, 4> arrows = {};
    std::map<ChunkKey, Chunk> chunks;
    std::vector<Chip> chips;
    std::vector<Object> authored = {{{-2, -1}, BackupPod, 1},
                                    {{2, -1}, Relay, 1},
                                    {{-3, 2}, Shelter, 1},
                                    {{5, 0}, Gate, 1},
                                    {{-4, -2}, Crate, 1},
                                    {{3, 3}, Crate, .8f},
                                    {{-5, 1}, SolarArray, 1},
                                    {{3, -3}, Dish, 1},
                                    {{4, 4}, Lander, 1},
                                    {{-6, 5}, Rock, 1.4f},
                                    {{6, 3}, Rock, .8f}};
    double elapsed = 0;
    float scan = -1, messageTime = 12, step = 0;
    unsigned memory = 0, backupMemory = 0;
    int deaths = 0;
    bool showHud = true, showHelp = false;
    bool companionSawRepair = false;
    bool relayOnline = false, echoFound = false, following = true, moving = false;
    std::wstring speaker = L"항로 복구사 / 도착 기록";
    std::wstring message = L"달 뒷면, 제07 거주구. 아직 누군가 난방을 켜두고 있다.\n복원실에 "
                           L"기억을 남기고, 끊어진 중계기를 조사하자.";
    Point Project(WorldPoint p, float height = 0) const;
    void Stream();
    bool Blocked(WorldPoint p) const;
    void Interact();
    void Talk();
    void Restore();
    void Notify(const std::wstring& who, const std::wstring& text);
    void Sky(Renderer& r);
    void Ground(Renderer& r);
    void DrawCrater(Renderer& r, const Crater& crater);
    void Minimap(Renderer& r);
    void DrawObject(Renderer& r, const Object& object);
    void Hud(Renderer& r);
    void Box(Renderer& r, WorldPoint p, float sx, float sy, float height, Color top);
    void Suit(Renderer& r, WorldPoint p, bool isPlayer);
};
