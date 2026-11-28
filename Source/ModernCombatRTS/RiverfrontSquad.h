#pragma once

#include "CoreMinimal.h"

class USceneComponent;
class UPoseableMeshComponent;

enum class ERiverfrontTeam : uint8 { Alpha, Bravo };
enum class ERiverfrontSquadRole : uint8 { SquadLeader, TeamLeader, Rifleman, AutomaticRifleman, Grenadier, Marksman, Launcher };
enum class ERiverfrontSquadWeapon : uint8 { M4A1, M249SAW, M16A1WithM203, AK47, PKM, SVD, RPG };
enum class ERiverfrontIdlePose : uint8 { Scan, Wander, Pack, Kneel, Rest };

struct FRiverfrontSoldierSpec
{
    ERiverfrontTeam Team;
    ERiverfrontSquadRole Role;
    ERiverfrontSquadWeapon Weapon;
    ERiverfrontIdlePose IdlePose;
    double X;
    double Y;
};

inline constexpr FRiverfrontSoldierSpec RiverfrontSquadRoster[] = {
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::SquadLeader, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Scan, 1.25, 0.0},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::TeamLeader, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Scan, 0.25, -1.42},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Wander, -0.85, -2.45},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, -1.88, -1.35},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::AutomaticRifleman, ERiverfrontSquadWeapon::M249SAW, ERiverfrontIdlePose::Pack, -3.00, -2.50},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Grenadier, ERiverfrontSquadWeapon::M16A1WithM203, ERiverfrontIdlePose::Rest, -4.08, -1.38},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::TeamLeader, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Scan, 0.45, 1.44},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Wander, -0.74, 2.62},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, -1.91, 1.35},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::AutomaticRifleman, ERiverfrontSquadWeapon::M249SAW, ERiverfrontIdlePose::Rest, -4.00, 2.68},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Grenadier, ERiverfrontSquadWeapon::M16A1WithM203, ERiverfrontIdlePose::Pack, -2.77, 2.40},
};

struct FRiverfrontCarbineArt
{
    const TCHAR* Mesh;
    const TCHAR* Label;
    bool bForegrip;
};

inline constexpr FRiverfrontCarbineArt RiverfrontCarbines[] = {
    {TEXT("USM4_ACOG"), TEXT("M4A1 / ACOG"), true},
    {TEXT("USM4_Holo"), TEXT("M4A1 / EXPS-style"), true},
    {TEXT("USM4_RedDot"), TEXT("M4A1 / Aimpoint-style"), false},
    {TEXT("USM4_Iron"), TEXT("M4A1 / Iron sights"), false},
};

inline constexpr int32 RiverfrontIronCarbine = UE_ARRAY_COUNT(RiverfrontCarbines) - 1;

inline constexpr int32 RiverfrontSquadSize = UE_ARRAY_COUNT(RiverfrontSquadRoster);
inline constexpr int32 RiverfrontAlphaLeader = 1;
inline constexpr int32 RiverfrontBravoLeader = 6;

inline constexpr FRiverfrontSoldierSpec RiverfrontOpforRoster[] = {
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::SquadLeader, ERiverfrontSquadWeapon::AK47, ERiverfrontIdlePose::Scan, 1.25, 0.0},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::AK47, ERiverfrontIdlePose::Wander, 0.08, -1.54},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::TeamLeader, ERiverfrontSquadWeapon::AK47, ERiverfrontIdlePose::Scan, 0.02, 1.53},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::AutomaticRifleman, ERiverfrontSquadWeapon::PKM, ERiverfrontIdlePose::Kneel, -1.29, -2.17},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Marksman, ERiverfrontSquadWeapon::SVD, ERiverfrontIdlePose::Kneel, -1.26, 2.17},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Launcher, ERiverfrontSquadWeapon::RPG, ERiverfrontIdlePose::Scan, -2.25, .02},
};

inline constexpr FRiverfrontSoldierSpec RiverfrontMortarRoster[] = {
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::TeamLeader, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Scan, -1.28, -3.00},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, 0.25, -2.45},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, -1.05, -1.03},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::TeamLeader, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Scan, -1.50, 2.80},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, 0.25, 2.40},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, -1.08, .95},
};

// The actor owns these components through AddInstanceComponent.
struct FRiverfrontSoldierVisual
{
    USceneComponent* Root = nullptr;
    USceneComponent* Hips = nullptr;
    USceneComponent* Torso = nullptr;
    USceneComponent* Head = nullptr;
    USceneComponent* Pack = nullptr;
    USceneComponent* Weapon = nullptr;
    USceneComponent* Arms[2] = {};
    USceneComponent* Forearms[2] = {};
    USceneComponent* Thighs[2] = {};
    USceneComponent* Shins[2] = {};
    UPoseableMeshComponent* SkinnedBody = nullptr;
    struct FBodyJoint
    {
        USceneComponent* Pivot;
        int32 BoneIndex;
        FQuat BindRotation;
    };
    TArray<FBodyJoint, TInlineAllocator<12>> BodyJoints;
    FTransform BodyRigRoot = FTransform::Identity;
    FVector MuzzleOffset = FVector::ZeroVector;
    FVector SupportGrip = FVector::ZeroVector;
    FVector PrimaryGrip = {-12.0, 0.0, -9.1};
    FVector2D Placement = FVector2D::ZeroVector;
    double LastShotAt = -10.0;
    double LastGrenadeAt = -10.0;
    double GrenadeReadyAt = -1.0;
    double Phase = 0.0;
    double IdleBlend = 0.0;
    double RestBlend = 0.0;
    double FootTravel = 0.0;
    double WanderGait = 0.0;
    FRandomStream WanderRandom;
    FVector2D WanderDestination = FVector2D::ZeroVector;
    double WanderNextDecision = 0.0;
    double WanderSpeed = 0.0;
    bool bWanderWalking = false;
    double ProneBlend = 0.0;
    double CoverBlend = 0.0;
    double ConcealmentBlend = 0.0;
};
