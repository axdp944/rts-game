#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontGrid.h"
#include "RiverfrontUnit.h"
#include "RiverfrontWeaponEffects.h"
#include "RiverfrontVisibility.h"
#include "RiverfrontGame.generated.h"

class ACameraActor;
class ARiverfrontBulletPuffSystem;
class ARiverfrontEnvironment;
class ARiverfrontUnit;
class FSocket;
class USoundAttenuation;
class USoundBase;
class UTexture2D;

enum class ERiverfrontMortarFireKind : uint8 { Unit, TargetedArea, AreaFire };
enum class EMortarRadioEvent : uint8
{
    ObsID, FdcID,
    ObsGrid, FdcGrid,
    ObsDesc, FdcDesc,
    FdcMTO, ObsMTO,
    FdcShot, ObsShot,
    FdcSplash, ObsSplash,
    ObsAdjust, FdcAdjust,
    ObsEOM, FdcEOM,
    Cancel,
    RedlegCopyHE,
    SteelRainCopyHE,
    RedlegFFE,
    SteelRainFFE,
    RedlegAdjust,
    SteelRainAdjust,
    CannotComply
};
enum class EMortarMissionPhase : uint8
{
    Idle,
    CallForFire,
    Spotting,
    AwaitingAdjustment,
    AdjustingFFE,
    FireForEffect,
    AwaitingImpact
};
inline constexpr double RiverfrontMortarMinRange = 30.0;
inline constexpr double RiverfrontMortarMaxRange = 1000.0;
inline constexpr double RiverfrontMortarEffectRadius = 6.5;
inline constexpr double RiverfrontMortarTargetedDispersion = 7.0;
inline constexpr double RiverfrontMortarAreaDispersion = 14.0;
inline constexpr double RiverfrontMortarTubeBaseInterval = 6.0;
inline constexpr double RiverfrontMortarTubeJitter = 2.0;
inline constexpr double RiverfrontMortarTubeMinInterval = 4.0;
inline constexpr double RiverfrontMortarMinTubeStagger = 1.35;
inline constexpr int32 RiverfrontMortarSpottingRounds = 2;
inline constexpr int32 RiverfrontMortarTargetedRounds = 6; // 2 spotting + 4 FFE (2/tube)
inline constexpr int32 RiverfrontMortarAreaRounds = 8;     // 2 spotting + 6 FFE (3/tube)
inline constexpr int32 RiverfrontMortarDefaultAmmo = 36;
inline constexpr int32 RiverfrontMortarDialogueCount = 10;

// Off-map 155mm Heavy Artillery ("Steel Rain"): voice / AI activated, streamlined fast CFF protocol,
// 2 spotting rounds -> AwaitingAdjustment (FFE or OT Left/Right/Add/Drop in 100s) -> 6-round Barrage 1 -> 6-round Barrage 2.
enum class EOffMapArtyPhase : uint8
{
    Idle,
    CallForFire,
    Spotting,
    AwaitingAdjustment,
    AdjustingBarrage1,
    Barrage1,
    InterBarragePause,
    Barrage2,
    AwaitingImpact
};
inline constexpr int32 RiverfrontOffMapArtySpottingRounds = 2;
inline constexpr int32 RiverfrontOffMapArtyBarrageRounds = 6;
inline constexpr int32 RiverfrontOffMapArtyTotalBarrages = 2;
inline constexpr double RiverfrontOffMapArtyEffectRadius = 14.5;         // >2.2x light mortar lethal radius
inline constexpr double RiverfrontOffMapArtyHeavySuppressRadius = 24.0;
inline constexpr double RiverfrontOffMapArtyAreaSuppressRadius = 34.0;
inline constexpr double RiverfrontOffMapArtyDispersion = 19.0;           // Wide 155mm battery sheaf
inline constexpr int32 RiverfrontOffMapArtyRoundDamage = 88;             // Devastating 155mm HE blast
inline constexpr double RiverfrontOffMapArtyCooldownSec = 45.0;          // Rearm/fire-mission cooldown after EOM
inline constexpr double RiverfrontOffMapArtyInterBarragePauseSec = 5.0;  // Correction window between Barrage 1 & 2

struct FRiverfrontOffMapArtyMission
{
    EOffMapArtyPhase Phase = EOffMapArtyPhase::Idle;
    TWeakObjectPtr<ARiverfrontUnit> ObserverUnit;
    FVector2D ObserverOrigin = FVector2D::ZeroVector;
    FVector2D ReferencePoint = FVector2D::ZeroVector; // Exact 4-digit square center or 6-digit minor mark
    FVector2D ActivePoint = FVector2D::ZeroVector;
    FVector2D PendingCorrectionPoint = FVector2D::ZeroVector;
    FString RequesterLabel;
    FString CorrectionRequester;
    FString AmmoType = TEXT("HE");
    int32 InitialPrecisionM = 50;
    double NextShotAt = 0.0;
    double FirstSalvoImpactAt = 0.0;
    double PhaseResumeAt = 0.0;
    double CooldownUntil = -100.0;
    int32 DialogueIndex = 0;
    int32 SpottingRemaining = 0;
    int32 SpottingImpacted = 0;
    int32 BarrageIndex = 0; // 0 = spotting, 1 = barrage 1, 2 = barrage 2
    int32 BarrageRoundsRemaining = 0;
    uint32 Id = 0;
    bool bHasPendingCorrection = false;
    bool bShotAnnounced = false;
    bool bSplashAnnounced = false;
    bool bBarrage1CompleteNotified = false;
    bool bFromAutonomy = false;

    bool bIsActive() const { return Phase != EOffMapArtyPhase::Idle; }
    bool IsAwaitingAdjustment() const { return Phase == EOffMapArtyPhase::AwaitingAdjustment; }
    bool CanAcceptCorrection() const
    {
        return Phase == EOffMapArtyPhase::CallForFire
            || Phase == EOffMapArtyPhase::Spotting
            || Phase == EOffMapArtyPhase::AwaitingAdjustment
            || Phase == EOffMapArtyPhase::AdjustingBarrage1
            || Phase == EOffMapArtyPhase::Barrage1
            || Phase == EOffMapArtyPhase::InterBarragePause
            || (Phase == EOffMapArtyPhase::Barrage2 && BarrageRoundsRemaining > 0);
    }
};

inline double ComputeNextMortarTubeFireTime(double Now, double OtherTubeNextAt, double RandomUnit01)
{
    const double ClampedU = FMath::Clamp(RandomUnit01, 0.0, 1.0);
    const double RawDelay = RiverfrontMortarTubeBaseInterval + (ClampedU * 2.0 - 1.0) * RiverfrontMortarTubeJitter;
    const double Delay = FMath::Max(RiverfrontMortarTubeMinInterval, RawDelay);
    double NextAt = Now + Delay;
    if (OtherTubeNextAt > Now && FMath::Abs(NextAt - OtherTubeNextAt) < RiverfrontMortarMinTubeStagger)
    {
        NextAt = FMath::Max(Now + RiverfrontMortarTubeMinInterval, OtherTubeNextAt + RiverfrontMortarMinTubeStagger + 0.35);
    }
    return NextAt;
}

