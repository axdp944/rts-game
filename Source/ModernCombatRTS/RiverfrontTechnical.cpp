#include "RiverfrontUnit.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontGame.h"
#include "RiverfrontGrenadeImpact.h"
#include "Sound/SoundBase.h"

namespace
{
constexpr double TechCm = 100.0;
constexpr int32 TechMaxBulletHoles = 48;
constexpr int32 TechFirePuffPool = 36;

// Canonical wheel positions in metres (+X front, +Y right, +Z up) matching Revision 2 create_riverfront_technical.py
const FVector TechWheelCoords[4] = {
    FVector( 1.46, -0.76, 0.41), // 0: FL
    FVector( 1.46,  0.76, 0.41), // 1: FR
    FVector(-1.36, -0.76, 0.41), // 2: RL
    FVector(-1.36,  0.76, 0.41), // 3: RR
};

const FVector TechStrutTopCoords[4] = {
    FVector( 1.46, -0.58, 0.80), // 0: FL shock tower
    FVector( 1.46,  0.58, 0.80), // 1: FR shock tower
    FVector(-1.36, -0.58, 0.80), // 2: RL shock tower
    FVector(-1.36,  0.58, 0.80), // 3: RR shock tower
};

FString TechnicalAsset(const TCHAR* Name)
{
    return FString::Printf(TEXT("/Game/Riverfront/Technical/%s.%s"), Name, Name);
}

FString TechSupportAsset(const TCHAR* Name)
{
    return FString::Printf(TEXT("/Game/Riverfront/SupportUnits/%s.%s"), Name, Name);
}

void SyncCrewSkeleton(FRiverfrontSoldierVisual& Crew)
{
    if (!Crew.SkinnedBody || !Crew.Root)
    {
        return;
    }
    const FTransform RootToWorld = Crew.Root->GetComponentTransform();
    for (const FRiverfrontSoldierVisual::FBodyJoint& Joint : Crew.BodyJoints)
    {
        if (!Joint.Pivot)
        {
            continue;
        }
        const FTransform InRoot = Joint.Pivot->GetComponentTransform().GetRelativeTransform(RootToWorld);
        FTransform Local = InRoot.GetRelativeTransform(Crew.BodyRigRoot);
        Local.SetRotation((Local.GetRotation() * Joint.BindRotation).GetNormalized());
        Crew.SkinnedBody->BoneSpaceTransforms[Joint.BoneIndex] = Local;
    }
    Crew.SkinnedBody->MarkRefreshTransformDirty();
}
}

FString ARiverfrontUnit::GetTechnicalDamageStatus() const
{
    if (!IsTechnical())
    {
        return FString();
    }
    if (TechnicalDamage.bCatastrophicKill)
    {
        return TEXT("CATASTROPHIC KILL");
    }
    TArray<FString> StatusTags;
    const int32 Flats = TechnicalDamage.CountFlatTires();
    if (Flats > 0)
    {
        StatusTags.Add(FString::Printf(TEXT("FLAT TIRE x%d"), Flats));
    }
    if (TechnicalDamage.bGlassBroken)
    {
        StatusTags.Add(TEXT("GLASS BROKEN"));
    }
    if (TechnicalDamage.bEngineDamaged)
    {
        StatusTags.Add(TEXT("ENGINE DMG"));
    }
    if (TechnicalDamage.bOnFire)
    {
        StatusTags.Add(TEXT("ON FIRE!"));
    }
    if (TechnicalDamage.bGunnerDown)
    {
        StatusTags.Add(TEXT("GUNNER DOWN"));
    }
    if (TechnicalDamage.bDriverDown)
    {
        StatusTags.Add(TEXT("DRIVER DOWN"));
    }
    if (StatusTags.IsEmpty() && TechnicalDamage.BulletHoleCount > 0)
    {
        StatusTags.Add(FString::Printf(TEXT("HOLES x%d"), TechnicalDamage.BulletHoleCount));
    }
    return FString::Join(StatusTags, TEXT(" | "));
}

