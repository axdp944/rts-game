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
constexpr int32 MaxTrailPuffs = 320;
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
    RocketModel = ERiverfrontRocketModel::PG7V;
    StartPos = InStart;
    TargetPos = InTarget;
    FlightTime = FMath::Max(0.14, InFlightTime);
    ArcHeightCm = 0.0;
    Elapsed = 0.0;
    NextPuffAt = 0.0;
    bImpacted = false;

    const FVector Delta = TargetPos - StartPos;
    const FVector Dir = Delta.GetSafeNormal();
    // Subtle real-world PG-7V aerodynamic wind-weathercock weave at medium/long ranges (0 at muzzle & impact)
    const double RangeCm = Delta.Size();
    const FVector SideAxis = FVector::CrossProduct(Dir, FVector::UpVector).GetSafeNormal();
    LateralWobbleAxis = SideAxis.IsNearlyZero() ? FVector(0.0, 1.0, 0.0) : SideAxis;
    const double LongRangeFactor = FMath::Clamp((RangeCm - 3200.0) / 11000.0, 0.0, 1.0);
    LateralWobbleAmpCm = (FMath::RandBool() ? 1.0 : -1.0) * FMath::Lerp(6.0, 52.0, LongRangeFactor) * FMath::FRandRange(0.75f, 1.25f);
    LateralWobbleCycles = FMath::FRandRange(1.0f, 1.65f);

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

