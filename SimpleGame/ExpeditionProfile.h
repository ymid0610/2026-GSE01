#pragma once
#include <algorithm>
#include <array>
#include <iterator>
#include <random>
#include "ProgressionTuning.h"

namespace ExpeditionProfile
{
    inline constexpr const wchar_t* Skills[] = {
        L"사격", L"격투", L"노동", L"제작", L"조련", L"의학", L"사교", L"연구"};
    inline constexpr const wchar_t* Callsigns[] = {
        L"개척자", L"새벽", L"잔광", L"벽력", L"모래별", L"등대"};

    struct Lineage
    {
        const wchar_t* name;
        const wchar_t* history;
        std::array<int, 8> modifiers;
        int maximumHp;
        bool breathes = true;
    };

    inline constexpr Lineage Lineages[] = {
        {L"일반 인류", L"외곽 개척선과 지상 거주구 출신.", {}, 100},
        {L"공학 개조인", L"궤도 시설의 정밀 작업을 위해 개조됨.", {0, -1, 0, 2, 0, 0, 0, 1}, 90},
        {L"전투 개조인", L"변방 방위대의 강화 인력.", {2, 2, 0, -2, 0, 0, 0, 0}, 115},
        {L"지하 적응인", L"빛이 닿지 않는 심층 채굴구 출신.", {-2, 1, 2, 0, 0, 0, 0, 0}, 100},
        {L"오염 적응인", L"봉쇄 산업 지대의 생존자 계통.", {0, 0, 1, -1, 0, 0, 0, 0}, 100},
        {L"한랭 적응인", L"빙결 거주구를 유지해 온 개척 계통.", {0, 1, 1, 0, 1, 0, 0, 0}, 110},
        {L"재생 개조인", L"생체 재생 연구 시설에서 태어난 계통.", {0, 0, 0, 0, 0, 2, 0, 0}, 105},
        {L"합성인", L"개척 설비에서 독립한 비호흡 인격체.", {0, 0, 1, 1, 0, -1, 0, 1}, 110, false}};

    struct Trait
    {
        const wchar_t* name;
        int skill;
    };

    inline constexpr Trait FieldTraits[] = {
        {L"침착한 조준", 0}, {L"근접 훈련", 1}, {L"근면함", 2}, {L"동물 친화", 4}};
    inline constexpr Trait SupportTraits[] = {
        {L"정밀 작업", 3}, {L"응급 훈련", 5}, {L"사교적", 6}, {L"탐구심", 7}};

    struct Record
    {
        int lineage = 0;
        std::array<std::array<int, 2>, 8> dice = {};
        int fieldTrait = 0, supportTrait = 0;
        std::array<int, 8> passions{};

        const Lineage& Origin() const
        {
            return Lineages[lineage];
        }

        int TraitBonus(int skill) const
        {
            return (FieldTraits[fieldTrait].skill == skill ||
                    SupportTraits[supportTrait].skill == skill)
                       ? 1
                       : 0;
        }

        int Score(int skill) const
        {
            return std::clamp(dice[skill][0] + dice[skill][1] + Origin().modifiers[skill] +
                                  TraitBonus(skill),
                              1,
                              15);
        }

        void Roll(std::mt19937& random)
        {
            std::uniform_int_distribution<int> d6(1, 6);
            for (auto& pair : dice)
            {
                pair = {d6(random), d6(random)};
            }
            std::uniform_int_distribution<int> pick(0, 3);
            fieldTrait = pick(random);
            supportTrait = pick(random);
            std::uniform_int_distribution<int> interest(0, 9);
            for (auto& passion : passions)
            {
                const int roll = interest(random);
                passion = roll < 5 ? 0 : roll < 8 ? 1 : 2;
            }
        }
    };
}