void ARiverfrontUnit::BuildTechnical()
{
    TechnicalDamage = FRiverfrontTechnicalDamage();
    TechnicalRagdoll[0] = FTechnicalRagdoll();
    TechnicalRagdoll[1] = FTechnicalRagdoll();

    TechnicalChassis = Pivot(GetRootComponent(), FVector::ZeroVector);

    auto AddTechMesh = [this](const TCHAR* AssetName, USceneComponent* Parent, UMaterialInterface* OverrideMat = nullptr) -> UStaticMeshComponent*
    {
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *TechnicalAsset(AssetName));
        checkf(Mesh, TEXT("Missing Technical mesh %s"), AssetName);
        UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
        Comp->SetupAttachment(Parent);
        Comp->SetStaticMesh(Mesh);
        if (OverrideMat)
        {
            Comp->SetMaterial(0, OverrideMat);
        }
        Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Comp->SetCastShadow(true);
        AddInstanceComponent(Comp);
        Comp->RegisterComponent();
        return Comp;
    };

    // Main Hilux pickup body, cab, rollbar, ammo boxes & DShK pedestal
    TechnicalBodyMesh = AddTechMesh(TEXT("SM_Technical_Body"), TechnicalChassis);

    // Modular detachable body panels at their exact Revision 2 hinge pivots
    TechnicalHoodPivot = Pivot(TechnicalChassis, {1.00, 0.0, 1.12});
    TechnicalHoodMesh = AddTechMesh(TEXT("SM_Technical_Hood"), TechnicalHoodPivot);

    TechnicalDoorLPivot = Pivot(TechnicalChassis, {0.98, -0.88, 0.78});
    TechnicalDoorLMesh = AddTechMesh(TEXT("SM_Technical_DoorL"), TechnicalDoorLPivot);

    TechnicalDoorRPivot = Pivot(TechnicalChassis, {0.98, 0.88, 0.78});
    TechnicalDoorRMesh = AddTechMesh(TEXT("SM_Technical_DoorR"), TechnicalDoorRPivot);

    TechnicalTailgatePivot = Pivot(TechnicalChassis, {-2.42, 0.0, 0.58});
    TechnicalTailgateMesh = AddTechMesh(TEXT("SM_Technical_Tailgate"), TechnicalTailgatePivot);

    // Translucent intact cab windows (so Driver is visible inside!) + pale jagged broken shards (hidden until shattered)
    UMaterialInterface* CabGlassMat = Environment ? Environment->GetSurface("Glass") : nullptr;
    TechnicalGlassIntactMesh = AddTechMesh(TEXT("SM_Technical_GlassIntact"), TechnicalChassis, CabGlassMat);
    TechnicalGlassIntactMesh->SetCastShadow(false);

    TechnicalGlassBrokenMesh = AddTechMesh(TEXT("SM_Technical_GlassBroken"), TechnicalChassis);
    TechnicalGlassBrokenMesh->SetCastShadow(false);
    TechnicalGlassBrokenMesh->SetVisibility(false);

    // 4 unsprung independently articulated wheels attached to GetRootComponent() so the sprung chassis pitches/rolls/heaves over them!
    TechnicalWheelPivots.Reset();
    TechnicalWheelSpinners.Reset();
    TechnicalWheelMeshes.Reset();
    TechnicalStrutPivots.Reset();
    TechnicalStrutMeshes.Reset();
    for (int32 w = 0; w < 4; ++w)
    {
        USceneComponent* SteerPivot = Pivot(GetRootComponent(), TechWheelCoords[w]);
        USceneComponent* SpinPivot = Pivot(SteerPivot, FVector::ZeroVector);
        UStaticMeshComponent* WheelComp = AddTechMesh(TEXT("SM_Technical_Wheel"), SpinPivot);
        TechnicalWheelPivots.Add(SteerPivot);
        TechnicalWheelSpinners.Add(SpinPivot);
        TechnicalWheelMeshes.Add(WheelComp);

        // Visible yellow hydraulic coil/shock strut spanning chassis shock tower -> moving wheel hub!
        USceneComponent* StrutPivot = Pivot(TechnicalChassis, TechStrutTopCoords[w]);
        UStaticMeshComponent* StrutComp = AddTechMesh(TEXT("SM_Technical_Strut"), StrutPivot);
        TechnicalStrutPivots.Add(StrutPivot);
        TechnicalStrutMeshes.Add(StrutComp);
    }

    // 360-degree bed-mounted DShK 12.7 mm HMG on the pickup bed pedestal (X=-1.16, Z_pedestal=1.90 -> SupportYaw Z=0.54 + Elev 1.37 = 1.91 m)
    SupportYaw = Pivot(TechnicalChassis, {-1.16, 0.0, 0.54});
    auto AddDShKArt = [this](const TCHAR* Name, USceneComponent* Parent)
    {
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *TechSupportAsset(Name));
        checkf(Mesh, TEXT("Missing DShK mesh %s"), Name);
        MeshPart(Mesh, nullptr, FTransform::Identity, Parent);
    };
    AddDShKArt(TEXT("SM_DShKYoke"), SupportYaw);
    SupportElevation = Pivot(SupportYaw, {0.0, 0.0, 1.37});
    AddDShKArt(TEXT("SM_DShKCradle"), SupportElevation);
    SupportRecoil = Pivot(SupportElevation, FVector::ZeroVector);
    AddDShKArt(TEXT("SM_DShKGun"), SupportRecoil);

    // Reuse DShK muzzle smoke & ejected brass casing pools from RiverfrontSupportUnits.cpp!
    UMaterialInterface* SmokeMaterial = LoadObject<UMaterialInterface>(nullptr, *TechSupportAsset(TEXT("M_GunSmoke")));
    UMaterialInterface* CaseMaterial = LoadObject<UMaterialInterface>(nullptr, *TechSupportAsset(TEXT("M_GunCase")));
    for (int32 Index = 0; Index < 16; ++Index)
    {
        auto Particle = [this](ERiverShape Shape, UMaterialInterface* Material)
        {
            UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
            Mesh->SetupAttachment(GetRootComponent());
            Mesh->SetStaticMesh(Environment->GetShape(Shape));
            Mesh->SetMaterial(0, Material);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCastShadow(false);
            AddInstanceComponent(Mesh);
            Mesh->RegisterComponent();
            Mesh->SetVisibility(false);
            return Mesh;
        };
        UStaticMeshComponent* Smoke = Particle(ERiverShape::Sphere, SmokeMaterial);
        GunSmoke.Add(Smoke);
        GunSmokeMaterials.Add(Smoke->CreateDynamicMaterialInstance(0));
        GunCases.Add(Particle(ERiverShape::Cylinder, CaseMaterial));
        SupportParticles.AddDefaulted();
    }

    // Visible OPFOR skeletal Driver (0) in cab & Gunner (1) behind bed DShK
    for (int32 c = 0; c < 2; ++c)
    {
        FRiverfrontSoldierVisual& Crew = TechnicalCrew[c];
        USceneComponent* Parent = (c == 0) ? TechnicalChassis.Get() : SupportYaw.Get();
        const FVector BaseLoc = (c == 0) ? FVector(0.22, -0.38, 0.02) : FVector(-0.78, 0.0, 0.12);
        Crew.Root = Pivot(Parent, BaseLoc);
        Crew.Hips = Pivot(Crew.Root, {0.0, 0.0, c == 0 ? 0.68 : 0.86});
        Crew.Torso = Pivot(Crew.Hips, FVector::ZeroVector);
        Crew.Head = Pivot(Crew.Torso, {-0.066, 0.0, 0.507});
        for (int32 Limb = 0; Limb < 2; ++Limb)
        {
            const double Lat = (Limb == 0) ? -1.0 : 1.0;
            Crew.Arms[Limb] = Pivot(Crew.Torso, {0.03, Lat * 0.215, 0.40});
            Crew.Forearms[Limb] = Pivot(Crew.Torso, FVector::ZeroVector);
            Crew.Thighs[Limb] = Pivot(Crew.Hips, {0.0, Lat * 0.108, 0.0});
            Crew.Shins[Limb] = Pivot(Crew.Thighs[Limb], {0.0, 0.0, -0.43});
        }
        BuildSkinnedInfantryVisual(Crew, Environment->GetOpforInfantryBody(c == 0 ? 0 : 2), true);

        // Ground blood pool for catastrophic ragdoll ejection landing
        Crew.BloodPoolProp = Pivot(GetRootComponent(), FVector::ZeroVector);
        Crew.BloodPoolProp->SetUsingAbsoluteLocation(true);
        Crew.BloodPoolProp->SetUsingAbsoluteRotation(true);
        Part(ERiverShape::Cylinder, "BloodPool", {0.0, 0.0, 0.003}, {1.05, 0.82, 0.005}, FRotator(0, 12, 0), Crew.BloodPoolProp);
        Part(ERiverShape::Cylinder, "BloodPool", {0.28, 0.20, 0.0025}, {0.68, 0.54, 0.004}, FRotator(0, -24, 0), Crew.BloodPoolProp);
        Part(ERiverShape::Cylinder, "BloodPoolCore", {0.02, 0.02, 0.004}, {0.62, 0.46, 0.0035}, FRotator(0, 6, 0), Crew.BloodPoolProp);
        Crew.BloodPoolProp->SetVisibility(false, true);
    }

    // Local-space sheet-metal bullet hole HISMs (attached to TechnicalChassis so they move with the Hilux!)
    TechnicalBulletHoles = NewObject<UInstancedStaticMeshComponent>(this);
    TechnicalBulletHoles->SetupAttachment(TechnicalChassis);
    TechnicalBulletHoles->SetStaticMesh(Environment->GetShape(ERiverShape::Cylinder));
    TechnicalBulletHoles->SetMaterial(0, Environment->GetSurface("Dark"));
    TechnicalBulletHoles->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    TechnicalBulletHoles->SetCastShadow(false);
    AddInstanceComponent(TechnicalBulletHoles);
    TechnicalBulletHoles->RegisterComponent();

    TechnicalBulletRims = NewObject<UInstancedStaticMeshComponent>(this);
    TechnicalBulletRims->SetupAttachment(TechnicalChassis);
    TechnicalBulletRims->SetStaticMesh(Environment->GetShape(ERiverShape::Cylinder));
    TechnicalBulletRims->SetMaterial(0, Environment->GetSurface("Steel"));
    TechnicalBulletRims->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    TechnicalBulletRims->SetCastShadow(false);
    AddInstanceComponent(TechnicalBulletRims);
    TechnicalBulletRims->RegisterComponent();

    // Pooled 3D billboards for engine steam/smoke, 40 mm vehicle flames, and burning wreck column
    UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* PlumeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Effects/M_SmokePlume.M_SmokePlume"));
    if (PlaneMesh && PlumeMat)
    {
        TechnicalPuffs.SetNum(TechFirePuffPool);
        TechnicalFireMeshes.Reserve(TechFirePuffPool);
        TechnicalFireMids.Reserve(TechFirePuffPool);
        for (int32 i = 0; i < TechFirePuffPool; ++i)
        {
            UStaticMeshComponent* Puff = NewObject<UStaticMeshComponent>(this);
            Puff->SetupAttachment(GetRootComponent());
            Puff->SetUsingAbsoluteLocation(true);
            Puff->SetUsingAbsoluteRotation(true);
            Puff->SetUsingAbsoluteScale(true);
            Puff->SetStaticMesh(PlaneMesh);
            Puff->SetMaterial(0, PlumeMat);
            Puff->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Puff->SetCastShadow(false);
            Puff->SetVisibility(false);
            AddInstanceComponent(Puff);
            Puff->RegisterComponent();
            UMaterialInstanceDynamic* Mid = Puff->CreateDynamicMaterialInstance(0);
            if (Mid)
            {
                Mid->SetScalarParameterValue(TEXT("Opacity"), 0.0f);
            }
            TechnicalFireMeshes.Add(Puff);
            TechnicalFireMids.Add(Mid);
        }
    }

    // Dynamic warm flickering orange fire light for 40 mm ignition & burning wreck
    TechnicalFireLight = NewObject<UPointLightComponent>(this);
    TechnicalFireLight->SetupAttachment(TechnicalChassis);
    TechnicalFireLight->SetRelativeLocation(FVector(55.0, 0.0, 150.0));
    TechnicalFireLight->SetLightColor(FLinearColor(1.0f, 0.44f, 0.08f));
    TechnicalFireLight->SetIntensity(0.0f);
    TechnicalFireLight->SetAttenuationRadius(880.0f);
    TechnicalFireLight->SetCastShadows(false);
    AddInstanceComponent(TechnicalFireLight);
    TechnicalFireLight->RegisterComponent();

    InitVehicleEngineAudio(
        TEXT("/Game/Riverfront/Audio/SW_TechnicalEngineLow.SW_TechnicalEngineLow"),
        TEXT("/Game/Riverfront/Audio/SW_TechnicalEngineHigh.SW_TechnicalEngineHigh"),
        TechnicalChassis);
    AnimateTechnical(GetWorld()->GetTimeSeconds(), 0.0f, FVector2D::ZeroVector);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TECHNICAL_SPAWN unit=%s hp=%d"), *Callsign, Combat.Health);
}

void ARiverfrontUnit::StampTechnicalBulletHoles(const ARiverfrontUnit* Source, int32 Count)
{
    if (!TechnicalBulletHoles || !TechnicalBulletRims || TechnicalDamage.bCatastrophicKill)
    {
        return;
    }

    // Determine which side of the truck faces the incoming gunfire
    double SideSign = FMath::RandBool() ? 1.0 : -1.0;
    bool bFrontBias = false;
    if (Source)
    {
        const FVector LocalSrc = GetActorTransform().InverseTransformPosition(Source->GetActorLocation());
        SideSign = (LocalSrc.Y >= 0.0) ? 1.0 : -1.0;
        bFrontBias = (LocalSrc.X > 120.0 && FMath::Abs(LocalSrc.Y) < LocalSrc.X * 0.75);
    }

    for (int32 k = 0; k < Count; ++k)
    {
        if (TechnicalDamage.BulletHoleCount >= TechMaxBulletHoles)
        {
            break;
        }
        FVector LocalPos = FVector::ZeroVector;
        FRotator LocalRot = FRotator::ZeroRotator;

        const float Zone = FMath::FRand();
        if (bFrontBias && Zone < 0.35f)
        {
            // Hood top / front fender panel
            LocalPos = FVector(FMath::FRandRange(125.0f, 225.0f), FMath::FRandRange(-62.0f, 62.0f), 112.5);
            LocalRot = FRotator(0.0, FMath::FRandRange(0.0f, 360.0f), 0.0);
        }
        else if (Zone < 0.48f)
        {
            // Cab door sheet metal (lower door below window)
            LocalPos = FVector(FMath::FRandRange(6.0f, 96.0f), SideSign * 89.2, FMath::FRandRange(64.0f, 108.0f));
            LocalRot = FRotator(0.0, 0.0, 90.0);
        }
        else if (Zone < 0.84f)
        {
            // Pickup cargo bed side wall (white sheet metal)
            LocalPos = FVector(FMath::FRandRange(-232.0f, -22.0f), SideSign * 90.2, FMath::FRandRange(66.0f, 114.0f));
            LocalRot = FRotator(0.0, 0.0, 90.0);
        }
        else
        {
            // Front fender side panel
            LocalPos = FVector(FMath::FRandRange(118.0f, 226.0f), SideSign * 92.2, FMath::FRandRange(76.0f, 102.0f));
            LocalRot = FRotator(0.0, 0.0, 90.0);
        }

        const double Radius = FMath::FRandRange(0.042f, 0.072f); // Crisp visible 4-7 cm puckered bullet hole in white Hilux paint
        const FVector RimPos = LocalPos - LocalRot.RotateVector(FVector(0.0, 0.0, 0.0)) * 0.0;
        TechnicalBulletRims->AddInstance(FTransform(LocalRot, RimPos, FVector(Radius * 1.48, Radius * 1.48, 0.008)));
        const FVector HoleOffset = (LocalRot.Roll > 45.0)
            ? FVector(0.0, SideSign * 0.5, 0.0)
            : FVector(0.0, 0.0, 0.5);
        TechnicalBulletHoles->AddInstance(FTransform(LocalRot, LocalPos + HoleOffset, FVector(Radius, Radius, 0.010)));
        ++TechnicalDamage.BulletHoleCount;
    }
}