struct FRiverfrontMortarMission
{
    TWeakObjectPtr<ARiverfrontUnit> TargetUnit;
    TWeakObjectPtr<ARiverfrontUnit> ObserverUnit;
    FVector2D ObserverOrigin = FVector2D::ZeroVector;
    FVector2D ReferencePoint = FVector2D::ZeroVector;
    FVector2D Point = FVector2D::ZeroVector;
    FString AmmoType = TEXT("HE");
    int32 InitialPrecisionM = 50;
    ERiverfrontMortarFireKind FireKind = ERiverfrontMortarFireKind::AreaFire;
    EMortarMissionPhase Phase = EMortarMissionPhase::Idle;
    double DispersionRadius = RiverfrontMortarAreaDispersion;
    double TubeNextFireAt[2] = {0.0, 0.0};
    double LastAnyTubeFiredAt = -10.0;
    double AdjustmentImpactAt = 0.0;
    double FirstFFEImpactAt = 0.0;
    int32 DialogueIndex = 0;
    int32 SpottingRemaining = 0;
    int32 SpottingImpacted = 0;
    int32 RoundsRemaining = 0;
    int32 RoundsTotal = 0;
    int32 RoundsFired = 0;
    uint32 Id = 0;
    double AwaitingAdjustDeadline = 0.0;
    bool bAdjustShotAnnounced = false;
    bool bAdjustSplashAnnounced = false;
    bool bFFEShotAnnounced = false;
    bool bFFESplashAnnounced = false;
    bool bFromAutonomy = false;

    bool IsAwaitingAdjustment() const { return Phase == EMortarMissionPhase::AwaitingAdjustment; }
};

struct FRiverfrontQueuedRadio
{
    int32 TakeIndex;
    double At;
    double Duration;
    bool bRedlegCallsign = false;
};

struct FRiverfrontVoiceMarker
{
    FVector2D WorldPos = FVector2D::ZeroVector;
    FBox2D CellBounds = FBox2D(ForceInit);
    FString GridLabel;
    FString Callsign;
    FString IntentLabel;
    int32 PrecisionM = 50;
    double CreatedAt = 0.0;
    double ExpiresAt = 0.0;
};

struct FRiverfrontRadioLogEntry
{
    FString Channel; // e.g. "DELTA 1" or empty for CMD NET
    FString Speaker; // e.g. "DELTA 1 -> ALPHA 1" or "ALPHA 1"
    FString Caption;
    FString NetTag;  // "CMD" or "TF"
    double ExpiresAt = 0.0;
    bool bUrgent = false;
};

struct FRiverfrontTaskForce
{
    int32 Slot = 0; // 1..9 Ctrl+Slot binding
    FString Callsign;
    FString MissionSummary;
    FVector2D MissionAnchor = FVector2D::ZeroVector;
    bool bHasMission = false;
    bool bCustomNamed = false;
    double NextCommanderEvalAt = 0.0;
    double LastSupportThreatAt = -100.0;
    double LastContactReportAt = -100.0;
    int32 CommanderEvalCount = 0;
    TSet<TWeakObjectPtr<const ARiverfrontUnit>> ReportedContacts;
    TArray<TWeakObjectPtr<ARiverfrontUnit>> Members;
};

struct FRiverfrontShipment
{
    double TotalTravelTime = 32.0;
    double TimeRemaining = TotalTravelTime;
    int32 AvailableAmmo = 18;
    int32 CargoAmmo = 20;
    bool bDelivered = false;

    bool Advance(double Seconds);
};

struct FRiverfrontPendingShot
{
    TWeakObjectPtr<ARiverfrontUnit> Attacker;
    TWeakObjectPtr<ARiverfrontUnit> Target;
    double At;
    uint32 OrderRevision;
    int32 SoldierIndex;
    int32 AudioVariation = 0; // INDEX_NONE marks a visual pulse within an ongoing burst.
    bool bSuppressive = false;
    FVector2D SuppressGround = FVector2D::ZeroVector;
};

struct FRiverfrontPendingBulletImpact
{
    FVector ImpactPosCm = FVector::ZeroVector;
    FVector SurfaceNormal = FVector::UpVector;
    ERiverfrontImpactSurface Surface = ERiverfrontImpactSurface::Dirt;
    double ArrivesAt = 0.0;
    bool bCanPockmark = false;
    TWeakObjectPtr<ARiverfrontUnit> SuppressionSource;
    FVector2D Origin = FVector2D::ZeroVector;
    bool bAutomatic = false;
};

struct FRiverfrontPendingGrenade
{
    TWeakObjectPtr<ARiverfrontUnit> Attacker;
    TWeakObjectPtr<ARiverfrontUnit> Target;
    FVector Impact;
    double ArrivesAt;
    int32 Damage;
    ERiverfrontShotKind Kind = ERiverfrontShotKind::Grenade;
    uint32 MortarMissionId = 0;
    double LandedAt = 0.0;
    bool bBounceCuePlayed = false;
    bool bBlockedByCover = false;
    FVector2D ThrowDir = FVector2D(1.0, 0.0);
};

struct FRiverfrontMeleeDuel
{
    TWeakObjectPtr<ARiverfrontUnit> UnitA;
    int32 SoldierA = INDEX_NONE;
    TWeakObjectPtr<ARiverfrontUnit> UnitB;
    int32 SoldierB = INDEX_NONE;
    TWeakObjectPtr<ARiverfrontUnit> RescuerUnit;
    int32 RescuerSoldier = INDEX_NONE;
    ERiverfrontMeleeStyle Style = ERiverfrontMeleeStyle::KnifeSlash;
    ERiverfrontMeleeRescueStyle RescueStyle = ERiverfrontMeleeRescueStyle::None;
    bool bAOnBottom = false;
    bool bAWins = true;
    bool bMidBarkPlayed = false;
    bool bRescueImpactPlayed = false;
    bool bRescuerArrived = false;
    bool bAttackerKilledByRescue = false;
    bool bVictimReleased = false;
    bool bSecondPistolShotPlayed = false;
    FVector2D CenterPos = FVector2D::ZeroVector;
    double StartAt = 0.0;
    double EndAt = 0.0;
    double RescueStartAt = 0.0;
    double RescueExecStartAt = -10.0;
};

struct FRiverfrontMeleeBark
{
    FVector WorldPos = FVector::ZeroVector;
    FString Text;
    FLinearColor Color = FLinearColor::White;
    double CreatedAt = 0.0;
    double ExpiresAt = 0.0;
};

struct FRiverfrontBodyCapture
{
    TWeakObjectPtr<ARiverfrontUnit> OpforUnit;
    int32 OpforSoldier = INDEX_NONE;
    TWeakObjectPtr<ARiverfrontUnit> VictimUnit;
    int32 VictimSoldier = INDEX_NONE;
    FVector2D OriginPos = FVector2D::ZeroVector;
    FVector2D ExtractDest = FVector2D::ZeroVector;
    double StartedAt = 0.0;
};

enum class ERiverfrontCASPhase : uint8 { Inactive, Ingress, OrbitEngage, Egress };
enum class ERiverfrontApachePassPhase : uint8 { HighApproach, DiveAttack, PullUpBreak, SwingAround };
enum class ERiverfrontApacheAttackStyle : uint8 { DivingFire, RunningFire, StandoffHoverPop };
enum class ERiverfrontQRFPhase : uint8 { Inactive, Ingress, EngageRelieve, Egress };
enum class EApacheRadioEvent : uint8
{
    OnStation,
    TargetsSpotted,
    Technical,
    Infantry,
    Armor,
    HitStabilizers,
    HitHydraulics,
    OutOfAmmo,
    LowFuel,
    KillboxClear,
    Count
};

struct FRiverfrontQueuedApacheRadio
{
    EApacheRadioEvent Event = EApacheRadioEvent::OnStation;
    double At = 0.0;
    double Duration = 1.8;
};

struct FRiverfrontPendingApacheFlare
{
    TWeakObjectPtr<ARiverfrontUnit> Apache;
    bool bStarboard = false;
    double FireAt = 0.0;
};

