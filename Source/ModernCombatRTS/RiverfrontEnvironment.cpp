#include "RiverfrontEnvironment.h"

#include "RiverfrontCombat.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "RiverfrontSquad.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr double Metre = 100.0;
constexpr double BridgeY = -12.0;
constexpr double BridgeHalfWidth = 6.7;
constexpr float Grade = 2.25f;

double Ease(double A, double B, double X)
{
    const double T = FMath::Clamp((X - A) / (B - A), 0.0, 1.0);
    return T * T * (3.0 - 2.0 * T);
}

FLinearColor WaterColor(double U, double Y)
{
    const double Edge = FMath::Pow(FMath::Abs(U * 2.0 - 1.0), 6.0);
    const double Shift = 0.5 + 0.5 * FMath::Sin(Y * 0.084 + U * 7.0);
    return FMath::Lerp(FLinearColor(0.063f, 0.114f, 0.13f), FLinearColor(0.115f, 0.147f, 0.098f), Edge * 0.76 + Shift * 0.11);
}
}

ARiverfrontEnvironment::ARiverfrontEnvironment()
{
    USceneComponent* Base = CreateDefaultSubobject<USceneComponent>(TEXT("Scene"));
    Base->SetMobility(EComponentMobility::Static);
    SetRootComponent(Base);
    Ground = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("RiverValley"));
    Ground->SetupAttachment(Base);
    Ground->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Water = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Water"));
    Water->SetupAttachment(Base);
    Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Water->SetCastShadow(false);
    Canopies = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Canopies"));
    Canopies->SetupAttachment(Base);
    Canopies->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
    Shapes = {Cube.Object, Cylinder.Object, Sphere.Object, Cone.Object};

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Deciduous(TEXT("/Game/Riverfront/Foliage/SM_RiverfrontTree.SM_RiverfrontTree"));
    DetailedTrees = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("DeciduousTrees"));
    DetailedTrees->SetupAttachment(Base);
    DetailedTrees->SetMobility(EComponentMobility::Static);
    DetailedTrees->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DetailedTrees->SetStaticMesh(Deciduous.Object);
    DetailedTrees->bAutoRebuildTreeOnInstanceChanges = false;

    SandboxGridMesh = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("SandboxGrid"));
    SandboxGridMesh->SetupAttachment(Base);
    SandboxGridMesh->SetMobility(EComponentMobility::Movable);
    SandboxGridMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SandboxGridMesh->SetCastShadow(false);
    SandboxGridMesh->SetStaticMesh(Cube.Object);
    SandboxGridMesh->bAutoRebuildTreeOnInstanceChanges = false;

    SandboxBorderMesh = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("SandboxBorder"));
    SandboxBorderMesh->SetupAttachment(Base);
    SandboxBorderMesh->SetMobility(EComponentMobility::Movable);
    SandboxBorderMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SandboxBorderMesh->SetCastShadow(false);
    SandboxBorderMesh->SetStaticMesh(Cube.Object);
    SandboxBorderMesh->bAutoRebuildTreeOnInstanceChanges = false;

    SandboxWallMesh = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("SandboxWalls"));
    SandboxWallMesh->SetupAttachment(Base);
    SandboxWallMesh->SetMobility(EComponentMobility::Movable);
    SandboxWallMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SandboxWallMesh->SetCastShadow(true);
    SandboxWallMesh->SetStaticMesh(Cube.Object);
    SandboxWallMesh->bAutoRebuildTreeOnInstanceChanges = false;

    SandboxWallCapMesh = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("SandboxWallCaps"));
    SandboxWallCapMesh->SetupAttachment(Base);
    SandboxWallCapMesh->SetMobility(EComponentMobility::Movable);
    SandboxWallCapMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SandboxWallCapMesh->SetCastShadow(true);
    SandboxWallCapMesh->SetStaticMesh(Cube.Object);
    SandboxWallCapMesh->bAutoRebuildTreeOnInstanceChanges = false;

    BulletPockmarkOuterMesh = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("BulletPockmarksOuter"));
    BulletPockmarkOuterMesh->SetupAttachment(Base);
    BulletPockmarkOuterMesh->SetMobility(EComponentMobility::Movable);
    BulletPockmarkOuterMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BulletPockmarkOuterMesh->SetCastShadow(false);
    BulletPockmarkOuterMesh->SetStaticMesh(Cylinder.Object);
    BulletPockmarkOuterMesh->bAutoRebuildTreeOnInstanceChanges = false;

    BulletPockmarkCoreMesh = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("BulletPockmarksCore"));
    BulletPockmarkCoreMesh->SetupAttachment(Base);
    BulletPockmarkCoreMesh->SetMobility(EComponentMobility::Movable);
    BulletPockmarkCoreMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BulletPockmarkCoreMesh->SetCastShadow(false);
    BulletPockmarkCoreMesh->SetStaticMesh(Cylinder.Object);
    BulletPockmarkCoreMesh->bAutoRebuildTreeOnInstanceChanges = false;

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    BlastCraterMesh = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("BlastCraters"));
    BlastCraterMesh->SetupAttachment(Base);
    BlastCraterMesh->SetMobility(EComponentMobility::Movable);
    BlastCraterMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BlastCraterMesh->SetCastShadow(false);
    if (Plane.Succeeded())
    {
        BlastCraterMesh->SetStaticMesh(Plane.Object);
    }
    BlastCraterMesh->bAutoRebuildTreeOnInstanceChanges = false;
}

UStaticMesh* ARiverfrontEnvironment::GetShape(ERiverShape Shape) const
{
    return Shapes[static_cast<int32>(Shape)];
}

UMaterialInterface* ARiverfrontEnvironment::GetSurface(FName Name) const
{
    return Surfaces.FindRef(Name);
}