void ARiverfrontUnit::ApplyTechnicalHit(int32 Damage, const ARiverfrontUnit* Source, ERiverfrontDamageClass DamageClass, double Now)
{
    if (TechnicalDamage.bCatastrophicKill)
    {
        return;
    }

    const float HpRatio = static_cast<float>(Combat.Health) / static_cast<float>(FMath::Max(1, Combat.MaxHealth));
    const FVector TruckCenter = GetActorLocation() + FVector(0.0, 0.0, 110.0);

    auto ShatterWindows = [&]()
    {
        if (TechnicalDamage.bGlassBroken)
        {
            return;
        }
        TechnicalDamage.bGlassBroken = true;
        if (TechnicalGlassIntactMesh) TechnicalGlassIntactMesh->SetVisibility(false);
        if (TechnicalGlassBrokenMesh) TechnicalGlassBrokenMesh->SetVisibility(true);
        if (UWorld* World = GetWorld())
        {
            const FVector CabWorld = TechnicalChassis
                ? TechnicalChassis->GetComponentTransform().TransformPosition(FVector(78.0, 0.0, 145.0))
                : TruckCenter + FVector(0.0, 0.0, 35.0);
            if (ARiverfrontGrenadeImpact* Burst = World->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
                    ARiverfrontGrenadeImpact::StaticClass(), FTransform(CabWorld)))
            {
                Burst->SetStyle(ERiverfrontImpactStyle::GlassShatter);
                UGameplayStatics::FinishSpawningActor(Burst, FTransform(CabWorld));
            }
        }
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TECHNICAL_GLASS_SHATTER unit=%s"), *Callsign);
    };

    auto FlattenOneTire = [&]() -> bool
    {
        // Prefer facing side tires first so the player sees the flat wheel closest to the shooter!
        TArray<int32, TInlineAllocator<4>> Intact;
        for (int32 w = 0; w < 4; ++w)
        {
            if (!TechnicalDamage.bFlatTire[w])
            {
                Intact.Add(w);
            }
        }
        if (Intact.IsEmpty())
        {
            return false;
        }
        int32 Pick = Intact[FMath::RandHelper(Intact.Num())];
        if (Source && Intact.Num() > 1)
        {
            const FVector LocalSrc = GetActorTransform().InverseTransformPosition(Source->GetActorLocation());
            const bool bRightSide = (LocalSrc.Y >= 0.0);
            TArray<int32, TInlineAllocator<4>> Facing;
            for (int32 w : Intact)
            {
                const bool bWheelRight = (w == 1 || w == 3);
                if (bWheelRight == bRightSide)
                {
                    Facing.Add(w);
                }
            }
            if (!Facing.IsEmpty())
            {
                Pick = Facing[FMath::RandHelper(Facing.Num())];
            }
        }
        TechnicalDamage.bFlatTire[Pick] = true;
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TECHNICAL_FLAT_TIRE unit=%s wheel=%d total_flats=%d"),
            *Callsign, Pick, TechnicalDamage.CountFlatTires());
        return true;
    };

    if (DamageClass == ERiverfrontDamageClass::HeavyAntiArmor)
    {
        // AT-4 / Tank cannon / RPG direct hit -> immediate catastrophic breakup & ragdoll crew ejection!
        Combat.Health = 0;
        TriggerTechnicalCatastrophicBreakup(Source, Now);
        return;
    }

    if (DamageClass == ERiverfrontDamageClass::Explosive40mm)
    {
        // 40 mm M203 / MK 19 / Hand Frag -> major damage, shattered windows, blown tires, popped hood & active vehicle fires!
        StampTechnicalBulletHoles(Source, 6);
        ShatterWindows();
        FlattenOneTire();
        if (FMath::FRand() < 0.65f)
        {
            FlattenOneTire();
        }
        TechnicalDamage.bEngineDamaged = true;
        if (!TechnicalDamage.bOnFire)
        {
            TechnicalDamage.bOnFire = true;
            TechnicalDamage.IgnitedAt = Now;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TECHNICAL_ON_FIRE unit=%s hp=%d"), *Callsign, Combat.Health);
        }
        if (Combat.Health <= 0)
        {
            TriggerTechnicalCatastrophicBreakup(Source, Now);
        }
        return;
    }

    // Small Arms (Rifles / SAW / DShK): progressive sheet-metal holes, broken glass, flat tires, damaged engine & crew casualties!
    StampTechnicalBulletHoles(Source, FMath::RandRange(3, 5));

    if (!TechnicalDamage.bGlassBroken && (HpRatio <= 0.88f || FMath::FRand() < 0.42f))
    {
        ShatterWindows();
    }

    const int32 Flats = TechnicalDamage.CountFlatTires();
    if ((Flats == 0 && (HpRatio <= 0.84f || FMath::FRand() < 0.45f))
        || (Flats == 1 && (HpRatio <= 0.62f || FMath::FRand() < 0.32f))
        || (Flats == 2 && HpRatio <= 0.36f))
    {
        FlattenOneTire();
    }

    if (!TechnicalDamage.bEngineDamaged && HpRatio <= 0.70f)
    {
        TechnicalDamage.bEngineDamaged = true;
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TECHNICAL_ENGINE_DAMAGED unit=%s hp=%d"), *Callsign, Combat.Health);
    }

    // Exposed crew vulnerability at low HP
    if (!TechnicalDamage.bGunnerDown && HpRatio <= 0.32f && FMath::FRand() < 0.48f)
    {
        TechnicalDamage.bGunnerDown = true;
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TECHNICAL_GUNNER_DOWN unit=%s"), *Callsign);
    }
    if (!TechnicalDamage.bDriverDown && HpRatio <= 0.20f && FMath::FRand() < 0.45f)
    {
        TechnicalDamage.bDriverDown = true;
        StopMoving();
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TECHNICAL_DRIVER_DOWN unit=%s"), *Callsign);
    }

    if (Combat.Health <= 0)
    {
        // Small-arms kill disables crew & sets engine ablaze (or triggers cook-off if already on fire)
        TechnicalDamage.bDriverDown = true;
        TechnicalDamage.bGunnerDown = true;
        TechnicalDamage.bEngineDamaged = true;
        if (TechnicalDamage.bOnFire)
        {
            TriggerTechnicalCatastrophicBreakup(Source, Now);
        }
        else
        {
            TechnicalDamage.bOnFire = true;
            TechnicalDamage.IgnitedAt = Now;
        }
    }
}

