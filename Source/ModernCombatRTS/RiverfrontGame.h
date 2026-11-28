#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RiverfrontWeaponEffects.h"
#include "RiverfrontGame.generated.h"

class ACameraActor;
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
};

UCLASS()
class ARiverfrontController : public APlayerController
{
    GENERATED_BODY()

public:
    ARiverfrontController();
    void SetUpRiverfront(ARiverfrontEnvironment* InEnvironment);
    virtual void PlayerTick(float DeltaSeconds) override;
    const TArray<TObjectPtr<ARiverfrontUnit>>& GetUnits() const { return Units; }
    const ARiverfrontUnit* GetSelected() const { return Selected; }
    const TArray<FRiverfrontShotEffect>& GetShotEffects() const { return ShotEffects; }
    int32 GetActiveCount(ERiverfrontSide Side) const;
    bool HasCombatStarted() const { return bOppositionAlerted; }
    bool HasEncounterEnded() const { return bEncounterEnded; }
    const FString& GetNotice() const { return Notice; }
    const FRiverfrontShipment& GetShipment() const { return Shipment; }
    bool IsOperationalMapOpen() const { return bOperational; }
    bool IsLowAngle() const { return bLowAngle; }
    bool IsInspectingSquad() const { return bLowAngle && Zoom <= 0.24; }
    bool IsExitButtonHovered() const;
    int32 SoldierAtCursor(const ARiverfrontUnit& Unit) const;
    ERiverfrontMortarMode GetMortarMode() const { return MortarMode; }
    int32 GetMortarAmmo() const { return MortarAmmo; }
    FString GetMortarDetail() const;
    FString GetMortarStatus() const;
    bool GetMortarAimPoint(FVector& Point) const;
    const FString& GetMortarRadioCaption() const { return MortarRadioCaption; }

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
    void RestartEncounter();
    void ToggleOperationalMap();
    void UpdateCamera(float DeltaSeconds, bool bSnap = false);
    void RunCapture(float DeltaSeconds);
    void RunCombatCapture();
    void RunSquadCapture();
    void RunInfantryArtCapture();
    void RunHumveeCapture();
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
    void ApplyCombatDamage(ARiverfrontUnit& Target, const ARiverfrontUnit* Source, int32 Damage);
    void LoadWeaponAudio();
    USoundBase* PlaySpatialTake(const TArray<TObjectPtr<USoundBase>>& Bank, int32& Last,
        const FVector& Position, float Volume, USoundAttenuation* Attenuation);
    void PlayVolleyEffects(ARiverfrontUnit& Attacker, ARiverfrontUnit& Target, double Now);
    void UpdateCombatPresentation(double Now);
    void EmitShot(ARiverfrontUnit& Attacker, const ARiverfrontUnit& Target, int32 SoldierIndex, double Now, int32 AudioVariation = 0);
    void LaunchGrenade(ARiverfrontUnit& Attacker, ARiverfrontUnit& Target, int32 SoldierIndex, double Now, int32 Damage = 6);
    void ResolveGrenadeImpacts(double Now);
    ARiverfrontUnit* FindGuardTarget(const ARiverfrontUnit& Unit) const;

    UPROPERTY()
    TObjectPtr<ARiverfrontEnvironment> Environment;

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
    TObjectPtr<USoundBase> ArmorFireSound;

    UPROPERTY()
    TArray<TObjectPtr<USoundBase>> AutomaticFireSounds;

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
    TArray<FRiverfrontPendingGrenade> PendingGrenades;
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
    double CaptureTime = 0.0;
    double NextFrameCapture = 0.0;
    int32 FrameIndex = 0;
    int32 CaptureStage = 0;
    int32 ReviewSoldier = INDEX_NONE;
    FString CaptureDirectory;
    FString Notice;
    bool bLowAngle = false;
    bool bOperational = false;
    bool bCaptureFrames = false;
    bool bCaptureGrenadeFrames = false;
    bool bCaptureCombat = false;
    bool bCaptureSquad = false;
    bool bCaptureInfantryArt = false;
    bool bCaptureHumvee = false;
    bool bCaptureMortar = false;
    bool bCaptureMortarRadio = false;
    bool bOppositionAlerted = false;
    bool bEncounterEnded = false;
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
