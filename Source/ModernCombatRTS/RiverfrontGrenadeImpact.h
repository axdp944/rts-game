#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverfrontGrenadeImpact.generated.h"

class ARiverfrontEnvironment;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
struct FRiverfrontShotEffect;
enum class ERiverfrontImpactSurface : uint8;

enum class ERiverfrontImpactStyle : uint8
{
    Grenade40mm,
    RPGShrapnel,
    RPGBackblast,
    HandGrenade,
    SmokeIgnition,
    AT4Backblast,
    AT4MuzzlePuff,
    AT4Impact,
    HydraImpact,
    TechnicalFireball,
    GlassShatter,
    Mortar81mm,
    Artillery155mm
};

// Presentation only. Impact location and damage are resolved by the controller.
UCLASS()
class ARiverfrontGrenadeImpact : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontGrenadeImpact();
    void SetStyle(ERiverfrontImpactStyle InStyle) { Style = InStyle; }
    void SetDirection(const FVector& InDirection) { BlastDir = InDirection.IsNearlyZero() ? FVector::ForwardVector : InDirection.GetSafeNormal(); }
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

private:
    struct FParticle
    {
        FVector Velocity;
        FLinearColor Tint;
        double Delay;
        double Life;
        double StartSize;
        double EndSize;
        double Aspect;
        double Roll;
        double Spin;
        double Seed;
        float ShaderMode; // <0.35: HD smoke, 0.35..0.72: fireball, >=0.72: shrapnel/spark
        bool bBallistic;  // true for shrapnel/debris aligned along velocity
        FVector InitialOffset = FVector::ZeroVector;
    };

    struct FVolPlume
    {
        FVector BaseOffset = FVector::ZeroVector;
        FLinearColor Tint = FLinearColor::White;
        double Delay = 0.0;
        double Life = 2.0;
        double StartHalfSize = 180.0;
        double EndHalfSize = 310.0;
        double AspectY = 1.05;
        double TimeExponent = 0.84;
        float HdrGain = 1.0f;
        bool bMirrorX = false;
    };

    struct FShockRing
    {
        double Delay = 0.0;
        double Life = 0.45;
        double StartRadius = 40.0;
        double EndRadius = 480.0;
        double Yaw = 0.0;
        FLinearColor Tint = FLinearColor(1.0f, 0.94f, 0.84f, 0.78f);
    };

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> ParticlesMesh;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> FireballFlipbookMesh;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> DirtFlipbookMesh;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> ShockwaveMesh;

    UPROPERTY()
    TObjectPtr<UPointLightComponent> BlastLight;

    ERiverfrontImpactStyle Style = ERiverfrontImpactStyle::Grenade40mm;
    FVector BlastDir = FVector::ForwardVector;
    TArray<FParticle> Particles;
    TArray<FVector> Vertices;
    TArray<FVector2D> LocalUV;
    TArray<FVector2D> ParticleUV;
    TArray<FLinearColor> Colors;

    TArray<FVolPlume> FireballPlumes;
    TArray<FVector> FireVerts;
    TArray<FVector2D> FireUV0;
    TArray<FVector2D> FireUV1;
    TArray<FLinearColor> FireCols;

    TArray<FVolPlume> DirtPlumes;
    TArray<FVector> DirtVerts;
    TArray<FVector2D> DirtUV0;
    TArray<FVector2D> DirtUV1;
    TArray<FLinearColor> DirtCols;

    TArray<FShockRing> ShockRings;
    TArray<FVector> ShockVerts;
    TArray<FVector2D> ShockUV0;
    TArray<FLinearColor> ShockCols;

    double Elapsed = 0.0;
    float PeakLightIntensity = 0.0f;
    double LightDuration = 0.22;
};

