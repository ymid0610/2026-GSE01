#pragma once

namespace LevelBalance
{
    constexpr int MapSize = 44;
    constexpr float PlayerRadius = 0.23f;
    constexpr float MoveSpeed = 3.2f;
    constexpr float SprintSpeed = 4.8f;
    constexpr float PickupRange = 1.5f;
    constexpr float HarvestRange = 1.65f;
    constexpr float HarvestCooldown = 0.42f;
    constexpr float ProjectileSpeed = 13.f;
    constexpr float BossHealth = 700.f;

    // Future skill-tree nodes change these inputs, not combat or UI implementations.
    struct StatModifiers
    {
        float damageBonus = 0;
        float healthBonus = 0;
        float cooldownMultiplier = 1;
        float rangeBonus = 0;
    };

    struct Stats
    {
        float damage = 14;
        float maxHealth = 100;
        float shotInterval = 0.7f;
        float range = 6;
    };

    inline Stats Calculate(int level, const StatModifiers& modifiers)
    {
        const int growth = level > 1 ? level - 1 : 0;
        Stats result;
        result.damage = 14.f + growth * 3.f + modifiers.damageBonus;
        result.maxHealth = 100.f + growth * 12.f + modifiers.healthBonus;
        result.shotInterval = 0.7f / (1.f + growth * 0.09f) * modifiers.cooldownMultiplier;
        if (result.shotInterval < 0.18f)
        {
            result.shotInterval = 0.18f;
        }
        result.range = 6.f + growth * 0.12f + modifiers.rangeBonus;
        if (result.range > 8.f)
        {
            result.range = 8.f;
        }
        return result;
    }

    inline int RequiredExperience(int level)
    {
        return 40 + (level - 1) * 25;
    }
}
