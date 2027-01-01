#include "RiverfrontGrenadeImpact.h"

#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "RiverfrontCombat.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontWeaponEffects.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr int32 QuadVerts = 4;
constexpr float HalfTurn = static_cast<float>(UE_PI);
}

ARiverfrontGrenadeImpact::ARiverfrontGrenadeImpact()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
    ParticlesMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("ImpactParticles"));
    SetRootComponent(ParticlesMesh);
    ParticlesMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ParticlesMesh->SetCastShadow(false);
    ParticlesMesh->SetCanEverAffectNavigation(false);
    ParticlesMesh->SetTranslucentSortPriority(3);

    FireballFlipbookMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("VolumetricFireball"));
    FireballFlipbookMesh->SetupAttachment(ParticlesMesh);
    FireballFlipbookMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FireballFlipbookMesh->SetCastShadow(false);
    FireballFlipbookMesh->SetCanEverAffectNavigation(false);
    FireballFlipbookMesh->SetTranslucentSortPriority(2);

    DirtFlipbookMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("VolumetricDirtPlume"));
    DirtFlipbookMesh->SetupAttachment(ParticlesMesh);
    DirtFlipbookMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DirtFlipbookMesh->SetCastShadow(false);
    DirtFlipbookMesh->SetCanEverAffectNavigation(false);
    DirtFlipbookMesh->SetTranslucentSortPriority(1);

    ShockwaveMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("GroundShockwave"));
    ShockwaveMesh->SetupAttachment(ParticlesMesh);
    ShockwaveMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ShockwaveMesh->SetCastShadow(false);
    ShockwaveMesh->SetCanEverAffectNavigation(false);
    ShockwaveMesh->SetTranslucentSortPriority(0);

    BlastLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BlastFlashLight"));
    BlastLight->SetupAttachment(ParticlesMesh);
    BlastLight->SetRelativeLocation(FVector(0.0, 0.0, 110.0));
    BlastLight->SetLightColor(FLinearColor(1.0f, 0.56f, 0.16f));
    BlastLight->SetIntensity(0.0f);
    BlastLight->SetAttenuationRadius(1500.0f);
    BlastLight->SetCastShadows(false);

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> HDMat(
        TEXT("/Game/Riverfront/Effects/M_RPGImpact.M_RPGImpact"));
    if (HDMat.Succeeded())
    {
        ParticlesMesh->SetMaterial(0, HDMat.Object);
    }
    else
    {
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> FallbackMat(
            TEXT("/Game/Riverfront/Effects/M_GrenadeImpact.M_GrenadeImpact"));
        if (FallbackMat.Succeeded())
        {
            ParticlesMesh->SetMaterial(0, FallbackMat.Object);
        }
    }

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> FireFlipMat(
        TEXT("/Game/Riverfront/Effects/M_ExplosionFlipbook.M_ExplosionFlipbook"));
    if (FireFlipMat.Succeeded())
    {
        FireballFlipbookMesh->SetMaterial(0, FireFlipMat.Object);
    }
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> DirtFlipMat(
        TEXT("/Game/Riverfront/Effects/M_ExplosionDirtFlipbook.M_ExplosionDirtFlipbook"));
    if (DirtFlipMat.Succeeded())
    {
        DirtFlipbookMesh->SetMaterial(0, DirtFlipMat.Object);
    }
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShockMat(
        TEXT("/Game/Riverfront/Effects/M_ExplosionShockwave.M_ExplosionShockwave"));
    if (ShockMat.Succeeded())
    {
        ShockwaveMesh->SetMaterial(0, ShockMat.Object);
    }
}