void ARiverfrontEnvironment::Build(ERiverfrontMapKind InMapKind, double InSandboxSize)
{
    MapKind = InMapKind;
    SandboxSize = FMath::Clamp(InSandboxSize, 60.0, 320.0);
    for (const TCHAR* Name : {TEXT("Grass"), TEXT("Asphalt"), TEXT("Concrete"), TEXT("Brick"), TEXT("Roof"),
        TEXT("Siding"), TEXT("Gravel"), TEXT("Water"), TEXT("Steel"), TEXT("Paint"), TEXT("Marking"),
        TEXT("Dark"), TEXT("Glass"), TEXT("Light"), TEXT("Rust"), TEXT("Navy"), TEXT("Olive"),
        TEXT("OliveLight"), TEXT("Skin"), TEXT("Sand"), TEXT("Bark"), TEXT("LeafDark"),
        TEXT("Leaf"), TEXT("LeafGold"), TEXT("Stone")})
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Materials/M_%s.M_%s"), Name, Name);
        UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *Path);
        checkf(Material, TEXT("Missing riverfront surface %s"), Name);
        Surfaces.Add(FName(Name), Material);
    }

    // Deep dark crimson blood materials (soaked uniform stain + glossy wet ground blood pool & coagulated center)
    if (UMaterialInterface* BaseSurface = Surfaces.FindRef("Rust"))
    {
        auto MakeBloodMat = [this, BaseSurface](FName Key, const FLinearColor& Tint, float Roughness)
        {
            if (UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(BaseSurface, this))
            {
                Mat->SetVectorParameterValue(TEXT("Tint"), Tint);
                Mat->SetScalarParameterValue(TEXT("Roughness"), Roughness);
                Mat->SetScalarParameterValue(TEXT("Metallic"), 0.0f);
                Mat->SetScalarParameterValue(TEXT("Emission"), 0.0f);
                Surfaces.Add(Key, Mat);
            }
        };
        MakeBloodMat("BloodStain", FLinearColor(0.145f, 0.008f, 0.009f, 1.0f), 0.62f);
        MakeBloodMat("BloodPool", FLinearColor(0.088f, 0.004f, 0.006f, 1.0f), 0.14f);
        MakeBloodMat("BloodPoolCore", FLinearColor(0.042f, 0.002f, 0.003f, 1.0f), 0.10f);
        MakeBloodMat("BurlapDark", FLinearColor(0.32f, 0.27f, 0.18f, 1.0f), 0.92f);
        MakeBloodMat("Charred", FLinearColor(0.06f, 0.055f, 0.052f, 1.0f), 0.88f);
        MakeBloodMat("SmokeLight", FLinearColor(0.84f, 0.85f, 0.82f, 1.0f), 0.98f);
        MakeBloodMat("SmokeMid", FLinearColor(0.70f, 0.72f, 0.70f, 1.0f), 0.98f);
        MakeBloodMat("SmokeBase", FLinearColor(0.56f, 0.58f, 0.56f, 1.0f), 0.98f);
        MakeBloodMat("SmokeYellow", FLinearColor(0.96f, 0.82f, 0.14f, 1.0f), 0.42f);
    }

    const FString USFolder = TEXT("/Game/Riverfront/Infantry/US/");
    USInfantryBody = LoadObject<USkeletalMesh>(nullptr, *(USFolder + TEXT("SK_USInfantry.SK_USInfantry")));
    check(USInfantryBody);
    USInfantryHeads.Reset(RiverfrontSquadSize);
    for (int32 Index = 0; Index < RiverfrontSquadSize; ++Index)
    {
        const FString Name = FString::Printf(TEXT("SM_USHead%02d"), Index + 1);
        UStaticMesh* Head = LoadObject<UStaticMesh>(nullptr, *(USFolder + Name + TEXT(".") + Name));
        checkf(Head, TEXT("Missing US infantry head %s"), *Name);
        USInfantryHeads.Add(Head);
    }
    const FString GearPath = USFolder + TEXT("M_USGear.M_USGear");
    UMaterialInterface* USGear = LoadObject<UMaterialInterface>(nullptr, *GearPath);
    check(USGear);
    Surfaces.Add("USGear", USGear);
    for (const TCHAR* Rank : {TEXT("PFC"), TEXT("SPC"), TEXT("SGT"), TEXT("SSG")})
    {
        const FString Name = FString(TEXT("MI_Uniform_")) + Rank;
        UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *(USFolder + Name + TEXT(".") + Name));
        checkf(Material, TEXT("Missing US infantry uniform %s"), Rank);
        Surfaces.Add(FName(Rank), Material);
    }
    static const TCHAR* InfantryNames[] = {TEXT("Torso"), TEXT("Head"), TEXT("Pack"), TEXT("Sleeve"), TEXT("Forearm"),
        TEXT("Pelvis"), TEXT("Thigh"), TEXT("Shin"), TEXT("M4A1"), TEXT("M249_Art"), TEXT("M16A1_M203_Art"), TEXT("LightMortar"),
        TEXT("US_AT4"), TEXT("US_AT4_Rocket")};
    for (const TCHAR* Name : InfantryNames)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Infantry/SM_%s.SM_%s"), Name, Name);
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
        checkf(Mesh, TEXT("Missing Riverfront infantry mesh %s"), Name);
        InfantryMeshes.Add(FName(Name), Mesh);
    }
    for (const FRiverfrontCarbineArt& Art : RiverfrontCarbines)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Infantry/Carbines/SM_%s.SM_%s"), Art.Mesh, Art.Mesh);
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
        checkf(Mesh, TEXT("Missing Riverfront carbine mesh %s"), Art.Mesh);
        InfantryMeshes.Add(FName(Art.Mesh), Mesh);
    }
    const FString OpforFolder = TEXT("/Game/Riverfront/Infantry/OPFOR/");
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(RiverfrontOpforRoster); ++Index)
    {
        const FString Name = FString::Printf(TEXT("SK_OPFOR_%02d"), Index + 1);
        USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, *(OpforFolder + Name + TEXT(".") + Name));
        checkf(Body, TEXT("Missing OPFOR infantry body %s"), *Name);
        OpforInfantryBodies.Add(Body);
    }
    for (const TCHAR* Name : {TEXT("OPFOR_AK47"), TEXT("OPFOR_PKM"), TEXT("OPFOR_SVD"), TEXT("OPFOR_RPG"), TEXT("OPFOR_RPGTube"), TEXT("OPFOR_RPGRocket"), TEXT("OPFOR_RPGPack")})
    {
        const FString Asset = FString(TEXT("SM_")) + Name;
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(OpforFolder + Asset + TEXT(".") + Asset));
        checkf(Mesh, TEXT("Missing OPFOR equipment %s"), Name);
        InfantryMeshes.Add(FName(Name), Mesh);
    }
    Surfaces.Add("InfantryPaint", LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverfront/Materials/M_InfantryPaint.M_InfantryPaint")));
    Surfaces.Add("InfantryOpfor", LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Riverfront/Materials/MI_InfantryOpfor.MI_InfantryOpfor")));

    for (const TCHAR* Name : {TEXT("SM_Wreck_Hilux"), TEXT("SM_Wreck_T72"), TEXT("SM_Wreck_BMP2"),
        TEXT("SM_CamoNet"), TEXT("SM_DenseBrush"), TEXT("SM_Cornfield")})
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/CoverProps/%s.%s"), Name, Name);
        if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path))
        {
            CoverPropMeshes.Add(FName(Name), Mesh);
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("Missing cover prop mesh %s"), *Path);
        }
    }

    if (BulletPockmarkOuterMesh)
    {
        BulletPockmarkOuterMesh->SetMaterial(0, GetSurface("Stone"));
    }
    if (BulletPockmarkCoreMesh)
    {
        BulletPockmarkCoreMesh->SetMaterial(0, GetSurface("Charred"));
    }
    if (BlastCraterMesh)
    {
        if (UMaterialInterface* CraterMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Effects/M_BlastCrater.M_BlastCrater")))
        {
            BlastCraterMesh->SetMaterial(0, CraterMat);
        }
        else
        {
            BlastCraterMesh->SetMaterial(0, GetSurface("Charred"));
        }
    }

    if (IsSandbox())
    {
        const double Half = SandboxSize * 0.5;
        PlayableBounds = FBox2D(FVector2D(-Half, -Half), FVector2D(Half, Half));
        BuildSandboxTerrain();
        BuildSandboxGrid();
        BuildLighting();
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SANDBOX_READY size=%.0fm"), SandboxSize);
    }
    else
    {
        PlayableBounds = FBox2D(FVector2D(-129.0, -100.0), FVector2D(117.0, 66.0));
        BuildTerrain();
        BuildInfrastructure();
        BuildIndustry();
        BuildVegetation();
        BuildLighting();
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SCENE_READY batches=%d"), Batches.Num());
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_INFANTRY_ART meshes=%d"), InfantryMeshes.Num());
}

void ARiverfrontEnvironment::ResizeSandbox(double NewSizeMetres)
{
    if (!IsSandbox())
    {
        return;
    }
    SandboxSize = FMath::Clamp(NewSizeMetres, 60.0, 320.0);
    const double Half = SandboxSize * 0.5;
    PlayableBounds = FBox2D(FVector2D(-Half, -Half), FVector2D(Half, Half));
    BuildSandboxTerrain();
    BuildSandboxGrid();
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SANDBOX_RESIZED size=%.0fm"), SandboxSize);
}

float ARiverfrontEnvironment::RiverCenter(float Y)
{
    return 57.0f + 11.0f * FMath::Sin(Y / 95.0f) + 3.0f * FMath::Sin(Y / 38.0f);
}

float ARiverfrontEnvironment::RiverHalfWidth(float Y)
{
    return 17.0f + 2.45f * FMath::Cos(Y / 72.0f) + 0.9f * FMath::Sin(Y / 22.0f);
}

float ARiverfrontEnvironment::Height(float X, float Y)
{
    const double BankDistance = FMath::Abs(X - RiverCenter(Y)) - RiverHalfWidth(Y);
    const double Land = Ease(-3.8, 5.3, BankDistance);
    const double Outside = FMath::Max(Ease(104, 174, FMath::Abs(X)), Ease(86, 152, FMath::Abs(Y)));
    const double GroundNoise = FMath::PerlinNoise2D(FVector2D(X * 0.032, Y * 0.032)) * 2.1;
    const double Fold = FMath::Max(0.0, FMath::PerlinNoise2D(FVector2D(X / 115.0, Y / 155.0)) + 0.42);
    const double FarSlope = Ease(150, 360, FMath::Sqrt(X * X + Y * Y));
    const double WestHill = 34.0 * FMath::Exp(-FMath::Square((X + 270.0) / 145.0) - FMath::Square((Y + 166.0) / 238.0));
    const double EastHill = 53.0 * FMath::Exp(-FMath::Square((X - 322.0) / 140.0) - FMath::Square((Y + 218.0) / 211.0));
    const double Hill = FarSlope * (WestHill + EastHill + 42.0 * Fold) * Ease(4.0, 79.0, BankDistance);
    return FMath::Lerp(-2.2 - 0.04 * FMath::Min(20.0, FMath::Abs(BankDistance)), Grade + Outside * GroundNoise + Hill, Land);
}

float ARiverfrontEnvironment::SurfaceZ(FVector2D Position) const
{
    if (IsSandbox())
    {
        return Grade;
    }
    if (FMath::Abs(Position.Y - BridgeY) < BridgeHalfWidth && Position.X > 29 && Position.X < 91)
    {
        return 2.62f;
    }
    for (const FBox2D& Area : PavedAreas)
    {
        if (Area.IsInside(Position))
        {
            return Grade + 0.12f;
        }
    }
    return Height(Position.X, Position.Y);
}

bool ARiverfrontEnvironment::CanMoveTo(FVector2D Position, float Clearance) const
{
    if (IsSandbox())
    {
        if (Position.X < PlayableBounds.Min.X + Clearance || Position.X > PlayableBounds.Max.X - Clearance ||
            Position.Y < PlayableBounds.Min.Y + Clearance || Position.Y > PlayableBounds.Max.Y - Clearance)
        {
            return false;
        }
    }
    else if (Position.X < -129 || Position.X > 117 || Position.Y < -100 || Position.Y > 66)
    {
        return false;
    }
    for (const FBox2D& Building : Obstacles)
    {
        if (Building.ExpandBy(Clearance).IsInside(Position))
        {
            return false;
        }
    }
    if (LowCover.ContainsByPredicate([Position, Clearance](const FBox2D& Barrier)
    {
        return Barrier.ExpandBy(Clearance).IsInside(Position);
    }))
    {
        return false;
    }
    return IsSandbox() || SurfaceZ(Position) > 1.15f;
}

bool ARiverfrontEnvironment::HasClearShot(FVector2D Origin, FVector2D Target) const
{
    return !Obstacles.ContainsByPredicate([Origin, Target](const FBox2D& Bounds)
    {
        return RiverfrontSegmentHitsBox(Origin, Target, Bounds);
    });
}

const TCHAR* ARiverfrontEnvironment::CoverTypeLabel(ERiverfrontCoverType Type)
{
    switch (Type)
    {
    case ERiverfrontCoverType::JerseyWall: return TEXT("JERSEY WALL");
    case ERiverfrontCoverType::SandbagEmplacement: return TEXT("SANDBAGS");
    case ERiverfrontCoverType::HescoBastion: return TEXT("HESCO BASTION");
    case ERiverfrontCoverType::RubblePile: return TEXT("RUBBLE");
    case ERiverfrontCoverType::HiluxWreck: return TEXT("HILUX WRECK");
    case ERiverfrontCoverType::T72Wreck: return TEXT("T-72 WRECK");
    case ERiverfrontCoverType::BMP2Wreck: return TEXT("BMP-2 WRECK");
    default: return TEXT("COVER");
    }
}

const TCHAR* ARiverfrontEnvironment::ConcealmentTypeLabel(ERiverfrontConcealmentType Type)
{
    switch (Type)
    {
    case ERiverfrontConcealmentType::TallGrass: return TEXT("TALL GRASS");
    case ERiverfrontConcealmentType::DenseBrush: return TEXT("BRUSH");
    case ERiverfrontConcealmentType::WoodlandCopse: return TEXT("WOODS");
    case ERiverfrontConcealmentType::CamoNetting: return TEXT("CAMO NET");
    case ERiverfrontConcealmentType::Cornfield: return TEXT("CORNFIELD");
    case ERiverfrontConcealmentType::SmokeScreen: return TEXT("SMOKE");
    default: return TEXT("CONCEALMENT");
    }
}

bool ARiverfrontEnvironment::EvaluateCover(FVector2D DefenderPos, FVector2D AttackerPos,
    ERiverfrontCoverType& OutType, float& OutSmallArmsMult, float& OutBlastMult) const
{
    OutType = ERiverfrontCoverType::JerseyWall;
    OutSmallArmsMult = 1.0f;
    OutBlastMult = 1.0f;
    if (FVector2D::DistSquared(DefenderPos, AttackerPos) < FMath::Square(3.5))
    {
        return false;
    }

    bool bFound = false;
    for (const FRiverfrontCoverEntry& Entry : CoverEntries)
    {
        const bool bNear = Entry.Bounds.ExpandBy(3.8).IsInside(DefenderPos);
        const bool bAttackerOutside = !Entry.Bounds.ExpandBy(1.5).IsInside(AttackerPos);
        if (!bNear || !bAttackerOutside)
        {
            continue;
        }
        const bool bOppositeSide = Entry.bOmnidirectional
            || FVector2D::DotProduct(DefenderPos - Entry.Center, AttackerPos - Entry.Center) < 0.0;
        const bool bProtects = Entry.bOmnidirectional
            || (bOppositeSide && RiverfrontSegmentHitsBox(AttackerPos, DefenderPos, Entry.Bounds.ExpandBy(0.06)));
        if (bProtects && (!bFound || Entry.SmallArmsMult < OutSmallArmsMult))
        {
            bFound = true;
            OutType = Entry.Type;
            OutSmallArmsMult = Entry.SmallArmsMult;
            OutBlastMult = Entry.BlastMult;
        }
    }
    if (bFound)
    {
        return true;
    }

    // Legacy Riverfront map LowCover boxes without explicit CoverEntries default to standard concrete cover (-50%)
    if (CoverEntries.IsEmpty())
    {
        for (const FBox2D& Barrier : LowCover)
        {
            const FVector2D BCenter = Barrier.GetCenter();
            const bool bOppositeSide = FVector2D::DotProduct(DefenderPos - BCenter, AttackerPos - BCenter) < 0.0;
            if (bOppositeSide && Barrier.ExpandBy(3.8).IsInside(DefenderPos) &&
                !Barrier.ExpandBy(1.5).IsInside(AttackerPos) &&
                RiverfrontSegmentHitsBox(AttackerPos, DefenderPos, Barrier.ExpandBy(0.06)))
            {
                OutType = ERiverfrontCoverType::JerseyWall;
                OutSmallArmsMult = 0.50f;
                OutBlastMult = 1.00f;
                return true;
            }
        }
    }
    return false;
}

bool ARiverfrontEnvironment::IsInDirectionalCover(FVector2D DefenderPos, FVector2D AttackerPos) const
{
    ERiverfrontCoverType UnusedType = ERiverfrontCoverType::JerseyWall;
    float UnusedSmall = 1.0f;
    float UnusedBlast = 1.0f;
    return EvaluateCover(DefenderPos, AttackerPos, UnusedType, UnusedSmall, UnusedBlast);
}

bool ARiverfrontEnvironment::EvaluateConcealment(FVector2D Position, ERiverfrontConcealmentType& OutType,
    float& OutDetectionMult, float& OutSmallArmsAimMult) const
{
    OutType = ERiverfrontConcealmentType::DenseBrush;
    OutDetectionMult = 1.0f;
    OutSmallArmsAimMult = 1.0f;
    bool bFound = false;

    for (const FRiverfrontConcealmentEntry& Entry : ConcealmentEntries)
    {
        if (Entry.Bounds.ExpandBy(0.85).IsInside(Position)
            || FVector2D::DistSquared(Position, Entry.Center) <= FMath::Square(Entry.Radius + 0.55))
        {
            if (!bFound || Entry.DetectionMult < OutDetectionMult)
            {
                bFound = true;
                OutType = Entry.Type;
                OutDetectionMult = Entry.DetectionMult;
                OutSmallArmsAimMult = Entry.SmallArmsAimMult;
            }
        }
    }
    for (const FRiverfrontDynamicSmokeCloud& Cloud : DynamicSmokeClouds)
    {
        const FVector2D Rel = Position - Cloud.Center;
        const FVector2D Right = Cloud.AxisRight.IsNearlyZero() ? FVector2D(0.0, 1.0) : Cloud.AxisRight.GetSafeNormal();
        const FVector2D Fwd(-Right.Y, Right.X);
        const double U = FVector2D::DotProduct(Rel, Right);
        const double V = FVector2D::DotProduct(Rel, Fwd);
        const double EffW = FMath::Max(0.8, Cloud.HalfWidth + 0.55);
        const double EffD = FMath::Max(0.8, Cloud.HalfDepth + 0.55);
        const bool bInEllipse = (U * U) / (EffW * EffW) + (V * V) / (EffD * EffD) <= 1.0;
        const bool bInCircle = Rel.SizeSquared() <= FMath::Square(Cloud.Radius + 0.45);
        if (bInEllipse || bInCircle)
        {
            if (!bFound || 0.25f < OutDetectionMult)
            {
                bFound = true;
                OutType = ERiverfrontConcealmentType::SmokeScreen;
                OutDetectionMult = 0.25f;
                OutSmallArmsAimMult = 0.60f;
            }
        }
    }
    if (bFound)
    {
        return true;
    }

    // Main Riverfront brush clusters provide default brush concealment
    for (const FVector2D& Plant : Brush)
    {
        if (FVector2D::DistSquared(Position, Plant) <= FMath::Square(2.2))
        {
            OutType = ERiverfrontConcealmentType::DenseBrush;
            OutDetectionMult = 0.55f;
            OutSmallArmsAimMult = 0.78f;
            return true;
        }
    }
    return false;
}

bool ARiverfrontEnvironment::IsLineBlockedBySmoke(FVector2D Origin, FVector2D Target) const
{
    if (FVector2D::DistSquared(Origin, Target) < FMath::Square(14.0))
    {
        return false;
    }
    for (const FRiverfrontConcealmentEntry& Entry : ConcealmentEntries)
    {
        if (Entry.bBlocksLOSThrough && RiverfrontSegmentHitsBox(Origin, Target, Entry.Bounds.ExpandBy(0.45)))
        {
            return true;
        }
    }
    for (const FRiverfrontDynamicSmokeCloud& Cloud : DynamicSmokeClouds)
    {
        const FVector2D Right = Cloud.AxisRight.IsNearlyZero() ? FVector2D(0.0, 1.0) : Cloud.AxisRight.GetSafeNormal();
        const FVector2D Fwd(-Right.Y, Right.X);
        const FVector2D RelA = Origin - Cloud.Center;
        const FVector2D RelB = Target - Cloud.Center;
        const FVector2D LocalA(FVector2D::DotProduct(RelA, Fwd), FVector2D::DotProduct(RelA, Right));
        const FVector2D LocalB(FVector2D::DotProduct(RelB, Fwd), FVector2D::DotProduct(RelB, Right));
        const FBox2D LocalBox(
            FVector2D(-(Cloud.HalfDepth + 0.35), -(Cloud.HalfWidth + 0.35)),
            FVector2D(Cloud.HalfDepth + 0.35, Cloud.HalfWidth + 0.35));
        if (RiverfrontSegmentHitsBox(LocalA, LocalB, LocalBox))
        {
            return true;
        }
    }
    return false;
}

void ARiverfrontEnvironment::SetDynamicSmokeCloud(uint32 CloudId, FVector2D Center, double Radius,
    FVector2D AxisRight, double HalfWidth, double HalfDepth)
{
    if (CloudId == 0)
    {
        return;
    }
    const FVector2D NormRight = AxisRight.IsNearlyZero() ? FVector2D(0.0, 1.0) : AxisRight.GetSafeNormal();
    for (FRiverfrontDynamicSmokeCloud& Cloud : DynamicSmokeClouds)
    {
        if (Cloud.Id == CloudId)
        {
            Cloud.Center = Center;
            Cloud.AxisRight = NormRight;
            Cloud.Radius = FMath::Max(0.5, Radius);
            Cloud.HalfWidth = FMath::Max(0.5, HalfWidth);
            Cloud.HalfDepth = FMath::Max(0.5, HalfDepth);
            return;
        }
    }
    FRiverfrontDynamicSmokeCloud Entry;
    Entry.Id = CloudId;
    Entry.Center = Center;
    Entry.AxisRight = NormRight;
    Entry.Radius = FMath::Max(0.5, Radius);
    Entry.HalfWidth = FMath::Max(0.5, HalfWidth);
    Entry.HalfDepth = FMath::Max(0.5, HalfDepth);
    DynamicSmokeClouds.Add(Entry);
}

void ARiverfrontEnvironment::RemoveDynamicSmokeCloud(uint32 CloudId)
{
    DynamicSmokeClouds.RemoveAll([CloudId](const FRiverfrontDynamicSmokeCloud& Cloud)
    {
        return Cloud.Id == CloudId;
    });
}

void ARiverfrontEnvironment::ClearDynamicSmokeClouds()
{
    DynamicSmokeClouds.Reset();
}

float ARiverfrontEnvironment::GetMovementSpeedMultiplier(FVector2D Position) const
{
    for (const FRiverfrontConcealmentEntry& Entry : ConcealmentEntries)
    {
        if (Entry.bSlowsMovement && Entry.Bounds.IsInside(Position))
        {
            return 0.72f;
        }
    }
    return 1.0f;
}

bool ARiverfrontEnvironment::FindCoverWallNear(FVector2D AnchorPos, FVector2D ThreatDir, FBox2D& OutBarrier,
    FVector2D& OutSafeCenter, FVector2D& OutSafeNormal, FVector2D& OutAlongWall, double& OutWallLength) const
{
    const FVector2D Threat = ThreatDir.IsNearlyZero() ? FVector2D(1.0, 0.0) : ThreatDir.GetSafeNormal();
    double BestDistSq = FMath::Square(5.2);
    bool bFound = false;

    for (const FBox2D& Barrier : LowCover)
    {
        const FVector2D Center = Barrier.GetCenter();
        const FVector2D Size = Barrier.GetSize();
        const bool bLongY = Size.Y >= Size.X;
        const double WallLen = bLongY ? Size.Y : Size.X;
        const double HalfThick = (bLongY ? Size.X : Size.Y) * 0.5;
        if (WallLen < 2.0)
        {
            continue;
        }
        // Choose the wall face whose normal points AWAY from the threat direction
        const FVector2D AxisNormal = bLongY ? FVector2D(1.0, 0.0) : FVector2D(0.0, 1.0);
        const double Align = FVector2D::DotProduct(AxisNormal, Threat);
        if (FMath::Abs(Align) < 0.25)
        {
            continue;
        }
        const FVector2D SafeNormal = (Align > 0.0) ? -AxisNormal : AxisNormal;
        const FVector2D Along = bLongY ? FVector2D(0.0, 1.0) : FVector2D(1.0, 0.0);
        const FVector2D SafeCenter = Center + SafeNormal * (HalfThick + 0.64);
        const double DistSq = FVector2D::DistSquared(AnchorPos, SafeCenter);
        if (DistSq < BestDistSq && CanMoveTo(SafeCenter, 0.25f))
        {
            BestDistSq = DistSq;
            OutBarrier = Barrier;
            OutSafeCenter = SafeCenter;
            OutSafeNormal = SafeNormal;
            OutAlongWall = Along;
            OutWallLength = WallLen;
            bFound = true;
        }
    }
    return bFound;
}

bool ARiverfrontEnvironment::FindCoverWallAheadOnLane(FVector2D TeamPos, FVector2D RouteOrigin, FVector2D Forward, FVector2D Right,
    double LaneSign, double MinForward, double MaxForward, FVector2D& OutAnchor, double& OutRouteAdvance) const
{
    double BestScore = TNumericLimits<double>::Max();
    bool bFound = false;

    for (const FBox2D& Barrier : LowCover)
    {
        const FVector2D Center = Barrier.GetCenter();
        const FVector2D Size = Barrier.GetSize();
        const bool bLongY = Size.Y >= Size.X;
        const double WallLen = bLongY ? Size.Y : Size.X;
        const double HalfThick = (bLongY ? Size.X : Size.Y) * 0.5;
        if (WallLen < 2.2)
        {
            continue;
        }
        const FVector2D AxisNormal = bLongY ? FVector2D(1.0, 0.0) : FVector2D(0.0, 1.0);
        const double Align = FVector2D::DotProduct(AxisNormal, Forward);
        if (FMath::Abs(Align) < 0.30)
        {
            continue;
        }
        // Safe side faces backward against the direction of advance / enemy
        const FVector2D SafeNormal = (Align > 0.0) ? -AxisNormal : AxisNormal;
        const FVector2D SafeAnchor = Center + SafeNormal * (HalfThick + 0.72);
        if (!CanMoveTo(SafeAnchor, 0.55f))
        {
            continue;
        }

        const double FwdFromTeam = FVector2D::DotProduct(SafeAnchor - TeamPos, Forward);
        if (FwdFromTeam < MinForward || FwdFromTeam > MaxForward)
        {
            continue;
        }
        // Must sit strictly on this fireteam's parallel lane (never crossing into the covering team's firing lane!)
        const double LateralFromCenter = FVector2D::DotProduct(SafeAnchor - RouteOrigin, Right) * LaneSign;
        if (LateralFromCenter < 2.5 || LateralFromCenter > 13.0)
        {
            continue;
        }
        const double LateralPenalty = FMath::Abs(LateralFromCenter - 6.8) * 1.4;
        const double Score = FwdFromTeam + LateralPenalty;
        if (Score < BestScore)
        {
            BestScore = Score;
            OutAnchor = SafeAnchor;
            OutRouteAdvance = FVector2D::DotProduct(SafeAnchor - RouteOrigin, Forward);
            bFound = true;
        }
    }
    return bFound;
}

bool ARiverfrontEnvironment::FindBarrierBetween(FVector2D From, FVector2D To, FRiverfrontBarrierCrossInfo& OutInfo) const
{
    if (FVector2D::DistSquared(From, To) < FMath::Square(0.8))
    {
        return false;
    }
    bool bFound = false;
    double BestDistSq = TNumericLimits<double>::Max();

    auto TestBarrier = [&](const FBox2D& Bounds, float HeightM)
    {
        const FVector2D Center = Bounds.GetCenter();
        const FVector2D Size = Bounds.GetSize();
        const bool bLongY = Size.Y >= Size.X;
        const double WallLen = bLongY ? Size.Y : Size.X;
        const double HalfThick = (bLongY ? Size.X : Size.Y) * 0.5;
        if (WallLen < 1.8)
        {
            return;
        }
        const FVector2D AxisNormal = bLongY ? FVector2D(1.0, 0.0) : FVector2D(0.0, 1.0);
        const FVector2D Along = bLongY ? FVector2D(0.0, 1.0) : FVector2D(1.0, 0.0);
        const double FromSide = FVector2D::DotProduct(From - Center, AxisNormal);
        const double ToSide = FVector2D::DotProduct(To - Center, AxisNormal);
        // Must actually be crossing from one side of the barrier to the other
        if (FromSide * ToSide >= 0.0 || FMath::Abs(ToSide) < HalfThick + 0.15)
        {
            return;
        }
        // Check if either the direct segment hits the barrier OR the soldier is currently behind its span heading across it
        const double FromAlong = FMath::Abs(FVector2D::DotProduct(From - Center, Along));
        const bool bHitsDirect = RiverfrontSegmentHitsBox(From, To, Bounds.ExpandBy(0.28));
        const bool bStandingBehindWall = FromAlong <= WallLen * 0.5 + 0.65 && FMath::Abs(FromSide) <= HalfThick + 4.8;
        if (!bHitsDirect && !bStandingBehindWall)
        {
            return;
        }
        const double DistSq = FVector2D::DistSquared(From, Center);
        if (DistSq < BestDistSq)
        {
            BestDistSq = DistSq;
            bFound = true;
            OutInfo.Bounds = Bounds;
            OutInfo.Center = Center;
            OutInfo.ThroughNormal = (ToSide > FromSide) ? AxisNormal : -AxisNormal;
            OutInfo.AlongWall = Along;
            OutInfo.WallLen = WallLen;
            OutInfo.HalfThick = HalfThick;
            OutInfo.HeightM = HeightM;
            // Low infantry cover walls (Jersey 1.20 m, Sandbags 1.15 m, Rubble 0.96 m) are vaultable; tall Hesco/armored wrecks are flanked
            OutInfo.bVaultable = (HeightM <= 1.28f && HalfThick <= 0.85);
        }
    };

    if (!CoverEntries.IsEmpty())
    {
        for (const FRiverfrontCoverEntry& Entry : CoverEntries)
        {
            TestBarrier(Entry.Bounds, Entry.HeightM);
        }
    }
    else
    {
        for (const FBox2D& Barrier : LowCover)
        {
            TestBarrier(Barrier, 1.20f);
        }
    }
    return bFound;
}

FRiverfrontBulletHit ARiverfrontEnvironment::TraceBulletImpact(const FVector& MuzzleCm, const FVector& AimTargetCm) const
{
    FRiverfrontBulletHit Hit;
    const FVector2D StartM(MuzzleCm.X / Metre, MuzzleCm.Y / Metre);
    const FVector2D EndM(AimTargetCm.X / Metre, AimTargetCm.Y / Metre);
    const FVector RayCm = AimTargetCm - MuzzleCm;
    const double TotalDistCm = RayCm.Size();
    if (TotalDistCm < 50.0)
    {
        Hit.WorldPos = AimTargetCm;
        Hit.Normal = FVector::UpVector;
        Hit.Surface = ERiverfrontImpactSurface::Dirt;
        return Hit;
    }

    // Extend ray slightly past aim point (up to +3.5 m) so rounds skimming over/past a target splatter onto ground/cover behind them
    const FVector RayDir = RayCm / TotalDistCm;
    const double MaxTraceCm = TotalDistCm + 320.0;
    const FVector EndTraceCm = MuzzleCm + RayDir * MaxTraceCm;

    double BestT = 2.0; // normalized [0..1] along MuzzleCm -> EndTraceCm
    bool bFound = false;

    auto TestBox3D = [&](const FBox2D& BoundsM, double HeightM, ERiverfrontImpactSurface Surf, bool bPockmark, bool bVerticalCover)
    {
        // Ignore shooter's own cover wall right next to muzzle (< 2.3 m)
        if (FVector2D::DistSquared(StartM, BoundsM.GetCenter()) < FMath::Square(2.3 + BoundsM.GetExtent().Size() * 0.45)
            && BoundsM.ExpandBy(2.1).IsInside(StartM))
        {
            return;
        }
        const double BaseZ = SurfaceZ(BoundsM.GetCenter()) * Metre;
        const FVector BoxMin(BoundsM.Min.X * Metre, BoundsM.Min.Y * Metre, BaseZ);
        const FVector BoxMax(BoundsM.Max.X * Metre, BoundsM.Max.Y * Metre, BaseZ + HeightM * Metre);

        // Slab intersection against AABB
        const FVector Delta = EndTraceCm - MuzzleCm;
        double TMin = 0.0;
        double TMax = 1.0;
        FVector HitNormal = FVector::UpVector;
        for (int32 Axis = 0; Axis < 3; ++Axis)
        {
            const double Orig = MuzzleCm[Axis];
            const double D = Delta[Axis];
            const double BMin = BoxMin[Axis];
            const double BMax = BoxMax[Axis];
            if (FMath::Abs(D) < 1e-6)
            {
                if (Orig < BMin || Orig > BMax) return;
            }
            else
            {
                double T1 = (BMin - Orig) / D;
                double T2 = (BMax - Orig) / D;
                FVector N1 = FVector::ZeroVector;
                N1[Axis] = (D > 0.0) ? -1.0 : 1.0;
                if (T1 > T2)
                {
                    Swap(T1, T2);
                }
                if (T1 > TMin)
                {
                    TMin = T1;
                    HitNormal = N1;
                }
                TMax = FMath::Min(TMax, T2);
                if (TMin > TMax) return;
            }
        }
        if (TMin > 0.04 && TMin < BestT)
        {
            BestT = TMin;
            bFound = true;
            Hit.WorldPos = MuzzleCm + Delta * TMin;
            Hit.Normal = HitNormal;
            Hit.Surface = Surf;
            Hit.bCanPockmark = bPockmark;
            Hit.bHitVerticalCover = bVerticalCover;
        }
    };

    // 1. Intersect tactical cover props (Jersey concrete, Sandbags, Hesco, Rubble, Hilux non-armor metal, T-72/BMP-2 armor)
    if (!CoverEntries.IsEmpty())
    {
        for (const FRiverfrontCoverEntry& Entry : CoverEntries)
        {
            ERiverfrontImpactSurface Surf = ERiverfrontImpactSurface::Concrete;
            bool bPockmark = true;
            switch (Entry.Type)
            {
            case ERiverfrontCoverType::JerseyWall:
            case ERiverfrontCoverType::RubblePile:
                Surf = ERiverfrontImpactSurface::Concrete;
                bPockmark = true;
                break;
            case ERiverfrontCoverType::SandbagEmplacement:
            case ERiverfrontCoverType::HescoBastion:
                Surf = ERiverfrontImpactSurface::Dirt;
                bPockmark = true;
                break;
            case ERiverfrontCoverType::HiluxWreck:
                Surf = ERiverfrontImpactSurface::Metal;
                bPockmark = true; // thin sheet-metal pickup cab/bed takes bullet holes!
                break;
            case ERiverfrontCoverType::T72Wreck:
            case ERiverfrontCoverType::BMP2Wreck:
                Surf = ERiverfrontImpactSurface::Metal;
                bPockmark = false; // heavy armored hull deflects small arms with sparks/chips
                break;
            }
            TestBox3D(Entry.Bounds, Entry.HeightM, Surf, bPockmark, true);
        }
    }
    else
    {
        for (const FBox2D& Barrier : LowCover)
        {
            TestBox3D(Barrier, 1.20, ERiverfrontImpactSurface::Concrete, true, true);
        }
    }

    // 2. Intersect buildings, brick walls, wooden structures, & containers
    for (const FBox2D& Bldg : Obstacles)
    {
        const FVector2D Sz = Bldg.GetSize();
        const bool bLikelyContainer = FMath::Min(Sz.X, Sz.Y) < 3.2 && FMath::Max(Sz.X, Sz.Y) < 7.5;
        TestBox3D(Bldg, bLikelyContainer ? 2.8 : 6.0,
            bLikelyContainer ? ERiverfrontImpactSurface::Metal : ERiverfrontImpactSurface::Concrete, true, true);
    }

    if (bFound)
    {
        return Hit;
    }

    // 3. No solid cover wall hit -> splatter cleanly onto the ground around the target/cover (NEVER hover in mid-air!)
    FVector GroundHit = AimTargetCm;
    const double GroundZCm = SurfaceZ(EndM) * Metre;
    if (RayDir.Z < -0.025)
    {
        const double TGround = (GroundZCm - MuzzleCm.Z) / (EndTraceCm.Z - MuzzleCm.Z);
        if (TGround > 0.15 && TGround <= 1.0)
        {
            GroundHit = MuzzleCm + (EndTraceCm - MuzzleCm) * TGround;
        }
    }
    const FVector2D GroundHitM(GroundHit.X / Metre, GroundHit.Y / Metre);
    GroundHit.Z = SurfaceZ(GroundHitM) * Metre + 2.5;
    bool bPaved = false;
    for (const FBox2D& LotBox : PavedAreas)
    {
        if (LotBox.IsInside(GroundHitM))
        {
            bPaved = true;
            break;
        }
    }
    // Check if inside woodland/brush concealment for occasional wood/foliage hits
    ERiverfrontImpactSurface GroundSurf = bPaved ? ERiverfrontImpactSurface::Concrete : ERiverfrontImpactSurface::Dirt;
    if (!bPaved)
    {
        for (const FRiverfrontConcealmentEntry& Conc : ConcealmentEntries)
        {
            if (Conc.Type == ERiverfrontConcealmentType::WoodlandCopse && Conc.Bounds.IsInside(GroundHitM) && FMath::FRand() < 0.28f)
            {
                GroundSurf = ERiverfrontImpactSurface::Wood;
                break;
            }
        }
    }
    Hit.WorldPos = GroundHit;
    Hit.Normal = FVector::UpVector;
    Hit.Surface = GroundSurf;
    Hit.bCanPockmark = bPaved;
    Hit.bHitVerticalCover = false;
    return Hit;
}

void ARiverfrontEnvironment::AddBulletPockmark(const FVector& WorldPosCm, const FVector& Normal, ERiverfrontImpactSurface Surface)
{
    if (!BulletPockmarkOuterMesh || !BulletPockmarkCoreMesh)
    {
        return;
    }
    // Cap total persistent pockmarks to keep battles fast while retaining rich visual battle scarring
    constexpr int32 MaxPockmarks = 420;
    if (BulletPockmarkCount >= MaxPockmarks)
    {
        return;
    }
    const FVector N = Normal.IsNearlyZero() ? FVector::UpVector : Normal.GetSafeNormal();
    const FRotator Orient = FRotationMatrix::MakeFromZ(N).Rotator();
    const double OuterDiam = (Surface == ERiverfrontImpactSurface::Concrete)
        ? FMath::FRandRange(0.085f, 0.135f)
        : ((Surface == ERiverfrontImpactSurface::Metal) ? FMath::FRandRange(0.055f, 0.085f) : FMath::FRandRange(0.075f, 0.115f));
    const double CoreDiam = OuterDiam * FMath::FRandRange(0.48f, 0.62f);

    // Subtle spall ring + deep dark impact hole flush to the struck face (proud by ~0.7..1.0 cm to prevent Z-fighting)
    BulletPockmarkOuterMesh->AddInstance(FTransform(Orient, WorldPosCm + N * 0.75, FVector(OuterDiam, OuterDiam * FMath::FRandRange(0.82f, 1.18f), 0.014)));
    BulletPockmarkCoreMesh->AddInstance(FTransform(Orient, WorldPosCm + N * 1.15, FVector(CoreDiam, CoreDiam * FMath::FRandRange(0.84f, 1.16f), 0.016)));
    BulletPockmarkOuterMesh->BuildTreeIfOutdated(false, true);
    BulletPockmarkCoreMesh->BuildTreeIfOutdated(false, true);
    ++BulletPockmarkCount;
}

void ARiverfrontEnvironment::ClearBulletPockmarks()
{
    BulletPockmarkCount = 0;
    if (BulletPockmarkOuterMesh)
    {
        BulletPockmarkOuterMesh->ClearInstances();
        BulletPockmarkOuterMesh->BuildTreeIfOutdated(false, true);
    }
    if (BulletPockmarkCoreMesh)
    {
        BulletPockmarkCoreMesh->ClearInstances();
        BulletPockmarkCoreMesh->BuildTreeIfOutdated(false, true);
    }
    ClearBlastCraters();
}

void ARiverfrontEnvironment::AddBlastCrater(FVector2D GroundMetres, float RadiusMetres)
{
    if (!BlastCraterMesh || RadiusMetres <= 0.1f)
    {
        return;
    }
    constexpr int32 MaxCraters = 160;
    if (BlastCraterCount >= MaxCraters)
    {
        return;
    }
    // Sample local terrain normal across +/- 0.6 m so crater decal hugs hills/slopes cleanly without Z-fighting
    const double Hc = SurfaceZ(GroundMetres);
    const double Hx = SurfaceZ(GroundMetres + FVector2D(0.6, 0.0)) - SurfaceZ(GroundMetres - FVector2D(0.6, 0.0));
    const double Hy = SurfaceZ(GroundMetres + FVector2D(0.0, 0.6)) - SurfaceZ(GroundMetres - FVector2D(0.0, 0.6));
    const FVector Normal = FVector(-Hx / 1.2, -Hy / 1.2, 1.0).GetSafeNormal();
    const double YawRad = FMath::FRandRange(0.0f, 2.0f * UE_PI);
    const FQuat AlignZ = FQuat::FindBetweenNormals(FVector::UpVector, Normal);
    const FQuat SpinYaw(Normal, YawRad);
    const double ZLift = 2.4 + (BlastCraterCount % 16) * 0.18;
    const FVector PosCm(GroundMetres.X * Metre, GroundMetres.Y * Metre, Hc * Metre + ZLift);
    // BasicShapes/Plane is 100x100 cm -> scale = Diameter in metres
    const double DiamM = static_cast<double>(RadiusMetres) * 2.0;
    const double Aspect = FMath::FRandRange(0.90f, 1.12f);
    BlastCraterMesh->AddInstance(FTransform(SpinYaw * AlignZ, PosCm, FVector(DiamM, DiamM * Aspect, 1.0)));
    BlastCraterMesh->BuildTreeIfOutdated(false, true);
    ++BlastCraterCount;
}

void ARiverfrontEnvironment::ClearBlastCraters()
{
    BlastCraterCount = 0;
    if (BlastCraterMesh)
    {
        BlastCraterMesh->ClearInstances();
        BlastCraterMesh->BuildTreeIfOutdated(false, true);
    }
}

FRiverfrontShelterSpot ARiverfrontEnvironment::FindInfantryShelter(FVector2D Position, FVector2D Facing) const
{
    FRiverfrontShelterSpot Best{Position};
    double BestDistance = FMath::Square(3.8);
    for (const FBox2D& Barrier : LowCover)
    {
        const FVector2D Edge(FMath::Clamp(Position.X, Barrier.Min.X, Barrier.Max.X),
            FMath::Clamp(Position.Y, Barrier.Min.Y, Barrier.Max.Y));
        const FVector2D Offset = Position - Edge;
        const double Distance = Offset.SizeSquared();
        if (Distance < BestDistance && Distance > UE_SMALL_NUMBER && FVector2D::DotProduct(Offset, Facing) < -0.1)
        {
            const FVector2D Spot = Edge + Offset.GetSafeNormal() * 0.69;
            if (CanMoveTo(Spot, 0.19f))
            {
                Best = {FMath::Lerp(Position, Spot, 0.82), ERiverfrontShelter::Cover};
                BestDistance = Distance;
            }
        }
    }
    if (Best.Kind == ERiverfrontShelter::Cover)
    {
        return Best;
    }

    BestDistance = FMath::Square(3.4);
    for (const FRiverfrontConcealmentEntry& Entry : ConcealmentEntries)
    {
        if (Entry.Bounds.ExpandBy(1.4).IsInside(Position))
        {
            const FVector2D Clamped(
                FMath::Clamp(Position.X, Entry.Bounds.Min.X + 0.35, Entry.Bounds.Max.X - 0.35),
                FMath::Clamp(Position.Y, Entry.Bounds.Min.Y + 0.35, Entry.Bounds.Max.Y - 0.35));
            const double DistSq = FVector2D::DistSquared(Position, Clamped);
            if (DistSq < BestDistance && CanMoveTo(Clamped, 0.19f))
            {
                Best = {FMath::Lerp(Position, Clamped, 0.65), ERiverfrontShelter::Concealment};
                BestDistance = DistSq;
            }
        }
    }
    if (Best.Kind == ERiverfrontShelter::Concealment)
    {
        return Best;
    }

    BestDistance = FMath::Square(1.8);
    for (const FVector2D& Plant : Brush)
    {
        const double Distance = FVector2D::DistSquared(Position, Plant);
        if (Distance < BestDistance && CanMoveTo(Plant, 0.19f))
        {
            Best = {FMath::Lerp(Position, Plant, 0.50), ERiverfrontShelter::Concealment};
            BestDistance = Distance;
        }
    }
    return Best;
}

void ARiverfrontEnvironment::BuildTerrain()
{
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> UVs;
    TArray<FLinearColor> Colors;
    TArray<int32> Indices;

    constexpr int32 CountX = 268;
    constexpr int32 CountY = 244;
    constexpr double Step = 4.0;
    for (int32 Row = 0; Row < CountY; ++Row)
    {
        const double Y = -551.0 + Row * Step;
        for (int32 Column = 0; Column < CountX; ++Column)
        {
            const double X = -526.0 + Column * Step;
            const float Z = Height(X, Y);
            Vertices.Emplace(X * Metre, Y * Metre, Z * Metre);
            const double DX = (Height(X + 0.7, Y) - Height(X - 0.7, Y)) / 1.4;
            const double DY = (Height(X, Y + 0.7) - Height(X, Y - 0.7)) / 1.4;
            Normals.Add(FVector(-DX, -DY, 1).GetSafeNormal());
            UVs.Emplace(X / 3.2, Y / 3.2);
            const double Noise = FMath::PerlinNoise2D(FVector2D(X * 0.031, Y * 0.031));
            const double Field = FMath::PerlinNoise2D(FVector2D(X * 0.008, Y * 0.008));
            const double DryBank = 1.0 - Ease(0.0, 8.0, FMath::Abs(X - RiverCenter(Y)) - RiverHalfWidth(Y));
            Colors.Add(FMath::Lerp(FLinearColor(0.48 + Noise * 0.24 + Field * 0.13, 0.72 + Field * 0.25, 0.51 + Noise * 0.19),
                FLinearColor(0.75f, 0.63f, 0.47f), DryBank * 0.8));
            if (Column + 1 < CountX && Row + 1 < CountY)
            {
                const int32 I = Row * CountX + Column;
                Indices.Append({I, I + CountX, I + 1, I + 1, I + CountX, I + CountX + 1});
            }
        }
    }
    const TArray<FProcMeshTangent> Tangents;
    Ground->CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, UVs, Colors, Tangents, false);
    Ground->SetMaterial(0, GetSurface("Grass"));

    Vertices.Reset();
    Normals.Reset();
    UVs.Reset();
    Colors.Reset();
    Indices.Reset();
    constexpr int32 RiverColumns = 13;
    for (int32 Row = 0; Row < CountY; ++Row)
    {
        const double Y = -551.0 + Row * Step;
        for (int32 Column = 0; Column < RiverColumns; ++Column)
        {
            const double U = Column / double(RiverColumns - 1);
            const double X = RiverCenter(Y) + (U * 2.0 - 1.0) * (RiverHalfWidth(Y) + 3.25);
            Vertices.Emplace(X * Metre, Y * Metre, 12.0);
            Normals.Add(FVector::UpVector);
            UVs.Emplace(X * 0.16, Y * 0.16);
            Colors.Add(WaterColor(U, Y));
            if (Column + 1 < RiverColumns && Row + 1 < CountY)
            {
                const int32 I = Row * RiverColumns + Column;
                Indices.Append({I, I + RiverColumns, I + 1, I + 1, I + RiverColumns, I + RiverColumns + 1});
            }
        }
    }
    Water->CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, UVs, Colors, Tangents, false);
    Water->SetMaterial(0, GetSurface("Water"));
}