void ARiverfrontUnit::TriggerTechnicalCatastrophicBreakup(const ARiverfrontUnit* Source, double Now)
{
    if (TechnicalDamage.bCatastrophicKill)
    {
        return;
    }

    TechnicalDamage.bCatastrophicKill = true;
    TechnicalDamage.bOnFire = true;
    TechnicalDamage.bEngineDamaged = true;
    TechnicalDamage.bGlassBroken = true;
    TechnicalDamage.bDriverDown = true;
    TechnicalDamage.bGunnerDown = true;
    TechnicalDamage.CatastrophicAt = Now;
    if (TechnicalDamage.IgnitedAt < 0.0)
    {
        TechnicalDamage.IgnitedAt = Now;
    }

    UWorld* World = GetWorld();
    const FTransform ChassisWorld = TechnicalChassis ? TechnicalChassis->GetComponentTransform() : GetActorTransform();
    const FVector Fwd = ChassisWorld.GetRotation().RotateVector(FVector::ForwardVector);
    const FVector Right = ChassisWorld.GetRotation().RotateVector(FVector::RightVector);
    const FVector Up = FVector::UpVector;

    // 1. Massive fiery secondary fuel/ammo cook-off explosion at vehicle center
    if (World)
    {
        const FVector BlastCenter = ChassisWorld.TransformPosition(FVector(-10.0, 0.0, 105.0));
        if (ARiverfrontGrenadeImpact* Fireball = World->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
                ARiverfrontGrenadeImpact::StaticClass(), FTransform(BlastCenter)))
        {
            Fireball->SetStyle(ERiverfrontImpactStyle::TechnicalFireball);
            UGameplayStatics::FinishSpawningActor(Fireball, FTransform(BlastCenter));
        }
        if (ARiverfrontController* Ctrl = Cast<ARiverfrontController>(World->GetFirstPlayerController()))
        {
            Ctrl->NotifyMajorExplosion(BlastCenter, 3.85f, 1.45f, true);
        }
        else if (USoundBase* BlastSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverfront/Audio/SW_VehicleCookoff01.SW_VehicleCookoff01")))
        {
            UGameplayStatics::PlaySoundAtLocation(World, BlastSound, BlastCenter, 1.25f, 1.0f);
        }
    }

    // 2. Blast 8 physical 3D parts flying & tumbling outward from their exact pre-explosion transforms!
    auto SpawnFlyingPart = [&](USceneComponent* SourceComp, UStaticMesh* MeshAsset,
        const FVector& VelCm, const FRotator& SpinDeg, double GroundOffCm, bool bSmoke, const FRotator& RestPR)
    {
        if (!World || !MeshAsset || !SourceComp)
        {
            return;
        }
        const FTransform StartXform = SourceComp->GetComponentTransform();
        if (ARiverfrontVehicleDebris* Piece = World->SpawnActor<ARiverfrontVehicleDebris>(
                StartXform.GetLocation(), StartXform.GetRotation().Rotator()))
        {
            Piece->LaunchPiece(Environment, MeshAsset, StartXform, VelCm, SpinDeg, GroundOffCm, bSmoke, RestPR);
        }
    };

    if (TechnicalHoodMesh)
    {
        SpawnFlyingPart(TechnicalHoodMesh, TechnicalHoodMesh->GetStaticMesh(),
            Fwd * 420.0 + Right * FMath::FRandRange(-130.0f, 130.0f) + Up * 540.0,
            FRotator(-320.0, 110.0, 185.0), 8.0, true, FRotator(0.0, 0.0, 180.0)); // Upside-down flat hood
    }
    if (TechnicalDoorLMesh)
    {
        SpawnFlyingPart(TechnicalDoorLMesh, TechnicalDoorLMesh->GetStaticMesh(),
            -Right * 520.0 + Fwd * 150.0 + Up * 465.0,
            FRotator(160.0, -220.0, -300.0), 8.0, true, FRotator(0.0, 0.0, -90.0)); // Flat door panel on grass
    }
    if (TechnicalDoorRMesh)
    {
        SpawnFlyingPart(TechnicalDoorRMesh, TechnicalDoorRMesh->GetStaticMesh(),
            Right * 540.0 + Fwd * 115.0 + Up * 485.0,
            FRotator(-150.0, 240.0, 290.0), 8.0, true, FRotator(0.0, 0.0, 90.0)); // Flat door panel on grass
    }
    if (TechnicalTailgateMesh)
    {
        SpawnFlyingPart(TechnicalTailgateMesh, TechnicalTailgateMesh->GetStaticMesh(),
            -Fwd * 500.0 + Right * FMath::FRandRange(-120.0f, 120.0f) + Up * 440.0,
            FRotator(340.0, 90.0, -130.0), 8.0, true, FRotator(90.0, 0.0, 0.0)); // Flat tailgate on grass
    }
    // 3 wheels blast off and bounce outward across the grass (1 charred bare rim stays on SM_Technical_ChassisWreck)
    const FVector WheelDirs[3] = {
        Fwd * 360.0 - Right * 430.0 + Up * 410.0,   // FL
        Fwd * 330.0 + Right * 470.0 + Up * 445.0,   // FR
        -Fwd * 390.0 + Right * 420.0 + Up * 390.0,  // RR
    };
    const int32 DetachWheels[3] = {0, 1, 3};
    for (int32 i = 0; i < 3; ++i)
    {
        const int32 w = DetachWheels[i];
        if (TechnicalWheelMeshes.IsValidIndex(w) && TechnicalWheelMeshes[w])
        {
            SpawnFlyingPart(TechnicalWheelMeshes[w], TechnicalWheelMeshes[w]->GetStaticMesh(),
                WheelDirs[i], FRotator(400.0, 180.0 * (i == 0 ? -1.0 : 1.0), 260.0), 16.0, false, FRotator(0.0, 0.0, 90.0));
        }
    }
    // DShK heavy machine gun blasted high spinning out of the pickup bed, landing flat on its side!
    if (UStaticMesh* DShKMesh = LoadObject<UStaticMesh>(nullptr, *TechSupportAsset(TEXT("SM_DShKGun"))))
    {
        SpawnFlyingPart(SupportRecoil ? SupportRecoil.Get() : SupportYaw.Get(), DShKMesh,
            -Fwd * 290.0 + Right * 260.0 + Up * 590.0,
            FRotator(270.0, 390.0, -210.0), 12.0, true, FRotator(0.0, 0.0, 90.0));
    }

    // 3. Swap intact body for scorched crumpled skeleton & hide intact detachable parts
    if (UStaticMesh* WreckMesh = LoadObject<UStaticMesh>(nullptr, *TechnicalAsset(TEXT("SM_Technical_ChassisWreck"))))
    {
        if (TechnicalBodyMesh)
        {
            TechnicalBodyMesh->SetStaticMesh(WreckMesh);
        }
    }
    if (TechnicalHoodMesh) TechnicalHoodMesh->SetVisibility(false);
    if (TechnicalDoorLMesh) TechnicalDoorLMesh->SetVisibility(false);
    if (TechnicalDoorRMesh) TechnicalDoorRMesh->SetVisibility(false);
    if (TechnicalTailgateMesh) TechnicalTailgateMesh->SetVisibility(false);
    if (TechnicalGlassIntactMesh) TechnicalGlassIntactMesh->SetVisibility(false);
    if (TechnicalGlassBrokenMesh) TechnicalGlassBrokenMesh->SetVisibility(false);
    for (UStaticMeshComponent* WheelMesh : TechnicalWheelMeshes)
    {
        if (WheelMesh) WheelMesh->SetVisibility(false);
    }
    for (UStaticMeshComponent* StrutMesh : TechnicalStrutMeshes)
    {
        if (StrutMesh) StrutMesh->SetVisibility(false);
    }
    if (SupportYaw)
    {
        // Hide DShK gun assembly cleanly without hiding TechnicalCrew[1] (which detaches to absolute world space below!)
        TArray<USceneComponent*> Kids;
        SupportYaw->GetChildrenComponents(true, Kids);
        for (USceneComponent* Kid : Kids)
        {
            if (Kid == TechnicalCrew[1].Root || (TechnicalCrew[1].Root && Kid->IsAttachedTo(TechnicalCrew[1].Root)))
            {
                continue;
            }
            Kid->SetVisibility(false, false);
        }
    }
    if (TechnicalBulletHoles) TechnicalBulletHoles->SetVisibility(false);
    if (TechnicalBulletRims) TechnicalBulletRims->SetVisibility(false);

    // 4. Launch BOTH Driver (0) and Gunner (1) out of the Hilux as full-body ballistic ragdolls!
    FVector AwayFromHit = -Fwd;
    if (Source)
    {
        FVector Delta = GetActorLocation() - Source->GetActorLocation();
        Delta.Z = 0.0;
        if (!Delta.IsNearlyZero())
        {
            AwayFromHit = Delta.GetSafeNormal();
        }
    }
    for (int32 c = 0; c < 2; ++c)
    {
        FRiverfrontSoldierVisual& Crew = TechnicalCrew[c];
        if (!Crew.Root)
        {
            continue;
        }
        const FTransform WorldXform = Crew.Root->GetComponentTransform();
        Crew.Root->SetUsingAbsoluteLocation(true);
        Crew.Root->SetUsingAbsoluteRotation(true);
        Crew.Root->SetWorldLocationAndRotation(WorldXform.GetLocation(), WorldXform.GetRotation().Rotator());

        FTechnicalRagdoll& Rag = TechnicalRagdoll[c];
        Rag.bActive = true;
        Rag.bResting = false;
        Rag.BounceCount = 0;
        Rag.LaunchedAt = Now;
        Rag.Seed = (c == 0) ? 1.7 : 4.3;
        Rag.WorldPos = WorldXform.GetLocation() + FVector(0.0, 0.0, c == 0 ? 45.0 : 25.0);
        Rag.WorldRot = WorldXform.GetRotation().Rotator();

        if (c == 0)
        {
            // Driver hurled out the blown left cab doorway in a tumbling ballistic arc!
            Rag.Velocity = (-Right * 430.0 + Fwd * 165.0 + AwayFromHit * 155.0) + Up * 490.0;
            Rag.AngularVel = FRotator(285.0, -210.0, 340.0);
        }
        else
        {
            // Gunner blasted high out of the open pickup bed, tumbling head-over-heels onto the grass!
            Rag.Velocity = (Right * 400.0 - Fwd * 280.0 + AwayFromHit * 185.0) + Up * 565.0;
            Rag.AngularVel = FRotator(-360.0, 240.0, -300.0);
        }
    }

    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TECHNICAL_CATASTROPHIC unit=%s debris=8 ragdolls=2"), *Callsign);
}

FVector ARiverfrontUnit::FireTechnicalVisual(const ARiverfrontUnit& Target, double Now)
{
    if (!SupportYaw || !SupportElevation || !SupportRecoil)
    {
        return GetActorLocation() + FVector(0.0, 0.0, 190.0);
    }

    // 360-degree pedestal DShK tracking!
    const FVector Origin = SupportElevation->GetComponentLocation();
    const FRotator Aim = (Target.CombatAimPoint() - Origin).Rotation();
    SupportYawAngle = FRotator::NormalizeAxis(Aim.Yaw - GetActorRotation().Yaw);
    SupportPitch = FMath::Clamp(double(Aim.Pitch), -12.0, 58.0);
    SupportYaw->SetRelativeRotation(FRotator(0.0, SupportYawAngle, 0.0));
    SupportElevation->SetRelativeRotation(FRotator(SupportPitch, 0.0, 0.0));

    LastFiredAt = Now;
    LastCombatShotAt = Now;
    SupportFeed += 1.0;

    // 12.7 mm DShK recoil kicks real suspension impulse into the pickup's soft off-road springs!
    const double YawRad = FMath::DegreesToRadians(SupportYawAngle);
    TechnicalPitchVel -= FMath::Cos(YawRad) * 9.5;
    TechnicalRollVel += FMath::Sin(YawRad) * 12.0;
    TechnicalHeaveVel -= 8.0;

    const FVector Muzzle = SupportRecoil->GetComponentTransform().TransformPosition(FVector(115.4, 0.0, 11.0));
    SpawnSupportGunEffects(Muzzle, Now);
    return Muzzle;
}