void ARiverfrontGrenadeImpact::BeginPlay()
{
    Super::BeginPlay();
    if (!ParticlesMesh->GetMaterial(0))
    {
        Destroy();
        return;
    }

    FRandomStream Random(FMath::Rand());
    const auto Direction = [&Random]()
    {
        const double Angle = Random.FRandRange(0.0f, 2.0f * HalfTurn);
        return FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0);
    };

    // Spawns gravity-curved parabolic fiery ember heads trailed by slender tapering pale-grey smoke ribbons (Refs 06 & 07!)
    // Replaces cartoon straight spiky starburst needles with authentic ballistic arcing debris fountains.
    const auto AddArcingEmberTrails = [&](int32 TrailCount, double MinHSpd, double MaxHSpd,
        double MinVz, double MaxVz, int32 RibbonPuffs, double StartZ, double MaxStartDelay)
    {
        for (int32 t = 0; t < TrailCount; ++t)
        {
            const double Angle = (static_cast<double>(t) / FMath::Max(1, TrailCount)) * 2.0 * HalfTurn
                + Random.FRandRange(-0.32f, 0.32f);
            const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
            const double HSpd = Random.FRandRange(static_cast<float>(MinHSpd), static_cast<float>(MaxHSpd));
            const double Vz = Random.FRandRange(static_cast<float>(MinVz), static_cast<float>(MaxVz));
            const FVector ArcVel = Dir * HSpd + FVector(0.0, 0.0, Vz);
            const FVector StartPos = Dir * Random.FRandRange(22.0f, 68.0f) + FVector(0.0, 0.0, StartZ + Random.FRandRange(8.0f, 42.0f));
            const double T0 = Random.FRandRange(0.015f, static_cast<float>(MaxStartDelay));
            const double ArcLife = Random.FRandRange(0.68f, 1.28f);

            // 1) Crisp compact glowing orange-gold ember head (NEVER a 2 m cartoon needle!)
            Particles.Add({ArcVel,
                FLinearColor(1.0f, Random.FRandRange(0.32f, 0.56f), 0.04f, 1.0f),
                T0, ArcLife * 0.78,
                Random.FRandRange(16.0f, 24.0f), Random.FRandRange(6.0f, 11.0f),
                0.28, 0.0, 0.0, Random.FRand(), 0.94f, true, StartPos});

            // 2) Tapering chain of slender translucent pale-grey smoke puffs tracing the parabolic arc behind the ember!
            for (int32 p = 1; p <= RibbonPuffs; ++p)
            {
                const double Frac = static_cast<double>(p) / static_cast<double>(RibbonPuffs + 1);
                const float Shade = Random.FRandRange(0.72f, 0.86f);
                const float Alpha = static_cast<float>(Random.FRandRange(0.30f, 0.44f) * (1.0 - 0.35 * Frac));
                const double VelScale = 1.0 - 0.24 * Frac;
                Particles.Add({ArcVel * VelScale,
                    FLinearColor(Shade, Shade * 0.99f, Shade * 0.97f, Alpha),
                    T0 + p * 0.036, ArcLife * (0.95 + 0.22 * Frac),
                    Random.FRandRange(18.0f, 28.0f) * (1.0 + 0.35 * Frac),
                    Random.FRandRange(44.0f, 74.0f) * (1.0 + 0.45 * Frac),
                    0.26, 0.0, 0.0, Random.FRand(), 0.08f, true, StartPos});
            }
        }
    };

    const auto AddDarkDebrisSpecks = [&](int32 Count, double MinSpd, double MaxSpd, double MinVz, double MaxVz, double StartZ)
    {
        for (int32 i = 0; i < Count; ++i)
        {
            const FVector Dir = Direction();
            const FVector Vel = Dir * Random.FRandRange(static_cast<float>(MinSpd), static_cast<float>(MaxSpd))
                + FVector(0.0, 0.0, Random.FRandRange(static_cast<float>(MinVz), static_cast<float>(MaxVz)));
            Particles.Add({Vel,
                FLinearColor(0.11f, 0.10f, 0.09f, 0.94f),
                Random.FRandRange(0.0f, 0.04f), Random.FRandRange(0.50f, 1.10f),
                Random.FRandRange(9.0f, 17.0f), Random.FRandRange(6.0f, 11.0f),
                0.58, 0.0, 0.0, Random.FRand(), 0.78f, true,
                Dir * Random.FRandRange(12.0f, 48.0f) + FVector(0.0, 0.0, StartZ)});
        }
    };

    if (Style == ERiverfrontImpactStyle::RPGBackblast)
    {
        SetLifeSpan(2.1f);
        PeakLightIntensity = 12000.0f;
        LightDuration = 0.14;
        Particles.Reserve(26);
        // Backblast flash core
        for (int32 i = 0; i < 4; ++i)
        {
            Particles.Add({Direction() * Random.FRandRange(40, 130) + FVector(0, 0, Random.FRandRange(15, 70)),
                FLinearColor(1.0f, 0.62f, 0.18f, 0.92f), 0.0, Random.FRandRange(0.08f, 0.16f),
                Random.FRandRange(22, 42), Random.FRandRange(68, 105), 1.0,
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-1.5f, 1.5f), Random.FRand(), 0.50f, false});
        }
        // Compact venturi backblast smoke plume (dissipates crisply)
        for (int32 i = 0; i < 10; ++i)
        {
            const float Shade = Random.FRandRange(0.48f, 0.72f);
            Particles.Add({Direction() * Random.FRandRange(60, 210) + FVector(0, 0, Random.FRandRange(30, 125)),
                FLinearColor(Shade, Shade * 0.98f, Shade * 0.94f, Random.FRandRange(0.42f, 0.64f)),
                Random.FRandRange(0.0f, 0.05f), Random.FRandRange(0.48f, 0.95f), Random.FRandRange(18, 36),
                Random.FRandRange(68, 120), Random.FRandRange(0.85f, 1.15f),
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-0.9f, 0.9f), Random.FRand(), 0.10f, false});
        }
        // Venturi hot sparks
        for (int32 i = 0; i < 8; ++i)
        {
            Particles.Add({Direction() * Random.FRandRange(240, 560) + FVector(0, 0, Random.FRandRange(40, 190)),
                FLinearColor(1.0f, 0.74f, 0.28f, 0.98f), 0.0, Random.FRandRange(0.10f, 0.24f),
                Random.FRandRange(24, 42), 8.0, 0.22, 0.0, 0.0, Random.FRand(), 0.92f, true});
        }
    }
    else if (Style == ERiverfrontImpactStyle::AT4Backblast)
    {
        // Reference Photo 9 (media_1796168780522_8810b22c.jpg) & Photo 10:
        // Narrow supersonic neck behind venturi -> HUGE blazing fiery orange-yellow + sunlit white smoke backblast
        // directed STRICTLY backward along MainDir (-ShotDir) so the shooter stays 100% clear & unobscured!
        SetLifeSpan(2.2f);
        PeakLightIntensity = 28000.0f;
        LightDuration = 0.24;
        const FVector MainDir = BlastDir.IsNearlyZero() ? FVector(-1.0, 0.0, 0.0) : BlastDir.GetSafeNormal();
        const FVector SideA = FVector::CrossProduct(MainDir, FVector::UpVector).IsNearlyZero()
            ? FVector::RightVector
            : FVector::CrossProduct(MainDir, FVector::UpVector).GetSafeNormal();
        const FVector SideB = FVector::CrossProduct(SideA, MainDir).GetSafeNormal();
        if (BlastLight)
        {
            BlastLight->SetRelativeLocation(MainDir * 155.0);
            BlastLight->SetLightColor(FLinearColor(1.0f, 0.68f, 0.24f));
        }
        auto ConeDir = [&](double MaxSpreadDeg)
        {
            const double SpreadRad = FMath::DegreesToRadians(Random.FRandRange(0.0f, static_cast<float>(MaxSpreadDeg)));
            const double Azim = Random.FRandRange(0.0f, 2.0f * HalfTurn);
            return (MainDir * FMath::Cos(SpreadRad)
                + (SideA * FMath::Cos(Azim) + SideB * FMath::Sin(Azim)) * FMath::Sin(SpreadRad)).GetSafeNormal();
        };

        Particles.Reserve(76);
        // 1) Crisp narrow supersonic jet neck right out of the flared rear venturi (never wider than 22 cm near nozzle!)
        for (int32 i = 0; i < 8; ++i)
        {
            const double OffsetD = Random.FRandRange(18.0f, 52.0f);
            const bool bHotNeck = (i < 4);
            Particles.Add({ConeDir(9.0) * Random.FRandRange(620, 1020),
                bHotNeck ? FLinearColor(1.0f, 0.86f, 0.48f, 0.90f) : FLinearColor(0.95f, 0.94f, 0.90f, 0.68f),
                0.0, Random.FRandRange(0.14f, 0.26f),
                Random.FRandRange(10, 16), Random.FRandRange(24, 38), Random.FRandRange(0.85f, 1.15f),
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-1.4f, 1.4f), Random.FRand(),
                bHotNeck ? 0.50f : 0.08f, false, MainDir * OffsetD});
        }
        // 2) Blazing incandescent golden-orange-white fiery backblast core strictly 0.9 m .. 4.2 m behind venturi (Photo 9!)
        for (int32 i = 0; i < 20; ++i)
        {
            const double OffsetD = Random.FRandRange(88.0f, 175.0f);
            const double Azim = Random.FRandRange(0.0f, 2.0f * HalfTurn);
            const FVector Lat = (SideA * FMath::Cos(Azim) + SideB * FMath::Sin(Azim)) * Random.FRandRange(0.0f, 36.0f);
            const bool bWhiteHot = (i < 8);
            const FLinearColor FireTint = bWhiteHot
                ? FLinearColor(1.0f, Random.FRandRange(0.84f, 0.97f), Random.FRandRange(0.46f, 0.68f), 0.98f)
                : FLinearColor(1.0f, Random.FRandRange(0.56f, 0.78f), Random.FRandRange(0.16f, 0.34f), 0.96f);
            Particles.Add({ConeDir(30.0) * Random.FRandRange(540, 1280) + FVector(0, 0, Random.FRandRange(-10, 45)),
                FireTint,
                Random.FRandRange(0.0f, 0.03f), Random.FRandRange(0.24f, 0.46f),
                Random.FRandRange(34, 58), Random.FRandRange(92, 155), Random.FRandRange(0.86f, 1.16f),
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-1.6f, 1.6f), Random.FRand(),
                0.52f, false, MainDir * OffsetD + Lat});
        }
        // 3) Sunlit white/warm-cream turbulent backblast smoke fan strictly behind the neck (NEVER overlaps shooter!)
        for (int32 i = 0; i < 34; ++i)
        {
            const bool bInnerFan = (i < 14);
            const double OffsetD = bInnerFan ? Random.FRandRange(95.0f, 165.0f) : Random.FRandRange(135.0f, 225.0f);
            const double Azim = Random.FRandRange(0.0f, 2.0f * HalfTurn);
            const FVector Lat = (SideA * FMath::Cos(Azim) + SideB * FMath::Sin(Azim)) * Random.FRandRange(8.0f, 48.0f);
            const double ConeAngle = bInnerFan ? 26.0 : 38.0;
            const double Speed = bInnerFan ? Random.FRandRange(480, 940) : Random.FRandRange(720, 1460);
            const float White = Random.FRandRange(0.95f, 1.00f);
            Particles.Add({ConeDir(ConeAngle) * Speed + FVector(0, 0, Random.FRandRange(10, 60)),
                FLinearColor(White, White * 0.99f, White * 0.95f, Random.FRandRange(0.76f, 0.92f)),
                Random.FRandRange(0.0f, 0.04f), Random.FRandRange(1.05f, 1.85f),
                bInnerFan ? Random.FRandRange(34, 52) : Random.FRandRange(44, 68),
                bInnerFan ? Random.FRandRange(102, 152) : Random.FRandRange(135, 195),
                Random.FRandRange(0.85f, 1.18f),
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-0.9f, 0.9f), Random.FRand(),
                0.08f, false, MainDir * OffsetD + Lat});
        }
        // 4) Fast rearward glowing propellant sparks shooting strictly backward out of the venturi
        for (int32 i = 0; i < 14; ++i)
        {
            Particles.Add({ConeDir(32.0) * Random.FRandRange(720, 1520) + FVector(0, 0, Random.FRandRange(-20, 110)),
                FLinearColor(1.0f, Random.FRandRange(0.74f, 0.94f), 0.34f, 0.98f),
                0.0, Random.FRandRange(0.14f, 0.30f),
                Random.FRandRange(28, 52), 10.0, 0.18, 0.0, 0.0, Random.FRand(),
                0.92f, true, MainDir * Random.FRandRange(35.0f, 80.0f)});
        }
    }
    else if (Style == ERiverfrontImpactStyle::AT4MuzzlePuff)
    {
        // Reference Photo 9 (media_1796168780522_8810b22c.jpg):
        // Compact crisp cool-white / pale-blue-white mushroom cloud pushing strictly horizontally FORWARD
        // in front of the muzzle bumper (~45-75 cm max diameter, ZERO overlap on shooter or forward hand!)
        SetLifeSpan(1.05f);
        PeakLightIntensity = 6000.0f;
        LightDuration = 0.08;
        const FVector MainDir = BlastDir.IsNearlyZero() ? FVector::ForwardVector : BlastDir.GetSafeNormal();
        const FVector SideA = FVector::CrossProduct(MainDir, FVector::UpVector).IsNearlyZero()
            ? FVector::RightVector
            : FVector::CrossProduct(MainDir, FVector::UpVector).GetSafeNormal();
        const FVector SideB = FVector::CrossProduct(SideA, MainDir).GetSafeNormal();
        if (BlastLight)
        {
            BlastLight->SetRelativeLocation(MainDir * 35.0);
        }
        Particles.Reserve(18);
        // 1) Compact horizontal muzzle stem right ahead of bumper (never reaches back to shooter)
        for (int32 i = 0; i < 4; ++i)
        {
            const double Azim = Random.FRandRange(0.0f, 2.0f * HalfTurn);
            const FVector Radial = SideA * FMath::Cos(Azim) + SideB * FMath::Sin(Azim);
            Particles.Add({MainDir * Random.FRandRange(140, 260) + Radial * Random.FRandRange(20, 52),
                FLinearColor(0.90f, 0.94f, 1.00f, Random.FRandRange(0.68f, 0.84f)),
                0.0, Random.FRandRange(0.42f, 0.64f),
                Random.FRandRange(10, 15), Random.FRandRange(22, 32), Random.FRandRange(0.88f, 1.12f),
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-1.0f, 1.0f), Random.FRand(),
                0.08f, false, MainDir * Random.FRandRange(10.0f, 24.0f)});
        }
        // 2) Crisp cool-white horizontal forward mushroom cap (~55-74 cm total width, cleanly 0.45..1.25 m ahead of muzzle!)
        for (int32 i = 0; i < 12; ++i)
        {
            const double Azim = (i / 12.0) * 2.0 * HalfTurn + Random.FRandRange(-0.22f, 0.22f);
            const FVector Radial = SideA * FMath::Cos(Azim) + SideB * FMath::Sin(Azim);
            const FVector Vel = MainDir * Random.FRandRange(130, 270) + Radial * Random.FRandRange(92, 178) + FVector(0, 0, Random.FRandRange(4, 24));
            const float Cool = Random.FRandRange(0.90f, 0.97f);
            Particles.Add({Vel,
                FLinearColor(Cool * 0.96f, Cool * 0.99f, 1.00f, Random.FRandRange(0.72f, 0.88f)),
                Random.FRandRange(0.0f, 0.025f), Random.FRandRange(0.50f, 0.84f),
                Random.FRandRange(15, 22), Random.FRandRange(30, 44), Random.FRandRange(0.88f, 1.14f),
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-1.1f, 1.1f), Random.FRand(),
                0.08f, false, MainDir * Random.FRandRange(30.0f, 54.0f) + Radial * Random.FRandRange(4.0f, 14.0f)});
        }
        // 3) Brief crisp front exit spark flash strictly forward of muzzle
        for (int32 i = 0; i < 2; ++i)
        {
            Particles.Add({MainDir * Random.FRandRange(180, 320),
                FLinearColor(1.0f, 0.84f, 0.46f, 0.92f), 0.0, Random.FRandRange(0.06f, 0.10f),
                Random.FRandRange(12, 20), Random.FRandRange(28, 42), 1.0,
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-1.2f, 1.2f), Random.FRand(),
                0.50f, false, MainDir * Random.FRandRange(14.0f, 28.0f)});
        }
    }
    else if (Style == ERiverfrontImpactStyle::AT4Impact)
    {
        // Devastating 84 mm HEAT anti-armor detonation: sculpted high-contrast volumetric fireball
        // + flanking dust geyser + organic billowing misty ground skirt + 16 high-arcing ember/smoke ribbons!
        SetLifeSpan(3.5f);
        PeakLightIntensity = 110000.0f;
        LightDuration = 0.36;
        if (BlastLight)
        {
            BlastLight->SetAttenuationRadius(2100.0f);
            BlastLight->SetLightColor(FLinearColor(1.0f, 0.54f, 0.14f));
        }

        FireballPlumes.Add({FVector(0.0, 0.0, -24.0), FLinearColor(1.0f, 0.98f, 0.96f, 0.96f),
            0.0, 2.95, 265.0, 480.0, 1.14, 0.78, 1.15f, Random.FRand() < 0.5f});
        FireballPlumes.Add({Direction() * 105.0 + FVector(0.0, 0.0, 10.0), FLinearColor(0.96f, 0.95f, 0.94f, 0.84f),
            0.16, 3.15, 200.0, 395.0, 1.20, 0.82, 0.95f, Random.FRand() < 0.5f});

        DirtPlumes.Add({Direction() * 92.0 + FVector(0.0, 0.0, -20.0), FLinearColor(0.94f, 0.92f, 0.89f, 0.82f),
            0.03, 2.65, 220.0, 415.0, 1.24, 0.80, 0.85f, false});

        // Organic billowing pale-grey misty ground dust skirt (Ref 06!)
        ShockRings.Add({0.0, 0.92, 65.0, 740.0, Random.FRandRange(0.0f, 2.0f * HalfTurn), FLinearColor(0.86f, 0.84f, 0.80f, 0.62f)});
        ShockRings.Add({0.10, 1.25, 90.0, 620.0, Random.FRandRange(0.0f, 2.0f * HalfTurn), FLinearColor(0.76f, 0.74f, 0.70f, 0.46f)});

        Particles.Reserve(130);
        // Tight volumetric core flash (0.10 s, NO spiky needles!)
        for (int32 i = 0; i < 4; ++i)
        {
            Particles.Add({Direction() * Random.FRandRange(10, 55) + FVector(0, 0, Random.FRandRange(20, 85)),
                FLinearColor(1.0f, 0.64f, 0.16f, 0.94f),
                0.0, Random.FRandRange(0.09f, 0.14f),
                Random.FRandRange(70, 110), Random.FRandRange(165, 235), 1.0,
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-1.2f, 1.2f), Random.FRand(), 0.52f, false});
        }
        AddArcingEmberTrails(16, 360.0, 920.0, 520.0, 1080.0, 5, 24.0, 0.09);
        AddDarkDebrisSpecks(26, 260.0, 960.0, 320.0, 860.0, 20.0);
    }
    else if (Style == ERiverfrontImpactStyle::HydraImpact)
    {
        // Scaled-down AT4-style detonation (~62% scale) matching 2.75" Hydra-70 rocket warhead impacts:
        // crisp volumetric fireball + flanking dust geyser + billowing ground skirt + snappy arcing ember ribbons!
        SetLifeSpan(2.85f);
        PeakLightIntensity = 68000.0f;
        LightDuration = 0.26;
        if (BlastLight)
        {
            BlastLight->SetAttenuationRadius(1450.0f);
            BlastLight->SetLightColor(FLinearColor(1.0f, 0.56f, 0.16f));
        }

        FireballPlumes.Add({FVector(0.0, 0.0, -16.0), FLinearColor(1.0f, 0.98f, 0.96f, 0.94f),
            0.0, 2.35, 165.0, 300.0, 1.14, 0.78, 1.08f, Random.FRand() < 0.5f});
        FireballPlumes.Add({Direction() * 64.0 + FVector(0.0, 0.0, 6.0), FLinearColor(0.96f, 0.95f, 0.94f, 0.80f),
            0.12, 2.45, 125.0, 245.0, 1.20, 0.82, 0.90f, Random.FRand() < 0.5f});

        DirtPlumes.Add({Direction() * 58.0 + FVector(0.0, 0.0, -14.0), FLinearColor(0.94f, 0.92f, 0.89f, 0.78f),
            0.03, 2.15, 138.0, 260.0, 1.24, 0.80, 0.82f, false});

        ShockRings.Add({0.0, 0.75, 42.0, 460.0, Random.FRandRange(0.0f, 2.0f * HalfTurn), FLinearColor(0.86f, 0.84f, 0.80f, 0.56f)});
        ShockRings.Add({0.08, 0.98, 56.0, 390.0, Random.FRandRange(0.0f, 2.0f * HalfTurn), FLinearColor(0.76f, 0.74f, 0.70f, 0.42f)});

        Particles.Reserve(85);
        for (int32 i = 0; i < 3; ++i)
        {
            Particles.Add({Direction() * Random.FRandRange(8, 36) + FVector(0, 0, Random.FRandRange(12, 54)),
                FLinearColor(1.0f, 0.64f, 0.16f, 0.92f),
                0.0, Random.FRandRange(0.08f, 0.12f),
                Random.FRandRange(44, 68), Random.FRandRange(105, 148), 1.0,
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-1.2f, 1.2f), Random.FRand(), 0.52f, false});
        }
        AddArcingEmberTrails(10, 240.0, 620.0, 340.0, 720.0, 5, 14.0, 0.07);
        AddDarkDebrisSpecks(16, 180.0, 640.0, 210.0, 580.0, 12.0);
    }
    else if (Style == ERiverfrontImpactStyle::RPGShrapnel)
    {
        // RPG-7 shaped-charge warhead blast (Ref 08 panels 1-3!): punchy golden-in-charcoal cauliflower fireball
        // + organic ground dust skirt + 10 parabolic arcing fiery ember & pale-grey smoke-ribbon trails!
        SetLifeSpan(3.05f);
        PeakLightIntensity = 82000.0f;
        LightDuration = 0.28;
        if (BlastLight)
        {
            BlastLight->SetAttenuationRadius(1750.0f);
            BlastLight->SetLightColor(FLinearColor(1.0f, 0.52f, 0.12f));
        }

        FireballPlumes.Add({FVector(0.0, 0.0, -48.0), FLinearColor(1.0f, 0.98f, 0.96f, 0.95f),
            0.0, 2.75, 215.0, 395.0, 1.14, 0.78, 1.05f, Random.FRand() < 0.5f});
        DirtPlumes.Add({Direction() * 68.0 + FVector(0.0, 0.0, -48.0), FLinearColor(0.94f, 0.92f, 0.89f, 0.76f),
            0.03, 2.45, 190.0, 355.0, 1.22, 0.80, 0.75f, Random.FRand() < 0.5f});
        ShockRings.Add({0.0, 0.82, 55.0, 540.0, Random.FRandRange(0.0f, 2.0f * HalfTurn), FLinearColor(0.84f, 0.82f, 0.78f, 0.56f)});

        Particles.Reserve(90);
        for (int32 i = 0; i < 3; ++i)
        {
            Particles.Add({Direction() * Random.FRandRange(10, 45) + FVector(0, 0, Random.FRandRange(0, 55)),
                FLinearColor(1.0f, 0.62f, 0.14f, 0.94f),
                0.0, Random.FRandRange(0.08f, 0.13f),
                Random.FRandRange(58, 88), Random.FRandRange(135, 195), 1.0,
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-1.2f, 1.2f), Random.FRand(), 0.52f, false});
        }
        AddArcingEmberTrails(10, 320.0, 820.0, 460.0, 920.0, 5, -18.0, 0.07);
        AddDarkDebrisSpecks(22, 220.0, 840.0, 260.0, 740.0, -24.0);
    }
    else if (Style == ERiverfrontImpactStyle::HandGrenade)
    {
        // M67 / RGD-5 fragmentation hand grenade: tight volumetric flash + crisp billowing earth/smoke geyser
        // + organic ground dust puff + fast shrapnel specks & 6 snappy arcing ember trails (ZERO cartoon needles!)
        SetLifeSpan(2.75f);
        PeakLightIntensity = 52000.0f;
        LightDuration = 0.18;
        if (BlastLight)
        {
            BlastLight->SetAttenuationRadius(1350.0f);
            BlastLight->SetLightColor(FLinearColor(1.0f, 0.68f, 0.24f));
        }

        DirtPlumes.Add({FVector::ZeroVector, FLinearColor(0.92f, 0.90f, 0.88f, 0.90f),
            0.0, 2.45, 155.0, 305.0, 1.28, 0.78, 0.90f, Random.FRand() < 0.5f});
        FireballPlumes.Add({FVector(0.0, 0.0, 0.0), FLinearColor(1.0f, 0.95f, 0.90f, 0.82f),
            0.0, 0.92, 85.0, 165.0, 0.95, 0.70, 1.05f, Random.FRand() < 0.5f});
        ShockRings.Add({0.0, 0.68, 38.0, 380.0, Random.FRandRange(0.0f, 2.0f * HalfTurn), FLinearColor(0.84f, 0.82f, 0.78f, 0.50f)});

        Particles.Reserve(64);
        for (int32 i = 0; i < 3; ++i)
        {
            Particles.Add({Direction() * Random.FRandRange(8, 36) + FVector(0, 0, Random.FRandRange(15, 55)),
                FLinearColor(1.0f, 0.68f, 0.20f, 0.92f), 0.0, Random.FRandRange(0.07f, 0.11f),
                Random.FRandRange(38, 62), Random.FRandRange(92, 138), 1.0,
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-1.4f, 1.4f), Random.FRand(), 0.52f, false});
        }
        AddArcingEmberTrails(6, 260.0, 680.0, 380.0, 740.0, 4, 16.0, 0.05);
        AddDarkDebrisSpecks(22, 220.0, 780.0, 200.0, 620.0, 14.0);
    }
    else if (Style == ERiverfrontImpactStyle::SmokeIgnition)
    {
        // Subtle M18 smoke canister ignition pop: soft wispy white-silver puffs, zero blast flash or shrapnel
        SetLifeSpan(1.9f);
        PeakLightIntensity = 0.0f;
        LightDuration = 0.10;
        Particles.Reserve(16);
        for (int32 i = 0; i < 16; ++i)
        {
            const float Shade = Random.FRandRange(0.76f, 0.94f);
            Particles.Add({Direction() * Random.FRandRange(35, 165) + FVector(12, 6, Random.FRandRange(85, 225)),
                FLinearColor(Shade * 0.98f, Shade, Shade * 1.02f, Random.FRandRange(0.32f, 0.52f)),
                Random.FRandRange(0.0f, 0.12f), Random.FRandRange(0.85f, 1.65f),
                Random.FRandRange(22, 42), Random.FRandRange(96, 165), Random.FRandRange(0.88f, 1.15f),
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-0.55f, 0.55f), Random.FRand(), 0.08f, false});
        }
    }
    else if (Style == ERiverfrontImpactStyle::TechnicalFireball)
    {
        // Catastrophic fuel/ammo cook-off: dramatic 3-stage staggered multi-plume layered eruption!
        // Towering sunlit charcoal-grey billows frame glowing amber under-crevices + 20 parabolic arcing ember/smoke fountains + wide misty ground skirt!
        SetLifeSpan(4.6f);
        PeakLightIntensity = 125000.0f;
        LightDuration = 0.55;
        if (BlastLight)
        {
            BlastLight->SetAttenuationRadius(2600.0f);
            BlastLight->SetLightColor(FLinearColor(1.0f, 0.50f, 0.12f));
        }

        // Stage 1: Primary towering hull-breach fireball cooling early into dramatic sunlit charcoal/grey cauliflower mushroom
        FireballPlumes.Add({FVector(0.0, 0.0, -95.0), FLinearColor(1.0f, 0.98f, 0.96f, 0.96f),
            0.0, 3.10, 295.0, 565.0, 1.20, 0.72, 1.20f, false});
        // Stage 2: Offset flanking fuel-tank eruption billowing outward beside primary column (Refs 04 & 06!)
        FireballPlumes.Add({Direction() * 155.0 + FVector(0.0, 0.0, -85.0), FLinearColor(0.96f, 0.94f, 0.92f, 0.86f),
            0.24, 3.65, 235.0, 475.0, 1.15, 0.78, 1.10f, true});
        // Stage 3: Delayed secondary ammo cook-off fireball glowing warmly inside lower-side smoke billows!
        FireballPlumes.Add({Direction() * 145.0 + FVector(0.0, 0.0, -70.0), FLinearColor(0.98f, 0.95f, 0.92f, 0.80f),
            0.52, 3.80, 195.0, 415.0, 1.12, 0.82, 1.05f, Random.FRand() < 0.5f});

        DirtPlumes.Add({Direction() * 110.0 + FVector(0.0, 0.0, -100.0), FLinearColor(0.92f, 0.90f, 0.88f, 0.76f),
            0.04, 2.90, 240.0, 445.0, 1.18, 0.80, 0.75f, false});

        // Wide billowing misty pale-grey ground skirt spreading across terrain (Ref 06!)
        ShockRings.Add({0.0, 1.15, 85.0, 860.0, Random.FRandRange(0.0f, 2.0f * HalfTurn), FLinearColor(0.86f, 0.84f, 0.80f, 0.64f)});
        ShockRings.Add({0.14, 1.55, 115.0, 760.0, Random.FRandRange(0.0f, 2.0f * HalfTurn), FLinearColor(0.74f, 0.72f, 0.68f, 0.48f)});

        Particles.Reserve(160);
        for (int32 i = 0; i < 4; ++i)
        {
            Particles.Add({Direction() * Random.FRandRange(15, 95) + FVector(0, 0, Random.FRandRange(15, 95)),
                FLinearColor(1.0f, 0.62f, 0.14f, 0.94f),
                Random.FRandRange(0.0f, 0.06f), Random.FRandRange(0.12f, 0.19f),
                Random.FRandRange(88, 138), Random.FRandRange(210, 305), 1.0,
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-1.2f, 1.2f), Random.FRand(), 0.52f, false});
        }
        AddArcingEmberTrails(20, 340.0, 960.0, 560.0, 1180.0, 5, -35.0, 0.16);
        AddDarkDebrisSpecks(32, 260.0, 920.0, 320.0, 880.0, -40.0);
    }
    else if (Style == ERiverfrontImpactStyle::Mortar81mm)
    {
        // Heavy 81 mm mortar HE round: towering sunlit dust geyser + sculpted fireball + 14 arcing ember/smoke trails!
        SetLifeSpan(3.5f);
        PeakLightIntensity = 96000.0f;
        LightDuration = 0.32;
        if (BlastLight)
        {
            BlastLight->SetAttenuationRadius(1950.0f);
            BlastLight->SetLightColor(FLinearColor(1.0f, 0.56f, 0.16f));
        }

        DirtPlumes.Add({FVector::ZeroVector, FLinearColor(0.96f, 0.94f, 0.90f, 0.92f),
            0.0, 2.95, 215.0, 405.0, 1.26, 0.78, 0.95f, false});
        DirtPlumes.Add({Direction() * 88.0, FLinearColor(0.92f, 0.89f, 0.85f, 0.80f),
            0.08, 2.65, 170.0, 335.0, 1.14, 0.82, 0.70f, true});
        FireballPlumes.Add({FVector(0.0, 0.0, 10.0), FLinearColor(1.0f, 0.96f, 0.92f, 0.92f),
            0.0, 2.55, 190.0, 345.0, 1.08, 0.76, 1.05f, Random.FRand() < 0.5f});

        ShockRings.Add({0.0, 0.92, 60.0, 680.0, Random.FRandRange(0.0f, 2.0f * HalfTurn), FLinearColor(0.86f, 0.83f, 0.78f, 0.58f)});

        Particles.Reserve(110);
        AddArcingEmberTrails(14, 300.0, 840.0, 480.0, 1020.0, 5, 22.0, 0.08);
        AddDarkDebrisSpecks(26, 220.0, 860.0, 300.0, 840.0, 18.0);
    }
    else if (Style == ERiverfrontImpactStyle::Artillery155mm)
    {
        // Off-map 155 mm Heavy Artillery ("Steel Rain"): colossal >2.2x towering dirt/smoke column,
        // dual incandescent fireballs, dual wide ground shockwaves, and massive ballistic debris fountain!
        SetLifeSpan(5.2f);
        PeakLightIntensity = 240000.0f;
        LightDuration = 0.52;
        if (BlastLight)
        {
            BlastLight->SetAttenuationRadius(4200.0f);
            BlastLight->SetLightColor(FLinearColor(1.0f, 0.52f, 0.12f));
        }

        DirtPlumes.Add({FVector::ZeroVector, FLinearColor(0.92f, 0.89f, 0.84f, 0.96f),
            0.0, 4.60, 440.0, 920.0, 1.38, 0.74, 1.05f, false});
        DirtPlumes.Add({Direction() * 190.0, FLinearColor(0.84f, 0.80f, 0.75f, 0.88f),
            0.07, 4.10, 360.0, 760.0, 1.24, 0.78, 0.82f, true});
        DirtPlumes.Add({Direction() * 210.0, FLinearColor(0.76f, 0.73f, 0.69f, 0.82f),
            0.14, 3.85, 320.0, 690.0, 1.18, 0.82, 0.70f, false});

        FireballPlumes.Add({FVector(0.0, 0.0, 28.0), FLinearColor(1.0f, 0.94f, 0.82f, 0.98f),
            0.0, 3.45, 390.0, 740.0, 1.14, 0.72, 1.25f, Random.FRand() < 0.5f});
        FireballPlumes.Add({Direction() * 145.0 + FVector(0.0, 0.0, 60.0), FLinearColor(1.0f, 0.82f, 0.54f, 0.90f),
            0.06, 2.95, 300.0, 610.0, 1.06, 0.76, 1.10f, Random.FRand() < 0.5f});

        ShockRings.Add({0.0, 1.25, 110.0, 1450.0, Random.FRandRange(0.0f, 2.0f * HalfTurn), FLinearColor(0.92f, 0.88f, 0.80f, 0.72f)});
        ShockRings.Add({0.08, 1.45, 90.0, 1150.0, Random.FRandRange(0.0f, 2.0f * HalfTurn), FLinearColor(1.0f, 0.74f, 0.42f, 0.48f)});

        Particles.Reserve(210);
        AddArcingEmberTrails(24, 480.0, 1380.0, 740.0, 1620.0, 6, 44.0, 0.12);
        AddDarkDebrisSpecks(48, 360.0, 1420.0, 520.0, 1450.0, 32.0);
    }
    else if (Style == ERiverfrontImpactStyle::GlassShatter)
    {
        // Crisp bursting shower of pale frosted glass shards spraying outward from shattered Hilux windows
        SetLifeSpan(1.4f);
        PeakLightIntensity = 0.0f;
        LightDuration = 0.05;
        Particles.Reserve(34);
        for (int32 i = 0; i < 34; ++i)
        {
            const float Bright = Random.FRandRange(0.78f, 0.98f);
            Particles.Add({Direction() * Random.FRandRange(120, 420) + FVector(0, 0, Random.FRandRange(40, 260)),
                FLinearColor(Bright * 0.90f, Bright * 0.97f, Bright, 0.94f),
                Random.FRandRange(0.0f, 0.05f), Random.FRandRange(0.45f, 0.95f),
                Random.FRandRange(10, 22), Random.FRandRange(6, 12), Random.FRandRange(0.45f, 0.85f),
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-8.0f, 8.0f), Random.FRand(), 0.78f, true});
        }
    }
    else
    {
        // 40 mm M203 / MK 19 HE grenade impact: crisp tight flash + airy continuously billowing sunlit dust/earth plume
        // + organic ground dust skirt + raining earth clods & 5 fast arcing ember/smoke trails!
        SetLifeSpan(2.85f);
        PeakLightIntensity = 36000.0f;
        LightDuration = 0.16;
        if (BlastLight)
        {
            BlastLight->SetAttenuationRadius(1250.0f);
            BlastLight->SetLightColor(FLinearColor(1.0f, 0.62f, 0.20f));
        }

        DirtPlumes.Add({FVector::ZeroVector, FLinearColor(0.98f, 0.96f, 0.92f, 0.90f),
            0.0, 2.55, 175.0, 335.0, 1.32, 0.78, 0.85f, false});
        FireballPlumes.Add({FVector(0.0, 0.0, 0.0), FLinearColor(1.0f, 0.95f, 0.88f, 0.82f),
            0.0, 0.78, 82.0, 152.0, 0.92, 0.68, 1.00f, Random.FRand() < 0.5f});
        ShockRings.Add({0.0, 0.68, 35.0, 350.0, Random.FRandRange(0.0f, 2.0f * HalfTurn), FLinearColor(0.86f, 0.83f, 0.78f, 0.50f)});

        Particles.Reserve(56);
        for (int32 i = 0; i < 3; ++i)
        {
            Particles.Add({Direction() * Random.FRandRange(8, 32) + FVector(0, 0, Random.FRandRange(15, 52)),
                FLinearColor(1.0f, 0.66f, 0.18f, 0.90f), 0.0, Random.FRandRange(0.07f, 0.11f),
                Random.FRandRange(34, 54), Random.FRandRange(84, 128), 1.0,
                Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-1.2f, 1.2f), Random.FRand(), 0.52f, false});
        }
        AddArcingEmberTrails(5, 220.0, 560.0, 340.0, 660.0, 4, 14.0, 0.05);
        AddDarkDebrisSpecks(18, 160.0, 620.0, 220.0, 620.0, 14.0);
    }

    auto InitFlipbookSection = [](UProceduralMeshComponent* Comp, const TArray<FVolPlume>& List,
        TArray<FVector>& OutVerts, TArray<FVector2D>& OutUV0, TArray<FVector2D>& OutUV1, TArray<FLinearColor>& OutCols)
    {
        if (!Comp || List.IsEmpty())
        {
            return;
        }
        const int32 Count = List.Num();
        const int32 VCount = Count * QuadVerts;
        TArray<int32> Idx;
        Idx.Reserve(Count * 6);
        OutVerts.Init(FVector::ZeroVector, VCount);
        if (VCount >= 2)
        {
            OutVerts[0] = FVector(-750.0, -750.0, 0.0);
            OutVerts[1] = FVector(750.0, 750.0, 950.0);
        }
        OutUV0.SetNum(VCount);
        OutUV1.Init(FVector2D::ZeroVector, VCount);
        OutCols.Init(FLinearColor::Transparent, VCount);
        for (int32 i = 0; i < Count; ++i)
        {
            const int32 Base = i * QuadVerts;
            const double ULeft = List[i].bMirrorX ? 0.992 : 0.008;
            const double URight = List[i].bMirrorX ? 0.008 : 0.992;
            OutUV0[Base + 0] = FVector2D(ULeft, 0.992);
            OutUV0[Base + 1] = FVector2D(URight, 0.992);
            OutUV0[Base + 2] = FVector2D(URight, 0.008);
            OutUV0[Base + 3] = FVector2D(ULeft, 0.008);
            Idx.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
        }
        Comp->SetBoundsScale(5.0f);
        Comp->CreateMeshSection_LinearColor(0, OutVerts, Idx, {}, OutUV0, OutUV1, {}, {}, OutCols, {}, false);
    };

    InitFlipbookSection(FireballFlipbookMesh, FireballPlumes, FireVerts, FireUV0, FireUV1, FireCols);
    InitFlipbookSection(DirtFlipbookMesh, DirtPlumes, DirtVerts, DirtUV0, DirtUV1, DirtCols);

    if (ShockwaveMesh && !ShockRings.IsEmpty())
    {
        const int32 Count = ShockRings.Num();
        const int32 VCount = Count * QuadVerts;
        TArray<int32> Idx;
        Idx.Reserve(Count * 6);
        ShockVerts.Init(FVector::ZeroVector, VCount);
        if (VCount >= 2)
        {
            ShockVerts[0] = FVector(-900.0, -900.0, 0.0);
            ShockVerts[1] = FVector(900.0, 900.0, 80.0);
        }
        ShockUV0.SetNum(VCount);
        ShockCols.Init(FLinearColor::Transparent, VCount);
        for (int32 i = 0; i < Count; ++i)
        {
            const int32 Base = i * QuadVerts;
            ShockUV0[Base + 0] = FVector2D(0.0, 0.0);
            ShockUV0[Base + 1] = FVector2D(1.0, 0.0);
            ShockUV0[Base + 2] = FVector2D(1.0, 1.0);
            ShockUV0[Base + 3] = FVector2D(0.0, 1.0);
            Idx.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
        }
        ShockwaveMesh->SetBoundsScale(5.0f);
        ShockwaveMesh->CreateMeshSection_LinearColor(0, ShockVerts, Idx, {}, ShockUV0, {}, {}, {}, ShockCols, {}, false);
    }

    const int32 ParticleCount = Particles.Num();
    if (ParticleCount > 0)
    {
        TArray<int32> Indices;
        Indices.Reserve(ParticleCount * 6);
        const int32 VertexCount = ParticleCount * QuadVerts;
        Vertices.Init(FVector::ZeroVector, VertexCount);
        if (VertexCount >= 2)
        {
            Vertices[0] = FVector(-650.0, -650.0, 0.0);
            Vertices[1] = FVector(650.0, 650.0, 750.0);
        }
        LocalUV.SetNum(VertexCount);
        ParticleUV.Init(FVector2D::ZeroVector, VertexCount);
        Colors.Init(FLinearColor::Transparent, VertexCount);
        for (int32 i = 0; i < ParticleCount; ++i)
        {
            const int32 Base = i * QuadVerts;
            LocalUV[Base + 0] = FVector2D(0.0, 0.0);
            LocalUV[Base + 1] = FVector2D(1.0, 0.0);
            LocalUV[Base + 2] = FVector2D(1.0, 1.0);
            LocalUV[Base + 3] = FVector2D(0.0, 1.0);
            Indices.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
        }
        ParticlesMesh->SetBoundsScale(4.0f);
        ParticlesMesh->CreateMeshSection_LinearColor(0, Vertices, Indices, {}, LocalUV, ParticleUV, {}, {}, Colors, {}, false);
    }
}