void ARiverfrontEnvironment::BuildSandboxTerrain()
{
    // Clean, completely flat featureless canvas extending smoothly to the horizon,
    // with subtle tonal contrast inside the active playable square.
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> UVs;
    TArray<FLinearColor> Colors;
    TArray<int32> Indices;

    const double Half = SandboxSize * 0.5;
    constexpr int32 GridCount = 97;
    constexpr double WorldExtent = 480.0;
    const double Step = (WorldExtent * 2.0) / (GridCount - 1);

    Vertices.Reserve(GridCount * GridCount);
    Normals.Reserve(GridCount * GridCount);
    UVs.Reserve(GridCount * GridCount);
    Colors.Reserve(GridCount * GridCount);

    const FLinearColor InsideColor(0.56f, 0.72f, 0.54f);
    const FLinearColor OutsideColor(0.38f, 0.48f, 0.40f);
    for (int32 Row = 0; Row < GridCount; ++Row)
    {
        const double Y = -WorldExtent + Row * Step;
        for (int32 Col = 0; Col < GridCount; ++Col)
        {
            const double X = -WorldExtent + Col * Step;
            Vertices.Emplace(X * Metre, Y * Metre, Grade * Metre);
            Normals.Add(FVector::UpVector);
            UVs.Emplace(X / 4.0, Y / 4.0);
            const double EdgeDist = FMath::Max(FMath::Abs(X) - Half, FMath::Abs(Y) - Half);
            const double OutBlend = Ease(-1.5, 4.5, EdgeDist);
            const double Subtle = FMath::PerlinNoise2D(FVector2D(X * 0.018, Y * 0.018)) * 0.04;
            FLinearColor C = FMath::Lerp(InsideColor, OutsideColor, OutBlend);
            C.R += Subtle;
            C.G += Subtle;
            C.B += Subtle;
            Colors.Add(C);
            if (Col + 1 < GridCount && Row + 1 < GridCount)
            {
                const int32 I = Row * GridCount + Col;
                Indices.Append({I, I + GridCount, I + 1, I + 1, I + GridCount, I + GridCount + 1});
            }
        }
    }
    const TArray<FProcMeshTangent> Tangents;
    Ground->ClearAllMeshSections();
    Ground->CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, UVs, Colors, Tangents, false);
    Ground->SetMaterial(0, GetSurface("Grass"));
}