struct FRiverfrontCASMission
{
    ERiverfrontCASPhase Phase = ERiverfrontCASPhase::Inactive;
    ERiverfrontApachePassPhase PassPhase = ERiverfrontApachePassPhase::HighApproach;
    ERiverfrontApacheAttackStyle AttackStyle = ERiverfrontApacheAttackStyle::DivingFire;
    TWeakObjectPtr<ARiverfrontUnit> Apache;
    TWeakObjectPtr<ARiverfrontUnit> JTACSquad;
    TWeakObjectPtr<ARiverfrontUnit> CurrentPassTarget;
    TWeakObjectPtr<ARiverfrontUnit> LastAnnouncedTarget;
    FVector2D ZoneCenter = FVector2D::ZeroVector;
    FVector2D PassAttackDir = FVector2D(1.0, 0.0);
    FVector2D PullUpGoal = FVector2D::ZeroVector;
    FVector2D RepositionMidPt = FVector2D::ZeroVector;
    FVector2D NextAttackIP = FVector2D::ZeroVector;
    bool bPassedRepositionMid = false;
    double ZoneRadius = 26.0; // 52 m tactical radius Killbox
    double OrbitAngleRad = 0.0;
    double OrbitDir = 1.0;
    double BreakTurnSign = 1.0;
    double LastAttackBearingRad = PI;
    double PassHoverStrafeSign = 1.0;
    double PassCruiseAltM = 36.0;
    double PassFloorAltM = 21.5;
    double StartedAt = -100.0;
    double PassPhaseStartedAt = -100.0;
    double OnStationUntil = -100.0;
    double ZoneClearSince = -100.0;
    double CooldownUntil = -100.0;
    double LastFlightTelemetryAt = -100.0;
    int32 PassCount = 0;
    int32 PassWeaponsFired = 0;
    bool bOnStationRadioSent = false;
    bool bSpottedRadioSent = false;
    FVector2D EgressPoint = FVector2D::ZeroVector;
    bool bIsActive() const { return Phase != ERiverfrontCASPhase::Inactive; }
};

struct FRiverfrontQRFMission
{
    ERiverfrontQRFPhase Phase = ERiverfrontQRFPhase::Inactive;
    TArray<TWeakObjectPtr<ARiverfrontUnit>> Vehicles;
    TWeakObjectPtr<ARiverfrontUnit> TargetSquad;
    FVector2D RallyCenter = FVector2D::ZeroVector;
    FVector2D EgressPoint = FVector2D::ZeroVector;
    double StartedAt = -100.0;
    double OnStationUntil = -100.0;
    double NextRepositionAt = -100.0;
    double AreaClearSince = -100.0;
    double CooldownUntil = -100.0;
    int32 ManeuverIndex = 0;
    bool bIsActive() const { return Phase != ERiverfrontQRFPhase::Inactive; }
};

struct FRiverfrontPendingApacheRocket
{
    TWeakObjectPtr<ARiverfrontUnit> Apache;
    TWeakObjectPtr<ARiverfrontUnit> Target;
    FVector2D AimCenter = FVector2D::ZeroVector;
    double FireAt = 0.0;
};

enum class ERiverfrontSquadVoiceMood : uint8
{
    HealthyOnly,   // Only when 0 casualties, not suppressed, and not recently damaged
    General,       // Any active firefight
    UnderPressure  // Prioritized when taking casualties, suppressed, or recently damaged
};