void ARiverfrontGrenadeImpact::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    // Clamp per-frame delta so brief frame hitches never skip past the fireball flash and radial shrapnel shower
    Elapsed += FMath::Min(DeltaSeconds, 0.05f);

    if (BlastLight)
    {
        const double LFrac = FMath::Clamp(1.0 - Elapsed / LightDuration, 0.0, 1.0);
        BlastLight->SetIntensity(PeakLightIntensity * static_cast<float>(LFrac * LFrac));
    }

    const APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
    if (!Controller)
    {
        return;
    }
    FVector ViewLocation;
    FRotator ViewRotation;
    Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
    const FRotationMatrix View(ViewRotation);
    const FVector Forward = View.GetUnitAxis(EAxis::X);
    const FVector Right = View.GetUnitAxis(EAxis::Y);
    const FVector Up = View.GetUnitAxis(EAxis::Z);

    // Update upright camera-facing 3D volumetric flipbook plumes (Fireball & Dirt Geyser)
    auto UpdateFlipbookLayer = [&](UProceduralMeshComponent* Comp, const TArray<FVolPlume>& List,
        TArray<FVector>& OutVerts, const TArray<FVector2D>& OutUV0, TArray<FVector2D>& OutUV1, TArray<FLinearColor>& OutCols)
    {
        if (!Comp || List.IsEmpty())
        {
            return;
        }
        // Keep mushrooms/geysers upright relative to camera horizontal plane so ground skirt stays flush on terrain!
        const FVector HorizRight = FVector(Right.X, Right.Y, 0.0).GetSafeNormal();
        const FVector UprightRight = HorizRight.IsNearlyZero() ? Right : HorizRight;
        const FVector UprightUp = FMath::Lerp(FVector::UpVector, Up, 0.42).GetSafeNormal();

        for (int32 i = 0; i < List.Num(); ++i)
        {
            const int32 Base = i * QuadVerts;
            const FVolPlume& Plume = List[i];
            const double Age = Elapsed - Plume.Delay;
            if (Age < 0.0 || Age >= Plume.Life)
            {
                for (int32 v = 0; v < QuadVerts; ++v)
                {
                    OutVerts[Base + v] = FVector::ZeroVector;
                    OutCols[Base + v] = FLinearColor::Transparent;
                }
                continue;
            }
            const double Progress = FMath::Clamp(Age / Plume.Life, 0.0, 1.0);
            const double Size = FMath::Lerp(Plume.StartHalfSize, Plume.EndHalfSize, FMath::Sqrt(Progress));
            const double Frame = FMath::Clamp(FMath::Pow(Progress, Plume.TimeExponent) * 35.0, 0.0, 35.0);
            // Smooth fade-in (25 ms) and clean fade-out over final 18% of life (flipbook also fades alpha on frames 32..35!)
            const float Alpha = Plume.Tint.A
                * static_cast<float>(FMath::Clamp(Age / 0.025, 0.0, 1.0))
                * static_cast<float>(FMath::Clamp((1.0 - Progress) / 0.18, 0.0, 1.0));
            const FLinearColor Col(Plume.Tint.R, Plume.Tint.G, Plume.Tint.B, Alpha);
            // Decay selective HDR firelight steeply as cloud cools into sculpted sunlit grey/charcoal smoke!
            const double HdrNow = Plume.HdrGain * FMath::Pow(FMath::Clamp(1.0 - Progress, 0.0, 1.0), 2.2);
            const FVector2D Meta(Frame, HdrNow);

            const FVector AxisX = UprightRight * Size;
            const FVector AxisY = UprightUp * (Size * Plume.AspectY);
            const FVector BasePos = Plume.BaseOffset;
            // Seat base -42% into the tile's transparent lower margin so smoke/fire erupts FLUSH out of the charred ground crater!
            OutVerts[Base + 0] = BasePos - AxisX - AxisY * 0.42;
            OutVerts[Base + 1] = BasePos + AxisX - AxisY * 0.42;
            OutVerts[Base + 2] = BasePos + AxisX + AxisY * 1.58;
            OutVerts[Base + 3] = BasePos - AxisX + AxisY * 1.58;
            for (int32 v = 0; v < QuadVerts; ++v)
            {
                OutUV1[Base + v] = Meta;
                OutCols[Base + v] = Col;
            }
        }
        Comp->UpdateMeshSection_LinearColor(0, OutVerts, {}, OutUV0, OutUV1, {}, {}, OutCols, {});
    };

    UpdateFlipbookLayer(FireballFlipbookMesh, FireballPlumes, FireVerts, FireUV0, FireUV1, FireCols);
    UpdateFlipbookLayer(DirtFlipbookMesh, DirtPlumes, DirtVerts, DirtUV0, DirtUV1, DirtCols);

    // Update horizontal ground-hugging supersonic shockwave pressure & dust rings
    if (ShockwaveMesh && !ShockRings.IsEmpty())
    {
        for (int32 i = 0; i < ShockRings.Num(); ++i)
        {
            const int32 Base = i * QuadVerts;
            const FShockRing& Ring = ShockRings[i];
            const double Age = Elapsed - Ring.Delay;
            if (Age < 0.0 || Age >= Ring.Life)
            {
                for (int32 v = 0; v < QuadVerts; ++v)
                {
                    ShockVerts[Base + v] = FVector::ZeroVector;
                    ShockCols[Base + v] = FLinearColor::Transparent;
                }
                continue;
            }
            const double P = FMath::Clamp(Age / Ring.Life, 0.0, 1.0);
            const double Ease = 1.0 - FMath::Pow(1.0 - P, 2.5);
            const double Radius = FMath::Lerp(Ring.StartRadius, Ring.EndRadius, Ease);
            const float Alpha = Ring.Tint.A
                * static_cast<float>(FMath::Clamp(Age / 0.025, 0.0, 1.0))
                * static_cast<float>(FMath::Pow(1.0 - P, 1.65));
            const FLinearColor Col(Ring.Tint.R, Ring.Tint.G, Ring.Tint.B, Alpha);
            const double C = FMath::Cos(Ring.Yaw);
            const double S = FMath::Sin(Ring.Yaw);
            const FVector Rx(C * Radius, S * Radius, 0.0);
            const FVector Ry(-S * Radius, C * Radius, 0.0);
            const FVector Center(0.0, 0.0, 14.0 + i * 6.0);
            ShockVerts[Base + 0] = Center - Rx - Ry;
            ShockVerts[Base + 1] = Center + Rx - Ry;
            ShockVerts[Base + 2] = Center + Rx + Ry;
            ShockVerts[Base + 3] = Center - Rx + Ry;
            for (int32 v = 0; v < QuadVerts; ++v)
            {
                ShockCols[Base + v] = Col;
            }
        }
        ShockwaveMesh->UpdateMeshSection_LinearColor(0, ShockVerts, {}, ShockUV0, {}, {}, {}, ShockCols, {});
    }

    if (Particles.IsEmpty())
    {
        return;
    }

    struct FVisibleParticle
    {
        const FParticle* Particle;
        FVector Center;
        FVector VelNow;
        double Age;
        double Depth;
    };
    const int32 ParticleCount = Particles.Num();
    TArray<FVisibleParticle> Visible;
    Visible.Reserve(ParticleCount);
    const bool bElevatedAirBurst = (Style == ERiverfrontImpactStyle::AT4Backblast || Style == ERiverfrontImpactStyle::AT4MuzzlePuff);
    const double MinLocalZ = bElevatedAirBurst ? -135.0 : -8.0;
    for (const FParticle& Particle : Particles)
    {
        const double Age = Elapsed - Particle.Delay;
        if (Age < 0.0 || Age >= Particle.Life)
        {
            continue;
        }
        const double Motion = Particle.bBallistic ? Age : (1.0 - FMath::Exp(-2.2 * Age)) / 2.2;
        FVector Center = Particle.InitialOffset + Particle.Velocity * Motion;
        Center.Z += Particle.bBallistic
            ? (bElevatedAirBurst ? -420.0 * Age * Age : 18.0 - 680.0 * Age * Age)
            : (bElevatedAirBurst ? 14.0 * Age : 24.0 + 12.0 * Age);
        if (Center.Z >= MinLocalZ)
        {
            FVector VelNow = Particle.Velocity;
            if (Particle.bBallistic)
            {
                VelNow.Z -= 1360.0 * Age;
            }
            // Bias incandescent fireball & hot shrapnel slightly forward in depth sort so they punch visibly through surrounding soot
            const double DepthBias = (Particle.ShaderMode >= 0.86f) ? -180.0 : ((Particle.ShaderMode >= 0.35f && Particle.ShaderMode < 0.72f) ? -120.0 : 0.0);
            Visible.Add({&Particle, Center, VelNow, Age, FVector::DotProduct(Center, Forward) + DepthBias});
        }
    }
    Visible.Sort([](const FVisibleParticle& A, const FVisibleParticle& B) { return A.Depth > B.Depth; });

    for (int32 Index = 0; Index < ParticleCount; ++Index)
    {
        const int32 Base = Index * QuadVerts;
        if (!Visible.IsValidIndex(Index))
        {
            for (int32 v = 0; v < QuadVerts; ++v) Vertices[Base + v] = FVector::ZeroVector;
            continue;
        }
        const FVisibleParticle& Item = Visible[Index];
        const FParticle& Particle = *Item.Particle;
        const double Progress = Item.Age / Particle.Life;
        const double Size = FMath::Lerp(Particle.StartSize, Particle.EndSize, FMath::Sqrt(Progress));

        FVector AxisX, AxisY;
        if (Particle.bBallistic)
        {
            // Align shrapnel streak lengthwise along its screen-projected 3D velocity vector!
            const FVector Projected = (Item.VelNow - Forward * FVector::DotProduct(Item.VelNow, Forward)).GetSafeNormal();
            const FVector Along = Projected.IsNearlyZero() ? Right : Projected;
            const FVector Across = FVector::CrossProduct(Forward, Along).GetSafeNormal();
            AxisX = Along * Size;
            AxisY = Across * (Size * Particle.Aspect);
        }
        else
        {
            const double Roll = Particle.Roll + Particle.Spin * Item.Age;
            AxisX = (Right * FMath::Cos(Roll) + Up * FMath::Sin(Roll)) * Size;
            AxisY = (-Right * FMath::Sin(Roll) + Up * FMath::Cos(Roll)) * (Size * Particle.Aspect);
        }

        const float Alpha = Particle.Tint.A * FMath::Min(1.0, Item.Age / 0.045)
            * FMath::Pow(1.0 - Progress, Particle.bBallistic ? 1.15 : 1.45);
        // True HDR boost passed via UV1.y (M_RPGImpact multiplies Emissive by 1 + 10 * UV1.y, bypassing 8-bit vertex color clamping!)
        // For AT4 white backblast/muzzle puff and arcing pale smoke ribbons, add a clean daylight lift so sunlit mist reads crisply!
        const double SmokeLift = (Particle.ShaderMode < 0.35f) ? (bElevatedAirBurst ? 0.065 : (Particle.bBallistic ? 0.045 : 0.0)) : 0.0;
        const double HdrChannel = (Particle.ShaderMode >= 0.86f) ? 1.0 : ((Particle.ShaderMode >= 0.35f && Particle.ShaderMode < 0.72f) ? 0.55 : SmokeLift);
        const FLinearColor Col(Particle.Tint.R, Particle.Tint.G, Particle.Tint.B, Alpha);
        const FVector2D Meta(Particle.Seed, HdrChannel);

        // Select exact 2x2 high-res tile from T_RPGExplosionAtlas:
        //   Smoke A/B: (0,0) or (1,0) | Fireball: (0,1) | Shrapnel streak: (1,1)
        double U0 = 0.005, U1 = 0.495, V0 = 0.005, V1 = 0.495;
        if (Particle.ShaderMode >= 0.72f)
        {
            U0 = 0.505; U1 = 0.995; V0 = 0.505; V1 = 0.995;
        }
        else if (Particle.ShaderMode >= 0.35f)
        {
            U0 = 0.005; U1 = 0.495; V0 = 0.505; V1 = 0.995;
        }
        else if (Particle.Seed >= 0.5)
        {
            U0 = 0.505; U1 = 0.995; V0 = 0.005; V1 = 0.495;
        }

        Vertices[Base + 0] = Item.Center - AxisX - AxisY;
        Vertices[Base + 1] = Item.Center + AxisX - AxisY;
        Vertices[Base + 2] = Item.Center + AxisX + AxisY;
        Vertices[Base + 3] = Item.Center - AxisX + AxisY;
        LocalUV[Base + 0] = FVector2D(U0, V0);
        LocalUV[Base + 1] = FVector2D(U1, V0);
        LocalUV[Base + 2] = FVector2D(U1, V1);
        LocalUV[Base + 3] = FVector2D(U0, V1);
        for (int32 v = 0; v < QuadVerts; ++v)
        {
            ParticleUV[Base + v] = Meta;
            Colors[Base + v] = Col;
        }
    }
    ParticlesMesh->UpdateMeshSection_LinearColor(0, Vertices, {}, LocalUV, ParticleUV, {}, {}, Colors, {});
}