void ARiverfrontEnvironment::BuildSandboxGrid()
{
    SandboxGridMesh->ClearInstances();
    SandboxBorderMesh->ClearInstances();
    SandboxGridMesh->SetMaterial(0, GetSurface("Marking"));
    SandboxBorderMesh->SetMaterial(0, GetSurface("Steel"));

    const double Half = SandboxSize * 0.5;
    const double LineZ = (Grade + 0.018) * Metre;
    const double MinorStep = 10.0;
    const double MajorStep = (SandboxSize >= 200.0) ? 40.0 : 20.0;

    auto AddGridBar = [&](double CX, double CY, double SX, double SY, bool bBorder)
    {
        UHierarchicalInstancedStaticMeshComponent* Target = bBorder ? SandboxBorderMesh.Get() : SandboxGridMesh.Get();
        Target->AddInstance(FTransform(FRotator::ZeroRotator, FVector(CX * Metre, CY * Metre, LineZ), FVector(SX, SY, 0.014)));
    };

    // Subtle interior 10m range grid (major lines slightly wider for quick distance reading)
    const int32 Steps = FMath::RoundToInt(Half / MinorStep);
    for (int32 i = -Steps + 1; i < Steps; ++i)
    {
        const double Coord = i * MinorStep;
        const bool bMajor = (FMath::Abs(i) % FMath::RoundToInt(MajorStep / MinorStep)) == 0;
        const double Thick = (i == 0) ? 0.16 : (bMajor ? 0.11 : 0.055);
        AddGridBar(Coord, 0.0, Thick, SandboxSize, false);
        AddGridBar(0.0, Coord, SandboxSize, Thick, false);
    }

    // Crisp outer perimeter boundary frame marking the exact playable square
    const double BorderThick = (SandboxSize >= 200.0) ? 0.42 : 0.28;
    AddGridBar(0.0, -Half, SandboxSize + BorderThick, BorderThick, true);
    AddGridBar(0.0, +Half, SandboxSize + BorderThick, BorderThick, true);
    AddGridBar(-Half, 0.0, BorderThick, SandboxSize + BorderThick, true);
    AddGridBar(+Half, 0.0, BorderThick, SandboxSize + BorderThick, true);

    SandboxGridMesh->BuildTreeIfOutdated(false, true);
    SandboxBorderMesh->BuildTreeIfOutdated(false, true);
}

void ARiverfrontEnvironment::SandboxPropPiece(ERiverShape Shape, FName Surface, FVector Position, FVector Size, FRotator Rotation)
{
    const FName BatchName(*FString::Printf(TEXT("SB_%d_%s"), static_cast<int32>(Shape), *Surface.ToString()));
    UHierarchicalInstancedStaticMeshComponent* Batch = SandboxPropBatches.FindRef(BatchName);
    if (!Batch)
    {
        Batch = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, BatchName);
        Batch->SetStaticMesh(GetShape(Shape));
        Batch->SetMaterial(0, GetSurface(Surface));
        Batch->SetMobility(EComponentMobility::Static);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetupAttachment(GetRootComponent());
        Batch->bAutoRebuildTreeOnInstanceChanges = false;
        AddInstanceComponent(Batch);
        Batch->RegisterComponent();
        SandboxPropBatches.Add(BatchName, Batch);
    }
    Batch->AddInstance(FTransform(Rotation, Position * Metre, Size));
}

