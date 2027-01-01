#pragma once

#include "CoreMinimal.h"

class USceneComponent;
class UStaticMeshComponent;
class UPoseableMeshComponent;

enum class ERiverfrontTeam : uint8 { Alpha, Bravo };
enum class ERiverfrontSquadRole : uint8 { SquadLeader, TeamLeader, Rifleman, AutomaticRifleman, Grenadier, Marksman, Launcher, Spotter, Officer, JTAC };
enum class ERiverfrontSquadWeapon : uint8 { M4A1, M249SAW, M16A1WithM203, AK47, PKM, SVD, RPG, M40, LeupoldScope, Binoculars };
enum class ERiverfrontIdlePose : uint8 { Scan, Wander, Pack, Kneel, Rest };
enum class ERiverfrontSoldierHealth : uint8 { Healthy, Limping, Incapacitated, Killed };
enum class ERiverfrontInjuryType : uint8 { None, LimbTourniquet, ChestSeal, FieldBandage };
enum class ERiverfrontWallIdle : uint8 { RadioCall, BinoScan, BackToWallSmoke, CanteenDrink, EatMRE, LoadMagazine, CleanRifle, WallOverwatch, CornerPeekWatch };
enum class ERiverfrontFireStance : uint8 { ShoulderedAim, HipFire, OverheadBlindFire };
enum class ERiverfrontMeleeStyle : uint8
{
    RifleButtSmash,
    BayonetThrust,
    KnifeSlash,
    BrassKnuckleBrawl,
    GroundGrapple,
    PistolPointBlank
};
enum class ERiverfrontMeleeRescueStyle : uint8
{
    None,
    SidearmExecution,
    ButtstockCrush,
    KBarBackstab
};

struct FRiverfrontSoldierSpec
{
    ERiverfrontTeam Team;
    ERiverfrontSquadRole Role;
    ERiverfrontSquadWeapon Weapon;
    ERiverfrontIdlePose IdlePose;
    double X;
    double Y;
};

// Doctrinal dispersed rifle-squad spacing (~3.2-4.2 m between soldiers) to avoid clumping under frag/mortar fire
inline constexpr FRiverfrontSoldierSpec RiverfrontSquadRoster[] = {
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::SquadLeader, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Scan, 2.20, -0.60},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::TeamLeader, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Scan, 0.85, -3.40},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Wander, -1.25, -6.10},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, -2.75, -2.50},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::AutomaticRifleman, ERiverfrontSquadWeapon::M249SAW, ERiverfrontIdlePose::Pack, -4.60, -5.60},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Grenadier, ERiverfrontSquadWeapon::M16A1WithM203, ERiverfrontIdlePose::Rest, -6.10, -2.10},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::TeamLeader, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Scan, 1.05, 3.20},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Wander, -1.10, 6.20},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, -2.85, 2.40},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::AutomaticRifleman, ERiverfrontSquadWeapon::M249SAW, ERiverfrontIdlePose::Rest, -5.80, 5.90},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Grenadier, ERiverfrontSquadWeapon::M16A1WithM203, ERiverfrontIdlePose::Pack, -4.10, 4.30},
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
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::SquadLeader, ERiverfrontSquadWeapon::AK47, ERiverfrontIdlePose::Scan, 2.10, 0.0},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::AK47, ERiverfrontIdlePose::Wander, 0.25, -3.10},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::TeamLeader, ERiverfrontSquadWeapon::AK47, ERiverfrontIdlePose::Scan, 0.15, 3.05},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::AutomaticRifleman, ERiverfrontSquadWeapon::PKM, ERiverfrontIdlePose::Kneel, -2.20, -4.35},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Marksman, ERiverfrontSquadWeapon::SVD, ERiverfrontIdlePose::Kneel, -2.15, 4.30},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Launcher, ERiverfrontSquadWeapon::RPG, ERiverfrontIdlePose::Scan, -3.75, 0.10},
};

inline constexpr FRiverfrontSoldierSpec RiverfrontMortarRoster[] = {
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::TeamLeader, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Scan, -1.28, -3.00},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, 0.25, -2.45},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, -1.05, -1.03},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::TeamLeader, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Scan, -1.50, 2.80},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, 0.25, 2.40},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, -1.08, .95},
};

// Dedicated 2-man Sniper Teams (tight hide spacing: Sniper on rifle, Spotter on optics beside him)
inline constexpr FRiverfrontSoldierSpec RiverfrontUSSniperRoster[] = {
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Marksman, ERiverfrontSquadWeapon::M40, ERiverfrontIdlePose::Kneel, 0.55, -0.75},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Spotter,  ERiverfrontSquadWeapon::LeupoldScope, ERiverfrontIdlePose::Kneel, 0.25, 0.80},
};