ARiverfrontHandGrenade::ARiverfrontHandGrenade()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;

    Root = CreateDefaultSubobject<USceneComponent>(TEXT("GrenadeRoot"));
    SetRootComponent(Root);

    GrenadeBodyPivot = CreateDefaultSubobject<USceneComponent>(TEXT("GrenadePivot"));
    GrenadeBodyPivot->SetupAttachment(Root);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereAsset(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
    SphereMeshAsset = SphereAsset.Object;
    CylinderMeshAsset = CylinderAsset.Object;

    BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GrenadeBody"));
    BodyMesh->SetupAttachment(GrenadeBodyPivot);
    BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BodyMesh->SetCastShadow(true);
    if (SphereAsset.Succeeded())
    {
        BodyMesh->SetStaticMesh(SphereAsset.Object);
    }
    // Readability-scaled M67 ovoid (~18 cm diameter so it reads clearly in arc and on grass)
    BodyMesh->SetRelativeScale3D(FVector(0.18, 0.18, 0.20));

    BandMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GrenadeBand"));
    BandMesh->SetupAttachment(GrenadeBodyPivot);
    BandMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BandMesh->SetCastShadow(false);
    if (CylinderAsset.Succeeded())
    {
        BandMesh->SetStaticMesh(CylinderAsset.Object);
    }
    BandMesh->SetRelativeLocation(FVector(0.0, 0.0, 3.2));
    BandMesh->SetRelativeScale3D(FVector(0.184, 0.184, 0.022));

    FuzeNeckMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FuzeNeck"));
    FuzeNeckMesh->SetupAttachment(GrenadeBodyPivot);
    FuzeNeckMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FuzeNeckMesh->SetCastShadow(false);
    if (CylinderAsset.Succeeded())
    {
        FuzeNeckMesh->SetStaticMesh(CylinderAsset.Object);
    }
    FuzeNeckMesh->SetRelativeLocation(FVector(0.0, 0.0, 11.2));
    FuzeNeckMesh->SetRelativeScale3D(FVector(0.056, 0.056, 0.072));

    SpoonMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SafetySpoon"));
    SpoonMesh->SetupAttachment(GrenadeBodyPivot);
    SpoonMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SpoonMesh->SetCastShadow(false);
    if (CubeAsset.Succeeded())
    {
        SpoonMesh->SetStaticMesh(CubeAsset.Object);
    }
    SpoonMesh->SetRelativeLocation(FVector(8.5, 0.0, 5.2));
    SpoonMesh->SetRelativeRotation(FRotator(16.0, 0.0, 0.0));
    SpoonMesh->SetRelativeScale3D(FVector(0.024, 0.036, 0.140));

    FuseGlint = CreateDefaultSubobject<UPointLightComponent>(TEXT("FuseGlint"));
    FuseGlint->SetupAttachment(GrenadeBodyPivot);
    FuseGlint->SetRelativeLocation(FVector(0.0, 0.0, 15.0));
    FuseGlint->SetLightColor(FLinearColor(1.0f, 0.68f, 0.24f));
    FuseGlint->SetIntensity(0.0f);
    FuseGlint->SetAttenuationRadius(240.0f);
    FuseGlint->SetCastShadows(false);
}

void ARiverfrontHandGrenade::Launch(const FVector& InStart, const FVector& InLandPos, const FVector& InRestPos,
    double InFlightTime, double InFuseTime, bool bInOpfor,
    UMaterialInterface* BodyMaterial, UMaterialInterface* MetalMaterial,
    bool bInSmoke, UMaterialInterface* BandMaterial)
{
    StartPos = InStart;
    LandPos = InLandPos;
    RestPos = InRestPos;
    FlightTime = FMath::Max(0.25, InFlightTime);
    FuseTime = FMath::Max(0.20, InFuseTime);
    Elapsed = 0.0;
    bIsSmoke = bInSmoke;
    bLaunched = true;

    const FVector Delta = LandPos - StartPos;
    const double HorizCm = FVector2D(Delta.X, Delta.Y).Size();
    // High lob arc clearing directional cover walls cleanly even on longer 40+ m throws
    ArcPeakHeight = bIsSmoke
        ? FMath::Clamp(HorizCm * 0.21, 300.0, 820.0)
        : FMath::Clamp(HorizCm * 0.24, 340.0, 880.0);
    ThrowYaw = FVector(Delta.X, Delta.Y, 0.0).Rotation().Yaw;

    if (bIsSmoke)
    {
        // Tall cylindrical olive-drab M18 smoke canister with bright yellow identification band
        if (CylinderMeshAsset)
        {
            BodyMesh->SetStaticMesh(CylinderMeshAsset);
        }
        BodyMesh->SetRelativeScale3D(FVector(0.145, 0.145, 0.30));
        BandMesh->SetRelativeLocation(FVector(0.0, 0.0, 6.8));
        BandMesh->SetRelativeScale3D(FVector(0.154, 0.154, 0.056));
        BandMesh->SetVisibility(true);
        FuzeNeckMesh->SetRelativeLocation(FVector(0.0, 0.0, 16.5));
        FuzeNeckMesh->SetRelativeScale3D(FVector(0.054, 0.054, 0.064));
        SpoonMesh->SetRelativeLocation(FVector(7.6, 0.0, 8.8));
        SpoonMesh->SetRelativeScale3D(FVector(0.022, 0.032, 0.155));
        FuseGlint->SetLightColor(FLinearColor(0.84f, 0.92f, 1.0f));
    }
    else
    {
        if (SphereMeshAsset)
        {
            BodyMesh->SetStaticMesh(SphereMeshAsset);
        }
        BandMesh->SetRelativeLocation(FVector(0.0, 0.0, 3.2));
        BandMesh->SetRelativeScale3D(FVector(0.184, 0.184, 0.022));
        FuzeNeckMesh->SetRelativeLocation(FVector(0.0, 0.0, 11.2));
        FuzeNeckMesh->SetRelativeScale3D(FVector(0.056, 0.056, 0.072));
        SpoonMesh->SetRelativeLocation(FVector(8.5, 0.0, 5.2));
        SpoonMesh->SetRelativeScale3D(FVector(0.024, 0.036, 0.140));
        FuseGlint->SetLightColor(FLinearColor(1.0f, 0.68f, 0.24f));

        // Subtle silhouette difference between US M67 ("baseball") and OPFOR RGD-5 (taller egg profile)
        if (bInOpfor)
        {
            BodyMesh->SetRelativeScale3D(FVector(0.16, 0.16, 0.24));
            BandMesh->SetVisibility(false);
        }
        else
        {
            BodyMesh->SetRelativeScale3D(FVector(0.18, 0.18, 0.20));
            BandMesh->SetVisibility(true);
        }
    }
    if (BodyMaterial)
    {
        BodyMesh->SetMaterial(0, BodyMaterial);
    }
    if (MetalMaterial)
    {
        FuzeNeckMesh->SetMaterial(0, MetalMaterial);
        SpoonMesh->SetMaterial(0, MetalMaterial);
        BandMesh->SetMaterial(0, BandMaterial ? BandMaterial : MetalMaterial);
    }
    else if (BandMaterial)
    {
        BandMesh->SetMaterial(0, BandMaterial);
    }

    SetActorLocation(StartPos);
    SetLifeSpan(static_cast<float>(FlightTime + FuseTime + 0.05));
}

void ARiverfrontHandGrenade::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bLaunched)
    {
        return;
    }
    Elapsed += FMath::Min(DeltaSeconds, 0.05f);

    if (Elapsed < FlightTime)
    {
        const double T = FMath::Clamp(Elapsed / FlightTime, 0.0, 1.0);
        FVector Pos = FMath::Lerp(StartPos, LandPos, T);
        Pos.Z += 4.0 * ArcPeakHeight * T * (1.0 - T);
        SetActorLocation(Pos);
        // End-over-end hand-throw tumble in mid-air
        GrenadeBodyPivot->SetRelativeRotation(FRotator(
            FMath::Fmod(Elapsed * 540.0, 360.0),
            ThrowYaw,
            FMath::Fmod(Elapsed * 290.0, 360.0)));
        FuseGlint->SetIntensity(0.0f);
    }
    else
    {
        // Ground bounce & roll phase across FuseTime (2 realistic dampened hops + rolling stop)
        const double G = FMath::Clamp((Elapsed - FlightTime) / FuseTime, 0.0, 1.0);
        const double HorizEase = 1.0 - FMath::Pow(1.0 - G, 2.2);
        FVector Pos = FMath::Lerp(LandPos, RestPos, HorizEase);

        double BounceZ = 0.0;
        if (G < 0.38)
        {
            const double B = G / 0.38;
            BounceZ = FMath::Sin(UE_PI * B) * 64.0;
        }
        else if (G < 0.66)
        {
            const double B = (G - 0.38) / 0.28;
            BounceZ = FMath::Sin(UE_PI * B) * 22.0;
        }
        Pos.Z += BounceZ;
        SetActorLocation(Pos);

        // Decelerating roll rotation as it settles on the grass
        const double RollPitch = 540.0 * FlightTime + 420.0 * HorizEase;
        GrenadeBodyPivot->SetRelativeRotation(FRotator(FMath::Fmod(RollPitch, 360.0), ThrowYaw, 35.0));

        // Subtle pulsing fuse glint during ground countdown (cool silver-white ignition pop for M18 smoke, warm amber for frag)
        const double PulseFreq = 12.0 + 18.0 * G;
        const float Pulse = 0.55f + 0.45f * static_cast<float>(FMath::Sin(Elapsed * PulseFreq));
        const float GlintBase = bIsSmoke ? 420.0f : 1400.0f;
        const float GlintGain = bIsSmoke ? 480.0f : 1800.0f;
        FuseGlint->SetIntensity((GlintBase + GlintGain * static_cast<float>(G)) * Pulse);
    }
}

namespace
{
uint32 NextDynamicSmokeCloudId = 1;
constexpr int32 SmokePuffCount = 92;
constexpr int32 SmokeVentPuffCount = 6;
constexpr double SmokeCm = 100.0;
}

ARiverfrontSmokeCloud::ARiverfrontSmokeCloud()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;

    Root = CreateDefaultSubobject<USceneComponent>(TEXT("SmokeCloudRoot"));
    SetRootComponent(Root);

    CanisterPivot = CreateDefaultSubobject<USceneComponent>(TEXT("RestingCanisterPivot"));
    CanisterPivot->SetupAttachment(Root);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneAsset(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    SphereMeshAsset = PlaneAsset.Object;

    CanisterBodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CanisterBody"));
    CanisterBodyMesh->SetupAttachment(CanisterPivot);
    CanisterBodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CanisterBodyMesh->SetCastShadow(true);
    if (CylinderAsset.Succeeded())
    {
        CanisterBodyMesh->SetStaticMesh(CylinderAsset.Object);
    }
    CanisterBodyMesh->SetRelativeScale3D(FVector(0.135, 0.135, 0.28));

    CanisterBandMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CanisterBand"));
    CanisterBandMesh->SetupAttachment(CanisterPivot);
    CanisterBandMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CanisterBandMesh->SetCastShadow(false);
    if (CylinderAsset.Succeeded())
    {
        CanisterBandMesh->SetStaticMesh(CylinderAsset.Object);
    }
    CanisterBandMesh->SetRelativeLocation(FVector(0.0, 0.0, 6.2));
    CanisterBandMesh->SetRelativeScale3D(FVector(0.144, 0.144, 0.054));

    CanisterCapMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CanisterCap"));
    CanisterCapMesh->SetupAttachment(CanisterPivot);
    CanisterCapMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CanisterCapMesh->SetCastShadow(false);
    if (CylinderAsset.Succeeded())
    {
        CanisterCapMesh->SetStaticMesh(CylinderAsset.Object);
    }
    CanisterCapMesh->SetRelativeLocation(FVector(0.0, 0.0, 15.2));
    CanisterCapMesh->SetRelativeScale3D(FVector(0.052, 0.052, 0.055));
}

