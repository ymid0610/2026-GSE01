#include "stdafx.h"
#include "Character.h"
#include <algorithm>

void Character::Play(CharacterAction action, double start)
{
    animation = action;
    animationTime = start;
    traversalProgress = 0;
    vaultContactDistance = 0;
    vaultedObstacle.reset();
    harvestImpact = false;
}

bool Character::Traversing() const
{
    return animation == CharacterAction::Roll || animation == CharacterAction::Vault;
}

bool Character::Dodging() const
{
    // 회피 판정은 구르는 중간에만 적용한다.
    return animation == CharacterAction::Roll &&
           animationTime >= ProgressionTuning::RollDodgeStart &&
           animationTime <= ProgressionTuning::RollDodgeEnd;
}

int Character::SkillLevels(ExpeditionProfile::Skill skill) const
{
    return profile ? profile->levels[skill] : 0;
}

double Character::AttackDamage() const
{
    using namespace ExpeditionProfile;
    using namespace ProgressionTuning;
    return rangedWeapon ? BaseRangedDamage + SkillLevels(Shooting) * RangedDamagePerLevel
                        : BaseMeleeDamage + SkillLevels(Melee) * MeleeDamagePerLevel;
}

double Character::AttackReach() const
{
    return rangedWeapon ? attackRange : ProgressionTuning::MeleeReach;
}

bool Character::Conscious() const
{
    return life == LifeState::Conscious;
}

bool Character::Alive() const
{
    return life != LifeState::Dead;
}

bool Character::InCombat() const
{
    return Conscious() && combatRemaining > 0;
}

void Character::Damage(double amount, BodyPart part)
{
    if (!Alive() || amount <= 0)
    {
        return;
    }
    if (kind == CreatureKind::Humanoid)
    {
        auto& wound = wounds[static_cast<int>(part)];
        wound.damage = std::min(100.0, wound.damage + amount);
        wound.bandaged = false;
    }
    hurtFlash = .2;
    combatRemaining = 3;
    treatment = 0; // 피격 중에는 자신이 진행하던 치료가 중단된다.
    if (life == LifeState::Downed)
    {
        bleedRemaining = std::max(0.0, bleedRemaining - amount * .3);
        if (bleedRemaining <= 0)
        {
            life = LifeState::Dead;
        }
        return;
    }
    hp = std::max(0.0, hp - amount);
    if (hp <= 0)
    {
        Play(CharacterAction::Fall);
        life = kind == CreatureKind::Monster ? LifeState::Dead : LifeState::Downed;
        bleedRemaining = 30;
        emergencyAidUsed = false;
        patient = -1;
        activity = life == LifeState::Dead ? L"사망" : L"기절";
    }
}

bool Character::Recover(double amount)
{
    if (!Alive() || amount <= 0)
    {
        return false;
    } // 사망자를 치료로 되살리지 않는다.
    hp = std::min(maximumHp, hp + amount);
    life = LifeState::Conscious;
    downedByParty = false;
    if (!Traversing())
    {
        Play(CharacterAction::None);
    }
    bleedRemaining = 30;
    return true;
}

void Character::HealWounds(double amount)
{
    for (auto& wound : wounds)
    {
        wound.damage = std::max(0.0, wound.damage - amount);
        if (wound.damage == 0)
        {
            wound.bandaged = false;
        }
    }
}

void Character::Tick(double dt)
{
    actionCooldown = std::max(0.0, actionCooldown - dt);
    if (animation != CharacterAction::None)
    {
        animationTime = std::min(animationTime + dt, CharacterAnimation::Duration(animation));
        if ((animation == CharacterAction::Fire || animation == CharacterAction::Mine) &&
            animationTime >= CharacterAnimation::Duration(animation))
        {
            animation = CharacterAction::None;
        }
    }
    combatRemaining = std::max(0.0, combatRemaining - dt);
    attackCooldown = std::max(0.0, attackCooldown - dt);
    treatmentCooldown = std::max(0.0, treatmentCooldown - dt);
    hurtFlash = std::max(0.0, hurtFlash - dt);
    attackFlash = std::max(0.0, attackFlash - dt);
    if (life == LifeState::Downed && discovered)
    {
        bleedRemaining = std::max(0.0, bleedRemaining - dt);
        if (bleedRemaining <= 0)
        {
            life = LifeState::Dead;
            activity = L"사망";
        }
    }
}

void Character::Bond(double amount)
{
    affinity = std::min(100.0, affinity + std::max(0.0, amount));
    if (allegiance == Allegiance::Party && affinity >= 100)
    {
        controlUnlocked = true;
    }
}
