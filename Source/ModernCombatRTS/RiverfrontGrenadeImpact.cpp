#include "RiverfrontGrenadeImpact.h"

#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr int32 SmokeCount = 10;
constexpr int32 DustCount = 12;
constexpr int32 DebrisCount = 14;
constexpr int32 ParticleCount = SmokeCount + DustCount + DebrisCount;
constexpr int32 ParticleSides = 12;
constexpr int32 VerticesPerParticle = 1 + 2 * ParticleSides;
constexpr float MaxEffectSeconds = 4.3f;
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

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
        TEXT("/Game/Riverfront/Effects/M_GrenadeImpact.M_GrenadeImpact"));
    if (Material.Succeeded())
    {
        ParticlesMesh->SetMaterial(0, Material.Object);
    }
}

void ARiverfrontGrenadeImpact::BeginPlay()
{
    Super::BeginPlay();
    SetLifeSpan(MaxEffectSeconds);
    if (!ParticlesMesh->GetMaterial(0))
    {
        Destroy();
        return;
    }

    FRandomStream Random(FMath::Rand());
    Particles.Reserve(ParticleCount);
    const auto Direction = [&Random]()
    {
        const double Angle = Random.FRandRange(0.0f, 2.0f * HalfTurn);
        return FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0);
    };
    for (int32 Index = 0; Index < SmokeCount; ++Index)
    {
        const float Shade = Random.FRandRange(0.12f, 0.25f);
        Particles.Add({Direction() * Random.FRandRange(80, 245) + FVector(19, 6, Random.FRandRange(335, 650)),
            FLinearColor(Shade * 1.04f, Shade, Shade * .94f, Random.FRandRange(.57f, .79f)),
            Random.FRandRange(0, .21f), Random.FRandRange(2.15f, 4.0f), Random.FRandRange(38, 84),
            Random.FRandRange(225, 355), Random.FRandRange(.75f, 1.12f),
            Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-.45f, .45f), Random.FRand(), false});
    }
    for (int32 Index = 0; Index < DustCount; ++Index)
    {
        const float Shade = Random.FRandRange(.82f, 1.12f);
        Particles.Add({Direction() * Random.FRandRange(330, 595) + FVector(10, 3, Random.FRandRange(60, 152)),
            FLinearColor(.47f * Shade, .37f * Shade, .26f * Shade, Random.FRandRange(.40f, .66f)),
            Random.FRandRange(0, .12f), Random.FRandRange(1.25f, 2.8f), Random.FRandRange(45, 115),
            Random.FRandRange(200, 385), Random.FRandRange(.40f, .66f),
            Random.FRandRange(-.40f, .40f), Random.FRandRange(-.13f, .13f), Random.FRand(), false});
    }
    for (int32 Index = 0; Index < DebrisCount; ++Index)
    {
        Particles.Add({Direction() * Random.FRandRange(140, 590) + FVector(0, 0, Random.FRandRange(130, 485)),
            FLinearColor(.13f, .105f, .083f, .92f), 0.0, Random.FRandRange(.22f, .68f),
            Random.FRandRange(9, 18), 4.0, Random.FRandRange(.35f, .70f),
            Random.FRandRange(-HalfTurn, HalfTurn), Random.FRandRange(-9, 9), Random.FRand(), true});
    }

    TArray<int32> Indices;
    Indices.Reserve(ParticleCount * ParticleSides * 9);
    const int32 VertexCount = ParticleCount * VerticesPerParticle;
    Vertices.Init(FVector::ZeroVector, VertexCount);
    LocalUV.SetNum(VertexCount);
    ParticleUV.Init(FVector2D::ZeroVector, VertexCount);
    Colors.Init(FLinearColor::Transparent, VertexCount);
    for (int32 Index = 0; Index < ParticleCount; ++Index)
    {
        // The outer ring fades to zero in the mesh as well as in the shader.
        const int32 Base = Index * VerticesPerParticle;
        const int32 Inner = Base + 1;
        const int32 Outer = Inner + ParticleSides;
        LocalUV[Base] = FVector2D(0.5, 0.5);
        for (int32 Side = 0; Side < ParticleSides; ++Side)
        {
            const double Angle = 2.0 * UE_PI * Side / ParticleSides;
            const FVector2D RadiusDirection(FMath::Cos(Angle), FMath::Sin(Angle));
            LocalUV[Inner + Side] = LocalUV[Base] + RadiusDirection * 0.28;
            LocalUV[Outer + Side] = LocalUV[Base] + RadiusDirection * 0.5;
            const int32 Next = (Side + 1) % ParticleSides;
            Indices.Append({Base, Inner + Side, Inner + Next,
                Inner + Side, Outer + Side, Outer + Next, Inner + Side, Outer + Next, Inner + Next});
        }
    }
    ParticlesMesh->CreateMeshSection_LinearColor(0, Vertices, Indices, {}, LocalUV, ParticleUV, {}, {}, Colors, {}, false);
}

