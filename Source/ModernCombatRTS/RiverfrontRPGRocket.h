#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverfrontRPGRocket.generated.h"

class UPointLightComponent;
class UProceduralMeshComponent;
class UStaticMeshComponent;

enum class ERiverfrontRocketModel : uint8
{
    PG7V,
    AT4,
    AGM114Hellfire,
    Hydra70,
    M406Grenade,
    M430Grenade
};

// 3D ballistic & rocket ordnance projectile (PG-7V RPG, M136 AT-4, AGM-114 Hellfire, Hydra-70 2.75" rocket,
// M406 40x46 mm M203 grenade, M430 40x53 mm Mk 19 grenade) with dedicated authored 3D mesh and volumetric trails.
UCLASS()
class ARiverfrontRPGRocket : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontRPGRocket();
    void Launch(const FVector& InStart, const FVector& InTarget, double InFlightTime);
    void LaunchAT4(const FVector& InStart, const FVector& InTarget, double InFlightTime, float InVisualScale = 1.0f);
    void LaunchHellfire(const FVector& InStart, const FVector& InTarget, double InFlightTime);
    void LaunchHydra(const FVector& InStart, const FVector& InTarget, double InFlightTime);
    void Launch40mmGrenade(const FVector& InStart, const FVector& InTarget, double InFlightTime,
        double InArcHeightCm, bool bHighVelocityMk19);
    virtual void Tick(float DeltaSeconds) override;

private:
    struct FSmokePuff
    {
        FVector Origin;
        FVector Drift;
        double Born;
        double Life;
        double StartSize;
        double EndSize;
        double Roll;
        double Seed;
        bool bShimmer = false;
        bool bFireJet = false;
    };

    UPROPERTY()
    TObjectPtr<USceneComponent> Root;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> RocketMesh;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> FlameMesh;

    UPROPERTY()
    TObjectPtr<UPointLightComponent> ExhaustLight;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> TrailMesh;

    FVector StartPos = FVector::ZeroVector;
    FVector TargetPos = FVector::ZeroVector;
    double FlightTime = 0.35;
    double ArcHeightCm = 0.0;
    FVector LateralWobbleAxis = FVector::ZeroVector;
    double LateralWobbleAmpCm = 0.0;
    double LateralWobbleCycles = 1.0;
    double Elapsed = 0.0;
    double NextPuffAt = 0.0;
    bool bImpacted = false;
    bool bIsAT4 = false;
    ERiverfrontRocketModel RocketModel = ERiverfrontRocketModel::PG7V;
    float AT4VisualScale = 1.0f;

    TArray<FSmokePuff> Puffs;
    TArray<FVector> Vertices;
    TArray<FVector2D> LocalUV;
    TArray<FVector2D> MetaUV;
    TArray<FLinearColor> Colors;
};
