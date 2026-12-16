#pragma once
#include "WorldCollision.h"
#include "Inventory.h"
#include "ExpeditionProfile.h"
#include "CharacterAnimation.h"
#include "Faction.h"
#include <optional>
#include <string>

enum class LifeState
{
    Conscious,
    Downed,
    Dead
};
// 몬스터는 HP 0에서 사망하고, 인간형은 기절 후 구조/처형을 선택할 수 있다.
enum class CreatureKind
{
    Humanoid,
    Monster
};

enum class Allegiance
{
    Party,
    Neutral,
    Enemy
};
enum class CompanionOrder
{
    Follow,
    Hold,
    Gather,
    AtBase
};

enum class BodyPart
{
    Torso,
    Head,
    Arm,
    Leg,
    Count
};
inline constexpr const wchar_t* BodyPartLabels[] = {L"몸통", L"머리", L"팔", L"다리"};

struct Wound
{
    double damage = 0;
    bool bandaged = false;
};

// 인물의 상태만 소유한다. 키 입력·AI 판단·Blender 표시는 다른 객체가 담당한다.
class Character
{
public:
    int id = 0, appearance = 0, slot = -1;
    int visualPrefab = -1; // 외형 참조일 뿐 전투/종족 규칙과는 분리한다.
    std::wstring name;
    std::optional<ExpeditionProfile::Record> profile;
    WorldPosition position, holdPosition;
    WorldPosition actionDirection, traversalOrigin;
    std::optional<WorldCollision::Shape> vaultedObstacle;
    CharacterAction animation = CharacterAction::None;
    double animationTime = 0, traversalProgress = 0, actionCooldown = 0;
    double vaultContactDistance = 0;
    bool harvestImpact = false;
    bool walking = false;
    double walkTime = 0;
    CreatureKind kind = CreatureKind::Humanoid;
    Faction faction = Faction::None;
    bool rangedWeapon = true;
    bool healingReputationGranted = false, rescueReputationGranted = false;
    bool downedByParty = false;
    Inventory belongings; // 사망하면 시체로 옮길 개인 소지품
    bool corpseCreated = false;
    Allegiance allegiance = Allegiance::Party;
    LifeState life = LifeState::Conscious;
    CompanionOrder order = CompanionOrder::Follow;
    double hp = 100, maximumHp = 100, bleedRemaining = 30;
    double affinity = 0, attackCooldown = 0, hurtFlash = 0, attackFlash = 0;
    double combatRemaining =
        0; // 사격·피격 이후 3초 동안 유지해 공격 사이에 표시가 깜빡이지 않는다.
    double treatment = 0, treatmentCooldown = 0;
    double nextConversation = 0, nextFoodGift = 0; // 세션 시간 기준 상호작용 재사용 시각
    double attackRange = 5.5; // 전투 판정과 타원 표시가 함께 참조하는 월드 거리
    int patient = -1;
    int focusTarget = -1;
    bool drafted = false, fireAtWill = true;
    std::optional<WorldPosition> moveOrder;
    std::array<Wound, static_cast<int>(BodyPart::Count)> wounds{};
    float heading = 0;
    bool controlUnlocked = false, discovered = true, emergencyAidUsed = false;
    std::wstring activity = L"대기";

    bool Conscious() const;
    bool InCombat() const;
    bool Alive() const;
    void Damage(double amount, BodyPart part = BodyPart::Torso);
    void HealWounds(double amount);
    bool Recover(double amount);
    void Tick(double dt);
    void Bond(double amount);
    void Play(CharacterAction action, double start = 0);
    bool Traversing() const;
    bool Dodging() const;
    int SkillLevels(ExpeditionProfile::Skill skill) const;
    double AttackDamage() const;
    double AttackReach() const;
};
