#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontUnit.h"
#include "RiverfrontWeaponEffects.h"
#include "RiverfrontGame.generated.h"

class ACameraActor;
class ARiverfrontBulletPuffSystem;
class ARiverfrontEnvironment;
class ARiverfrontUnit;
class USoundAttenuation;
class USoundBase;

enum class ERiverfrontMortarMode : uint8 { General, Direct, Attached };
enum class EMortarRadioEvent : uint8 { Request, Confirm, Away, Adjust, Keep, Lost, ConfirmAdjust, ConfirmKeep, Finish, Hold, Cancel };
inline constexpr double RiverfrontMortarEffectRadius = 4.0;
inline constexpr float RiverfrontMortarMaximumScatter = 2.25f;
inline constexpr double RiverfrontMortarMarkedRadius = RiverfrontMortarEffectRadius + RiverfrontMortarMaximumScatter;

struct FRiverfrontMortarMission
{
    TWeakObjectPtr<ARiverfrontUnit> Observer;
    FVector2D Point = FVector2D::ZeroVector;
    double NextLaunchAt = 0.0;
    int32 RoundsRemaining = 0;
    int32 TeamIndex = 0;
    bool bLockObserver = false;
    uint32 Id = 0;
    bool bAwaitingImpact = false;
    bool bTightenNext = false;
};

struct FRiverfrontQueuedRadio
{
    int32 TakeIndex;
    double At;
    double Duration;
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
    FVector2D CenterPos = FVector2D::ZeroVector;
    double StartAt = 0.0;
    double EndAt = 0.0;
    double RescueStartAt = 0.0;
};