void ARiverfrontUnit::PoseTechnicalCrew(double Now, float DeltaSeconds, double SteerDeg, double Kick)
{
    const double Dt = FMath::Min(static_cast<double>(DeltaSeconds), 0.05);

    // Helper: 2-bone arm IK in Torso local space (same math as PoseSoldierArm, self-contained for vehicle crew)
    auto PoseCrewArmToTarget = [](FRiverfrontSoldierVisual& Crew, int32 Limb, const FVector& HandTargetTorsoCm, const FVector& ElbowHint)
    {
        constexpr double Len = 25.5;
        USceneComponent* Upper = Crew.Arms[Limb];
        USceneComponent* Fore = Crew.Forearms[Limb];
        if (!Upper || !Fore)
        {
            return;
        }
        const FVector Shoulder = Upper->GetRelativeLocation();
        const FVector Dir = (HandTargetTorsoCm - Shoulder).GetSafeNormal();
        const double Half = FMath::Clamp(FVector::Distance(HandTargetTorsoCm, Shoulder) * 0.5, 1.0, Len - 0.15);
        const FVector Cross = (ElbowHint - Dir * FVector::DotProduct(ElbowHint, Dir)).GetSafeNormal();
        const FVector Elbow = Shoulder + Dir * Half + Cross * FMath::Sqrt(FMath::Max(0.0, Len * Len - Half * Half));
        const FVector Down(0.0, 0.0, -1.0);
        Upper->SetRelativeRotation(FQuat::FindBetweenNormals(Down, (Elbow - Shoulder).GetSafeNormal()).Rotator());
        Fore->SetRelativeLocation(Elbow);
        Fore->SetRelativeRotation(FQuat::FindBetweenNormals(Down, (HandTargetTorsoCm - Elbow).GetSafeNormal()).Rotator());
    };

    // --- 0: DRIVER & 1: GUNNER ---
    for (int32 c = 0; c < 2; ++c)
    {
        FRiverfrontSoldierVisual& Crew = TechnicalCrew[c];
        FTechnicalRagdoll& Rag = TechnicalRagdoll[c];
        if (!Crew.Root || !Crew.Hips || !Crew.Torso || !Crew.Head)
        {
            continue;
        }

        if (Rag.bActive)
        {
            // Full-body ballistic ragdoll flight, flailing limbs, ground bounces, and lifeless sprawl on grass!
            if (!Rag.bResting)
            {
                Rag.Velocity.Z -= 980.0 * Dt;
                Rag.WorldPos += Rag.Velocity * Dt;
                Rag.WorldRot.Pitch = FRotator::NormalizeAxis(Rag.WorldRot.Pitch + Rag.AngularVel.Pitch * Dt);
                Rag.WorldRot.Yaw = FRotator::NormalizeAxis(Rag.WorldRot.Yaw + Rag.AngularVel.Yaw * Dt);
                Rag.WorldRot.Roll = FRotator::NormalizeAxis(Rag.WorldRot.Roll + Rag.AngularVel.Roll * Dt);

                double GroundZ = 16.0;
                if (Environment)
                {
                    GroundZ = Environment->SurfaceZ(FVector2D(Rag.WorldPos.X / TechCm, Rag.WorldPos.Y / TechCm)) * TechCm + 16.0;
                }
                if (Rag.WorldPos.Z <= GroundZ)
                {
                    Rag.WorldPos.Z = GroundZ;
                    if (Rag.BounceCount < 2 && FMath::Abs(Rag.Velocity.Z) > 135.0)
                    {
                        Rag.Velocity.Z = -Rag.Velocity.Z * (Rag.BounceCount == 0 ? 0.30 : 0.18);
                        Rag.Velocity.X *= 0.52;
                        Rag.Velocity.Y *= 0.52;
                        Rag.AngularVel.Pitch *= 0.42;
                        Rag.AngularVel.Yaw *= 0.48;
                        Rag.AngularVel.Roll *= 0.42;
                        ++Rag.BounceCount;
                    }
                    else
                    {
                        Rag.Velocity.Z = 0.0;
                        const double Damp = FMath::Exp(-8.5 * Dt);
                        Rag.Velocity.X *= Damp;
                        Rag.Velocity.Y *= Damp;
                        // Flatten torso onto grass (face-up or face-down sprawl!)
                        const double TargetPitch = (c == 0) ? 88.0 : -88.0;
                        Rag.WorldRot.Pitch = FMath::FInterpTo(Rag.WorldRot.Pitch, TargetPitch, Dt, 10.0);
                        Rag.WorldRot.Roll = FMath::FInterpTo(Rag.WorldRot.Roll, (c == 0) ? 14.0 : -18.0, Dt, 10.0);
                        Rag.AngularVel.Pitch *= Damp;
                        Rag.AngularVel.Yaw *= Damp;
                        Rag.AngularVel.Roll *= Damp;
                        if (Rag.Velocity.SizeSquared2D() < 12.0 && FMath::Abs(Rag.WorldRot.Pitch - TargetPitch) < 3.0)
                        {
                            Rag.bResting = true;
                        }
                    }
                }
                Crew.Root->SetWorldLocationAndRotation(Rag.WorldPos, Rag.WorldRot);
            }

            // Dynamic ragdoll limb flail while airborne -> limp sprawled pose when settled!
            const double AirBlend = Rag.bResting ? 0.0 : FMath::Clamp((Rag.WorldPos.Z - (Environment ? Environment->SurfaceZ(FVector2D(Rag.WorldPos.X / TechCm, Rag.WorldPos.Y / TechCm)) * TechCm : 0.0)) / 90.0, 0.0, 1.0);
            const double FlailT = (Now - Rag.LaunchedAt) * 11.5 + Rag.Seed;
            Crew.Hips->SetRelativeLocation(FVector(0.0, 0.0, 0.0));
            Crew.Hips->SetRelativeRotation(FRotator::ZeroRotator);
            Crew.Torso->SetRelativeRotation(FRotator(10.0 * FMath::Sin(FlailT) * AirBlend, 12.0 * FMath::Cos(FlailT * 0.8) * AirBlend, 0.0));
            Crew.Head->SetRelativeRotation(FRotator(-18.0 * AirBlend + 12.0 * FMath::Sin(FlailT * 1.3) * AirBlend, (c == 0 ? 22.0 : -26.0), 14.0));

            for (int32 Limb = 0; Limb < 2; ++Limb)
            {
                const double SideS = (Limb == 0) ? -1.0 : 1.0;
                const double Phase = FlailT + Limb * 2.1;
                const double ArmPitch = FMath::Lerp(Limb == 0 ? 132.0 : 48.0, 115.0 + 48.0 * FMath::Sin(Phase), AirBlend);
                const double ArmRoll = SideS * FMath::Lerp(38.0, 56.0 + 26.0 * FMath::Cos(Phase), AirBlend);
                Crew.Arms[Limb]->SetRelativeRotation(FRotator(ArmPitch, 0.0, ArmRoll));
                const FVector Down(0.0, 0.0, -1.0);
                const FVector ElbowPos = Crew.Arms[Limb]->GetRelativeLocation() + Crew.Arms[Limb]->GetRelativeRotation().Quaternion().RotateVector(Down * 25.5);
                Crew.Forearms[Limb]->SetRelativeLocation(ElbowPos);
                Crew.Forearms[Limb]->SetRelativeRotation(FRotator(ArmPitch + FMath::Lerp(18.0, 42.0 * FMath::Cos(Phase * 1.2), AirBlend), 0.0, ArmRoll * 0.7));

                const double ThighPitch = FMath::Lerp(Limb == 0 ? 14.0 : -8.0, 32.0 * FMath::Sin(Phase * 0.9), AirBlend);
                const double ThighRoll = SideS * FMath::Lerp(18.0, 28.0, AirBlend);
                Crew.Thighs[Limb]->SetRelativeRotation(FRotator(ThighPitch, 0.0, ThighRoll));
                Crew.Shins[Limb]->SetRelativeRotation(FRotator(FMath::Lerp(Limb == 0 ? -24.0 : -12.0, -52.0 - 24.0 * FMath::Cos(Phase), AirBlend), 0.0, 0.0));
            }

            // Show spreading dark blood pool once ragdoll body hits the grass!
            if (Crew.BloodPoolProp && (Rag.BounceCount > 0 || Rag.bResting))
            {
                const double GroundZ = Environment ? Environment->SurfaceZ(FVector2D(Rag.WorldPos.X / TechCm, Rag.WorldPos.Y / TechCm)) * TechCm : 0.0;
                const double PoolGrow = FMath::Clamp((Now - Rag.LaunchedAt - 1.1) / 2.2, 0.25, 1.0);
                Crew.BloodPoolProp->SetWorldLocation(FVector(Rag.WorldPos.X, Rag.WorldPos.Y, GroundZ + 0.8));
                Crew.BloodPoolProp->SetWorldRotation(FRotator(0.0, Rag.Seed * 57.0, 0.0));
                Crew.BloodPoolProp->SetWorldScale3D(FVector(PoolGrow, PoolGrow, 1.0));
                Crew.BloodPoolProp->SetVisibility(true, true);
            }
            SyncCrewSkeleton(Crew);
            continue;
        }

        if (c == 0)
        {
            // --- DRIVER SEATED INSIDE HILUX CAB ---
            const bool bDown = TechnicalDamage.bDriverDown;
            const double Bob = bDown ? 0.0 : FMath::Sin(Now * 5.2) * 1.1;
            Crew.Hips->SetRelativeLocation(FVector(0.0, 0.0, 68.0 + Bob));
            Crew.Hips->SetRelativeRotation(FRotator::ZeroRotator);
            Crew.Torso->SetRelativeRotation(FRotator(bDown ? 44.0 : 9.0, 0.0, bDown ? -16.0 : -SteerDeg * 0.15));
            Crew.Head->SetRelativeRotation(FRotator(bDown ? 32.0 : -4.0, bDown ? -20.0 : FMath::Clamp(SteerDeg * 0.65, -24.0, 24.0), 0.0));

            // Seated legs: thighs forward onto seat cushion, shins down to pedals
            for (int32 Limb = 0; Limb < 2; ++Limb)
            {
                const double Lat = (Limb == 0) ? -1.0 : 1.0;
                Crew.Thighs[Limb]->SetRelativeRotation(FRotator(84.0, 0.0, Lat * 6.0));
                Crew.Shins[Limb]->SetRelativeRotation(FRotator(-82.0, 0.0, 0.0));
            }

            if (bDown)
            {
                PoseCrewArmToTarget(Crew, 0, FVector(28.0, -14.0, 12.0), FVector(-0.2, -0.8, -0.6));
                PoseCrewArmToTarget(Crew, 1, FVector(24.0, 16.0, 10.0), FVector(-0.2, 0.8, -0.6));
            }
            else
            {
                // Both hands gripping the Hilux steering wheel rim (~38 cm ahead of driver seat, turning with SteerDeg!)
                const double WheelRad = FMath::DegreesToRadians(SteerDeg * 1.4);
                const double RimR = 16.0;
                const FVector HandL(37.0, -RimR * FMath::Cos(WheelRad), 34.0 + RimR * 0.45 * FMath::Sin(WheelRad));
                const FVector HandR(37.0,  RimR * FMath::Cos(WheelRad), 34.0 - RimR * 0.45 * FMath::Sin(WheelRad));
                PoseCrewArmToTarget(Crew, 0, HandL, FVector(-0.30, -0.65, -0.85));
                PoseCrewArmToTarget(Crew, 1, HandR, FVector(-0.30,  0.65, -0.85));
            }
        }
        else
        {
            // --- GUNNER STANDING IN BED BEHIND DSHK 12.7 MM ---
            const bool bDown = TechnicalDamage.bGunnerDown;
            if (bDown)
            {
                Crew.Hips->SetRelativeLocation(FVector(-6.0, 4.0, 26.0));
                Crew.Hips->SetRelativeRotation(FRotator(24.0, 0.0, 18.0));
                Crew.Torso->SetRelativeRotation(FRotator(62.0, -14.0, 22.0));
                Crew.Head->SetRelativeRotation(FRotator(24.0, -28.0, 15.0));
                Crew.Thighs[0]->SetRelativeRotation(FRotator(72.0, 0.0, -16.0));
                Crew.Shins[0]->SetRelativeRotation(FRotator(-95.0, 0.0, 0.0));
                Crew.Thighs[1]->SetRelativeRotation(FRotator(60.0, 0.0, 22.0));
                Crew.Shins[1]->SetRelativeRotation(FRotator(-85.0, 0.0, 0.0));
                PoseCrewArmToTarget(Crew, 0, FVector(22.0, -20.0, 8.0), FVector(-0.2, -0.8, -0.5));
                PoseCrewArmToTarget(Crew, 1, FVector(18.0, 22.0, 6.0), FVector(-0.2, 0.8, -0.5));
            }
            else
            {
                // Braced athletic stance behind DShK spade grips, tracking pitch & vibrating with heavy 12.7 mm recoil!
                const double RecoilBack = Kick * 4.5;
                Crew.Hips->SetRelativeLocation(FVector(-RecoilBack * 0.35, 0.0, 86.0 - FMath::Abs(SupportPitch) * 0.14));
                Crew.Hips->SetRelativeRotation(FRotator::ZeroRotator);
                Crew.Torso->SetRelativeRotation(FRotator(12.0 - SupportPitch * 0.22 - Kick * 3.2, 0.0, 0.0));
                Crew.Head->SetRelativeRotation(FRotator(-SupportPitch * 0.38, 0.0, 0.0));

                // Wide braced combat footing on pickup bed floor
                Crew.Thighs[0]->SetRelativeRotation(FRotator(22.0, 0.0, -9.0));
                Crew.Shins[0]->SetRelativeRotation(FRotator(-24.0, 0.0, 0.0));
                Crew.Thighs[1]->SetRelativeRotation(FRotator(-16.0, 0.0, 11.0));
                Crew.Shins[1]->SetRelativeRotation(FRotator(-14.0, 0.0, 0.0));

                // Both hands firmly gripping DShK dual rear spade grips!
                const double GripZ = 38.0 + SupportPitch * 0.55;
                const double GripX = 43.0 - RecoilBack;
                PoseCrewArmToTarget(Crew, 0, FVector(GripX, -12.5, GripZ), FVector(-0.35, -0.75, -0.65));
                PoseCrewArmToTarget(Crew, 1, FVector(GripX,  12.5, GripZ), FVector(-0.35,  0.75, -0.65));
            }
        }
        SyncCrewSkeleton(Crew);
    }
}