// 3D M67 / RGD-5 frag or M18 smoke hand grenade actor: high-arc lob over cover walls,
// 2 dampened ground bounces + deceleration roll during its ground fuse before detonation/ignition.
UCLASS()
class ARiverfrontHandGrenade : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontHandGrenade();
    void Launch(const FVector& InStart, const FVector& InLandPos, const FVector& InRestPos,
        double InFlightTime, double InFuseTime, bool bInOpfor,
        UMaterialInterface* BodyMaterial, UMaterialInterface* MetalMaterial,
        bool bInSmoke = false, UMaterialInterface* BandMaterial = nullptr);
    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY()
    TObjectPtr<USceneComponent> Root;

    UPROPERTY()
    TObjectPtr<USceneComponent> GrenadeBodyPivot;

    UPROPERTY()
    TObjectPtr<UStaticMesh> SphereMeshAsset;

    UPROPERTY()
    TObjectPtr<UStaticMesh> CylinderMeshAsset;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> BodyMesh;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> FuzeNeckMesh;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> SpoonMesh;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> BandMesh;

    UPROPERTY()
    TObjectPtr<UPointLightComponent> FuseGlint;

    FVector StartPos = FVector::ZeroVector;
    FVector LandPos = FVector::ZeroVector;
    FVector RestPos = FVector::ZeroVector;
    double ArcPeakHeight = 460.0;
    double FlightTime = 1.0;
    double FuseTime = 1.1;
    double Elapsed = 0.0;
    double ThrowYaw = 0.0;
    bool bIsSmoke = false;
    bool bLaunched = false;
};

// Dynamic animated M18 smoke screen actor: resting smoking canister + 26 soft translucent
// billowing puffs (Bloom 0..2.8s -> Active Drift 2.8..17.0s -> Dissipate 17.0..20.5s)
// registered live with ARiverfrontEnvironment for LOS blocking (>14 m) and SmokeScreen concealment.
UCLASS()
class ARiverfrontSmokeCloud : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontSmokeCloud();
    void Initialize(ARiverfrontEnvironment* InEnvironment, const FVector& InOriginWorld, FVector2D InThrowDir);
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    struct FPuffState
    {
        FVector LocalTarget = FVector::ZeroVector;   // Curtain-space target in metres (X = depth, Y = width, Z = height)
        FVector BaseScale = FVector::OneVector;      // Base ellipsoid scale (BasicShapes/Sphere diameter = 1 m)
        FLinearColor Tint = FLinearColor::White;
        double Delay = 0.0;
        double CyclePeriod = 6.5;
        double CyclePhase = 0.0;
        double SpinYawSpeed = 8.0;
        double SpinPitchSpeed = 4.0;
        double BaseYaw = 0.0;
        float PeakOpacity = 0.34f;
        bool bVentPlume = false;
    };

    UPROPERTY()
    TObjectPtr<USceneComponent> Root;

    UPROPERTY()
    TObjectPtr<USceneComponent> CanisterPivot;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> CanisterBodyMesh;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> CanisterBandMesh;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> CanisterCapMesh;

    UPROPERTY()
    TObjectPtr<UStaticMesh> SphereMeshAsset;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> PuffMeshes;

    UPROPERTY()
    TArray<TObjectPtr<UMaterialInstanceDynamic>> PuffMaterials;

    TWeakObjectPtr<ARiverfrontEnvironment> Environment;
    TArray<FPuffState> PuffStates;
    FVector OriginWorld = FVector::ZeroVector;
    FVector2D CurtainForward = FVector2D(1.0, 0.0);
    FVector2D CurtainRight = FVector2D(0.0, 1.0);
    FVector2D WindDir = FVector2D(0.35, 0.94);
    uint32 CloudId = 0;
    double Elapsed = 0.0;
    bool bInitialized = false;
    bool bRegisteredInEnv = false;
};

// Pooled 3D surface-matched bullet impact dust/smoke puffs, tiny falling spall/dirt chips,
// and wispy rifle muzzle barrel smoke (replaces flat 2D yellow impact orbs).
UCLASS()
class ARiverfrontBulletPuffSystem : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontBulletPuffSystem();
    void Initialize(ARiverfrontEnvironment* InEnvironment);
    void SpawnBulletImpact(const FVector& WorldPosCm, const FVector& SurfaceNormal, ERiverfrontImpactSurface Surface);
    void SpawnMuzzleWisp(const FVector& MuzzlePosCm, const FVector& ShotDir);
    void UpdateWorldShotEffects(const TArray<FRiverfrontShotEffect>& Shots, double Now,
        const FVector& CameraPos, const FVector& CameraRight, const FVector& CameraUp);
    void ClearAll();
    virtual void Tick(float DeltaSeconds) override;