struct FRiverfrontMeleeBark
{
    FVector WorldPos = FVector::ZeroVector;
    FString Text;
    FLinearColor Color = FLinearColor::White;
    double CreatedAt = 0.0;
    double ExpiresAt = 0.0;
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
    const TArray<TObjectPtr<ARiverfrontUnit>>& GetUnits() const { return Units; }
    const ARiverfrontUnit* GetSelected() const { return Selected; }
    const TArray<FRiverfrontShotEffect>& GetShotEffects() const { return ShotEffects; }
    const TArray<FRiverfrontPendingGrenade>& GetPendingGrenades() const { return PendingGrenades; }
    const TArray<FRiverfrontMeleeBark>& GetMeleeBarks() const { return MeleeBarks; }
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
    bool IsSandboxMode() const;
    bool IsAfghanVillageMode() const { return Environment && Environment->IsAfghanVillage(); }
    bool IsProgressDemoCapture() const { return bCaptureProgressDemo; }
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
    bool GetGroundPointAtCursor(FVector2D& OutGround) const;
    bool GetHoverCoverInfo(FVector2D& OutCoverCenter, FVector2D& OutAlongWall, FVector2D& OutSafeNormal,
        double& OutWallLength, bool& bOutIsBuildingWall) const;
    int32 SoldierAtCursor(const ARiverfrontUnit& Unit) const;
    ERiverfrontMortarMode GetMortarMode() const { return MortarMode; }
    int32 GetMortarAmmo() const { return MortarAmmo; }
    FString GetMortarDetail() const;
    FString GetMortarStatus() const;
    bool GetMortarAimPoint(FVector& Point) const;
    const FString& GetMortarRadioCaption() const { return MortarRadioCaption; }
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
    void SelectUnit();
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
    void IssueSuppressiveFire(FVector2D TargetGround, ARiverfrontUnit* TargetUnit = nullptr);
    void ToggleAT4OrderMode();
    void IssueAT4Fire(FVector2D TargetGround, ARiverfrontUnit* TargetUnit = nullptr);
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
    void RunSandboxCapture();
    void RunBoundCapture();
    void RunInjuryCapture();
    void RunFragCapture();
    void RunSmokeCapture();
    void RunCoverShowcaseCapture();
    void RunFluidMoveCapture();
    void RunGunfireCapture();
    void RunVaultCapture();
    void RunWeaponStanceCapture();
    void RunAT4Capture();
    void RunTechnicalCapture();
    void RunOrdnanceCapture();
    void RunVillageCapture();
    void RunCoverDemoCapture();
    void RunProgressDemoCapture();
    void UpdateCamera(float DeltaSeconds, bool bSnap = false);
    void RunCapture(float DeltaSeconds);
    void RunCombatCapture();
    void RunSquadCapture();
    void RunInfantryArtCapture();
    void RunHumveeCapture();
    void RunBlackHawkCapture();
    void RunRPGCapture();
    void RunSupportUnitsCapture();
    void Capture(const FString& Name);
    void IssueMove(FVector2D Destination);
    void IssueAttack(ARiverfrontUnit& Target);
    void SelectMortarMode(ERiverfrontMortarMode Mode);
    void MortarGeneral();
    void MortarDirect();
    void MortarAttached();
    bool AssignMortarSupport(ARiverfrontUnit& Squad);
    bool RequestMortarFire(FVector2D Point, const ARiverfrontUnit* Requester = nullptr);
    void UpdateMortarMission(double Now);
    void CancelMortarMission();
    void LaunchMortarRound(FVector2D Point, int32 TeamIndex, double Now);
    void OnMortarImpact(uint32 MissionId, const FVector& Impact, double Now);
    void LoadMortarRadio();
    double QueueMortarRadio(EMortarRadioEvent Event, const ARiverfrontUnit* Speaker, double Now);
    void TickMortarRadio(double Now);
    void ClearQueuedMortarRadio(double Now);
    ARiverfrontUnit* FindMortarObserver(FVector2D Point, const ARiverfrontUnit* Requester = nullptr) const;
    bool HasFriendlyAtMortarPoint(FVector2D Point) const;
    void RunMortarCapture();
    void RunMortarRadioCapture();
    void TickCombat();
    void TickOpforTacticalAI(double Now);
    void TickMeleeCombat(double Now);
    void EmitMeleeBark(const FVector& WorldPosCm, const FString& Text, FLinearColor Color, double Now, double Duration = 2.0);
    void ApplyCombatDamage(ARiverfrontUnit& Target, const ARiverfrontUnit* Source, int32 Damage,
        bool bExplosive = false, ERiverfrontDamageClass DamageClass = ERiverfrontDamageClass::SmallArms);
    void LoadWeaponAudio();
    USoundBase* PlaySpatialTake(const TArray<TObjectPtr<USoundBase>>& Bank, int32& Last,
        const FVector& Position, float Volume, USoundAttenuation* Attenuation);
    void PlayVolleyEffects(ARiverfrontUnit& Attacker, ARiverfrontUnit& Target, double Now);
    int32 PlaySuppressiveVolley(ARiverfrontUnit& Attacker, FVector2D TargetGround, ARiverfrontUnit* TargetUnit, double Now);
    void UpdateCombatPresentation(double Now);
    void EmitShot(ARiverfrontUnit& Attacker, const ARiverfrontUnit& Target, int32 SoldierIndex, double Now, int32 AudioVariation = 0);
    void EmitSuppressiveShot(ARiverfrontUnit& Attacker, FVector2D TargetGround, const ARiverfrontUnit* TargetUnit, int32 SoldierIndex, double Now, int32 AudioVariation = 0);
    void LaunchGrenade(ARiverfrontUnit& Attacker, ARiverfrontUnit& Target, int32 SoldierIndex, double Now, int32 Damage = 6);
    void LaunchHandGrenade(ARiverfrontUnit& Attacker, const FVector& ReleasePos, FVector2D TargetGround, int32 SoldierIndex, double Now, bool bIsSmoke = false);
    void LaunchAT4(ARiverfrontUnit& Attacker, const FVector& MuzzlePos, const FVector& VenturiPos, const FVector& TargetPos, int32 SoldierIndex, ARiverfrontUnit* TargetUnit, double Now);
    void ResolveGrenadeImpacts(double Now);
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
    TObjectPtr<ARiverfrontUnit> MortarSection;