void ARiverfrontRPGRocket::LaunchAT4(const FVector& InStart, const FVector& InTarget, double InFlightTime, float InVisualScale)
{
    AT4VisualScale = FMath::Clamp(InVisualScale, 0.45f, 2.2f);
    if (UStaticMesh* AT4Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Riverfront/Infantry/SM_US_AT4_Rocket.SM_US_AT4_Rocket")))
    {
        RocketMesh->SetStaticMesh(AT4Mesh);
    }
    // Crisp aerodynamic readability scale (1.85x base * AT4VisualScale: 1.38x for AGM-114 Hellfire, 0.72x for Hydra-70)
    // FlameMesh is a child of RocketMesh so keeping its local offset/scale unmultiplied scales it linearly without double-scaling!
    RocketMesh->SetRelativeScale3D(FVector(1.85 * AT4VisualScale));
    FlameMesh->SetRelativeLocation(FVector(-34.0, 0.0, 0.0));
    Launch(InStart, InTarget, InFlightTime);
    bIsAT4 = true;
    RocketModel = ERiverfrontRocketModel::AT4;
    LateralWobbleAmpCm = 0.0;
}

void ARiverfrontRPGRocket::LaunchHellfire(const FVector& InStart, const FVector& InTarget, double InFlightTime)
{
    AT4VisualScale = 1.0f;
    if (UStaticMesh* HFMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Riverfront/SupportUnits/SM_AGM114_Hellfire.SM_AGM114_Hellfire")))
    {
        RocketMesh->SetStaticMesh(HFMesh);
    }
    // Real 1.63 m AGM-114 Hellfire scaled 1.55x for unmistakable aerial readability (nozzle at -81.5 cm local)
    RocketMesh->SetRelativeScale3D(FVector(1.55));
    FlameMesh->SetRelativeLocation(FVector(-128.0, 0.0, 0.0));
    ExhaustLight->SetRelativeLocation(FVector(-108.0, 0.0, 0.0));
    ExhaustLight->SetAttenuationRadius(1100.0f);
    Launch(InStart, InTarget, InFlightTime);
    RocketModel = ERiverfrontRocketModel::AGM114Hellfire;
    LateralWobbleAmpCm = 0.0;
    SetLifeSpan(static_cast<float>(FlightTime + 1.35));
}

void ARiverfrontRPGRocket::LaunchHydra(const FVector& InStart, const FVector& InTarget, double InFlightTime)
{
    AT4VisualScale = 1.0f;
    if (UStaticMesh* HyMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Riverfront/SupportUnits/SM_Hydra70_Rocket.SM_Hydra70_Rocket")))
    {
        RocketMesh->SetStaticMesh(HyMesh);
    }
    // Real 1.38 m Hydra-70 2.75" rocket scaled 1.35x for clear warhead/motor silhouette (nozzle at -69 cm local)
    RocketMesh->SetRelativeScale3D(FVector(1.35));
    FlameMesh->SetRelativeLocation(FVector(-108.0, 0.0, 0.0));
    ExhaustLight->SetRelativeLocation(FVector(-92.0, 0.0, 0.0));
    ExhaustLight->SetAttenuationRadius(850.0f);
    Launch(InStart, InTarget, InFlightTime);
    RocketModel = ERiverfrontRocketModel::Hydra70;
    LateralWobbleAmpCm = 0.0;
    SetLifeSpan(static_cast<float>(FlightTime + 1.15));
}

void ARiverfrontRPGRocket::Launch40mmGrenade(const FVector& InStart, const FVector& InTarget, double InFlightTime,
    double InArcHeightCm, bool bHighVelocityMk19)
{
    AT4VisualScale = 1.0f;
    const TCHAR* MeshPath = bHighVelocityMk19
        ? TEXT("/Game/Riverfront/Infantry/SM_M430_40mm_Grenade.SM_M430_40mm_Grenade")
        : TEXT("/Game/Riverfront/Infantry/SM_M406_40mm_Grenade.SM_M406_40mm_Grenade");
    if (UStaticMesh* GrenMesh = LoadObject<UStaticMesh>(nullptr, MeshPath))
    {
        RocketMesh->SetStaticMesh(GrenMesh);
    }
    // Hero readability scale (~3.4x on 7.7-8.6 cm 40 mm round -> ~27-29 cm in flight so olive/gold ogive & rifling spin read clearly)
    const double VisScale = bHighVelocityMk19 ? 3.55 : 3.35;
    RocketMesh->SetRelativeScale3D(FVector(VisScale));
    // 40 mm grenades are unpowered ballistic shells (NOT rockets) — disable flame cone & exhaust point light!
    FlameMesh->SetVisibility(false);
    ExhaustLight->SetIntensity(0.0f);
    ExhaustLight->SetVisibility(false);

    Launch(InStart, InTarget, InFlightTime);
    RocketModel = bHighVelocityMk19 ? ERiverfrontRocketModel::M430Grenade : ERiverfrontRocketModel::M406Grenade;
    ArcHeightCm = FMath::Max(0.0, InArcHeightCm);
    LateralWobbleAmpCm = 0.0;

    // Align immediately to initial ballistic departure tangent (matches elevated Mk 19 / M203 barrel!)
    const FVector LaunchTangent = ((TargetPos - StartPos) + FVector(0.0, 0.0, ArcHeightCm)).GetSafeNormal();
    if (!LaunchTangent.IsNearlyZero())
    {
        SetActorLocationAndRotation(StartPos, LaunchTangent.Rotation());
    }

    // Crisp, realistic 40 mm muzzle propellant smoke puff at departure (NO giant rocket backblast!)
    for (int32 m = 0; m < 6; ++m)
    {
        const FVector PuffOrigin = StartPos + LaunchTangent * (8.0 + m * 14.0);
        const FVector Drift = LaunchTangent * FMath::FRandRange(40.0f, 110.0f)
            + FVector(FMath::FRandRange(-20.0f, 20.0f), FMath::FRandRange(-20.0f, 20.0f), FMath::FRandRange(14.0f, 38.0f));
        Puffs.Add({
            PuffOrigin,
            Drift,
            0.0,
            FMath::FRandRange(0.42f, 0.66f),
            bHighVelocityMk19 ? FMath::FRandRange(15.0f, 22.0f) : FMath::FRandRange(12.0f, 18.0f),
            bHighVelocityMk19 ? FMath::FRandRange(52.0f, 76.0f) : FMath::FRandRange(40.0f, 60.0f),
            FMath::FRandRange(-RPGHalfTurn, RPGHalfTurn),
            FMath::FRand(),
            false,
            false,
        });
    }
    SetLifeSpan(static_cast<float>(FlightTime + 0.80));
    TrailMesh->SetBoundsScale(8.0f);
}

void ARiverfrontRPGRocket::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Elapsed += FMath::Min(DeltaSeconds, 0.05f);

    const bool bIs40mmGrenade = (RocketModel == ERiverfrontRocketModel::M406Grenade || RocketModel == ERiverfrontRocketModel::M430Grenade);

    auto SampleTrajectory = [&](double T, FVector& OutPos, FVector& OutTangent)
    {
        const double ClampedT = FMath::Clamp(T, 0.0, 1.0);
        if (bIs40mmGrenade)
        {
            OutPos = FMath::Lerp(StartPos, TargetPos, ClampedT)
                + FVector(0.0, 0.0, ArcHeightCm * ClampedT * (1.0 - ClampedT));
            OutTangent = ((TargetPos - StartPos)
                + FVector(0.0, 0.0, ArcHeightCm * (1.0 - 2.0 * ClampedT))).GetSafeNormal();
        }
        else
        {
            const double WobbleEnv = FMath::Sin(ClampedT * UE_PI);
            const double Wobble = LateralWobbleAmpCm * WobbleEnv * FMath::Sin(ClampedT * UE_PI * LateralWobbleCycles);
            OutPos = FMath::Lerp(StartPos, TargetPos, ClampedT) + LateralWobbleAxis * Wobble;
            OutTangent = (TargetPos - StartPos).GetSafeNormal();
        }
    };

    if (!bImpacted)
    {
        const double Progress = FMath::Clamp(Elapsed / FlightTime, 0.0, 1.0);
        FVector Pos, Dir;
        SampleTrajectory(Progress, Pos, Dir);
        SetActorLocationAndRotation(Pos, Dir.Rotation());
        // Visible aerodynamic spin (Hellfire flies stabilized on cruciform wings; 40 mm grenades & rockets spin fast!)
        const double SpinRate = (RocketModel == ERiverfrontRocketModel::AGM114Hellfire)
            ? 90.0
            : (RocketModel == ERiverfrontRocketModel::M430Grenade ? 2450.0
            : (RocketModel == ERiverfrontRocketModel::M406Grenade ? 1850.0
            : (bIsAT4 ? 1620.0 : 1440.0)));
        RocketMesh->SetRelativeRotation(FRotator(0.0, 0.0, FMath::Fmod(Elapsed * SpinRate, 360.0)));

        // Sustained blazing propulsion flame cone for powered rockets/missiles only (NEVER on 40 mm grenades!)
        if (!bIs40mmGrenade)
        {
            const float Flicker = FMath::FRandRange(0.86f, 1.24f);
            if (RocketModel == ERiverfrontRocketModel::AGM114Hellfire)
            {
                FlameMesh->SetRelativeScale3D(FVector(0.19f * Flicker, 0.19f * Flicker, 1.85f * Flicker));
                ExhaustLight->SetIntensity(20000.0f * Flicker);
            }
            else if (RocketModel == ERiverfrontRocketModel::Hydra70)
            {
                FlameMesh->SetRelativeScale3D(FVector(0.14f * Flicker, 0.14f * Flicker, 1.38f * Flicker));
                ExhaustLight->SetIntensity(13500.0f * Flicker);
            }
            else if (bIsAT4)
            {
                const float Burn = static_cast<float>(FMath::Clamp(1.0 - Elapsed / 0.34, 0.0, 1.0));
                const float GlowS = FMath::Max(0.36f, Burn);
                FlameMesh->SetRelativeScale3D(FVector(0.058 * GlowS * Flicker, 0.058 * GlowS * Flicker, 0.36 * GlowS * Flicker));
                ExhaustLight->SetIntensity((1600.0f + 6800.0f * Burn) * AT4VisualScale * Flicker);
            }
            else
            {
                FlameMesh->SetRelativeScale3D(FVector(0.072 * Flicker, 0.072 * Flicker, 0.44 * Flicker));
                ExhaustLight->SetIntensity(8500.0f * Flicker);
            }
        }

        // Emit continuous trail puffs along the exact trajectory
        while (Elapsed >= NextPuffAt && Puffs.Num() < MaxTrailPuffs)
        {
            const double T = FMath::Clamp(NextPuffAt / FlightTime, 0.0, 1.0);
            FVector SamplePos, SampleDir;
            SampleTrajectory(T, SamplePos, SampleDir);
            if (bIs40mmGrenade)
            {
                // Continuous, delicate wispy pale ballistic vapor / air-wake ribbon trailing the spinning 40 mm grenade
                const bool bMk19 = (RocketModel == ERiverfrontRocketModel::M430Grenade);
                const FVector VaporPos = SamplePos - SampleDir * 14.0;
                const bool bAirShimmer = (Puffs.Num() % 4 == 2);
                Puffs.Add({
                    VaporPos,
                    FVector(FMath::FRandRange(-6.0f, 6.0f), FMath::FRandRange(-6.0f, 6.0f), FMath::FRandRange(4.0f, 11.0f)),
                    NextPuffAt,
                    bAirShimmer ? FMath::FRandRange(0.32f, 0.46f) : FMath::FRandRange(0.44f, 0.64f),
                    bMk19 ? FMath::FRandRange(7.8f, 10.8f) : FMath::FRandRange(6.4f, 9.0f),
                    bMk19 ? FMath::FRandRange(19.0f, 29.0f) : FMath::FRandRange(15.5f, 23.0f),
                    FMath::FRandRange(-RPGHalfTurn, RPGHalfTurn),
                    FMath::FRand(),
                    bAirShimmer,
                    false,
                });
                NextPuffAt += bMk19 ? 0.0055 : 0.0065;
            }
            else if (RocketModel == ERiverfrontRocketModel::AGM114Hellfire || RocketModel == ERiverfrontRocketModel::Hydra70)
            {
                const bool bHF = (RocketModel == ERiverfrontRocketModel::AGM114Hellfire);
                const double TailBack = bHF ? 132.0 : 98.0;
                const FVector NozzlePos = SamplePos - SampleDir * TailBack;
                // Alternate hot orange-gold propulsion fire-tail puffs with thick billowing white-grey exhaust smoke!
                const bool bFire = (Puffs.Num() % 3 == 0);
                Puffs.Add({
                    NozzlePos,
                    FVector(FMath::FRandRange(-20.0f, 20.0f), FMath::FRandRange(-20.0f, 20.0f), FMath::FRandRange(12.0f, 34.0f)),
                    NextPuffAt,
                    bFire ? (bHF ? 0.12 : 0.10) : (bHF ? FMath::FRandRange(0.78f, 1.15f) : FMath::FRandRange(0.62f, 0.92f)),
                    bFire ? (bHF ? 34.0 : 22.0) : (bHF ? FMath::FRandRange(24.0f, 34.0f) : FMath::FRandRange(15.0f, 23.0f)),
                    bFire ? (bHF ? 58.0 : 38.0) : (bHF ? FMath::FRandRange(84.0f, 128.0f) : FMath::FRandRange(54.0f, 84.0f)),
                    FMath::FRandRange(-RPGHalfTurn, RPGHalfTurn),
                    FMath::FRand(),
                    false,
                    bFire,
                });
                NextPuffAt += bHF ? 0.007 : 0.008;
            }
            else if (bIsAT4)
            {
                const FVector PuffPos = SamplePos - SampleDir * 26.0;
                // Alternate delicate white-silver vapor wisps with subtle translucent air-distortion shimmer waves
                const bool bShimmerWave = (Puffs.Num() % 2 == 1);
                Puffs.Add({
                    PuffPos,
                    FVector(FMath::FRandRange(-8.0f, 8.0f), FMath::FRandRange(-8.0f, 8.0f), FMath::FRandRange(6.0f, 16.0f)),
                    NextPuffAt,
                    bShimmerWave ? FMath::FRandRange(0.24f, 0.36f) : FMath::FRandRange(0.34f, 0.50f),
                    bShimmerWave ? FMath::FRandRange(9.0f, 13.5f) * AT4VisualScale : FMath::FRandRange(4.5f, 7.5f) * AT4VisualScale,
                    bShimmerWave ? FMath::FRandRange(28.0f, 42.0f) * AT4VisualScale : FMath::FRandRange(15.0f, 23.0f) * AT4VisualScale,
                    FMath::FRandRange(-RPGHalfTurn, RPGHalfTurn),
                    FMath::FRand(),
                    bShimmerWave,
                    false,
                });
                NextPuffAt += 0.009;
            }
            else
            {
                const FVector PuffPos = SamplePos - SampleDir * 26.0;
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
        if (Puff.bFireJet)
        {
            // Blazing orange-white rocket motor propulsion fire tail streaming behind Hellfire / Hydra-70!
            AX = (Right * FMath::Cos(Roll) + Up * FMath::Sin(Roll)) * Size;
            AY = (-Right * FMath::Sin(Roll) + Up * FMath::Cos(Roll)) * Size;
            Alpha = static_cast<float>(0.85 * FMath::Pow(1.0 - P, 1.25));
            Col = FLinearColor(1.0f, FMath::Lerp(0.74f, 0.38f, static_cast<float>(P)), 0.14f, Alpha);
            HdrLift = 0.80 * (1.0 - P);
        }
        else if (Puff.bShimmer)
        {
            // Subtle aerodynamic vapor / heat shimmer wake trailing spinning projectiles
            const double Wave = FMath::Sin(Age * 30.0 + Puff.Seed * 18.0);
            Center += (Up * Wave + Right * FMath::Cos(Age * 24.0 + Puff.Seed * 14.0)) * ((bIs40mmGrenade ? 2.2 : 4.5) * (1.0 - P));
            AX = (Right * FMath::Cos(Roll) + Up * FMath::Sin(Roll)) * (Size * 1.15);
            AY = (-Right * FMath::Sin(Roll) + Up * FMath::Cos(Roll)) * (Size * 0.52);
            const float RippleAlpha = bIs40mmGrenade
                ? (0.10f + 0.04f * static_cast<float>(FMath::Abs(Wave)))
                : (0.14f + 0.08f * static_cast<float>(FMath::Abs(Wave)));
            Alpha = RippleAlpha * FMath::Min(1.0, Age / 0.018) * FMath::Pow(1.0 - P, 1.35);
            Col = FLinearColor(0.90f, 0.94f, 0.98f, Alpha);
            HdrLift = bIs40mmGrenade ? 0.02 : 0.075;
        }
        else
        {
            AX = (Right * FMath::Cos(Roll) + Up * FMath::Sin(Roll)) * Size;
            AY = (-Right * FMath::Sin(Roll) + Up * FMath::Cos(Roll)) * Size;
            const bool bAirOrdnance = (RocketModel == ERiverfrontRocketModel::AGM114Hellfire || RocketModel == ERiverfrontRocketModel::Hydra70);
            const bool bMuzzlePuff = bIs40mmGrenade && (Puff.Born <= 0.001);
            const float BaseAlpha = bAirOrdnance
                ? 0.56f
                : (bIs40mmGrenade
                    ? (bMuzzlePuff ? 0.48f : (RocketModel == ERiverfrontRocketModel::M430Grenade ? 0.30f : 0.26f))
                    : (bIsAT4 ? 0.30f : 0.38f));
            Alpha = BaseAlpha * FMath::Min(1.0, Age / 0.02) * FMath::Pow(1.0 - P, 1.30);
            Col = bAirOrdnance
                ? FLinearColor(0.92f, 0.90f, 0.87f, Alpha)
                : (bIs40mmGrenade
                    ? (bMuzzlePuff ? FLinearColor(0.86f, 0.85f, 0.82f, Alpha) : FLinearColor(0.93f, 0.95f, 0.97f, Alpha))
                    : (bIsAT4 ? FLinearColor(0.92f, 0.94f, 0.96f, Alpha) : FLinearColor(0.84f, 0.83f, 0.80f, Alpha)));
            HdrLift = bAirOrdnance ? (0.14 * (1.0 - P)) : (bIs40mmGrenade ? (bMuzzlePuff ? 0.04 : 0.035) : (bIsAT4 ? 0.05 : 0.0));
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
