#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverfrontGrenadeImpact.generated.h"

class UProceduralMeshComponent;

// Presentation only. Impact location and damage are resolved by the controller.
UCLASS()
class ARiverfrontGrenadeImpact : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontGrenadeImpact();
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
        bool bDebris;
    };

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> ParticlesMesh;

    TArray<FParticle> Particles;
    TArray<FVector> Vertices;
    TArray<FVector2D> LocalUV;
    TArray<FVector2D> ParticleUV;
    TArray<FLinearColor> Colors;
    double Elapsed = 0.0;
};