    UPROPERTY()
    TObjectPtr<USoundBase> RifleFireSound;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> CarbineFireSounds;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> AKFireSounds;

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

    int32 LastRPGLaunchSound = INDEX_NONE;
    int32 LastRPGImpactSound = INDEX_NONE;
    int32 LastAT4LaunchSound = INDEX_NONE;
    int32 LastAT4ImpactSound = INDEX_NONE;
    int32 LastVehicleCookoffSound = INDEX_NONE;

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
    TArray<TObjectPtr<USoundBase>> SquadVoiceCalls;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> SquadVoiceReplies;

    UPROPERTY()
    TObjectPtr<USoundAttenuation> WeaponAttenuation;

    FRiverfrontShipment Shipment;
    TArray<FRiverfrontShotEffect> ShotEffects;
    TArray<FRiverfrontPendingShot> PendingShots;
    TArray<FRiverfrontPendingBulletImpact> PendingBulletImpacts;
    TArray<FRiverfrontPendingGrenade> PendingGrenades;
    TArray<FRiverfrontMeleeDuel> ActiveMeleeDuels;
    TArray<FRiverfrontMeleeBark> MeleeBarks;
    TWeakObjectPtr<ARiverfrontUnit> MortarSupportSquad;
    FRiverfrontMortarMission MortarMission;
    TArray<FRiverfrontQueuedRadio> MortarRadioQueue;
    TMap<FName, int32> LastMortarRadioTake;
    FString MortarRadioCaption;
    double MortarRadioUntil = 0.0;
    double MortarRadioTail = 0.0;
    uint32 NextMortarMissionId = 0;
    ERiverfrontMortarMode MortarMode = ERiverfrontMortarMode::General;
    int32 MortarAmmo = 12;
    double NextMortarFollowAt = 0.0;
    double MortarNextRequestAt = 0.0;
    TWeakObjectPtr<ARiverfrontUnit> SpeakingSquad;
    double NextChatterAt = 0.0;
    double NextVoiceLineAt = 0.0;
    int32 VoicePair = INDEX_NONE;
    int32 LastGrenadeImpactSound = INDEX_NONE;
    bool bVoiceReply = false;
    FVector2D Focus = FVector2D(-4.0, -15.0);
    double Zoom = 1.0;
    double CameraYawOffset = 0.0;
    FVector CameraTarget = FVector::ZeroVector;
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
    bool bCaptureBlackHawk = false;
    bool bCaptureRPG = false;
    bool bCaptureSupportUnits = false;
    bool bCaptureMortar = false;
    bool bCaptureMortarRadio = false;
    bool bCaptureSandbox = false;
    bool bCaptureBound = false;
    bool bCaptureInjury = false;
    bool bCaptureFrag = false;
    bool bCaptureSmoke = false;
    bool bCaptureCoverShowcase = false;
    bool bCaptureFluidMove = false;
    bool bCaptureGunfire = false;
    bool bCaptureWeaponStance = false;
    bool bCaptureVault = false;
    bool bCaptureAT4 = false;
    bool bCaptureTechnical = false;
    bool bCaptureOrdnance = false;
    bool bCaptureVillage = false;
    bool bCaptureCoverDemo = false;
    bool bCaptureProgressDemo = false;
    bool bOppositionAlerted = false;
    bool bEncounterEnded = false;
    bool bBoundOrderMode = false;
    bool bFragOrderMode = false;
    bool bSmokeOrderMode = false;
    bool bSuppressOrderMode = false;
    bool bAT4OrderMode = false;
    bool bSandboxAIEnabled = false;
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
    void DrawOperational(const ARiverfrontController& Controller);
    void DrawBoardMenu(const ARiverfrontController& Controller);
    void DrawSandboxControls(const ARiverfrontController& Controller);
    void DrawShotEffects(const ARiverfrontController& Controller);
    void Text(const FString& Value, FVector2D Point, FLinearColor Color, float Scale, bool bCentered = false);
};

UCLASS()
class ARiverfrontGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARiverfrontGameMode();
    virtual void BeginPlay() override;
};