UCLASS()
class ARiverfrontController : public APlayerController
{
    GENERATED_BODY()

public:
    ARiverfrontController();
    void SetUpRiverfront(ARiverfrontEnvironment* InEnvironment);
    void SetUpBoardMenu();
    bool IsBoardMenuOpen() const { return bBoardMenu; }
    int32 HoveredBoardMenuIndex() const;
    bool IsBoardMenuExitHovered() const;
    const ARiverfrontEnvironment* GetEnvironment() const { return Environment; }
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    const TArray<TObjectPtr<ARiverfrontUnit>>& GetUnits() const { return Units; }
    const ARiverfrontUnit* GetSelected() const { return Selected; }
    const TArray<TObjectPtr<ARiverfrontUnit>>& GetSelectedUnits() const { return SelectedUnits; }
    bool IsUnitSelected(const ARiverfrontUnit* Unit) const;
    bool IsDragBoxActive(FVector2D& OutMin, FVector2D& OutMax) const;
    const TArray<FRiverfrontShotEffect>& GetShotEffects() const { return ShotEffects; }
    const TArray<FRiverfrontPendingGrenade>& GetPendingGrenades() const { return PendingGrenades; }
    const TArray<FRiverfrontMeleeDuel>& GetActiveMeleeDuels() const { return ActiveMeleeDuels; }
    const TArray<FRiverfrontMeleeBark>& GetMeleeBarks() const { return MeleeBarks; }
    const TArray<FRiverfrontBodyCapture>& GetActiveBodyCaptures() const { return ActiveBodyCaptures; }
    void GetUSAccountabilityTotals(int32& OutWIA, int32& OutEvac, int32& OutKIA, int32& OutCaptured, bool& OutBodyBeingSeized) const;
    void CallCasevacSupport();
    void CallQRFSupport();
    void CallCASSupport();
    void ToggleCASZoneOrderMode();
    bool DesignateCASZone(FVector2D ZoneCenter);
    bool IsCASZoneOrderMode() const { return bCASZoneOrderMode; }
    const FRiverfrontCASMission& GetCASMission() const { return CASMission; }
    const FRiverfrontQRFMission& GetQRFMission() const { return QRFMission; }
    void ToggleExtractIntent();
    void SetSelectedCommanderIntent(ERiverfrontCommanderIntent Intent);
    void CycleSelectedAttackPosture();
    void SetSelectedAttackPosture(ERiverfrontAttackPosture Posture);
    void InvokeSelectedFireAndManeuver();
    bool HasAvailableCasevac() const;
    bool HasAvailableQRF() const;
    bool HasAvailableCAS() const;
    float GetMeleeCinematicBlend() const { return MeleeCinematicBlend; }
    int32 GetActiveCount(ERiverfrontSide Side) const;
    bool HasCombatStarted() const { return bOppositionAlerted; }
    bool HasEncounterEnded() const { return bEncounterEnded; }
    const FString& GetNotice() const { return Notice; }
    const FRiverfrontShipment& GetShipment() const { return Shipment; }
    bool IsOperationalMapOpen() const { return bOperational; }
    bool IsLowAngle() const { return bLowAngle; }
    bool IsInspectingSquad() const { return bLowAngle && Zoom <= 0.24; }
    bool IsExitButtonHovered() const;
    bool IsMapSwitchButtonHovered() const;
    bool IsHudToggleButtonHovered() const;
    bool IsHudCollapsed() const { return bHudCollapsed; }
    bool IsSandboxMode() const;
    bool IsAfghanVillageMode() const { return Environment && Environment->IsAfghanVillage(); }
    bool IsNaturalValleyMode() const { return Environment && Environment->IsNaturalValley(); }
    bool IsNaturalValleyAridBiome() const { return Environment && Environment->IsNaturalValleyArid(); }
    bool IsCQCShowcaseCapture() const { return bCaptureCQCShowcase || bCaptureRescueProof; }
    bool IsCASQRFProofCapture() const { return bCaptureCASQRFProof; }
    bool IsTerrainProofCapture() const { return bCaptureTerrainProof; }
    bool IsAudioSyncCapture() const { return bCaptureOrdnance || bCaptureCASQRFProof || bCaptureTerrainProof || bCaptureTacticalShowcase || IsCQCShowcaseCapture(); }
    void UpdateFogOfWar(double Now);
    bool PersonallySpots(const ARiverfrontUnit& Observer, const ARiverfrontUnit& Target) const;
    void ReactToReports(ARiverfrontUnit& Observer, double Now);
    void ToggleFogOfWar();
    bool IsFogOfWarEnabled() const { return bFogOfWarEnabled; }
    bool IsUnitSpottedForPlayer(const ARiverfrontUnit& Unit) const;
    const TMap<TWeakObjectPtr<const ARiverfrontUnit>, FRiverfrontIntelContact>& GetEnemyIntel() const { return EnemyIntel; }
    bool IsTacticalPaused() const { return bTacticalPaused; }
    void HandleSpaceBar();
    void HandleNumberKey(int32 Slot);
    void ToggleAttackMoveOrderMode();
    bool IsAttackMoveOrderMode() const { return bAttackMoveOrderMode; }
    bool TryGetMinimapWorldPoint(FVector2D& OutWorld) const;
    bool IsMinimapHovered() const;
    const FRiverfrontDistanceCullStats& GetDistanceCullStats() const { return LastDistanceCullStats; }
    double GetSandboxSize() const;
    bool IsSandboxAIEnabled() const { return bSandboxAIEnabled; }
    bool IsSandboxPlacing() const { return bSandboxPlacing; }
    bool IsSandboxPlacingWall() const { return bSandboxPlacingWall; }
    bool IsSandboxPlacingConcealment() const { return bSandboxPlacingConcealment; }
    bool IsSandboxWallNorthSouth() const { return (SandboxWallOrientation % 2) == 0; }
    int32 GetSandboxWallFacingSign() const { return SandboxWallOrientation < 2 ? 1 : -1; }
    int32 GetSandboxWallOrientation() const { return SandboxWallOrientation; }
    const TCHAR* GetSandboxWallOrientationLabel() const;
    ERiverfrontCoverType GetSandboxCoverType() const { return SandboxCoverType; }
    ERiverfrontConcealmentType GetSandboxConcealmentType() const { return SandboxConcealmentType; }
    bool IsBoundOrderMode() const { return bBoundOrderMode; }
    bool IsFragOrderMode() const { return bFragOrderMode; }
    bool IsSmokeOrderMode() const { return bSmokeOrderMode; }
    bool IsSuppressOrderMode() const { return bSuppressOrderMode; }
    bool IsAT4OrderMode() const { return bAT4OrderMode; }
    double GetSurfaceZ(FVector2D Ground) const;
    ERiverfrontSide GetSandboxSpawnSide() const { return SandboxSpawnSide; }
    ERiverfrontUnitType GetSandboxSpawnType() const { return SandboxSpawnType; }
    bool GetGroundPointAtCursor(FVector2D& OutGround, TOptional<double>* HouseZ = nullptr) const;
    bool GetHoverCoverInfo(FVector2D& OutCoverCenter, FVector2D& OutAlongWall, FVector2D& OutSafeNormal,
        double& OutWallLength, bool& bOutIsBuildingWall, ERiverfrontHoverCoverKind* OutCoverKind = nullptr) const;
    int32 SoldierAtCursor(const ARiverfrontUnit& Unit) const;
    bool IsMortarAreaOrderMode() const { return bMortarAreaOrderMode; }
    bool IsMortarTargetedOrderMode() const { return bMortarTargetedOrderMode; }
    int32 GetMortarAmmo() const { return MortarAmmo; }
    FString GetMortarDetail() const;
    FString GetMortarStatus() const;
    bool GetMortarAimPoint(FVector& Point, double* OutRadius = nullptr) const;
    const FRiverfrontMortarMission& GetMortarMission() const { return MortarMission; }
    bool HasFriendlyInMortarZone(FVector2D Point, double Radius) const;
    const FRiverfrontOffMapArtyMission& GetOffMapArtyMission() const { return OffMapArtyMission; }
    bool HasAvailableOffMapArty() const;
    FString GetOffMapArtyStatus() const;
    FVector2D GetMortarObserverPos() const;
    FVector2D GetOffMapArtyObserverPos() const;
    const FString& GetMortarRadioCaption() const { return MortarRadioCaption; }
    const FString& GetApacheRadioCaption() const { return ApacheRadioCaption; }
    bool IsVoicePTTActive() const { return bVoicePTTActive; }
    bool IsVoiceDaemonConnected(double Now) const { return LastVoiceHeartbeatAt > 0.0 && (Now - LastVoiceHeartbeatAt) < 12.0; }
    ERiverfrontGridOverlayMode GetGridOverlayMode() const { return GridOverlayMode; }
    bool IsTacticalGridVisible() const { return GridOverlayMode != ERiverfrontGridOverlayMode::Off; }
    FVector2D GetCameraFocus2D() const { return Focus; }
    bool IsVoiceMovementOnly() const { return bVoiceMovementOnly; }
    bool IsMissionCommandInitiative() const { return bMissionCommandInitiative; }
    bool IsDynamicVocalDialogueEnabled() const { return bDynamicVocalDialogue; }
    const FString& GetLiveRadioCaption() const { return LiveRadioCaption; }
    bool IsLiveRadioUrgent() const { return bLiveRadioUrgent; }
    int32 GetTunedRadioChannelSlot() const { return TunedRadioChannelSlot; }
    const FRiverfrontTaskForce* GetTunedRadioTaskForce() const;
    FString GetTunedRadioChannelLabel() const;
    const TArray<FRiverfrontRadioLogEntry>& GetRadioLog() const { return RadioLog; }
    const FString& GetVoiceBannerText() const { return VoiceBannerText; }
    bool IsVoiceBannerError() const { return bVoiceBannerError; }
    double GetVoiceBannerUntil() const { return VoiceBannerUntil; }
    const TArray<FRiverfrontVoiceMarker>& GetVoiceMarkers() const { return VoiceMarkers; }
    const FRiverfrontTaskForce* FindActiveTaskForceForSelection() const;
    const FRiverfrontTaskForce* FindTaskForceForUnit(const ARiverfrontUnit& Unit) const;
    const FRiverfrontTaskForce* GetTaskForceBySlot(int32 Slot) const;
    TArray<const FRiverfrontTaskForce*> GetActiveTaskForces() const;
    TArray<ARiverfrontUnit*> GetTaskForceAliveMembers(const FRiverfrontTaskForce& TaskForce) const;
    ARiverfrontUnit* GetTaskForceLeadUnit(const FRiverfrontTaskForce& TaskForce) const;
    ARiverfrontUnit* FindSelectedInfantry() const;
    ARiverfrontUnit* FindSelectedMortar() const;
    bool GetCursorGroundPoint(FVector2D& OutGround) const { return GetGroundPointAtCursor(OutGround); }
    bool GetActiveHoverGridBox(FBox2D& OutBox, bool& OutIsDragging) const;
    void TriggerCameraShake(const FVector& WorldPosCm, float Strength);
    void NotifyMajorExplosion(const FVector& WorldPosCm, float CraterRadiusM, float ShakeStrength, bool bPlayVehicleCookoff = false);

protected:
    virtual void SetupInputComponent() override;

private:
    void HighAngle();
    void LowAngle();
    void ZoomIn();
    void ZoomOut();
    void FocusSelected();
    void BeginSelectionDrag();
    void EndSelectionDrag();
    void SelectUnit();
    void SetSingleSelection(ARiverfrontUnit* Unit);
    void SetMultiSelection(const TArray<ARiverfrontUnit*>& NewUnits);
    void PruneInvalidSelections();
    void OrderAtCursor();
    ARiverfrontUnit* FindUnitAtCursor() const;
    void StopSelected();
    void UnloadTransport();
    void ToggleBoundOrderMode();
    void IssueBoundMove(FVector2D Destination);
    void ToggleFragOrderMode();
    void IssueHandGrenade(FVector2D TargetGround);
    void ToggleSmokeOrderMode();
    void IssueSmokeGrenade(FVector2D TargetGround);
    void ToggleSuppressOrderMode();
    void IssueSuppressiveFire(FVector2D TargetGround, ARiverfrontUnit* TargetUnit = nullptr, TOptional<double> HouseZ = {});
    void ToggleAT4OrderMode();
    void IssueAT4Fire(FVector2D TargetGround, ARiverfrontUnit* TargetUnit = nullptr, TOptional<double> HouseZ = {});
    void OrderSelectedBuddyAid();
    void OrderSelectedDigFoxhole();
    void RestartEncounter();
    void SwitchMap();
    void ToggleOperationalMap();
    void DeleteSelectedSandboxUnit();
    void CancelSandboxPlacement();
    void RotateSandboxPropOrientation();
    void SetUpSandboxRoster();
    ARiverfrontUnit* SpawnSandboxUnit(ERiverfrontUnitType Type, ERiverfrontSide Side, FVector2D Position);
    void DeleteUnit(ARiverfrontUnit* Target);
    void ClearAllSandboxUnits();
    void SetSandboxArenaSize(double NewSizeMetres);
    bool HandleSandboxClick(FVector2D Mouse, int32 ViewWidth, int32 ViewHeight);
    bool IsSandboxUIHovered() const;
    void RunFragCapture();
    void RunSmokeCapture();
    void RunCoverShowcaseCapture();
    void RunAT4Capture();
    void RunTechnicalCapture();
    void RunOrdnanceCapture();
    void RunVillageCapture();
    void RunPostureProofCapture();
    void RunCQCShowcaseCapture();
    void RunRescueProofCapture();
    void UpdateCamera(float DeltaSeconds, bool bSnap = false);
    void RunCapture(float DeltaSeconds);
    void RunCombatCapture();
    void RunSquadCapture();
    void RunInfantryArtCapture();
    void RunHumveeCapture();
    void RunRPGCapture();
    void RunSupportUnitsCapture();
    void Capture(const FString& Name);
    bool RefusesAdvance(ARiverfrontUnit& Squad, FVector2D Goal, FString& Refusals);
    void IssueAttackMoveOrWaypoint(FVector2D Destination, bool bQueue);
    void IssueMove(FVector2D Destination, bool bDirect = false);
    void IssueAttack(ARiverfrontUnit& Target);
    void ToggleMortarAreaOrderMode();
    void ToggleMortarTargetedOrderMode();
    void ToggleSelectedMortarDeploy();
    ARiverfrontUnit* ResolveActiveMortar(const ARiverfrontUnit* Preferred = nullptr) const;
    ARiverfrontUnit* ResolveSelectedArtilleryObserver() const;
    ARiverfrontUnit* GetTaskForceCommanderUnit(const FRiverfrontTaskForce& TaskForce) const;
    bool RequestMortarFire(FVector2D Point, ERiverfrontMortarFireKind FireKind = ERiverfrontMortarFireKind::AreaFire,
        ARiverfrontUnit* TargetUnit = nullptr, const ARiverfrontUnit* Observer = nullptr,
        int32 InitialPrecisionM = 50, const FString& AmmoType = TEXT("HE"), bool bFromAutonomy = false);
    bool ConfirmMortarFireForEffect();
    bool AdjustMortarMissionOT(int32 RightDelta100, int32 AddDelta100, const FString& RequesterLabel = TEXT("ACTUAL"));
    bool AdjustMortarMissionPoint(FVector2D NewPoint, const FString& RequesterLabel = TEXT("ACTUAL"));
    void UpdateMortarMission(double Now);
    void CancelMortarMission();
    double LaunchMortarRound(ARiverfrontUnit& Mortar, FVector2D CenterPoint, double DispersionRadius,
        ARiverfrontUnit* TargetUnit, int32 TeamIndex, double Now, double MinSpreadM = 0.0);
    void OnMortarImpact(uint32 MissionId, const FVector& Impact, double Now);
    bool RequestOffMapArtillery(FVector2D Point, const ARiverfrontUnit* Observer, const FString& RequesterLabel = TEXT("ACTUAL"),
        int32 InitialPrecisionM = 50, const FString& AmmoType = TEXT("HE"), bool bFromAutonomy = false);
    bool ConfirmOffMapArtilleryFireForEffect();
    bool AdjustOffMapArtilleryOT(int32 RightDelta100, int32 AddDelta100, const FString& RequesterLabel = TEXT("ACTUAL"));
    bool AdjustOffMapArtillery(FVector2D NewPoint, const FString& RequesterLabel = TEXT("ACTUAL"));
    void CancelOffMapArtillery(bool bPlayRadio = true);
    void UpdateOffMapArtillery(double Now);
    double LaunchOffMapArtilleryRound(FVector2D CenterPoint, double DispersionRadius, double Now, double MinSpreadM = 0.0);
    void OnOffMapArtilleryImpact(uint32 MissionId, const FVector& Impact, double Now);
    void LoadMortarRadio();
    int32 SelectNextMortarDialogue();
    double QueueMortarRadioEvent(EMortarRadioEvent Event, int32 DialogueIndex, double Now, bool bRedlegCallsign = false);
    void TickMortarRadio(double Now);
    void ClearQueuedMortarRadio(double Now, TOptional<bool> OnlyRedleg = {});
    static void ConfigureNonSpatialRadioSound(USoundBase* Sound);
    bool PlayTacticalRadio2D(USoundBase* Sound, float Volume = 1.0f);
    void LoadApacheRadio();
    void QueueApacheRadio(EApacheRadioEvent Event, double Now);
    void TickApacheRadio(double Now);
    void InitVoiceCommandSocket();
    void ShutdownVoiceCommandSocket();
    void SendVoiceDaemonPacket(const char* Payload);
    void SendVoiceDaemonJson(const FString& JsonPayload);
    FString BuildBattlefieldStateJson(double Now, const TCHAR* CmdName, const FString& ExtraJsonFields = FString()) const;
    void SendVoiceOrderResult(double Now, const FString& Unit, bool bOk, const FString& Grid,
        const FString& Spot, const FString& Intent, const FString& Reason, const FString& Transcript, bool bSkipReadback);
    void SendUnitFieldReport(double Now, const ARiverfrontUnit& Unit, const TCHAR* Kind, const FString& Detail,
        const FString& TargetGrid = FString(), int32 DistM = -1);
    void SyncTunedRadioChannelFromSelection();
    void SetTunedRadioChannelSlot(int32 NewSlot);
    void PollAndEmitTacticalTriggers(double Now);
    void TickVoiceCommands(double Now);
    void TickTFSimTest(double Now);
    void BeginVoicePTT();
    void EndVoicePTT();
    void ToggleTacticalGridOverlay();
    void ToggleVoiceCommanderMode();
    void ToggleMissionCommandAutonomy();
    void ToggleDynamicVocalDialogue();
    void ExecuteVoiceOrder(const FRiverfrontVoiceOrder& Order, double Now);
    FRiverfrontTaskForce* FindTaskForceByCallsign(const FString& Query);
    const FRiverfrontTaskForce* FindTaskForceByCallsign(const FString& Query) const;
    FRiverfrontTaskForce* AssignTaskForceSlot(int32 Slot, const TArray<ARiverfrontUnit*>& Members,
        const FString& OptionalCallsign = FString());
    bool DisbandTaskForceSlot(int32 Slot);
    void UpdateTaskForceCohesionSpeeds(double Now);
    void SendTaskForceCommandEvent(double Now, const FRiverfrontTaskForce& TaskForce, const FString& IntentCmd,
        const FString& GridLabel, const FString& TargetCallsign = FString());
    bool HandleTaskForceHudClick(FVector2D Mouse, int32 ViewWidth, int32 ViewHeight);
    void RunMortarCapture();
    void RunMortarRadioCapture();
    void TickCombat();
    void TickAutonomousAlliedSOPs(double Now);
    void TickDynamicCASAndQRF(double Now);
    void TickBodyCaptureAndAccountability(double Now);
    void TickOpforTacticalAI(double Now);
    void TickMeleeCombat(double Now);
    void RunCASQRFProofCapture();
    void RunTerrainProofCapture();
    void RunTacticalShowcaseCapture(float DeltaSeconds);
    void RunPerfBenchCapture(float DeltaSeconds);
    void ParseProofFlags();
    void UpdateAtmosphericDistanceCulling(double Now);
    void EmitMeleeBark(const FVector& WorldPosCm, const FString& Text, FLinearColor Color, double Now, double Duration = 2.0);
    float ComputeSmallArmsHitChance(const ARiverfrontUnit& Target, const ARiverfrontUnit& Source, double Now,
        bool bCover, float CoverSmall, bool bConcealed, float ConcealAimMult, bool bThroughSmoke,
        int32 ExposedCount, int32 LivingCount, bool bHasElevatedExposed, double TacticalDistM,
        float VolumeOverride = -1.0f) const;
    void ApplyCombatDamage(ARiverfrontUnit& Target, const ARiverfrontUnit* Source, int32 Damage,
        bool bExplosive = false, ERiverfrontDamageClass DamageClass = ERiverfrontDamageClass::SmallArms);
    void LoadWeaponAudio();
    void ProcessHitVocalEvents(ARiverfrontUnit& Target, double Now);
    static bool IsSquadDoingWellForVoice(const ARiverfrontUnit& Squad, double Now);
    static bool IsSquadUnderPressureForVoice(const ARiverfrontUnit& Squad, double Now);
    int32 PickSquadVoicePair(const ARiverfrontUnit& Squad, double Now);
    int32 FindSquadVoicePairByNumber(int32 PairNumber) const;
    USoundBase* PlaySpatialTake(const TArray<TObjectPtr<USoundBase>>& Bank, int32& Last,
        const FVector& Position, float Volume, USoundAttenuation* Attenuation);
    void ScheduleInfantryVolley(ARiverfrontUnit& Attacker, ARiverfrontUnit* IdentifiedTarget, double Now);
    void PlayVolleyEffects(ARiverfrontUnit& Attacker, ARiverfrontUnit& Target, double Now);
    void NotifyUSSniperShotResult(const ARiverfrontUnit& SniperTeam, bool bHit, double Now);
    int32 PlaySuppressiveVolley(ARiverfrontUnit& Attacker, FVector2D TargetGround, ARiverfrontUnit* TargetUnit, double Now, bool bBravoOnly = false);
    void UpdateCombatPresentation(double Now);
    void EmitShot(ARiverfrontUnit& Attacker, const ARiverfrontUnit& Target, int32 SoldierIndex, double Now, int32 AudioVariation = 0);
    void ResolveSuppressionImpact(const FRiverfrontPendingBulletImpact& Hit, double Now);
    void EmitSuppressiveShot(ARiverfrontUnit& Attacker, FVector2D TargetGround, int32 SoldierIndex, double Now, int32 AudioVariation = 0);
    void LaunchGrenade(ARiverfrontUnit& Attacker, ARiverfrontUnit& Target, int32 SoldierIndex, double Now, int32 Damage = 6);
    void LaunchHandGrenade(ARiverfrontUnit& Attacker, const FVector& ReleasePos, FVector2D TargetGround, int32 SoldierIndex, double Now, bool bIsSmoke = false);
    void LaunchAT4(ARiverfrontUnit& Attacker, const FVector& MuzzlePos, const FVector& VenturiPos, const FVector& TargetPos, int32 SoldierIndex, ARiverfrontUnit* TargetUnit, double Now);
    void LaunchApacheHellfire(ARiverfrontUnit& Apache, ARiverfrontUnit& Target, double Now);
    void LaunchApacheHydraSalvo(ARiverfrontUnit& Apache, ARiverfrontUnit& Target, FVector2D AimCenter, double Now);
    void FireSingleApacheHydraRocket(ARiverfrontUnit& Apache, ARiverfrontUnit* Target, FVector2D AimCenter, double Now);
    void DispenseApacheFlareSalvo(ARiverfrontUnit& Apache, int32 Count, double Now);
    void SpawnSingleApacheFlare(ARiverfrontUnit& Apache, bool bStarboard, double Now);
    void ResolveGrenadeImpacts(double Now);
    bool IsTargetVisibleToUnit(const ARiverfrontUnit& Unit, const ARiverfrontUnit& Candidate, double Now) const;
    int32 CountFriendly40mmInFlightOn(ERiverfrontSide Side, const ARiverfrontUnit& Target) const;
    double TimeSinceSide40mmOn(ERiverfrontSide Side, const ARiverfrontUnit& Target, double Now) const;
    void RecordSide40mmLaunch(ERiverfrontSide Side, const ARiverfrontUnit& Target, double Now, bool bMounted);
    ARiverfrontUnit* Select40mmTargetForUnit(const ARiverfrontUnit& Unit, ARiverfrontUnit* PrimaryTarget, double Now) const;
    bool ShouldDefer40mmLaunch(const ARiverfrontUnit& Unit, const ARiverfrontUnit& Target, double Now, bool bMounted) const;
    ARiverfrontUnit* FindGuardTarget(const ARiverfrontUnit& Unit) const;

