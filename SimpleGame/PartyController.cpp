#include "stdafx.h"
#include "PartyController.h"

bool PartyController::Select(int slot, const std::vector<Character>& characters)
{
    if (gameOver || slot < 0 || slot >= MaximumSlots)
    {
        return false;
    }
    for (const auto& c : characters)
    {
        if (c.slot == slot && c.allegiance == Allegiance::Party && c.controlUnlocked &&
            c.Conscious())
        {
            controlledId = c.id;
            return true;
        }
    }
    return false;
}

void PartyController::Resolve(const std::vector<Character>& characters)
{
    bool unlockedSurvivor = false;
    int candidate = -1;
    for (const auto& c : characters)
    {
        if (c.allegiance != Allegiance::Party || !c.controlUnlocked || !c.Alive())
        {
            continue;
        }
        unlockedSurvivor = true; // 기절 인물도 살아 있으므로 게임오버에서 제외한다.
        if (c.Conscious())
        {
            if (c.id == controlledId)
            {
                candidate = controlledId;
            }
            else if (candidate < 0)
            {
                candidate = c.id;
            }
        }
    }
    gameOver = !unlockedSurvivor;
    if (candidate >= 0)
    {
        controlledId = candidate;
    }
    // 의식 있는 해금자가 없으면 기존 인물의 위치에서 AI 구조 경과를 관찰한다.
}