void ARiverfrontSmokeCloud::Initialize(ARiverfrontEnvironment* InEnvironment, const FVector& InOriginWorld, FVector2D InThrowDir)
{
    Environment = InEnvironment;
    OriginWorld = InOriginWorld;
    SetActorLocation(OriginWorld);

    CurtainForward = InThrowDir.IsNearlyZero() ? FVector2D(1.0, 0.0) : InThrowDir.GetSafeNormal();
    CurtainRight = FVector2D(-CurtainForward.Y, CurtainForward.X);
    // Gentle crosswind blowing mostly along the curtain axis so the billowing screen stretches organically
    WindDir = (CurtainRight * 0.82 + CurtainForward * 0.57).GetSafeNormal();
    CloudId = NextDynamicSmokeCloudId++;
    Elapsed = 0.0;
    bInitialized = true;
    bRegisteredInEnv = false;

    const double CanisterYaw = FMath::RadiansToDegrees(FMath::Atan2(CurtainForward.Y, CurtainForward.X)) + 28.0;
    CanisterPivot->SetRelativeLocation(FVector(0.0, 0.0, 5.5));
    CanisterPivot->SetRelativeRotation(FRotator(78.0, CanisterYaw, 0.0));
    if (InEnvironment)
    {
        if (UMaterialInterface* OliveMat = InEnvironment->GetSurface("Olive"))
        {
            CanisterBodyMesh->SetMaterial(0, OliveMat);
        }
        if (UMaterialInterface* YellowMat = InEnvironment->GetSurface("SmokeYellow"))
        {
            CanisterBandMesh->SetMaterial(0, YellowMat);
        }
        else if (UMaterialInterface* MarkMat = InEnvironment->GetSurface("Marking"))
        {
            CanisterBandMesh->SetMaterial(0, MarkMat);
        }
        if (UMaterialInterface* SteelMat = InEnvironment->GetSurface("Steel"))
        {
            CanisterCapMesh->SetMaterial(0, SteelMat);
        }
    }

    // Load dedicated soft translucent smoke plume material with safe runtime fallbacks
    UMaterialInterface* SmokeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Effects/M_SmokePlume.M_SmokePlume"));
    if (!SmokeMaterial)
    {
        SmokeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/SupportUnits/M_GunSmoke.M_GunSmoke"));
    }
    if (!SmokeMaterial && InEnvironment)
    {
        SmokeMaterial = InEnvironment->GetSurface("SmokeLight");
    }

    FRandomStream Rng(static_cast<int32>(CloudId * 7919u + FMath::RoundToInt(OriginWorld.X * 0.37 + OriginWorld.Y * 0.53)));
    PuffMeshes.Reserve(SmokePuffCount);
    PuffMaterials.Reserve(SmokePuffCount);
    PuffStates.Reserve(SmokePuffCount);

    for (int32 i = 0; i < SmokePuffCount; ++i)
    {
        UStaticMeshComponent* Puff = NewObject<UStaticMeshComponent>(this);
        Puff->SetupAttachment(Root);
        if (SphereMeshAsset)
        {
            Puff->SetStaticMesh(SphereMeshAsset);
        }
        Puff->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Puff->SetCastShadow(false);
        Puff->SetCanEverAffectNavigation(false);
        if (SmokeMaterial)
        {
            Puff->SetMaterial(0, SmokeMaterial);
        }
        Puff->SetRelativeLocation(FVector(0.0, 0.0, 14.0));
        Puff->SetRelativeScale3D(FVector(0.12));
        AddInstanceComponent(Puff);
        Puff->RegisterComponent();

        UMaterialInstanceDynamic* Mid = Puff->CreateDynamicMaterialInstance(0);
        PuffMeshes.Add(Puff);
        PuffMaterials.Add(Mid);

        FPuffState State;
        State.BaseYaw = Rng.FRandRange(0.0f, 360.0f);
        State.SpinYawSpeed = Rng.FRandRange(-16.0f, 16.0f);
        State.SpinPitchSpeed = Rng.FRandRange(-9.0f, 9.0f);

        if (i < SmokeVentPuffCount)
        {
            // Continuous upward venting plumes hissing directly out of the resting M18 canister!
            State.bVentPlume = true;
            State.LocalTarget = FVector(Rng.FRandRange(-0.65f, 0.75f), Rng.FRandRange(-0.95f, 0.95f), Rng.FRandRange(1.65f, 2.55f));
            const double S = Rng.FRandRange(1.85f, 2.55f);
            State.BaseScale = FVector(S * Rng.FRandRange(0.92f, 1.15f), S * Rng.FRandRange(0.92f, 1.15f), 1.0);
            State.Delay = i * 0.14;
            State.CyclePeriod = Rng.FRandRange(2.6f, 3.6f);
            State.CyclePhase = double(i) / double(SmokeVentPuffCount);
            State.PeakOpacity = Rng.FRandRange(0.52f, 0.66f);
            const float L = Rng.FRandRange(0.88f, 0.96f);
            State.Tint = FLinearColor(L * 0.98f, L, L * 1.02f, 1.0f);
        }
        else
        {
            // 86 layered camera-facing billowing cloud puffs forming a thick cohesive 4x wider (~32 m wide x 5.2 m deep x 3.4 m tall) M18 smoke bank
            const int32 CurtainIdx = i - SmokeVentPuffCount;
            const int32 CurtainTotal = SmokePuffCount - SmokeVentPuffCount;
            const double LaneT = (CurtainTotal > 1) ? (double(CurtainIdx) / double(CurtainTotal - 1) - 0.5) : 0.0;
            const double EdgeAbs = FMath::Abs(LaneT) * 2.0; // 0 at center, 1 at wings
            const double WidthY = LaneT * 31.2 + Rng.FRandRange(-1.45f, 1.45f);
            const double DepthX = Rng.FRandRange(-2.35f, 2.35f) * (1.0 - 0.22 * EdgeAbs);
            const bool bUpperCrown = (CurtainIdx % 3 == 0);
            const double HeightZ = bUpperCrown
                ? Rng.FRandRange(1.75f, 2.95f) * (1.0 - 0.20 * EdgeAbs)
                : Rng.FRandRange(0.75f, 1.75f) * (1.0 - 0.14 * EdgeAbs);
            const double CoreBoost = 1.0 - 0.18 * EdgeAbs;
            const double BaseR = Rng.FRandRange(2.85f, 4.45f) * CoreBoost;

            State.bVentPlume = false;
            State.LocalTarget = FVector(DepthX, WidthY, HeightZ);
            State.BaseScale = FVector(
                BaseR * Rng.FRandRange(0.92f, 1.18f),
                BaseR * Rng.FRandRange(0.88f, 1.14f),
                1.0);
            // Inner puffs billow immediately; outer curtain wings roll outward over 0.25..1.25 s
            State.Delay = FMath::Clamp(EdgeAbs * 0.95 + Rng.FRandRange(0.0f, 0.28f), 0.0, 1.28);
            State.CyclePeriod = Rng.FRandRange(5.2f, 8.0f);
            State.CyclePhase = Rng.FRand();
            State.PeakOpacity = bUpperCrown
                ? Rng.FRandRange(0.36f, 0.50f)
                : Rng.FRandRange(0.54f, 0.72f);
            const float L = bUpperCrown ? Rng.FRandRange(0.88f, 0.96f) : Rng.FRandRange(0.76f, 0.88f);
            State.Tint = FLinearColor(L * 0.98f, L, L * 1.02f, 1.0f);
        }

        if (Mid)
        {
            Mid->SetVectorParameterValue(TEXT("Tint"), State.Tint);
            Mid->SetVectorParameterValue(TEXT("Color"), State.Tint);
            Mid->SetScalarParameterValue(TEXT("Opacity"), 0.0f);
            Mid->SetScalarParameterValue(TEXT("Phase"), static_cast<float>(State.CyclePhase));
        }
        PuffStates.Add(State);
    }
}

void ARiverfrontSmokeCloud::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bInitialized)
    {
        return;
    }

    Elapsed += FMath::Min(DeltaSeconds, 0.05f);
    if (Elapsed >= RiverfrontSmokeCloudDuration)
    {
        if (bRegisteredInEnv && Environment.IsValid())
        {
            Environment->RemoveDynamicSmokeCloud(CloudId);
            bRegisteredInEnv = false;
        }
        Destroy();
        return;
    }

    // Gentle downwind drift of the billowing screen across its active life (max ~1.25 m total drift)
    const double DriftDistM = FMath::Clamp(FMath::Max(0.0, Elapsed - 1.2) * 0.075, 0.0, 1.25);
    const FVector2D DriftOffset2D = WindDir * DriftDistM;

    // Live gameplay smoke registration: LOS block (> 14 m) & SmokeScreen concealment while Age in [0.9 s, 18.0 s)
    if (Environment.IsValid())
    {
        if (Elapsed >= RiverfrontSmokeActiveStart && Elapsed < RiverfrontSmokeActiveEnd)
        {
            const double GrowthT = FMath::SmoothStep(RiverfrontSmokeActiveStart, 2.8, Elapsed);
            const double LiveRadius = FMath::Lerp(4.0, double(RiverfrontSmokeCloudRadius) + 0.55, GrowthT);
            const double LiveHalfW = FMath::Lerp(4.2, 16.5, GrowthT);
            const double LiveHalfD = FMath::Lerp(1.8, 2.85, GrowthT);
            const FVector2D Origin2D(OriginWorld.X / SmokeCm, OriginWorld.Y / SmokeCm);
            Environment->SetDynamicSmokeCloud(CloudId, Origin2D + DriftOffset2D * 0.65, LiveRadius, CurtainRight, LiveHalfW, LiveHalfD);
            bRegisteredInEnv = true;
        }
        else if (bRegisteredInEnv)
        {
            Environment->RemoveDynamicSmokeCloud(CloudId);
            bRegisteredInEnv = false;
        }
    }

    // 3-phase animation: Bloom (0..2.8s) -> Active Drift (2.8..17.0s) -> Dissipate (17.0..20.5s)
    const double DissipateT = FMath::SmoothStep(17.0, RiverfrontSmokeCloudDuration, Elapsed);
    const double DissipateFade = 1.0 - DissipateT;
    const FVector CanisterNozzle(0.0, 0.0, 14.0);

    // Camera basis for smooth billboard quads (Plane local +Z faces camera, eliminating hard sphere edges)
    FVector CamForward = FVector(-1.0, 0.0, -0.5).GetSafeNormal();
    FVector CamRight = FVector(0.0, 1.0, 0.0);
    FVector CamUp = FVector(0.0, 0.0, 1.0);
    if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
    {
        FVector ViewLoc;
        FRotator ViewRot;
        PC->GetPlayerViewPoint(ViewLoc, ViewRot);
        const FRotationMatrix ViewM(ViewRot);
        CamForward = ViewM.GetUnitAxis(EAxis::X);
        CamRight = ViewM.GetUnitAxis(EAxis::Y);
        CamUp = ViewM.GetUnitAxis(EAxis::Z);
    }

    for (int32 i = 0; i < PuffMeshes.Num(); ++i)
    {
        UStaticMeshComponent* Puff = PuffMeshes[i];
        UMaterialInstanceDynamic* Mid = PuffMaterials[i];
        const FPuffState& State = PuffStates[i];
        if (!Puff)
        {
            continue;
        }

        FVector LocalWorldOffsetCm = CanisterNozzle;
        FVector ScaleNow = FVector(0.15);
        float OpacityNow = 0.0f;

        if (State.bVentPlume)
        {
            // Continuously hiss soft smoke puffs straight out of the canister nozzle while active (0..17.5s)
            const double VentActiveFade = 1.0 - FMath::SmoothStep(15.5, 18.5, Elapsed);
            const double LocalAge = Elapsed - State.Delay;
            if (LocalAge > 0.0 && VentActiveFade > 0.005)
            {
                const double CycleT = FMath::Fmod(LocalAge / State.CyclePeriod + State.CyclePhase, 1.0);
                const double RiseEase = 1.0 - FMath::Pow(1.0 - CycleT, 1.7);
                const FVector2D PlaneM = CurtainForward * (State.LocalTarget.X * RiseEase)
                    + CurtainRight * (State.LocalTarget.Y * RiseEase)
                    + WindDir * (CycleT * 1.15);
                const double ZCm = 14.0 + State.LocalTarget.Z * SmokeCm * RiseEase;
                LocalWorldOffsetCm = FVector(PlaneM.X * SmokeCm, PlaneM.Y * SmokeCm, ZCm);

                const double ScaleFactor = FMath::Lerp(0.18, 1.15, RiseEase);
                ScaleNow = State.BaseScale * ScaleFactor;

                const double FadeIn = FMath::SmoothStep(0.0, 0.18, CycleT);
                const double FadeOut = 1.0 - FMath::SmoothStep(0.62, 1.0, CycleT);
                OpacityNow = State.PeakOpacity * static_cast<float>(FadeIn * FadeOut * VentActiveFade);
            }
        }
        else
        {
            const double LocalAge = Elapsed - State.Delay;
            if (LocalAge > 0.0)
            {
                const double BloomDur = FMath::Max(0.95, 2.8 - State.Delay);
                const double BloomT = FMath::Clamp(LocalAge / BloomDur, 0.0, 1.0);
                const double BloomEase = 1.0 - FMath::Pow(1.0 - BloomT, 2.35);

                // Continuous alive churning during Active Drift (2.8..17.0s)
                const double WaveAngle = (Elapsed / State.CyclePeriod + State.CyclePhase) * 2.0 * UE_DOUBLE_PI;
                const double SwayX = FMath::Sin(WaveAngle) * 0.28;
                const double SwayY = FMath::Cos(WaveAngle * 0.85 + 0.7) * 0.36;
                const double BuoyancyZ = (0.5 + 0.5 * FMath::Sin(WaveAngle + 1.1)) * 0.34;
                const double Pulse = 1.0 + 0.11 * FMath::Sin(WaveAngle * 1.2 + 0.4);

                // During Dissipate (17.0..20.5s), lift upward, expand softly, and fade opacity to 0
                const double LiftM = DissipateT * (1.45 + 0.65 * State.CyclePhase);
                const double Expand = 1.0 + DissipateT * 0.44;

                const FVector2D Target2D = CurtainForward * (State.LocalTarget.X + SwayX * BloomEase)
                    + CurtainRight * (State.LocalTarget.Y + SwayY * BloomEase)
                    + DriftOffset2D * (0.45 + 0.55 * BloomEase);
                const double TargetZ = State.LocalTarget.Z + BuoyancyZ * BloomEase + LiftM;

                LocalWorldOffsetCm = FMath::Lerp(CanisterNozzle, FVector(Target2D.X * SmokeCm, Target2D.Y * SmokeCm, TargetZ * SmokeCm), BloomEase);
                ScaleNow = State.BaseScale * (FMath::Lerp(0.18, 1.0, BloomEase) * Pulse * Expand);

                const double OpacityBloom = FMath::SmoothStep(0.0, 0.42, BloomT);
                const double Shimmer = 0.88 + 0.12 * FMath::Sin(WaveAngle + 0.5);
                OpacityNow = State.PeakOpacity * static_cast<float>(OpacityBloom * Shimmer * DissipateFade);
            }
        }

        Puff->SetRelativeLocation(LocalWorldOffsetCm);
        const double RollRad = FMath::DegreesToRadians(State.BaseYaw + Elapsed * State.SpinYawSpeed);
        const FVector BillboardX = (CamRight * FMath::Cos(RollRad) + CamUp * FMath::Sin(RollRad)).GetSafeNormal();
        const FRotator BillboardRot = FRotationMatrix::MakeFromZX(-CamForward, BillboardX).Rotator();
        Puff->SetWorldRotation(BillboardRot);
        Puff->SetRelativeScale3D(ScaleNow);
        Puff->SetVisibility(OpacityNow > 0.004f);
        if (Mid)
        {
            Mid->SetScalarParameterValue(TEXT("Opacity"), OpacityNow);
        }
    }
}

void ARiverfrontSmokeCloud::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (bRegisteredInEnv && Environment.IsValid())
    {
        Environment->RemoveDynamicSmokeCloud(CloudId);
        bRegisteredInEnv = false;
    }
    Super::EndPlay(EndPlayReason);
}

namespace
{
constexpr int32 BulletPuffPoolSize = 128;
constexpr int32 BulletChipPoolSize = 48;
}

ARiverfrontBulletPuffSystem::ARiverfrontBulletPuffSystem()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;

    Root = CreateDefaultSubobject<USceneComponent>(TEXT("BulletPuffRoot"));
    SetRootComponent(Root);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneAsset(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
    PlaneMeshAsset = PlaneAsset.Object;
    CubeMeshAsset = CubeAsset.Object;

    WorldShotMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("WorldShotEffects"));
    WorldShotMesh->SetupAttachment(Root);
    WorldShotMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    WorldShotMesh->SetCastShadow(false);
    WorldShotMesh->SetCanEverAffectNavigation(false);
    WorldShotMesh->SetTranslucentSortPriority(4);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShotHDMat(
        TEXT("/Game/Riverfront/Effects/M_RPGImpact.M_RPGImpact"));
    if (ShotHDMat.Succeeded())
    {
        WorldShotMesh->SetMaterial(0, ShotHDMat.Object);
    }
    else
    {
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShotFallbackMat(
            TEXT("/Game/Riverfront/Effects/M_GrenadeImpact.M_GrenadeImpact"));
        if (ShotFallbackMat.Succeeded())
        {
            WorldShotMesh->SetMaterial(0, ShotFallbackMat.Object);
        }
    }
}

