#include "RiverfrontFlare.h"

#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr int32 MaxFlarePuffs = 96;
constexpr int32 FlareVertsPerQuad = 4;
constexpr float FlareHalfTurn = static_cast<float>(UE_PI);
}

ARiverfrontCountermeasureFlare::ARiverfrontCountermeasureFlare()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;

    Root = CreateDefaultSubobject<USceneComponent>(TEXT("FlareRoot"));
    SetRootComponent(Root);

    CoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlareCore"));
    CoreMesh->SetupAttachment(Root);
    CoreMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CoreMesh->SetCastShadow(false);
    CoreMesh->SetRelativeScale3D(FVector(0.42));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereAsset(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (SphereAsset.Succeeded())
    {
        CoreMesh->SetStaticMesh(SphereAsset.Object);
    }
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> FlameMat(
        TEXT("/Game/Riverfront/Effects/M_RPGFlame.M_RPGFlame"));
    if (FlameMat.Succeeded())
    {
        CoreMesh->SetMaterial(0, FlameMat.Object);
    }

    FlareLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FlareLight"));
    FlareLight->SetupAttachment(Root);
    FlareLight->SetLightColor(FLinearColor(1.0f, 0.84f, 0.44f));
    FlareLight->SetIntensity(26000.0f);
    FlareLight->SetAttenuationRadius(1100.0f);
    FlareLight->SetCastShadows(false);

    SmokeMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("FlareSmoke"));
    SmokeMesh->SetupAttachment(Root);
    SmokeMesh->SetAbsolute(true, true, true);
    SmokeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SmokeMesh->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> SmokeMat(
        TEXT("/Game/Riverfront/Effects/M_RPGImpact.M_RPGImpact"));
    if (SmokeMat.Succeeded())
    {
        SmokeMesh->SetMaterial(0, SmokeMat.Object);
    }
}

void ARiverfrontCountermeasureFlare::Launch(const FVector& InStartPos, const FVector& InInitialVelocity, double InBurnDuration)
{
    Position = InStartPos;
    Velocity = InInitialVelocity;
    BurnDuration = FMath::Clamp(InBurnDuration, 2.2, 5.0);
    Elapsed = 0.0;
    NextPuffAt = 0.0;
    bBurnedOut = false;

    SetActorLocation(Position);
    SmokeMesh->SetWorldLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);

    TArray<int32> Indices;
    Indices.Reserve(MaxFlarePuffs * 6);
    Vertices.Init(Position, MaxFlarePuffs * FlareVertsPerQuad);
    if (Vertices.Num() >= 2)
    {
        Vertices[1] = Position + FVector(0.0, 0.0, -2500.0);
    }
    LocalUV.SetNum(MaxFlarePuffs * FlareVertsPerQuad);
    MetaUV.Init(FVector2D::ZeroVector, MaxFlarePuffs * FlareVertsPerQuad);
    Colors.Init(FLinearColor::Transparent, MaxFlarePuffs * FlareVertsPerQuad);
    for (int32 i = 0; i < MaxFlarePuffs; ++i)
    {
        const int32 Base = i * FlareVertsPerQuad;
        const double U0 = (i % 2 == 0) ? 0.005 : 0.505;
        const double U1 = (i % 2 == 0) ? 0.495 : 0.995;
        LocalUV[Base + 0] = FVector2D(U0, 0.005);
        LocalUV[Base + 1] = FVector2D(U1, 0.005);
        LocalUV[Base + 2] = FVector2D(U1, 0.495);
        LocalUV[Base + 3] = FVector2D(U0, 0.495);
        Indices.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
    }
    SmokeMesh->SetBoundsScale(8.0f);
    SmokeMesh->CreateMeshSection_LinearColor(0, Vertices, Indices, {}, LocalUV, MetaUV, {}, {}, Colors, {}, false);
    SetLifeSpan(static_cast<float>(BurnDuration + 2.2));
}