void ARiverfrontGrenadeImpact::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Elapsed += DeltaSeconds;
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

    struct FVisibleParticle
    {
        const FParticle* Particle;
        FVector Center;
        double Age;
        double Depth;
    };
    TArray<FVisibleParticle, TInlineAllocator<ParticleCount>> Visible;
    for (const FParticle& Particle : Particles)
    {
        const double Age = Elapsed - Particle.Delay;
        if (Age < 0.0 || Age >= Particle.Life)
        {
            continue;
        }
        const double Motion = Particle.bDebris ? Age : (1.0 - FMath::Exp(-2.1 * Age)) / 2.1;
        FVector Center = Particle.Velocity * Motion;
        Center.Z += Particle.bDebris ? 11.0 - 620.0 * Age * Age : 24.0 + 9.0 * Age;
        if (Center.Z >= 0.0)
        {
            Visible.Add({&Particle, Center, Age, FVector::DotProduct(Center, Forward)});
        }
    }
    Visible.Sort([](const FVisibleParticle& A, const FVisibleParticle& B) { return A.Depth > B.Depth; });
    for (int32 Index = 0; Index < ParticleCount; ++Index)
    {
        const int32 Base = Index * VerticesPerParticle;
        if (!Visible.IsValidIndex(Index))
        {
            for (int32 Vertex = 0; Vertex < VerticesPerParticle; ++Vertex)
            {
                Vertices[Base + Vertex] = FVector::ZeroVector;
            }
            continue;
        }
        const FVisibleParticle& Item = Visible[Index];
        const FParticle& Particle = *Item.Particle;
        const double Progress = Item.Age / Particle.Life;
        const double Growth = (1.0 - FMath::Exp(-7.0 * Item.Age)) * (1.0 - Progress) + Progress;
        const double HalfWidth = 0.5 * FMath::Lerp(Particle.StartSize, Particle.EndSize, Growth);
        const double Roll = Particle.Roll + Particle.Spin * Item.Age;
        const FVector Horizontal = (Right * FMath::Cos(Roll) + Up * FMath::Sin(Roll)) * HalfWidth;
        const FVector Vertical = (Up * FMath::Cos(Roll) - Right * FMath::Sin(Roll)) * (HalfWidth * Particle.Aspect);
        FLinearColor Tint = Particle.Tint;
        const double FadeIn = Particle.bDebris ? 1.0 : FMath::Min(1.0, Item.Age / 0.105);
        Tint.A *= FadeIn * FMath::Square(1.0 - Progress);
        for (int32 Vertex = 0; Vertex < VerticesPerParticle; ++Vertex)
        {
            const FVector2D UV = LocalUV[Base + Vertex] * 2.0 - FVector2D(1.0, 1.0);
            Vertices[Base + Vertex] = Item.Center + Horizontal * UV.X - Vertical * UV.Y;
            Colors[Base + Vertex] = FLinearColor(Tint.R, Tint.G, Tint.B, Vertex <= ParticleSides ? Tint.A : 0.0f);
            ParticleUV[Base + Vertex] = FVector2D(Particle.Seed, Particle.bDebris ? 1.0 : 0.0);
        }
    }
    ParticlesMesh->UpdateMeshSection_LinearColor(0, Vertices, {}, LocalUV, ParticleUV, {}, {}, Colors, {}, false);
}
