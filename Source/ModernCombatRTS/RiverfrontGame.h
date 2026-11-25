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
    void TickCombat();
    void ApplyCombatDamage(ARiverfrontUnit& Target, const ARiverfrontUnit* Source, int32 Damage);
    void LoadWeaponAudio();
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
    TObjectPtr<USoundBase> GrenadeImpactSound;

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
    TWeakObjectPtr<ARiverfrontUnit> SpeakingSquad;
    double NextChatterAt = 0.0;
    double NextVoiceLineAt = 0.0;
    int32 VoicePair = INDEX_NONE;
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
    bool bCaptureCombat = false;
    bool bCaptureSquad = false;
    bool bCaptureInfantryArt = false;
    bool bCaptureHumvee = false;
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