    UPROPERTY()
    TObjectPtr<ARiverfrontEnvironment> Environment;

    UPROPERTY()
    TObjectPtr<ARiverfrontBulletPuffSystem> BulletPuffSystem;

    UPROPERTY()
    TObjectPtr<ACameraActor> TacticalCamera;

    UPROPERTY()
    TArray<TObjectPtr<ARiverfrontUnit>> Units;

    UPROPERTY()
    TObjectPtr<ARiverfrontUnit> Selected;

    UPROPERTY()
    TArray<TObjectPtr<ARiverfrontUnit>> SelectedUnits;

    bool bDraggingSelection = false;
    bool bDragBoxActive = false;
    FVector2D DragStartScreen = FVector2D::ZeroVector;
    FVector2D DragCurrentScreen = FVector2D::ZeroVector;

    UPROPERTY()
    TObjectPtr<ARiverfrontUnit> MortarSection;

    UPROPERTY()
    TObjectPtr<USoundBase> RifleFireSound;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> CarbineFireSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> AKFireSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> M40FireSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> SVDFireSounds;

    UPROPERTY()
    TObjectPtr<USoundBase> ArmorFireSound;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> AutomaticFireSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> PKMFireSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> DShKFireSounds;

    int32 LastM4Sound = INDEX_NONE;
    int32 LastAKSound = INDEX_NONE;
    int32 LastM40Sound = INDEX_NONE;
    int32 LastSVDSound = INDEX_NONE;
    int32 LastPKMSound = INDEX_NONE;
    int32 LastDShKSound = INDEX_NONE;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> ApacheGunSounds;