void ARiverfrontEnvironment::SandboxCustomMesh(FName MeshKey, FVector Position, FRotator Rotation, FVector Scale)
{
    UStaticMesh* Mesh = CoverPropMeshes.FindRef(MeshKey);
    if (!Mesh)
    {
        return;
    }
    UHierarchicalInstancedStaticMeshComponent* Batch = SandboxCustomMeshBatches.FindRef(MeshKey);
    if (!Batch)
    {
        const FName BatchName(*FString::Printf(TEXT("SBM_%s"), *MeshKey.ToString()));
        Batch = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, BatchName);
        Batch->SetStaticMesh(Mesh);
        Batch->SetMobility(EComponentMobility::Static);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetupAttachment(GetRootComponent());
        Batch->bAutoRebuildTreeOnInstanceChanges = false;
        AddInstanceComponent(Batch);
        Batch->RegisterComponent();
        SandboxCustomMeshBatches.Add(MeshKey, Batch);
    }
    const FBox Bounds = Mesh->GetBoundingBox();
    const FVector WorldPos(Position.X * Metre, Position.Y * Metre, Position.Z * Metre - Bounds.Min.Z * Scale.Z);
    Batch->AddInstance(FTransform(Rotation, WorldPos, Scale));
}

void ARiverfrontEnvironment::FlushSandboxPropBatches()
{
    for (auto& Pair : SandboxPropBatches)
    {
        if (Pair.Value)
        {
            Pair.Value->BuildTreeIfOutdated(false, true);
        }
    }
    for (auto& Pair : SandboxCustomMeshBatches)
    {
        if (Pair.Value)
        {
            Pair.Value->BuildTreeIfOutdated(false, true);
        }
    }
}

bool ARiverfrontEnvironment::AddSandboxCoverWall(FVector2D Center, bool bNorthSouth)
{
    return AddSandboxCover(Center, bNorthSouth, ERiverfrontCoverType::JerseyWall);
}

bool ARiverfrontEnvironment::AddSandboxCover(FVector2D Center, bool bNorthSouth, ERiverfrontCoverType Type)
{
    if (!IsSandbox())
    {
        return false;
    }

    // Canonical dimensions (Len along local Y, Thick along local X) + distinct tactical stats per cover type
    double Len = 6.4;
    double Thick = 0.78;
    float SmallArmsMult = 0.50f;
    float BlastMult = 1.00f;
    bool bOmni = false;
    float HeightM = 1.20f;
    switch (Type)
    {
    case ERiverfrontCoverType::JerseyWall:
        Len = 6.4; Thick = 0.78; SmallArmsMult = 0.50f; BlastMult = 1.00f; bOmni = false; HeightM = 1.20f;
        break;
    case ERiverfrontCoverType::SandbagEmplacement:
        Len = 5.4; Thick = 1.40; SmallArmsMult = 0.45f; BlastMult = 0.65f; bOmni = false; HeightM = 1.15f;
        break;
    case ERiverfrontCoverType::HescoBastion:
        Len = 6.0; Thick = 1.18; SmallArmsMult = 0.35f; BlastMult = 0.75f; bOmni = false; HeightM = 1.48f;
        break;
    case ERiverfrontCoverType::RubblePile:
        Len = 5.8; Thick = 1.55; SmallArmsMult = 0.60f; BlastMult = 0.85f; bOmni = true; HeightM = 0.96f;
        break;
    case ERiverfrontCoverType::HiluxWreck:
        Len = 5.4; Thick = 2.05; SmallArmsMult = 0.55f; BlastMult = 1.00f; bOmni = false; HeightM = 1.65f;
        break;
    case ERiverfrontCoverType::T72Wreck:
        Len = 6.9; Thick = 3.55; SmallArmsMult = 0.35f; BlastMult = 0.70f; bOmni = false; HeightM = 2.35f;
        break;
    case ERiverfrontCoverType::BMP2Wreck:
        Len = 6.8; Thick = 3.10; SmallArmsMult = 0.40f; BlastMult = 0.75f; bOmni = false; HeightM = 2.15f;
        break;
    }

    const FVector2D Size = bNorthSouth ? FVector2D(Thick, Len) : FVector2D(Len, Thick);
    const FBox2D Bounds(Center - Size * 0.5, Center + Size * 0.5);
    if (!PlayableBounds.ExpandBy(-1.2).IsInside(Bounds.Min) || !PlayableBounds.ExpandBy(-1.2).IsInside(Bounds.Max))
    {
        return false;
    }

    LowCover.Add(Bounds);
    FRiverfrontCoverEntry Entry;
    Entry.Bounds = Bounds;
    Entry.Center = Center;
    Entry.Size = Size;
    Entry.bNorthSouth = bNorthSouth;
    Entry.Type = Type;
    Entry.SmallArmsMult = SmallArmsMult;
    Entry.BlastMult = BlastMult;
    Entry.bOmnidirectional = bOmni;
    Entry.HeightM = HeightM;
    CoverEntries.Add(Entry);

    const double BaseYaw = bNorthSouth ? 0.0 : 90.0;
    const FQuat BaseQ(FRotator(0.0, BaseYaw, 0.0));
    FRandomStream Rng(FMath::RoundToInt(Center.X * 19.0 + Center.Y * 37.0) + static_cast<int32>(Type) * 131);
    auto Place = [&](ERiverShape Shape, FName Surface, FVector LocalPos, FVector LocalSize, FRotator LocalRot = FRotator::ZeroRotator)
    {
        const FVector RotOff = BaseQ.RotateVector(LocalPos);
        const FVector WorldPos(Center.X + RotOff.X, Center.Y + RotOff.Y, Grade + LocalPos.Z);
        const FRotator WorldRot = (BaseQ * LocalRot.Quaternion()).Rotator();
        SandboxPropPiece(Shape, Surface, WorldPos, LocalSize, WorldRot);
    };

    if (Type == ERiverfrontCoverType::JerseyWall)
    {
        // 1. Concrete Jersey Barrier: wide footing + tapered ballistic wall + stone cap + expansion seams & lift lugs
        Place(ERiverShape::Box, "Concrete", {0.0, 0.0, 0.17}, {Thick * 1.18, Len, 0.34});
        Place(ERiverShape::Box, "Concrete", {0.0, 0.0, 0.70}, {Thick * 0.72, Len * 0.98, 0.84});
        Place(ERiverShape::Box, "Stone", {0.0, 0.0, 1.14}, {Thick * 0.80, Len * 0.99, 0.12});
        for (int32 Joint = -1; Joint <= 1; ++Joint)
        {
            const double Y = Joint * 2.05;
            Place(ERiverShape::Box, "Dark", {0.0, Y, 0.62}, {Thick * 0.78, 0.04, 1.06});
        }
        for (double Y : {-2.4, -0.8, 0.8, 2.4})
        {
            Place(ERiverShape::Box, "Steel", {0.0, Y, 1.22}, {0.10, 0.16, 0.06});
        }
    }
    else if (Type == ERiverfrontCoverType::SandbagEmplacement)
    {
        // 2. Sandbag Fighting Position: 4 running-bond courses of stacked burlap sandbags + angled flank wings + timber header
        for (int32 Layer = 0; Layer < 4; ++Layer)
        {
            const double Z = 0.14 + Layer * 0.255;
            const int32 Bags = (Layer % 2 == 0) ? 7 : 6;
            const double Span = 4.2 - (Layer % 2) * 0.32;
            for (int32 i = 0; i < Bags; ++i)
            {
                const double T = (Bags == 1) ? 0.0 : (double(i) / double(Bags - 1) - 0.5);
                const double Y = T * Span;
                const double X = 0.22 + Rng.FRandRange(-0.04f, 0.04f);
                const FName BagMat = ((i + Layer) % 3 == 0) ? FName("BurlapDark") : FName("Sand");
                Place(ERiverShape::Sphere, BagMat, {X, Y, Z},
                    {0.58 + Rng.FRandRange(-0.04f, 0.05f), 0.74 + Rng.FRandRange(-0.04f, 0.04f), 0.29},
                    FRotator(Rng.FRandRange(-3.0f, 3.0f), Rng.FRandRange(-6.0f, 6.0f), Rng.FRandRange(-3.0f, 3.0f)));
            }
            // Angled protective flank wings wrapping back on both ends of the firing bay
            for (double Side : {-1.0, 1.0})
            {
                for (int32 w = 0; w < 2; ++w)
                {
                    const double WX = 0.05 - w * 0.48;
                    const double WY = Side * (2.30 + w * 0.12);
                    const FName BagMat = ((w + Layer) % 2 == 0) ? FName("Sand") : FName("BurlapDark");
                    Place(ERiverShape::Sphere, BagMat, {WX, WY, Z}, {0.72, 0.56, 0.29},
                        FRotator(0.0, Side * 22.0 + Rng.FRandRange(-5.0f, 5.0f), 0.0));
                }
            }
        }
        // Weathered timber brace posts & top firing-rest beam
        Place(ERiverShape::Box, "Bark", {0.22, 0.0, 1.08}, {0.22, 4.15, 0.14});
        for (double Y : {-2.05, 0.0, 2.05})
        {
            Place(ERiverShape::Cylinder, "Bark", {-0.10, Y, 0.56}, {0.14, 0.14, 1.12});
        }
    }
    else if (Type == ERiverfrontCoverType::HescoBastion)
    {
        // 3. Hesco Bastion Wall: 5 linked welded-wire mesh cages packed with tan earth fill & crowned gravel tops
        constexpr int32 Cells = 5;
        const double CellW = Len / double(Cells);
        for (int32 c = 0; c < Cells; ++c)
        {
            const double Y = (c - (Cells - 1) * 0.5) * CellW;
            // Packed sand/earth interior cell + slightly mounded gravel crown
            Place(ERiverShape::Box, (c % 2 == 0) ? FName("Sand") : FName("BurlapDark"),
                {0.0, Y, 0.68}, {Thick * 0.88, CellW * 0.92, 1.36});
            Place(ERiverShape::Sphere, "Gravel", {0.0, Y, 1.38}, {Thick * 0.84, CellW * 0.86, 0.26});
            // Exterior steel wire-cage vertical corner posts & 3 horizontal mesh rails
            for (double SX : {-0.48, 0.48})
            {
                for (double SY : {-0.48, 0.48})
                {
                    Place(ERiverShape::Box, "Steel", {SX * Thick, Y + SY * CellW, 0.72}, {0.055, 0.055, 1.44});
                }
            }
            for (double RZ : {0.24, 0.72, 1.20})
            {
                Place(ERiverShape::Box, "Steel", {0.49 * Thick, Y, RZ}, {0.035, CellW * 0.98, 0.045});
                Place(ERiverShape::Box, "Steel", {-0.49 * Thick, Y, RZ}, {0.035, CellW * 0.98, 0.045});
            }
            // Dark geotextile seam between adjacent cells
            if (c < Cells - 1)
            {
                Place(ERiverShape::Box, "Dark", {0.0, Y + CellW * 0.5, 0.68}, {Thick * 0.94, 0.05, 1.38});
            }
        }
    }
    else if (Type == ERiverfrontCoverType::RubblePile)
    {
        // 4. Rubble / Debris Pile: omnidirectional mound of fractured concrete slabs, shattered bricks, & bent rebar
        // Base gravel/concrete rubble mound
        for (int32 i = 0; i < 12; ++i)
        {
            const double T = double(i) / 11.0 - 0.5;
            const double Y = T * (Len - 0.8) + Rng.FRandRange(-0.22f, 0.22f);
            const double X = Rng.FRandRange(-0.38f, 0.38f);
            const double H = 0.42 + (1.0 - FMath::Abs(T) * 1.1) * 0.42 + Rng.FRandRange(-0.08f, 0.14f);
            const FName Mat = (i % 3 == 0) ? FName("Concrete") : ((i % 3 == 1) ? FName("Brick") : FName("Stone"));
            Place(ERiverShape::Box, Mat, {X, Y, H * 0.46},
                {0.62 + Rng.FRandRange(0.0f, 0.42f), 0.68 + Rng.FRandRange(0.0f, 0.44f), H},
                FRotator(Rng.FRandRange(-18.0f, 18.0f), Rng.FRandRange(-35.0f, 35.0f), Rng.FRandRange(-16.0f, 16.0f)));
        }
        // Large tilted broken concrete wall slabs resting on top of the debris heap
        Place(ERiverShape::Box, "Concrete", {0.10, -1.15, 0.68}, {0.26, 1.75, 0.92}, FRotator(22.0, -14.0, 28.0));
        Place(ERiverShape::Box, "Stone", {-0.08, 0.95, 0.64}, {0.24, 1.55, 0.88}, FRotator(-18.0, 18.0, -24.0));
        // Scattered red brick chunks & protruding twisted steel rebar rods
        for (int32 b = 0; b < 8; ++b)
        {
            Place(ERiverShape::Box, (b % 2 == 0) ? FName("Brick") : FName("Rust"),
                {Rng.FRandRange(-0.68f, 0.68f), Rng.FRandRange(-2.55f, 2.55f), 0.16},
                {0.34, 0.26, 0.22}, FRotator(Rng.FRandRange(-20.0f, 20.0f), Rng.FRandRange(0.0f, 90.0f), 0.0));
        }
        for (int32 r = 0; r < 6; ++r)
        {
            Place(ERiverShape::Cylinder, "Steel",
                {Rng.FRandRange(-0.35f, 0.35f), Rng.FRandRange(-2.0f, 2.0f), 0.86},
                {0.032, 0.032, 0.95},
                FRotator(Rng.FRandRange(28.0f, 68.0f), Rng.FRandRange(-55.0f, 55.0f), Rng.FRandRange(-25.0f, 25.0f)));
        }
    }
    else if (Type == ERiverfrontCoverType::HiluxWreck)
    {
        // 5. Burned-Out Toyota Hilux Technical Wreck: detailed custom Blender mesh + scorched ground apron
        Place(ERiverShape::Cylinder, "Charred", {0.0, 0.0, 0.012}, {2.35, 5.45, 0.018});
        SandboxCustomMesh("SM_Wreck_Hilux", FVector(Center.X, Center.Y, Grade), FRotator(0.0, BaseYaw, 0.0));
    }
    else if (Type == ERiverfrontCoverType::T72Wreck)
    {
        // 6. Knocked-Out Soviet T-72 Main Battle Tank Wreck: heavy armor cover + charred blast ring
        Place(ERiverShape::Cylinder, "Charred", {0.0, 0.0, 0.012}, {4.10, 7.45, 0.018});
        SandboxCustomMesh("SM_Wreck_T72", FVector(Center.X, Center.Y, Grade), FRotator(0.0, BaseYaw, 0.0));
    }
    else if (Type == ERiverfrontCoverType::BMP2Wreck)
    {
        // 7. Destroyed Soviet BMP-2 IFV Wreck: medium armored IFV hull with blown-open rear troop doors
        Place(ERiverShape::Cylinder, "Charred", {0.0, 0.0, 0.012}, {3.55, 7.15, 0.018});
        SandboxCustomMesh("SM_Wreck_BMP2", FVector(Center.X, Center.Y, Grade), FRotator(0.0, BaseYaw, 0.0));
    }

    FlushSandboxPropBatches();
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SANDBOX_COVER type=%s x=%.1f y=%.1f orient=%s count=%d"),
        CoverTypeLabel(Type), Center.X, Center.Y, bNorthSouth ? TEXT("NS") : TEXT("EW"), CoverEntries.Num());
    return true;
}

