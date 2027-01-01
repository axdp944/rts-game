#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverfrontCombat.h"
#include "RiverfrontGrid.h"
#include "RiverfrontSquad.h"
#include "RiverfrontUnit.generated.h"

class ARiverfrontEnvironment;
struct FRiverfrontIntelContact;
class UAudioComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class USkeletalMesh;
enum class ERiverShape : uint8;
enum class ERiverfrontCoverType : uint8;

enum class ERiverfrontUnitType : uint8 { Infantry, Armor, Humvee, Mortar, BlackHawk, Apache, DShK, Technical, SniperTeam, TaskForceCommander };
enum class EMortarDeployState : uint8 { Deployed, Undeploying, Packed, Deploying };
inline constexpr double RiverfrontMortarDeployDuration = 20.0;
inline constexpr double RiverfrontMortarUndeployDuration = 20.0;
enum class ERiverfrontThrowKind : uint8 { Frag, Smoke };
enum class ERiverfrontOpforPosture : uint8 { Patrol, SeekCover, Defend, FixAndSuppress, Flank, Assault, ChargePosition, Fallback, SeizeCasualty };
enum class ERiverfrontCommanderIntent : uint8 { Advance, Hold, Extract };
enum class ERiverfrontAttackPosture : uint8 { Defensive, Tactical, Stealth, Aggressive };
enum class ERiverfrontDiscipline : uint8 { Free, Return, Hold, Close, Medium, Extended };
struct FRiverfrontPostureRules
{
    double Speed;
    double Signature;
    double VolleyInterval;
    float OpenExposure;
    ERiverfrontDiscipline Discipline;
    const TCHAR* Description;
};

inline const FRiverfrontPostureRules& RiverfrontPostureRules(ERiverfrontAttackPosture Posture)
{
    using D = ERiverfrontDiscipline;
    static constexpr FRiverfrontPostureRules Rules[] = {
        {0.75, 0.70, 1.30, 0.78f, D::Return, TEXT("Stay low, deliberate return fire")},
        {1.00, 1.00, 1.00, 1.00f, D::Free, TEXT("Seek firing angles, steady fire")},
        {0.50, 0.45, 1.00, 1.00f, D::Hold, TEXT("Move quietly, hold fire for ambush")},
        {1.25, 1.30, 0.72, 1.25f, D::Free, TEXT("Move fast, rapid fire, more exposed")}
    };
    return Rules[static_cast<uint8>(Posture)];
}

enum class ERiverfrontFlankPhase : uint8 { None, SmokeWait, Crossing, FlankBurst };

struct FRiverfrontTechnicalDamage
{
    bool bFlatTire[4] = {false, false, false, false}; // 0:FL, 1:FR, 2:RL, 3:RR
    bool bGlassBroken = false;
    bool bEngineDamaged = false;
    bool bOnFire = false;
    bool bDriverDown = false;
    bool bGunnerDown = false;
    bool bCatastrophicKill = false;
    int32 BulletHoleCount = 0;
    double IgnitedAt = -10.0;
    double BurnAccumulator = 0.0;
    double CatastrophicAt = -10.0;

    int32 CountFlatTires() const
    {
        return (bFlatTire[0] ? 1 : 0) + (bFlatTire[1] ? 1 : 0) + (bFlatTire[2] ? 1 : 0) + (bFlatTire[3] ? 1 : 0);
    }
};

struct FRiverfrontHitVocalEvent
{
    FVector WorldPosCm = FVector::ZeroVector;
    bool bKilled = false;
    bool bIncapacitated = false;
    bool bExplosive = false;
};