    int32 LastApacheGunSound = INDEX_NONE;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> RPGLaunchSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> RPGImpactSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> AT4LaunchSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> AT4ImpactSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> VehicleCookoffSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> FlarePopSounds;

    int32 LastRPGLaunchSound = INDEX_NONE;
    int32 LastRPGImpactSound = INDEX_NONE;
    int32 LastAT4LaunchSound = INDEX_NONE;
    int32 LastAT4ImpactSound = INDEX_NONE;
    int32 LastVehicleCookoffSound = INDEX_NONE;
    int32 LastFlarePopSound = INDEX_NONE;

    UPROPERTY()
    TObjectPtr<USoundBase> GrenadeLaunchSound;

    UPROPERTY()
    TObjectPtr<USoundBase> MountedGrenadeLaunchSound;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> GrenadeImpactSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> MortarLaunchSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> MortarImpactSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> MortarLocalVoices;

    UPROPERTY()
    TObjectPtr<USoundAttenuation> LocalVoiceAttenuation;

    int32 LastMortarLaunch = INDEX_NONE;
    int32 LastMortarImpact = INDEX_NONE;
    int32 LastMortarVoice = INDEX_NONE;
    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> MortarRadioSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> ApacheRadioSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> FieldSounds;
    FRandomStream FieldRandom;
    double NextBirdAt = 0;
    double NextFieldAt = 0;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> SquadVoiceCalls;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> SquadVoiceReplies;