private:
    struct FBullPuff
    {
        FVector Origin = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        FLinearColor Tint = FLinearColor::White;
        double Age = 10.0;
        double Life = 0.36;
        double StartScale = 0.16;
        double EndScale = 0.58;
        double BaseRoll = 0.0;
        double RollSpeed = 35.0;
        float PeakOpacity = 0.45f;
        bool bActive = false;
    };

    struct FBullChip
    {
        FVector Origin = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        FVector BaseScale = FVector(0.03);
        FRotator Rot = FRotator::ZeroRotator;
        FRotator Spin = FRotator::ZeroRotator;
        double Age = 10.0;
        double Life = 0.30;
        bool bActive = false;
    };

    UPROPERTY()
    TObjectPtr<USceneComponent> Root;

    UPROPERTY()
    TObjectPtr<UStaticMesh> PlaneMeshAsset;

    UPROPERTY()
    TObjectPtr<UStaticMesh> CubeMeshAsset;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> PuffMeshes;

    UPROPERTY()
    TArray<TObjectPtr<UMaterialInstanceDynamic>> PuffMaterials;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> ChipMeshes;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> DirtChipMat;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> ConcreteChipMat;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> WoodChipMat;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> SparkChipMat;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> WorldShotMesh;

    TArray<FVector> ShotVerts;
    TArray<int32> ShotTris;
    TArray<FVector2D> ShotUV0;
    TArray<FVector2D> ShotUV1;
    TArray<FLinearColor> ShotCols;
    int32 PrevActiveShotQuads = 0;
    bool bWorldShotSectionCreated = false;
    static constexpr int32 MaxWorldShotQuads = 512;

    TArray<FBullPuff> Puffs;
    TArray<FBullChip> Chips;
    int32 NextPuffIndex = 0;
    int32 NextChipIndex = 0;
    bool bInitialized = false;
};

// Physical discarded single-use M136 AT4 launcher tube: released after recoil, falls under gravity,
// tumbles gently, bounces once on the terrain grass, and comes to rest beside the shooter.
UCLASS()
class ARiverfrontDroppedTube : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontDroppedTube();
    void Drop(ARiverfrontEnvironment* InEnvironment, const FTransform& StartTransform,
        const FVector& TossVelocityCm, const FRotator& AngularVelDeg);
    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY()
    TObjectPtr<USceneComponent> Root;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> TubeMesh;

    TWeakObjectPtr<ARiverfrontEnvironment> Environment;
    FVector Velocity = FVector::ZeroVector;
    FRotator AngularVel = FRotator::ZeroRotator;
    int32 BounceCount = 0;
    bool bResting = false;
    bool bDropped = false;
};

// Flying, tumbling 3D vehicle part (hood, door, tailgate, wheel, DShK) blasted off during catastrophic destruction.
UCLASS()
class ARiverfrontVehicleDebris : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontVehicleDebris();
    void LaunchPiece(ARiverfrontEnvironment* InEnvironment, UStaticMesh* InMesh, const FTransform& StartTransform,
        const FVector& InitialVelocityCm, const FRotator& AngularVelDeg, double GroundOffsetCm = 14.0,
        bool bTrailSmoke = true, const FRotator& InRestPitchRoll = FRotator::ZeroRotator);
    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY()
    TObjectPtr<USceneComponent> Root;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> PieceMesh;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> SmokeTrailMeshes;

    UPROPERTY()
    TArray<TObjectPtr<UMaterialInstanceDynamic>> SmokeTrailMids;

    struct FTrailPuff
    {
        FVector WorldPos = FVector::ZeroVector;
        double Age = 10.0;
        double Life = 0.85;
        double StartScale = 0.35;
        double EndScale = 1.45;
        bool bActive = false;
    };

    TArray<FTrailPuff> TrailPuffs;
    int32 NextTrailIdx = 0;
    double NextTrailSpawnAt = 0.0;
    double Elapsed = 0.0;
    TWeakObjectPtr<ARiverfrontEnvironment> Environment;
    FVector Velocity = FVector::ZeroVector;
    FRotator AngularVel = FRotator::ZeroRotator;
    FRotator RestPitchRoll = FRotator::ZeroRotator;
    double GroundOffset = 14.0;
    int32 BounceCount = 0;
    bool bTrail = true;
    bool bResting = false;
    bool bLaunched = false;
};
