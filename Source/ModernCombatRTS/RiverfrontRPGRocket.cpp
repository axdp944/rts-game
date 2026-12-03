#include "RiverfrontRPGRocket.h"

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
constexpr int32 MaxTrailPuffs = 128;
constexpr int32 VertsPerQuad = 4;
constexpr float RPGHalfTurn = static_cast<float>(UE_PI);
}

ARiverfrontRPGRocket::ARiverfrontRPGRocket()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;

    Root = CreateDefaultSubobject<USceneComponent>(TEXT("RocketRoot"));
    SetRootComponent(Root);

    RocketMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PG7VRocket"));
    RocketMesh->SetupAttachment(Root);
    RocketMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    RocketMesh->SetCastShadow(false);
    // Readability scale (2.35x) so the spinning PG-7V warhead and 4 tail fins read unmistakably in flight
    RocketMesh->SetRelativeScale3D(FVector(2.35, 2.35, 2.35));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> RocketAsset(
        TEXT("/Game/Riverfront/Infantry/OPFOR/SM_OPFOR_RPGRocket.SM_OPFOR_RPGRocket"));
    if (RocketAsset.Succeeded())
    {
        RocketMesh->SetStaticMesh(RocketAsset.Object);
    }

    FlameMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RocketFlame"));
    FlameMesh->SetupAttachment(RocketMesh);
    FlameMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FlameMesh->SetCastShadow(false);
    // Tapered glowing flame jet hugging the PG-7V rear nozzle (-X)
    FlameMesh->SetRelativeLocation(FVector(-42.0, 0.0, 0.0));
    FlameMesh->SetRelativeRotation(FRotator(90.0, 0.0, 0.0));
    FlameMesh->SetRelativeScale3D(FVector(0.068, 0.068, 0.44));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeAsset(TEXT("/Engine/BasicShapes/Cone.Cone"));
    if (ConeAsset.Succeeded())
    {
        FlameMesh->SetStaticMesh(ConeAsset.Object);
    }
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> FlameMat(
        TEXT("/Game/Riverfront/Effects/M_RPGFlame.M_RPGFlame"));
    if (FlameMat.Succeeded())
    {
        FlameMesh->SetMaterial(0, FlameMat.Object);
    }

    ExhaustLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("ExhaustLight"));
    ExhaustLight->SetupAttachment(RocketMesh);
    ExhaustLight->SetRelativeLocation(FVector(-32.0, 0.0, 0.0));
    ExhaustLight->SetLightColor(FLinearColor(1.0f, 0.62f, 0.18f));
    ExhaustLight->SetIntensity(8500.0f);
    ExhaustLight->SetAttenuationRadius(520.0f);
    ExhaustLight->SetCastShadows(false);

    // TrailMesh stays in world coordinates (set absolute location/rotation) so smoke hangs in the air behind the rocket
    TrailMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("SmokeTrail"));
    TrailMesh->SetupAttachment(Root);
    TrailMesh->SetAbsolute(true, true, true);
    TrailMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    TrailMesh->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> SmokeMat(
        TEXT("/Game/Riverfront/Effects/M_RPGImpact.M_RPGImpact"));
    if (SmokeMat.Succeeded())
    {
        TrailMesh->SetMaterial(0, SmokeMat.Object);
    }
}

void ARiverfrontRPGRocket::Launch(const FVector& InStart, const FVector& InTarget, double InFlightTime)
{
    bIsAT4 = false;
    StartPos = InStart;
    TargetPos = InTarget;
    FlightTime = FMath::Max(0.14, InFlightTime);
    Elapsed = 0.0;
    NextPuffAt = 0.0;
    bImpacted = false;

    const FVector Dir = (TargetPos - StartPos).GetSafeNormal();
    SetActorLocationAndRotation(StartPos, Dir.Rotation());
    TrailMesh->SetWorldLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);

    // Initialize quad mesh buffers for up to MaxTrailPuffs crisp billowing smoke puffs.
    // Seed bounds along StartPos..TargetPos so Unreal never frustum-culls the trail!
    TArray<int32> Indices;
    Indices.Reserve(MaxTrailPuffs * 6);
    Vertices.Init(StartPos, MaxTrailPuffs * VertsPerQuad);
    if (Vertices.Num() >= 2)
    {
        Vertices[1] = TargetPos;
    }
    LocalUV.SetNum(MaxTrailPuffs * VertsPerQuad);
    MetaUV.Init(FVector2D::ZeroVector, MaxTrailPuffs * VertsPerQuad);
    Colors.Init(FLinearColor::Transparent, MaxTrailPuffs * VertsPerQuad);
    for (int32 i = 0; i < MaxTrailPuffs; ++i)
    {
        const int32 Base = i * VertsPerQuad;
        // Alternate between smoke tile A (0..0.5, 0..0.5) and smoke tile B (0.5..1, 0..0.5)
        const double U0 = (i % 2 == 0) ? 0.005 : 0.505;
        const double U1 = (i % 2 == 0) ? 0.495 : 0.995;
        LocalUV[Base + 0] = FVector2D(U0, 0.005);
        LocalUV[Base + 1] = FVector2D(U1, 0.005);
        LocalUV[Base + 2] = FVector2D(U1, 0.495);
        LocalUV[Base + 3] = FVector2D(U0, 0.495);
        Indices.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
    }
    TrailMesh->SetBoundsScale(6.0f);
    TrailMesh->CreateMeshSection_LinearColor(0, Vertices, Indices, {}, LocalUV, MetaUV, {}, {}, Colors, {}, false);
    SetLifeSpan(static_cast<float>(FlightTime + 0.55));
}