UCLASS()
class ARiverfrontUnit : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontUnit();
    void Initialize(ARiverfrontEnvironment* InEnvironment, FString Name, FVector2D Position, ERiverfrontUnitType InType, ERiverfrontSide InSide);
    bool OrderMove(FVector2D Destination);
    bool QueueMove(FVector2D Destination);
    void ClearQueuedWaypoints() { QueuedWaypoints.Reset(); }
    const TArray<FVector2D>& GetQueuedWaypoints() const { return QueuedWaypoints; }
    bool OrderAttackMove(FVector2D Destination);
    bool IsAttackMoveActive() const { return bAttackMoveActive; }
    FVector2D GetAttackMoveDestination() const { return AttackMoveDestination; }
    void ClearAttackMove() { bAttackMoveActive = false; }
    bool OrderMoveToCover(FVector2D Destination, FVector2D FacingDir, bool bNaturalCover);
    void SetCoverThreatHint(FVector2D Dir);
    bool OrderBoundMove(FVector2D Destination, bool bForced = true);
    bool OrderPlayerMove(FVector2D Destination);
    void PairBoundWith(ARiverfrontUnit& Partner);
    bool IsPairedBound() const { return bBoundingOverwatch && BoundPartner.IsValid(); }
    const TCHAR* BoundRole(ERiverfrontTeam Team, double Now) const;
    bool OrderDigFoxhole(double Now);
    bool OrderBuddyAid();
    bool OrderAttack(ARiverfrontUnit& Target);
    bool OrderThrowHandGrenade(FVector2D TargetGround, double Now, FString& OutReason);
    bool OrderThrowSmokeGrenade(FVector2D TargetGround, double Now, FString& OutReason, bool bAutomatic = false);
    bool OrderFireAT4(FVector2D TargetGround, ARiverfrontUnit* TargetUnit, double Now, FString& OutReason, TOptional<double> HouseZ = {});
    void SetReportFireEnd(double End, const ARiverfrontUnit* Contact, bool bAutomatic = false)
    {
        bAutoReportFire = bAutomatic;
        SuppressContact = Contact;
        SuppressUntil = End;
        SuppressReloadUntil = End + RiverfrontSuppressReloadPause;
    }
    void RefreshSuppression(const ARiverfrontUnit& Target, const FRiverfrontIntelContact& Intel, double Now);
    bool IsAutomaticReportFire() const { return bAutoReportFire; }
    const FRiverfrontSuppressionPattern& GetSuppressPattern() const { return SuppressPattern; }
    bool OrderSuppressiveFire(FVector2D TargetGround, ARiverfrontUnit* TargetUnit, double Now, FString& OutReason, bool bAreaReport = false, TOptional<double> HouseZ = {});
    void CancelSuppressiveFire();
    void StopOrders();
    void AdvanceAttack(double Now);
    bool RepositionHumveeToStandoff(const ARiverfrontUnit& Threat, double Now);
    bool RepositionToLocalFiringAngle(const ARiverfrontUnit& Threat, double Now);
    bool AutoPullbackFromThreat(const ARiverfrontUnit& Threat, double Now, FVector2D& OutDest);
    const FRiverfrontTacticalConstraints& GetTacticalConstraints() const { return Constraints; }
    void SetTacticalConstraints(const FRiverfrontTacticalConstraints& InConstraints);
    void ResetRoleDefaultConstraints();
    void SetTaskForceEscortSpeedCap(double MaxSpeedMps) { TaskForceEscortSpeedCapMps = MaxSpeedMps; }
    bool AdvanceSuppressiveFire(double Now, FVector2D& OutTargetGround, ARiverfrontUnit*& OutTargetUnit);
    bool AdvanceHandGrenade(double Now, FVector& OutReleasePos, FVector2D& OutTargetGround, int32& OutThrowerIndex, bool& OutIsSmoke);
    bool AdvanceAT4(double Now, FVector& OutMuzzlePos, FVector& OutVenturiPos, FVector& OutTargetPos, int32& OutShooterIndex, ARiverfrontUnit*& OutTargetUnit);
    bool PopAT4TubeDrop(double Now, FTransform& OutDropTransform, FVector& OutTossVel);
    bool IsAT4TubeDropped() const { return bAT4TubeDropped; }
    bool IsSoldierThrowingGrenade(int32 SoldierIndex, double Now, double& OutPhase) const;
    bool IsSoldierBusyThrowing(int32 SoldierIndex, double Now) const;
    bool IsSoldierDeployingAT4(int32 SoldierIndex, double Now, double& OutPhase) const;
    bool IsSoldierBusyAT4(int32 SoldierIndex, double Now) const;
    int32 GetAT4Count() const { return AT4Count; }
    int32 GetAT4MaxCount() const { return (IsInfantry() && Side == ERiverfrontSide::Allied) ? RiverfrontUSAT4Supply : 0; }
    int32 GetAT4CarrierIndex() const;
    bool CanFireAT4Now(double Now) const;
    bool IsPreparingAT4() const { return AT4ShooterIndex != INDEX_NONE && !bAT4Fired; }
    bool HasPendingAT4Order() const { return bPendingAT4Order; }
    FVector2D GetAT4TargetWorld() const { return AT4TargetWorld; }
    bool IsRecentlyBackblasted(double Now) const { return Now - LastAT4BackblastAt < 2.2; }
    int32 GetHandGrenadeCount() const { return HandGrenadeCount; }
    int32 GetHandGrenadeMaxCount() const { return IsInfantry() ? (Side == ERiverfrontSide::Allied ? RiverfrontUSFragSupply : RiverfrontOpforFragSupply) : 0; }
    double GetHandGrenadeCooldownRemaining(double Now) const { return FMath::Max(0.0, NextHandGrenadeAt - Now); }
    bool CanThrowHandGrenadeNow(double Now) const;
    int32 GetSmokeGrenadeCount() const { return SmokeGrenadeCount; }
    int32 GetSmokeGrenadeMaxCount() const { return IsInfantry() ? (Side == ERiverfrontSide::Allied ? RiverfrontUSSmokeSupply : RiverfrontOpforSmokeSupply) : 0; }
    double GetSmokeGrenadeCooldownRemaining(double Now) const { return FMath::Max(0.0, NextSmokeGrenadeAt - Now); }
    bool CanThrowSmokeGrenadeNow(double Now) const;
    bool IsPreparingHandGrenade() const { return HandGrenadeThrowerIndex != INDEX_NONE && !bHandGrenadeReleased; }
    bool IsPreparingFragGrenade() const { return IsPreparingHandGrenade() && ActiveThrowKind == ERiverfrontThrowKind::Frag; }
    bool IsPreparingSmokeGrenade() const { return IsPreparingHandGrenade() && ActiveThrowKind == ERiverfrontThrowKind::Smoke; }
    bool IsThrowingSmokeGrenade() const { return HandGrenadeThrowerIndex != INDEX_NONE && ActiveThrowKind == ERiverfrontThrowKind::Smoke; }
    bool HasPendingHandGrenadeOrder() const { return bPendingHandGrenadeOrder; }
    bool HasPendingFragGrenadeOrder() const { return bPendingHandGrenadeOrder && PendingThrowKind == ERiverfrontThrowKind::Frag; }
    bool HasPendingSmokeGrenadeOrder() const { return bPendingHandGrenadeOrder && PendingThrowKind == ERiverfrontThrowKind::Smoke; }
    FVector2D GetPendingHandGrenadeTarget() const { return PendingHandGrenadeTarget; }
    int32 GetHandGrenadeThrowerIndex() const { return HandGrenadeThrowerIndex; }
    double GetHandGrenadeWindupStart() const { return HandGrenadeWindupStart; }
    double GetHandGrenadeReleaseAt() const { return HandGrenadeReleaseAt; }
    FVector2D GetHandGrenadeTargetWorld() const { return HandGrenadeTargetWorld; }
    bool IsSuppressed(double Now) const { return Now < SuppressedUntil || Now < PinnedUntil; }
    bool IsPinned(double Now) const { return Now < PinnedUntil; }
    double GetSuppressionStartedAt() const { return SuppressionStartedAt; }
    bool IsChargingPosition() const { return IsOpforInfantry() && OpforPosture == ERiverfrontOpforPosture::ChargePosition; }
    bool IsSuppressedProneReady(double Now) const { return IsSuppressed(Now) && !IsChargingPosition() && (Now - SuppressionStartedAt) >= RiverfrontSuppressionProneDelay; }
    void ApplySuppression(double Now, double Duration);
    void ApplyHeavySuppression(double Now, double Duration);
    void AddSuppressionPressure(double Now, float Amount, double HoldDuration, double DecayDelay = 0);
    float GetSuppressionPressure() const { return SuppressionPressure; }
    bool SuppressContactLost() const { return SuppressContact.IsStale() || (SuppressContact.IsValid() && SuppressContact->IsWiped()); }
    bool IsSuppressingFire(double Now) const { return bSuppressingFire && Now < SuppressUntil && !SuppressContactLost(); }
    bool IsSuppressingGroundOnly() const { return bSuppressingFire && SuppressContact.IsExplicitlyNull(); }
    void StopSuppressionOnWipe(double Now);
    bool IsDiggingFoxhole() const { return bDiggingFoxhole; }
    double GetFoxholeDigRemaining(double Now) const { return bDiggingFoxhole ? FMath::Max(0.0, FoxholeFinishAt - Now) : 0.0; }
    bool IsStackedOnBuildingWall() const;
    bool ConsumeBuildingBoundSupport(FVector2D& OutSmokeTarget, FVector2D& OutSuppressTarget);
    void SnapPositionForDemo(FVector2D NewPos);
    bool IsSuppressReloading(double Now) const { return !IsSuppressingFire(Now) && Now < SuppressReloadUntil; }
    double GetSuppressCooldownRemaining(double Now) const { return FMath::Max(0.0, SuppressCooldownUntil - Now); }
    bool CanSuppressiveFireNow(double Now) const;
    TOptional<double> GetSuppressHouseZ() const { return bAutoReportFire ? TOptional<double>() : SuppressHouseZ; }
    FVector2D GetSuppressTargetGround() const { return SuppressTargetGround; }
    ARiverfrontUnit* GetSuppressTargetUnit() const { return SuppressTargetUnit.Get(); }
    double GetNextAIFragCheckAt() const { return NextAIFragCheckAt; }
    void SetNextAIFragCheckAt(double NextAt) { NextAIFragCheckAt = NextAt; }
    ERiverfrontOpforPosture GetOpforPosture() const { return OpforPosture; }
    const TCHAR* GetOpforPostureLabel() const;
    void SetOpforPosture(ERiverfrontOpforPosture NewPosture, double Now);
    double GetPostureChangedAt() const { return PostureChangedAt; }
    double GetLastDamagedAt() const { return LastDamagedAt; }
    int32 GetActiveIdleRestSoldier() const { return ActiveIdleRestSoldier; }
    double GetNextAITickAt() const { return NextAITickAt; }
    void SetNextAITickAt(double NextAt) { NextAITickAt = NextAt; }
    FVector2D GetPatrolHome() const { return PatrolHome; }
    TArray<FVector2D>& GetPatrolWaypoints() { return PatrolWaypoints; }
    int32 GetPatrolWaypointIndex() const { return PatrolWaypointIndex; }
    void SetPatrolWaypointIndex(int32 Idx) { PatrolWaypointIndex = Idx; }
    double GetPatrolWaitUntil() const { return PatrolWaitUntil; }
    void SetPatrolWaitUntil(double Until) { PatrolWaitUntil = Until; }
    bool IsPatrolInitialized() const { return bPatrolInitialized; }
    void SetPatrolInitialized(bool bInit) { bPatrolInitialized = bInit; }
    FVector2D GetAIManeuverGoal() const { return AIManeuverGoal; }
    void SetAIManeuverGoal(FVector2D Goal) { AIManeuverGoal = Goal; }
    int32 GetFlankSideSign() const { return FlankSideSign; }
    void SetFlankSideSign(int32 Sign) { FlankSideSign = Sign; }
    double GetAssaultSmokeChargeAt() const { return AssaultSmokeChargeAt; }
    void SetAssaultSmokeCharge(double ChargeAt, FVector2D TargetPt) { AssaultSmokeChargeAt = ChargeAt; AssaultSmokeTarget = TargetPt; }
    void ClearAssaultSmokeCharge() { AssaultSmokeChargeAt = -1.0; }
    FVector2D GetAssaultSmokeTarget() const { return AssaultSmokeTarget; }
    double NearestLivingSoldierDistanceM(FVector2D Point) const;
    bool IsOpponent(const ARiverfrontUnit& Other) const;
    bool CanDirectFire(const ARiverfrontUnit& Target) const;
    bool IsSoldierReloading(int32 Index, double Now) const
    {
        return Soldiers.IsValidIndex(Index) && Soldiers[Index].ReloadEnd > Now;
    }
    bool CanSoldierFireAt(int32 SoldierIndex, const ARiverfrontUnit& Target) const;
    bool CanSoldierFireAtPoint(int32 SoldierIndex, FVector2D TargetGround, bool bTargetAircraft = false, double TargetEye = 1.55) const;
    int32 SelectBestTargetSoldier(int32 SoldierIndex, const ARiverfrontUnit& Target, bool* OutHasClearShot = nullptr) const;
    bool IsEnemySoldierSafeToTarget(int32 EnemyIdx, FVector2D ShooterPos, const ARiverfrontUnit& AttackerSquad) const;
    bool IsSoldierExposedToSmallArmsFrom(int32 SoldierIndex, const ARiverfrontUnit& Shooter) const;
    void GetSoldiersExposedToSmallArmsFrom(const ARiverfrontUnit& Shooter, TArray<int32>& OutIndices) const;
    void DebugInflictProofKIA(int32 SoldierIndex);
    void DebugSnapSoldierWorldPosForProof(int32 SoldierIndex, FVector2D WorldPos, float ProneBlend = 0.0f);
    int32 FireAt(const ARiverfrontUnit& Target, double Now);
    bool IsVolleyReady(double Now) const;
    void DeferVolleyCooldown(double Now, double DelaySeconds);
    bool HasReadyGrenadier(double Now, const ARiverfrontUnit* Target = nullptr);
    void DeferM203Launch(double Now, double DelaySeconds);
    int32 TakeReadyGrenadier(double Now, const ARiverfrontUnit* Target = nullptr, bool bDeconflictedRetarget = false);
    ARiverfrontUnit* GetAutoEngagementTarget() const { return AutoEngagementTarget.Get(); }
    double GetAutoTargetHoldUntil() const { return AutoTargetHoldUntil; }
    void SetAutoEngagementTarget(ARiverfrontUnit* InTarget, double HoldUntil) { AutoEngagementTarget = InTarget; AutoTargetHoldUntil = HoldUntil; }
    ARiverfrontUnit* GetEffectiveEngagementTarget() const { return AttackTarget ? AttackTarget.Get() : AutoEngagementTarget.Get(); }
    void AdvanceAutomaticBurst(double NextAt);
    bool TakeVolleyDamage(int32 Amount, const ARiverfrontUnit* Source, bool bExplosive = false,
        ERiverfrontDamageClass DamageClass = ERiverfrontDamageClass::SmallArms);
    void ConsumePendingHitVocalEvents(TArray<FRiverfrontHitVocalEvent>& OutEvents);
    const FRiverfrontTechnicalDamage& GetTechnicalDamage() const { return TechnicalDamage; }
    FString GetTechnicalDamageStatus() const;
    bool IsTechnical() const { return Type == ERiverfrontUnitType::Technical; }
    bool IsTechnicalGunnerAlive() const { return !TechnicalDamage.bGunnerDown && !TechnicalDamage.bCatastrophicKill; }
    bool IsTechnicalDriverAlive() const { return !TechnicalDamage.bDriverDown && !TechnicalDamage.bCatastrophicKill; }
    void GetVehicleEngineAudioState(float& OutLowVol, float& OutLowPitch, float& OutHighVol, float& OutHighPitch) const;
    int32 GetHealthySoldierCount() const;
    int32 GetWoundedSoldierCount() const;
    int32 GetIncapacitatedSoldierCount() const;
    int32 GetKilledSoldierCount() const;
    int32 GetLivingSoldierCount() const;
    int32 GetEffectiveFirepowerPercent() const;
    FString GetLostSpecialistsSummary() const;
    bool HasWoundedSoldiers() const { return GetWoundedSoldierCount() > 0; }
    bool IsRenderingAid() const { return bRenderingAid; }
    int32 GetAidPatientIndex() const { return bRenderingAid ? AidPatientIndex : INDEX_NONE; }
    double GetAidProgress() const { return AidProgress; }
    const TCHAR* GetAidProcedureLabel() const;
    // Autonomous US "Man Down!" Battle Drill, Soldier Accountability, & Commander Support
    void SetCommanderIntent(ERiverfrontCommanderIntent NewIntent) { CommanderIntent = NewIntent; }
    ERiverfrontCommanderIntent GetCommanderIntent() const { return CommanderIntent; }
    // US Infantry Persistent Posture (Defensive / Tactical) — independent from one-shot lifecycle Actions!
    ERiverfrontAttackPosture GetAttackPosture() const { return AttackPosture; }
    void SetAttackPosture(ERiverfrontAttackPosture NewPosture, double Now);
    void SetPendingArrivalPosture(ERiverfrontAttackPosture NewPosture) { PendingArrivalPosture = NewPosture; }
    void ClearPendingArrivalPosture() { PendingArrivalPosture.Reset(); }
    bool HasPendingArrivalPosture() const { return PendingArrivalPosture.IsSet(); }
    static const TCHAR* AttackPostureLabel(ERiverfrontAttackPosture Posture);
    // US Infantry Action: Fire and Maneuver (Alpha suppresses, optional smoke, Bravo flanks -> opening bonus-damage FlankBurst -> ends!)
    bool OrderFireAndManeuver(double Now, ARiverfrontUnit* PreferredThreat, FString& OutReason);
    void CancelFireAndManeuver();
    bool IsFireAndManeuverActive() const { return FlankPhase != ERiverfrontFlankPhase::None; }
    bool IsFlankBurstActive(double Now) const { return FlankPhase == ERiverfrontFlankPhase::FlankBurst && Now < FlankBurstUntil; }
    double GetFlankBurstRemaining(double Now) const { return IsFlankBurstActive(Now) ? FMath::Max(0.0, FlankBurstUntil - Now) : 0.0; }
    bool AdvanceFlankBurst(double Now, ARiverfrontUnit*& OutTarget);
    ERiverfrontFlankPhase GetFlankPhase() const { return FlankPhase; }
    bool IsFlankSplitActive() const { return bFlankTeamSplit; }
    bool IsFlankCrossing() const { return bFlankTeamSplit && FlankPhase == ERiverfrontFlankPhase::Crossing; }
    bool IsFlankSmokeWait() const { return bFlankTeamSplit && FlankPhase == ERiverfrontFlankPhase::SmokeWait; }
    bool HasFlankSmokeCover() const { return bFlankHasSmokeCover; }
    bool HasFlankCombinedBoost(double Now) const { return bFlankHasSmokeCover && (IsFlankCrossing() || Now < FlankMoveBoostUntil); }
    FVector2D GetFlankGoalPos() const { return FlankGoalPos; }
    FVector2D GetFlankSmokeTarget() const { return FlankSmokeTarget; }
    bool HasElevatedShooter() const;
    int32 CountAngleSeekingSoldiers() const;
    void ClearAttackPostureManeuver();
    void UpdateAttackPosture(double Now, float DeltaSeconds, ARiverfrontUnit* ThreatUnit);
    void LogPostureAudit(const TCHAR* StageLabel, FVector2D CoverCenter, FVector2D ToThreat, int32& OutPerchZOk, int32& OutNoFrontOk, int32& OutNoTreadmillOk) const;
    bool GetClimbingProgress(int32& OutPhase, double& OutProgress) const;
    FVector2D GetEffectiveTeamAnchor(ERiverfrontTeam Team) const;
    bool IsTeamCurrentlyMoving(ERiverfrontTeam Team) const;
    bool IsInCasualtyPerimeter() const { return bCasualtyPerimeterActive; }
    FVector2D GetCasualtyPerimeterCenter() const { return CasualtyPerimeterCenter; }
    bool ConsumePendingAutoCasualtySmoke(FVector2D& OutCenter);
    int32 GetAwaitingEvacCount() const;
    int32 GetEvacuatedCount() const;
    int32 GetCapturedCount() const;
    int32 GetUnrecoveredKIACount() const;
    bool HasUnrecoveredCasualties() const;
    double GetMostUrgentCasualtyTimeRemaining(double Now) const;
    double GetSoldierCasualtyTimeRemaining(int32 Index, double Now) const;
    void HoldCasualtyTimersDuringEvac(float DeltaSeconds);
    int32 FindFirstUnrecoveredCasualtyIndex() const;
    FVector2D GetSoldierDownWorldPos(int32 Index) const;
    bool IsSoldierAwaitingEvac(int32 Index) const { return Soldiers.IsValidIndex(Index) && Soldiers[Index].bStabilizedAwaitingEvac && !Soldiers[Index].bEvacuated && !Soldiers[Index].bCapturedByEnemy; }
    bool IsSoldierEvacuated(int32 Index) const { return Soldiers.IsValidIndex(Index) && Soldiers[Index].bEvacuated; }
    bool IsSoldierCaptured(int32 Index) const { return Soldiers.IsValidIndex(Index) && Soldiers[Index].bCapturedByEnemy; }
    bool IsSoldierBeingDragged(int32 Index) const { return Soldiers.IsValidIndex(Index) && Soldiers[Index].bBeingDraggedByEnemy; }
    bool IsSoldierDraggingBody(int32 Index) const { return Soldiers.IsValidIndex(Index) && Soldiers[Index].bDraggingEnemyBody; }
    void SetSoldierBeingDragged(int32 Index, bool bDragged, FVector2D NewWorldPos);
    void SetSoldierDraggingBody(int32 Index, bool bDragging, FVector2D MovePos, double FacingYaw);
    void MarkSoldierCaptured(int32 Index, double Now);
    int32 EvacuateCasualties(double Now);
    void TriggerAutonomousCasualtyDrill(FVector2D CasualtyPos, double Now);
    void ClearCasualtyPerimeterIfResolved();
    double GetNextAutoSOPCheckAt() const { return NextAutoSOPCheckAt; }
    void SetNextAutoSOPCheckAt(double NextAt) { NextAutoSOPCheckAt = NextAt; }
    bool OrderCasevac(ARiverfrontUnit& CasualtySquad);
    bool IsOnCasevacMission() const { return CasevacTargetSquad.IsValid() || bCasevacReturning; }
    ARiverfrontUnit* GetCasevacTargetSquad() const { return CasevacTargetSquad.Get(); }
    bool OrderQRFRescue(ARiverfrontUnit& CasualtySquad);
    ARiverfrontUnit* GetQRFTargetSquad() const { return QRFTargetSquad.Get(); }
    void SetAIControlledAsset(bool bInAI) { bAIControlledAsset = bInAI; }
    bool IsAIControlledAsset() const { return bAIControlledAsset; }
    void SetDirectFlightWaypoint(FVector2D Waypoint);
    void SetApacheFlightProfile(double TargetAltM, double PitchBiasDeg = 0.0, bool bDamagedWobble = false,
        bool bSnapAltitude = false, double TargetSpeed = 20.5, double MaxYawRateDeg = 28.0, bool bArriveSoft = false);
    void SetApacheAimTarget(bool bEnable, FVector2D AimPos = FVector2D::ZeroVector);
    double GetApacheAltitude() const { return ApacheCurrentAltitude; }
    double GetApacheSpeed() const { return ApacheCurrentSpeed; }
    double GetApachePitchDeg() const { return SupportBodyPitch; }
    double GetApacheRollDeg() const { return SupportBodyRoll; }
    double GetApacheSideslipDeg() const;
    double GetTargetAngleOffNoseDeg(FVector2D TargetPos2D) const;
    FVector GetApacheWeaponLaunchPos(bool bHellfire, bool bStarboard) const;
    FVector GetApacheFlareDispenserPos(bool bStarboard) const;
    int32 GetApacheHellfireAmmo() const { return ApacheHellfireAmmo; }
    int32 GetApacheHydraAmmo() const { return ApacheHydraAmmo; }
    int32 GetApacheChainGunBursts() const { return ApacheChainGunBurstsRemaining; }
    bool IsApacheOutOfAmmo() const { return ApacheHellfireAmmo <= 0 && ApacheHydraAmmo < 4 && ApacheChainGunBurstsRemaining <= 0; }
    bool CanFireApacheHellfire(double Now) const { return IsApache() && IsAlive() && ApacheHellfireAmmo > 0 && Now >= NextApacheHellfireAt && Now >= NextApacheWeaponAt; }
    bool CanFireApacheHydra(double Now) const { return IsApache() && IsAlive() && ApacheHydraAmmo >= 4 && Now >= NextApacheHydraAt && Now >= NextApacheWeaponAt; }
    bool CanFireApacheChainGun(double Now) const { return IsApache() && IsAlive() && Now >= NextApacheWeaponAt; }
    void ConsumeApacheHellfire(double Now) { ApacheHellfireAmmo = FMath::Max(0, ApacheHellfireAmmo - 1); NextApacheHellfireAt = Now + 4.8; NextApacheWeaponAt = Now + 2.0; }
    void ConsumeApacheHydra(int32 Count, double Now) { ApacheHydraAmmo = FMath::Max(0, ApacheHydraAmmo - Count); NextApacheHydraAt = Now + 5.8; NextApacheWeaponAt = Now + 2.2; }
    void ConsumeApacheChainGunBurst() { ApacheChainGunBurstsRemaining = FMath::Max(0, ApacheChainGunBurstsRemaining - 1); }
    bool NextApachePylonStarboard() { return ((ApachePylonToggle++) % 2) == 1; }
    ERiverfrontInjuryType GetSoldierInjuryType(int32 Index) const { return Soldiers.IsValidIndex(Index) ? Soldiers[Index].InjuryType : ERiverfrontInjuryType::None; }
    bool IsSoldierDown(int32 Index) const { return Soldiers.IsValidIndex(Index) && Soldiers[Index].IsDown(); }
    bool IsSoldierIncapacitated(int32 Index) const { return Soldiers.IsValidIndex(Index) && Soldiers[Index].IsIncapacitated(); }
    bool IsSoldierLimping(int32 Index) const { return Soldiers.IsValidIndex(Index) && Soldiers[Index].IsLimping(); }
    bool IsSoldierMedicBusy(int32 Index) const { return bRenderingAid && Index == AidMedicIndex; }
    bool IsSoldierInMelee(int32 Index) const { return Soldiers.IsValidIndex(Index) && Soldiers[Index].bInMelee; }
    bool IsSoldierVaulting(int32 Index) const { return Soldiers.IsValidIndex(Index) && Soldiers[Index].bVaulting; }
    bool IsSoldierOnElevatedWreck(int32 Index) const { return Soldiers.IsValidIndex(Index) && Soldiers[Index].bOnElevatedWreck; }
    void DebugMarkRecentlyFiringForProof(double Now) { RecordShot(Now); }
    void DebugSetFlankBurstForProof(double Until) { FlankPhase = ERiverfrontFlankPhase::FlankBurst; FlankBurstUntil = Until; }
    bool IsAnySoldierInMelee() const;
    bool HasFreeNonMeleeSoldiers() const;
    int32 FindSafeFireTargetSoldier(FVector2D ShooterPos, const ARiverfrontUnit& AttackerSquad) const;
    FVector2D GetSoldierWorldPos2D(int32 Index) const;
    double GetSoldierEyeOffsetM(int32 Index) const;
    bool IsSoldierProne(int32 Index) const;
    FVector GetSoldierSidearmMuzzleWorld(int32 Index) const;
    void StartSoldierMelee(int32 Index, ERiverfrontMeleeStyle Style, bool bOnBottom, bool bWinner,
        FVector2D FightPos, double FacingYaw, double Now, double Duration);
    void StartSoldierMeleeRescue(int32 Index, ERiverfrontMeleeRescueStyle RescueStyle,
        FVector2D RescuePos, double FacingYaw, double Now, double Duration, bool bTargetOnGround = true);
    void UpdateSoldierMeleeRescueTarget(int32 Index, FVector2D RescuePos, double FacingYaw,
        bool bExecuting, double Now, double ExecDuration, bool bTargetOnGround = true);
    void UpdateSoldierMeleeWinner(int32 Index, bool bWinner);
    void SetSoldierMeleeContact(int32 Index, bool bInContact) { if (Soldiers.IsValidIndex(Index)) Soldiers[Index].bMeleeContact = bInContact; }
    void EndSoldierMelee(int32 Index, bool bKillSoldier, FVector2D KnockDir, double Now);
    FVector SoldierWorldMarker(int32 Index) const;
    FVector FireVisual(int32 SoldierIndex, const ARiverfrontUnit& Target, double Now, bool bGrenade = false);
    FVector FireVisualAtPoint(int32 SoldierIndex, FVector2D TargetGround, double Now);
    FVector SpeakerPosition(int32 SoldierIndex) const;
    FVector SoldierDisplayPosition(int32 SoldierIndex) const;
    const TCHAR* SoldierWeaponName(int32 SoldierIndex) const;
    FIntVector CountCombatPoses() const;
    virtual void Tick(float DeltaSeconds) override;
    FVector MarkerPosition() const;
    const FString& GetCallsign() const { return Callsign; }
    bool IsAlive() const { return Combat.IsAlive(); }
    bool IsWiped() const
    {
        return !IsAlive() || (IsInfantry() && !Soldiers.ContainsByPredicate([](const FRiverfrontSoldierVisual& S)
        {
            return !S.IsDown() && !S.bEvacuated && !S.bCapturedByEnemy;
        }));
    }
    ERiverfrontSide GetSide() const { return Side; }
    ERiverfrontUnitType GetUnitType() const { return Type; }
    bool IsGarrisoned() const { return HouseFloor >= 0; }
    int32 GetHouseFloor() const { return HouseFloor; }
    void OccupyHouse(FVector2D Center, double Base, int32 Floor);
    void LeaveHouse(FVector2D Exit);
    bool WindowFaces(int32 Index, FVector2D Target) const;
    FVector2D GetGroundPosition() const { return GroundPosition; }
    const FRiverfrontCombatState& GetCombat() const { return Combat; }
    ARiverfrontUnit* GetAttackTarget() const { return AttackTarget; }
    bool IsAttackRouteBlocked() const { return bAttackRouteBlocked; }
    bool IsVehicle() const { return Type == ERiverfrontUnitType::Armor || IsHumvee() || IsTechnical() || IsAircraft(); }
    bool IsApache() const { return Type == ERiverfrontUnitType::Apache; }
    bool IsDShK() const { return Type == ERiverfrontUnitType::DShK; }
    bool IsAircraft() const { return IsBlackHawk() || IsApache(); }
    FVector CombatAimPoint() const;
    bool IsSniperTeam() const { return Type == ERiverfrontUnitType::SniperTeam; }
    bool IsTaskForceCommander() const { return Type == ERiverfrontUnitType::TaskForceCommander; }
    bool HasLivingSpotter() const;
    bool HasLivingSniperShooter() const;
    bool HasSpotterPickedUpSniperRifle() const { return bSpotterPickedUpSniperRifle; }
    bool IsSpotterCloseSupporting() const { return bSpotterCloseSupportActive && !bSpotterPickedUpSniperRifle; }
    bool IsSpotterRecoveringSniperRifle(double Now) const { return SniperRiflePickupStartedAt > -5.0 && !bSpotterPickedUpSniperRifle && Now < SniperRiflePickupDoneAt; }
    ERiverfrontSquadWeapon GetSoldierActiveWeapon(int32 Index) const;
    void SyncSniperTeamEquipment(double Now);
    void ApplySniperBiomeCamo();
    void RequestSoldierAim(int32 SoldierIndex, double UntilTime);
    void RequestSquadAim(double UntilTime, const FVector2D* TargetGround = nullptr);
    bool IsSoldierWeaponRaisedToFire(int32 SoldierIndex, double Now) const;
    bool HasAnySoldierWeaponRaised(double Now) const;
    bool IsInfantry() const { return Type == ERiverfrontUnitType::Infantry || Type == ERiverfrontUnitType::SniperTeam || Type == ERiverfrontUnitType::TaskForceCommander; }
    bool IsOpforInfantry() const { return IsInfantry() && Side == ERiverfrontSide::Opfor; }
    bool IsMortar() const { return Type == ERiverfrontUnitType::Mortar; }
    bool IsHumvee() const { return Type == ERiverfrontUnitType::Humvee; }
    bool IsBlackHawk() const { return Type == ERiverfrontUnitType::BlackHawk; }
    bool IsEmbarked() const { return bEmbarked; }
    ARiverfrontUnit* GetEmbarkedSquad() const { return EmbarkedSquad.Get(); }
    bool CanEmbark(const ARiverfrontUnit& Squad) const;
    bool OrderEmbark(ARiverfrontUnit& Squad);
    bool OrderUnload();
    bool AreDoorsOpen() const { return BlackHawkDoorSlide > 0.5; }
    void SetEmbarked(bool bInEmbarked, FVector2D DeployPosition = FVector2D::ZeroVector);
    void ClampToBounds(const FBox2D& Bounds);
    EMortarDeployState GetMortarDeployState() const { return MortarDeployState; }
    double GetMortarDeployProgress() const { return MortarDeployProgress; }
    double GetMortarTransitionRemainingSec() const;
    bool IsMortarDeployed() const { return MortarDeployState == EMortarDeployState::Deployed; }
    bool IsMortarPacked() const { return MortarDeployState == EMortarDeployState::Packed; }
    bool IsMortarReady(double Now) const { return IsMortarDeployed() && !IsMoving() && Now >= MortarReadyAt; }
    bool ToggleMortarDeploy(double Now, FString& OutNotice);
    void RecordMortarTubeShot(int32 TeamIndex, double Now);
    double GetMortarTubeLastFiredAt(int32 TubeIndex) const { return MortarTubeLastFiredAt[FMath::Clamp(TubeIndex, 0, 1)]; }
    FVector MortarLaunchPoint(int32 TeamIndex) const;
    bool IsMoving() const { return NextPoint < Path.Num() || bBoundingOverwatch; }
    bool IsBounding() const { return bBoundingOverwatch; }
    bool IsAdvancing() const { return bBoundingOverwatch ? bBoundTeamMoving : IsMoving(); }
    bool IsSplitBound() const { return IsBounding() && !IsPairedBound(); }
    ERiverfrontTeam GetBoundingTeam() const { return BoundingTeam; }
    ERiverfrontTeam GetCoveringTeam() const { return BoundingTeam == ERiverfrontTeam::Alpha ? ERiverfrontTeam::Bravo : ERiverfrontTeam::Alpha; }
    bool IsTeamMoving(ERiverfrontTeam Team) const { return bBoundingOverwatch ? (bBoundTeamMoving && (IsPairedBound() || Team == BoundingTeam)) : (NextPoint < Path.Num()); }
    FVector2D GetTeamAnchor(ERiverfrontTeam Team) const { return bBoundingOverwatch ? TeamAnchors[Team == ERiverfrontTeam::Alpha ? 0 : 1] : GroundPosition; }
    FVector TeamMarkerPosition(ERiverfrontTeam Team) const;
    FVector2D GetBoundDestination() const { return BoundFinalDestination; }
    void MarkCoverCue(double Now, ERiverfrontCoverType InCoverType, int32 MitigationPct)
    {
        CoverCueUntil = Now + 2.2;
        LastCoverType = InCoverType;
        LastCoverMitigationPct = MitigationPct;
    }
    bool IsInCoverCue(double Now) const { return Now < CoverCueUntil; }
    bool IsInCoverPosition(FVector2D ThreatPos) const;
    ERiverfrontCoverType GetLastCoverType() const { return LastCoverType; }
    int32 GetLastCoverMitigationPct() const { return LastCoverMitigationPct; }
    double GetCombatRange() const { return Combat.Range; }
    bool IsRecentlyFiring(double Now) const { return Now < SignatureUntil; }
    double ShotTime() const { return LastCombatShotAt; }
    void RecordShot(double Now);
    void ForgetUnseenTarget(ARiverfrontUnit* Target, bool bSeen);
    double Signature(double Now, bool bProtected) const;
    bool AllowsFire(double Now, double Metres) const;
    bool IsAmbushing(double Now) const { return Now >= AmbushAt; }
    void CycleDiscipline();
    const TCHAR* DisciplineLabel() const;
    float GetMorale() const { return Morale; }
    int32 GetActingLeader() const { return LastLeader; }
    bool HasNearbySupport() const { return bNearbySupport; }
    bool IsChangingCommand(double Now) const { return Now < SuccessionUntil; }
    int32 GetSoldierCount() const { return Soldiers.Num(); }
    const FRiverfrontSoldierSpec& GetSoldierSpec(int32 Index) const;
    ERiverfrontFireStance GetSoldierFireStance(int32 Index) const { return Soldiers.IsValidIndex(Index) ? Soldiers[Index].CombatFireStance : ERiverfrontFireStance::ShoulderedAim; }
    int32 GetTeamLeader(ERiverfrontTeam Team) const;
    ERiverfrontTeam GetNextAutomaticTeam() const { return NextAutomaticTeam; }
    double GetNextAutomaticBurstAt() const { return NextAutomaticBurstAt; }
    uint32 GetOrderRevision() const { return OrderRevision; }
    FVector2D GetDestination() const { return Path.IsEmpty() ? GroundPosition : Path.Last(); }
    void ApplyDistanceCullingAndLOD(float DistanceCm, const struct FRiverfrontAtmosphericFogConfig& FogConfig, double Now, bool bForceVisible = false);
    bool IsDistanceCulled() const { return bDistanceCulled; }
    bool AreFogShadowsDisabled() const { return bFogShadowsDisabled; }
    uint8 GetFogAnimLod() const { return FogAnimLod; }
    bool ShouldRunCosmeticAnimation(double Now);
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    bool PlanMove(FVector2D Destination);
    void StopMoving();
    void TickBoundingOverwatch(double Now, float DeltaSeconds);
    void TickInjuriesAndAid(double Now, float DeltaSeconds);
    bool SelectNextAidPair();
    int32 SelectHandGrenadeThrower(FVector2D TargetGround) const;
    bool BeginHandGrenadeWindup(FVector2D TargetGround, double Now, ERiverfrontThrowKind InThrowKind = ERiverfrontThrowKind::Frag);
    void CancelHandGrenadeOrder();
    bool BeginAT4Windup(FVector2D TargetGround, ARiverfrontUnit* TargetUnit, double Now);
    void CancelAT4Order();
    FVector2D SampleBoundRoute(double Distance) const;
    FVector2D SampleBoundTangent(double Distance) const;
    void PlanBoundLeg(FVector2D From, double Front, double Now);
    bool CanFireFrom(FVector2D From, const ARiverfrontUnit& Target) const;

    USceneComponent* Pivot(USceneComponent* Parent, FVector Location);
    UStaticMeshComponent* MeshPart(UStaticMesh* Geometry, UMaterialInterface* Material, const FTransform& Transform, USceneComponent* Parent);
    void Part(ERiverShape Shape, FName Material, FVector Location, FVector Size,
        FRotator Rotation = FRotator::ZeroRotator, USceneComponent* Parent = nullptr);
    void BuildSoldier(const FRiverfrontSoldierSpec& Spec, int32 Index);
    void BuildUSInfantryVisual(FRiverfrontSoldierVisual& Soldier, int32 Index);
    UPoseableMeshComponent* BuildSkinnedInfantryVisual(FRiverfrontSoldierVisual& Soldier, USkeletalMesh* Mesh, bool bOpfor);
    TConstArrayView<FRiverfrontSoldierSpec> GetSoldierRoster() const;
    void AnimateSquad(double Now, float DeltaSeconds, bool bMoving);
    void ResolveSoldierPersonalSpaceCollisions(float DeltaSeconds, const FQuat& Rotation, bool bMoving, bool bAlert, FVector2D WallOutNormal);
    void PoseSoldierArm(FRiverfrontSoldierVisual& Soldier, int32 Limb, const FRotator& RestPose, double GripBlend, double Prone);
    void BuildArmoredVehicle();
    void BuildHumvee();
    void BuildBlackHawk();
    void BuildMortar();
    void UpdateMortarDeploy(double Now, float DeltaSeconds);
    void UpdateMortarVisual(double Now);
    void AnimateVehicle(double Now, float DeltaSeconds);
    void AnimateHumvee(double Now, float DeltaSeconds, const FVector2D& Direction);
    double ComputeHumveeGunPitch(const ARiverfrontUnit& Target) const;
    void InitVehicleEngineAudio(const TCHAR* LowAssetPath, const TCHAR* HighAssetPath, USceneComponent* AttachParent);
    void UpdateVehicleEngineAudio(double SpeedNorm, double LongAccel, bool bEngineRunning, float DeltaSeconds);
    void AnimateBlackHawk(double Now, float DeltaSeconds, const FVector2D& Direction);
    void CompleteEmbark(ARiverfrontUnit& Squad, double Now);
    void CompleteUnload(double Now);
    void EmergencyDisembark();
    FVector FireBlackHawkVisual(const ARiverfrontUnit& Target, double Now);
    void BuildSupportUnit();
    void AnimateSupportUnit(double Now, float DeltaSeconds, const FVector2D& Direction);
    FVector FireSupportVisual(const ARiverfrontUnit& Target, double Now);
    void AimSupportWeapon(const ARiverfrontUnit& Target);
    void UpdateDShKCrew(double Kick);
    void SpawnSupportGunEffects(FVector Muzzle, double Now);
    void UpdateSupportGunEffects(double Now);
    void BuildTechnical();
    void AnimateTechnical(double Now, float DeltaSeconds, const FVector2D& Direction);
    FVector FireTechnicalVisual(const ARiverfrontUnit& Target, double Now);
    void ApplyTechnicalHit(int32 Damage, const ARiverfrontUnit* Source, ERiverfrontDamageClass DamageClass, double Now);
    void TriggerTechnicalCatastrophicBreakup(const ARiverfrontUnit* Source, double Now);
    void StampTechnicalBulletHoles(const ARiverfrontUnit* Source, int32 Count);
    void PoseTechnicalCrew(double Now, float DeltaSeconds, double SteerDeg, double Kick);
    void UpdateTechnicalFireEffects(double Now, float DeltaSeconds);

    UPROPERTY() TObjectPtr<USceneComponent> SupportBody;
    UPROPERTY() TObjectPtr<USceneComponent> SupportMainRotor;
    UPROPERTY() TObjectPtr<USceneComponent> SupportTailRotor;
    UPROPERTY() TObjectPtr<USceneComponent> SupportYaw;
    UPROPERTY() TObjectPtr<USceneComponent> SupportElevation;
    UPROPERTY() TObjectPtr<USceneComponent> SupportRecoil;
    UPROPERTY() TObjectPtr<UAudioComponent> ApacheRotorAudio;
    UPROPERTY() TObjectPtr<UAudioComponent> VehicleEngineLowAudio;
    UPROPERTY() TObjectPtr<UAudioComponent> VehicleEngineHighAudio;
    UPROPERTY() TObjectPtr<UPoseableMeshComponent> DShKGunner;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> DShKRounds;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> DShKLinks;
    UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> GunSmoke;
    UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> GunCases;
    UPROPERTY() TArray<TObjectPtr<class UMaterialInstanceDynamic>> GunSmokeMaterials;
    struct FSupportParticle
    {
        FVector Muzzle = FVector::ZeroVector;
        FVector Eject = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        double Born = -10.0;
    };
    TArray<FSupportParticle> SupportParticles;
    TArray<int32> GunnerBones;
    TArray<FQuat> GunnerBindRotations;
    FTransform GunnerRigRoot = FTransform::Identity;
    FVector SupportGunLocation = FVector::ZeroVector;
    double SupportPitch = 0.0;
    double SupportYawAngle = 0.0;
    double SupportFeed = 0.0;
    double SupportBodyPitch = 0.0;
    double SupportBodyRoll = 0.0;
    double SupportPrevYaw = 0.0;
    double SupportRotorAngle = 0.0;
    int32 NextSupportParticle = 0;
    bool bAIControlledAsset = false;
    bool bSpotterPickedUpSniperRifle = false;
    bool bSpotterCloseSupportActive = false;
    int8 AppliedSniperCamoBiome = -1;
    double SniperRiflePickupStartedAt = -10.0;
    double SniperRiflePickupDoneAt = -10.0;
    double SpotterCloseSupportUntil = -10.0;
    int32 ApacheHellfireAmmo = 4;
    int32 ApacheHydraAmmo = 16;
    int32 ApacheChainGunBurstsRemaining = 12;
    double NextApacheHellfireAt = 0.0;
    double NextApacheHydraAt = 0.0;
    double NextApacheWeaponAt = 0.0;
    int32 ApachePylonToggle = 0;
    double ApacheCurrentAltitude = 36.0;
    double ApacheTargetAltitude = 36.0;
    double ApacheCurrentSpeed = 21.5;
    double ApacheTargetSpeed = 21.5;
    double ApacheLongAccel = 0.0;
    double ApacheYawRateDeg = 0.0;
    double ApacheMaxYawRateDeg = 24.0;
    double ApacheClimbPitchBias = 0.0;
    bool bApacheDamagedWobble = false;
    bool bApacheArriveSoft = false;
    bool bApacheHasAimOverride = false;
    FVector2D ApacheAimOverridePos = FVector2D::ZeroVector;
    FVector2D ApacheVelocity2D = FVector2D::ZeroVector;
    FVector2D ApacheAccel2D = FVector2D::ZeroVector;
    double ApacheForwardSpeed = 0.0;
    double ApacheSideSpeed = 0.0;
    double ApacheForwardAccel = 0.0;
    double ApacheSideAccel = 0.0;
    bool bDistanceCulled = false;
    bool bFogShadowsDisabled = false;
    uint8 FogAnimLod = 0; // 0=full, 1=mid-fog half-rate, 2=deep-fog quarter-rate, 3=culled
    double NextFogAnimUpdateAt = 0.0;
    TArray<TWeakObjectPtr<class UPrimitiveComponent>> FogShadowDisabledPrims;

    UPROPERTY()
    TObjectPtr<ARiverfrontEnvironment> Environment;

    UPROPERTY()
    TObjectPtr<ARiverfrontUnit> AttackTarget;

    UPROPERTY()
    TObjectPtr<USceneComponent> Turret;

    UPROPERTY()
    TObjectPtr<USceneComponent> BarrelSlide;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> HumveeWheels;

    // Sprung Humvee hull/turret chassis pivot (pitches/rolls/heaves on spring-damper shocks over the unsprung wheel hubs)
    UPROPERTY()
    TObjectPtr<USceneComponent> HumveeChassis;

    // MK 19 elevation cradle (pitches the launcher up to the lob angle matching the 40 mm grenade arc)
    UPROPERTY()
    TObjectPtr<USceneComponent> HumveeGunMount;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> HumveeWheelPivots;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> HumveeStrutPivots;

    double HumveeCurrentSpeed = 0.0;
    double HumveeLongAccel = 0.0;
    double HumveeLatAccel = 0.0;
    double HumveeOdometer = 0.0;
    double HumveePitchCurrent = 0.0;
    double HumveePitchVel = 0.0;
    double HumveeRollCurrent = 0.0;
    double HumveeRollVel = 0.0;
    double HumveeHeaveCurrent = 0.0;
    double HumveeHeaveVel = 0.0;
    double HumveeSteerAngle = 0.0;
    double HumveeGunPitchDeg = 0.0;
    double HumveeGunPitchGoal = 0.0;
    double HumveeWheelTravel[4] = {0.0, 0.0, 0.0, 0.0};
    double HumveeWheelTravelVel[4] = {0.0, 0.0, 0.0, 0.0};

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> MortarStations;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> MortarBaseplateParts;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> MortarBipodParts;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> MortarTubeParts;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> MortarAmmoBoxParts;

    UPROPERTY()
    TObjectPtr<USceneComponent> BlackHawkBody;

    UPROPERTY()
    TObjectPtr<USceneComponent> BlackHawkMainRotor;

    UPROPERTY()
    TObjectPtr<USceneComponent> BlackHawkTailRotor;

    UPROPERTY()
    TObjectPtr<USceneComponent> BlackHawkPortDoor;

    UPROPERTY()
    TObjectPtr<USceneComponent> BlackHawkStarboardDoor;

    UPROPERTY()
    TObjectPtr<USceneComponent> BlackHawkPortMinigun;

    UPROPERTY()
    TObjectPtr<USceneComponent> BlackHawkStarboardMinigun;

    TWeakObjectPtr<ARiverfrontUnit> EmbarkedSquad;
    TWeakObjectPtr<ARiverfrontUnit> PendingBoardingSquad;
    bool bEmbarked = false;
    bool bBlackHawkPendingUnload = false;
    double BlackHawkAltitude = 6.5;
    double BlackHawkDoorSlide = 0.0;
    double BlackHawkDoorHoldUntil = 0.0;
    double BlackHawkMainRotorYaw = 0.0;
    double BlackHawkTailRotorAngle = 0.0;
    double BlackHawkPitch = 0.0;
    double BlackHawkPortGunYaw = 0.0;
    double BlackHawkStarboardGunYaw = 0.0;

    FRiverfrontCombatState Combat;
    TArray<FRiverfrontSoldierVisual> Soldiers;
    ERiverfrontSide Side = ERiverfrontSide::Allied;
    ERiverfrontTeam NextAutomaticTeam = ERiverfrontTeam::Alpha;
    double NextAutomaticBurstAt = 0.0;
    double LastFiredAt = -10.0;
    double AlertUntil = 0.0;
    double AimYaw = 0.0;
    double IdleSince = 0.0;
    bool bIdleSinceInitialized = false;
    int32 ActiveIdleRestSoldier = INDEX_NONE;
    double NextIdleRestAt = 0.0;
    double IdleRestEndAt = 0.0;
    double TurretAimYaw = 0.0;
    double NextAttackPlanAt = 0.0;
    bool bAttackRouteBlocked = false;
    bool bHasOrderedCoverFacing = false;
    bool bOrderedNaturalCover = false;
    FVector2D OrderedCoverFacingDir = FVector2D::ZeroVector;
    FVector2D CoverThreatHint = FVector2D::ZeroVector;
    FString Callsign;
    int32 HouseFloor = -1;
    double HouseFloorZ = 0;
    int RoofWatch = INDEX_NONE;
    FVector2D RoofIncoming = FVector2D::ZeroVector;
    double RoofReviewAt = 0;
    void UpdateRoofWatch(double Now);
    void StepAlongRoof(FRiverfrontSoldierVisual& Soldier, double Dt) const;
    FVector2D GroundPosition = FVector2D::ZeroVector;
    TArray<FVector2D> Path;
    TArray<FVector2D> QueuedWaypoints;
    bool bAttackMoveActive = false;
    FVector2D AttackMoveDestination = FVector2D::ZeroVector;
    int32 NextPoint = 0;
    uint32 OrderRevision = 0;
    ERiverfrontUnitType Type = ERiverfrontUnitType::Infantry;
    double HumveeWheelPitch = 0.0;
    double MortarReadyAt = 0.0;
    EMortarDeployState MortarDeployState = EMortarDeployState::Deployed;
    double MortarDeployProgress = 1.0;
    double MortarTubeLastFiredAt[2] = {-10.0, -10.0};
    bool bBoundingOverwatch = false;
    bool bBoundTeamMoving = false;
    ERiverfrontTeam BoundingTeam = ERiverfrontTeam::Bravo;
    FVector2D TeamAnchors[2] = {FVector2D::ZeroVector, FVector2D::ZeroVector};
    FVector2D BoundFinalDestination = FVector2D::ZeroVector;
    FVector2D BoundTeamTarget = FVector2D::ZeroVector;
    TArray<FVector2D> BoundRoute;
    double BoundRouteLength = 0.0;
    double BoundRouteProgress = 0.0;
    double BoundSettleUntil = 0.0;
    TWeakObjectPtr<ARiverfrontUnit> BoundPartner;
    TArray<FVector2D> BoundLeg;
    int32 BoundLegPoint = 0;
    bool bBoundTurn = false;
    bool bForcedBound = false;
    bool bBoundWaiting = false;
    bool bBoundRetreat = false;
    bool bBoundWithdrawal = false;
    double BoundThreatUntil = -1;
    FVector2D BoundThreat = FVector2D::ZeroVector;
    double CoverCueUntil = -10.0;
    ERiverfrontCoverType LastCoverType = static_cast<ERiverfrontCoverType>(0);
    int32 LastCoverMitigationPct = 50;
    double SignatureUntil = -100;
    double LastCombatShotAt = -100;
    double AmbushAt = TNumericLimits<double>::Max();
    double ReturnUntil = -100;
    double ReactAt = -100;
    void UpdateMorale(double Now, float DeltaSeconds);
    bool bNearbySupport = false;
    double NextSupportCheck = 0;
    double RegroupAt = 0;
    float Morale = 1;
    int32 LastLeader = INDEX_NONE;
    double SuccessionUntil = -100;
    ERiverfrontDiscipline Discipline = ERiverfrontDiscipline::Free;
    double DefeatedAt = -10.0;
    bool bRenderingAid = false;
    int32 AidMedicIndex = INDEX_NONE;
    int32 AidPatientIndex = INDEX_NONE;
    double AidProgress = 0.0;
    bool bAidMedicArrived = false;
    ERiverfrontCommanderIntent CommanderIntent = ERiverfrontCommanderIntent::Advance;
    ERiverfrontAttackPosture AttackPosture = ERiverfrontAttackPosture::Tactical;
    TOptional<ERiverfrontAttackPosture> PendingArrivalPosture;
    ERiverfrontFlankPhase FlankPhase = ERiverfrontFlankPhase::None;
    bool bFlankTeamSplit = false;
    FVector2D FlankGoalPos = FVector2D::ZeroVector;
    FVector2D FlankGoalFacing = FVector2D(1.0, 0.0);
    FVector2D FlankSmokeTarget = FVector2D::ZeroVector;
    TArray<FVector2D> FlankRoute;
    int32 FlankRouteIndex = 0;
    bool bFlankHasSmokeCover = false;
    double FlankDashStartAt = 0.0;
    double FlankMoveBoostUntil = 0.0;
    double FlankBurstUntil = 0.0;
    double FlankBurstNextVolleyAt = 0.0;
    double FireAndManeuverCooldownUntil = 0.0;
    double NextPostureEvalAt = 0.0;
    double LastThreatSeenAt = -100.0;
    TWeakObjectPtr<ARiverfrontUnit> FlankTargetUnit;
    bool bCasualtyPerimeterActive = false;
    FVector2D CasualtyPerimeterCenter = FVector2D::ZeroVector;
    bool bPendingAutoCasualtySmoke = false;
    TArray<FRiverfrontHitVocalEvent> PendingHitVocalEvents;
    double NextAutoSOPCheckAt = 0.0;
    TWeakObjectPtr<ARiverfrontUnit> CasevacTargetSquad;
    FVector2D CasevacHomePos = FVector2D::ZeroVector;
    FVector2D CasevacLZ = FVector2D::ZeroVector;
    bool bCasevacReturning = false;
    double CasevacLoadStartAt = -10.0;
    TWeakObjectPtr<ARiverfrontUnit> QRFTargetSquad;

    // Tactical hand grenade (M67 / RGD-5) & M18 smoke grenade state & throw-animation interface (consumed by RiverfrontSquad.cpp)
    int32 HandGrenadeCount = 0;
    double NextHandGrenadeAt = 0.0;
    int32 SmokeGrenadeCount = 0;
    double NextSmokeGrenadeAt = 0.0;
    double NextAIFragCheckAt = 0.0;
    double SuppressionStartedAt = -100.0;
    float SuppressionPressure = 0.0f;
    double PressureDecayAt = -100.0;
    double M203TargetLockUntil = 0.0;
    TWeakObjectPtr<const ARiverfrontUnit> LastM203Target;
    double NextSquadM203At = -10.0;
    TWeakObjectPtr<ARiverfrontUnit> AutoEngagementTarget;
    double AutoTargetHoldUntil = -10.0;
    TWeakObjectPtr<const ARiverfrontUnit> LastHumveeTarget;
    double HumveeTargetAcquireUntil = -10.0;
    double TaskForceEscortSpeedCapMps = -1.0; // <0 = uncapped, >=0 = max m/s while escorting Task Force foot squads
    FVector2D OrderedHoldAnchor = FVector2D::ZeroVector;
    bool bHasOrderedHoldAnchor = false;
    double NextLocalLosShiftAt = -10.0;
    double NextAutoPullbackAt = -10.0;
    FRiverfrontTacticalConstraints Constraints;
    ERiverfrontOpforPosture OpforPosture = ERiverfrontOpforPosture::Patrol;
    FVector2D PatrolHome = FVector2D::ZeroVector;
    TArray<FVector2D> PatrolWaypoints;
    int32 PatrolWaypointIndex = 0;
    double PatrolWaitUntil = 0.0;
    double NextAITickAt = 0.0;
    double PostureChangedAt = -10.0;
    double LastDamagedAt = -100.0;
    FVector2D AIManeuverGoal = FVector2D::ZeroVector;
    int32 FlankSideSign = 0;
    double AssaultSmokeChargeAt = -1.0;
    FVector2D AssaultSmokeTarget = FVector2D::ZeroVector;
    bool bPatrolInitialized = false;
    bool bPendingHandGrenadeOrder = false;
    ERiverfrontThrowKind PendingThrowKind = ERiverfrontThrowKind::Frag;
    ERiverfrontThrowKind ActiveThrowKind = ERiverfrontThrowKind::Frag;
    FVector2D PendingHandGrenadeTarget = FVector2D::ZeroVector;
    int32 HandGrenadeThrowerIndex = INDEX_NONE;
    double HandGrenadeWindupStart = -10.0;
    double HandGrenadeReleaseAt = -10.0;
    double HandGrenadeFollowThroughEnd = -10.0;
    FVector2D HandGrenadeTargetWorld = FVector2D::ZeroVector;
    bool bHandGrenadeReleased = false;
    double SuppressedUntil = -10.0;
    double PinnedUntil = -10.0;
    bool bSuppressingFire = false;
    TOptional<double> SuppressHouseZ;
    FVector2D SuppressTargetGround = FVector2D::ZeroVector;
    TWeakObjectPtr<ARiverfrontUnit> SuppressTargetUnit;
    // Reported contacts can end fire on a wipe without providing live aim coordinates.
    TWeakObjectPtr<const ARiverfrontUnit> SuppressContact;
    FRiverfrontSuppressionPattern SuppressPattern;
    double InfantryVolleyInterval(double Now, bool bClose) const;
    bool bAutoReportFire = false;
    double SuppressUntil = -10.0;
    void RecordSmallArmsShot(int32 Index, double Now);
    double SuppressReloadUntil = -10.0;
    double SuppressCooldownUntil = -10.0;
    double SuppressNextTickAt = -10.0;
    double NextWallLullTransitionAt = -10.0;
    bool bDiggingFoxhole = false;
    double FoxholeFinishAt = -10.0;
    bool bPendingBuildingBoundSupport = false;
    FVector2D BuildingBoundSmokeTarget = FVector2D::ZeroVector;
    FVector2D BuildingBoundSuppressTarget = FVector2D::ZeroVector;

    // M136 AT4 disposable 84 mm recoilless launcher state (carried diagonally on back by SoldierIndex 3)
    int32 AT4Count = 0;
    bool bPendingAT4Order = false;
    FVector2D PendingAT4Target = FVector2D::ZeroVector;
    TWeakObjectPtr<ARiverfrontUnit> PendingAT4TargetUnit;
    int32 AT4ShooterIndex = INDEX_NONE;
    double AT4WindupStart = -10.0;
    double AT4FireAt = -10.0;
    double AT4FollowThroughEnd = -10.0;
    TOptional<double> AT4HouseZ;
    FVector2D AT4TargetWorld = FVector2D::ZeroVector;
    TWeakObjectPtr<ARiverfrontUnit> AT4TargetUnit;
    bool bAT4Fired = false;
    bool bAT4TubeDropped = false;
    double LastAT4BackblastAt = -10.0;

    // Taliban Technical (Toyota Hilux + bed DShK + Driver/Gunner + modular damage & catastrophic breakup)
    UPROPERTY() TObjectPtr<USceneComponent> TechnicalChassis;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> TechnicalBodyMesh;
    UPROPERTY() TObjectPtr<USceneComponent> TechnicalHoodPivot;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> TechnicalHoodMesh;
    UPROPERTY() TObjectPtr<USceneComponent> TechnicalDoorLPivot;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> TechnicalDoorLMesh;
    UPROPERTY() TObjectPtr<USceneComponent> TechnicalDoorRPivot;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> TechnicalDoorRMesh;
    UPROPERTY() TObjectPtr<USceneComponent> TechnicalTailgatePivot;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> TechnicalTailgateMesh;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> TechnicalGlassIntactMesh;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> TechnicalGlassBrokenMesh;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> TechnicalWheelPivots;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> TechnicalWheelSpinners;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> TechnicalWheelMeshes;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> TechnicalStrutPivots;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> TechnicalStrutMeshes;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> TechnicalBulletHoles;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> TechnicalBulletRims;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> TechnicalFireMeshes;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> TechnicalFireMids;
    UPROPERTY() TObjectPtr<UPointLightComponent> TechnicalFireLight;

    struct FTechnicalPuff
    {
        FVector WorldPos = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        FLinearColor Tint = FLinearColor::White;
        double Age = 10.0;
        double Life = 1.0;
        double StartScale = 0.5;
        double EndScale = 1.6;
        double Roll = 0.0;
        double RollSpeed = 20.0;
        float PeakOpacity = 0.55f;
        bool bFlame = false;
        bool bActive = false;
    };
    struct FTechnicalRagdoll
    {
        bool bActive = false;
        bool bResting = false;
        FVector WorldPos = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        FRotator WorldRot = FRotator::ZeroRotator;
        FRotator AngularVel = FRotator::ZeroRotator;
        int32 BounceCount = 0;
        double LaunchedAt = -10.0;
        double Seed = 0.0;
    };

    FRiverfrontTechnicalDamage TechnicalDamage;
    FRiverfrontSoldierVisual TechnicalCrew[2]; // 0 = Driver, 1 = Gunner
    FTechnicalRagdoll TechnicalRagdoll[2];
    TArray<FTechnicalPuff> TechnicalPuffs;
    int32 NextTechnicalPuff = 0;
    double NextTechnicalSteamAt = 0.0;
    double NextTechnicalFireAt = 0.0;
    double TechnicalWheelPitch = 0.0;
    double TechnicalSteerAngle = 0.0;
    double TechnicalRollCurrent = 0.0;
    double TechnicalPitchCurrent = 0.0;
    double TechnicalDropCurrent = 0.0;
    double TechnicalHoodAngle = 0.0;
    double TechnicalCurrentSpeed = 0.0;
    double TechnicalLongAccel = 0.0;
    double TechnicalLatAccel = 0.0;
    double TechnicalPitchVel = 0.0;
    double TechnicalRollVel = 0.0;
    double TechnicalHeaveCurrent = 0.0;
    double TechnicalHeaveVel = 0.0;
    double TechnicalOdometer = 0.0;
    double TechnicalWheelTravel[4] = {0.0, 0.0, 0.0, 0.0};
    double TechnicalWheelTravelVel[4] = {0.0, 0.0, 0.0, 0.0};
};
