#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverfrontFlare.generated.h"

class UPointLightComponent;
class UProceduralMeshComponent;
class UStaticMeshComponent;

// 3D M206/MJU-7 IR Countermeasure Flare dispensed from an AH-64 Apache during break-away / egress:
// blazing white-gold magnesium core, ballistic drag arc, and long billowing white smoke ribbon.
UCLASS()
class ARiverfrontCountermeasureFlare : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontCountermeasureFlare();
    void Launch(const FVector& InStartPos, const FVector& InInitialVelocity, double InBurnDuration = 3.6);
    virtual void Tick(float DeltaSeconds) override;

private:
    struct FFlarePuff
    {
        FVector Origin;
        FVector Drift;
        double Born;
        double Life;
        double StartSize;
        double EndSize;
        double Roll;
        double Seed;
        bool bGlowCore = false;
    };

    UPROPERTY()
    TObjectPtr<USceneComponent> Root;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> CoreMesh;

    UPROPERTY()
    TObjectPtr<UPointLightComponent> FlareLight;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> SmokeMesh;

    FVector Position = FVector::ZeroVector;
    FVector Velocity = FVector::ZeroVector;
    double BurnDuration = 3.6;
    double Elapsed = 0.0;
    double NextPuffAt = 0.0;
    bool bBurnedOut = false;

    TArray<FFlarePuff> Puffs;
    TArray<FVector> Vertices;
    TArray<FVector2D> LocalUV;
    TArray<FVector2D> MetaUV;
    TArray<FLinearColor> Colors;
};