void ARiverfrontUnit::UpdateTechnicalFireEffects(double Now, float DeltaSeconds)
{
    if (TechnicalPuffs.IsEmpty() || !TechnicalChassis)
    {
        return;
    }

    const double Dt = FMath::Min(static_cast<double>(DeltaSeconds), 0.05);
    const FTransform ChassisWorld = TechnicalChassis->GetComponentTransform();
    const bool bEmitEngineSteam = TechnicalDamage.bEngineDamaged && !TechnicalDamage.bOnFire && !TechnicalDamage.bCatastrophicKill;
    const bool bEmitFire = TechnicalDamage.bOnFire || TechnicalDamage.bCatastrophicKill;

    auto SpawnPuff = [&](const FVector& LocalPosCm, const FVector& VelCm, const FLinearColor& Tint,
        double Life, double StartS, double EndS, float PeakOp, bool bFlame)
    {
        FTechnicalPuff& P = TechnicalPuffs[NextTechnicalPuff];
        NextTechnicalPuff = (NextTechnicalPuff + 1) % TechnicalPuffs.Num();
        P.WorldPos = ChassisWorld.TransformPosition(LocalPosCm);
        P.Velocity = VelCm;
        P.Tint = Tint;
        P.Age = 0.0;
        P.Life = Life;
        P.StartScale = StartS;
        P.EndScale = EndS;
        P.Roll = FMath::FRandRange(0.0f, 360.0f);
        P.RollSpeed = FMath::FRandRange(-45.0f, 45.0f);
        P.PeakOpacity = PeakOp;
        P.bFlame = bFlame;
        P.bActive = true;
    };

    // Tier 1 Damaged Engine: radiator steam & grey-dark engine smoke venting from popped hood seam
    if (bEmitEngineSteam && Now >= NextTechnicalSteamAt)
    {
        NextTechnicalSteamAt = Now + 0.11;
        const bool bLightSteam = FMath::FRand() < 0.52f;
        const float Shade = bLightSteam ? FMath::FRandRange(0.66f, 0.84f) : FMath::FRandRange(0.24f, 0.42f);
        SpawnPuff(
            FVector(FMath::FRandRange(145.0f, 225.0f), FMath::FRandRange(-45.0f, 45.0f), 118.0),
            FVector(FMath::FRandRange(-30.0f, 30.0f), FMath::FRandRange(-25.0f, 40.0f), FMath::FRandRange(125.0f, 195.0f)),
            FLinearColor(Shade, Shade * 0.99f, Shade * 0.96f, 1.0f),
            FMath::FRandRange(1.05f, 1.65f),
            FMath::FRandRange(0.45f, 0.68f),
            FMath::FRandRange(1.55f, 2.35f),
            bLightSteam ? 0.52f : 0.62f,
            false);
    }

    // Tier 2 (40 mm Fire) & Tier 3 (Burning Catastrophic Wreck): vivid flickering 3D flames + rising thick black smoke column!
    if (bEmitFire && Now >= NextTechnicalFireAt)
    {
        const bool bWreck = TechnicalDamage.bCatastrophicKill;
        NextTechnicalFireAt = Now + (bWreck ? 0.065 : 0.075);

        // 1) Vivid leaping orange-yellow flame tongue (engine bay, cab, or bed)
        const int32 Zone = FMath::RandHelper(3);
        const FVector FireOrigin = (Zone == 0)
            ? FVector(FMath::FRandRange(135.0f, 215.0f), FMath::FRandRange(-48.0f, 48.0f), bWreck ? 92.0 : 122.0)
            : ((Zone == 1)
                ? FVector(FMath::FRandRange(15.0f, 90.0f), FMath::FRandRange(-52.0f, 52.0f), bWreck ? 102.0 : 155.0)
                : FVector(FMath::FRandRange(-175.0f, -55.0f), FMath::FRandRange(-52.0f, 52.0f), bWreck ? 86.0 : 118.0));

        const bool bBrightCore = FMath::FRand() < 0.45f;
        const FLinearColor FlameTint = bBrightCore
            ? FLinearColor(1.0f, FMath::FRandRange(0.70f, 0.92f), FMath::FRandRange(0.14f, 0.30f), 1.0f)
            : FLinearColor(1.0f, FMath::FRandRange(0.32f, 0.56f), 0.05f, 1.0f);
        SpawnPuff(
            FireOrigin,
            FVector(FMath::FRandRange(-25.0f, 25.0f), FMath::FRandRange(-25.0f, 25.0f), FMath::FRandRange(140.0f, 235.0f)),
            FlameTint,
            FMath::FRandRange(0.34f, 0.58f),
            bWreck ? FMath::FRandRange(0.75f, 1.15f) : FMath::FRandRange(0.55f, 0.88f),
            bWreck ? FMath::FRandRange(1.45f, 2.05f) : FMath::FRandRange(1.05f, 1.55f),
            0.92f,
            true);

        // 2) Thick roiling black oily smoke plume rising above the flames
        const float Soot = FMath::FRandRange(0.05f, 0.14f);
        SpawnPuff(
            FireOrigin + FVector(0.0, 0.0, 42.0),
            FVector(FMath::FRandRange(18.0f, 52.0f), FMath::FRandRange(8.0f, 36.0f), FMath::FRandRange(180.0f, 275.0f)),
            FLinearColor(Soot * 1.06f, Soot, Soot * 0.96f, 1.0f),
            FMath::FRandRange(1.65f, 2.65f),
            bWreck ? FMath::FRandRange(0.95f, 1.35f) : FMath::FRandRange(0.72f, 1.05f),
            bWreck ? FMath::FRandRange(2.85f, 4.10f) : FMath::FRandRange(2.25f, 3.25f),
            0.78f,
            false);
    }

    // Flickering warm orange point light
    if (TechnicalFireLight)
    {
        if (bEmitFire)
        {
            const float Flicker = 0.78f + 0.22f * FMath::Sin(static_cast<float>(Now * 23.0))
                + 0.14f * FMath::Sin(static_cast<float>(Now * 41.0 + 1.3));
            const float BaseIntensity = TechnicalDamage.bCatastrophicKill ? 24000.0f : 15500.0f;
            TechnicalFireLight->SetIntensity(BaseIntensity * Flicker);
        }
        else
        {
            TechnicalFireLight->SetIntensity(0.0f);
        }
    }

    // Camera-facing billboard orientation
    FVector CamForward = FVector::ForwardVector;
    FVector CamRight = FVector::RightVector;
    FVector CamUp = FVector::UpVector;
    if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
    {
        FVector CamLoc;
        FRotator CamRot;
        PC->GetPlayerViewPoint(CamLoc, CamRot);
        CamForward = CamRot.Vector();
        const FRotationMatrix CamMat(CamRot);
        CamRight = CamMat.GetScaledAxis(EAxis::Y);
        CamUp = CamMat.GetScaledAxis(EAxis::Z);
    }

    for (int32 i = 0; i < TechnicalPuffs.Num(); ++i)
    {
        FTechnicalPuff& P = TechnicalPuffs[i];
        if (!P.bActive)
        {
            continue;
        }
        P.Age += Dt;
        if (P.Age >= P.Life)
        {
            P.bActive = false;
            if (TechnicalFireMeshes.IsValidIndex(i) && TechnicalFireMeshes[i])
            {
                TechnicalFireMeshes[i]->SetVisibility(false);
            }
            continue;
        }
        const double T = P.Age / P.Life;
        P.WorldPos += P.Velocity * Dt;
        const double Scale = FMath::Lerp(P.StartScale, P.EndScale, P.bFlame ? T : FMath::Sqrt(T));
        const double FadeIn = FMath::Clamp(T / (P.bFlame ? 0.14 : 0.16), 0.0, 1.0);
        const double FadeOut = FMath::Pow(1.0 - T, P.bFlame ? 1.25 : 1.55);
        const float Opacity = P.PeakOpacity * static_cast<float>(FadeIn * FadeOut);

        if (TechnicalFireMeshes.IsValidIndex(i) && TechnicalFireMeshes[i])
        {
            const double RollRad = FMath::DegreesToRadians(P.Roll + P.Age * P.RollSpeed);
            const FVector BX = (CamRight * FMath::Cos(RollRad) + CamUp * FMath::Sin(RollRad)).GetSafeNormal();
            const FRotator BRot = FRotationMatrix::MakeFromZX(-CamForward, BX).Rotator();
            TechnicalFireMeshes[i]->SetWorldLocation(P.WorldPos);
            TechnicalFireMeshes[i]->SetWorldRotation(BRot);
            TechnicalFireMeshes[i]->SetWorldScale3D(FVector(Scale, Scale * (P.bFlame ? 1.25 : 1.0), 1.0));
            TechnicalFireMeshes[i]->SetVisibility(Opacity > 0.005f);
        }
        if (TechnicalFireMids.IsValidIndex(i) && TechnicalFireMids[i])
        {
            TechnicalFireMids[i]->SetVectorParameterValue(TEXT("Tint"), P.Tint);
            TechnicalFireMids[i]->SetVectorParameterValue(TEXT("Color"), P.Tint);
            TechnicalFireMids[i]->SetScalarParameterValue(TEXT("Opacity"), Opacity);
        }
    }
}