void ARiverfrontBulletPuffSystem::Initialize(ARiverfrontEnvironment* InEnvironment)
{
    if (bInitialized)
    {
        return;
    }
    bInitialized = true;

    UMaterialInterface* SmokeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Effects/M_SmokePlume.M_SmokePlume"));
    if (!SmokeMat)
    {
        SmokeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/SupportUnits/M_GunSmoke.M_GunSmoke"));
    }
    if (!SmokeMat && InEnvironment)
    {
        SmokeMat = InEnvironment->GetSurface("SmokeLight");
    }

    if (InEnvironment)
    {
        DirtChipMat = InEnvironment->GetSurface("DarkDirt");
        if (!DirtChipMat) DirtChipMat = InEnvironment->GetSurface("Dirt");
        ConcreteChipMat = InEnvironment->GetSurface("Concrete");
        WoodChipMat = InEnvironment->GetSurface("Wood");
        if (!WoodChipMat) WoodChipMat = InEnvironment->GetSurface("DarkWood");
        SparkChipMat = InEnvironment->GetSurface("Marking");
    }

    PuffMeshes.Reserve(BulletPuffPoolSize);
    PuffMaterials.Reserve(BulletPuffPoolSize);
    Puffs.SetNum(BulletPuffPoolSize);
    for (int32 i = 0; i < BulletPuffPoolSize; ++i)
    {
        UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
        Mesh->SetupAttachment(Root);
        if (PlaneMeshAsset)
        {
            Mesh->SetStaticMesh(PlaneMeshAsset);
        }
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCastShadow(false);
        Mesh->SetCanEverAffectNavigation(false);
        if (SmokeMat)
        {
            Mesh->SetMaterial(0, SmokeMat);
        }
        Mesh->SetVisibility(false);
        AddInstanceComponent(Mesh);
        Mesh->RegisterComponent();

        UMaterialInstanceDynamic* Mid = Mesh->CreateDynamicMaterialInstance(0);
        if (Mid)
        {
            Mid->SetScalarParameterValue(TEXT("Opacity"), 0.0f);
        }
        PuffMeshes.Add(Mesh);
        PuffMaterials.Add(Mid);
    }

    ChipMeshes.Reserve(BulletChipPoolSize);
    Chips.SetNum(BulletChipPoolSize);
    for (int32 i = 0; i < BulletChipPoolSize; ++i)
    {
        UStaticMeshComponent* Chip = NewObject<UStaticMeshComponent>(this);
        Chip->SetupAttachment(Root);
        if (CubeMeshAsset)
        {
            Chip->SetStaticMesh(CubeMeshAsset);
        }
        Chip->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Chip->SetCastShadow(false);
        Chip->SetCanEverAffectNavigation(false);
        if (ConcreteChipMat)
        {
            Chip->SetMaterial(0, ConcreteChipMat);
        }
        Chip->SetVisibility(false);
        AddInstanceComponent(Chip);
        Chip->RegisterComponent();
        ChipMeshes.Add(Chip);
    }

    if (WorldShotMesh && !bWorldShotSectionCreated)
    {
        const int32 TotalVerts = MaxWorldShotQuads * QuadVerts;
        ShotVerts.Init(FVector::ZeroVector, TotalVerts);
        ShotUV0.Init(FVector2D::ZeroVector, TotalVerts);
        ShotUV1.Init(FVector2D::ZeroVector, TotalVerts);
        ShotCols.Init(FLinearColor::Transparent, TotalVerts);
        ShotTris.Reserve(MaxWorldShotQuads * 6);
        for (int32 q = 0; q < MaxWorldShotQuads; ++q)
        {
            const int32 B = q * QuadVerts;
            ShotTris.Add(B + 0);
            ShotTris.Add(B + 1);
            ShotTris.Add(B + 2);
            ShotTris.Add(B + 0);
            ShotTris.Add(B + 2);
            ShotTris.Add(B + 3);
        }
        WorldShotMesh->CreateMeshSection_LinearColor(0, ShotVerts, ShotTris, {}, ShotUV0, ShotUV1, {}, {}, ShotCols, {}, false);
        PrevActiveShotQuads = 0;
        bWorldShotSectionCreated = true;
    }
}

void ARiverfrontBulletPuffSystem::SpawnBulletImpact(const FVector& WorldPosCm, const FVector& SurfaceNormal, ERiverfrontImpactSurface Surface)
{
    if (!bInitialized)
    {
        return;
    }
    const FVector N = SurfaceNormal.IsNearlyZero() ? FVector::UpVector : SurfaceNormal.GetSafeNormal();
    FVector TangentA, TangentB;
    N.FindBestAxisVectors(TangentA, TangentB);

    const int32 PuffCount = (Surface == ERiverfrontImpactSurface::Metal) ? 2 : 3;
    for (int32 k = 0; k < PuffCount; ++k)
    {
        const int32 Slot = NextPuffIndex % BulletPuffPoolSize;
        NextPuffIndex = (NextPuffIndex + 1) % BulletPuffPoolSize;

        FBullPuff& P = Puffs[Slot];
        P.bActive = true;
        P.Age = 0.0;

        const double LateralAngle = FMath::FRandRange(0.0, 2.0 * UE_DOUBLE_PI);
        const FVector SpreadDir = TangentA * FMath::Cos(LateralAngle) + TangentB * FMath::Sin(LateralAngle);
        const double JitterCm = (k == 0) ? 3.5 : FMath::FRandRange(6.0, 14.0);
        // Clear M_SmokePlume's 24 cm DepthFade immediately so delicate impact puffs pop visibly off walls & ground!
        P.Origin = WorldPosCm + N * (26.0 + k * 7.0) + SpreadDir * JitterCm;

        if (Surface == ERiverfrontImpactSurface::Concrete)
        {
            // Light powdery grey-white concrete dust puff (delicate cigarette-smoke-like wisp that evaporates briskly)
            const float L = FMath::FRandRange(0.84f, 0.95f);
            P.Tint = FLinearColor(L * 1.01f, L, L * 0.97f, 1.0f);
            P.Velocity = N * FMath::FRandRange(65.0, 145.0) + SpreadDir * FMath::FRandRange(26.0, 74.0) + FVector(0.0, 0.0, FMath::FRandRange(28.0, 68.0));
            P.Life = FMath::FRandRange(0.32, 0.54);
            P.StartScale = FMath::FRandRange(0.42, 0.58);
            P.EndScale = FMath::FRandRange(1.05, 1.62);
            P.PeakOpacity = (k == 0) ? FMath::FRandRange(0.76f, 0.92f) : FMath::FRandRange(0.54f, 0.72f);
        }
        else if (Surface == ERiverfrontImpactSurface::Wood)
        {
            // Pale dusty wood-splinter puff
            const float L = FMath::FRandRange(0.78f, 0.90f);
            P.Tint = FLinearColor(L * 1.04f, L * 0.93f, L * 0.76f, 1.0f);
            P.Velocity = N * FMath::FRandRange(58.0, 125.0) + SpreadDir * FMath::FRandRange(24.0, 68.0) + FVector(0.0, 0.0, FMath::FRandRange(24.0, 60.0));
            P.Life = FMath::FRandRange(0.30, 0.48);
            P.StartScale = FMath::FRandRange(0.38, 0.52);
            P.EndScale = FMath::FRandRange(0.95, 1.45);
            P.PeakOpacity = (k == 0) ? FMath::FRandRange(0.70f, 0.86f) : FMath::FRandRange(0.48f, 0.66f);
        }
        else if (Surface == ERiverfrontImpactSurface::Metal)
        {
            // Thin light steel-grey wispy smoke puff (minimal dust on steel)
            const float L = FMath::FRandRange(0.84f, 0.94f);
            P.Tint = FLinearColor(L * 0.97f, L * 0.99f, L * 1.03f, 1.0f);
            P.Velocity = N * FMath::FRandRange(68.0, 138.0) + SpreadDir * FMath::FRandRange(22.0, 56.0) + FVector(0.0, 0.0, FMath::FRandRange(24.0, 56.0));
            P.Life = FMath::FRandRange(0.26, 0.42);
            P.StartScale = FMath::FRandRange(0.34, 0.48);
            P.EndScale = FMath::FRandRange(0.86, 1.32);
            P.PeakOpacity = FMath::FRandRange(0.58f, 0.74f);
        }
        else
        {
            // Dirt / grass / sandbag impact: soft light dusty tan-grey puff kicking upward and evaporating swiftly
            const float L = FMath::FRandRange(0.76f, 0.88f);
            P.Tint = FLinearColor(L * 1.04f, L * 0.94f, L * 0.79f, 1.0f);
            P.Velocity = N * FMath::FRandRange(62.0, 148.0) + SpreadDir * FMath::FRandRange(28.0, 82.0) + FVector(0.0, 0.0, FMath::FRandRange(44.0, 108.0));
            P.Life = FMath::FRandRange(0.35, 0.58);
            P.StartScale = FMath::FRandRange(0.46, 0.62);
            P.EndScale = FMath::FRandRange(1.15, 1.78);
            P.PeakOpacity = (k == 0) ? FMath::FRandRange(0.74f, 0.90f) : FMath::FRandRange(0.52f, 0.70f);
        }

        P.BaseRoll = FMath::FRandRange(0.0, 360.0);
        P.RollSpeed = FMath::FRandRange(-42.0, 42.0);

        if (UMaterialInstanceDynamic* Mid = PuffMaterials[Slot])
        {
            Mid->SetVectorParameterValue(TEXT("Tint"), P.Tint);
            Mid->SetVectorParameterValue(TEXT("Color"), P.Tint);
            Mid->SetScalarParameterValue(TEXT("Phase"), FMath::FRand());
        }
    }

    // Spawn 2 tiny fast-falling debris/spall chips (or 1 crisp micro-glint on metal)
    const int32 ChipCount = (Surface == ERiverfrontImpactSurface::Metal) ? 1 : 2;
    UMaterialInterface* ChipMat = ConcreteChipMat;
    if (Surface == ERiverfrontImpactSurface::Dirt && DirtChipMat) ChipMat = DirtChipMat;
    else if (Surface == ERiverfrontImpactSurface::Wood && WoodChipMat) ChipMat = WoodChipMat;
    else if (Surface == ERiverfrontImpactSurface::Metal && SparkChipMat) ChipMat = SparkChipMat;

    for (int32 c = 0; c < ChipCount; ++c)
    {
        const int32 Slot = NextChipIndex % BulletChipPoolSize;
        NextChipIndex = (NextChipIndex + 1) % BulletChipPoolSize;

        FBullChip& Ch = Chips[Slot];
        Ch.bActive = true;
        Ch.Age = 0.0;
        const double Angle = FMath::FRandRange(0.0, 2.0 * UE_DOUBLE_PI);
        const FVector Spread = TangentA * FMath::Cos(Angle) + TangentB * FMath::Sin(Angle);
        Ch.Origin = WorldPosCm + N * 3.0;
        Ch.Velocity = N * FMath::FRandRange(110.0, 240.0) + Spread * FMath::FRandRange(60.0, 175.0) + FVector(0.0, 0.0, FMath::FRandRange(65.0, 155.0));
        Ch.Life = (Surface == ERiverfrontImpactSurface::Metal) ? FMath::FRandRange(0.09, 0.15) : FMath::FRandRange(0.22, 0.38);
        const double S = (Surface == ERiverfrontImpactSurface::Metal) ? 0.024 : FMath::FRandRange(0.032, 0.056);
        Ch.BaseScale = (Surface == ERiverfrontImpactSurface::Wood)
            ? FVector(S * 1.9, S * 0.55, S * 0.45)
            : FVector(S, S * 0.85, S * 0.70);
        Ch.Rot = FRotator(FMath::FRandRange(0.0, 360.0), FMath::FRandRange(0.0, 360.0), FMath::FRandRange(0.0, 360.0));
        Ch.Spin = FRotator(FMath::FRandRange(-520.0, 520.0), FMath::FRandRange(-520.0, 520.0), FMath::FRandRange(-520.0, 520.0));

        if (UStaticMeshComponent* Mesh = ChipMeshes[Slot])
        {
            if (ChipMat)
            {
                Mesh->SetMaterial(0, ChipMat);
            }
            Mesh->SetWorldLocation(Ch.Origin);
            Mesh->SetWorldRotation(Ch.Rot);
            Mesh->SetWorldScale3D(Ch.BaseScale);
            Mesh->SetVisibility(true);
        }
    }
}

void ARiverfrontBulletPuffSystem::SpawnMuzzleWisp(const FVector& MuzzlePosCm, const FVector& ShotDir)
{
    if (!bInitialized)
    {
        return;
    }
    const int32 Slot = NextPuffIndex % BulletPuffPoolSize;
    NextPuffIndex = (NextPuffIndex + 1) % BulletPuffPoolSize;

    const FVector Dir = ShotDir.IsNearlyZero() ? FVector(1.0, 0.0, 0.0) : ShotDir.GetSafeNormal();
    FBullPuff& P = Puffs[Slot];
    P.bActive = true;
    P.Age = 0.0;
    P.Origin = MuzzlePosCm + Dir * 24.0;
    P.Velocity = Dir * FMath::FRandRange(55.0, 102.0) + FVector(FMath::FRandRange(-10.0, 10.0), FMath::FRandRange(-10.0, 10.0), FMath::FRandRange(26.0, 52.0));
    const float L = FMath::FRandRange(0.86f, 0.94f);
    P.Tint = FLinearColor(L * 0.98f, L, L * 1.03f, 1.0f);
    P.Life = FMath::FRandRange(0.28, 0.40);
    P.StartScale = 0.26;
    P.EndScale = FMath::FRandRange(0.60, 0.84);
    P.BaseRoll = FMath::FRandRange(0.0, 360.0);
    P.RollSpeed = FMath::FRandRange(-28.0, 28.0);
    P.PeakOpacity = FMath::FRandRange(0.42f, 0.54f);

    if (UMaterialInstanceDynamic* Mid = PuffMaterials[Slot])
    {
        Mid->SetVectorParameterValue(TEXT("Tint"), P.Tint);
        Mid->SetVectorParameterValue(TEXT("Color"), P.Tint);
        Mid->SetScalarParameterValue(TEXT("Phase"), FMath::FRand());
    }
}