bool ARiverfrontEnvironment::AddSandboxConcealment(FVector2D Center, bool bNorthSouth, ERiverfrontConcealmentType Type)
{
    if (!IsSandbox())
    {
        return false;
    }

    double Len = 6.0;
    double Thick = 4.4;
    double Radius = 2.9;
    float DetectMult = 0.55f;
    float AimMult = 0.75f;
    bool bBlocksLOS = false;
    bool bSlows = false;
    switch (Type)
    {
    case ERiverfrontConcealmentType::TallGrass:
        Len = 6.0; Thick = 4.6; Radius = 3.0; DetectMult = 0.55f; AimMult = 0.75f; bBlocksLOS = false; bSlows = false;
        break;
    case ERiverfrontConcealmentType::DenseBrush:
        Len = 5.8; Thick = 2.2; Radius = 2.6; DetectMult = 0.45f; AimMult = 0.70f; bBlocksLOS = false; bSlows = true;
        break;
    case ERiverfrontConcealmentType::WoodlandCopse:
        Len = 6.8; Thick = 5.6; Radius = 3.3; DetectMult = 0.50f; AimMult = 0.75f; bBlocksLOS = false; bSlows = false;
        break;
    case ERiverfrontConcealmentType::CamoNetting:
        Len = 5.8; Thick = 3.8; Radius = 2.9; DetectMult = 0.35f; AimMult = 0.65f; bBlocksLOS = false; bSlows = false;
        break;
    case ERiverfrontConcealmentType::Cornfield:
        Len = 6.4; Thick = 4.6; Radius = 3.2; DetectMult = 0.42f; AimMult = 0.70f; bBlocksLOS = false; bSlows = true;
        break;
    case ERiverfrontConcealmentType::SmokeScreen:
        Len = 6.8; Thick = 3.2; Radius = 3.1; DetectMult = 0.25f; AimMult = 0.60f; bBlocksLOS = true; bSlows = false;
        break;
    }

    const FVector2D Size = bNorthSouth ? FVector2D(Thick, Len) : FVector2D(Len, Thick);
    const FBox2D Bounds(Center - Size * 0.5, Center + Size * 0.5);
    if (!PlayableBounds.ExpandBy(-1.2).IsInside(Bounds.Min) || !PlayableBounds.ExpandBy(-1.2).IsInside(Bounds.Max))
    {
        return false;
    }

    FRiverfrontConcealmentEntry Entry;
    Entry.Bounds = Bounds;
    Entry.Center = Center;
    Entry.Radius = Radius;
    Entry.Type = Type;
    Entry.DetectionMult = DetectMult;
    Entry.SmallArmsAimMult = AimMult;
    Entry.bBlocksLOSThrough = bBlocksLOS;
    Entry.bSlowsMovement = bSlows;
    ConcealmentEntries.Add(Entry);

    const double BaseYaw = bNorthSouth ? 0.0 : 90.0;
    const FQuat BaseQ(FRotator(0.0, BaseYaw, 0.0));
    FRandomStream Rng(FMath::RoundToInt(Center.X * 29.0 + Center.Y * 53.0) + static_cast<int32>(Type) * 197);
    auto Place = [&](ERiverShape Shape, FName Surface, FVector LocalPos, FVector LocalSize, FRotator LocalRot = FRotator::ZeroRotator)
    {
        const FVector RotOff = BaseQ.RotateVector(LocalPos);
        const FVector WorldPos(Center.X + RotOff.X, Center.Y + RotOff.Y, Grade + LocalPos.Z);
        const FRotator WorldRot = (BaseQ * LocalRot.Quaternion()).Rotator();
        SandboxPropPiece(Shape, Surface, WorldPos, LocalSize, WorldRot);
    };

    if (Type == ERiverfrontConcealmentType::TallGrass)
    {
        // 1. Tall Elephant Grass Patch: lush, dense irregular clumps of slender golden-olive reeds (~300 blades!)
        for (int32 Clump = 0; Clump < 60; ++Clump)
        {
            const double CX = Rng.FRandRange(-Thick * 0.46, Thick * 0.46);
            const double CY = Rng.FRandRange(-Len * 0.47, Len * 0.47);
            for (int32 b = 0; b < 5; ++b)
            {
                const double Ang = Rng.FRandRange(0.0f, 360.0f);
                const double Rad = Rng.FRandRange(0.02f, 0.22f);
                const double LX = CX + FMath::Cos(FMath::DegreesToRadians(Ang)) * Rad;
                const double LY = CY + FMath::Sin(FMath::DegreesToRadians(Ang)) * Rad;
                const double H = Rng.FRandRange(0.75f, 1.32f);
                const FName BladeMat = ((Clump + b) % 3 == 0) ? FName("LeafGold")
                    : (((Clump + b) % 3 == 1) ? FName("OliveLight") : FName("Leaf"));
                Place(ERiverShape::Cone, BladeMat, {LX, LY, H * 0.45},
                    {Rng.FRandRange(0.08f, 0.14f), Rng.FRandRange(0.06f, 0.11f), H},
                    FRotator(Rng.FRandRange(-26.0f, 26.0f), Ang, Rng.FRandRange(-24.0f, 24.0f)));
            }
        }
    }
    else if (Type == ERiverfrontConcealmentType::DenseBrush)
    {
        // 2. Dense Brush & Hedgerow: multi-branch leafy shrub mesh matching SM_RiverfrontTree foliage!
        SandboxCustomMesh("SM_DenseBrush", FVector(Center.X, Center.Y, Grade), FRotator(0.0, BaseYaw, 0.0));
    }
    else if (Type == ERiverfrontConcealmentType::WoodlandCopse)
    {
        // 3. Woodland Tree Copse: 5 detailed deciduous SM_RiverfrontTree instances + natural understory ferns!
        static const FVector2D TreeSpots[5] = {
            {-1.65, -1.85}, {+1.45, -1.25}, {-0.15, 0.15}, {-1.25, +1.65}, {+1.55, +1.75}
        };
        UStaticMesh* DeciduousMesh = DetailedTrees ? DetailedTrees->GetStaticMesh() : nullptr;
        for (int32 k = 0; k < 5; ++k)
        {
            const double TX = TreeSpots[k].X + Rng.FRandRange(-0.22f, 0.22f);
            const double TY = TreeSpots[k].Y + Rng.FRandRange(-0.22f, 0.22f);
            const FVector RotOff = BaseQ.RotateVector(FVector(TX, TY, 0.0));
            const FVector TreeBase(Center.X + RotOff.X, Center.Y + RotOff.Y, Grade);
            const double Tall = Rng.FRandRange(5.6f, 7.4f);
            if (DeciduousMesh)
            {
                const FBox MeshBounds = DeciduousMesh->GetBoundingBox();
                const double Scale = Tall * Metre / FMath::Max(1.0, MeshBounds.GetSize().Z);
                const FVector Foot = TreeBase * Metre - FVector(0.0, 0.0, MeshBounds.Min.Z * Scale);
                DetailedTrees->AddInstance(FTransform(FRotator(0.0, Rng.FRandRange(0.0f, 360.0f), 0.0), Foot, FVector(Scale)));
            }
            else
            {
                Place(ERiverShape::Cylinder, "Bark", {TX, TY, Tall * 0.35}, {0.30, 0.30, Tall * 0.70});
            }
        }
        if (DetailedTrees)
        {
            DetailedTrees->BuildTreeIfOutdated(false, true);
        }
        // Understory ferns & ground brush around the tree trunks
        for (int32 f = 0; f < 34; ++f)
        {
            const double FX = Rng.FRandRange(-Thick * 0.42, Thick * 0.42);
            const double FY = Rng.FRandRange(-Len * 0.44, Len * 0.44);
            Place(ERiverShape::Cone, (f % 3 == 0) ? FName("LeafDark") : ((f % 3 == 1) ? FName("Leaf") : FName("OliveLight")),
                {FX, FY, 0.32}, {0.24, 0.14, Rng.FRandRange(0.52f, 0.90f)},
                FRotator(Rng.FRandRange(-32.0f, 32.0f), Rng.FRandRange(0.0f, 180.0f), Rng.FRandRange(-28.0f, 28.0f)));
        }
    }
    else if (Type == ERiverfrontConcealmentType::CamoNetting)
    {
        // 4. Military Camouflage Netting Blind: draped catenary sheer perforated scrim canopy over telescopic poles!
        SandboxCustomMesh("SM_CamoNet", FVector(Center.X, Center.Y, Grade), FRotator(0.0, BaseYaw, 0.0));
    }
    else if (Type == ERiverfrontConcealmentType::Cornfield)
    {
        // 5. Cornfield / Crop Rows: 4 walkable rows of 2.0m maize stalks with arching leaves, cobs, & golden tassels!
        SandboxCustomMesh("SM_Cornfield", FVector(Center.X, Center.Y, Grade), FRotator(0.0, BaseYaw, 0.0));
    }
    else if (Type == ERiverfrontConcealmentType::SmokeScreen)
    {
        // 5. Tactical Smoke Screen: billowing white-gray M18 tactical smoke bank + discarded smoke canister at base!
        Place(ERiverShape::Cylinder, "Olive", {0.0, 0.0, 0.07}, {0.11, 0.11, 0.22}, FRotator(76.0, 24.0, 0.0));
        Place(ERiverShape::Box, "Marking", {0.0, 0.0, 0.09}, {0.12, 0.04, 0.06}, FRotator(76.0, 24.0, 0.0));
        for (int32 p = 0; p < 46; ++p)
        {
            const double T = double(p) / 45.0 - 0.5;
            const double LY = T * (Len - 0.5) + Rng.FRandRange(-0.55f, 0.55f);
            const double LX = Rng.FRandRange(-Thick * 0.38, Thick * 0.38);
            const double CoreFactor = 1.0 - FMath::Abs(T) * 0.72;
            const double PZ = Rng.FRandRange(0.38f, 2.20f) * (0.62 + 0.38 * CoreFactor);
            const double Rad = Rng.FRandRange(0.95f, 2.15f) * (0.68 + 0.32 * CoreFactor);
            const FName SmokeMat = (PZ > 1.35) ? FName("SmokeLight") : ((PZ > 0.85) ? FName("SmokeMid") : FName("SmokeBase"));
            Place(ERiverShape::Sphere, SmokeMat, {LX, LY, PZ},
                {Rad * Rng.FRandRange(0.88f, 1.22f), Rad * Rng.FRandRange(0.95f, 1.34f), Rad * Rng.FRandRange(0.68f, 0.98f)},
                FRotator(Rng.FRandRange(-15.0f, 15.0f), Rng.FRandRange(0.0f, 90.0f), Rng.FRandRange(-15.0f, 15.0f)));
        }
    }

    FlushSandboxPropBatches();
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SANDBOX_CONCEALMENT type=%s x=%.1f y=%.1f orient=%s count=%d"),
        ConcealmentTypeLabel(Type), Center.X, Center.Y, bNorthSouth ? TEXT("NS") : TEXT("EW"), ConcealmentEntries.Num());
    return true;
}

void ARiverfrontEnvironment::ClearSandboxWalls()
{
    if (!IsSandbox())
    {
        return;
    }
    LowCover.Reset();
    CoverEntries.Reset();
    ConcealmentEntries.Reset();
    DynamicSmokeClouds.Reset();
    ClearBulletPockmarks();
    SandboxWallMesh->ClearInstances();
    SandboxWallCapMesh->ClearInstances();
    SandboxWallMesh->BuildTreeIfOutdated(false, true);
    SandboxWallCapMesh->BuildTreeIfOutdated(false, true);
    if (DetailedTrees)
    {
        DetailedTrees->ClearInstances();
        DetailedTrees->BuildTreeIfOutdated(false, true);
    }
    for (auto& Pair : SandboxPropBatches)
    {
        if (Pair.Value)
        {
            Pair.Value->ClearInstances();
            Pair.Value->BuildTreeIfOutdated(false, true);
        }
    }
    for (auto& Pair : SandboxCustomMeshBatches)
    {
        if (Pair.Value)
        {
            Pair.Value->ClearInstances();
            Pair.Value->BuildTreeIfOutdated(false, true);
        }
    }
}

void ARiverfrontEnvironment::Piece(ERiverShape Shape, FName Surface, FVector Position, FVector Size, FRotator Rotation)
{
    const FName BatchName(*FString::Printf(TEXT("%d_%s"), static_cast<int32>(Shape), *Surface.ToString()));
    UHierarchicalInstancedStaticMeshComponent* Batch = Batches.FindRef(BatchName);
    if (!Batch)
    {
        Batch = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, BatchName);
        Batch->SetStaticMesh(GetShape(Shape));
        Batch->SetMaterial(0, GetSurface(Surface));
        Batch->SetMobility(EComponentMobility::Static);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetupAttachment(GetRootComponent());
        Batch->bAutoRebuildTreeOnInstanceChanges = false;
        AddInstanceComponent(Batch);
        Batch->RegisterComponent();
        Batches.Add(BatchName, Batch);
    }
    // The engine's primitives measure 100 cm across. Dimensions passed here are in metres.
    Batch->AddInstance(FTransform(Rotation, Position * Metre, Size));
}

void ARiverfrontEnvironment::Box(FName Surface, FVector Position, FVector Size, FRotator Rotation)
{
    Piece(ERiverShape::Box, Surface, Position, Size, Rotation);
}

void ARiverfrontEnvironment::Beam(FName Surface, FVector A, FVector B, double Width, double Depth)
{
    Box(Surface, (A + B) * 0.5, FVector((B - A).Size(), Width, Depth), (B - A).Rotation());
}

void ARiverfrontEnvironment::Lot(FVector2D Center, FVector2D Size, FName Surface)
{
    PavedAreas.Emplace(Center - Size * 0.5, Center + Size * 0.5);
    Box(Surface, FVector(Center.X, Center.Y, Grade + 0.04), FVector(Size.X, Size.Y, 0.16));
}

