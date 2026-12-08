#pragma once
#include "GameSession.h"
#include "IsometricCamera.h"

enum class InspectedKind
{
    None,
    Character,
    Resource,
    Drop,
    Corpse,
    Prefab,
    Station,
    Construction
};

struct InspectedObject
{
    InspectedKind kind = InspectedKind::None;
    int id = 0;
    ResourceKey resource;
};

// 선택은 포인터나 배열 인덱스 대신 안정적인 ID를 저장한다. 수집/사망으로 배열이 바뀌어도 안전하다.
class ObjectInspector
{
public:
    static bool IsVisible(const GameSession& game, const InspectedObject& object);
    static InspectedObject Pick(const GameSession& game,
                                const IsometricCamera& camera,
                                double x,
                                double y);
    static const WorldPrefab* FindPrefab(const GameSession& game, ResourceKey key);
    static const WorldProp* FindProp(const GameSession& game, ResourceKey key);
};