void ARiverfrontBulletPuffSystem::UpdateWorldShotEffects(const TArray<FRiverfrontShotEffect>& Shots, double Now,
    const FVector& CameraPos, const FVector& CameraRight, const FVector& CameraUp)
{
    if (!WorldShotMesh || !bWorldShotSectionCreated)
    {
        return;
    }

    int32 QuadCount = 0;
    auto EmitBillboardQuad = [&](const FVector& Center, const FVector& AxisX, const FVector& AxisY,
        double U0, double V0, double U1, double V1, const FLinearColor& Color, double HdrChannel)
    {
        if (QuadCount >= MaxWorldShotQuads)
        {
            return;
        }
        const int32 B = QuadCount * QuadVerts;
        ShotVerts[B + 0] = Center - AxisX - AxisY;
        ShotVerts[B + 1] = Center + AxisX - AxisY;
        ShotVerts[B + 2] = Center + AxisX + AxisY;
        ShotVerts[B + 3] = Center - AxisX + AxisY;
        ShotUV0[B + 0] = FVector2D(U0, V0);
        ShotUV0[B + 1] = FVector2D(U1, V0);
        ShotUV0[B + 2] = FVector2D(U1, V1);
        ShotUV0[B + 3] = FVector2D(U0, V1);
        const FVector2D Meta(0.25, HdrChannel);
        for (int32 v = 0; v < QuadVerts; ++v)
        {
            ShotUV1[B + v] = Meta;
            ShotCols[B + v] = Color;
        }
        ++QuadCount;
    };

    auto EmitRibbonQuad = [&](const FVector& StartW, const FVector& EndW, double HalfWidthCm,
        double U0, double V0, double U1, double V1,
        const FLinearColor& StartColor, const FLinearColor& EndColor, double HdrChannel)
    {
        if (QuadCount >= MaxWorldShotQuads)
        {
            return;
        }
        const FVector Delta = EndW - StartW;
        const double Len = Delta.Size();
        if (Len < 1.0)
        {
            return;
        }
        const FVector Dir = Delta / Len;
        const FVector Mid = 0.5 * (StartW + EndW);
        const FVector ToCam = (CameraPos - Mid).GetSafeNormal();
        FVector Side = FVector::CrossProduct(Dir, ToCam).GetSafeNormal();
        if (Side.IsNearlyZero())
        {
            Side = CameraUp;
        }
        const FVector W = Side * HalfWidthCm;
        const int32 B = QuadCount * QuadVerts;
        ShotVerts[B + 0] = StartW - W;
        ShotVerts[B + 1] = EndW - W;
        ShotVerts[B + 2] = EndW + W;
        ShotVerts[B + 3] = StartW + W;
        ShotUV0[B + 0] = FVector2D(U0, V0);
        ShotUV0[B + 1] = FVector2D(U1, V0);
        ShotUV0[B + 2] = FVector2D(U1, V1);
        ShotUV0[B + 3] = FVector2D(U0, V1);
        const FVector2D Meta(0.25, HdrChannel);
        ShotUV1[B + 0] = Meta;
        ShotUV1[B + 1] = Meta;
        ShotUV1[B + 2] = Meta;
        ShotUV1[B + 3] = Meta;
        ShotCols[B + 0] = StartColor;
        ShotCols[B + 1] = EndColor;
        ShotCols[B + 2] = EndColor;
        ShotCols[B + 3] = StartColor;
        ++QuadCount;
    };

    auto DistScale = [&CameraPos](const FVector& Pt)
    {
        return FMath::Clamp(FVector::Dist(CameraPos, Pt) / 2600.0, 0.45, 2.6);
    };

    // Atlas tile UVs (matching T_RPGExplosionAtlas 2x2 layout used by ARiverfrontGrenadeImpact)
    constexpr double SmokeU0 = 0.005, SmokeU1 = 0.495, SmokeV0 = 0.005, SmokeV1 = 0.495;
    constexpr double FireU0 = 0.005, FireU1 = 0.495, FireV0 = 0.505, FireV1 = 0.995;
    constexpr double StreakU0 = 0.505, StreakU1 = 0.995, StreakV0 = 0.505, StreakV1 = 0.995;

    for (const FRiverfrontShotEffect& Shot : Shots)
    {
        const double Age = Now - Shot.StartsAt;
        if (Age < 0.0)
        {
            continue;
        }
        const double Travel = Shot.TravelTime();
        const double Flight = Age / Travel;
        const double HitAge = Age - Travel;
        const bool bArmor = Shot.Kind == ERiverfrontShotKind::Armor;
        const bool bSniper = Shot.Kind == ERiverfrontShotKind::Sniper;
        const bool bAutomatic = Shot.Kind == ERiverfrontShotKind::Automatic;
        const bool bArc = Shot.HasArc();
        const bool bMortar = Shot.Kind == ERiverfrontShotKind::Mortar;
        const bool bHeavyArty = Shot.Kind == ERiverfrontShotKind::HeavyArtillery;
        const bool bRPG = Shot.Kind == ERiverfrontShotKind::RPG;
        const bool bAT4 = Shot.Kind == ERiverfrontShotKind::AT4;
        const bool bHellfire = Shot.Kind == ERiverfrontShotKind::Hellfire;
        const bool bHydra = Shot.Kind == ERiverfrontShotKind::HydraRocket;
        const bool bMissile = bHellfire || bHydra;
        const bool bHandGrenade = Shot.Kind == ERiverfrontShotKind::HandGrenade;
        const bool bSmokeGrenade = Shot.Kind == ERiverfrontShotKind::SmokeGrenade;
        const bool bHandThrown = bHandGrenade || bSmokeGrenade;
        const bool bGrenade40mm = Shot.Kind == ERiverfrontShotKind::Grenade;
        const double Scale = (bRPG || bAT4 || bMissile) ? (bHellfire ? 2.15 : 1.85)
            : (bArc ? 1.57 : (bArmor ? 1.0 : (bSniper ? 0.96 : (bAutomatic ? 0.76 : 0.56))));

        if (bRPG && Age < 0.16)
        {
            const FVector Dir = (Shot.Impact - Shot.Muzzle).GetSafeNormal2D();
            const FVector Venturi = Shot.Muzzle - Dir * 120.0;
            const double Flash = 1.0 - Age / 0.16;
            const double DS = DistScale(Venturi);
            const double SmokeR = (38.0 + 54.0 * (1.0 - Flash)) * DS;
            const double CoreR = (20.0 + 34.0 * Flash) * DS;
            EmitBillboardQuad(Venturi, CameraRight * SmokeR, CameraUp * SmokeR, SmokeU0, SmokeV0, SmokeU1, SmokeV1,
                FLinearColor(0.68f, 0.66f, 0.62f, static_cast<float>(0.42 * Flash)), 0.04);
            EmitBillboardQuad(Venturi, CameraRight * CoreR, CameraUp * CoreR, FireU0, FireV0, FireU1, FireV1,
                FLinearColor(1.0f, 0.62f, 0.18f, static_cast<float>(0.85 * Flash)), 0.55);
        }

        const double MuzzleLife = (bArmor || bArc || bSniper) ? 0.088 : 0.048;
        if (!bHandThrown && !bAT4 && Age < MuzzleLife)
        {
            const double Flash = 1.0 - Age / MuzzleLife;
            const double MuzzleScale = (bArmor || bArc) ? Scale : (Scale * 0.72);
            const double DS = DistScale(Shot.Muzzle);
            const double OuterR = (22.0 + 24.0 * Flash) * MuzzleScale * DS;
            const double CoreR = (9.0 + 13.0 * Flash) * MuzzleScale * DS;
            EmitBillboardQuad(Shot.Muzzle, CameraRight * OuterR, CameraUp * OuterR, FireU0, FireV0, FireU1, FireV1,
                FLinearColor(1.0f, 0.64f, 0.24f, static_cast<float>(0.40 * Flash)), 0.45);
            EmitBillboardQuad(Shot.Muzzle, CameraRight * CoreR, CameraUp * CoreR, FireU0, FireV0, FireU1, FireV1,
                FLinearColor(1.0f, 0.96f, 0.80f, static_cast<float>(0.92 * Flash)), 0.85);
        }

        if (bArc && !bRPG && !bAT4 && !bMissile && !bGrenade40mm && Flight < 1.0)
        {
            const double HorizCm = FVector::Dist2D(Shot.Muzzle, Shot.Impact);
            const double ArcHeight = bHeavyArty ? FMath::Clamp(14000.0 + HorizCm * 0.28, 14000.0, 32000.0)
                : (bMortar ? FMath::Clamp(5200.0 + HorizCm * 0.22, 5200.0, 18000.0)
                : (bSmokeGrenade ? (4.0 * FMath::Clamp(HorizCm * 0.21, 300.0, 820.0))
                : (bHandGrenade ? (4.0 * FMath::Clamp(HorizCm * 0.24, 340.0, 880.0)) : 2160.0)));
            FVector PrevPt = FVector::ZeroVector;
            bool bHasPrev = false;
            const FLinearColor TrailCol = bHeavyArty
                ? FLinearColor(0.96f, 0.86f, 0.68f, 0.88f)
                : (bSmokeGrenade
                    ? FLinearColor(0.80f, 0.92f, 0.98f, 0.62f)
                    : (bHandGrenade ? FLinearColor(0.76f, 0.82f, 0.64f, 0.58f) : FLinearColor(0.79f, 0.77f, 0.62f, 0.72f)));
            for (int32 Sample = 0; Sample <= 5; ++Sample)
            {
                const double Progress = FMath::Max(0.0, Flight - (5 - Sample) * (bHandThrown ? 0.032 : (bHeavyArty ? 0.046 : 0.039)));
                const FVector OnArc = FMath::Lerp(Shot.Muzzle, Shot.Impact, Progress) + FVector(0.0, 0.0, ArcHeight * Progress * (1.0 - Progress));
                if (bHasPrev)
                {
                    const double Alpha0 = static_cast<double>(Sample - 1) / 5.0;
                    const double Alpha1 = static_cast<double>(Sample) / 5.0;
                    const FLinearColor C0(TrailCol.R, TrailCol.G, TrailCol.B, static_cast<float>(TrailCol.A * Alpha0));
                    const FLinearColor C1(TrailCol.R, TrailCol.G, TrailCol.B, static_cast<float>(TrailCol.A * Alpha1));
                    const double HalfW = (bHeavyArty ? 16.5 : (bHandThrown ? 5.5 : 8.5)) * DistScale(OnArc);
                    EmitRibbonQuad(PrevPt, OnArc, HalfW, SmokeU0, SmokeV0, SmokeU1, SmokeV1, C0, C1, 0.04);
                }
                if (Sample == 5 && !bHandThrown)
                {
                    const double TipR = (bHeavyArty ? 28.0 : 14.0) * DistScale(OnArc);
                    EmitBillboardQuad(OnArc, CameraRight * TipR, CameraUp * TipR, FireU0, FireV0, FireU1, FireV1,
                        bHeavyArty ? FLinearColor(1.0f, 0.78f, 0.36f, 0.98f) : FLinearColor(1.0f, 0.87f, 0.58f, 0.95f), 0.78);
                }
                PrevPt = OnArc;
                bHasPrev = true;
            }
        }
        else if (bSniper && Age >= 0.0)
        {
            // Dedicated 3D sniper bullet-in-flight animation: bright supersonic projectile + luminous ballistic streak
            // + subtle parabolic drop arc + lingering Mach vapor contrail that fades smoothly after impact.
            const double DistCm = FVector::Distance(Shot.Muzzle, Shot.Impact);
            const double DropArcCm = FMath::Clamp(DistCm * 0.0045, 6.0, 72.0);
            auto SniperPosAt = [&](double T) -> FVector
            {
                return FMath::Lerp(Shot.Muzzle, Shot.Impact, T) + FVector(0.0, 0.0, DropArcCm * 4.0 * T * (1.0 - T));
            };
            const bool bAllied = Shot.Side == ERiverfrontSide::Allied;

            // 1. Lingering supersonic vapor wake (trails smoothly behind bullet in flight, dissipates over 0.45 s)
            const double WakeMaxT = FMath::Clamp(Flight, 0.0, 1.0);
            const double WakeFade = (HitAge <= 0.0)
                ? 1.0
                : FMath::Clamp(1.0 - HitAge / FMath::Max(0.05, Shot.ImpactDuration()), 0.0, 1.0);
            if (WakeMaxT > 0.02 && WakeFade > 0.01)
            {
                constexpr int32 WakeSegs = 6;
                FVector PrevPt = SniperPosAt(0.0);
                for (int32 s = 1; s <= WakeSegs; ++s)
                {
                    const double T0 = WakeMaxT * (static_cast<double>(s - 1) / WakeSegs);
                    const double T1 = WakeMaxT * (static_cast<double>(s) / WakeSegs);
                    const FVector CurPt = SniperPosAt(T1);
                    const float A0 = static_cast<float>(0.26 * WakeFade * (0.30 + 0.70 * (T0 / FMath::Max(0.01, WakeMaxT))));
                    const float A1 = static_cast<float>(0.26 * WakeFade * (0.30 + 0.70 * (T1 / FMath::Max(0.01, WakeMaxT))));
                    const FLinearColor W0(0.92f, 0.94f, 0.96f, A0);
                    const FLinearColor W1(0.96f, 0.97f, 0.99f, A1);
                    const double WakeHalfW = (3.4 + 2.6 * (1.0 - WakeFade)) * DistScale(CurPt);
                    EmitRibbonQuad(PrevPt, CurPt, WakeHalfW, SmokeU0, SmokeV0, SmokeU1, SmokeV1, W0, W1, 0.08);
                    PrevPt = CurPt;
                }
            }

            // 2. Supersonic sniper bullet core + bright luminous streak in flight
            if (Flight >= 0.0 && Flight <= 1.06)
            {
                const double BoltSpan = FMath::Clamp(1650.0 / FMath::Max(1200.0, DistCm), 0.06, 0.24);
                const double TipT = FMath::Clamp(Flight, 0.0, 1.0);
                const double TailT = FMath::Clamp(TipT - BoltSpan, 0.0, 1.0);
                const double MidT = FMath::Lerp(TailT, TipT, 0.62);
                const float FadeEnd = static_cast<float>(FMath::Clamp((1.06 - Flight) / 0.10, 0.0, 1.0));
                const FVector TailPt = SniperPosAt(TailT);
                const FVector MidPt = SniperPosAt(MidT);
                const FVector TipPt = SniperPosAt(TipT);
                const FLinearColor TailCol = bAllied
                    ? FLinearColor(1.0f, 0.68f, 0.24f, 0.48f * FadeEnd)
                    : FLinearColor(0.76f, 0.96f, 0.36f, 0.46f * FadeEnd);
                const FLinearColor HeadCol = bAllied
                    ? FLinearColor(1.0f, 0.97f, 0.80f, 0.98f * FadeEnd)
                    : FLinearColor(0.94f, 1.0f, 0.72f, 0.96f * FadeEnd);
                const double HalfW = 7.4 * DistScale(MidPt);
                if (TipT > TailT + 0.003)
                {
                    EmitRibbonQuad(TailPt, MidPt, HalfW * 0.80, StreakU0, StreakV0, StreakU1, StreakV1, TailCol, HeadCol, 0.72);
                    EmitRibbonQuad(MidPt, TipPt, HalfW, StreakU0, StreakV0, StreakU1, StreakV1, HeadCol, HeadCol, 0.98);
                }
                const double BulletGlowR = 11.5 * DistScale(TipPt);
                EmitBillboardQuad(TipPt, CameraRight * BulletGlowR, CameraUp * BulletGlowR, FireU0, FireV0, FireU1, FireV1, HeadCol, 1.0);
            }

            // 3. Crisp supersonic impact flash spark right as the round lands
            if (HitAge >= 0.0 && HitAge < 0.14)
            {
                const float SparkFade = static_cast<float>(1.0 - HitAge / 0.14);
                const double SparkR = (10.0 + 18.0 * (1.0 - SparkFade)) * DistScale(Shot.Impact);
                EmitBillboardQuad(Shot.Impact, CameraRight * SparkR, CameraUp * SparkR, FireU0, FireV0, FireU1, FireV1,
                    FLinearColor(1.0f, 0.88f, 0.52f, 0.85f * SparkFade), 0.78);
            }
        }
        else if (!bArc && Shot.bIsTracer && Flight >= 0.0 && Flight < 1.14)
        {
            const bool bPointBlankCQC = (Shot.CustomTravel > 0.05);
            const double BoltSpan = bPointBlankCQC ? 0.55 : (bArmor ? 0.25 : (bAutomatic ? 0.19 : 0.15));
            const double TipT = FMath::Clamp(bPointBlankCQC ? FMath::Max(Flight, 0.45) : Flight, 0.0, 1.0);
            const double TailT = FMath::Clamp(TipT - BoltSpan, 0.0, 1.0);
            const double MidT = FMath::Lerp(TailT, TipT, 0.58);
            const float FadeEnd = static_cast<float>(FMath::Clamp((1.14 - Flight) / 0.18, 0.0, 1.0));
            if (bPointBlankCQC && Flight < 0.48)
            {
                const float FlashFade = static_cast<float>(FMath::Clamp(1.0 - Flight / 0.48, 0.0, 1.0));
                const double DS = DistScale(Shot.Muzzle);
                const double OuterR = 36.0 * FlashFade * Scale * DS;
                const double CoreR = 18.0 * FlashFade * Scale * DS;
                EmitBillboardQuad(Shot.Muzzle, CameraRight * OuterR, CameraUp * OuterR, FireU0, FireV0, FireU1, FireV1,
                    FLinearColor(1.0f, 0.74f, 0.28f, 0.55f * FlashFade), 0.60);
                EmitBillboardQuad(Shot.Muzzle, CameraRight * CoreR, CameraUp * CoreR, FireU0, FireV0, FireU1, FireV1,
                    FLinearColor(1.0f, 0.97f, 0.84f, 0.96f * FlashFade), 0.95);
            }
            if (TipT > TailT + 0.005)
            {
                const FVector TailPt = FMath::Lerp(Shot.Muzzle, Shot.Impact, TailT);
                const FVector MidPt = FMath::Lerp(Shot.Muzzle, Shot.Impact, MidT);
                const FVector TipPt = FMath::Lerp(Shot.Muzzle, Shot.Impact, TipT);
                const bool bAllied = Shot.Side == ERiverfrontSide::Allied;
                const FLinearColor TailCol = bAllied
                    ? FLinearColor(1.0f, 0.60f, 0.24f, (bPointBlankCQC ? 0.62f : 0.34f) * FadeEnd)
                    : FLinearColor(0.64f, 0.94f, 0.36f, 0.32f * FadeEnd);
                const FLinearColor HeadCol = bAllied
                    ? FLinearColor(1.0f, 0.92f, 0.66f, (bPointBlankCQC ? 0.98f : 0.92f) * FadeEnd)
                    : FLinearColor(0.86f, 1.0f, 0.64f, 0.88f * FadeEnd);
                const double BaseHalfW = (bPointBlankCQC ? 8.5 : (bArmor ? 9.5 : (bAutomatic ? 6.2 : 5.0))) * DistScale(MidPt);
                const double Hdr = bAllied ? 0.90 : 0.85;
                EmitRibbonQuad(TailPt, MidPt, BaseHalfW * 0.85, StreakU0, StreakV0, StreakU1, StreakV1, TailCol, HeadCol, Hdr * 0.65);
                EmitRibbonQuad(MidPt, TipPt, BaseHalfW, StreakU0, StreakV0, StreakU1, StreakV1, HeadCol, HeadCol, Hdr);
            }
        }

        if (bArmor && !bArc && HitAge >= 0.0)
        {
            const double Fade = FMath::Clamp(1.0 - HitAge / Shot.ImpactDuration(), 0.0, 1.0);
            const double DS = DistScale(Shot.Impact);
            const FVector DustPos = Shot.Impact + FVector(0.0, 0.0, 48.0 * (1.0 - Fade) * Scale);
            const double DustR = (20.0 + (1.0 - Fade) * 58.0) * Scale * DS;
            const double CoreR = (12.0 + Fade * 28.0) * Scale * DS;
            EmitBillboardQuad(DustPos, CameraRight * DustR, CameraUp * DustR, SmokeU0, SmokeV0, SmokeU1, SmokeV1,
                FLinearColor(0.54f, 0.48f, 0.39f, static_cast<float>(Fade * 0.34)), 0.02);
            EmitBillboardQuad(Shot.Impact, CameraRight * CoreR, CameraUp * CoreR, FireU0, FireV0, FireU1, FireV1,
                FLinearColor(1.0f, 0.72f, 0.32f, static_cast<float>(Fade * Fade * 0.82)), 0.70);
        }
    }

    const int32 ClearEnd = FMath::Max(QuadCount, PrevActiveShotQuads);
    for (int32 q = QuadCount; q < ClearEnd; ++q)
    {
        const int32 B = q * QuadVerts;
        for (int32 v = 0; v < QuadVerts; ++v)
        {
            ShotVerts[B + v] = FVector::ZeroVector;
            ShotCols[B + v] = FLinearColor::Transparent;
        }
    }
    if (QuadCount > 0 || PrevActiveShotQuads > 0)
    {
        WorldShotMesh->UpdateMeshSection_LinearColor(0, ShotVerts, {}, ShotUV0, ShotUV1, {}, {}, ShotCols, {});
    }
    PrevActiveShotQuads = QuadCount;
}