void ARiverfrontEnvironment::BuildInfrastructure()
{
    Lot({-51.5, BridgeY}, {163, 12.2}, "Asphalt");
    Lot({106, BridgeY}, {32, 12.2}, "Asphalt");
    Lot({-78, -6}, {9.0, 142}, "Asphalt");
    Lot({-17, -59}, {8.6, 88}, "Asphalt");
    Lot({-52, 24}, {52, 37}, "Concrete");
    Lot({-47, -42}, {52, 32}, "Concrete");
    Lot({-1, 33}, {34, 49}, "Concrete");
    Lot({-3, -68}, {31, 41}, "Concrete");
    Lot({-100, -39}, {35, 49}, "Concrete");
    Lot({-95, 43}, {35, 43}, "Gravel");

    const double Deck = 2.62;
    Box("Concrete", {60, BridgeY, Deck - 0.43}, {60, 13.4, 0.8});
    Box("Asphalt", {60, BridgeY, Deck - 0.03}, {60, 11.6, 0.16});
    for (double X : {37.0, 52.0, 68.0, 83.0})
    {
        for (double Y : {BridgeY - 4.6, BridgeY + 4.6})
        {
            Box("Concrete", {X, Y, 0.55}, {2.4, 2.0, 4.8});
        }
        Box("Concrete", {X, BridgeY, 1.14}, {2.8, 12.7, 0.65});
    }
    for (const double Side : {-1.0, 1.0})
    {
        const double RailY = BridgeY + Side * 6.37;
        Beam("Steel", {30, RailY, Deck + 0.77}, {90, RailY, Deck + 0.77}, 0.18, 0.17);
        Beam("Steel", {30, RailY, Deck + 0.39}, {90, RailY, Deck + 0.39}, 0.14, 0.13);
        for (double X = 31.5; X < 90; X += 3.1)
        {
            Box("Steel", {X, RailY, Deck + 0.42}, {0.14, 0.14, 0.84});
        }
        for (double X : {32.0, 55.0, 78.0, 90.0})
        {
            const double Y = BridgeY + Side * 6.45;
            Beam("Steel", {X, Y, Deck}, {X, Y, Deck + 6.2}, 0.14, 0.14);
            Beam("Steel", {X, Y, Deck + 6.2}, {X, Y - Side * 1.45, Deck + 6.1}, 0.08, 0.10);
            Box("Light", {X, Y - Side * 1.45, Deck + 6.0}, {0.44, 0.16, 0.07});
        }
    }
    for (double X = -129; X < 120; X += 6.4)
    {
        if (FMath::Abs(X + 78) < 6.6 || FMath::Abs(X + 17) < 5.8)
        {
            continue;
        }
        const double Z = (X > 29 && X < 91) ? Deck + 0.058 : Grade + 0.129;
        Box("Marking", {X, BridgeY, Z}, {2.45, 0.13, 0.015});
        for (double Offset : {-5.2, 5.2})
        {
            Box("Marking", {X, BridgeY + Offset, Z}, {6.43, 0.09, 0.013});
        }
    }
    for (double Y = -90; Y < 65; Y += 5.6)
    {
        if (FMath::Abs(Y - BridgeY) > 7.0)
        {
            Box("Marking", {-78, Y, Grade + 0.129}, {0.11, 2.3, 0.013});
        }
    }

    Lot({-115, -7}, {4.5, 145}, "Gravel");
    for (double Y = -77; Y < 64; Y += 0.72)
    {
        Box("Bark", {-115, Y, Grade + 0.16}, {2.9, 0.25, 0.12});
    }
    for (const double Offset : {-0.74, 0.74})
    {
        Beam("Steel", {-115 + Offset, -78, Grade + 0.26}, {-115 + Offset, 65, Grade + 0.26}, 0.13, 0.16);
    }

    for (const double Side : {-1.0, 1.0})
    {
        for (double Y = -140; Y < 108; Y += 2.7)
        {
            if (FMath::Abs(Y - BridgeY) < 10.0)
            {
                continue;
            }
            const double X = RiverCenter(Y) + Side * (RiverHalfWidth(Y) + 3.1);
            const double Z = Height(X, Y);
            Box("Stone", {X, Y, Z - 0.16}, {1.8, 2.9, 0.82}, FRotator(0, -7 + 7 * FMath::Sin(Y * 0.08), 0));
        }
    }
}

void ARiverfrontEnvironment::Warehouse(FVector2D Center, FVector2D Size, double Eave, double Rise, FName Surface)
{
    const double X = Center.X;
    const double Y = Center.Y;
    const double HalfX = Size.X * 0.5;
    const double HalfY = Size.Y * 0.5;
    const double Base = Grade + 0.12;
    const double Top = Base + Eave;
    const double GableAngle = FMath::Atan2(Rise, HalfY);
    const double RoofSpan = FMath::Sqrt(FMath::Square(HalfY) + FMath::Square(Rise)) + 0.85;
    Obstacles.Emplace(Center - Size * 0.5, Center + Size * 0.5);
    Box("Concrete", {X, Y, Base + 0.48}, {Size.X + 0.20, Size.Y + 0.20, 0.96});
    Box(Surface, {X, Y, Base + Eave * 0.5 + 0.34}, {Size.X, Size.Y, Eave - 0.68});
    for (const double Side : {-1.0, 1.0})
    {
        const FRotator Slope = FQuat(FVector::ForwardVector, -Side * GableAngle).Rotator();
        Box("Roof", {X, Y + Side * HalfY * 0.5, Top + Rise * 0.5}, {Size.X + 1.2, RoofSpan, 0.22}, Slope);
        const double Wall = Y + Side * HalfY;
        Beam("Steel", {X - HalfX - 0.45, Wall, Top - 0.27}, {X + HalfX + 0.45, Wall, Top - 0.27}, 0.23, 0.26);
        for (double P = X - HalfX + 2.2; P < X + HalfX - 0.8; P += 3.6)
        {
            Box("Steel", {P, Wall + Side * 0.08, Top - 1.25}, {2.64, 0.18, 1.05});
            Box("Glass", {P, Wall + Side * 0.19, Top - 1.24}, {2.42, 0.06, 0.85});
            Box("Steel", {P, Wall + Side * 0.23, Top - 1.23}, {0.075, 0.065, 0.89});
            Box("Steel", {P, Wall + Side * 0.23, Top - 1.25}, {2.44, 0.065, 0.05});
            Box("Roof", {P, Y + Side * (HalfY + 0.9), Base + 0.25}, {2.1, 1.9, 0.44});
        }
        const int32 DoorCount = Size.X > 32.0 ? 3 : 2;
        for (int32 Door = 0; Door < DoorCount; ++Door)
        {
            const double P = X + (Door - (DoorCount - 1) * 0.5) * 7.1;
            Box("Dark", {P, Wall + Side * 0.024, Base + 1.65}, {3.8, 0.15, 3.3});
            Box("Roof", {P, Wall + Side * 0.14, Base + 1.69}, {3.36, 0.07, 2.98});
            Box("Steel", {P, Wall + Side * 0.17, Base + 3.26}, {3.9, 0.25, 0.18});
            Box("Concrete", {P, Wall + Side * 1.07, Base + 0.21}, {4.12, 2.24, 0.35});
            Box("Light", {P, Wall + Side * 0.21, Base + 3.54}, {0.33, 0.19, 0.16});
            for (const double Edge : {-1.95, 1.95})
            {
                Piece(ERiverShape::Cylinder, "Paint", {P + Edge, Wall + Side * 1.12, Base + 0.51}, {0.17, 0.17, 1.02});
            }
        }
        for (const double End : {-1.0, 1.0})
        {
            const double EdgeX = X + End * (HalfX + 0.07);
            Beam("Steel", {EdgeX, Wall, Top}, {EdgeX, Y, Top + Rise}, 0.25, 0.23);
            Beam("Steel", {EdgeX, Wall + Side * 0.2, Base + 0.2}, {EdgeX, Wall + Side * 0.2, Top}, 0.13, 0.13);
        }
        for (double VentX = X - HalfX + 4; VentX < X + HalfX - 3; VentX += 8.1)
        {
            const double VentY = Y + Side * HalfY * 0.45;
            const double VentZ = Top + Rise * 0.55;
            Box("Steel", {VentX, VentY, VentZ + 0.17}, {2.65, 1.63, 0.39}, Slope);
            Box("Glass", {VentX, VentY, VentZ + 0.39}, {2.38, 1.38, 0.09}, Slope);
            Beam("Steel", {VentX - 1.19, VentY, VentZ + 0.46}, {VentX + 1.19, VentY, VentZ + 0.46}, 0.095, 0.07);
        }
    }
    for (const double End : {-1.0, 1.0})
    {
        // Narrow horizontal cladding courses fill the gable under the two pitched roof planes.
        for (int32 Layer = 0; Layer < 12; ++Layer)
        {
            const double T = (Layer + 0.5) / 12.0;
            Box(Surface, {X + End * (HalfX - 0.14), Y, Top + Rise * T},
                {0.28, (Size.Y * (1.0 - T)) + 0.11, Rise / 12.0 + 0.02});
        }
        const double EdgeX = X + End * (HalfX + 0.08);
        for (double WindowY = Y - HalfY + 2.7; WindowY < Y + HalfY - 1.0; WindowY += 4.8)
        {
            Box("Steel", {EdgeX, WindowY, Top - 2.25}, {0.15, 2.35, 1.54});
            Box("Glass", {EdgeX + End * 0.092, WindowY, Top - 2.25}, {0.06, 2.12, 1.32});
            Box("Steel", {EdgeX + End * 0.14, WindowY, Top - 2.25}, {0.07, 0.09, 1.37});
        }
    }
    Box("Steel", {X, Y, Top + Rise + 0.04}, {Size.X + 1.16, 0.39, 0.33});
}

void ARiverfrontEnvironment::Silo(FVector2D Center, double Radius, double Tall, FName Surface)
{
    const double X = Center.X;
    const double Y = Center.Y;
    const double Base = Grade + 0.13;
    const double D = Radius * 2.0;
    Obstacles.Emplace(Center - FVector2D(Radius), Center + FVector2D(Radius));
    Piece(ERiverShape::Cylinder, "Concrete", {X, Y, Base + 0.21}, {D + 0.82, D + 0.82, 0.42});
    Piece(ERiverShape::Cylinder, Surface, {X, Y, Base + Tall * 0.5}, {D, D, Tall});
    Piece(ERiverShape::Sphere, "Steel", {X, Y, Base + Tall - 0.07}, {D, D, 1.20});
    for (double Z = Base + 1.0; Z < Base + Tall; Z += 1.85)
    {
        Piece(ERiverShape::Cylinder, "Steel", {X, Y, Z}, {D + 0.08, D + 0.08, 0.115});
    }
    Piece(ERiverShape::Cylinder, "Roof", {X + Radius * 0.22, Y, Base + Tall + 0.56}, {0.86, 0.86, 0.33});
    for (const double Offset : {-0.31, 0.31})
    {
        Beam("Paint", {X + Offset, Y + Radius + 0.16, Base},
            {X + Offset, Y + Radius + 0.16, Base + Tall + 0.95}, 0.077, 0.077);
    }
    for (double Z = Base + 0.5; Z < Base + Tall; Z += 0.37)
    {
        Beam("Paint", {X - 0.33, Y + Radius + 0.16, Z}, {X + 0.33, Y + Radius + 0.16, Z}, 0.058, 0.058);
    }
}

void ARiverfrontEnvironment::Container(FVector2D Center, FName Surface, bool bStacked)
{
    const double Base = Grade + 0.22 + (bStacked ? 2.65 : 0.0);
    const double X = Center.X;
    const double Y = Center.Y;
    Box(Surface, {X, Y, Base + 1.22}, {6.03, 2.42, 2.44});
    for (const double Edge : {-1.0, 1.0})
    {
        for (double P = -2.83; P <= 2.84; P += 0.31)
        {
            Box(Surface, {X + P, Y + Edge * 1.22, Base + 1.27}, {0.085, 0.105, 2.15});
        }
        for (const double Z : {Base + 0.10, Base + 2.39})
        {
            Box("Steel", {X, Y + Edge * 1.22, Z}, {6.12, 0.16, 0.13});
            Box("Steel", {X + (Edge * 3.02), Y, Z}, {0.16, 2.53, 0.13});
        }
    }
    if (!bStacked)
    {
        Obstacles.Emplace(Center - FVector2D(3.06, 1.28), Center + FVector2D(3.06, 1.28));
    }
}

void ARiverfrontEnvironment::BuildIndustry()
{
    Warehouse({-53, -43}, {38, 19}, 7.25, 2.35, "Siding");
    Warehouse({-51, 28}, {40, 18}, 8.45, 2.8, "Brick");
    Warehouse({3, 33}, {29, 17}, 7.4, 2.3, "Siding");
    Warehouse({-2, -72}, {29, 19}, 8.3, 2.2, "Concrete");
    Warehouse({-103, -45}, {19, 22}, 6.3, 1.8, "Siding");
    Warehouse({-98, 52}, {15, 11}, 5.2, 1.25, "Brick");
    Warehouse({-20, 62}, {20, 10}, 5.8, 1.9, "Brick");

    Silo({-100, 25}, 4.2, 12.2, "Roof");
    Silo({-89.1, 25}, 4.4, 14.2, "Roof");
    Silo({-98, 36}, 3.9, 10.9, "Steel");
    Silo({-15.5, 16.4}, 3.0, 6.6, "Roof");
    Silo({-14.8, 48.8}, 3.4, 9.0, "Steel");
    for (const double X : {-61.0, -56.8})
    {
        const double H = 24.0 + (X + 61.0) * 1.09;
        Piece(ERiverShape::Cylinder, "Brick", {X, 39.0, Grade + H * 0.5}, {1.6, 1.6, H});
        Piece(ERiverShape::Cylinder, "Dark", {X, 39.0, Grade + H + 0.26}, {1.83, 1.83, 0.53});
        Piece(ERiverShape::Cylinder, "Concrete", {X, 39.0, Grade + H - 2.8}, {1.67, 1.67, 1.55});
        Piece(ERiverShape::Cylinder, "Rust", {X, 39.0, Grade + H - 4.56}, {1.68, 1.68, 1.55});
    }

    // Pipe bridge and supports over the western service yard.
    for (double X : {-102.0, -92.0, -84.0, -74.0, -66.0})
    {
        for (const double Y : {15.3, 17.2})
        {
            Beam("Steel", {X, Y, Grade}, {X, Y, Grade + 5.2}, 0.20, 0.21);
        }
        Beam("Steel", {X, 15.2, Grade + 4.7}, {X, 17.3, Grade + 4.7}, 0.20, 0.21);
    }
    for (const double Y : {15.7, 16.6})
    {
        const FVector A(-104.0, Y, Grade + 5.08);
        const FVector B(-64.0, Y, Grade + 5.08);
        Piece(ERiverShape::Cylinder, Y < 16.0 ? "Roof" : "Rust", (A + B) * 0.5,
            {0.39, 0.39, (B - A).Size()}, FRotator(90, 0, 0));
    }

    const TArray<FVector2D> Containers = {{-61,-28}, {-54,-28}, {-47,-28}, {-42,8.3}, {-34,8.3},
        {-6,16}, {1,16}, {8,16}, {-9,-51}, {-2,-51}, {14,-42}, {-98,-29}, {-92,-29}};
    const FName Paints[] = {"Navy", "Rust", "OliveLight", "Steel"};
    for (int32 I = 0; I < Containers.Num(); ++I)
    {
        Container(Containers[I], Paints[I % 4]);
        if (I == 1 || I == 5 || I == 8)
        {
            Container(Containers[I], Paints[(I + 2) % 4], true);
        }
    }

    for (double X : {-70.0, -28.0, 11.0})
    {
        for (double Y = -35.0; Y < -21.0; Y += 2.4)
        {
            Box("Concrete", {X, Y, Grade + 0.37}, {0.42, 2.25, 0.70});
            LowCover.Emplace(FVector2D(X - 0.21, Y - 1.125), FVector2D(X + 0.21, Y + 1.125));
        }
    }
    for (const FVector2D P : {FVector2D(-107, -15), FVector2D(-71, -69), FVector2D(-24,-42), FVector2D(21,8)})
    {
        for (int32 I = 0; I < 5; ++I)
        {
            const double X = P.X + I * 1.18;
            const double Y = P.Y;
            Box("Bark", {X, Y, Grade + 0.22}, {1.03, 1.03, 0.23});
            Box("Sand", {X, Y, Grade + 0.62}, {0.86, 0.86, 0.66});
            Box("Bark", {X, Y, Grade + 0.97}, {0.96, 0.13, 0.07});
        }
    }

    // Narrow dark railings and concrete curbs frame the playable yards without obscuring them.
    for (const double Y : {-88.0, 49.5})
    {
        for (double X = -70; X <= 26.0; X += 3.0)
        {
            if (FMath::Abs(X + 17.0) < 6.0)
            {
                continue;
            }
            Box("Steel", {X, Y, Grade + 0.93}, {0.10, 0.10, 1.86});
            Box("Concrete", {X, Y, Grade + 0.12}, {2.86, 0.36, 0.26});
            for (double Z : {0.59, 1.28, 1.72})
            {
                Box("Steel", {X + 1.44, Y, Grade + Z}, {2.92, 0.045, 0.045});
            }
        }
    }

    FRandomStream Random(141);
    for (int32 Index = 0; Index < 15; ++Index)
    {
        const double X = Random.FRandRange(102, 157);
        const double Y = -113 - Index * 7.3;
        const double Z = Height(X, Y);
        const double Size = Random.FRandRange(5.5, 9.1);
        Box(Index % 2 ? "Concrete" : "Brick", {X, Y, Z + 1.7}, {Size, 5.7, 3.5});
        for (const double Side : {-1.0, 1.0})
        {
            FRotator Slope = FQuat(FVector::ForwardVector, -Side * 0.35).Rotator();
            Box(Index % 3 ? "Roof" : "Rust", {X, Y + Side * 1.44, Z + 4.0}, {Size + 0.42, 3.48, 0.24}, Slope);
        }
    }
}