void ARiverfrontUnit::AnimateTechnical(double Now, float DeltaSeconds, const FVector2D& Direction)
{
    const double Dt = FMath::Min(static_cast<double>(DeltaSeconds), 0.05);

    if (TechnicalDamage.bCatastrophicKill)
    {
        // Scorched skeleton sits settled on its burnt bare rims while flames, smoke & ragdoll crew animate!
        if (TechnicalChassis)
        {
            TechnicalChassis->SetRelativeLocation(FVector(0.0, 0.0, -6.0));
            TechnicalChassis->SetRelativeRotation(FRotator(-2.0, 0.0, 3.5));
        }
        PoseTechnicalCrew(Now, DeltaSeconds, 0.0, 0.0);
        UpdateTechnicalFireEffects(Now, DeltaSeconds);
        UpdateSupportGunEffects(Now);
        UpdateVehicleEngineAudio(0.0, 0.0, false, DeltaSeconds);
        return;
    }

    // 1. Independent per-wheel vertical terrain/bump travel (unsprung wheel hubs move inside circular wheel arches!)
    const double SpeedNorm = FMath::Clamp(TechnicalCurrentSpeed / 10.0, 0.0, 1.3);
    const double CenterGroundZ = Environment ? Environment->SurfaceZ(GroundPosition) : (GetActorLocation().Z / TechCm);
    const FTransform ActorWorld = GetActorTransform();
    const int32 Flats = TechnicalDamage.CountFlatTires();

    double WheelAvgCm = 0.0;
    double FrontMinusRearCm = 0.0;
    double RightMinusLeftCm = 0.0;

    for (int32 w = 0; w < 4; ++w)
    {
        // Sample actual terrain height under each wheel + spatially-synced off-road field ruts (rear wheels hit bumps after front!)
        const FVector WheelWorld = ActorWorld.TransformPosition(TechWheelCoords[w] * TechCm);
        const double TerrainDeltaCm = Environment
            ? FMath::Clamp((Environment->SurfaceZ(FVector2D(WheelWorld.X / TechCm, WheelWorld.Y / TechCm)) - CenterGroundZ) * TechCm, -10.0, 10.0)
            : 0.0;
        const bool bFront = (w < 2);
        const bool bRight = (w == 1 || w == 3);
        const double AxlePhase = bFront ? 0.0 : -2.82; // 2.82 m wheelbase phase lag!
        const double TrackPhase = bRight ? 0.85 : 0.0;
        const double S = TechnicalOdometer + AxlePhase;
        const double BumpAmp = (Flats > 0 ? 5.2 : 3.6) * SpeedNorm;
        const double RoadBumpCm = BumpAmp * (0.62 * FMath::Sin(S * 1.65 + TrackPhase) + 0.38 * FMath::Sin(S * 3.85 - TrackPhase * 1.4));
        const double FlatBumpCm = (TechnicalDamage.bFlatTire[w] && TechnicalCurrentSpeed > 0.2)
            ? FMath::Sin(FMath::DegreesToRadians(TechnicalWheelPitch * 2.0)) * 2.2
            : 0.0;

        const double TargetTravelCm = FMath::Clamp(TerrainDeltaCm + RoadBumpCm + FlatBumpCm, -8.5, 9.5);
        // Wheel-hub spring-damper, 40% stiffer (k 220 -> 308) with damping scaled to hold the same damping ratio
        const double WheelAccel = 220.0 * 1.40 * (TargetTravelCm - TechnicalWheelTravel[w]) - 22.0 * 1.1832 * TechnicalWheelTravelVel[w];
        TechnicalWheelTravelVel[w] += WheelAccel * Dt;
        TechnicalWheelTravel[w] = FMath::Clamp(TechnicalWheelTravel[w] + TechnicalWheelTravelVel[w] * Dt, -9.0, 9.5);

        WheelAvgCm += TechnicalWheelTravel[w] * 0.25;
        FrontMinusRearCm += (bFront ? 0.5 : -0.5) * TechnicalWheelTravel[w];
        RightMinusLeftCm += (bRight ? 0.5 : -0.5) * TechnicalWheelTravel[w];
    }

    // 2. True 2nd-order underdamped spring-damper chassis suspension (pitch squat/dive, cornering roll, heave & settle rebound!)
    double FlatRollDeg = 0.0;
    double FlatPitchDeg = 0.0;
    double FlatDropCm = 0.0;
    if (TechnicalDamage.bFlatTire[0]) { FlatRollDeg -= 3.2; FlatPitchDeg -= 1.6; FlatDropCm -= 2.2; } // FL
    if (TechnicalDamage.bFlatTire[1]) { FlatRollDeg += 3.2; FlatPitchDeg -= 1.6; FlatDropCm -= 2.2; } // FR
    if (TechnicalDamage.bFlatTire[2]) { FlatRollDeg -= 3.2; FlatPitchDeg += 1.6; FlatDropCm -= 2.2; } // RL
    if (TechnicalDamage.bFlatTire[3]) { FlatRollDeg += 3.2; FlatPitchDeg += 1.6; FlatDropCm -= 2.2; } // RR

    // Acceleration squats rear / lifts nose (+Pitch); braking dives nose (-Pitch) -- stiffer shocks deflect 1/1.40 as far
    const double AccelPitchDeg = FMath::Clamp(TechnicalLongAccel * 0.92, -5.4, 4.4) / 1.40;
    const double RoadPitchDeg = FMath::Clamp(FrontMinusRearCm * 0.34, -3.0, 3.0);
    const double EqPitch = FlatPitchDeg + AccelPitchDeg + RoadPitchDeg;

    // Cornering lateral G leans sprung cab outward; uneven left/right wheel bumps rock side-to-side!
    const double CornerRollDeg = FMath::Clamp(-TechnicalLatAccel * 0.85, -5.8, 5.8) / 1.40;
    const double RoadRollDeg = FMath::Clamp(-RightMinusLeftCm * 0.42, -3.5, 3.5);
    const double EqRoll = FlatRollDeg + CornerRollDeg + RoadRollDeg;

    // Subtle diesel engine idle rumble + vertical weight-transfer squat/heave
    const double IdleVibCm = (TechnicalDamage.bDriverDown || TechnicalDamage.bCatastrophicKill)
        ? 0.0
        : (0.28 * FMath::Sin(Now * 34.0) * (1.0 - FMath::Min(1.0, SpeedNorm)));
    const double EqHeaveCm = FlatDropCm + WheelAvgCm * 0.55 - FMath::Abs(TechnicalLongAccel) * 0.35 + IdleVibCm;

    // Integrate pickup truck shocks. Suspension is 40% more rigid than the original soft off-road tune:
    // spring rates x1.40, damping ratio x1.40 (zeta 0.38 -> ~0.53, overshoot ~28% -> ~14%), and because a stiffer spring
    // deflects less under load the weight-transfer targets (squat/dive/lean) shrink by 1/1.40.
    constexpr double SuspStiff = 1.40;
    constexpr double SuspDamp = 1.40 * 1.1832159566199232; // zeta scale x sqrt(stiffness scale) keeps the damping *ratio* up 40%
    const double PitchAcc = 46.0 * SuspStiff * (EqPitch - TechnicalPitchCurrent) - 5.1 * SuspDamp * TechnicalPitchVel;
    TechnicalPitchVel += PitchAcc * Dt;
    TechnicalPitchCurrent = FMath::Clamp(TechnicalPitchCurrent + TechnicalPitchVel * Dt, -8.5, 8.5);

    const double RollAcc = 42.0 * SuspStiff * (EqRoll - TechnicalRollCurrent) - 4.8 * SuspDamp * TechnicalRollVel;
    TechnicalRollVel += RollAcc * Dt;
    TechnicalRollCurrent = FMath::Clamp(TechnicalRollCurrent + TechnicalRollVel * Dt, -9.5, 9.5);

    const double HeaveAcc = 54.0 * SuspStiff * (EqHeaveCm - TechnicalHeaveCurrent) - 5.8 * SuspDamp * TechnicalHeaveVel;
    TechnicalHeaveVel += HeaveAcc * Dt;
    TechnicalHeaveCurrent = FMath::Clamp(TechnicalHeaveCurrent + TechnicalHeaveVel * Dt, -10.0, 10.0);

    if (TechnicalChassis)
    {
        TechnicalChassis->SetRelativeLocation(FVector(0.0, 0.0, TechnicalHeaveCurrent));
        TechnicalChassis->SetRelativeRotation(FRotator(TechnicalPitchCurrent, 0.0, TechnicalRollCurrent));
    }

    // 3. Popped hood when engine is damaged (+13.5 deg ajar, bouncing lightly on chassis shocks!)
    const double TargetHood = TechnicalDamage.bEngineDamaged ? (13.5 + FMath::Clamp(-TechnicalPitchVel * 0.14, -2.5, 3.5)) : 0.0;
    TechnicalHoodAngle = FMath::FInterpTo(TechnicalHoodAngle, TargetHood, Dt, 9.5);
    if (TechnicalHoodPivot)
    {
        TechnicalHoodPivot->SetRelativeRotation(FRotator(TechnicalHoodAngle, 0.0, 0.0));
    }

    // 4. Unsprung wheel articulation (steering, spin, vertical travel, flat-tire squash) + live hydraulic strut compression!
    double TargetSteer = 0.0;
    if (!Direction.IsNearlyZero() && TechnicalCurrentSpeed > 0.15)
    {
        const double DesiredYaw = FVector(Direction.X, Direction.Y, 0.0).Rotation().Yaw;
        TargetSteer = FMath::Clamp(FRotator::NormalizeAxis(DesiredYaw - GetActorRotation().Yaw) * 1.25, -30.0, 30.0);
    }
    TechnicalSteerAngle = FMath::FInterpTo(TechnicalSteerAngle, TargetSteer, Dt, 8.5);

    for (int32 w = 0; w < 4 && w < TechnicalWheelPivots.Num(); ++w)
    {
        const bool bFlat = TechnicalDamage.bFlatTire[w];
        const FVector BaseCm = TechWheelCoords[w] * TechCm;
        const double WheelZOffsetCm = TechnicalWheelTravel[w] + (bFlat ? -7.5 : 0.0);
        const FVector HubLocalCm = BaseCm + FVector(0.0, 0.0, WheelZOffsetCm);
        if (TechnicalWheelPivots[w])
        {
            TechnicalWheelPivots[w]->SetRelativeLocation(HubLocalCm);
            TechnicalWheelPivots[w]->SetRelativeRotation(FRotator(0.0, (w < 2) ? TechnicalSteerAngle : 0.0, 0.0));
            TechnicalWheelPivots[w]->SetRelativeScale3D(bFlat ? FVector(1.06, 1.06, 0.72) : FVector::OneVector);
        }
        if (TechnicalWheelSpinners.IsValidIndex(w) && TechnicalWheelSpinners[w])
        {
            TechnicalWheelSpinners[w]->SetRelativeRotation(FRotator(TechnicalWheelPitch, 0.0, 0.0));
        }

        // Dynamically compress/extend & angle each yellow shock strut from chassis shock tower to moving wheel hub!
        if (TechnicalStrutPivots.IsValidIndex(w) && TechnicalStrutPivots[w] && TechnicalChassis)
        {
            const FVector StrutTopInActor = TechnicalChassis->GetRelativeTransform().TransformPosition(TechStrutTopCoords[w] * TechCm);
            const FVector AxleMountInActor = FVector(HubLocalCm.X, TechStrutTopCoords[w].Y * TechCm, HubLocalCm.Z);
            const double StrutLenCm = FMath::Clamp(FVector::Distance(StrutTopInActor, AxleMountInActor), 22.0, 56.0);
            const double ScaleZ = StrutLenCm / 42.0; // Rest strut length = 0.42 m (42 cm)
            TechnicalStrutPivots[w]->SetRelativeScale3D(FVector(1.0, 1.0, ScaleZ));
        }
    }

    const double Kick = FMath::Square(FMath::Clamp(1.0 - (Now - LastFiredAt) / 0.095, 0.0, 1.0));

    // 4. 360-degree Bed DShK target tracking & recoil (stops tracking if Gunner is down)
    if (!TechnicalDamage.bGunnerDown && SupportYaw && SupportElevation && SupportRecoil)
    {
        if (AttackTarget && AttackTarget->IsAlive())
        {
            const FVector Origin = SupportElevation->GetComponentLocation();
            const FRotator Aim = (AttackTarget->CombatAimPoint() - Origin).Rotation();
            const double DesiredYaw = FRotator::NormalizeAxis(Aim.Yaw - GetActorRotation().Yaw);
            const double DesiredPitch = FMath::Clamp(double(Aim.Pitch), -12.0, 58.0);
            SupportYawAngle = FRotator::NormalizeAxis(SupportYawAngle + FRotator::NormalizeAxis(DesiredYaw - SupportYawAngle) * FMath::Clamp(Dt * 6.5, 0.0, 1.0));
            SupportPitch = FMath::FInterpTo(SupportPitch, DesiredPitch, Dt, 6.5);
        }
        SupportYaw->SetRelativeRotation(FRotator(0.0, SupportYawAngle, 0.0));
        SupportElevation->SetRelativeRotation(FRotator(SupportPitch + 2.2 * Kick, 0.0, 0.0));
        SupportRecoil->SetRelativeLocation(FVector(-3.1 * Kick, 0.0, 0.0));
    }

    // 5. Driver, Gunner, engine steam / 40 mm vehicle flames, DShK brass/muzzle smoke, and engine audio
    PoseTechnicalCrew(Now, DeltaSeconds, TechnicalSteerAngle, Kick);
    UpdateTechnicalFireEffects(Now, DeltaSeconds);
    UpdateSupportGunEffects(Now);
    UpdateVehicleEngineAudio(SpeedNorm, TechnicalLongAccel, IsAlive() && !TechnicalDamage.bDriverDown, DeltaSeconds);
}