void ARiverfrontBulletPuffSystem::ClearAll()
{
    for (int32 i = 0; i < Puffs.Num(); ++i)
    {
        Puffs[i].bActive = false;
        if (PuffMeshes.IsValidIndex(i) && PuffMeshes[i])
        {
            PuffMeshes[i]->SetVisibility(false);
        }
    }
    for (int32 i = 0; i < Chips.Num(); ++i)
    {
        Chips[i].bActive = false;
        if (ChipMeshes.IsValidIndex(i) && ChipMeshes[i])
        {
            ChipMeshes[i]->SetVisibility(false);
        }
    }
    if (WorldShotMesh && bWorldShotSectionCreated && PrevActiveShotQuads > 0)
    {
        for (int32 q = 0; q < PrevActiveShotQuads; ++q)
        {
            const int32 B = q * QuadVerts;
            for (int32 v = 0; v < QuadVerts; ++v)
            {
                ShotVerts[B + v] = FVector::ZeroVector;
                ShotCols[B + v] = FLinearColor::Transparent;
            }
        }
        WorldShotMesh->UpdateMeshSection_LinearColor(0, ShotVerts, {}, ShotUV0, ShotUV1, {}, {}, ShotCols, {});
        PrevActiveShotQuads = 0;
    }
}

void ARiverfrontBulletPuffSystem::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bInitialized)
    {
        return;
    }
    const double Dt = FMath::Min(static_cast<double>(DeltaSeconds), 0.05);

    FVector CamForward = FVector(-1.0, 0.0, -0.5).GetSafeNormal();
    FVector CamRight = FVector(0.0, 1.0, 0.0);
    FVector CamUp = FVector(0.0, 0.0, 1.0);
    if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
    {
        FVector ViewLoc;
        FRotator ViewRot;
        PC->GetPlayerViewPoint(ViewLoc, ViewRot);
        const FRotationMatrix ViewM(ViewRot);
        CamForward = ViewM.GetUnitAxis(EAxis::X);
        CamRight = ViewM.GetUnitAxis(EAxis::Y);
        CamUp = ViewM.GetUnitAxis(EAxis::Z);
    }

    for (int32 i = 0; i < Puffs.Num(); ++i)
    {
        FBullPuff& P = Puffs[i];
        if (!P.bActive)
        {
            continue;
        }
        P.Age += Dt;
        if (P.Age >= P.Life)
        {
            P.bActive = false;
            if (PuffMeshes[i])
            {
                PuffMeshes[i]->SetVisibility(false);
            }
            continue;
        }
        const double T = P.Age / P.Life;
        // High air-drag exponential slowdown so the little puff pops out sharply then drifts softly as it evaporates
        const double DragDisp = (1.0 - FMath::Exp(-5.2 * P.Age)) / 5.2;
        const FVector WorldPos = P.Origin + P.Velocity * DragDisp + FVector(0.0, 0.0, 26.0 * P.Age);
        const double Scale = FMath::Lerp(P.StartScale, P.EndScale, FMath::Sqrt(T));

        // Crisp pop-in (0.025 s), then swift smooth evaporation
        const double FadeIn = FMath::Clamp(P.Age / 0.025, 0.0, 1.0);
        const double FadeOut = FMath::Pow(1.0 - T, 1.55);
        const float Opacity = P.PeakOpacity * static_cast<float>(FadeIn * FadeOut);

        UStaticMeshComponent* Mesh = PuffMeshes[i];
        if (Mesh)
        {
            const double RollRad = FMath::DegreesToRadians(P.BaseRoll + P.Age * P.RollSpeed);
            const FVector BillboardX = (CamRight * FMath::Cos(RollRad) + CamUp * FMath::Sin(RollRad)).GetSafeNormal();
            const FRotator BillboardRot = FRotationMatrix::MakeFromZX(-CamForward, BillboardX).Rotator();
            Mesh->SetWorldLocation(WorldPos);
            Mesh->SetWorldRotation(BillboardRot);
            Mesh->SetWorldScale3D(FVector(Scale, Scale, 1.0));
            Mesh->SetVisibility(Opacity > 0.004f);
        }
        if (UMaterialInstanceDynamic* Mid = PuffMaterials[i])
        {
            Mid->SetScalarParameterValue(TEXT("Opacity"), Opacity);
        }
    }

    for (int32 i = 0; i < Chips.Num(); ++i)
    {
        FBullChip& Ch = Chips[i];
        if (!Ch.bActive)
        {
            continue;
        }
        Ch.Age += Dt;
        if (Ch.Age >= Ch.Life)
        {
            Ch.bActive = false;
            if (ChipMeshes[i])
            {
                ChipMeshes[i]->SetVisibility(false);
            }
            continue;
        }
        const double T = Ch.Age / Ch.Life;
        const FVector WorldPos = Ch.Origin + Ch.Velocity * Ch.Age + FVector(0.0, 0.0, -490.0 * Ch.Age * Ch.Age);
        const FRotator WorldRot = Ch.Rot + Ch.Spin * Ch.Age;
        const double Shrink = FMath::Clamp(1.0 - T * 0.45, 0.45, 1.0);
        if (UStaticMeshComponent* Mesh = ChipMeshes[i])
        {
            Mesh->SetWorldLocation(WorldPos);
            Mesh->SetWorldRotation(WorldRot);
            Mesh->SetWorldScale3D(Ch.BaseScale * Shrink);
            Mesh->SetVisibility(true);
        }
    }
}

ARiverfrontDroppedTube::ARiverfrontDroppedTube()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;

    Root = CreateDefaultSubobject<USceneComponent>(TEXT("DroppedTubeRoot"));
    SetRootComponent(Root);

    TubeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AT4TubeMesh"));
    TubeMesh->SetupAttachment(Root);
    TubeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    TubeMesh->SetCastShadow(true);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> AT4Asset(
        TEXT("/Game/Riverfront/Infantry/SM_US_AT4.SM_US_AT4"));
    if (AT4Asset.Succeeded())
    {
        TubeMesh->SetStaticMesh(AT4Asset.Object);
    }
}

void ARiverfrontDroppedTube::Drop(ARiverfrontEnvironment* InEnvironment, const FTransform& StartTransform,
    const FVector& TossVelocityCm, const FRotator& AngularVelDeg)
{
    Environment = InEnvironment;
    SetActorLocationAndRotation(StartTransform.GetLocation(), StartTransform.GetRotation().Rotator());
    Velocity = TossVelocityCm;
    AngularVel = AngularVelDeg;
    BounceCount = 0;
    bResting = false;
    bDropped = true;
    SetLifeSpan(45.0f);
}

void ARiverfrontDroppedTube::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bDropped || bResting)
    {
        return;
    }

    const double Dt = FMath::Min(static_cast<double>(DeltaSeconds), 0.05);
    Velocity.Z -= 980.0 * Dt;

    FVector Pos = GetActorLocation() + Velocity * Dt;
    FRotator Rot = GetActorRotation();
    Rot.Pitch = FRotator::NormalizeAxis(Rot.Pitch + AngularVel.Pitch * Dt);
    Rot.Yaw = FRotator::NormalizeAxis(Rot.Yaw + AngularVel.Yaw * Dt);
    Rot.Roll = FRotator::NormalizeAxis(Rot.Roll + AngularVel.Roll * Dt);

    double GroundZ = 6.5;
    if (Environment.IsValid())
    {
        GroundZ = Environment->SurfaceZ(FVector2D(Pos.X / 100.0, Pos.Y / 100.0)) * 100.0 + 6.5;
    }

    if (Pos.Z <= GroundZ)
    {
        Pos.Z = GroundZ;
        if (BounceCount == 0 && FMath::Abs(Velocity.Z) > 95.0)
        {
            // First realistic fiberglass bounce on grass
            Velocity.Z = -Velocity.Z * 0.32;
            Velocity.X *= 0.56;
            Velocity.Y *= 0.56;
            AngularVel.Pitch *= 0.35;
            AngularVel.Yaw *= 0.45;
            AngularVel.Roll *= 0.55;
            BounceCount = 1;
        }
        else
        {
            // Settle flat on the grass with gentle final roll damping
            Velocity.Z = 0.0;
            const double Damp = FMath::Exp(-8.5 * Dt);
            Velocity.X *= Damp;
            Velocity.Y *= Damp;
            Rot.Pitch = FMath::FInterpTo(Rot.Pitch, 0.0, Dt, 16.0);
            AngularVel.Pitch = 0.0;
            AngularVel.Yaw *= Damp;
            AngularVel.Roll *= Damp;
            BounceCount = 2;
            if (Velocity.SizeSquared2D() < 12.0 && FMath::Abs(Rot.Pitch) < 1.5)
            {
                Rot.Pitch = 0.0;
                bResting = true;
            }
        }
    }

    SetActorLocationAndRotation(Pos, Rot);
}

ARiverfrontVehicleDebris::ARiverfrontVehicleDebris()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;

    Root = CreateDefaultSubobject<USceneComponent>(TEXT("DebrisRoot"));
    SetRootComponent(Root);

    PieceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DebrisPieceMesh"));
    PieceMesh->SetupAttachment(Root);
    PieceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    PieceMesh->SetCastShadow(true);
}

void ARiverfrontVehicleDebris::LaunchPiece(ARiverfrontEnvironment* InEnvironment, UStaticMesh* InMesh,
    const FTransform& StartTransform, const FVector& InitialVelocityCm, const FRotator& AngularVelDeg,
    double GroundOffsetCm, bool bTrailSmoke, const FRotator& InRestPitchRoll)
{
    Environment = InEnvironment;
    if (InMesh && PieceMesh)
    {
        PieceMesh->SetStaticMesh(InMesh);
    }
    SetActorLocationAndRotation(StartTransform.GetLocation(), StartTransform.GetRotation().Rotator());
    SetActorScale3D(StartTransform.GetScale3D());
    Velocity = InitialVelocityCm;
    AngularVel = AngularVelDeg;
    RestPitchRoll = InRestPitchRoll;
    GroundOffset = GroundOffsetCm;
    bTrail = bTrailSmoke;
    BounceCount = 0;
    bResting = false;
    bLaunched = true;
    Elapsed = 0.0;
    NextTrailSpawnAt = 0.02;
    SetLifeSpan(30.0f);

    if (bTrail)
    {
        UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
        UMaterialInterface* SmokeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Effects/M_SmokePlume.M_SmokePlume"));
        if (PlaneMesh && SmokeMat)
        {
            constexpr int32 TrailPoolSize = 10;
            SmokeTrailMeshes.Reserve(TrailPoolSize);
            SmokeTrailMids.Reserve(TrailPoolSize);
            TrailPuffs.SetNum(TrailPoolSize);
            for (int32 i = 0; i < TrailPoolSize; ++i)
            {
                UStaticMeshComponent* Puff = NewObject<UStaticMeshComponent>(this);
                Puff->SetupAttachment(Root);
                Puff->SetUsingAbsoluteLocation(true);
                Puff->SetUsingAbsoluteRotation(true);
                Puff->SetUsingAbsoluteScale(true);
                Puff->SetStaticMesh(PlaneMesh);
                Puff->SetMaterial(0, SmokeMat);
                Puff->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Puff->SetCastShadow(false);
                Puff->SetVisibility(false);
                AddInstanceComponent(Puff);
                Puff->RegisterComponent();
                UMaterialInstanceDynamic* Mid = Puff->CreateDynamicMaterialInstance(0);
                if (Mid)
                {
                    Mid->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.14f, 0.12f, 0.11f, 1.0f));
                    Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.14f, 0.12f, 0.11f, 1.0f));
                    Mid->SetScalarParameterValue(TEXT("Opacity"), 0.0f);
                }
                SmokeTrailMeshes.Add(Puff);
                SmokeTrailMids.Add(Mid);
            }
        }
    }
}

void ARiverfrontVehicleDebris::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bLaunched)
    {
        return;
    }

    const double Dt = FMath::Min(static_cast<double>(DeltaSeconds), 0.05);
    Elapsed += Dt;

    if (!bResting)
    {
        Velocity.Z -= 980.0 * Dt;
        FVector Pos = GetActorLocation() + Velocity * Dt;
        FRotator Rot = GetActorRotation();
        Rot.Pitch = FRotator::NormalizeAxis(Rot.Pitch + AngularVel.Pitch * Dt);
        Rot.Yaw = FRotator::NormalizeAxis(Rot.Yaw + AngularVel.Yaw * Dt);
        Rot.Roll = FRotator::NormalizeAxis(Rot.Roll + AngularVel.Roll * Dt);

        double GroundZ = GroundOffset;
        if (Environment.IsValid())
        {
            GroundZ = Environment->SurfaceZ(FVector2D(Pos.X / 100.0, Pos.Y / 100.0)) * 100.0 + GroundOffset;
        }
        if (Pos.Z <= GroundZ)
        {
            Pos.Z = GroundZ;
            if (BounceCount < 2 && FMath::Abs(Velocity.Z) > 130.0)
            {
                Velocity.Z = -Velocity.Z * (BounceCount == 0 ? 0.34 : 0.22);
                Velocity.X *= 0.58;
                Velocity.Y *= 0.58;
                AngularVel.Pitch *= 0.45;
                AngularVel.Yaw *= 0.55;
                AngularVel.Roll *= 0.45;
                ++BounceCount;
            }
            else
            {
                Velocity.Z = 0.0;
                const double Damp = FMath::Exp(-6.5 * Dt);
                Velocity.X *= Damp;
                Velocity.Y *= Damp;
                // Settle flat onto the grass according to this part's natural resting orientation (never stuck upright!)
                Rot.Pitch = FMath::FInterpTo(Rot.Pitch, RestPitchRoll.Pitch, Dt, 8.5);
                Rot.Roll = FMath::FInterpTo(Rot.Roll, RestPitchRoll.Roll, Dt, 8.5);
                AngularVel.Pitch *= Damp;
                AngularVel.Yaw *= Damp;
                AngularVel.Roll *= Damp;
                if (Velocity.SizeSquared2D() < 16.0
                    && FMath::Abs(FRotator::NormalizeAxis(Rot.Pitch - RestPitchRoll.Pitch)) < 2.0
                    && FMath::Abs(FRotator::NormalizeAxis(Rot.Roll - RestPitchRoll.Roll)) < 2.0)
                {
                    Rot.Pitch = RestPitchRoll.Pitch;
                    Rot.Roll = RestPitchRoll.Roll;
                    bResting = true;
                }
            }
        }
        SetActorLocationAndRotation(Pos, Rot);
    }

    if (bTrail && !TrailPuffs.IsEmpty())
    {
        if (!bResting && Elapsed < 1.85 && Elapsed >= NextTrailSpawnAt)
        {
            NextTrailSpawnAt = Elapsed + 0.08;
            FTrailPuff& P = TrailPuffs[NextTrailIdx];
            P.WorldPos = GetActorLocation();
            P.Age = 0.0;
            P.Life = FMath::FRandRange(0.75f, 1.25f);
            P.StartScale = FMath::FRandRange(0.32f, 0.52f);
            P.EndScale = FMath::FRandRange(1.25f, 1.85f);
            P.bActive = true;
            NextTrailIdx = (NextTrailIdx + 1) % TrailPuffs.Num();
        }

        FVector CamForward = FVector::ForwardVector;
        FVector CamRight = FVector::RightVector;
        if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
        {
            FVector CamLoc;
            FRotator CamRot;
            PC->GetPlayerViewPoint(CamLoc, CamRot);
            CamForward = CamRot.Vector();
            CamRight = FRotationMatrix(CamRot).GetScaledAxis(EAxis::Y);
        }
        const FRotator BillboardRot = FRotationMatrix::MakeFromZX(-CamForward, CamRight).Rotator();

        for (int32 i = 0; i < TrailPuffs.Num(); ++i)
        {
            FTrailPuff& P = TrailPuffs[i];
            if (!P.bActive)
            {
                continue;
            }
            P.Age += Dt;
            if (P.Age >= P.Life)
            {
                P.bActive = false;
                if (SmokeTrailMeshes[i]) SmokeTrailMeshes[i]->SetVisibility(false);
                continue;
            }
            const double T = P.Age / P.Life;
            P.WorldPos.Z += 45.0 * Dt;
            const double S = FMath::Lerp(P.StartScale, P.EndScale, FMath::Sqrt(T));
            const float Alpha = static_cast<float>(0.48 * FMath::Clamp(T / 0.12, 0.0, 1.0) * FMath::Pow(1.0 - T, 1.4));
            if (SmokeTrailMeshes[i])
            {
                SmokeTrailMeshes[i]->SetWorldLocation(P.WorldPos);
                SmokeTrailMeshes[i]->SetWorldRotation(BillboardRot);
                SmokeTrailMeshes[i]->SetWorldScale3D(FVector(S, S, 1.0));
                SmokeTrailMeshes[i]->SetVisibility(Alpha > 0.005f);
            }
            if (SmokeTrailMids[i])
            {
                SmokeTrailMids[i]->SetScalarParameterValue(TEXT("Opacity"), Alpha);
            }
        }
    }
}