    TArray<ERiverfrontSquadVoiceMood> SquadVoiceMoods;
    TArray<int32> SquadVoicePairNumbers;
    TArray<int32> RecentSquadVoicePairs;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> SniperVoiceCalls;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> SniperVoiceReplies;

    TArray<ERiverfrontSquadVoiceMood> SniperVoiceMoods;
    TArray<int32> SniperVoicePairNumbers;
    TArray<int32> RecentSniperVoicePairs;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> SpotterRangeCalls;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> SpotterMissCalls;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> SpotterHitCalls;

    int32 LastSpotterRangeIdx = INDEX_NONE;
    int32 LastSpotterMissIdx = INDEX_NONE;
    int32 LastSpotterHitIdx = INDEX_NONE;
    TWeakObjectPtr<const ARiverfrontUnit> PendingSpotterUnit;
    double PendingSpotterAt = -10.0;
    bool bPendingSpotterHit = false;
    double NextSpotterImpactAt = 0.0;
    double NextSniperChatterAt = 0.0;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> USMeleeClashSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> USMeleeRescueSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> OpforMeleeSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> MeleeGruntSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> MeleeDeathSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> USHitWoundedSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> USHitDeathSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> OpforHitWoundedSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> OpforHitDeathSounds;

    int32 LastUSMeleeSound = INDEX_NONE;
    int32 LastUSMeleeRescueSound = INDEX_NONE;
    int32 LastOpforMeleeSound = INDEX_NONE;
    int32 LastMeleeGruntSound = INDEX_NONE;
    int32 LastMeleeDeathSound = INDEX_NONE;
    int32 LastUSHitWoundedSound = INDEX_NONE;
    int32 LastUSHitDeathSound = INDEX_NONE;
    int32 LastOpforHitWoundedSound = INDEX_NONE;
    int32 LastOpforHitDeathSound = INDEX_NONE;
    double LastUSHitVocalAt = -10.0;
    double LastOpforHitVocalAt = -10.0;
    double LastAnyHitVocalAt = -10.0;
    double HitVocalBusyUntil = -10.0;
    int32 HitVocalCountUS = 0;
    int32 HitVocalCountOpfor = 0;
    double LastMeleeVoiceAt = -10.0;
    double LastMeleeGruntAt = -10.0;
    double MeleeVoiceBusyUntil = -10.0;

    UPROPERTY()
    TObjectPtr<USoundAttenuation> WeaponAttenuation;

    UPROPERTY()
    TObjectPtr<USoundAttenuation> SniperWeaponAttenuation;

