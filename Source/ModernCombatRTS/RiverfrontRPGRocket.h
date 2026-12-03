#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverfrontRPGRocket.generated.h"

class UPointLightComponent;
class UProceduralMeshComponent;
class UStaticMeshComponent;

// 3D PG-7V RPG rocket flying on a flat high-velocity trajectory with glowing exhaust flame
// and a continuous 3D turbulent smoke trail.
UCLASS()
class ARiverfrontRPGRocket : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontRPGRocket();
    void Launch(const FVector& InStart, const FVector& InTarget, double InFlightTime);
    void LaunchAT4(const FVector& InStart, const FVector& InTarget, double InFlightTime);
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
    double Elapsed = 0.0;
    double NextPuffAt = 0.0;
    bool bImpacted = false;
    bool bIsAT4 = false;

    TArray<FSmokePuff> Puffs;
    TArray<FVector> Vertices;
    TArray<FVector2D> LocalUV;
    TArray<FVector2D> MetaUV;
    TArray<FLinearColor> Colors;
};
