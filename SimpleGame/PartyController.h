#pragma once
#include "Character.h"
#include <vector>

// 조종권만 관리한다. 전환해도 몸·체력·위치·명령을 새로 생성하지 않는다.
class PartyController
{
public:
    static constexpr int MaximumSlots = 10;

    int ControlledId() const
    {
        return controlledId;
    }

    bool GameOver() const
    {
        return gameOver;
    }

    bool Select(int slot, const std::vector<Character>& characters);
    void Resolve(const std::vector<Character>& characters);

private:
    int controlledId = 1;
    bool gameOver = false;
};