void ARiverfrontCountermeasureFlare::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double Dt = FMath::Min(static_cast<double>(DeltaSeconds), 0.05);
    Elapsed += Dt;

    if (!bBurnedOut)
    {
        // Ballistic gravity + high aerodynamic drag like lightweight burning magnesium MTV countermeasure flares
        const double Drag = FMath::Exp(-1.35 * Dt);
        Velocity.X *= Drag;
        Velocity.Y *= Drag;
        Velocity.Z = Velocity.Z * FMath::Exp(-0.85 * Dt) - 340.0 * Dt;
        Position += Velocity * Dt;
        if (Position.Z < 35.0)
        {
            Position.Z = 35.0;
            Velocity *= 0.35;
        }
        SetActorLocation(Position);

        const double LifeFrac = FMath::Clamp(Elapsed / BurnDuration, 0.0, 1.0);
        const float BurnPower = static_cast<float>(FMath::Min(1.0, Elapsed / 0.08) * FMath::Pow(1.0 - LifeFrac, 0.65));
        const float Flicker = FMath::FRandRange(0.84f, 1.24f);
        CoreMesh->SetRelativeScale3D(FVector(0.36f + 0.24f * BurnPower * Flicker));
        FlareLight->SetIntensity(26000.0f * BurnPower * Flicker);

        while (Elapsed >= NextPuffAt && Puffs.Num() < MaxFlarePuffs)
        {
            // Alternate dense lingering white smoke puffs with hot incandescent halo blooms right around the flare!
            const bool bGlow = (Puffs.Num() % 3 == 0);
            Puffs.Add({
                Position,
                FVector(FMath::FRandRange(-24.0f, 24.0f), FMath::FRandRange(-24.0f, 24.0f), FMath::FRandRange(18.0f, 44.0f)),
                NextPuffAt,
                bGlow ? FMath::FRandRange(0.14f, 0.22f) : FMath::FRandRange(1.35f, 2.05f),
                bGlow ? FMath::FRandRange(48.0f, 68.0f) : FMath::FRandRange(22.0f, 34.0f),
                bGlow ? FMath::FRandRange(88.0f, 120.0f) : FMath::FRandRange(86.0f, 138.0f),
                FMath::FRandRange(-FlareHalfTurn, FlareHalfTurn),
                FMath::FRand(),
                bGlow,
            });
            NextPuffAt += 0.042;
        }

        if (Elapsed >= BurnDuration)
        {
            bBurnedOut = true;
            CoreMesh->SetVisibility(false, true);
            FlareLight->SetIntensity(0.0f);
        }
    }

    const APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
    if (!Controller || Vertices.IsEmpty())
    {
        return;
    }
    FVector ViewLoc;
    FRotator ViewRot;
    Controller->GetPlayerViewPoint(ViewLoc, ViewRot);
    const FRotationMatrix View(ViewRot);
    const FVector Right = View.GetUnitAxis(EAxis::Y);
    const FVector Up = View.GetUnitAxis(EAxis::Z);

    for (int32 i = 0; i < MaxFlarePuffs; ++i)
    {
        const int32 Base = i * FlareVertsPerQuad;
        if (!Puffs.IsValidIndex(i))
        {
            for (int32 v = 0; v < FlareVertsPerQuad; ++v) Vertices[Base + v] = FVector::ZeroVector;
            continue;
        }
        const FFlarePuff& Puff = Puffs[i];
        const double Age = Elapsed - Puff.Born;
        if (Age < 0.0 || Age >= Puff.Life)
        {
            for (int32 v = 0; v < FlareVertsPerQuad; ++v) Vertices[Base + v] = FVector::ZeroVector;
            continue;
        }
        const double P = Age / Puff.Life;
        const double Size = FMath::Lerp(Puff.StartSize, Puff.EndSize, FMath::Sqrt(P));
        const FVector Center = Puff.Origin + Puff.Drift * Age;
        const double Roll = Puff.Roll + 0.35 * Age;
        const FVector AX = (Right * FMath::Cos(Roll) + Up * FMath::Sin(Roll)) * Size;
        const FVector AY = (-Right * FMath::Sin(Roll) + Up * FMath::Cos(Roll)) * Size;

        FLinearColor Col;
        double HdrLift = 0.0;
        if (Puff.bGlowCore)
        {
            const float A = static_cast<float>(0.68 * FMath::Pow(1.0 - P, 1.3));
            Col = FLinearColor(1.0f, 0.90f, 0.56f, A);
            HdrLift = 0.72 * (1.0 - P);
        }
        else
        {
            const float A = static_cast<float>(0.50 * FMath::Min(1.0, Age / 0.04) * FMath::Pow(1.0 - P, 1.25));
            Col = FLinearColor(0.95f, 0.96f, 0.97f, A);
            HdrLift = 0.08 * (1.0 - P);
        }
        const FVector2D Meta(Puff.Seed, HdrLift);

        Vertices[Base + 0] = Center - AX - AY;
        Vertices[Base + 1] = Center + AX - AY;
        Vertices[Base + 2] = Center + AX + AY;
        Vertices[Base + 3] = Center - AX + AY;
        for (int32 v = 0; v < FlareVertsPerQuad; ++v)
        {
            MetaUV[Base + v] = Meta;
            Colors[Base + v] = Col;
        }
    }
    SmokeMesh->UpdateMeshSection_LinearColor(0, Vertices, {}, LocalUV, MetaUV, {}, {}, Colors, {});
}