inline constexpr FRiverfrontSoldierSpec RiverfrontOpforSniperRoster[] = {
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Marksman, ERiverfrontSquadWeapon::SVD, ERiverfrontIdlePose::Kneel, 0.55, -0.75},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Spotter,  ERiverfrontSquadWeapon::Binoculars, ERiverfrontIdlePose::Kneel, 0.25, 0.80},
};

// Task Force Commander HQ element: 1 Officer + 1 JTAC (manpack tactical radio) + 4-soldier security detail (6 total)
inline constexpr FRiverfrontSoldierSpec RiverfrontTaskForceCommandRoster[] = {
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Officer,  ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Scan,   0.45, -0.45},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::JTAC,     ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, -0.40,  0.85},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Scan,   2.25, -2.10},
    {ERiverfrontTeam::Alpha, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel,  2.10,  2.15},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Scan,  -2.20, -2.25},
    {ERiverfrontTeam::Bravo, ERiverfrontSquadRole::Rifleman, ERiverfrontSquadWeapon::M4A1, ERiverfrontIdlePose::Kneel, -2.35,  2.05},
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
    USceneComponent* LoadedRocket = nullptr;
    USceneComponent* ReloadRocket = nullptr;
    // Sniper spotter multi-mode loadout (optics in hand, slung M4A1/AK-47 on back, close-defense rifle, or recovered M40/SVD)
    USceneComponent* SpotterOpticsProp = nullptr;
    USceneComponent* SpotterCarbineProp = nullptr;
    USceneComponent* SpotterSniperRifleProp = nullptr;
    USceneComponent* SlungCarbineProp = nullptr;
    // Sniper deployable bipod & biome-matched ghillie foliage meshes
    USceneComponent* BipodFoldedProp = nullptr;
    USceneComponent* BipodDeployedProp = nullptr;
    USceneComponent* ScopeTripodProneProp = nullptr;
    USceneComponent* ScopeTripodKneelProp = nullptr;
    // Carried M224 mortar components shown while undeployed/traveling & during 20s deploy/undeploy assembly
    USceneComponent* MortarCarryPrimaryProp = nullptr;
    USceneComponent* MortarCarrySecondaryProp = nullptr;
    TArray<UStaticMeshComponent*, TInlineAllocator<4>> GhillieMeshes;
    double PendingAimUntil = -10.0;
    double SpotterSitBlend = 0.0;
    // Applied casualty dressings, blood stains/pools, & medic handheld TCCC supplies
    USceneComponent* TourniquetProp = nullptr;
    USceneComponent* ChestSealProp = nullptr;
    USceneComponent* BandageProp = nullptr;
    USceneComponent* LegBloodStainProp = nullptr;
    USceneComponent* ChestBloodStainProp = nullptr;
    USceneComponent* ArmBloodStainProp = nullptr;
    USceneComponent* BloodPoolProp = nullptr;
    USceneComponent* MedicTourniquetProp = nullptr;
    USceneComponent* MedicChestSealProp = nullptr;
    USceneComponent* MedicBandageProp = nullptr;
    // Non-combat behind-cover lull props
    USceneComponent* CigaretteProp = nullptr;
    USceneComponent* SmokePuffProp = nullptr;
    USceneComponent* SpareMagProp = nullptr;
    USceneComponent* CleanRagProp = nullptr;
    USceneComponent* CanteenProp = nullptr;
    USceneComponent* BinocularsProp = nullptr;
    USceneComponent* RadioHandsetProp = nullptr;
    USceneComponent* MrePouchProp = nullptr;
    USceneComponent* MreSpoonProp = nullptr;
    USceneComponent* HandGrenadeProp = nullptr;
    USceneComponent* SmokeGrenadeProp = nullptr;
    USceneComponent* AT4TubeProp = nullptr;
    USceneComponent* MeleeKnifeProp = nullptr;
    USceneComponent* MeleeSidearmProp = nullptr;
    USceneComponent* MeleeKnucklesProp = nullptr;
    USceneComponent* MeleeBayonetProp = nullptr;
    bool bCarriesAT4 = false;
    FVector SmoothedAT4Loc = FVector(-34.5, 0.0, 38.0);
    FQuat SmoothedAT4Quat = FQuat::Identity;
    USceneComponent* Arms[2] = {};
    USceneComponent* Forearms[2] = {};
    USceneComponent* RifleSling = nullptr;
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
    struct FHandRig
    {
        int32 Palm = INDEX_NONE;
        int32 Fingers[5][2] = {};
        FQuat Bind = FQuat::Identity;
        double Grip = 0.0;
        double Target = 0.0;
    };
    FHandRig Hands[2];
    bool bVerticalGrip = false;
    double TriggerCurl = 0.0;
    FTransform BodyRigRoot = FTransform::Identity;
    FVector MuzzleOffset = FVector::ZeroVector;
    FVector SupportGrip = FVector::ZeroVector;
    FVector PrimaryGrip = {-12.0, 0.0, -9.1};
    FVector2D Placement = FVector2D::ZeroVector;
    // Independent world-space steering & inertial locomotion (decouples individual soldiers from rigid squad-actor rotation!)
    bool bWorldLocomotionInit = false;
    FVector2D WorldPos = FVector2D::ZeroVector;
    // A low-cover assignment persists through changes of target, stance and casualties.
    TOptional<FVector2D> CoverSlot;
    FVector2D CoverFace = FVector2D::ZeroVector;
    bool bFrontRank = false;
    double CoverEdge = 0.0;
    TArray<FVector2D> Detour;
    FVector2D DetourGoal = FVector2D::ZeroVector;
    double NextRouteCheck = 0.0;
    FVector2D WorldVel = FVector2D::ZeroVector;
    double WorldYaw = 0.0;
    double MoveTurnBank = 0.0;
    double StrideDistance = 0.0;
    double PaceScale = 1.0;
    double TurnRateScale = 1.0;
    double MoveReactionUntil = 0.0;
    bool bWasSquadMoving = false;
    // Athletic low-cover wall vault / hurdle hop state
    bool bVaulting = false;
    double VaultStartAt = -10.0;
    double VaultDuration = 0.82;
    FVector2D VaultStartPos = FVector2D::ZeroVector;
    FVector2D VaultEndPos = FVector2D::ZeroVector;
    double VaultWallHeightM = 1.20;
    double VaultYaw = 0.0;
    double VaultSideSign = 1.0;
    double VaultCooldownUntil = -10.0;
    double StuckNearBarrierSec = 0.0;
    // Per-soldier Seek Angles tactical micro-positioning & elevated wreck perch state
    enum class EClimbPhase : uint8
    {
        None,
        ApproachMount,
        ClimbingUp,
        Perched,
        StepToDismount,
        ClimbingDown,
    };
    FVector2D WindowPosition = FVector2D::ZeroVector;
    FVector2D WindowNormal = FVector2D::ZeroVector;
    bool bHasAngleSlot = false;
    FVector2D AngleSlotWorld = FVector2D::ZeroVector;
    FVector2D AngleSlotFace = FVector2D::ZeroVector;
    double AngleSlotElevM = 0.0;
    double CurrentElevM = 0.0;
    bool bOnElevatedWreck = false;
    double AngleSlotLockUntil = 0.0;
    EClimbPhase ClimbPhase = EClimbPhase::None;
    double ClimbStartedAt = -10.0;
    FVector2D ClimbStartXY = FVector2D::ZeroVector;
    FVector2D ClimbMountGroundPos = FVector2D::ZeroVector;
    FVector2D ClimbEdgeDeckPos = FVector2D::ZeroVector;
    FVector2D ClimbPerchPos = FVector2D::ZeroVector;
    FVector2D ClimbHullFwd = FVector2D(1.0, 0.0);
    double ClimbDeckWorldZ = 0.0;
    double ClimbTurretLeanSign = 1.0;
    // Anti-treadmill post-separation displacement tracking & cover-slot settle hysteresis
    FVector2D PrevNetAnchorPos = FVector2D::ZeroVector;
    double NetSpeedMps = 0.0;
    double SlotStuckSec = 0.0;
    bool bSlotSettled = false;
    FVector2D SettledGoalRef = FVector2D::ZeroVector;
    FVector2D SettledPosRef = FVector2D::ZeroVector;
    double LastShotAt = -10.0;
    int32 RoundsFired = 0;
    double ReloadStart = -10.0;
    double ReloadEnd = -10.0;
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
    // Per-soldier asynchronous cover peek & independent behind-wall lull/security scheduler
    int32 CoverStance = 0;
    ERiverfrontWallIdle WallIdleActivity = ERiverfrontWallIdle::WallOverwatch;
    bool bCoverPeeking = false;
    double CoverPeekNextSwitch = 0.0;
    double CoverPeekBlend = 0.0;
    double WallIdleBlend = 0.0;
    bool bWallLullActive = false;
    double WallLullStartAt = -1.0;
    double WallLullEndAt = -1.0;
    bool bWallSecurityPeeking = false;
    double WallSecurityNextAt = 0.0;
    double WallSecurityBlend = 0.0;
    bool bWallOpticAiming = false;
    double WallOpticNextAt = 0.0;
    double WallOpticBlend = 0.0;
    uint8 LastLoggedNaturalStance = 0;
    // Combat weapon-handling & asymmetric firing stance state (US always ShoulderedAim; OPFOR mixes Aimed / HipFire / OverheadBlindFire)
    ERiverfrontFireStance CombatFireStance = ERiverfrontFireStance::ShoulderedAim;
    double FireStanceNextAt = 0.0;
    double AimShoulderBlend = 0.0;
    double HipFireBlend = 0.0;
    double OverheadBlindBlend = 0.0;
    double HeadScanYaw = 0.0;
    double HeadScanTarget = 0.0;
    double HeadScanNextAt = 0.0;
    // Continuous per-soldier pose smoothing & multi-stage seated/posture choreography state
    bool bPoseInitialized = false;
    uint8 ActivePoseMode = 0;
    double PoseTransitionTimer = 0.0;
    double ActiveGaitBlend = 0.0;
    double IdlePackBlend = 0.0;
    double SeatedBlend = 0.0;
    double PackDropBlend = 0.0;
    FVector SmoothedHipsLoc = FVector(0.0, 0.0, 92.0);
    FQuat SmoothedHipsQuat = FQuat::Identity;
    FQuat SmoothedTorsoQuat = FQuat::Identity;
    FQuat SmoothedHeadQuat = FQuat::Identity;
    FVector SmoothedPackLoc = FVector(-22.0, 0.0, 33.0);
    FQuat SmoothedPackQuat = FQuat::Identity;
    FVector SmoothedWeaponLoc = FVector(27.5, 13.5, 33.0);
    FQuat SmoothedWeaponQuat = FQuat::Identity;
    FQuat SmoothedThighQuat[2] = {FQuat::Identity, FQuat::Identity};
    FQuat SmoothedShinQuat[2] = {FQuat::Identity, FQuat::Identity};
    FQuat SmoothedArmUpperQuat[2] = {FQuat::Identity, FQuat::Identity};
    FQuat SmoothedForearmQuat[2] = {FQuat::Identity, FQuat::Identity};
    ERiverfrontSoldierHealth Health = ERiverfrontSoldierHealth::Healthy;
    ERiverfrontInjuryType InjuryType = ERiverfrontInjuryType::None;
    bool bDressingApplied = false;
    bool bHasBloodPool = false;
    FVector2D BloodPoolWorldPos = FVector2D::ZeroVector;
    double BloodPoolYaw = 0.0;
    double BloodPoolScale = 0.0;
    bool bDown = false;
    double DownAt = -10.0;
    double WoundedAt = -10.0;
    FVector2D DownWorldPos = FVector2D::ZeroVector;
    double DownYaw = 0.0;
    FVector2D KnockbackDir = FVector2D::ZeroVector;
    double DownStartHipZ = 82.0;
    double DownStartProne = 0.0;
    double DownSideSign = 1.0;
    int32 DeathStyle = 0;
    bool bKilledByBlast = false;
    // Soldier accountability, Golden Hour CASEVAC, & enemy body-capture state
    bool bStabilizedAwaitingEvac = false;
    bool bEvacuated = false;
    bool bCapturedByEnemy = false;
    double GoldenHourDeadline = -1.0;
    bool bBeingDraggedByEnemy = false;
    bool bDraggingEnemyBody = false;
    FVector2D DragOriginalPos = FVector2D::ZeroVector;
    // Brutal close-quarters hand-to-hand melee & 2v1 ground-rescue state
    bool bInMelee = false;
    bool bMeleeContact = false;
    bool bMeleeOnBottom = false;
    bool bMeleeWinner = false;
    bool bMeleeRescuer = false;
    bool bMeleeRescueExecuting = false;
    bool bMeleeRescueTargetGround = true;
    ERiverfrontMeleeStyle MeleeStyle = ERiverfrontMeleeStyle::KnifeSlash;
    ERiverfrontMeleeRescueStyle MeleeRescueStyle = ERiverfrontMeleeRescueStyle::None;
    double MeleeStartAt = -10.0;
    double MeleeEndAt = -10.0;
    double MeleeRescueExecStartAt = -10.0;
    FVector2D MeleeWorldPos = FVector2D::ZeroVector;
    double MeleeFacingYaw = 0.0;

    bool IsKilled() const { return Health == ERiverfrontSoldierHealth::Killed; }
    bool IsIncapacitated() const { return Health == ERiverfrontSoldierHealth::Incapacitated; }
    bool IsLimping() const { return Health == ERiverfrontSoldierHealth::Limping; }
    bool IsWounded() const { return IsLimping() || IsIncapacitated(); }
    bool IsDown() const { return IsIncapacitated() || IsKilled(); }
};