void ARiverfrontRPGRocket::LaunchAT4(const FVector& InStart, const FVector& InTarget, double InFlightTime)
{
    if (UStaticMesh* AT4Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Riverfront/Infantry/SM_US_AT4_Rocket.SM_US_AT4_Rocket")))
    {
        RocketMesh->SetStaticMesh(AT4Mesh);
    }
    // Crisp aerodynamic readability scale (1.85x) so the rapidly spinning 84mm steel/yellow HEAT dart reads cleanly until impact
    RocketMesh->SetRelativeScale3D(FVector(1.85, 1.85, 1.85));
    FlameMesh->SetRelativeLocation(FVector(-34.0, 0.0, 0.0));
    Launch(InStart, InTarget, InFlightTime);
    bIsAT4 = true;
}

void ARiverfrontRPGRocket::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Elapsed += FMath::Min(DeltaSeconds, 0.05f);

    if (!bImpacted)
    {
        const double Progress = FMath::Clamp(Elapsed / FlightTime, 0.0, 1.0);
        // Razor-straight rocket trajectory (no lofted grenade arc!)
        const FVector Pos = FMath::Lerp(StartPos, TargetPos, Progress);
        const FVector Dir = (TargetPos - StartPos).GetSafeNormal();
        SetActorLocationAndRotation(Pos, Dir.Rotation());
        // Visible aerodynamic fin-stabilized spin around the rocket's flight axis (+X)
        const double SpinRate = bIsAT4 ? 1620.0 : 1440.0;
        RocketMesh->SetRelativeRotation(FRotator(0.0, 0.0, FMath::Fmod(Elapsed * SpinRate, 360.0)));

        // Crisp glowing rocket motor flame cone (PG-7V sustained sustainer vs AT4 bright propellant base glow tapering into sleek tracer)
        const float Flicker = FMath::FRandRange(0.88f, 1.25f);
        if (bIsAT4)
        {
            const float Burn = static_cast<float>(FMath::Clamp(1.0 - Elapsed / 0.28, 0.0, 1.0));
            const float GlowS = FMath::Max(0.32f, Burn);
            FlameMesh->SetRelativeScale3D(FVector(0.058 * GlowS * Flicker, 0.058 * GlowS * Flicker, 0.36 * GlowS * Flicker));
            ExhaustLight->SetIntensity((1600.0f + 6800.0f * Burn) * Flicker);
        }
        else
        {
            FlameMesh->SetRelativeScale3D(FVector(0.072 * Flicker, 0.072 * Flicker, 0.44 * Flicker));
            ExhaustLight->SetIntensity(8500.0f * Flicker);
        }

        // Emit thin wispy white-silver vapor trail + subtle undulating air-distortion shimmer wake all the way until impact!
        while (Elapsed >= NextPuffAt && Puffs.Num() < MaxTrailPuffs)
        {
            const double T = FMath::Clamp(NextPuffAt / FlightTime, 0.0, 1.0);
            const FVector PuffPos = FMath::Lerp(StartPos, TargetPos, T) - Dir * 26.0;
            if (bIsAT4)
            {
                // Alternate delicate white-silver vapor wisps with subtle translucent air-distortion shimmer waves
                const bool bShimmerWave = (Puffs.Num() % 2 == 1);
                Puffs.Add({
                    PuffPos,
                    FVector(FMath::FRandRange(-8.0f, 8.0f), FMath::FRandRange(-8.0f, 8.0f), FMath::FRandRange(6.0f, 16.0f)),
                    NextPuffAt,
                    bShimmerWave ? FMath::FRandRange(0.24f, 0.36f) : FMath::FRandRange(0.34f, 0.50f),
                    bShimmerWave ? FMath::FRandRange(9.0f, 13.5f) : FMath::FRandRange(4.5f, 7.5f),
                    bShimmerWave ? FMath::FRandRange(28.0f, 42.0f) : FMath::FRandRange(15.0f, 23.0f),
                    FMath::FRandRange(-RPGHalfTurn, RPGHalfTurn),
                    FMath::FRand(),
                    bShimmerWave,
                });
                NextPuffAt += 0.009;
            }
            else
            {
                Puffs.Add({
                    PuffPos,
                    FVector(FMath::FRandRange(-14.0f, 14.0f), FMath::FRandRange(-14.0f, 14.0f), FMath::FRandRange(10.0f, 26.0f)),
                    NextPuffAt,
                    FMath::FRandRange(0.18f, 0.32f),
                    FMath::FRandRange(6.5f, 10.5f),
                    FMath::FRandRange(20.0f, 32.0f),
                    FMath::FRandRange(-RPGHalfTurn, RPGHalfTurn),
                    FMath::FRand(),
                    false,
                });
                NextPuffAt += 0.011;
            }
        }

        if (Progress >= 1.0)
        {
            bImpacted = true;
            RocketMesh->SetVisibility(false, true);
            ExhaustLight->SetIntensity(0.0f);
        }
    }

    // Billboard all active 3D smoke puffs cleanly toward the player camera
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

    for (int32 i = 0; i < MaxTrailPuffs; ++i)
    {
        const int32 Base = i * VertsPerQuad;
        if (!Puffs.IsValidIndex(i))
        {
            for (int32 v = 0; v < VertsPerQuad; ++v) Vertices[Base + v] = FVector::ZeroVector;
            continue;
        }
        const FSmokePuff& Puff = Puffs[i];
        const double Age = Elapsed - Puff.Born;
        if (Age < 0.0 || Age >= Puff.Life)
        {
            for (int32 v = 0; v < VertsPerQuad; ++v) Vertices[Base + v] = FVector::ZeroVector;
            continue;
        }
        const double P = Age / Puff.Life;
        const double Size = FMath::Lerp(Puff.StartSize, Puff.EndSize, FMath::Sqrt(P));
        FVector Center = Puff.Origin + Puff.Drift * Age;
        const double Roll = Puff.Roll + (Puff.bShimmer ? 3.2 : 0.45) * Age;
        FVector AX, AY;
        float Alpha = 0.0f;
        FLinearColor Col;
        double HdrLift = 0.0;
        if (Puff.bShimmer)
        {
            // Rippling supersonic heat/air-distortion shimmer wake trailing the spinning 84mm projectile
            const double Wave = FMath::Sin(Age * 30.0 + Puff.Seed * 18.0);
            Center += (Up * Wave + Right * FMath::Cos(Age * 24.0 + Puff.Seed * 14.0)) * (4.5 * (1.0 - P));
            AX = (Right * FMath::Cos(Roll) + Up * FMath::Sin(Roll)) * (Size * 1.15);
            AY = (-Right * FMath::Sin(Roll) + Up * FMath::Cos(Roll)) * (Size * 0.48);
            const float RippleAlpha = 0.14f + 0.08f * static_cast<float>(FMath::Abs(Wave));
            Alpha = RippleAlpha * FMath::Min(1.0, Age / 0.018) * FMath::Pow(1.0 - P, 1.35);
            Col = FLinearColor(0.90f, 0.96f, 1.00f, Alpha);
            HdrLift = 0.075;
        }
        else
        {
            AX = (Right * FMath::Cos(Roll) + Up * FMath::Sin(Roll)) * Size;
            AY = (-Right * FMath::Sin(Roll) + Up * FMath::Cos(Roll)) * Size;
            const float BaseAlpha = bIsAT4 ? 0.30f : 0.38f;
            Alpha = BaseAlpha * FMath::Min(1.0, Age / 0.02) * FMath::Pow(1.0 - P, 1.45);
            Col = bIsAT4 ? FLinearColor(0.92f, 0.94f, 0.96f, Alpha) : FLinearColor(0.84f, 0.83f, 0.80f, Alpha);
            HdrLift = bIsAT4 ? 0.05 : 0.0;
        }
        const FVector2D Meta(Puff.Seed, HdrLift);

        Vertices[Base + 0] = Center - AX - AY;
        Vertices[Base + 1] = Center + AX - AY;
        Vertices[Base + 2] = Center + AX + AY;
        Vertices[Base + 3] = Center - AX + AY;
        for (int32 v = 0; v < VertsPerQuad; ++v)
        {
            MetaUV[Base + v] = Meta;
            Colors[Base + v] = Col;
        }
    }
    TrailMesh->UpdateMeshSection_LinearColor(0, Vertices, {}, LocalUV, MetaUV, {}, {}, Colors, {});
}