    FRiverfrontShipment Shipment;
    TArray<FRiverfrontShotEffect> ShotEffects;
    TArray<FRiverfrontPendingShot> PendingShots;
    TArray<FRiverfrontPendingBulletImpact> PendingBulletImpacts;
    TArray<FRiverfrontPendingGrenade> PendingGrenades;
    TMap<TWeakObjectPtr<const ARiverfrontUnit>, double> Last40mmLaunchOnTarget[2];
    double LastSide40mmLaunchAt[2] = {-100.0, -100.0};
    double LastSideM203LaunchAt[2] = {-100.0, -100.0};
    double LastSideHumveeBurstAt[2] = {-100.0, -100.0};
    TArray<FRiverfrontPendingApacheRocket> PendingApacheRockets;
    TArray<FRiverfrontPendingApacheFlare> PendingApacheFlares;
    TArray<FRiverfrontMeleeDuel> ActiveMeleeDuels;
    TArray<FRiverfrontMeleeBark> MeleeBarks;
    TArray<FRiverfrontBodyCapture> ActiveBodyCaptures;
    FRiverfrontCASMission CASMission;
    FRiverfrontQRFMission QRFMission;
    FRiverfrontDistanceCullStats LastDistanceCullStats;
    float MeleeCinematicBlend = 0.0f;
    double LastMeleeSlowMoCueAt = -10.0;
    FRiverfrontMortarMission MortarMission;
    FRiverfrontOffMapArtyMission OffMapArtyMission;
    TArray<FRiverfrontQueuedRadio> MortarRadioQueue;
    int32 LastMortarDialogue = INDEX_NONE;
    FString MortarRadioCaption;
    double MortarRadioUntil = 0.0;
    double MortarRadioTail = 0.0;
    TArray<FRiverfrontQueuedApacheRadio> ApacheRadioQueue;
    FString ApacheRadioCaption;
    double ApacheRadioUntil = 0.0;
    double ApacheRadioTail = 0.0;
    FSocket* VoiceRxSocket = nullptr;
    FSocket* VoiceTxSocket = nullptr;
    TArray<FRiverfrontVoiceMarker> VoiceMarkers;
    FString VoiceBannerText;
    double VoiceBannerUntil = 0.0;
    FString LiveRadioCaption;
    double LiveRadioCaptionUntil = 0.0;
    bool bLiveRadioUrgent = false;
    int32 TunedRadioChannelSlot = 0; // 0 = CMD NET only; 1..9 = tuned into Task Force internal tactical net
    TArray<FRiverfrontRadioLogEntry> RadioLog;
    double LastVoiceHeartbeatAt = -100.0;
    double NextVoicePingAt = 0.0;
    double NextVoiceStateSyncAt = 0.0;
    bool bVoicePTTActive = false;
    bool bVoiceBannerError = false;
    ERiverfrontGridOverlayMode GridOverlayMode = ERiverfrontGridOverlayMode::MajorOnly;
    bool bVoiceMovementOnly = false;
    bool bMissionCommandInitiative = true;
    bool bDynamicVocalDialogue = false;
    bool bDynamicDialogueSyncedToDaemon = false;
    TMap<TWeakObjectPtr<const ARiverfrontUnit>, bool> LastTriggerPinned;
    TMap<TWeakObjectPtr<const ARiverfrontUnit>, int32> LastTriggerWia;
    TMap<TWeakObjectPtr<const ARiverfrontUnit>, bool> LastTriggerPendingDef;
    TSet<TWeakObjectPtr<const ARiverfrontUnit>> LastTriggerHeavySpotted;
    TMap<TWeakObjectPtr<const ARiverfrontUnit>, bool> LastTriggerSupportThreat;
    TMap<TWeakObjectPtr<const ARiverfrontUnit>, EMortarDeployState> LastTriggerMortarDeploy;
    TMap<TWeakObjectPtr<const ARiverfrontUnit>, bool> LastTriggerMortarMoving;
    bool bHoverBoxDragArmed = false;
    FVector2D GridDragStartGround = FVector2D::ZeroVector;
    FVector2D GridDragCurrentGround = FVector2D::ZeroVector;
    FBox2D PinnedHoverGridBox = FBox2D(ForceInit);
    bool bHasPinnedHoverGridBox = false;
    uint32 NextMortarMissionId = 0;
    uint32 NextOffMapArtyMissionId = 0;
    uint32 LastTriggerArtyAdjustMissionId = 0;
    uint32 LastTriggerArtySpotMissionId = 0;
    uint32 LastTriggerMortarSpotMissionId = 0;
    int32 MortarAmmo = RiverfrontMortarDefaultAmmo;
    double MortarNextRequestAt = 0.0;
    TWeakObjectPtr<ARiverfrontUnit> SpeakingSquad;
    double NextChatterAt = 0.0;
    double LastDetectionCallAt = -100.0;
    double NextVoiceLineAt = 0.0;
    int32 VoicePair = INDEX_NONE;
    int32 LastGrenadeImpactSound = INDEX_NONE;
    bool bVoiceReply = false;
    FVector2D Focus = FVector2D(-4.0, -15.0);
    double Zoom = 1.0;
    double CameraYawOffset = 0.0;
    FVector CameraTarget = FVector::ZeroVector;
    FVector CASChaseCamPos = FVector::ZeroVector;
    FVector CASChaseCamLook = FVector::ZeroVector;
    FVector2D CASChaseHeading = FVector2D(1.0, 0.0);
    bool bCASChaseCamInit = false;
    double CameraDistance = 0.0;
    double CameraShakeEnergy = 0.0;
    double CameraShakePhase = 0.0;
    double CaptureTime = 0.0;
    double NextFrameCapture = 0.0;
    int32 FrameIndex = 0;
    int32 CaptureStage = 0;
    int32 ReviewSoldier = INDEX_NONE;
    FString CaptureDirectory;
    FString Notice;
    bool bLowAngle = false;
    bool bBoardMenu = false;
    bool bOperational = false;
    bool bCaptureFrames = false;
    bool bCaptureGrenadeFrames = false;
    bool bCaptureCombat = false;
    bool bCaptureSquad = false;
    bool bCaptureInfantryArt = false;
    bool bCaptureHumvee = false;
    bool bCaptureRPG = false;
    bool bCaptureSupportUnits = false;
    bool bCaptureMortar = false;
    bool bCaptureMortarRadio = false;
    bool bCaptureFrag = false;
    bool bCaptureSmoke = false;
    bool bCaptureCoverShowcase = false;
    bool bCaptureAT4 = false;
    bool bCaptureTechnical = false;
    bool bCaptureOrdnance = false;
    bool bCaptureVillage = false;
    bool bCapturePostureProof = false;
    bool bCaptureCQCShowcase = false;
    bool bCaptureRescueProof = false;
    bool bCaptureCASQRFProof = false;
    bool bCaptureTerrainProof = false;
    bool bTFSimTest = false;
    int32 TFSimPhase = 0;
    double TFSimStartAt = 0.0;
    double TFSimNextStatAt = 0.0;
    bool bCaptureTacticalShowcase = false;
    bool bCapturePerfBench = false;
    TArray<double> PerfBenchSamplesMs;
    bool bOppositionAlerted = false;
    bool bEncounterEnded = false;
    bool bBoundOrderMode = false;
    bool bFragOrderMode = false;
    bool bSmokeOrderMode = false;
    bool bSuppressOrderMode = false;
    bool bAT4OrderMode = false;
    bool bMortarAreaOrderMode = false;
    bool bMortarTargetedOrderMode = false;
    bool bCASZoneOrderMode = false;
    bool bAttackMoveOrderMode = false;
    bool bTacticalPaused = false;
    using FIntelKey = TWeakObjectPtr<const ARiverfrontUnit>;
    struct FDelayedReport { FIntelKey Target; FRiverfrontIntelContact Intel; };
    TArray<FDelayedReport> DelayedReports;
    TMap<FIntelKey, FRiverfrontIntelContact> OpforIntel;
    TMap<FIntelKey, TMap<FIntelKey, FRiverfrontObservation>> Observations;
    FRandomStream ObservationRandom{157};
    FRandomStream SuppressionRandom{3817};
    double LastObservationAt = -1;
    bool bFogOfWarEnabled = true;
    TMap<TWeakObjectPtr<const ARiverfrontUnit>, FRiverfrontIntelContact> EnemyIntel;
    FRiverfrontTaskForce TaskForces[9];
    int32 LastRecalledControlGroup = INDEX_NONE;
    double LastControlGroupRecallAt = -10.0;
    bool bHudCollapsed = false;
    bool bSandboxAIEnabled = false;
    void ToggleHudCollapsed();
    bool bSandboxPlacing = false;
    bool bSandboxPlacingWall = false;
    bool bSandboxPlacingConcealment = false;
    int32 SandboxWallOrientation = 0; // 0: East (+X, US), 1: South (+Y), 2: West (-X, OPFOR), 3: North (-Y)
    ERiverfrontCoverType SandboxCoverType = ERiverfrontCoverType::JerseyWall;
    ERiverfrontConcealmentType SandboxConcealmentType = ERiverfrontConcealmentType::TallGrass;
    ERiverfrontSide SandboxSpawnSide = ERiverfrontSide::Allied;
    ERiverfrontUnitType SandboxSpawnType = ERiverfrontUnitType::Infantry;
    int32 SandboxSpawnCounter = 0;
};

UCLASS()
class ARiverfrontHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;

private:
    void DrawTactical(const ARiverfrontController& Controller);
    void DrawTacticalGridOverlay(const ARiverfrontController& Controller);
    void DrawVoiceCommandHUD(const ARiverfrontController& Controller);
    void DrawTacticalUnitOverlays(const ARiverfrontController& Controller, const ARiverfrontUnit* SelectedUnit,
        const ARiverfrontUnit* AttackTarget, const FLinearColor& Allied, const FLinearColor& Opfor);
    void DrawTacticalCommandChrome(const ARiverfrontController& Controller);
    void DrawTacticalSelectionPanel(const ARiverfrontController& Controller, const ARiverfrontUnit* SelectedUnit,
        bool bSquadSelected, float PanelOffset, float Height);
    void DrawTacticalStatusAndCaptions(const ARiverfrontController& Controller, const ARiverfrontUnit* SelectedUnit,
        bool bSquadSelected, float PanelOffset, float Height, const FLinearColor& Allied, const FLinearColor& Opfor);
    void DrawTacticalMinimap(const ARiverfrontController& Controller);
    void DrawOperational(const ARiverfrontController& Controller);
    void DrawBoardMenu(const ARiverfrontController& Controller);
    void DrawSandboxControls(const ARiverfrontController& Controller);
    void DrawShotEffects(const ARiverfrontController& Controller);
    void EnsureUnitIconsLoaded();
    void EnsureHudThemeLoaded();
    UTexture2D* ResolveUnitIcon(const ARiverfrontUnit& Unit) const;
    UTexture2D* ResolveHudTexture(FName Key) const;
    void DrawMilitaryPanel(float X, float Y, float W, float H, const FLinearColor& AccentColor, float Sf);
    void DrawMilitaryButton(const FBox2D& Bounds, FName IconKey, const FString& Label, const FString& Hotkey,
        bool bActive, bool bEnabled, bool bHovered, const FLinearColor& ActiveTint, float Sf, float ProgressFill = -1.0f);
    void DrawUnitIconBadge(const ARiverfrontUnit& Unit, FVector2D Center, float Size, bool bSelected, bool bAttackTarget, float PulseTime);
    void Text(const FString& Value, FVector2D Point, FLinearColor Color, float Scale, bool bCentered = false);

    UPROPERTY()
    TMap<FName, TObjectPtr<UTexture2D>> UnitIconTextures;
    bool bUnitIconsLoaded = false;

    UPROPERTY()
    TMap<FName, TObjectPtr<UTexture2D>> HudThemeTextures;
    bool bHudThemeLoaded = false;
};

UCLASS()
class ARiverfrontGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARiverfrontGameMode();
    virtual void BeginPlay() override;
};
