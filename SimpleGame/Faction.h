#pragma once
#include "ExpeditionProfile.h"
#include <array>

// 진영은 소속, 종족은 출신이다. 같은 진영에도 여러 종족이 함께 등장한다.
enum class Faction
{
    None = -1,
    Frontier,
    Salvagers,
    DeepClan,
    FrostNomads,
    Count
};

namespace Factions
{
    struct Definition
    {
        const wchar_t* name;
        std::array<int, 2> lineages;
    };

    inline constexpr Definition All[] = {{L"변방 약탈단", {0, 2}},
                                         {L"고철 연합", {1, 7}},
                                         {L"심층 부족", {3, 4}},
                                         {L"설원 유랑단", {5, 6}}};
    inline constexpr int LineageCount = int(std::size(ExpeditionProfile::Lineages));
    inline constexpr int HealReward = 3, RescueReward = 10, KillPenalty = -20;

    inline bool Valid(Faction faction)
    {
        return int(faction) >= 0 && int(faction) < int(Faction::Count);
    }

    inline const wchar_t* Name(Faction faction)
    {
        return Valid(faction) ? All[int(faction)].name : L"무소속";
    }
}