void ARiverfrontEnvironment::Crown(FVector Center, FVector Radii, const FLinearColor& Tint, double Seed)
{
    constexpr int32 LatitudeSteps = 9;
    constexpr int32 Sides = 12;
    constexpr int32 Stride = Sides + 1;
    const int32 First = CrownPositions.Num();
    for (int32 Row = 0; Row <= LatitudeSteps; ++Row)
    {
        const double Pitch = UE_DOUBLE_PI * Row / LatitudeSteps;
        for (int32 Side = 0; Side <= Sides; ++Side)
        {
            const double Yaw = UE_DOUBLE_TWO_PI * Side / Sides;
            const FVector Radial(FMath::Sin(Pitch) * FMath::Cos(Yaw), FMath::Sin(Pitch) * FMath::Sin(Yaw), FMath::Cos(Pitch));
            const double Variation = FMath::PerlinNoise3D(Radial * 3.6 + FVector(Seed, Seed * 0.42, Seed * 0.19));
            const FVector Position = Center + Radial * Radii * (1.0 + 0.37 * Variation);
            CrownPositions.Add(Position * Metre);
            CrownNormals.Add((Radial / Radii).GetSafeNormal());
            CrownUVs.Emplace(Position.X * 0.36, Position.Y * 0.36);
            CrownTints.Add(Tint * static_cast<float>(1.0 + Variation * 0.31));
            if (Row < LatitudeSteps && Side < Sides)
            {
                const int32 I = First + Row * Stride + Side;
                CrownIndices.Append({I, I + 1, I + Stride, I + 1, I + Stride + 1, I + Stride});
            }
        }
    }
}

void ARiverfrontEnvironment::Tree(FVector2D Position, double Tall, FRandomStream& Rng, bool bPine)
{
    const double GroundZ = Height(Position.X, Position.Y);
    const FVector Base(Position.X, Position.Y, GroundZ);
    UStaticMesh* DeciduousMesh = DetailedTrees->GetStaticMesh();
    if (!bPine && DeciduousMesh && FMath::Abs(Position.X) < 179.0 && FMath::Abs(Position.Y) < 171.0)
    {
        const FBox Bounds = DeciduousMesh->GetBoundingBox();
        const double Scale = Tall * Metre / Bounds.GetSize().Z;
        const FVector Foot = Base * Metre - FVector(0, 0, Bounds.Min.Z * Scale);
        DetailedTrees->AddInstance(FTransform(FRotator(0, Rng.FRandRange(0, 360), 0), Foot, FVector(Scale)));
        const double Bias = Rng.FRandRange(0.84f, 1.10f);
        for (int32 Layer = 0; Layer < 7; ++Layer)
        {
            const double Heading = Layer * 2.39996 + Rng.FRandRange(-0.14f, 0.14f);
            const double Spread = Tall * Rng.FRandRange(0.105f, 0.245f);
            const double Level = Tall * Rng.FRandRange(0.61f, 0.91f);
            const double Radius = Tall * Rng.FRandRange(0.15f, 0.235f);
            const FVector Offset(FMath::Cos(Heading) * Spread, FMath::Sin(Heading) * Spread, Level);
            Crown(Base + Offset, FVector(Radius, Radius * Bias, Radius * 0.79),
                FLinearColor(0.30f, 0.50f, 0.26f) * Rng.FRandRange(0.77f, 1.18f),
                Rng.FRandRange(0, 90));
        }
        return;
    }
    const double Trunk = FMath::Clamp(Tall * 0.043, 0.12, 0.41);
    Piece(ERiverShape::Cylinder, "Bark", Base + FVector(0, 0, Tall * 0.38), {Trunk, Trunk, Tall * 0.76});
    const FName Leaves[] = {"LeafDark", "Leaf", "LeafGold"};
    if (bPine)
    {
        for (int32 Tier = 0; Tier < 4; ++Tier)
        {
            const double T = Tier / 4.0;
            const double Width = Tall * (0.49 - T * 0.36) * Rng.FRandRange(0.83f, 1.1f);
            Piece(ERiverShape::Cone, Leaves[Tier == 0 ? 0 : 1], Base + FVector(0, 0, Tall * (0.45 + T * 0.55)),
                {Width, Width, Tall * 0.49}, FRotator(0, Rng.FRandRange(0, 360), 0));
        }
        return;
    }

    for (int32 Cluster = 0; Cluster < 11; ++Cluster)
    {
        const double Angle = Cluster * 2.39 + Rng.FRandRange(-0.25f, 0.25f);
        const double Ring = Tall * Rng.FRandRange(0.075f, 0.28f);
        const FVector Offset(FMath::Cos(Angle) * Ring, FMath::Sin(Angle) * Ring, Tall * Rng.FRandRange(0.58f, 0.93f));
        const double Canopy = Tall * Rng.FRandRange(0.28f, 0.51f);
        const FVector Tilt(Rng.FRandRange(0.72f, 1.0f), Rng.FRandRange(0.75f, 1.1f), Rng.FRandRange(0.65f, 1.03f));
        const int32 Tone = Cluster % 7 == 0 ? 2 : (Cluster % 3 == 0 ? 0 : 1);
        Piece(ERiverShape::Sphere, Leaves[Tone], Base + Offset, Tilt * Canopy,
            FRotator(Rng.FRandRange(-30, 30), Rng.FRandRange(0, 360), Rng.FRandRange(-45, 45)));
        if (Cluster % 3 == 0)
        {
            Beam("Bark", Base + FVector(0, 0, Tall * 0.39), Base + Offset, Trunk * 0.29, Trunk * 0.28);
        }
    }
}

void ARiverfrontEnvironment::BuildVegetation()
{
    FRandomStream Rng(1201);
    for (const FVector2D& Position : {FVector2D(23, -34.9), FVector2D(25.3, -31.5), FVector2D(23.2, -28.6),
        FVector2D(-23.1, -42.7), FVector2D(-75.6, -38.9), FVector2D(-9.8, 4.0), FVector2D(88.9, -21.6)})
    {
        Brush.Add(Position);
        const FVector Base(Position.X, Position.Y, SurfaceZ(Position));
        Piece(ERiverShape::Sphere, "LeafDark", Base + FVector(-0.31, 0.15, 0.28), {1.48, 1.03, 0.73});
        Piece(ERiverShape::Sphere, "Leaf", Base + FVector(0.35, -0.18, 0.39), {1.12, 1.26, 0.87});
        Piece(ERiverShape::Sphere, "LeafGold", Base + FVector(0.07, 0.34, 0.50), {0.87, 1.01, 0.66});
    }
    for (int32 Index = 0; Index < 82; ++Index)
    {
        const double Y = Rng.FRandRange(-180, 154);
        const double Sign = Index % 2 ? -1.0 : 1.0;
        const double X = RiverCenter(Y) + Sign * (RiverHalfWidth(Y) + Rng.FRandRange(4.2f, 13.5f));
        if (FMath::Abs(Y - BridgeY) > 14 && (X > 0 || FMath::Abs(Y) > 97))
        {
            Tree({X, Y}, Rng.FRandRange(3.7f, 10.5f), Rng, false);
        }
    }
    for (int32 Index = 0; Index < 760; ++Index)
    {
        const double X = Rng.FRandRange(-471, 515);
        const double Y = Rng.FRandRange(-525, 361);
        const bool Outside = FMath::Abs(Y) > 103 || X < -135 || X > 152;
        const double Woods = FMath::PerlinNoise2D(FVector2D(X / 74.0, Y / 78.0));
        if (Outside && Height(X, Y) > 2.55 && Woods > -0.10)
        {
            Tree({X, Y}, Rng.FRandRange(5.1f, 13.4f), Rng, Index % 3 != 0);
        }
    }
    for (const FVector2D Pos : {FVector2D(-131,43), FVector2D(-127,17), FVector2D(-121,50),
        FVector2D(-127,-85), FVector2D(-122,-93), FVector2D(-83,-91), FVector2D(-74,59),
        FVector2D(-38,55), FVector2D(-27,21), FVector2D(24,-28), FVector2D(26,-48), FVector2D(20,-90),
        FVector2D(112,-27), FVector2D(108,4)})
    {
        Tree(Pos, Rng.FRandRange(5.7f, 8.8f), Rng, false);
    }
    for (const FVector2D Grove : {FVector2D(-158,-141), FVector2D(-77,-159), FVector2D(122,-61),
        FVector2D(158,-93), FVector2D(157,-170), FVector2D(-97,88), FVector2D(128,42)})
    {
        for (int32 Index = 0; Index < 21; ++Index)
        {
            const FVector2D Pos = Grove + FVector2D(Rng.FRandRange(-18, 18), Rng.FRandRange(-13, 13));
            if (Height(Pos.X, Pos.Y) > 1.6f)
            {
                Tree(Pos, Rng.FRandRange(4.4f, 10.7f), Rng, false);
            }
        }
    }
    for (int32 Index = 0; Index < 410; ++Index)
    {
        const double X = Rng.FRandRange(-165, 166);
        const double Y = Rng.FRandRange(-134, 127);
        const FVector2D Pos(X, Y);
        if (SurfaceZ(Pos) != Height(X, Y) || Height(X, Y) < 1.7 ||
            Obstacles.ContainsByPredicate([Pos](const FBox2D& Bounds) { return Bounds.ExpandBy(0.4).IsInside(Pos); }))
        {
            continue;
        }
        const double Z = Height(X, Y);
        const double Rock = Rng.FRandRange(0.18f, 1.05f);
        Piece(ERiverShape::Sphere, Index % 3 == 0 ? "Stone" : "LeafDark", {X, Y, Z + Rock * 0.14},
            {Rock * 1.35, Rock, Rock * 0.62},
            FRotator(Rng.FRandRange(-22, 22), Rng.FRandRange(0, 360), 0));
    }
    const TArray<FProcMeshTangent> Tangents;
    Canopies->CreateMeshSection_LinearColor(0, CrownPositions, CrownIndices, CrownNormals, CrownUVs, CrownTints, Tangents, false);
    Canopies->SetMaterial(0, GetSurface("Grass"));
    CrownPositions.Empty();
    CrownNormals.Empty();
    CrownUVs.Empty();
    CrownTints.Empty();
    CrownIndices.Empty();
    DetailedTrees->BuildTreeIfOutdated(false, true);
    for (const auto& Pair : Batches)
    {
        Pair.Value->BuildTreeIfOutdated(false, true);
    }
}

void ARiverfrontEnvironment::BuildLighting()
{
    UWorld* World = GetWorld();
    World->SpawnActor<ASkyAtmosphere>();

    ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-30, -138, 0));
    UDirectionalLightComponent* SunLight = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    SunLight->SetMobility(EComponentMobility::Movable);
    SunLight->SetAtmosphereSunLight(true);
    SunLight->SetIntensity(8.6f);
    SunLight->SetLightSourceAngle(7.4f);
    SunLight->SetUseTemperature(true);
    SunLight->SetTemperature(5700.0f);

    ASkyLight* Sky = World->SpawnActor<ASkyLight>();
    USkyLightComponent* SkyComponent = Sky->GetLightComponent();
    SkyComponent->SetMobility(EComponentMobility::Movable);
    // Broad sky fill and restrained warm ground bounce keep shaded faces and
    // dark equipment readable while the sun still supplies the key direction.
    SkyComponent->SetIntensity(2.6f);
    SkyComponent->SetLowerHemisphereColor(FLinearColor(0.14f, 0.13f, 0.11f));
    SkyComponent->SetRealTimeCaptureEnabled(true);

    AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0, 0, 120.0), FRotator::ZeroRotator);
    UExponentialHeightFogComponent* Mist = Fog->GetComponent();
    Mist->SetFogDensity(0.043f);
    Mist->SetFogHeightFalloff(0.18f);
    Mist->SetFogInscatteringColor(FLinearColor(0.41f, 0.49f, 0.55f));
    Mist->SetStartDistance(6800.0f);

    AVolumetricCloud* Clouds = World->SpawnActor<AVolumetricCloud>();
    if (UVolumetricCloudComponent* Layer = Clouds->FindComponentByClass<UVolumetricCloudComponent>())
    {
        Layer->SetLayerBottomAltitude(0.95f);
        Layer->SetLayerHeight(1.4f);
    }

    APostProcessVolume* GradeVolume = World->SpawnActor<APostProcessVolume>();
    GradeVolume->bUnbound = true;
    GradeVolume->Settings.bOverride_AutoExposureBias = true;
    GradeVolume->Settings.AutoExposureBias = -0.28f;
    GradeVolume->Settings.bOverride_ColorSaturation = true;
    GradeVolume->Settings.ColorSaturation = FVector4(0.87f, 0.91f, 0.88f, 1.0f);
    GradeVolume->Settings.bOverride_VignetteIntensity = true;
    GradeVolume->Settings.VignetteIntensity = 0.18f;
}
