#pragma once
#include <array>

namespace ProgressionTuning
{
    // XP 단위, 레벨 요구량 및 레벨당 효과를 여기서 조정한다.
    inline constexpr std::array<double, 3> PassionMultiplier{1.0, 1.25, 1.5};
    inline constexpr int MaximumGrowthLevel = 10;
    inline constexpr double BaseRangedDamage = 19, BaseMeleeDamage = 12, MeleeReach = 1.5;
    inline constexpr double FirstLevelXp = 40, XpPerLevel = 12, AptitudeDiscount = 1;

    inline constexpr double ShotXp = 8, MeleeXp = 10, HarvestXp = 10, BuildXp = 15;
    inline constexpr double RepairXp = 20, CookXp = 12, FeedAnimalXp = 15;
    inline constexpr double TreatXp = 20, BandageXp = 10, StabilizeXp = 8;
    inline constexpr double TalkXp = 10, GiftXp = 14, SurveyXp = 25;

    inline constexpr double RangedDamagePerLevel = 1.5, MeleeDamagePerLevel = 2;
    inline constexpr double MeleeHpPerLevel = 3, LaborHpPerLevel = 2;
    inline constexpr double HarvestPowerPerLevel = .20, RepairPerLevel = 4,
                            CraftingSpeedPerLevel = .08;
    inline constexpr double TreatmentPerLevel = 3, MedicalSpeedPerLevel = .08;
    inline constexpr double AffinityPerLevel = 1, SurveySpeedPerLevel = .10;
    inline constexpr int AnimalTrustRequired = 100, AnimalTrustPerFood = 30,
                         AnimalTrustPerLevel = 5;
    inline constexpr double RollCooldown = 1.2, RollDodgeStart = .10, RollDodgeEnd = .38;
    inline constexpr double VaultCooldown = 1.6, MaximumVaultRockScale = 1.5;

    inline constexpr double AnimalFeedDuration = 1.2, AnimalFeedReach = 1.7;
}
