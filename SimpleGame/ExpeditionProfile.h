#pragma once
#include <algorithm>
#include <array>
#include <iterator>
#include <random>
#include "ProgressionTuning.h"

namespace ExpeditionProfile
{
    enum Skill
    {
        Shooting,
        Melee,
        Labor,
        Crafting,
        Animals,
        Medicine,
        Social,
        Research,
        SkillCount
    };

    inline constexpr const wchar_t* Skills[] = {
        L"사격", L"격투", L"노동", L"제작", L"조련", L"의학", L"사교", L"연구"};
    inline constexpr const wchar_t* Callsigns[] = {
        L"개척자", L"새벽", L"잔광", L"벽력", L"모래별", L"등대"};

    struct Lineage
    {
        const wchar_t* name;
        const wchar_t* history;
        std::array<int, SkillCount> modifiers;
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
        Skill skill;
    };

    inline constexpr Trait FieldTraits[] = {{L"침착한 조준", Shooting},
                                            {L"근접 훈련", Melee},
                                            {L"근면함", Labor},
                                            {L"동물 친화", Animals}};
    inline constexpr Trait SupportTraits[] = {{L"정밀 작업", Crafting},
                                              {L"응급 훈련", Medicine},
                                              {L"사교적", Social},
                                              {L"탐구심", Research}};

    struct Record
    {
        int lineage = 0;
        std::array<std::array<int, 2>, SkillCount> dice = {};
        int fieldTrait = 0, supportTrait = 0;
        std::array<int, SkillCount> passions{};
        std::array<int, SkillCount> levels{};
        std::array<double, SkillCount> experience{};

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

        int StartingScore(int skill) const
        {
            return std::clamp(dice[skill][0] + dice[skill][1] + Origin().modifiers[skill] +
                                  TraitBonus(skill),
                              1,
                              15);
        }

        int Score(int skill) const
        {
            return StartingScore(skill) + levels[skill];
        }

        double NextLevelXp(int skill) const
        {
            return std::max(1.0,
                            ProgressionTuning::FirstLevelXp +
                                levels[skill] * ProgressionTuning::XpPerLevel -
                                StartingScore(skill) * ProgressionTuning::AptitudeDiscount);
        }

        bool Mastered(int skill) const
        {
            return levels[skill] >= ProgressionTuning::MaximumGrowthLevel;
        }

        double GrowthHpBonus() const
        {
            return levels[Melee] * ProgressionTuning::MeleeHpPerLevel +
                   levels[Labor] * ProgressionTuning::LaborHpPerLevel;
        }

        bool GainExperience(Skill skill, double amount)
        {
            if (amount <= 0 || Mastered(skill))
            {
                return false;
            }
            experience[skill] +=
                amount * ProgressionTuning::PassionMultiplier[std::clamp(passions[skill], 0, 2)];
            const int previous = levels[skill];
            while (!Mastered(skill) && experience[skill] >= NextLevelXp(skill))
            {
                experience[skill] -= NextLevelXp(skill);
                ++levels[skill];
            }
            if (Mastered(skill))
            {
                experience[skill] = 0;
            }
            return levels[skill] != previous;
        }

        void Roll(std::mt19937& random)
        {
            levels.fill(0);
            experience.fill(0);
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
