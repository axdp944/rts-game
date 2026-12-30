#include "RiverfrontEnvironment.h"
#include "RiverfrontGrid.h"

#include "RiverfrontCombat.h"
#include "RiverfrontUnit.h"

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
#include "Engine/StaticMeshActor.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "Landscape.h"
#include "Components/DecalComponent.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "RiverfrontNavigation.h"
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
    VillageRoad = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("VillageRoad"));
    VillageRoad->SetupAttachment(Base);
    VillageRoad->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    VillageRoad->SetCastShadow(false);
    Canopies = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Canopies"));
    Canopies->SetupAttachment(Base);
    Canopies->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    HoloGridMajorMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("HoloGridMajor"));
    HoloGridMajorMesh->SetupAttachment(Base);
    HoloGridMajorMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HoloGridMajorMesh->SetCastShadow(false);
    HoloGridMajorMesh->bReceivesDecals = false;
    HoloGridMajorMesh->TranslucencySortPriority = 2;

    HoloGridMinorMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("HoloGridMinor"));
    HoloGridMinorMesh->SetupAttachment(Base);
    HoloGridMinorMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HoloGridMinorMesh->SetCastShadow(false);
    HoloGridMinorMesh->bReceivesDecals = false;
    HoloGridMinorMesh->TranslucencySortPriority = 2;
    HoloGridMinorMesh->SetVisibility(false);

    HoloGridHoverMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("HoloGridHover"));
    HoloGridHoverMesh->SetupAttachment(Base);
    HoloGridHoverMesh->SetMobility(EComponentMobility::Movable);
    HoloGridHoverMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HoloGridHoverMesh->SetCastShadow(false);
    HoloGridHoverMesh->bReceivesDecals = false;
    HoloGridHoverMesh->TranslucencySortPriority = 3;
    HoloGridHoverMesh->SetVisibility(false);

    HoloGridBoxMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("HoloGridBox"));
    HoloGridBoxMesh->SetupAttachment(Base);
    HoloGridBoxMesh->SetMobility(EComponentMobility::Movable);
    HoloGridBoxMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HoloGridBoxMesh->SetCastShadow(false);
    HoloGridBoxMesh->bReceivesDecals = false;
    HoloGridBoxMesh->TranslucencySortPriority = 4;
    HoloGridBoxMesh->SetVisibility(false);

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
        auto MakeTintedMat = [this, BaseSurface](FName Key, const FLinearColor& Tint, float Roughness)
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
        MakeTintedMat("BloodStain", FLinearColor(0.145f, 0.008f, 0.009f, 1.0f), 0.62f);
        MakeTintedMat("BloodPool", FLinearColor(0.088f, 0.004f, 0.006f, 1.0f), 0.14f);
        MakeTintedMat("BloodPoolCore", FLinearColor(0.042f, 0.002f, 0.003f, 1.0f), 0.10f);
        MakeTintedMat("BurlapDark", FLinearColor(0.32f, 0.27f, 0.18f, 1.0f), 0.92f);
        MakeTintedMat("Charred", FLinearColor(0.06f, 0.055f, 0.052f, 1.0f), 0.88f);
        MakeTintedMat("SmokeLight", FLinearColor(0.84f, 0.85f, 0.82f, 1.0f), 0.98f);
        MakeTintedMat("SmokeMid", FLinearColor(0.70f, 0.72f, 0.70f, 1.0f), 0.98f);
        MakeTintedMat("SmokeBase", FLinearColor(0.56f, 0.58f, 0.56f, 1.0f), 0.98f);
        MakeTintedMat("SmokeYellow", FLinearColor(0.96f, 0.82f, 0.14f, 1.0f), 0.42f);
        // Afghan valley village mud-brick, cedar timber, limewash & bazaar awning palette
        MakeTintedMat("Adobe", FLinearColor(0.58f, 0.45f, 0.30f, 1.0f), 0.94f);
        MakeTintedMat("AdobeLight", FLinearColor(0.70f, 0.58f, 0.42f, 1.0f), 0.92f);
        MakeTintedMat("AdobeDark", FLinearColor(0.43f, 0.32f, 0.20f, 1.0f), 0.95f);
        MakeTintedMat("Timber", FLinearColor(0.25f, 0.16f, 0.09f, 1.0f), 0.88f);
        MakeTintedMat("MosqueWhite", FLinearColor(0.84f, 0.80f, 0.72f, 1.0f), 0.85f);
        MakeTintedMat("BazaarBlue", FLinearColor(0.15f, 0.27f, 0.42f, 1.0f), 0.90f);
        MakeTintedMat("BazaarOchre", FLinearColor(0.68f, 0.42f, 0.14f, 1.0f), 0.90f);
        MakeTintedMat("BazaarCrimson", FLinearColor(0.48f, 0.12f, 0.10f, 1.0f), 0.90f);
        // Biome-matched sniper ghillie, foliage & recon uniform materials (Woodland Temperate vs Arid Afghan)
        MakeTintedMat("GhillieBaseWoodland", FLinearColor(0.16f, 0.21f, 0.11f, 1.0f), 0.94f);
        MakeTintedMat("GhillieScrimWoodland", FLinearColor(0.25f, 0.23f, 0.14f, 1.0f), 0.96f);
        MakeTintedMat("GhillieFoliageWoodland", FLinearColor(0.11f, 0.22f, 0.08f, 1.0f), 0.85f);
        MakeTintedMat("SniperUniformWoodland", FLinearColor(0.15f, 0.19f, 0.11f, 1.0f), 0.88f);
        MakeTintedMat("GhillieBaseArid", FLinearColor(0.46f, 0.39f, 0.26f, 1.0f), 0.94f);
        MakeTintedMat("GhillieScrimArid", FLinearColor(0.58f, 0.50f, 0.34f, 1.0f), 0.96f);
        MakeTintedMat("GhillieFoliageArid", FLinearColor(0.34f, 0.35f, 0.21f, 1.0f), 0.88f);
        MakeTintedMat("SniperUniformArid", FLinearColor(0.44f, 0.37f, 0.25f, 1.0f), 0.88f);
    }

    const FString USFolder = TEXT("/Game/Riverfront/Infantry/US/");
    USInfantryBody = LoadObject<USkeletalMesh>(nullptr, *(USFolder + TEXT("SK_USInfantryHands.SK_USInfantryHands")));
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
        TEXT("US_AT4"), TEXT("US_AT4_Rocket"), TEXT("US_M40"), TEXT("US_LeupoldScope"), TEXT("OPFOR_Binoculars"),
        TEXT("Sniper_BipodFolded"), TEXT("Sniper_BipodDeployed"), TEXT("Sniper_GhillieHood"),
        TEXT("Sniper_GhillieCape"), TEXT("Sniper_RifleScrim"),
        TEXT("US_ScopeTripodProne"), TEXT("US_ScopeTripodKneel"),
        TEXT("MortarBaseplate"), TEXT("MortarBipod"), TEXT("MortarTube"), TEXT("MortarAmmoBox"),
        TEXT("MortarCarryTube"), TEXT("MortarCarryBipod"), TEXT("MortarCarryBaseplate"), TEXT("MortarCarryAmmoBox")};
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
        TEXT("SM_CamoNet"), TEXT("SM_DenseBrush"), TEXT("SM_Cornfield"),
        TEXT("SM_SandbagEmplacement"), TEXT("SM_SandbagDamaged"), TEXT("SM_SandbagDestroyed")})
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

    for (const TCHAR* Name : {TEXT("SM_AfghanHouse"), TEXT("SM_AfghanWallSegment"), TEXT("SM_ConcreteCulvert"),
        TEXT("SM_AfghanBoulder"), TEXT("SM_DryGrassClump"), TEXT("SM_PoplarTree")})
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/AfghanVillage/%s.%s"), Name, Name);
        if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path))
        {
            CoverPropMeshes.Add(FName(Name), Mesh);
        }
    }
    for (const TPair<const TCHAR*, const TCHAR*>& MatPair : {
        TPair<const TCHAR*, const TCHAR*>(TEXT("AfghanMudPlaster"), TEXT("M_AfghanMudPlaster")),
        TPair<const TCHAR*, const TCHAR*>(TEXT("AfghanRiverStone"), TEXT("M_AfghanRiverStone")),
        TPair<const TCHAR*, const TCHAR*>(TEXT("AfghanTimber"), TEXT("M_AfghanTimber"))})
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/AfghanVillage/%s.%s"), MatPair.Value, MatPair.Value);
        if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *Path))
        {
            Surfaces.Add(FName(MatPair.Key), Mat);
        }
    }

    BulletImpactMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Effects/M_BulletImpact.M_BulletImpact"));
    CoverSkirtDecalMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Terrain/M_CoverProp_DirtSkirt.M_CoverProp_DirtSkirt"));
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

    if (IsNaturalValley())
    {
        PlayableBounds = FBox2D(FVector2D(-240.0, -220.0), FVector2D(240.0, 220.0));
        BuildNaturalValleyRuntime();
        BuildNaturalValleyLighting();
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_NATURAL_VALLEY_READY nanite=%d rvt=%d hisms=%d"),
            HasLandscapeNanite() ? 1 : 0, HasActiveRVT() ? 1 : 0, CachedWorldFoliageHISMs.Num());
    }
    else if (IsSandbox())
    {
        const double Half = SandboxSize * 0.5;
        PlayableBounds = FBox2D(FVector2D(-Half, -Half), FVector2D(Half, Half));
        BuildSandboxTerrain();
        BuildSandboxGrid();
        BuildLighting();
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SANDBOX_READY size=%.0fm"), SandboxSize);
    }
    else if (IsAfghanVillage())
    {
        PlayableBounds = FBox2D(FVector2D(-140.0, -110.0), FVector2D(140.0, 110.0));
        BuildAfghanVillageTerrain();
        BuildAfghanVillage();
        BuildAfghanVillageVegetation();
        BuildAfghanVillageLighting();
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AFGHAN_VILLAGE_READY batches=%d"), Batches.Num());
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
    BuildHoloTacticalGrid();
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_INFANTRY_ART meshes=%d"), InfantryMeshes.Num());
}

void ARiverfrontEnvironment::BuildHoloTacticalGrid()
{
    if (!HoloGridMajorMesh || !HoloGridMinorMesh)
    {
        return;
    }
    if (!HoloGridMaterial)
    {
        HoloGridMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Effects/M_HoloGrid.M_HoloGrid"));
    }
    HoloGridMajorMesh->ClearAllMeshSections();
    HoloGridMinorMesh->ClearAllMeshSections();
    if (!HoloGridMaterial)
    {
        UE_LOG(LogTemp, Warning, TEXT("RIVERFRONT_HOLO_GRID missing /Game/Riverfront/Effects/M_HoloGrid"));
        return;
    }

    struct FHoloBuilder
    {
        TArray<FVector> Verts;
        TArray<int32> Tris;
        TArray<FVector> Normals;
        TArray<FVector2D> UV0;
        TArray<FVector2D> UV1;
        TArray<FLinearColor> Colors;
        TArray<FProcMeshTangent> Tangents;

        void AddQuad(const FVector& A, const FVector& B, const FVector& C, const FVector& D,
            const FVector& N, const FVector2D& UA, const FVector2D& UB, const FVector2D& UC, const FVector2D& UD,
            const FVector2D& ModeTier, const FLinearColor& Col)
        {
            const int32 Base = Verts.Num();
            Verts.Add(A); Verts.Add(B); Verts.Add(C); Verts.Add(D);
            Normals.Add(N); Normals.Add(N); Normals.Add(N); Normals.Add(N);
            UV0.Add(UA); UV0.Add(UB); UV0.Add(UC); UV0.Add(UD);
            UV1.Add(ModeTier); UV1.Add(ModeTier); UV1.Add(ModeTier); UV1.Add(ModeTier);
            Colors.Add(Col); Colors.Add(Col); Colors.Add(Col); Colors.Add(Col);
            Tris.Add(Base + 0); Tris.Add(Base + 1); Tris.Add(Base + 2);
            Tris.Add(Base + 0); Tris.Add(Base + 2); Tris.Add(Base + 3);
        }

        void Commit(UProceduralMeshComponent* Comp, UMaterialInterface* Mat)
        {
            if (Verts.IsEmpty()) return;
            Comp->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UV0, UV1, {}, {}, Colors, Tangents, false);
            Comp->SetMaterial(0, Mat);
        }
    };

    const double SpanX = FMath::Max(1.0, PlayableBounds.Max.X - PlayableBounds.Min.X);
    const double SpanY = FMath::Max(1.0, PlayableBounds.Max.Y - PlayableBounds.Min.Y);

    auto AppendLine = [this](FHoloBuilder& B, FVector2D Start2D, FVector2D End2D, double SegLenM,
        double HalfWidthM, double FinHeightM, double HoverM, float Tier,
        const FLinearColor& RibbonCol, const FLinearColor& FinCol)
    {
        const FVector2D Delta = End2D - Start2D;
        const double TotalLen = Delta.Size();
        if (TotalLen < 0.5) return;
        const FVector2D Dir = Delta / TotalLen;
        const FVector2D Side(-Dir.Y, Dir.X);
        const int32 Segs = FMath::Max(1, FMath::CeilToInt(TotalLen / SegLenM));
        const FVector FinNormal(Side.X, Side.Y, 0.0);

        for (int32 i = 0; i < Segs; ++i)
        {
            const double D0 = TotalLen * (static_cast<double>(i) / Segs);
            const double D1 = TotalLen * (static_cast<double>(i + 1) / Segs);
            const FVector2D P0 = Start2D + Dir * D0;
            const FVector2D P1 = Start2D + Dir * D1;
            const double Z0 = SurfaceZ(P0) + HoverM;
            const double Z1 = SurfaceZ(P1) + HoverM;

            // Terrain-hugging ground holographic ribbon (Mode 0)
            const FVector L0((P0 - Side * HalfWidthM).X * Metre, (P0 - Side * HalfWidthM).Y * Metre, Z0 * Metre);
            const FVector R0((P0 + Side * HalfWidthM).X * Metre, (P0 + Side * HalfWidthM).Y * Metre, Z0 * Metre);
            const FVector R1((P1 + Side * HalfWidthM).X * Metre, (P1 + Side * HalfWidthM).Y * Metre, Z1 * Metre);
            const FVector L1((P1 - Side * HalfWidthM).X * Metre, (P1 - Side * HalfWidthM).Y * Metre, Z1 * Metre);
            B.AddQuad(L0, R0, R1, L1, FVector::UpVector,
                {D0, 0.0}, {D0, 1.0}, {D1, 1.0}, {D1, 0.0}, {0.0, Tier}, RibbonCol);

            // 3D Vertical Hologram Curtain Fin rising off terrain for genuine holographic dimension (Mode 1)
            const FVector B0(P0.X * Metre, P0.Y * Metre, (Z0 - 0.02) * Metre);
            const FVector B1(P1.X * Metre, P1.Y * Metre, (Z1 - 0.02) * Metre);
            const FVector T1(P1.X * Metre, P1.Y * Metre, (Z1 + FinHeightM) * Metre);
            const FVector T0(P0.X * Metre, P0.Y * Metre, (Z0 + FinHeightM) * Metre);
            B.AddQuad(B0, B1, T1, T0, FinNormal,
                {D0, 0.0}, {D1, 0.0}, {D1, 1.0}, {D0, 1.0}, {1.0, Tier}, FinCol);
        }
    };

    // 1. Major 50m Holographic Grid (translucent graphic data-track ribbons + 0.82m vertical scanline fins + holo-pads)
    FHoloBuilder Major;
    const FLinearColor MajorRibbonCol(0.20f, 0.96f, 0.92f, 0.58f);
    const FLinearColor MajorFinCol(0.14f, 0.86f, 0.92f, 0.34f);
    const FLinearColor NodeCol(0.28f, 1.00f, 0.96f, 0.62f);
    for (double Dx = 0.0; Dx <= SpanX + 0.1; Dx += RiverfrontGridMajorSizeM)
    {
        const double X = FMath::Min(PlayableBounds.Max.X, PlayableBounds.Min.X + Dx);
        AppendLine(Major, {X, PlayableBounds.Min.Y}, {X, PlayableBounds.Max.Y},
            2.5, 0.62, 0.82, 0.28, 1.0f, MajorRibbonCol, MajorFinCol);
    }
    for (double Dy = 0.0; Dy <= SpanY + 0.1; Dy += RiverfrontGridMajorSizeM)
    {
        const double Y = FMath::Min(PlayableBounds.Max.Y, PlayableBounds.Min.Y + Dy);
        AppendLine(Major, {PlayableBounds.Min.X, Y}, {PlayableBounds.Max.X, Y},
            2.5, 0.62, 0.82, 0.28, 1.0f, MajorRibbonCol, MajorFinCol);
    }
    // Major 50m intersection holo-pads (Mode 2)
    constexpr double PadHalfM = 1.95;
    for (double Dx = 0.0; Dx <= SpanX + 0.1; Dx += RiverfrontGridMajorSizeM)
    {
        const double X = FMath::Min(PlayableBounds.Max.X, PlayableBounds.Min.X + Dx);
        for (double Dy = 0.0; Dy <= SpanY + 0.1; Dy += RiverfrontGridMajorSizeM)
        {
            const double Y = FMath::Min(PlayableBounds.Max.Y, PlayableBounds.Min.Y + Dy);
            const double Z = SurfaceZ({X, Y}) + 0.32;
            Major.AddQuad(
                FVector((X - PadHalfM) * Metre, (Y - PadHalfM) * Metre, Z * Metre),
                FVector((X + PadHalfM) * Metre, (Y - PadHalfM) * Metre, Z * Metre),
                FVector((X + PadHalfM) * Metre, (Y + PadHalfM) * Metre, Z * Metre),
                FVector((X - PadHalfM) * Metre, (Y + PadHalfM) * Metre, Z * Metre),
                FVector::UpVector, {0.0, 0.0}, {1.0, 0.0}, {1.0, 1.0}, {0.0, 1.0}, {2.0, 1.0}, NodeCol);
        }
    }
    Major.Commit(HoloGridMajorMesh, HoloGridMaterial);

    // 2. Optional Minor 5m Holographic Grid (10x10 inside each 50m major square, softer & more transparent)
    FHoloBuilder Minor;
    const FLinearColor MinorRibbonCol(0.16f, 0.86f, 0.88f, 0.28f);
    const FLinearColor MinorFinCol(0.10f, 0.76f, 0.84f, 0.15f);
    const int32 CountX = FMath::CeilToInt(SpanX / RiverfrontGridMinorSizeM);
    const int32 CountY = FMath::CeilToInt(SpanY / RiverfrontGridMinorSizeM);
    const double MinorSegLen = (SpanX > 600.0 || SpanY > 600.0) ? 8.0 : 5.0;
    for (int32 ix = 1; ix < CountX; ++ix)
    {
        if (ix % 10 == 0) continue;
        const double X = PlayableBounds.Min.X + ix * RiverfrontGridMinorSizeM;
        if (X >= PlayableBounds.Max.X - 0.1) break;
        AppendLine(Minor, {X, PlayableBounds.Min.Y}, {X, PlayableBounds.Max.Y},
            MinorSegLen, 0.26, 0.34, 0.24, 0.0f, MinorRibbonCol, MinorFinCol);
    }
    for (int32 iy = 1; iy < CountY; ++iy)
    {
        if (iy % 10 == 0) continue;
        const double Y = PlayableBounds.Min.Y + iy * RiverfrontGridMinorSizeM;
        if (Y >= PlayableBounds.Max.Y - 0.1) break;
        AppendLine(Minor, {PlayableBounds.Min.X, Y}, {PlayableBounds.Max.X, Y},
            MinorSegLen, 0.26, 0.34, 0.24, 0.0f, MinorRibbonCol, MinorFinCol);
    }
    Minor.Commit(HoloGridMinorMesh, HoloGridMaterial);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_HOLO_GRID built major_verts=%d minor_verts=%d"), Major.Verts.Num(), Minor.Verts.Num());
}

void ARiverfrontEnvironment::SetHoloGridOverlayVisibility(bool bShowMajor, bool bShowMinor)
{
    if (HoloGridMajorMesh)
    {
        HoloGridMajorMesh->SetVisibility(bShowMajor);
    }
    if (HoloGridMinorMesh)
    {
        HoloGridMinorMesh->SetVisibility(bShowMinor);
    }
}

void ARiverfrontEnvironment::UpdateHoloGridHover(bool bActive, FVector2D CursorPos)
{
    if (!HoloGridHoverMesh)
    {
        return;
    }
    if (!bActive || !HoloGridMaterial || !PlayableBounds.IsInsideOrOn(CursorPos))
    {
        if (bLastHoloHoverActive)
        {
            HoloGridHoverMesh->SetVisibility(false);
            bLastHoloHoverActive = false;
            LastHoloHoverMinorX = INDEX_NONE;
            LastHoloHoverMinorY = INDEX_NONE;
        }
        return;
    }

    const int32 MaxMinorX = FMath::Max(0, FMath::CeilToInt((PlayableBounds.Max.X - PlayableBounds.Min.X) / RiverfrontGridMinorSizeM) - 1);
    const int32 MaxMinorY = FMath::Max(0, FMath::CeilToInt((PlayableBounds.Max.Y - PlayableBounds.Min.Y) / RiverfrontGridMinorSizeM) - 1);
    const int32 MinorX = FMath::Clamp(FMath::FloorToInt((CursorPos.X - PlayableBounds.Min.X) / RiverfrontGridMinorSizeM), 0, MaxMinorX);
    const int32 MinorY = FMath::Clamp(FMath::FloorToInt((CursorPos.Y - PlayableBounds.Min.Y) / RiverfrontGridMinorSizeM), 0, MaxMinorY);
    if (bLastHoloHoverActive && MinorX == LastHoloHoverMinorX && MinorY == LastHoloHoverMinorY)
    {
        return; // Unchanged 5m minor cell — zero rebuild cost
    }
    bLastHoloHoverActive = true;
    LastHoloHoverMinorX = MinorX;
    LastHoloHoverMinorY = MinorY;

    const int32 MajorX = MinorX / 10;
    const int32 MajorY = MinorY / 10;
    const double MajX0 = FMath::Clamp(PlayableBounds.Min.X + MajorX * RiverfrontGridMajorSizeM, PlayableBounds.Min.X, PlayableBounds.Max.X);
    const double MajX1 = FMath::Clamp(MajX0 + RiverfrontGridMajorSizeM, PlayableBounds.Min.X, PlayableBounds.Max.X);
    const double MajY0 = FMath::Clamp(PlayableBounds.Min.Y + MajorY * RiverfrontGridMajorSizeM, PlayableBounds.Min.Y, PlayableBounds.Max.Y);
    const double MajY1 = FMath::Clamp(MajY0 + RiverfrontGridMajorSizeM, PlayableBounds.Min.Y, PlayableBounds.Max.Y);

    const double MinX0 = FMath::Clamp(PlayableBounds.Min.X + MinorX * RiverfrontGridMinorSizeM, PlayableBounds.Min.X, PlayableBounds.Max.X);
    const double MinX1 = FMath::Clamp(MinX0 + RiverfrontGridMinorSizeM, PlayableBounds.Min.X, PlayableBounds.Max.X);
    const double MinY0 = FMath::Clamp(PlayableBounds.Min.Y + MinorY * RiverfrontGridMinorSizeM, PlayableBounds.Min.Y, PlayableBounds.Max.Y);
    const double MinY1 = FMath::Clamp(MinY0 + RiverfrontGridMinorSizeM, PlayableBounds.Min.Y, PlayableBounds.Max.Y);

    TArray<FVector> Verts;
    TArray<int32> Tris;
    TArray<FVector> Normals;
    TArray<FVector2D> UV0;
    TArray<FVector2D> UV1;
    TArray<FLinearColor> Colors;
    TArray<FProcMeshTangent> Tangents;

    auto AddQuad = [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D,
        const FVector& N, const FVector2D& UA, const FVector2D& UB, const FVector2D& UC, const FVector2D& UD,
        const FVector2D& ModeTier, const FLinearColor& Col)
    {
        const int32 Base = Verts.Num();
        Verts.Add(A); Verts.Add(B); Verts.Add(C); Verts.Add(D);
        Normals.Add(N); Normals.Add(N); Normals.Add(N); Normals.Add(N);
        UV0.Add(UA); UV0.Add(UB); UV0.Add(UC); UV0.Add(UD);
        UV1.Add(ModeTier); UV1.Add(ModeTier); UV1.Add(ModeTier); UV1.Add(ModeTier);
        Colors.Add(Col); Colors.Add(Col); Colors.Add(Col); Colors.Add(Col);
        Tris.Add(Base + 0); Tris.Add(Base + 1); Tris.Add(Base + 2);
        Tris.Add(Base + 0); Tris.Add(Base + 2); Tris.Add(Base + 3);
    };

    auto AddLine = [&](FVector2D Start2D, FVector2D End2D, double SegLenM, double HalfW, double FinH, double HoverM,
        float Tier, const FLinearColor& RibbonCol, const FLinearColor& FinCol)
    {
        const FVector2D Delta = End2D - Start2D;
        const double TotalLen = Delta.Size();
        if (TotalLen < 0.25) return;
        const FVector2D Dir = Delta / TotalLen;
        const FVector2D Side(-Dir.Y, Dir.X);
        const int32 Segs = FMath::Max(1, FMath::CeilToInt(TotalLen / SegLenM));
        const FVector FinN(Side.X, Side.Y, 0.0);
        for (int32 i = 0; i < Segs; ++i)
        {
            const double D0 = TotalLen * (static_cast<double>(i) / Segs);
            const double D1 = TotalLen * (static_cast<double>(i + 1) / Segs);
            const FVector2D P0 = Start2D + Dir * D0;
            const FVector2D P1 = Start2D + Dir * D1;
            const double Z0 = SurfaceZ(P0) + HoverM;
            const double Z1 = SurfaceZ(P1) + HoverM;
            AddQuad(
                FVector((P0 - Side * HalfW).X * Metre, (P0 - Side * HalfW).Y * Metre, Z0 * Metre),
                FVector((P0 + Side * HalfW).X * Metre, (P0 + Side * HalfW).Y * Metre, Z0 * Metre),
                FVector((P1 + Side * HalfW).X * Metre, (P1 + Side * HalfW).Y * Metre, Z1 * Metre),
                FVector((P1 - Side * HalfW).X * Metre, (P1 - Side * HalfW).Y * Metre, Z1 * Metre),
                FVector::UpVector, {D0, 0.0}, {D0, 1.0}, {D1, 1.0}, {D1, 0.0}, {0.0, Tier}, RibbonCol);
            AddQuad(
                FVector(P0.X * Metre, P0.Y * Metre, (Z0 - 0.02) * Metre),
                FVector(P1.X * Metre, P1.Y * Metre, (Z1 - 0.02) * Metre),
                FVector(P1.X * Metre, P1.Y * Metre, (Z1 + FinH) * Metre),
                FVector(P0.X * Metre, P0.Y * Metre, (Z0 + FinH) * Metre),
                FinN, {D0, 0.0}, {D1, 0.0}, {D1, 1.0}, {D0, 1.0}, {1.0, Tier}, FinCol);
        }
    };

    // 1. Highlighted hovered 50m Major Square perimeter + 4 corner holo-pads
    const FLinearColor MajRib(0.24f, 0.98f, 0.94f, 0.68f);
    const FLinearColor MajFin(0.18f, 0.90f, 0.94f, 0.42f);
    const FLinearColor PadCol(0.32f, 1.00f, 0.96f, 0.72f);
    AddLine({MajX0, MajY0}, {MajX1, MajY0}, 2.5, 0.62, 0.88, 0.30, 1.0f, MajRib, MajFin);
    AddLine({MajX1, MajY0}, {MajX1, MajY1}, 2.5, 0.62, 0.88, 0.30, 1.0f, MajRib, MajFin);
    AddLine({MajX1, MajY1}, {MajX0, MajY1}, 2.5, 0.62, 0.88, 0.30, 1.0f, MajRib, MajFin);
    AddLine({MajX0, MajY1}, {MajX0, MajY0}, 2.5, 0.62, 0.88, 0.30, 1.0f, MajRib, MajFin);
    const FVector2D Corners[4] = {{MajX0, MajY0}, {MajX1, MajY0}, {MajX1, MajY1}, {MajX0, MajY1}};
    constexpr double PadHalf = 1.95;
    for (const FVector2D& C : Corners)
    {
        const double Z = SurfaceZ(C) + 0.34;
        AddQuad(
            FVector((C.X - PadHalf) * Metre, (C.Y - PadHalf) * Metre, Z * Metre),
            FVector((C.X + PadHalf) * Metre, (C.Y - PadHalf) * Metre, Z * Metre),
            FVector((C.X + PadHalf) * Metre, (C.Y + PadHalf) * Metre, Z * Metre),
            FVector((C.X - PadHalf) * Metre, (C.Y + PadHalf) * Metre, Z * Metre),
            FVector::UpVector, {0.0, 0.0}, {1.0, 0.0}, {1.0, 1.0}, {0.0, 1.0}, {2.0, 1.0}, PadCol);
    }

    // 2. Subtle local 5m minor grid lines inside ONLY the hovered Major Square
    const FLinearColor SubRib(0.18f, 0.86f, 0.90f, 0.24f);
    const FLinearColor SubFin(0.14f, 0.78f, 0.86f, 0.14f);
    for (int32 k = 1; k < 10; ++k)
    {
        const double X = MajX0 + k * RiverfrontGridMinorSizeM;
        if (X < MajX1 - 0.1) AddLine({X, MajY0}, {X, MajY1}, 5.0, 0.22, 0.28, 0.25, 0.0f, SubRib, SubFin);
        const double Y = MajY0 + k * RiverfrontGridMinorSizeM;
        if (Y < MajY1 - 0.1) AddLine({MajX0, Y}, {MajX1, Y}, 5.0, 0.22, 0.28, 0.25, 0.0f, SubRib, SubFin);
    }

    // 3. Bright highlighted 5m Minor Square directly under the cursor
    const FLinearColor HiMinRib(0.55f, 1.00f, 0.84f, 0.78f);
    const FLinearColor HiMinFin(0.40f, 0.98f, 0.82f, 0.52f);
    AddLine({MinX0, MinY0}, {MinX1, MinY0}, 2.5, 0.36, 0.52, 0.33, 0.0f, HiMinRib, HiMinFin);
    AddLine({MinX1, MinY0}, {MinX1, MinY1}, 2.5, 0.36, 0.52, 0.33, 0.0f, HiMinRib, HiMinFin);
    AddLine({MinX1, MinY1}, {MinX0, MinY1}, 2.5, 0.36, 0.52, 0.33, 0.0f, HiMinRib, HiMinFin);
    AddLine({MinX0, MinY1}, {MinX0, MinY0}, 2.5, 0.36, 0.52, 0.33, 0.0f, HiMinRib, HiMinFin);

    HoloGridHoverMesh->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UV0, UV1, {}, {}, Colors, Tangents, false);
    HoloGridHoverMesh->SetMaterial(0, HoloGridMaterial);
    HoloGridHoverMesh->SetVisibility(true);
}

void ARiverfrontEnvironment::UpdateHoloGridAreaBox(bool bActive, const FBox2D& BoxBounds, bool bArtilleryAmber)
{
    if (!HoloGridBoxMesh)
    {
        return;
    }
    if (!bActive || !HoloGridMaterial || !BoxBounds.bIsValid)
    {
        if (bLastHoloBoxActive)
        {
            HoloGridBoxMesh->SetVisibility(false);
            bLastHoloBoxActive = false;
        }
        return;
    }
    if (bLastHoloBoxActive && bLastHoloBoxAmber == bArtilleryAmber
        && BoxBounds.Min.Equals(LastHoloBoxBounds.Min, 0.05) && BoxBounds.Max.Equals(LastHoloBoxBounds.Max, 0.05))
    {
        return; // Unchanged squared box — zero rebuild cost
    }
    bLastHoloBoxActive = true;
    bLastHoloBoxAmber = bArtilleryAmber;
    LastHoloBoxBounds = BoxBounds;

    TArray<FVector> Verts;
    TArray<int32> Tris;
    TArray<FVector> Normals;
    TArray<FVector2D> UV0;
    TArray<FVector2D> UV1;
    TArray<FLinearColor> Colors;
    TArray<FProcMeshTangent> Tangents;

    auto AddQuad = [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D,
        const FVector& N, const FVector2D& UA, const FVector2D& UB, const FVector2D& UC, const FVector2D& UD,
        const FVector2D& ModeTier, const FLinearColor& Col)
    {
        const int32 Base = Verts.Num();
        Verts.Add(A); Verts.Add(B); Verts.Add(C); Verts.Add(D);
        Normals.Add(N); Normals.Add(N); Normals.Add(N); Normals.Add(N);
        UV0.Add(UA); UV0.Add(UB); UV0.Add(UC); UV0.Add(UD);
        UV1.Add(ModeTier); UV1.Add(ModeTier); UV1.Add(ModeTier); UV1.Add(ModeTier);
        Colors.Add(Col); Colors.Add(Col); Colors.Add(Col); Colors.Add(Col);
        Tris.Add(Base + 0); Tris.Add(Base + 1); Tris.Add(Base + 2);
        Tris.Add(Base + 0); Tris.Add(Base + 2); Tris.Add(Base + 3);
    };

    auto AddLine = [&](FVector2D Start2D, FVector2D End2D, double SegLenM, double HalfW, double FinH, double HoverM,
        float Tier, const FLinearColor& RibbonCol, const FLinearColor& FinCol)
    {
        const FVector2D Delta = End2D - Start2D;
        const double TotalLen = Delta.Size();
        if (TotalLen < 0.25) return;
        const FVector2D Dir = Delta / TotalLen;
        const FVector2D Side(-Dir.Y, Dir.X);
        const int32 Segs = FMath::Max(1, FMath::CeilToInt(TotalLen / SegLenM));
        const FVector FinN(Side.X, Side.Y, 0.0);
        for (int32 i = 0; i < Segs; ++i)
        {
            const double D0 = TotalLen * (static_cast<double>(i) / Segs);
            const double D1 = TotalLen * (static_cast<double>(i + 1) / Segs);
            const FVector2D P0 = Start2D + Dir * D0;
            const FVector2D P1 = Start2D + Dir * D1;
            const double Z0 = SurfaceZ(P0) + HoverM;
            const double Z1 = SurfaceZ(P1) + HoverM;
            AddQuad(
                FVector((P0 - Side * HalfW).X * Metre, (P0 - Side * HalfW).Y * Metre, Z0 * Metre),
                FVector((P0 + Side * HalfW).X * Metre, (P0 + Side * HalfW).Y * Metre, Z0 * Metre),
                FVector((P1 + Side * HalfW).X * Metre, (P1 + Side * HalfW).Y * Metre, Z1 * Metre),
                FVector((P1 - Side * HalfW).X * Metre, (P1 - Side * HalfW).Y * Metre, Z1 * Metre),
                FVector::UpVector, {D0, 0.0}, {D0, 1.0}, {D1, 1.0}, {D1, 0.0}, {0.0, Tier}, RibbonCol);
            AddQuad(
                FVector(P0.X * Metre, P0.Y * Metre, (Z0 - 0.02) * Metre),
                FVector(P1.X * Metre, P1.Y * Metre, (Z1 - 0.02) * Metre),
                FVector(P1.X * Metre, P1.Y * Metre, (Z1 + FinH) * Metre),
                FVector(P0.X * Metre, P0.Y * Metre, (Z0 + FinH) * Metre),
                FinN, {D0, 0.0}, {D1, 0.0}, {D1, 1.0}, {D0, 1.0}, {1.0, Tier}, FinCol);
        }
    };

    // Glowing holographic perimeter + vertical curtain walls + interior 5m grid lines for squared artillery / tactical box
    const FLinearColor BorderRib = bArtilleryAmber ? FLinearColor(1.00f, 0.56f, 0.16f, 0.78f) : FLinearColor(0.28f, 0.96f, 0.88f, 0.74f);
    const FLinearColor BorderFin = bArtilleryAmber ? FLinearColor(1.00f, 0.44f, 0.14f, 0.50f) : FLinearColor(0.20f, 0.90f, 0.86f, 0.44f);
    const FLinearColor SubRib = bArtilleryAmber ? FLinearColor(1.00f, 0.58f, 0.22f, 0.30f) : FLinearColor(0.22f, 0.90f, 0.86f, 0.28f);
    const FLinearColor SubFin = bArtilleryAmber ? FLinearColor(0.98f, 0.46f, 0.16f, 0.18f) : FLinearColor(0.16f, 0.82f, 0.84f, 0.16f);
    const FLinearColor CornerPad = bArtilleryAmber ? FLinearColor(1.00f, 0.72f, 0.26f, 0.78f) : FLinearColor(0.42f, 1.00f, 0.94f, 0.74f);

    const double X0 = BoxBounds.Min.X, X1 = BoxBounds.Max.X;
    const double Y0 = BoxBounds.Min.Y, Y1 = BoxBounds.Max.Y;
    AddLine({X0, Y0}, {X1, Y0}, 2.5, 0.58, 0.98, 0.34, 1.0f, BorderRib, BorderFin);
    AddLine({X1, Y0}, {X1, Y1}, 2.5, 0.58, 0.98, 0.34, 1.0f, BorderRib, BorderFin);
    AddLine({X1, Y1}, {X0, Y1}, 2.5, 0.58, 0.98, 0.34, 1.0f, BorderRib, BorderFin);
    AddLine({X0, Y1}, {X0, Y0}, 2.5, 0.58, 0.98, 0.34, 1.0f, BorderRib, BorderFin);

    // Interior 5m minor grid divisions inside the squared fire box (capped cleanly for huge boxes)
    const double SpanX = X1 - X0, SpanY = Y1 - Y0;
    const double SubStep = (SpanX > 120.0 || SpanY > 120.0) ? 10.0 : RiverfrontGridMinorSizeM;
    for (double X = X0 + SubStep; X < X1 - 0.5; X += SubStep)
    {
        AddLine({X, Y0}, {X, Y1}, 5.0, 0.22, 0.30, 0.28, 0.0f, SubRib, SubFin);
    }
    for (double Y = Y0 + SubStep; Y < Y1 - 0.5; Y += SubStep)
    {
        AddLine({X0, Y}, {X1, Y}, 5.0, 0.22, 0.30, 0.28, 0.0f, SubRib, SubFin);
    }

    const FVector2D Corners[4] = {{X0, Y0}, {X1, Y0}, {X1, Y1}, {X0, Y1}};
    constexpr double PadHalf = 1.65;
    for (const FVector2D& C : Corners)
    {
        const double Z = SurfaceZ(C) + 0.38;
        AddQuad(
            FVector((C.X - PadHalf) * Metre, (C.Y - PadHalf) * Metre, Z * Metre),
            FVector((C.X + PadHalf) * Metre, (C.Y - PadHalf) * Metre, Z * Metre),
            FVector((C.X + PadHalf) * Metre, (C.Y + PadHalf) * Metre, Z * Metre),
            FVector((C.X - PadHalf) * Metre, (C.Y + PadHalf) * Metre, Z * Metre),
            FVector::UpVector, {0.0, 0.0}, {1.0, 0.0}, {1.0, 1.0}, {0.0, 1.0}, {2.0, 1.0}, CornerPad);
    }

    HoloGridBoxMesh->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UV0, UV1, {}, {}, Colors, Tangents, false);
    HoloGridBoxMesh->SetMaterial(0, HoloGridMaterial);
    HoloGridBoxMesh->SetVisibility(true);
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
    BuildHoloTacticalGrid();
    ConfigureAtmosphericFog(FRiverfrontAtmosphericFogConfig::ForBiome(MapKind, SandboxSize));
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

static float VillageRoadCenterY(float X)
{
    return 3.2f * FMath::Sin(X / 34.0f) + 1.4f * FMath::Cos(X / 15.0f) - 0.5f;
}

float ARiverfrontEnvironment::VillageStreamCenterY(float X)
{
    return -26.0f + 7.5f * FMath::Sin(X / 48.0f) + 2.5f * FMath::Cos(X / 21.0f);
}

float ARiverfrontEnvironment::VillageHeight(float X, float Y)
{
    // Shallow rocky wadi/stream running E-W across the southern valley floor
    const double StreamY = VillageStreamCenterY(X);
    const double StreamDist = FMath::Abs(Y - StreamY) - 4.4;
    const double FordWeight = 1.0 - Ease(4.0, 9.5, FMath::Abs(X + 48.0));
    const double StreamDepth = FMath::Lerp(1.08, 1.62, FordWeight);
    const double Land = Ease(-2.2, 3.2, StreamDist);

    // Winding sunken dirt village road (with twin shallow wheel ruts)
    const double RoadY = VillageRoadCenterY(X);
    const double RoadEdgeNoise = FMath::PerlinNoise2D(FVector2D(X * 0.14, Y * 0.14)) * 0.55;
    const double RoadDist = FMath::Abs(Y - RoadY) + RoadEdgeNoise;
    const double RoadMask = (1.0 - Ease(126.0, 140.0, FMath::Abs(X))) * Ease(1.2, 3.2, FMath::Abs(Y - StreamY) - 4.5);
    const double InRoad = 1.0 - Ease(2.6, 3.8, RoadDist);
    const double WheelRuts = (1.0 - Ease(0.25, 0.75, FMath::Abs(FMath::Abs(Y - RoadY) - 1.15))) * 0.06;
    const double RoadDip = RoadMask * (InRoad * 0.10 + WheelRuts);

    // Deep, wide roadside drainage ditches (1.25m deep, ~2.7m flat bottom, ~5.1m top width) following the winding road!
    const double NorthDitchGap = (X > -5.0 && X < 25.0) ? 0.0 : 1.0;
    const double SouthDitchGap = (X > 11.0 && X < 25.0) ? 0.0 : 1.0;
    const double NorthDitch = NorthDitchGap * (1.0 - Ease(1.35, 2.55, FMath::Abs(Y - (RoadY + 6.4))));
    const double SouthDitch = SouthDitchGap * (1.0 - Ease(1.35, 2.55, FMath::Abs(Y - (RoadY - 6.4))));

    // Deep irrigation / aggregation ditches feeding fields & orchards (1.10m deep, ~2.5m bottom)
    const double WestIrrig = (X > -102.0 && X < -52.0) ? (1.0 - Ease(1.25, 2.35, FMath::Abs(Y + 14.5 + 1.2 * FMath::Sin(X * 0.09)))) : 0.0;
    const double EastIrrig = (X > 32.0 && X < 96.0) ? (1.0 - Ease(1.25, 2.35, FMath::Abs(Y + 14.5 + 1.2 * FMath::Cos(X * 0.09)))) : 0.0;
    const double SouthFeeder = (Y > -54.0 && Y < -30.0) ? (1.0 - Ease(1.25, 2.35, FMath::Abs(X - 40.0 - 1.5 * FMath::Sin(Y * 0.11)))) : 0.0;

    // Natural erosion gulleys cutting down from the foothills (1.30m deep)
    const double Gulley1 = (Y > 14.0 && Y < 108.0) ? (1.0 - Ease(1.5, 3.2, FMath::Abs(X + 92.0 - 5.0 * FMath::Sin(Y * 0.07)))) : 0.0;
    const double Gulley2 = (Y > -105.0 && Y < -35.0) ? (1.0 - Ease(1.5, 3.3, FMath::Abs(X + 16.0 + 6.0 * FMath::Cos(Y * 0.06)))) : 0.0;
    const double Gulley3 = (Y > 20.0 && Y < 108.0) ? (1.0 - Ease(1.5, 3.2, FMath::Abs(X - 86.0 + 4.5 * FMath::Sin(Y * 0.08)))) : 0.0;

    const double DitchDip = RoadMask * FMath::Max(NorthDitch, SouthDitch) * 1.25
        + FMath::Max(FMath::Max(WestIrrig, EastIrrig), SouthFeeder) * 1.10
        + FMath::Max(FMath::Max(Gulley1, Gulley2), Gulley3) * 1.30;

    // Subtle natural micro-undulation outside paved roads/pads
    const double MicroRelief = FMath::PerlinNoise2D(FVector2D(X * 0.065, Y * 0.065)) * 0.07;

    // Steep Hindu Kush valley walls rising outside the ~280x220m village floor
    const double RimX = Ease(142.0, 260.0, FMath::Abs(X));
    const double RimY = Ease(112.0, 225.0, FMath::Abs(Y));
    const double ValleyRim = FMath::Max(RimX, RimY);
    const double RidgeNoise = FMath::Max(0.0, FMath::PerlinNoise2D(FVector2D(X * 0.011 + 3.1, Y * 0.011 - 1.7)) + 0.55);
    const double CragNoise = FMath::PerlinNoise2D(FVector2D(X * 0.032, Y * 0.032)) * 5.2;
    const double NorthPeak = 52.0 * FMath::Exp(-FMath::Square((X - 35.0) / 145.0) - FMath::Square((Y - 275.0) / 105.0));
    const double SouthPeak = 46.0 * FMath::Exp(-FMath::Square((X + 55.0) / 150.0) - FMath::Square((Y + 265.0) / 100.0));
    const double EastPeak = 64.0 * FMath::Exp(-FMath::Square((X - 320.0) / 120.0) - FMath::Square((Y - 10.0) / 190.0));
    const double WestPeak = 42.0 * FMath::Exp(-FMath::Square((X + 310.0) / 125.0) - FMath::Square((Y + 20.0) / 180.0));
    const double Mountains = ValleyRim * (30.0 * RidgeNoise + CragNoise + NorthPeak + SouthPeak + EastPeak + WestPeak) * Ease(1.0, 18.0, StreamDist);

    return FMath::Lerp(StreamDepth, Grade + MicroRelief - RoadDip - DitchDip + Mountains, Land);
}

float ARiverfrontEnvironment::VillageHeightWithPits(float X, float Y) const
{
    double Z = VillageHeight(X, Y);
    for (const FVector2D& Pit : FoxholePits)
    {
        const double D = FVector2D::Distance(FVector2D(X, Y), Pit);
        if (D < 3.6)
        {
            // Real excavated pit (-1.05m deep inside R <= 1.45m) + heaped soil berm (+0.38m around R ~= 2.15m)
            const double PitCarve = (1.0 - Ease(1.15, 2.05, D)) * 1.05;
            const double BermBump = FMath::Exp(-FMath::Square((D - 2.25) / 0.65)) * 0.38;
            Z = Z - PitCarve + BermBump;
        }
    }
    return static_cast<float>(Z);
}

float ARiverfrontEnvironment::SurfaceZ(FVector2D Position) const
{
    if (IsNaturalValley() && !LandscapeHeightCache.IsEmpty())
    {
        const double FX = FMath::Clamp(Position.X - LandscapeOriginX, 0.0, static_cast<double>(LandscapeGridSize - 1));
        const double FY = FMath::Clamp(Position.Y - LandscapeOriginY, 0.0, static_cast<double>(LandscapeGridSize - 1));
        const int32 X0 = FMath::FloorToInt(FX);
        const int32 Y0 = FMath::FloorToInt(FY);
        const int32 X1 = FMath::Min(X0 + 1, LandscapeGridSize - 1);
        const int32 Y1 = FMath::Min(Y0 + 1, LandscapeGridSize - 1);
        const float TX = static_cast<float>(FX - X0);
        const float TY = static_cast<float>(FY - Y0);
        const float H00 = LandscapeHeightCache[Y0 * LandscapeGridSize + X0];
        const float H10 = LandscapeHeightCache[Y0 * LandscapeGridSize + X1];
        const float H01 = LandscapeHeightCache[Y1 * LandscapeGridSize + X0];
        const float H11 = LandscapeHeightCache[Y1 * LandscapeGridSize + X1];
        return FMath::Lerp(FMath::Lerp(H00, H10, TX), FMath::Lerp(H01, H11, TX), TY);
    }
    if (IsSandbox())
    {
        return Grade;
    }
    if (IsAfghanVillage())
    {
        const double BridgeStreamY = VillageStreamCenterY(18.0f);
        if (FMath::Abs(Position.X - 18.0) < 3.6 && FMath::Abs(Position.Y - BridgeStreamY) < 7.2)
        {
            return Grade + 0.45f;
        }
        for (const FBox2D& Area : PavedAreas)
        {
            if (Area.IsInside(Position))
            {
                return Grade + 0.04f;
            }
        }
        return VillageHeightWithPits(Position.X, Position.Y);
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
    if (IsSandbox() || IsAfghanVillage() || IsNaturalValley())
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
    for (const auto& H : Houses)
        if (!H.bCollapsed && H.Bounds().ExpandBy(Clearance).IsInside(Position)) return false;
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
    return IsWalkableTerrain(Position);
}

bool ARiverfrontEnvironment::CanTraverse(FVector2D From, FVector2D To, float Clearance) const
{
    if (!CanMoveTo(To, Clearance)) return false;
    // Nodes on either side of a thin wall can both be clear. Sweep the full edge.
    const FBox2D Sweep(From.ComponentMin(To) - FVector2D(Clearance, Clearance),
        From.ComponentMax(To) + FVector2D(Clearance, Clearance));
    auto Blocks = [&](const FBox2D& Bounds)
    {
        if (!Sweep.Intersect(Bounds)) return false;
        const FBox2D Padded = Bounds.ExpandBy(Clearance);
        // A prop may have been placed over the start. Allow an exit through
        // the nearest face, never a shortcut through the far side.
        if (Padded.IsInside(From))
        {
            const FVector2D Depth = (From - Padded.Min).ComponentMin(Padded.Max - From);
            const int32 Axis = Depth.X < Depth.Y ? 0 : 1;
            return (From[Axis] < Padded.GetCenter()[Axis]) ? To[Axis] > Padded.Min[Axis] : To[Axis] < Padded.Max[Axis];
        }
        return RiverfrontSegmentHitsBox(From, To, Padded);
    };
    for (const auto& H : Houses)
        if (!H.bCollapsed && Blocks(H.Bounds())) return false;
    if (Obstacles.ContainsByPredicate(Blocks) || LowCover.ContainsByPredicate(Blocks)) return false;
    if (!IsSandbox())
    {
        const int32 Steps = FMath::CeilToInt(FVector2D::Distance(From, To) / 0.5);
        for (int32 I = 1; I < Steps; ++I)
        {
            if (!IsWalkableTerrain(FMath::Lerp(From, To, double(I) / Steps))) return false;
        }
    }
    return true;
}

bool ARiverfrontEnvironment::IsWalkableTerrain(FVector2D Position) const
{
    if (IsAfghanVillage())
    {
        return SurfaceZ(Position) > 0.55f && FMath::Abs(Position.Y - VillageStreamCenterY(Position.X)) > 2.2
            ? true
            : (FMath::Abs(Position.X - 18.0) < 3.6 && FMath::Abs(Position.Y - VillageStreamCenterY(18.0f)) < 7.2)
                || (FMath::Abs(Position.X + 48.0) < 6.0);
    }
    if (IsNaturalValley())
    {
        return SurfaceZ(Position) > 0.05f;
    }
    return IsSandbox() || SurfaceZ(Position) > 1.15f;
}

bool ARiverfrontEnvironment::HasClearShot(FVector2D Origin, FVector2D Target, double OriginEyeOffsetM, double TargetEyeOffsetM) const
{
    for (const auto& H : Houses)
    {
        if (H.bCollapsed) continue;
        // Squad anchors represent all outward-facing windows. Individual shooters check their own bay.
        const bool bAnchor = FVector2D::DistSquared(Origin,H.Center) < 2.25 || FVector2D::DistSquared(Target,H.Center) < 2.25;
        if (bAnchor && (H.Occupants[2].IsValid() &&
            (H.Occupants[2]->GetGroundPosition().Equals(Origin,.01) || H.Occupants[2]->GetGroundPosition().Equals(Target,.01)))) continue;
        if (bAnchor && (FMath::Max(OriginEyeOffsetM,TargetEyeOffsetM) < 8. ||
            FVector2D::Distance(Origin,Target) > 2.2*FMath::Abs(OriginEyeOffsetM-TargetEyeOffsetM))) continue;
        double T = 1;
        FVector Normal;
        if (H.Trace(FVector(Origin,SurfaceZ(Origin)+OriginEyeOffsetM), FVector(Target,SurfaceZ(Target)+TargetEyeOffsetM), T, Normal)) return false;
    }
    if (!VisibilityBlocks.IsEmpty())
    {
        const FVector A(Origin, SurfaceZ(Origin) + OriginEyeOffsetM);
        const FVector B(Target, SurfaceZ(Target) + TargetEyeOffsetM);
        for (const FBox& Block : VisibilityBlocks)
        {
            if (FMath::LineBoxIntersection(Block, A, B, B - A))
            {
                return false;
            }
        }
    }
    const bool bHighAir = OriginEyeOffsetM > 8.0 || TargetEyeOffsetM > 8.0;
    if (!bHighAir && VisibilityBlocks.IsEmpty() && Obstacles.ContainsByPredicate([Origin, Target](const FBox2D& Bounds)
    {
        return RiverfrontSegmentHitsBox(Origin, Target, Bounds);
    }))
    {
        return false;
    }
    if (!IsSandbox())
    {
        const double Dist = FVector2D::Distance(Origin, Target);
        if (Dist > 6.0)
        {
            const int32 SampleCount = FMath::Clamp(FMath::FloorToInt(Dist / 3.0) - 1, 2, 48);
            TArray<double, TInlineAllocator<48>> Samples;
            Samples.Reserve(SampleCount);
            const double Denom = static_cast<double>(SampleCount + 1);
            for (int32 i = 1; i <= SampleCount; ++i)
            {
                const FVector2D Pt = FMath::Lerp(Origin, Target, static_cast<double>(i) / Denom);
                Samples.Add(static_cast<double>(SurfaceZ(Pt)));
            }
            const double OriginZ = static_cast<double>(SurfaceZ(Origin)) + OriginEyeOffsetM;
            const double TargetZ = static_cast<double>(SurfaceZ(Target)) + TargetEyeOffsetM;
            if (!RiverfrontIsTerrainLineClear(OriginZ, TargetZ, Samples))
            {
                return false;
            }
        }
    }
    return true;
}

FRiverfrontLOSTraceResult ARiverfrontEnvironment::TraceLineOfSight(FVector2D Origin, FVector2D Target,
    double OriginEyeOffsetM, double TargetEyeOffsetM,
    bool bCheckSmoke, bool bCheckBarriers, bool bShooterProne) const
{
    FRiverfrontLOSTraceResult Out;
    const double OriginZ = static_cast<double>(SurfaceZ(Origin)) + OriginEyeOffsetM;
    const double TargetZ = static_cast<double>(SurfaceZ(Target)) + TargetEyeOffsetM;
    const FVector A(Origin.X, Origin.Y, OriginZ);
    const FVector B(Target.X, Target.Y, TargetZ);
    const FVector Delta = B - A;
    Out.BlockWorldCm = B * Metre;

    auto RecordHit = [&](double Frac, const TCHAR* Reason)
    {
        const double Clamped = FMath::Clamp(Frac, 0.0, 1.0);
        if (Out.bClear || Clamped < Out.BlockFrac)
        {
            Out.bClear = false;
            Out.BlockFrac = Clamped;
            Out.BlockWorldCm = FMath::Lerp(A, B, Clamped) * Metre;
            Out.BlockReason = Reason;
        }
    };

    auto SegmentBoxEntry2D = [](FVector2D P0, FVector2D P1, const FBox2D& Box, double& OutT) -> bool
    {
        const FVector2D D = P1 - P0;
        double TMin = 0.0;
        double TMax = 1.0;
        for (int32 Axis = 0; Axis < 2; ++Axis)
        {
            const double OriginA = Axis == 0 ? P0.X : P0.Y;
            const double DirA = Axis == 0 ? D.X : D.Y;
            const double MinA = Axis == 0 ? Box.Min.X : Box.Min.Y;
            const double MaxA = Axis == 0 ? Box.Max.X : Box.Max.Y;
            if (FMath::Abs(DirA) < 1e-8)
            {
                if (OriginA < MinA || OriginA > MaxA) return false;
            }
            else
            {
                double T1 = (MinA - OriginA) / DirA;
                double T2 = (MaxA - OriginA) / DirA;
                if (T1 > T2) Swap(T1, T2);
                TMin = FMath::Max(TMin, T1);
                TMax = FMath::Min(TMax, T2);
                if (TMin > TMax) return false;
            }
        }
        OutT = FMath::Clamp(TMin, 0.0, 1.0);
        return true;
    };

    auto SegmentBoxEntry3D = [](const FVector& P0, const FVector& P1, const FBox& Box, double& OutT) -> bool
    {
        const FVector D = P1 - P0;
        double TMin = 0.0;
        double TMax = 1.0;
        for (int32 Axis = 0; Axis < 3; ++Axis)
        {
            const double OriginA = P0[Axis];
            const double DirA = D[Axis];
            const double MinA = Box.Min[Axis];
            const double MaxA = Box.Max[Axis];
            if (FMath::Abs(DirA) < 1e-8)
            {
                if (OriginA < MinA || OriginA > MaxA) return false;
            }
            else
            {
                double T1 = (MinA - OriginA) / DirA;
                double T2 = (MaxA - OriginA) / DirA;
                if (T1 > T2) Swap(T1, T2);
                TMin = FMath::Max(TMin, T1);
                TMax = FMath::Min(TMax, T2);
                if (TMin > TMax) return false;
            }
        }
        OutT = FMath::Clamp(TMin, 0.0, 1.0);
        return true;
    };

    // 1. Buildings / Houses
    for (const auto& H : Houses)
    {
        if (H.bCollapsed) continue;
        const bool bAnchor = FVector2D::DistSquared(Origin, H.Center) < 2.25 || FVector2D::DistSquared(Target, H.Center) < 2.25;
        if (bAnchor && (H.Occupants[2].IsValid() &&
            (H.Occupants[2]->GetGroundPosition().Equals(Origin, .01) || H.Occupants[2]->GetGroundPosition().Equals(Target, .01)))) continue;
        if (bAnchor && (FMath::Max(OriginEyeOffsetM, TargetEyeOffsetM) < 8.0 ||
            FVector2D::Distance(Origin, Target) > 2.2 * FMath::Abs(OriginEyeOffsetM - TargetEyeOffsetM))) continue;
        double T = 1.0;
        FVector Normal;
        if (H.Trace(A, B, T, Normal))
        {
            RecordHit(T, TEXT("BUILDING"));
        }
    }

    // 2. VisibilityBlocks or Obstacles
    if (!VisibilityBlocks.IsEmpty())
    {
        for (const FBox& Block : VisibilityBlocks)
        {
            double T = 1.0;
            if (SegmentBoxEntry3D(A, B, Block, T))
            {
                RecordHit(T, TEXT("WALL"));
            }
        }
    }
    const bool bHighAir = OriginEyeOffsetM > 8.0 || TargetEyeOffsetM > 8.0;
    if (!bHighAir && VisibilityBlocks.IsEmpty())
    {
        for (const FBox2D& Bounds : Obstacles)
        {
            double T = 1.0;
            if (SegmentBoxEntry2D(Origin, Target, Bounds, T))
            {
                RecordHit(T, TEXT("OBSTACLE"));
            }
        }
    }

    // 3. 3D Terrain ridge / crest
    if (!IsSandbox())
    {
        const double Dist = FVector2D::Distance(Origin, Target);
        if (Dist > 6.0)
        {
            const int32 SampleCount = FMath::Clamp(FMath::FloorToInt(Dist / 3.0) - 1, 2, 48);
            const double Denom = static_cast<double>(SampleCount + 1);
            for (int32 i = 1; i <= SampleCount; ++i)
            {
                const double T = static_cast<double>(i) / Denom;
                const FVector2D Pt = FMath::Lerp(Origin, Target, T);
                const double LineZ = FMath::Lerp(OriginZ, TargetZ, T);
                if (static_cast<double>(SurfaceZ(Pt)) > LineZ + 0.10)
                {
                    // Refine crest crossing between (i - 1) and i
                    double Lo = static_cast<double>(i - 1) / Denom;
                    double Hi = T;
                    for (int32 Iter = 0; Iter < 5; ++Iter)
                    {
                        const double Mid = 0.5 * (Lo + Hi);
                        const FVector2D MPt = FMath::Lerp(Origin, Target, Mid);
                        if (static_cast<double>(SurfaceZ(MPt)) > FMath::Lerp(OriginZ, TargetZ, Mid) + 0.10)
                        {
                            Hi = Mid;
                        }
                        else
                        {
                            Lo = Mid;
                        }
                    }
                    RecordHit(Hi, TEXT("TERRAIN"));
                    break;
                }
            }
        }
    }

    // 4. Smoke screens (visual spotting block)
    if (bCheckSmoke)
    {
        for (const FRiverfrontConcealmentEntry& Entry : ConcealmentEntries)
        {
            double T = 1.0;
            if (Entry.bBlocksLOSThrough && SegmentBoxEntry2D(Origin, Target, Entry.Bounds.ExpandBy(0.45), T))
            {
                RecordHit(T, TEXT("SMOKE"));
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
            double T = 1.0;
            if (SegmentBoxEntry2D(LocalA, LocalB, LocalBox, T))
            {
                RecordHit(T, TEXT("SMOKE"));
            }
        }
    }

    auto RecordPartial = [&](double Frac, const TCHAR* Reason)
    {
        const double Clamped = FMath::Clamp(Frac, 0.0, 1.0);
        if (!Out.bPartialCover || Clamped < Out.PartialFrac)
        {
            Out.bPartialCover = true;
            Out.PartialFrac = Clamped;
            Out.PartialWorldCm = FMath::Lerp(A, B, Clamped) * Metre;
            Out.PartialReason = Reason;
        }
    };

    // 5. Mid-field / immediate cover barriers (mirrors CanSoldierFireAtPoint 3D clearance rules)
    // Enemy's own shootable cover near the target turns YELLOW (partial cover) instead of RED (blocked)!
    if (bCheckBarriers && !bHighAir)
    {
        FRiverfrontBarrierCrossInfo Barrier;
        if (FindBarrierBetween(Origin, Target, Barrier))
        {
            const double SignedFromCenter = FVector2D::DotProduct(Origin - Barrier.Center, Barrier.ThroughNormal);
            const double DistToNearFace = (-SignedFromCenter) - Barrier.HalfThick;
            const double DistToTarget = FVector2D::Distance(Target, Barrier.Center) - Barrier.HalfThick;
            double BarT = 0.0;
            if (!SegmentBoxEntry2D(Origin, Target, Barrier.Bounds.ExpandBy(0.28), BarT))
            {
                const FVector2D Seg = Target - Origin;
                const double LenSq = Seg.SizeSquared();
                BarT = LenSq > 0.01 ? FMath::Clamp(FVector2D::DotProduct(Barrier.Center - Origin, Seg) / LenSq, 0.0, 1.0) : 0.0;
            }
            const double RayZAtBar = FMath::Lerp(OriginZ, TargetZ, BarT);
            const double BarrierTopZ = static_cast<double>(SurfaceZ(Barrier.Center)) + Barrier.HeightM;
            const bool bRayClears3D = (DistToNearFace > 2.8) && (RayZAtBar >= BarrierTopZ - 0.15);
            const bool bEnemyLowCover = (DistToTarget <= 2.8) && (DistToNearFace > 2.8) && (Barrier.HeightM <= 1.55);
            const bool bBlockedHigh = !bRayClears3D && !bEnemyLowCover
                && (Barrier.HeightM > 1.55 || (Barrier.HeightM > 1.35 && DistToNearFace > 1.35));
            const bool bBlockedProne = bShooterProne && DistToNearFace <= 2.8 && Barrier.HeightM > 0.55;
            if (bBlockedHigh || bBlockedProne)
            {
                RecordHit(BarT, TEXT("COVER"));
            }
            else if (bEnemyLowCover)
            {
                RecordPartial(BarT, TEXT("IN COVER"));
            }
        }
    }

    // 6. If line-of-sight is clear (shootable), detect target cover / concealment / shoot-through smoke for YELLOW partial-LOS styling
    if (Out.bClear)
    {
        ERiverfrontCoverType CoverType = ERiverfrontCoverType::JerseyWall;
        float CoverSmall = 1.0f;
        float CoverBlast = 1.0f;
        if (EvaluateCover(Target, Origin, CoverType, CoverSmall, CoverBlast))
        {
            double CoverT = 0.90;
            const double Dist2D = FVector2D::Distance(Origin, Target);
            if (Dist2D > 2.0)
            {
                CoverT = FMath::Clamp((Dist2D - 1.5) / Dist2D, 0.05, 0.96);
            }
            RecordPartial(CoverT, CoverTypeLabel(CoverType));
        }

        ERiverfrontConcealmentType ConcType = ERiverfrontConcealmentType::DenseBrush;
        float DetMult = 1.0f;
        float AimMult = 1.0f;
        if (EvaluateConcealment(Target, ConcType, DetMult, AimMult))
        {
            double ConcT = 0.85;
            for (const FRiverfrontConcealmentEntry& Entry : ConcealmentEntries)
            {
                double T = 1.0;
                if (Entry.Bounds.IsInside(Target) && SegmentBoxEntry2D(Origin, Target, Entry.Bounds, T))
                {
                    ConcT = FMath::Min(ConcT, T);
                }
            }
            RecordPartial(ConcT, ConcealmentTypeLabel(ConcType));
        }

        if (!bCheckSmoke && IsLineBlockedBySmoke(Origin, Target))
        {
            for (const FRiverfrontConcealmentEntry& Entry : ConcealmentEntries)
            {
                double T = 1.0;
                if (Entry.bBlocksLOSThrough && SegmentBoxEntry2D(Origin, Target, Entry.Bounds.ExpandBy(0.45), T))
                {
                    RecordPartial(T, TEXT("SMOKE"));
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
                double T = 1.0;
                if (SegmentBoxEntry2D(LocalA, LocalB, LocalBox, T))
                {
                    RecordPartial(T, TEXT("SMOKE"));
                }
            }
        }
    }

    return Out;
}

const TCHAR* ARiverfrontEnvironment::CoverTypeLabel(ERiverfrontCoverType Type)
{
    switch (Type)
    {
    case ERiverfrontCoverType::AfghanHouse: return TEXT("ADOBE HOUSE");
    case ERiverfrontCoverType::JerseyWall: return TEXT("JERSEY WALL");
    case ERiverfrontCoverType::SandbagEmplacement: return TEXT("SANDBAGS");
    case ERiverfrontCoverType::HescoBastion: return TEXT("HESCO BASTION");
    case ERiverfrontCoverType::RubblePile: return TEXT("RUBBLE");
    case ERiverfrontCoverType::HiluxWreck: return TEXT("HILUX WRECK");
    case ERiverfrontCoverType::T72Wreck: return TEXT("T-72 WRECK");
    case ERiverfrontCoverType::BMP2Wreck: return TEXT("BMP-2 WRECK");
    case ERiverfrontCoverType::Foxhole: return TEXT("FOXHOLE");
    case ERiverfrontCoverType::TreeTrunk: return TEXT("TREE TRUNK");
    case ERiverfrontCoverType::NaturalBoulder: return TEXT("BOULDER");
    case ERiverfrontCoverType::FallenTrunk: return TEXT("FALLEN LOG");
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
    for (const auto& H : Houses)
    {
        if (H.bCollapsed || !H.Bounds().IsInside(DefenderPos) || H.Bounds().IsInside(AttackerPos)) continue;
        const FVector2D D = (AttackerPos-H.Center).GetSafeNormal();
        const FVector2D Wall = H.Center + D*(6.0/FMath::Max(FMath::Abs(D.X),FMath::Abs(D.Y)));
        const int Face = H.SectionAt(FVector(Wall,H.Base+1))/3;
        float Loss = 0;
        for (int Floor : {0,12})
            for (int J=0; J<3; ++J) Loss += FMath::Min(1.f,H.Damage[Floor+Face*3+J]);
        if (H.Occupants[2].IsValid() && DefenderPos.Equals(H.Occupants[2]->GetGroundPosition(),.01))
        {
            float Open = 0;
            for (int J=0; J<3; ++J) Open += FMath::Min(1.f,H.Damage[33+Face*3+J]);
            OutType = ERiverfrontCoverType::AfghanHouse;
            OutSmallArmsMult = FMath::Min(1.f,.30f + .21f*Open + H.Total*.022f);
            OutBlastMult = FMath::Min(1.f,.74f + .08f*Open + H.Total*.02f);
            return true;
        }
        const float Exposure = FMath::Min(1.f, Loss*.15f + H.Total*.04f);
        OutType = ERiverfrontCoverType::AfghanHouse;
        OutSmallArmsMult = .16f + .81f*Exposure;
        OutBlastMult = .30f + .68f*Exposure;
        return true;
    }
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
        if (Entry.DamageStage >= 2)
        {
            continue;
        }
        const bool bIsIndividualNatural = (Entry.Type == ERiverfrontCoverType::TreeTrunk
            || Entry.Type == ERiverfrontCoverType::NaturalBoulder);
        const double NearPad = bIsIndividualNatural ? 2.6 : 3.8;
        const double HitPad = (Entry.Type == ERiverfrontCoverType::TreeTrunk) ? 0.42
            : (Entry.Type == ERiverfrontCoverType::NaturalBoulder ? 0.24 : 0.06);
        const bool bNear = Entry.Bounds.ExpandBy(NearPad).IsInside(DefenderPos);
        const bool bAttackerOutside = !Entry.Bounds.ExpandBy(bIsIndividualNatural ? 0.8 : 1.5).IsInside(AttackerPos);
        if (!bNear || !bAttackerOutside)
        {
            continue;
        }
        const bool bOppositeSide = Entry.bOmnidirectional
            || FVector2D::DotProduct(DefenderPos - Entry.Center, AttackerPos - Entry.Center) < 0.0;
        const bool bProtects = Entry.bOmnidirectional
            || (bOppositeSide && RiverfrontSegmentHitsBox(AttackerPos, DefenderPos, Entry.Bounds.ExpandBy(HitPad)));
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

    // Hard building/compound wall cover when stacked along an exterior wall
    for (const FBox2D& Building : Obstacles)
    {
        if (Building.ExpandBy(3.4).IsInside(DefenderPos) &&
            !Building.ExpandBy(0.4).IsInside(AttackerPos) &&
            RiverfrontSegmentHitsBox(AttackerPos, DefenderPos, Building.ExpandBy(0.05)))
        {
            OutType = ERiverfrontCoverType::JerseyWall;
            OutSmallArmsMult = 0.25f;
            OutBlastMult = 0.45f;
            return true;
        }
    }

    // Terrain depression defilade (deep roadside ditches, irrigation channels & erosion gulleys)
    if (IsAfghanVillage() && FVector2D::DistSquared(DefenderPos, AttackerPos) > 64.0 &&
        VillageHeight(DefenderPos.X, DefenderPos.Y) <= Grade - 0.40f)
    {
        OutType = ERiverfrontCoverType::RubblePile;
        OutSmallArmsMult = 0.40f;
        OutBlastMult = 0.60f;
        return true;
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

bool ARiverfrontEnvironment::IsBlastBlockedByHardCover(FVector2D VictimPos, FVector2D BlastPos, ERiverfrontCoverType& OutType) const
{
    OutType = ERiverfrontCoverType::JerseyWall;
    auto CheckBarrier = [&](const FBox2D& Bounds, const FVector2D& Center, bool bOmni) -> bool
    {
        if (!Bounds.ExpandBy(3.8).IsInside(VictimPos) || Bounds.ExpandBy(0.28).IsInside(BlastPos))
        {
            return false;
        }
        const bool bOppositeSide = bOmni
            || FVector2D::DotProduct(VictimPos - Center, BlastPos - Center) < 0.0;
        return bOppositeSide && RiverfrontSegmentHitsBox(BlastPos, VictimPos, Bounds.ExpandBy(0.06));
    };

    if (!CoverEntries.IsEmpty())
    {
        for (const FRiverfrontCoverEntry& Entry : CoverEntries)
        {
            // Only intact or partially intact standing hard cover (>= 0.85 m) blocks 40 mm shrapnel from the front
            if (Entry.DamageStage >= 2 || Entry.HeightM < 0.85f)
            {
                continue;
            }
            if (CheckBarrier(Entry.Bounds, Entry.Center, Entry.bOmnidirectional))
            {
                OutType = Entry.Type;
                return true;
            }
        }
        return false;
    }

    for (const FBox2D& Barrier : LowCover)
    {
        if (CheckBarrier(Barrier, Barrier.GetCenter(), false))
        {
            OutType = ERiverfrontCoverType::JerseyWall;
            return true;
        }
    }
    return false;
}

FVector2D ARiverfrontEnvironment::SuppressionAxis(FVector2D Center, FVector2D Across) const
{
    for (const auto& Patch : ConcealmentEntries)
    {
        if (Patch.Type != ERiverfrontConcealmentType::WoodlandCopse && Patch.Type != ERiverfrontConcealmentType::DenseBrush) continue;
        if (!Patch.Bounds.ExpandBy(2).IsInside(Center)) continue;
        const FVector2D Size = Patch.Bounds.GetSize();
        if (Size.X > Size.Y * 1.25) return FVector2D(1, 0);
        if (Size.Y > Size.X * 1.25) return FVector2D(0, 1);
        const FVector2D Normal = (Center - Patch.Center).GetSafeNormal();
        return Normal.IsNearlyZero() ? Across : FVector2D(-Normal.Y, Normal.X);
    }
    return FVector2D::ZeroVector;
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

double ARiverfrontEnvironment::VegetationTransmission(FVector2D A, FVector2D B, double EyeA, double EyeB, bool bThermal) const
{
    const FVector2D Delta = B - A;
    const double Length = Delta.Size();
    if (Length < 1) return 1;
    FBox2D Lane(ForceInit);
    Lane += A;
    Lane += B;
    double Depth = 0;
    for (const auto& Patch : ConcealmentEntries)
    {
        if (Patch.bBlocksLOSThrough || !Lane.Intersect(Patch.Bounds)) continue;
        double Enter = 0, Exit = 1;
        for (int Axis = 0; Axis < 2; ++Axis)
        {
            if (FMath::Abs(Delta[Axis]) < UE_SMALL_NUMBER) continue;
            const double T0 = (Patch.Bounds.Min[Axis] - A[Axis]) / Delta[Axis];
            const double T1 = (Patch.Bounds.Max[Axis] - A[Axis]) / Delta[Axis];
            Enter = FMath::Max(Enter, FMath::Min(T0, T1));
            Exit = FMath::Min(Exit, FMath::Max(T0, T1));
        }
        if (Exit <= Enter) continue;
        const bool bTrees = Patch.Type == ERiverfrontConcealmentType::WoodlandCopse;
        const double Mid = (Enter + Exit) * 0.5;
        const double Z = FMath::Lerp(SurfaceZ(A) + EyeA, SurfaceZ(B) + EyeB, Mid);
        if (Z > SurfaceZ(A + Delta * Mid) + (bTrees ? 10 : 2)) continue;
        const double Edge = (Enter == 0 || Exit == 1) ? 1.0 : 0.0;
        const double Density = Patch.DetectionMult >= 0.8f ? 0.015 :
            bTrees ? (bThermal ? 0.055 : 0.14) : (bThermal ? 0.025 : 0.08);
        Depth += FMath::Max(0.0, (Exit - Enter) * Length - Edge) * Density;
        if (Depth > 5) return 0;
    }
    return FMath::Exp(-Depth);
}

bool ARiverfrontEnvironment::IsLineBlockedBySmoke(FVector2D Origin, FVector2D Target) const
{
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

namespace
{
    struct FBarrierFace
    {
        FVector2D Center;
        FVector2D Normal;
        FVector2D Along;
        double Len;
    };

    void GetBoxFaces(const FBox2D& Box, FBarrierFace (&OutFaces)[4])
    {
        const FVector2D C = Box.GetCenter();
        const FVector2D S = Box.GetSize();
        const double HX = S.X * 0.5;
        const double HY = S.Y * 0.5;
        OutFaces[0] = {{C.X - HX, C.Y}, {-1.0, 0.0}, {0.0, 1.0}, S.Y};
        OutFaces[1] = {{C.X + HX, C.Y}, { 1.0, 0.0}, {0.0, 1.0}, S.Y};
        OutFaces[2] = {{C.X, C.Y - HY}, {0.0, -1.0}, {1.0, 0.0}, S.X};
        OutFaces[3] = {{C.X, C.Y + HY}, {0.0,  1.0}, {1.0, 0.0}, S.X};
    }
}

bool ARiverfrontEnvironment::FindCoverWallNear(FVector2D AnchorPos, FVector2D ThreatDir, FBox2D& OutBarrier,
    FVector2D& OutSafeCenter, FVector2D& OutSafeNormal, FVector2D& OutAlongWall, double& OutWallLength) const
{
    const FVector2D Threat = ThreatDir.IsNearlyZero() ? FVector2D(1.0, 0.0) : ThreatDir.GetSafeNormal();
    double BestDistSq = FMath::Square(5.2);
    bool bFound = false;

    for (const FBox2D& Barrier : LowCover)
    {
        FBarrierFace Faces[4];
        GetBoxFaces(Barrier, Faces);
        for (const FBarrierFace& Face : Faces)
        {
            // Admit wide wreck/rubble short ends (T-72 3.55m, BMP-2 3.10m, Hilux 2.05m, Rubble 1.55m, Sandbags 1.40m)
            // while excluding razor-thin Jersey wall (0.78m) and Hesco (1.18m) ends.
            if (Face.Len < 1.35)
            {
                continue;
            }
            if (FVector2D::DotProduct(Face.Normal, Threat) > -0.25)
            {
                continue;
            }
            const double PerpThick = (FMath::Abs(Face.Normal.X) > 0.5) ? Barrier.GetSize().X : Barrier.GetSize().Y;
            const double FaceStandoff = (PerpThick >= 1.50) ? 0.86 : 0.64;
            const FVector2D SafeCenter = Face.Center + Face.Normal * FaceStandoff;
            const double AlongProj = FMath::Clamp(FVector2D::DotProduct(AnchorPos - SafeCenter, Face.Along),
                -Face.Len * 0.5, Face.Len * 0.5);
            const FVector2D Closest = SafeCenter + Face.Along * AlongProj;
            const double DistSq = FVector2D::DistSquared(AnchorPos, Closest);
            if (DistSq < BestDistSq && (CanMoveTo(SafeCenter, 0.22f) || CanMoveTo(Closest, 0.22f)))
            {
                BestDistSq = DistSq;
                OutBarrier = Barrier;
                OutSafeCenter = SafeCenter;
                OutSafeNormal = Face.Normal;
                OutAlongWall = Face.Along;
                OutWallLength = Face.Len;
                bFound = true;
            }
        }
    }
    return bFound;
}

bool ARiverfrontEnvironment::FindAlternateCoverWallNear(FVector2D AnchorPos, FVector2D ThreatDir, FVector2D ExcludeCenter,
    double MaxRadius, FBox2D& OutBarrier, FVector2D& OutSafeCenter, FVector2D& OutSafeNormal,
    FVector2D& OutAlongWall, double& OutWallLength) const
{
    const FVector2D Threat = ThreatDir.IsNearlyZero() ? FVector2D(1.0, 0.0) : ThreatDir.GetSafeNormal();
    double BestDistSq = FMath::Square(MaxRadius);
    const double ExcludeDistSq = FMath::Square(2.6);
    bool bFound = false;

    for (const FBox2D& Barrier : LowCover)
    {
        FBarrierFace Faces[4];
        GetBoxFaces(Barrier, Faces);
        for (const FBarrierFace& Face : Faces)
        {
            if (Face.Len < 1.35)
            {
                continue;
            }
            if (FVector2D::DotProduct(Face.Normal, Threat) > -0.25)
            {
                continue;
            }
            const double PerpThick = (FMath::Abs(Face.Normal.X) > 0.5) ? Barrier.GetSize().X : Barrier.GetSize().Y;
            const double FaceStandoff = (PerpThick >= 1.50) ? 0.86 : 0.64;
            const FVector2D SafeCenter = Face.Center + Face.Normal * FaceStandoff;
            if (FVector2D::DistSquared(SafeCenter, ExcludeCenter) < ExcludeDistSq)
            {
                continue;
            }
            const double AlongProj = FMath::Clamp(FVector2D::DotProduct(AnchorPos - SafeCenter, Face.Along),
                -Face.Len * 0.5, Face.Len * 0.5);
            const FVector2D Closest = SafeCenter + Face.Along * AlongProj;
            const double DistSq = FVector2D::DistSquared(AnchorPos, Closest);
            if (DistSq < BestDistSq && (CanMoveTo(SafeCenter, 0.22f) || CanMoveTo(Closest, 0.22f)))
            {
                BestDistSq = DistSq;
                OutBarrier = Barrier;
                OutSafeCenter = SafeCenter;
                OutSafeNormal = Face.Normal;
                OutAlongWall = Face.Along;
                OutWallLength = Face.Len;
                bFound = true;
            }
        }
    }
    return bFound;
}

bool ARiverfrontEnvironment::FindBuildingWallNear(FVector2D TargetPos, FVector2D ApproachFrom, FBox2D& OutBuilding,
    FVector2D& OutWallNormal, FVector2D& OutAlongWall, FVector2D& OutWallCenter, double& OutWallLength) const
{
    double BestDistSq = FMath::Square(4.5);
    bool bFound = false;

    for (const FBox2D& Building : Obstacles)
    {
        const FVector2D BSize = Building.GetSize();
        if (BSize.X < 2.2 && BSize.Y < 2.2)
        {
            continue;
        }
        // Check all 4 exterior faces of the building/compound wall
        struct FFace { FVector2D Center; FVector2D Normal; FVector2D Along; double Len; };
        const FVector2D C = Building.GetCenter();
        const double HX = BSize.X * 0.5;
        const double HY = BSize.Y * 0.5;
        const FFace Faces[4] = {
            {{C.X - HX, C.Y}, {-1.0, 0.0}, {0.0, 1.0}, BSize.Y},
            {{C.X + HX, C.Y}, { 1.0, 0.0}, {0.0, 1.0}, BSize.Y},
            {{C.X, C.Y - HY}, {0.0, -1.0}, {1.0, 0.0}, BSize.X},
            {{C.X, C.Y + HY}, {0.0,  1.0}, {1.0, 0.0}, BSize.X},
        };
        for (const FFace& Face : Faces)
        {
            if (Face.Len < 2.6)
            {
                continue;
            }
            const double AlongProj = FMath::Clamp(FVector2D::DotProduct(TargetPos - Face.Center, Face.Along),
                -Face.Len * 0.5, Face.Len * 0.5);
            const FVector2D ClosestOnFace = Face.Center + Face.Along * AlongProj;
            const FVector2D StackSpot = ClosestOnFace + Face.Normal * 1.08;
            const double DistSq = FVector2D::DistSquared(TargetPos, ClosestOnFace);
            // Prefer the face on the side the player clicked / approached from
            const double SideDot = FVector2D::DotProduct(TargetPos - Face.Center, Face.Normal);
            const double ApproachDot = FVector2D::DotProduct(ApproachFrom - Face.Center, Face.Normal);
            if (DistSq < BestDistSq && (SideDot > -0.6 || ApproachDot > 0.0) && CanMoveTo(StackSpot, 0.22f))
            {
                BestDistSq = DistSq;
                OutBuilding = Building;
                OutWallNormal = Face.Normal;
                OutAlongWall = Face.Along;
                OutWallCenter = Face.Center + Face.Normal * 1.08;
                OutWallLength = Face.Len;
                bFound = true;
            }
        }
    }
    return bFound;
}

bool ARiverfrontEnvironment::FindHoverCoverNear(FVector2D CursorPos, FVector2D PreferredThreatDir, FVector2D ApproachFrom,
    FVector2D& OutCoverCenter, FVector2D& OutAlongWall, FVector2D& OutSafeNormal,
    double& OutWallLength, ERiverfrontHoverCoverKind& OutKind) const
{
    OutKind = ERiverfrontHoverCoverKind::None;
    const FVector2D NormThreat = PreferredThreatDir.IsNearlyZero() ? FVector2D::ZeroVector : PreferredThreatDir.GetSafeNormal();

    double BestScore = TNumericLimits<double>::Max();
    double BestRawDist = TNumericLimits<double>::Max();
    bool bFound = false;

    // Candidate 1: All 4 usable faces (long sides & short ends >= 1.35m) of every LowCover barrier/wreck/rubble
    for (const FBox2D& Barrier : LowCover)
    {
        FBarrierFace Faces[4];
        GetBoxFaces(Barrier, Faces);
        for (const FBarrierFace& Face : Faces)
        {
            if (Face.Len < 1.35)
            {
                continue;
            }
            const double SideDot = FVector2D::DotProduct(CursorPos - Face.Center, Face.Normal);
            if (SideDot <= -0.45)
            {
                continue;
            }
            const double AlongProj = FMath::Clamp(FVector2D::DotProduct(CursorPos - Face.Center, Face.Along),
                -Face.Len * 0.5, Face.Len * 0.5);
            const FVector2D ClosestOnFace = Face.Center + Face.Along * AlongProj;
            const double RawDist = FVector2D::Distance(CursorPos, ClosestOnFace);
            if (RawDist > 3.8)
            {
                continue;
            }
            const double PerpThick = (FMath::Abs(Face.Normal.X) > 0.5) ? Barrier.GetSize().X : Barrier.GetSize().Y;
            const double FaceStandoff = (PerpThick >= 1.50) ? 0.86 : 0.64;
            const FVector2D SafeCenter = Face.Center + Face.Normal * FaceStandoff;
            const FVector2D SafeClosest = ClosestOnFace + Face.Normal * FaceStandoff;
            if (!CanMoveTo(SafeCenter, 0.20f) && !CanMoveTo(SafeClosest, 0.20f))
            {
                continue;
            }
            const double ThreatBonus = (!NormThreat.IsNearlyZero() && FVector2D::DotProduct(Face.Normal, NormThreat) < -0.25) ? 0.35 : 0.0;
            const double Score = RawDist - ThreatBonus;
            if (Score < BestScore)
            {
                BestScore = Score;
                BestRawDist = RawDist;
                OutCoverCenter = SafeCenter;
                OutAlongWall = Face.Along;
                OutSafeNormal = Face.Normal;
                OutWallLength = Face.Len;
                OutKind = ERiverfrontHoverCoverKind::LowCover;
                bFound = true;
            }
        }
    }

    // Candidate 2: Building exterior wall stack
    {
        FBox2D Building;
        FVector2D BNormal, BAlong, BCenter;
        double BLen = 0.0;
        if (FindBuildingWallNear(CursorPos, ApproachFrom, Building, BNormal, BAlong, BCenter, BLen))
        {
            const double AlongProj = FMath::Clamp(FVector2D::DotProduct(CursorPos - BCenter, BAlong), -BLen * 0.5, BLen * 0.5);
            const double BDist = FVector2D::Distance(CursorPos, BCenter + BAlong * AlongProj);
            if (!bFound || BDist + 0.15 < BestRawDist)
            {
                BestRawDist = BDist;
                OutCoverCenter = BCenter;
                OutAlongWall = BAlong;
                OutSafeNormal = BNormal;
                OutWallLength = BLen;
                OutKind = ERiverfrontHoverCoverKind::BuildingWall;
                bFound = true;
            }
        }
    }

    // If a solid LowCover wreck/rubble/wall or Building wall is right under the cursor (<= 2.6m), prefer it.
    if (bFound && BestRawDist <= 2.6)
    {
        return true;
    }

    // Candidate 3: TreeTrunk treeline/grove or NaturalBoulder cover
    const FRiverfrontCoverEntry* Anchor = nullptr;
    double BestNatDistSq = FMath::Square(4.2);
    for (const FRiverfrontCoverEntry& Entry : CoverEntries)
    {
        if (Entry.DamageStage >= 2)
        {
            continue;
        }
        if (Entry.Type != ERiverfrontCoverType::TreeTrunk && Entry.Type != ERiverfrontCoverType::NaturalBoulder)
        {
            continue;
        }
        const double DistSq = FVector2D::DistSquared(CursorPos, Entry.Center);
        if (DistSq < BestNatDistSq)
        {
            BestNatDistSq = DistSq;
            Anchor = &Entry;
        }
    }

    if (Anchor)
    {
        const double AnchorDist = FMath::Sqrt(BestNatDistSq);
        if (!bFound || AnchorDist + 0.25 < BestRawDist)
        {
            const bool bIsTree = (Anchor->Type == ERiverfrontCoverType::TreeTrunk);
            FVector2D SafeNormal = FVector2D::ZeroVector;
            if (!NormThreat.IsNearlyZero() && FVector2D::DotProduct(CursorPos - Anchor->Center, NormThreat) < 0.45)
            {
                SafeNormal = -NormThreat;
            }
            else
            {
                const FVector2D FromCursor = CursorPos - Anchor->Center;
                const FVector2D FromApproach = ApproachFrom - Anchor->Center;
                SafeNormal = (FromCursor.SizeSquared() > FMath::Square(0.05)) ? FromCursor.GetSafeNormal()
                    : (!FromApproach.IsNearlyZero() ? FromApproach.GetSafeNormal() : FVector2D(-1.0, 0.0));
            }
            const FVector2D Along(-SafeNormal.Y, SafeNormal.X);
            const double AnchorHalfR = FMath::Max(Anchor->Size.X, Anchor->Size.Y) * 0.5;

            double MinAlong = 0.0;
            double MaxAlong = 0.0;
            double MaxSafeOffset = 0.0;
            for (const FRiverfrontCoverEntry& Other : CoverEntries)
            {
                if (Other.DamageStage >= 2 || Other.Type != Anchor->Type)
                {
                    continue;
                }
                const FVector2D Delta = Other.Center - Anchor->Center;
                const double ProjAlong = FVector2D::DotProduct(Delta, Along);
                const double ProjNormal = FVector2D::DotProduct(Delta, SafeNormal);
                if (FMath::Abs(ProjAlong) <= 5.2 && FMath::Abs(ProjNormal) <= 2.4)
                {
                    MinAlong = FMath::Min(MinAlong, ProjAlong);
                    MaxAlong = FMath::Max(MaxAlong, ProjAlong);
                    MaxSafeOffset = FMath::Max(MaxSafeOffset, ProjNormal);
                }
            }

            const double Span = FMath::Clamp((MaxAlong - MinAlong) + 1.5, bIsTree ? 1.8 : 1.5, 8.5);
            const double MidAlong = FMath::Clamp((MinAlong + MaxAlong) * 0.5,
                FVector2D::DotProduct(CursorPos - Anchor->Center, Along) - 2.4,
                FVector2D::DotProduct(CursorPos - Anchor->Center, Along) + 2.4);
            const double StandOff = AnchorHalfR + (bIsTree ? 0.56 : 0.85);
            FVector2D CoverCenter = Anchor->Center + Along * MidAlong + SafeNormal * (MaxSafeOffset + StandOff);
            if (!CanMoveTo(CoverCenter, 0.20f))
            {
                const FVector2D FallbackCenter = Anchor->Center + SafeNormal * StandOff;
                if (!CanMoveTo(FallbackCenter, 0.20f))
                {
                    return bFound;
                }
                CoverCenter = FallbackCenter;
            }
            OutCoverCenter = CoverCenter;
            OutAlongWall = Along;
            OutSafeNormal = SafeNormal;
            OutWallLength = Span;
            OutKind = bIsTree ? ERiverfrontHoverCoverKind::TreeLine : ERiverfrontHoverCoverKind::Rock;
            return true;
        }
    }

    return bFound;
}

bool ARiverfrontEnvironment::AddFoxhole(FVector2D Center, FVector2D FacingDir)
{
    if (!CanMoveTo(Center, 0.75f))
    {
        return false;
    }
    for (const FRiverfrontCoverEntry& Existing : CoverEntries)
    {
        if (FVector2D::DistSquared(Existing.Center, Center) < FMath::Square(2.4))
        {
            return false;
        }
    }
    FRiverfrontCoverEntry Entry;
    Entry.Center = Center;
    const FVector2D Dir = FacingDir.IsNearlyZero() ? FVector2D(1.0, 0.0) : FacingDir.GetSafeNormal();
    Entry.bNorthSouth = FMath::Abs(Dir.X) >= FMath::Abs(Dir.Y);
    Entry.FacingSign = Entry.bNorthSouth ? (Dir.X >= 0.0 ? 1 : -1) : (Dir.Y >= 0.0 ? 1 : -1);
    Entry.Type = ERiverfrontCoverType::Foxhole;
    Entry.Size = FVector2D(3.8, 3.8);
    Entry.SmallArmsMult = 0.30f;
    Entry.BlastMult = 0.45f;
    Entry.bOmnidirectional = true;
    Entry.HeightM = 1.05f;
    Entry.MaxHitPoints = 180;
    Entry.HitPoints = Entry.MaxHitPoints;
    Entry.Bounds = FBox2D(Center - Entry.Size * 0.5, Center + Entry.Size * 0.5);
    CoverEntries.Add(Entry);
    FoxholePits.Add(Center);
    if (IsAfghanVillage())
    {
        BuildAfghanVillageTerrain();
    }
    EmitCoverEntryVisuals(Entry);
    FlushSandboxPropBatches();
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FOXHOLE_DUG x=%.1f y=%.1f"), Center.X, Center.Y);
    return true;
}

bool ARiverfrontEnvironment::FindBoundCover(FVector2D Lane, FVector2D Forward, FVector2D Threat,
    double Shortfall, double Extension, FVector2D& OutAnchor, double& OutOffset) const
{
    const FVector2D Right(-Forward.Y, Forward.X);
    double BestScore = TNumericLimits<double>::Max();
    for (const auto& Entry : CoverEntries)
    {
        if (Entry.DamageStage >= 2 || !Entry.Bounds.ExpandBy(Extension + 6).IsInside(Lane)) continue;
        FBarrierFace Faces[4];
        GetBoxFaces(Entry.Bounds, Faces);
        for (const auto& Face : Faces)
        {
            if (FVector2D::DotProduct(Face.Normal, (Threat - Face.Center).GetSafeNormal()) > -0.5) continue;
            const double Span = FMath::Max(0.0, Face.Len * 0.5 - 0.6);
            const double Along = FMath::Clamp(FVector2D::DotProduct(Lane - Face.Center, Face.Along), -Span, Span);
            const FVector2D Anchor = Face.Center + Face.Along * Along + Face.Normal * 0.72;
            const double Offset = FVector2D::DotProduct(Anchor - Lane, Forward);
            const double Lateral = FMath::Abs(FVector2D::DotProduct(Anchor - Lane, Right));
            if (Offset < -Shortfall || Offset > Extension || Lateral > 4.5) continue;

            // Favor room for several soldiers and a little extra distance over stopping short.
            const double Score = Lateral + (Offset < 0 ? -Offset * 1.5 : Offset)
                + FMath::Max(0.0, 4.0 - Face.Len);
            if (Score >= BestScore || !CanMoveTo(Anchor, 0.35f) || !IsInDirectionalCover(Anchor, Threat)) continue;
            BestScore = Score;
            OutAnchor = Anchor;
            OutOffset = Offset;
        }
    }
    return BestScore < TNumericLimits<double>::Max();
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

bool ARiverfrontEnvironment::IsPointInsideElevatedWreck(FVector2D Pos, double& OutDeckHeightM) const
{
    for (const FRiverfrontCoverEntry& Entry : CoverEntries)
    {
        double DeckTopOffset = 0.0;
        if (Entry.Type == ERiverfrontCoverType::T72Wreck)
        {
            DeckTopOffset = 1.35;
        }
        else if (Entry.Type == ERiverfrontCoverType::BMP2Wreck)
        {
            DeckTopOffset = 1.43;
        }
        else
        {
            continue;
        }
        if (Entry.Bounds.ExpandBy(0.55).IsInside(Pos))
        {
            const double BaseCenterZ = IsNaturalValley() ? double(SurfaceZ(Entry.Center)) : Grade;
            OutDeckHeightM = (BaseCenterZ + DeckTopOffset) - double(SurfaceZ(Pos));
            return true;
        }
    }
    return false;
}

bool ARiverfrontEnvironment::GetElevatedWreckDeckWorldZ(FVector2D Pos, double& OutDeckWorldZ) const
{
    for (const FRiverfrontCoverEntry& Entry : CoverEntries)
    {
        double DeckTopOffset = 0.0;
        if (Entry.Type == ERiverfrontCoverType::T72Wreck)
        {
            DeckTopOffset = 1.35;
        }
        else if (Entry.Type == ERiverfrontCoverType::BMP2Wreck)
        {
            DeckTopOffset = 1.43;
        }
        else
        {
            continue;
        }
        if (Entry.Bounds.ExpandBy(0.55).IsInside(Pos))
        {
            const double BaseCenterZ = IsNaturalValley() ? double(SurfaceZ(Entry.Center)) : Grade;
            OutDeckWorldZ = BaseCenterZ + DeckTopOffset;
            return true;
        }
    }
    return false;
}

void ARiverfrontEnvironment::FindLocalAnglePositions(FVector2D AnchorPos, FVector2D ThreatPos,
    const TArray<FVector2D>& Occupied, TArray<FRiverfrontAngleCandidate>& OutCandidates, double SearchRadius) const
{
    OutCandidates.Reset();
    const FVector2D ToThreat = (ThreatPos - AnchorPos).GetSafeNormal();
    if (ToThreat.IsNearlyZero())
    {
        return;
    }
    const FVector2D Right(-ToThreat.Y, ToThreat.X);

    auto IsFree = [&](FVector2D Spot) -> bool
    {
        for (const FVector2D& Occ : Occupied)
        {
            if (FVector2D::DistSquared(Spot, Occ) < FMath::Square(0.88))
            {
                return false;
            }
        }
        for (const FRiverfrontAngleCandidate& Existing : OutCandidates)
        {
            if (FVector2D::DistSquared(Spot, Existing.Position) < FMath::Square(0.88))
            {
                return false;
            }
        }
        return true;
    };

    const FRiverfrontCoverEntry* NearestCover = nullptr;
    double NearestCoverDistSq = FMath::Square(6.5);

    // Category A: Elevated armored wreck rear engine-deck turret-cheek perch (at most 1 per wreck, T-72/BMP-2 only)
    for (const FRiverfrontCoverEntry& Entry : CoverEntries)
    {
        const double DistSq = FVector2D::DistSquared(Entry.Center, AnchorPos);
        if (DistSq < NearestCoverDistSq && Entry.Type != ERiverfrontCoverType::Foxhole)
        {
            NearestCoverDistSq = DistSq;
            NearestCover = &Entry;
        }

        double DeckTopOffset = 0.0;
        double PerchLatMag = 0.56;
        double PerchRearY = 1.92;
        double EdgeRearY = 2.92;
        double MountRearY = 4.05;
        if (Entry.Type == ERiverfrontCoverType::T72Wreck)
        {
            // Measured from SM_Wreck_T72 after HullShift (0,-1.05,0): louver slats top at +1.335m, turret bustle ends at +1.25m, rear hull lip at +3.16m
            DeckTopOffset = 1.35;
            PerchLatMag = 0.44;
            PerchRearY = 1.66;
            EdgeRearY = 2.98;
            MountRearY = 4.20;
        }
        else if (Entry.Type == ERiverfrontCoverType::BMP2Wreck)
        {
            // Measured from SM_Wreck_BMP2: rear troop roof top +1.38m (hatches +1.425m), turret ends rear at ~+1.1m, rear doors at +3.30m
            DeckTopOffset = 1.43;
            PerchLatMag = 0.45;
            PerchRearY = 1.88;
            EdgeRearY = 2.86;
            MountRearY = 4.05;
        }
        else
        {
            continue;
        }
        if (DistSq > FMath::Square(7.5))
        {
            continue;
        }

        const double BaseYaw = Entry.bNorthSouth ? 0.0 : 90.0;
        const FQuat BaseQ(FRotator(0.0, BaseYaw, 0.0));
        const double BaseCenterZ = IsNaturalValley() ? double(SurfaceZ(Entry.Center)) : Grade;
        auto WreckLocalToWorld2D = [&](double LX, double LY) -> FVector2D
        {
            const FVector W = BaseQ.RotateVector(FVector(LX, LY, 0.0));
            return Entry.Center + FVector2D(W.X, W.Y);
        };

        // In glTF/UE space after HullShift: local -Y is hull bow/front, local +Y is rear engine deck
        const FVector2D HullFwd = FVector2D(BaseQ.RotateVector(FVector(0.0, -1.0, 0.0))).GetSafeNormal();
        const FVector2D HullRight = FVector2D(BaseQ.RotateVector(FVector(1.0, 0.0, 0.0))).GetSafeNormal();

        // Only mount the rear engine deck when the turret dome sits between the perched soldier and the threat!
        const double ThreatVsHull = FVector2D::DotProduct(ToThreat, HullFwd);
        if (ThreatVsHull < -0.15)
        {
            continue;
        }

        const double TurretLeanSign = (FVector2D::DotProduct(ToThreat, HullRight) >= 0.0) ? 1.0 : -1.0;
        const FVector2D PerchPos = WreckLocalToWorld2D(TurretLeanSign * PerchLatMag, PerchRearY);
        const FVector2D EdgeDeckPos = WreckLocalToWorld2D(TurretLeanSign * (PerchLatMag + 0.42), EdgeRearY);
        if (!PlayableBounds.IsInside(PerchPos) || !IsFree(PerchPos))
        {
            continue;
        }

        // Mount/dismount from the CLEAR outer rear-corner flank with maximum separation from ALL occupied squadmates!
        // Guarantee the climber's entire mantle/drop silhouette and landing ground are unobstructed.
        FVector2D MountGroundPos = FVector2D::ZeroVector;
        bool bFoundMount = false;
        double BestClearanceSq = -1.0;
        const double MountLXChoices[] = {TurretLeanSign * 2.45, TurretLeanSign * 2.10, -TurretLeanSign * 2.10, TurretLeanSign * 1.35};
        const double MountLYChoices[] = {3.85, 4.45, 5.15};
        for (double LY : MountLYChoices)
        {
            for (double LX : MountLXChoices)
            {
                const FVector2D CandMount = WreckLocalToWorld2D(LX, LY);
                if (!CanMoveTo(CandMount, 0.22f))
                {
                    continue;
                }
                double MinOccSq = 1e9;
                for (const FVector2D& Occ : Occupied)
                {
                    MinOccSq = FMath::Min(MinOccSq, FVector2D::DistSquared(CandMount, Occ));
                }
                // Strongly prefer a spot >= 1.25m clear of every squadmate on the closest rear-corner lane
                if (MinOccSq >= FMath::Square(1.25))
                {
                    MountGroundPos = CandMount;
                    bFoundMount = true;
                    BestClearanceSq = MinOccSq;
                    break;
                }
                if (MinOccSq > BestClearanceSq)
                {
                    BestClearanceSq = MinOccSq;
                    MountGroundPos = CandMount;
                    bFoundMount = true;
                }
            }
            if (bFoundMount && BestClearanceSq >= FMath::Square(1.25))
            {
                break;
            }
        }
        if (!bFoundMount)
        {
            continue;
        }

        const double DeckWorldZ = BaseCenterZ + DeckTopOffset;
        FRiverfrontAngleCandidate Cand;
        Cand.Position = PerchPos;
        Cand.FacingDir = (ThreatPos - PerchPos).GetSafeNormal();
        Cand.MountGroundPos = MountGroundPos;
        Cand.EdgeDeckPos = EdgeDeckPos;
        Cand.HullFwdDir = HullFwd;
        Cand.DeckWorldZ = DeckWorldZ;
        Cand.TurretLeanSign = TurretLeanSign;
        Cand.ElevationM = FMath::Max(0.25, DeckWorldZ - double(SurfaceZ(PerchPos)));
        Cand.bElevatedWreck = true;
        Cand.Score = 92.0 + (Entry.Type == ERiverfrontCoverType::T72Wreck ? 6.0 : 2.0);
        OutCandidates.Add(Cand);
    }

    // Category B: Cover side-edge pieing strictly in threat-aligned orthogonal basis (ZERO front-of-cover exposure!)
    if (NearestCover)
    {
        const FVector2D HalfSz = NearestCover->Bounds.GetSize() * 0.5;
        const double HalfDepth = FMath::Abs(ToThreat.X) * HalfSz.X + FMath::Abs(ToThreat.Y) * HalfSz.Y;
        const double HalfWidth = FMath::Abs(Right.X) * HalfSz.X + FMath::Abs(Right.Y) * HalfSz.Y;
        const double CoverToThreatSq = FVector2D::DistSquared(NearestCover->Center, ThreatPos);
        for (double SideSign : {-1.0, 1.0})
        {
            bool bAddedSide = false;
            for (double DepthFrac : {-0.45, -0.25, -0.72})
            {
                for (double LatPad : {0.58, 0.92})
                {
                    const FVector2D Spot = NearestCover->Center
                        + Right * (SideSign * (HalfWidth + LatPad))
                        + ToThreat * (DepthFrac * HalfDepth);
                    // Hard geometric invariant: NEVER step ahead of cover midpoint or closer to threat than cover center!
                    if (FVector2D::DotProduct(Spot - NearestCover->Center, ToThreat) > 0.0)
                    {
                        continue;
                    }
                    if (FVector2D::DistSquared(Spot, ThreatPos) < CoverToThreatSq)
                    {
                        continue;
                    }
                    if (!CanMoveTo(Spot, 0.26f) || !IsFree(Spot))
                    {
                        continue;
                    }
                    if (!HasClearShot(Spot, ThreatPos))
                    {
                        continue;
                    }
                    FRiverfrontAngleCandidate Cand;
                    Cand.Position = Spot;
                    Cand.FacingDir = (ThreatPos - Spot).GetSafeNormal();
                    Cand.ElevationM = 0.0;
                    Cand.bElevatedWreck = false;
                    Cand.Score = 54.0 + (DepthFrac * -4.0);
                    OutCandidates.Add(Cand);
                    bAddedSide = true;
                    break;
                }
                if (bAddedSide)
                {
                    break;
                }
            }
        }
    }

    // Category C: Adjacent micro-cover peel (trees, boulders, fallen logs on the flanks)
    const FVector2D BaseDir = (AnchorPos - ThreatPos).GetSafeNormal();
    for (const FRiverfrontCoverEntry& Entry : CoverEntries)
    {
        if (Entry.Type == ERiverfrontCoverType::Foxhole)
        {
            continue;
        }
        const double DistFromAnchor = FVector2D::Distance(Entry.Center, AnchorPos);
        if (DistFromAnchor < 2.2 || DistFromAnchor > SearchRadius || Entry.DamageStage >= 2)
        {
            continue;
        }
        const double DistToThreat = FVector2D::Distance(Entry.Center, ThreatPos);
        if (DistToThreat < 6.0)
        {
            continue;
        }
        const bool bNaturalFlank = (Entry.Type == ERiverfrontCoverType::TreeTrunk
            || Entry.Type == ERiverfrontCoverType::NaturalBoulder
            || Entry.Type == ERiverfrontCoverType::FallenTrunk);
        const FVector2D AwayFromThreat = (Entry.Center - ThreatPos).GetSafeNormal();
        const double HalfR = FVector2D::DotProduct(Entry.Bounds.GetSize(), AwayFromThreat.GetAbs()) * 0.5;
        const FVector2D EntryRight(-AwayFromThreat.Y, AwayFromThreat.X);

        FVector2D ChosenSpot = FVector2D::ZeroVector;
        bool bFoundSpot = false;
        for (double LatOff : {0.0, 0.48, -0.48, 1.45, -1.45, 2.65, -2.65})
        {
            const FVector2D Spot = Entry.Center + AwayFromThreat * FMath::Max(0.84, HalfR + 0.50) + EntryRight * LatOff;
            // Strict zero-front-exposure rule: NEVER place a SeekAngles flanker ahead of the primary cover mid-line!
            if (NearestCover && FVector2D::DotProduct(Spot - NearestCover->Center, ToThreat) > -0.35)
            {
                continue;
            }
            if (!bNaturalFlank && FVector2D::DotProduct(Spot - AnchorPos, ToThreat) > 2.5)
            {
                continue;
            }
            if (bNaturalFlank && FVector2D::DotProduct(Spot - AnchorPos, ToThreat) > 6.5)
            {
                continue;
            }
            if (!CanMoveTo(Spot, 0.24f) || !IsFree(Spot))
            {
                continue;
            }
            if (!HasClearShot(Spot, ThreatPos) || (SearchRadius > 13.5 && !IsInDirectionalCover(Spot, ThreatPos)))
            {
                continue;
            }
            ChosenSpot = Spot;
            bFoundSpot = true;
            break;
        }
        if (!bFoundSpot)
        {
            continue;
        }
        const double AngleCos = FMath::Clamp(FVector2D::DotProduct(BaseDir, AwayFromThreat), -1.0, 1.0);
        const double AngleDeg = FMath::RadiansToDegrees(FMath::Acos(AngleCos));
        FRiverfrontAngleCandidate Cand;
        Cand.Position = ChosenSpot;
        Cand.FacingDir = -AwayFromThreat;
        Cand.ElevationM = 0.0;
        Cand.bElevatedWreck = false;
        // Prefer a fresh firing lane before filling the edges of an occupied rock or wall.
        const bool bShared = Occupied.ContainsByPredicate([&](const FVector2D& Pos)
        {
            return FVector2D::DistSquared(ChosenSpot, Pos) < FMath::Square(3.0);
        });
        Cand.Score = 44.0 + AngleDeg * 0.90 - DistFromAnchor * 1.4 - (bShared ? 28.0 : 0.0);
        if (bNaturalFlank)
        {
            Cand.Score += 18.0;
        }
        OutCandidates.Add(Cand);
    }

    OutCandidates.Sort([](const FRiverfrontAngleCandidate& A, const FRiverfrontAngleCandidate& B)
    {
        return A.Score > B.Score;
    });
}

bool ARiverfrontEnvironment::FindFlankCoverPosition(FVector2D SquadPos, FVector2D ThreatPos,
    FVector2D& OutFlankPos, FVector2D& OutFacingDir, FVector2D& OutSmokePoint, bool& OutNeedsSmoke) const
{
    const FVector2D BaseDir = (SquadPos - ThreatPos).GetSafeNormal();
    if (BaseDir.IsNearlyZero())
    {
        return false;
    }

    ERiverfrontCoverType UnusedType = ERiverfrontCoverType::JerseyWall;
    float BaseEnemyCoverSmall = 1.0f;
    float UnusedBlast = 1.0f;
    if (!EvaluateCover(ThreatPos, SquadPos, UnusedType, BaseEnemyCoverSmall, UnusedBlast))
    {
        BaseEnemyCoverSmall = 1.0f;
    }

    struct FScoredFlank
    {
        FVector2D Pos;
        FVector2D Face;
        double Score;
    };
    TArray<FScoredFlank> Scored;

    for (const FRiverfrontCoverEntry& Entry : CoverEntries)
    {
        const bool bHardCover = (Entry.Type == ERiverfrontCoverType::RubblePile
            || Entry.Type == ERiverfrontCoverType::JerseyWall
            || Entry.Type == ERiverfrontCoverType::SandbagEmplacement
            || Entry.Type == ERiverfrontCoverType::HescoBastion
            || Entry.Type == ERiverfrontCoverType::HiluxWreck
            || Entry.Type == ERiverfrontCoverType::T72Wreck
            || Entry.Type == ERiverfrontCoverType::BMP2Wreck);
        const bool bNatural = (Entry.Type == ERiverfrontCoverType::NaturalBoulder
            || Entry.Type == ERiverfrontCoverType::TreeTrunk);
        if (!bHardCover && !bNatural)
        {
            continue;
        }

        const double DistFromSquad = FVector2D::Distance(Entry.Center, SquadPos);
        if (DistFromSquad < 9.0 || DistFromSquad > 26.0)
        {
            continue;
        }
        const double DistToThreat = FVector2D::Distance(Entry.Center, ThreatPos);
        if (DistToThreat < 7.5 || DistToThreat > 36.0)
        {
            continue;
        }

        const FVector2D AwayDir = (Entry.Center - ThreatPos).GetSafeNormal();
        const double MaxHalf = FMath::Max(Entry.Bounds.GetSize().X, Entry.Bounds.GetSize().Y) * 0.5;
        FVector2D Cand = Entry.Center + AwayDir * (MaxHalf + 0.85);
        if (!bNatural && Entry.Type != ERiverfrontCoverType::RubblePile)
        {
            // For directional walls/wrecks, hug the safe face opposite the threat
            const FVector2D Normal = Entry.bNorthSouth ? FVector2D(1.0, 0.0) : FVector2D(0.0, 1.0);
            const double SideSign = (FVector2D::DotProduct(AwayDir, Normal) >= 0.0) ? 1.0 : -1.0;
            const double HalfThick = (Entry.bNorthSouth ? Entry.Bounds.GetSize().X : Entry.Bounds.GetSize().Y) * 0.5;
            Cand = Entry.Center + Normal * (SideSign * (HalfThick + 0.78));
        }

        // Probe minor angular offsets around RubblePile/hard cover so a corner near a road/bush never disqualifies it!
        bool bValidCand = CanMoveTo(Cand, 0.35f) && HasClearShot(Cand, ThreatPos);
        if (!bValidCand && bHardCover)
        {
            for (const double Deg : {22.0, -22.0, 42.0, -42.0})
            {
                const FVector2D AltDir = AwayDir.GetRotated(Deg);
                const FVector2D AltCand = Entry.Center + AltDir * (MaxHalf + 0.90);
                if (CanMoveTo(AltCand, 0.35f) && HasClearShot(AltCand, ThreatPos))
                {
                    Cand = AltCand;
                    bValidCand = true;
                    break;
                }
            }
        }
        if (!bValidCand)
        {
            if (Entry.Type == ERiverfrontCoverType::RubblePile)
            {
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FLANK_SKIP rubble=(%.1f,%.1f) cand=(%.1f,%.1f) canMove=%d clearShot=%d"),
                    Entry.Center.X, Entry.Center.Y, Cand.X, Cand.Y, CanMoveTo(Cand, 0.35f) ? 1 : 0, HasClearShot(Cand, ThreatPos) ? 1 : 0);
            }
            continue;
        }

        const FVector2D FlankDir = (Cand - ThreatPos).GetSafeNormal();
        const double AngleCos = FMath::Clamp(FVector2D::DotProduct(BaseDir, FlankDir), -1.0, 1.0);
        const double AngleDeg = FMath::RadiansToDegrees(FMath::Acos(AngleCos));
        if (AngleDeg < 28.0)
        {
            if (Entry.Type == ERiverfrontCoverType::RubblePile)
            {
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FLANK_SKIP rubble=(%.1f,%.1f) angle=%.1f < 28"), Entry.Center.X, Entry.Center.Y, AngleDeg);
            }
            continue;
        }

        float FlankEnemyCoverSmall = 1.0f;
        if (!EvaluateCover(ThreatPos, Cand, UnusedType, FlankEnemyCoverSmall, UnusedBlast))
        {
            FlankEnemyCoverSmall = 1.0f;
        }

        double Score = (FlankEnemyCoverSmall - BaseEnemyCoverSmall) * 140.0 + AngleDeg * 0.8 - DistFromSquad * 0.6;
        if (bHardCover)
        {
            Score += 110.0; // Always prioritize multi-man hard cover (rubble piles, walls, wrecks) over narrow trees/boulders!
        }
        if (Entry.Type == ERiverfrontCoverType::RubblePile)
        {
            Score += 25.0;
        }
        if (FlankEnemyCoverSmall >= 0.90f)
        {
            Score += 35.0; // decisive exposed enfilade angle!
        }
        Scored.Add({Cand, -FlankDir, Score});
    }

    if (Scored.IsEmpty())
    {
        return false;
    }

    Scored.Sort([](const FScoredFlank& A, const FScoredFlank& B) { return A.Score > B.Score; });

    for (const FScoredFlank& S : Scored)
    {
        const TArray<FVector2D> Route = FindRiverfrontPath(*this, SquadPos, S.Pos, 0.45f);
        if (!Route.IsEmpty())
        {
            OutFlankPos = S.Pos;
            OutFacingDir = S.Face;
            const FVector2D MidCross = FMath::Lerp(SquadPos, S.Pos, 0.50);
            FVector2D SmokePt = FMath::Lerp(MidCross, ThreatPos, 0.32);
            const FVector2D FromSquad = SmokePt - SquadPos;
            const double SmokeDist = FromSquad.Size();
            if (SmokeDist > 42.0 && SmokeDist > UE_SMALL_NUMBER)
            {
                SmokePt = SquadPos + (FromSquad / SmokeDist) * 42.0;
            }
            else if (SmokeDist < 6.0 && SmokeDist > UE_SMALL_NUMBER)
            {
                SmokePt = SquadPos + (FromSquad / SmokeDist) * 6.0;
            }
            OutSmokePoint = SmokePt;
            OutNeedsSmoke = HasClearShot(MidCross, ThreatPos) && !IsLineBlockedBySmoke(MidCross, ThreatPos);
            return true;
        }
    }
    return false;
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

    for (const auto& H : Houses)
    {
        FVector Normal;
        if (!H.Trace(MuzzleCm/100, EndTraceCm/100, BestT, Normal)) continue;
        bFound = true;
        Hit.WorldPos = FMath::Lerp(MuzzleCm, EndTraceCm, BestT);
        Hit.Normal = Normal;
        Hit.bCanPockmark = true;
        Hit.Surface = ERiverfrontImpactSurface::Concrete;
        Hit.bHitVerticalCover = true;
    }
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
            if (Entry.DamageStage >= 2)
            {
                continue;
            }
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
            case ERiverfrontCoverType::TreeTrunk:
            case ERiverfrontCoverType::FallenTrunk:
                Surf = ERiverfrontImpactSurface::Wood;
                bPockmark = true;
                break;
            case ERiverfrontCoverType::NaturalBoulder:
                Surf = ERiverfrontImpactSurface::Concrete;
                bPockmark = true;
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

void ARiverfrontEnvironment::ReleaseImpactDecal(const FRiverfrontBulletPockmark& Mark)
{
    if (UDecalComponent* Decal = Mark.Decal.Get())
    {
        Decal->SetVisibility(false);
        FreeImpactDecals.Add(Decal);
    }
}

void ARiverfrontEnvironment::AddBulletPockmark(const FVector& WorldPosCm, const FVector& Normal, ERiverfrontImpactSurface Surface)
{
    if (!BulletImpactMaterial || !GetWorld()) return;
    constexpr int32 MaxPockmarks = 420;
    if (BulletPockmarks.Num() >= MaxPockmarks)
    {
        ReleaseImpactDecal(BulletPockmarks[0]);
        BulletPockmarks.RemoveAt(0, 1, EAllowShrinking::No);
    }

    const FVector N = Normal.IsNearlyZero() ? FVector::UpVector : Normal.GetSafeNormal();
    const FVector2D XY(WorldPosCm.X / Metre, WorldPosCm.Y / Metre);
    // Ballistics use a coarse box. Project inward through its empty margin,
    // stopping short of the far side so a hit cannot paint the rear rank.
    double Depth = FMath::Abs(N.Z) > 0.5 ? 8.0 : 35.0;
    for (const auto& Entry : CoverEntries)
    {
        if (Entry.DamageStage >= 2 || !Entry.Bounds.ExpandBy(0.02).IsInside(XY)) continue;
        const double Thickness = FMath::Abs(N.Z) > 0.5 ? Entry.HeightM :
            (FMath::Abs(N.X) > 0.5 ? Entry.Size.X : Entry.Size.Y);
        Depth = FMath::Clamp(Thickness * Metre * 0.72, 6.0, 145.0);
        break;
    }
    UDecalComponent* Decal = FreeImpactDecals.IsEmpty() ? nullptr : FreeImpactDecals.Pop(EAllowShrinking::No).Get();
    if (!Decal)
    {
        Decal = NewObject<UDecalComponent>(this);
        Decal->SetupAttachment(GetRootComponent());
        Decal->SetDecalMaterial(BulletImpactMaterial);
        Decal->SetFadeScreenSize(0.0015f);
    }
    // Seed cosmetic variation independently of the simulation random stream.
    FRandomStream Pattern(GetTypeHash(WorldPosCm));
    const double Radius = Surface == ERiverfrontImpactSurface::Concrete
        ? Pattern.FRandRange(4.0f, 7.0f) : Pattern.FRandRange(2.7f, 4.6f);
    // House traces run through the wall core, about 16 cm behind its brick face.
    const bool House = Surface == ERiverfrontImpactSurface::Concrete && HouseAt(XY);
    const double Outside = House ? 26. : 9.;
    const double Mark = House ? Radius * 1.6 : Radius;
    Decal->DecalSize = FVector((Depth + Outside) * 0.5, Mark, Mark * Pattern.FRandRange(0.72f, 1.07f));
    const float Axis = FMath::Abs(N.X) > 0.5 ? 0.f : (FMath::Abs(N.Y) > 0.5 ? 0.5f : 1.f);
    Decal->SetDecalColor(FLinearColor(static_cast<uint8>(Surface) / 3.f, Pattern.FRand(), Axis, 1.f));
    const FQuat Rotation = FRotationMatrix::MakeFromX(-N).ToQuat()
        * FQuat(FVector::ForwardVector, Pattern.FRand() * UE_DOUBLE_TWO_PI);
    Decal->SetWorldLocationAndRotation(WorldPosCm + N * ((Outside - Depth) * 0.5), Rotation);
    if (!Decal->IsRegistered()) Decal->RegisterComponent();
    Decal->SetVisibility(true);
    Decal->MarkRenderStateDirty();
    BulletPockmarks.Add({Decal, XY, GetWorld()->GetTimeSeconds()});
}

void ARiverfrontEnvironment::ClearBulletPockmarksInBounds(const FBox2D& BoundsMetres)
{
    const FBox2D Expanded = BoundsMetres.ExpandBy(0.55);
    BulletPockmarks.RemoveAll([this, &Expanded](const FRiverfrontBulletPockmark& Mark)
    {
        if (!Expanded.IsInside(Mark.PosMetres)) return false;
        ReleaseImpactDecal(Mark);
        return true;
    });
}

void ARiverfrontEnvironment::TickBulletPockmarks(double Now)
{
    for (auto& House : Houses) if (House.bAnimating) House.Animate(Now);
    if (BulletPockmarks.IsEmpty() || Now < NextPockmarkCleanupAt) return;
    NextPockmarkCleanupAt = Now + 2.5;
    int32 Expired = 0;
    while (Expired < BulletPockmarks.Num() && Now - BulletPockmarks[Expired].CreatedAt >= 180.0)
    {
        ReleaseImpactDecal(BulletPockmarks[Expired++]);
    }
    if (Expired) BulletPockmarks.RemoveAt(0, Expired, EAllowShrinking::No);
}

void ARiverfrontEnvironment::ClearBulletPockmarks()
{
    for (const auto& Mark : BulletPockmarks) ReleaseImpactDecal(Mark);
    BulletPockmarks.Reset();
    ClearBlastCraters();
}

void ARiverfrontEnvironment::AddBlastCrater(FVector2D GroundMetres, float RadiusMetres)
{
    if (RadiusMetres <= 0.1f)
    {
        return;
    }

    // Tier 1 Hybrid Crater System on NaturalValley:
    //   1) 10-step Parallax Occlusion Mapping (POM) crater decal (ring-buffered at 256)
    //   2) Live MPC_BiomeTerrain scorch + grass suppression write
    //   3) Small foliage pruning around impact center
    if (IsNaturalValley())
    {
        const double Hc = SurfaceZ(GroundMetres);
        const double Hx = SurfaceZ(GroundMetres + FVector2D(0.6, 0.0)) - SurfaceZ(GroundMetres - FVector2D(0.6, 0.0));
        const double Hy = SurfaceZ(GroundMetres + FVector2D(0.0, 0.6)) - SurfaceZ(GroundMetres - FVector2D(0.0, 0.6));
        const FVector Normal = FVector(-Hx / 1.2, -Hy / 1.2, 1.0).GetSafeNormal();
        const FRotator DecalRot = FRotationMatrix::MakeFromX(-Normal).Rotator();
        const FVector WorldLoc(GroundMetres.X * Metre, GroundMetres.Y * Metre, Hc * Metre + 4.0);
        const float SizeCm = FMath::Max(160.0f, RadiusMetres * 125.0f);

        if (POMCraterMaterial)
        {
            constexpr int32 MaxTier1Decals = 256;
            UDecalComponent* Decal = nullptr;
            if (Tier1POMDecals.Num() < MaxTier1Decals)
            {
                Decal = NewObject<UDecalComponent>(this);
                Decal->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
                Decal->SetDecalMaterial(POMCraterMaterial);
                Decal->SetFadeScreenSize(0.002f);
                Decal->RegisterComponent();
                Tier1POMDecals.Add(Decal);
            }
            else
            {
                Decal = Tier1POMDecals[NextTier1DecalSlot % MaxTier1Decals];
                NextTier1DecalSlot++;
            }
            if (Decal)
            {
                Decal->DecalSize = FVector(120.0f, SizeCm, SizeCm);
                Decal->SetWorldLocationAndRotation(WorldLoc, DecalRot);
                Decal->AddLocalRotation(FRotator(0.0, 0.0, FMath::FRandRange(0.0f, 360.0f)));
                Decal->MarkRenderStateDirty();
            }
        }
        RegisterCraterBurnInMPC(GroundMetres, RadiusMetres);
        ClearFoliageAroundBlast(GroundMetres, RadiusMetres);
        ++Tier1POMCraterCount;
        // Also sample physical material under the blast point so telemetry & VFX know exact surface type!
        if (UWorld* World = GetWorld())
        {
            FHitResult Hit;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(CraterPhysMat), true);
            Params.bReturnPhysicalMaterial = true;
            if (World->LineTraceSingleByChannel(Hit, WorldLoc + FVector(0, 0, 220.0), WorldLoc - FVector(0, 0, 220.0), ECC_Visibility, Params))
            {
                if (const UPhysicalMaterial* PM = Hit.PhysMaterial.Get())
                {
                    LastPhysMatName = PM->GetName();
                    ++PhysMatHitCount;
                }
            }
        }
        return;
    }

    if (!BlastCraterMesh)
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

FRiverfrontShelterSpot ARiverfrontEnvironment::FindInfantryShelter(FVector2D Position, FVector2D Facing,
    int32 SoldierSeed, const TArray<FVector2D>* ClaimedSpots) const
{
    auto IsSpotClaimed = [ClaimedSpots](const FVector2D& Spot) -> bool
    {
        if (!ClaimedSpots)
        {
            return false;
        }
        for (const FVector2D& Used : *ClaimedSpots)
        {
            if (FVector2D::DistSquared(Used, Spot) < FMath::Square(0.72))
            {
                return true;
            }
        }
        return false;
    };

    const FVector2D ThreatDir = Facing.IsNearlyZero() ? FVector2D(1.0, 0.0) : Facing.GetSafeNormal();
    FRiverfrontShelterSpot Best{Position};
    // Pull soldiers inside nearby dug Foxhole fighting pits
    for (const FRiverfrontCoverEntry& Entry : CoverEntries)
    {
        if (Entry.Type == ERiverfrontCoverType::Foxhole && Entry.DamageStage < 2 &&
            FVector2D::DistSquared(Position, Entry.Center) <= FMath::Square(4.2))
        {
            const FVector2D ToCenter = Entry.Center - Position;
            const FVector2D InsideSpot = (ToCenter.Size() > 0.95)
                ? (Entry.Center - ToCenter.GetSafeNormal() * 0.72)
                : Position;
            if (CanMoveTo(InsideSpot, 0.18f))
            {
                return {FMath::Lerp(Position, InsideSpot, 0.88), ERiverfrontShelter::Cover};
            }
        }
    }
    double BestDistance = FMath::Square(3.8);
    FBox2D BestBarrier(ForceInit);
    for (const FBox2D& Barrier : LowCover)
    {
        const FVector2D Edge(FMath::Clamp(Position.X, Barrier.Min.X, Barrier.Max.X),
            FMath::Clamp(Position.Y, Barrier.Min.Y, Barrier.Max.Y));
        const FVector2D Offset = Position - Edge;
        const double Distance = Offset.SizeSquared();
        if (Distance < BestDistance && Distance > UE_SMALL_NUMBER && FVector2D::DotProduct(Offset, Facing) < -0.1)
        {
            const FVector2D Spot = Edge + Offset.GetSafeNormal() * 0.69;
            const FVector2D CandSpot = FMath::Lerp(Position, Spot, 0.82);
            if (!IsSpotClaimed(CandSpot) && CanMoveTo(Spot, 0.19f))
            {
                Best = {CandSpot, ERiverfrontShelter::Cover};
                BestBarrier = Barrier;
                BestDistance = Distance;
            }
        }
    }
    if (Best.Kind == ERiverfrontShelter::Cover)
    {
        // Large blocking boulders use prone cover behind the rock when low/medium height
        for (const FRiverfrontCoverEntry& Entry : CoverEntries)
        {
            if (Entry.Type == ERiverfrontCoverType::NaturalBoulder && Entry.bBlocksMovement
                && FVector2D::DistSquared(Entry.Center, BestBarrier.GetCenter()) < 0.04)
            {
                if (Entry.HeightM < 1.35f)
                {
                    Best.NaturalStance = ERiverfrontNaturalStance::RockProne;
                }
                break;
            }
        }
        return Best;
    }

    // Individual-soldier cover behind rocks (prone) & tree trunks (spread 1 per tree first, 2 only on wide trunks!)
    double BestNaturalScore = 18.0;
    FRiverfrontShelterSpot BestNatural{Position};
    const FVector2D ThreatRight(-ThreatDir.Y, ThreatDir.X);
    for (const FRiverfrontCoverEntry& Entry : CoverEntries)
    {
        if (Entry.DamageStage >= 2)
        {
            continue;
        }
        const bool bRock = (Entry.Type == ERiverfrontCoverType::NaturalBoulder);
        const bool bTree = (Entry.Type == ERiverfrontCoverType::TreeTrunk);
        if (!bRock && !bTree)
        {
            continue;
        }
        const double RawDistSq = FVector2D::DistSquared(Position, Entry.Center);
        if (RawDistSq > FMath::Square(12.0))
        {
            continue;
        }
        const double TrunkDiam = FMath::Max(Entry.Size.X, Entry.Size.Y);
        const double HalfR = TrunkDiam * 0.5;
        const int32 Hash = FMath::Abs(FMath::RoundToInt(Entry.Center.X * 7.0 + Entry.Center.Y * 13.0));
        const double PrefSide = ((SoldierSeed + FMath::RoundToInt(Entry.Center.X + Entry.Center.Y)) & 1) ? 1.0 : -1.0;

        FVector2D ChosenSpot = FVector2D::ZeroVector;
        double ChosenLean = PrefSide;
        bool bHasSpot = false;
        double OccupancyPenalty = 0.0;
        ERiverfrontNaturalStance ChosenTreeStance = ERiverfrontNaturalStance::TreeKneel;

        if (bRock)
        {
            const FVector2D BaseSpot = Entry.Center - ThreatDir * (HalfR + 0.85);
            if (!IsSpotClaimed(BaseSpot) && CanMoveTo(BaseSpot, 0.18f))
            {
                ChosenSpot = BaseSpot;
                ChosenLean = 0.0;
                bHasSpot = true;
            }
        }
        else
        {
            // Slender trunks (< 0.95m) cover 1 soldier; wide broadleaf / old-growth trunks (>= 0.95m) can cover 2 (one per bark edge)
            const int32 MaxTreeOccupants = (TrunkDiam >= 0.95) ? 2 : 1;
            int32 TrunkOccupants = 0;
            if (ClaimedSpots)
            {
                for (const FVector2D& Used : *ClaimedSpots)
                {
                    if (FVector2D::DistSquared(Used, Entry.Center) < FMath::Square(1.55))
                    {
                        ++TrunkOccupants;
                    }
                }
            }
            if (TrunkOccupants >= MaxTreeOccupants)
            {
                continue;
            }
            // Strongly prefer unoccupied trees so the squad spreads across ALL nearby trees before pairing up!
            OccupancyPenalty = (TrunkOccupants > 0) ? 6.5 : 0.0;

            const int32 Roll = FMath::Abs(SoldierSeed * 31 + Hash) % 10;
            if (TrunkOccupants == 0)
            {
                ChosenTreeStance = (Roll < 5) ? ERiverfrontNaturalStance::TreeStand
                    : ((Roll < 9) ? ERiverfrontNaturalStance::TreeKneel : ERiverfrontNaturalStance::TreeProne);
            }
            else
            {
                // Pair a kneeling or prone shooter on the opposite bark edge for authentic high/low cover!
                ChosenTreeStance = (Roll < 7) ? ERiverfrontNaturalStance::TreeKneel : ERiverfrontNaturalStance::TreeProne;
            }

            const bool bProneSlot = (ChosenTreeStance == ERiverfrontNaturalStance::TreeProne);
            const double BackOff = HalfR + (bProneSlot ? 0.58 : 0.48);
            const double SideOff = ((MaxTreeOccupants == 2) ? FMath::Clamp(HalfR * 0.85, 0.44, 0.58) : FMath::Clamp(HalfR * 0.42, 0.20, 0.32))
                + (bProneSlot ? 0.12 : 0.0);

            const FVector2D SideCands[2] = {
                Entry.Center - ThreatDir * BackOff + ThreatRight * (PrefSide * SideOff),
                Entry.Center - ThreatDir * BackOff - ThreatRight * (PrefSide * SideOff),
            };
            const double SideSigns[2] = {PrefSide, -PrefSide};
            const int32 TryCount = (MaxTreeOccupants == 2) ? 2 : 1;
            for (int32 SlotIdx = 0; SlotIdx < TryCount; ++SlotIdx)
            {
                if (!IsSpotClaimed(SideCands[SlotIdx]) && CanMoveTo(SideCands[SlotIdx], 0.18f))
                {
                    ChosenSpot = SideCands[SlotIdx];
                    ChosenLean = SideSigns[SlotIdx];
                    bHasSpot = true;
                    break;
                }
            }
        }
        if (!bHasSpot)
        {
            continue;
        }
        // Slight preference for solid rock over narrow tree trunk when equidistant; strong spread across unoccupied trees!
        const double Score = FMath::Sqrt(RawDistSq) + (bTree ? 0.35 : 0.0) + OccupancyPenalty;
        if (Score < BestNaturalScore)
        {
            BestNaturalScore = Score;
            BestNatural.Position = ChosenSpot;
            BestNatural.Kind = ERiverfrontShelter::Cover;
            if (bRock)
            {
                const bool bGoProne = (Entry.HeightM < 1.35f) || (((SoldierSeed * 13 + Hash) % 10) < 7);
                BestNatural.NaturalStance = bGoProne ? ERiverfrontNaturalStance::RockProne : ERiverfrontNaturalStance::Default;
                BestNatural.LeanSide = 0.0;
            }
            else
            {
                BestNatural.NaturalStance = ChosenTreeStance;
                BestNatural.LeanSide = ChosenLean;
            }
        }
    }
    if (BestNatural.Kind == ERiverfrontShelter::Cover)
    {
        return BestNatural;
    }

    // Pull infantry into deep roadside ditches, irrigation channels & erosion gulleys for defilade
    if (IsAfghanVillage())
    {
        double BestDitchDistSq = FMath::Square(4.2);
        FVector2D BestDitchSpot = Position;
        bool bFoundDitch = false;
        for (int32 DirIdx = 0; DirIdx < 8; ++DirIdx)
        {
            const double Ang = (UE_TWO_PI / 8.0) * DirIdx;
            const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
            for (double StepDist : {1.2, 2.4, 3.6})
            {
                const FVector2D Probe = Position + Dir * StepDist;
                if (VillageHeight(Probe.X, Probe.Y) <= Grade - 0.42f && CanMoveTo(Probe, 0.19f))
                {
                    const double D2 = FVector2D::DistSquared(Position, Probe);
                    if (D2 < BestDitchDistSq)
                    {
                        BestDitchDistSq = D2;
                        BestDitchSpot = Probe;
                        bFoundDitch = true;
                    }
                    break;
                }
            }
        }
        if (bFoundDitch)
        {
            return {BestDitchSpot, ERiverfrontShelter::Cover};
        }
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

void ARiverfrontEnvironment::SetSandboxGridVisible(bool bVisible)
{
    if (SandboxGridMesh)
    {
        SandboxGridMesh->SetVisibility(bVisible);
    }
    if (SandboxBorderMesh)
    {
        SandboxBorderMesh->SetVisibility(bVisible);
    }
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

void ARiverfrontEnvironment::SandboxCoverPiece(ERiverShape Shape, FName Surface, FVector Position, FVector Size, FRotator Rotation)
{
    const FName BatchName(*FString::Printf(TEXT("SBC_%d_%s"), static_cast<int32>(Shape), *Surface.ToString()));
    UHierarchicalInstancedStaticMeshComponent* Batch = SandboxCoverBatches.FindRef(BatchName);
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
        SandboxCoverBatches.Add(BatchName, Batch);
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
    for (auto& Pair : SandboxCoverBatches)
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
    SyncEnvironmentDistanceCulling();
}

bool ARiverfrontEnvironment::AddSandboxCoverWall(FVector2D Center, bool bNorthSouth)
{
    return AddSandboxCover(Center, bNorthSouth, ERiverfrontCoverType::JerseyWall);
}

bool ARiverfrontEnvironment::AddSandboxCover(FVector2D Center, bool bNorthSouth, ERiverfrontCoverType Type, int32 FacingSign)
{
    if (!IsSandbox() && !IsNaturalValley())
    {
        return false;
    }

    if (Type == ERiverfrontCoverType::AfghanHouse) return AddHouse(Center);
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
    Entry.FacingSign = (FacingSign < 0) ? -1 : 1;
    Entry.Type = Type;
    Entry.SmallArmsMult = SmallArmsMult;
    Entry.BlastMult = BlastMult;
    Entry.bOmnidirectional = bOmni;
    Entry.HeightM = HeightM;
    if (Type == ERiverfrontCoverType::SandbagEmplacement)
    {
        Entry.MaxHitPoints = 3; // 1st RPG (-2) -> significantly damaged/breached (1/3); 2nd RPG -> destroyed!
    }
    else if (Type == ERiverfrontCoverType::JerseyWall)
    {
        Entry.MaxHitPoints = 5; // 1st RPG (-2) -> moderately damaged (3/5); 3 RPGs -> destroyed
    }
    else if (Type == ERiverfrontCoverType::HescoBastion)
    {
        Entry.MaxHitPoints = 6; // Heavy earth-filled Hesco requires 3 RPG hits to destroy
    }
    Entry.HitPoints = Entry.MaxHitPoints;
    CoverEntries.Add(Entry);

    if (Type == ERiverfrontCoverType::HiluxWreck || Type == ERiverfrontCoverType::T72Wreck || Type == ERiverfrontCoverType::BMP2Wreck)
    {
        const double BaseYaw = bNorthSouth ? 0.0 : 90.0;
        const FQuat BaseQ(FRotator(0.0, BaseYaw, 0.0));
        const double BaseCenterZ = IsNaturalValley() ? double(SurfaceZ(Center)) : Grade;
        auto PlaceWreck = [&](ERiverShape Shape, FName Surface, FVector LocalPos, FVector LocalSize, FRotator LocalRot = FRotator::ZeroRotator)
        {
            const FVector RotOff = BaseQ.RotateVector(LocalPos);
            const double PieceGroundZ = IsNaturalValley() ? double(SurfaceZ(FVector2D(Center.X + RotOff.X, Center.Y + RotOff.Y))) : Grade;
            const FVector WorldPos(Center.X + RotOff.X, Center.Y + RotOff.Y, PieceGroundZ + LocalPos.Z);
            const FRotator WorldRot = (BaseQ * LocalRot.Quaternion()).Rotator();
            SandboxPropPiece(Shape, Surface, WorldPos, LocalSize, WorldRot);
        };
        if (CoverSkirtDecalMaterial)
        {
            if (UDecalComponent* SkirtDecal = NewObject<UDecalComponent>(this))
            {
                SkirtDecal->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
                SkirtDecal->SetDecalMaterial(CoverSkirtDecalMaterial);
                SkirtDecal->SetFadeScreenSize(0.001f);
                SkirtDecal->DecalSize = FVector(140.0f, static_cast<float>((Len * 0.5 + 1.35) * Metre), static_cast<float>((Thick * 0.5 + 1.20) * Metre));
                SkirtDecal->RegisterComponent();
                SkirtDecal->SetWorldLocationAndRotation(
                    FVector(Center.X * Metre, Center.Y * Metre, BaseCenterZ * Metre),
                    FRotator(-90.0, BaseYaw, 0.0));
                CoverSkirtDecals.Add(SkirtDecal);
            }
        }
        if (Type == ERiverfrontCoverType::HiluxWreck)
        {
            PlaceWreck(ERiverShape::Cylinder, "Charred", {0.0, 0.0, 0.012}, {2.35, 5.45, 0.018});
            SandboxCustomMesh("SM_Wreck_Hilux", FVector(Center.X, Center.Y, BaseCenterZ), FRotator(0.0, BaseYaw, 0.0));
        }
        else if (Type == ERiverfrontCoverType::T72Wreck)
        {
            PlaceWreck(ERiverShape::Cylinder, "Charred", {0.0, 0.0, 0.012}, {4.10, 7.45, 0.018});
            // Compensate for center_xy shift caused by the long forward-overhanging 125mm gun barrel in SM_Wreck_T72
            const FVector HullShift = BaseQ.RotateVector(FVector(0.0, -1.05, 0.0));
            SandboxCustomMesh("SM_Wreck_T72", FVector(Center.X + HullShift.X, Center.Y + HullShift.Y, BaseCenterZ), FRotator(0.0, BaseYaw, 0.0));
        }
        else
        {
            PlaceWreck(ERiverShape::Cylinder, "Charred", {0.0, 0.0, 0.012}, {3.55, 7.15, 0.018});
            SandboxCustomMesh("SM_Wreck_BMP2", FVector(Center.X, Center.Y, BaseCenterZ), FRotator(0.0, BaseYaw, 0.0));
        }
    }
    else
    {
        EmitCoverEntryVisuals(Entry);
    }

    FlushSandboxPropBatches();
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SANDBOX_COVER type=%s x=%.1f y=%.1f orient=%s count=%d"),
        CoverTypeLabel(Type), Center.X, Center.Y, bNorthSouth ? TEXT("NS") : TEXT("EW"), CoverEntries.Num());
    return true;
}

void ARiverfrontEnvironment::EmitCoverEntryVisuals(const FRiverfrontCoverEntry& Entry)
{
    const FVector2D Center = Entry.Center;
    const bool bNorthSouth = Entry.bNorthSouth;
    const ERiverfrontCoverType Type = Entry.Type;
    const double Len = bNorthSouth ? Entry.Size.Y : Entry.Size.X;
    const double Thick = bNorthSouth ? Entry.Size.X : Entry.Size.Y;
    const double BaseYaw = bNorthSouth ? 0.0 : 90.0;
    const FQuat BaseQ(FRotator(0.0, BaseYaw, 0.0));
    FRandomStream Rng(FMath::RoundToInt(Center.X * 19.0 + Center.Y * 37.0) + static_cast<int32>(Type) * 131);
    const double BaseCenterZ = IsNaturalValley() ? double(SurfaceZ(Center)) : Grade;
    auto Place = [&](ERiverShape Shape, FName Surface, FVector LocalPos, FVector LocalSize, FRotator LocalRot = FRotator::ZeroRotator)
    {
        const FVector RotOff = BaseQ.RotateVector(LocalPos);
        const double PieceGroundZ = IsNaturalValley() ? double(SurfaceZ(FVector2D(Center.X + RotOff.X, Center.Y + RotOff.Y))) : Grade;
        const FVector WorldPos(Center.X + RotOff.X, Center.Y + RotOff.Y, PieceGroundZ + LocalPos.Z);
        const FRotator WorldRot = (BaseQ * LocalRot.Quaternion()).Rotator();
        SandboxCoverPiece(Shape, Surface, WorldPos, LocalSize, WorldRot);
    };

    if (Type == ERiverfrontCoverType::JerseyWall)
    {
        if (Entry.DamageStage == 0)
        {
            Place(ERiverShape::Box, "Concrete", {0.0, 0.0, 0.17}, {Thick * 1.18, Len, 0.34});
            Place(ERiverShape::Box, "Concrete", {0.0, 0.0, 0.70}, {Thick * 0.72, Len * 0.98, 0.84});
            Place(ERiverShape::Box, "Stone", {0.0, 0.0, 1.14}, {Thick * 0.80, Len * 0.99, 0.12});
            for (int32 Joint = -1; Joint <= 1; ++Joint)
            {
                Place(ERiverShape::Box, "Dark", {0.0, Joint * 2.05, 0.62}, {Thick * 0.78, 0.04, 1.06});
            }
            for (double Y : {-2.4, -0.8, 0.8, 2.4})
            {
                Place(ERiverShape::Box, "Steel", {0.0, Y, 1.22}, {0.10, 0.16, 0.06});
            }
        }
        else if (Entry.DamageStage == 1)
        {
            // Partially breached concrete barrier: fractured center notch, spalled concrete chunks & exposed steel rebar
            Place(ERiverShape::Box, "Concrete", {0.0, 0.0, 0.17}, {Thick * 1.22, Len, 0.34});
            Place(ERiverShape::Box, "Concrete", {0.0, -1.95, 0.64}, {Thick * 0.72, 2.25, 0.72}, FRotator(0.0, 0.0, -4.0));
            Place(ERiverShape::Box, "Concrete", {0.0, 1.95, 0.64}, {Thick * 0.72, 2.25, 0.72}, FRotator(0.0, 0.0, 4.0));
            Place(ERiverShape::Box, "Stone", {0.0, 0.0, 0.44}, {Thick * 0.76, 1.85, 0.36});
            Place(ERiverShape::Cylinder, "Charred", {0.0, 0.0, 0.014}, {2.4, 2.6, 0.018});
            for (int32 r = 0; r < 5; ++r)
            {
                Place(ERiverShape::Cylinder, "Steel", {Rng.FRandRange(-0.18f, 0.18f), Rng.FRandRange(-1.1f, 1.1f), 0.72},
                    {0.028, 0.028, 0.65}, FRotator(Rng.FRandRange(20.0f, 55.0f), Rng.FRandRange(-45.0f, 45.0f), 0.0));
            }
        }
        else
        {
            // Destroyed concrete barrier: low shattered rubble chunks & scorched dust footprint
            Place(ERiverShape::Cylinder, "Charred", {0.0, 0.0, 0.014}, {2.6, Len * 1.04, 0.018});
            for (int32 c = 0; c < 9; ++c)
            {
                const double Y = (double(c) / 8.0 - 0.5) * (Len - 0.7);
                Place(ERiverShape::Box, (c % 2 == 0) ? FName("Concrete") : FName("Stone"),
                    {Rng.FRandRange(-0.35f, 0.35f), Y, 0.14},
                    {0.58 + Rng.FRandRange(0.0f, 0.3f), 0.66 + Rng.FRandRange(0.0f, 0.3f), 0.28},
                    FRotator(Rng.FRandRange(-18.0f, 18.0f), Rng.FRandRange(-35.0f, 35.0f), Rng.FRandRange(-15.0f, 15.0f)));
            }
        }
    }
    else if (Type == ERiverfrontCoverType::SandbagEmplacement)
    {
        if (CoverSkirtDecalMaterial)
        {
            if (UDecalComponent* SkirtDecal = NewObject<UDecalComponent>(this))
            {
                SkirtDecal->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
                SkirtDecal->SetDecalMaterial(CoverSkirtDecalMaterial);
                SkirtDecal->SetFadeScreenSize(0.001f);
                SkirtDecal->DecalSize = FVector(140.0f, static_cast<float>((Len * 0.5 + 1.10) * Metre), static_cast<float>((Thick * 0.5 + 0.95) * Metre));
                SkirtDecal->RegisterComponent();
                SkirtDecal->SetWorldLocationAndRotation(
                    FVector(Center.X * Metre, Center.Y * Metre, BaseCenterZ * Metre),
                    FRotator(-90.0, BaseYaw, 0.0));
                CoverSkirtDecals.Add(SkirtDecal);
            }
        }
        const FName MeshKey = (Entry.DamageStage == 0) ? FName("SM_SandbagEmplacement")
            : ((Entry.DamageStage == 1) ? FName("SM_SandbagDamaged") : FName("SM_SandbagDestroyed"));
        if (CoverPropMeshes.Contains(MeshKey))
        {
            const double FacingYaw = BaseYaw + (Entry.FacingSign < 0 ? 180.0 : 0.0);
            SandboxCustomMesh(MeshKey, FVector(Center.X, Center.Y, BaseCenterZ - 0.035), FRotator(0.0, FacingYaw, 0.0));
            return;
        }
        if (Entry.DamageStage == 0)
        {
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
            Place(ERiverShape::Box, "Bark", {0.22, 0.0, 1.08}, {0.22, 4.15, 0.14});
            for (double Y : {-2.05, 0.0, 2.05})
            {
                Place(ERiverShape::Cylinder, "Bark", {-0.10, Y, 0.56}, {0.14, 0.14, 1.12});
            }
        }
        else if (Entry.DamageStage == 1)
        {
            // Partially destructed sandbags: lower 2 courses remain, top bags & timber blown open in the center
            Place(ERiverShape::Cylinder, "Charred", {0.0, 0.0, 0.014}, {2.4, 3.6, 0.018});
            for (int32 Layer = 0; Layer < 2; ++Layer)
            {
                const double Z = 0.14 + Layer * 0.255;
                const int32 Bags = (Layer == 0) ? 7 : 5;
                const double Span = 4.2 - Layer * 0.35;
                for (int32 i = 0; i < Bags; ++i)
                {
                    if (Layer == 1 && i == 2) continue; // breached gap in top remaining course
                    const double T = double(i) / double(Bags - 1) - 0.5;
                    Place(ERiverShape::Sphere, ((i + Layer) % 2 == 0) ? FName("Sand") : FName("BurlapDark"),
                        {0.22 + Rng.FRandRange(-0.14f, 0.14f), T * Span, Z},
                        {0.62, 0.72, 0.28}, FRotator(Rng.FRandRange(-10.0f, 10.0f), Rng.FRandRange(-18.0f, 18.0f), 0.0));
                }
            }
            Place(ERiverShape::Box, "Bark", {0.10, -1.25, 0.42}, {0.18, 1.95, 0.12}, FRotator(8.0, 22.0, -14.0));
        }
        else
        {
            // Destroyed sandbag bunker: collapsed low scatter of torn bags & splintered wood
            Place(ERiverShape::Cylinder, "Charred", {0.0, 0.0, 0.014}, {2.8, Len * 1.02, 0.018});
            for (int32 i = 0; i < 8; ++i)
            {
                Place(ERiverShape::Sphere, (i % 2 == 0) ? FName("Sand") : FName("BurlapDark"),
                    {Rng.FRandRange(-0.75f, 0.75f), Rng.FRandRange(-2.2f, 2.2f), 0.12},
                    {0.62, 0.68, 0.22}, FRotator(Rng.FRandRange(-12.0f, 12.0f), Rng.FRandRange(-40.0f, 40.0f), 0.0));
            }
            Place(ERiverShape::Box, "Bark", {0.2, -0.6, 0.14}, {0.16, 1.5, 0.10}, FRotator(4.0, 38.0, 6.0));
        }
    }
    else if (Type == ERiverfrontCoverType::HescoBastion)
    {
        constexpr int32 Cells = 5;
        const double CellW = Len / double(Cells);
        if (Entry.DamageStage < 2)
        {
            const double HScale = (Entry.DamageStage == 1) ? 0.62 : 1.0;
            for (int32 c = 0; c < Cells; ++c)
            {
                if (Entry.DamageStage == 1 && c == 2) continue; // Center Hesco cell breached!
                const double Y = (c - (Cells - 1) * 0.5) * CellW;
                Place(ERiverShape::Box, (c % 2 == 0) ? FName("Sand") : FName("BurlapDark"),
                    {0.0, Y, 0.68 * HScale}, {Thick * 0.88, CellW * 0.92, 1.36 * HScale});
                Place(ERiverShape::Sphere, "Gravel", {0.0, Y, 1.38 * HScale}, {Thick * 0.84, CellW * 0.86, 0.26 * HScale});
                for (double SX : {-0.48, 0.48})
                {
                    for (double SY : {-0.48, 0.48})
                    {
                        Place(ERiverShape::Box, "Steel", {SX * Thick, Y + SY * CellW, 0.72 * HScale}, {0.055, 0.055, 1.44 * HScale});
                    }
                }
            }
        }
        else
        {
            Place(ERiverShape::Cylinder, "Charred", {0.0, 0.0, 0.014}, {2.8, Len * 1.02, 0.018});
            for (int32 c = 0; c < Cells; ++c)
            {
                const double Y = (c - (Cells - 1) * 0.5) * CellW;
                Place(ERiverShape::Sphere, "Gravel", {Rng.FRandRange(-0.25f, 0.25f), Y, 0.16}, {Thick * 1.1, CellW * 0.95, 0.28});
            }
        }
    }
    else if (Type == ERiverfrontCoverType::RubblePile)
    {
        if (CoverSkirtDecalMaterial)
        {
            if (UDecalComponent* SkirtDecal = NewObject<UDecalComponent>(this))
            {
                SkirtDecal->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
                SkirtDecal->SetDecalMaterial(CoverSkirtDecalMaterial);
                SkirtDecal->SetFadeScreenSize(0.001f);
                SkirtDecal->DecalSize = FVector(140.0f, static_cast<float>((Len * 0.5 + 1.25) * Metre), static_cast<float>((Thick * 0.5 + 1.15) * Metre));
                SkirtDecal->RegisterComponent();
                SkirtDecal->SetWorldLocationAndRotation(
                    FVector(Center.X * Metre, Center.Y * Metre, BaseCenterZ * Metre),
                    FRotator(-90.0, BaseYaw, 0.0));
                CoverSkirtDecals.Add(SkirtDecal);
            }
        }
        for (int32 i = 0; i < 12; ++i)
        {
            const double T = double(i) / 11.0 - 0.5;
            const double Y = T * (Len - 0.8) + Rng.FRandRange(-0.22f, 0.22f);
            const double X = Rng.FRandRange(-0.38f, 0.38f);
            const double H = 0.42 + (1.0 - FMath::Abs(T) * 1.1) * 0.42 + Rng.FRandRange(-0.08f, 0.14f);
            const FName Mat = (i % 3 == 0) ? FName("Concrete") : ((i % 3 == 1) ? FName("Brick") : FName("Stone"));
            Place(ERiverShape::Box, Mat, {X, Y, H * 0.46 - 0.035},
                {0.62 + Rng.FRandRange(0.0f, 0.42f), 0.68 + Rng.FRandRange(0.0f, 0.44f), H},
                FRotator(Rng.FRandRange(-18.0f, 18.0f), Rng.FRandRange(-35.0f, 35.0f), Rng.FRandRange(-16.0f, 16.0f)));
        }
        Place(ERiverShape::Box, "Concrete", {0.10, -1.15, 0.645}, {0.26, 1.75, 0.92}, FRotator(22.0, -14.0, 28.0));
        Place(ERiverShape::Box, "Stone", {-0.08, 0.95, 0.605}, {0.24, 1.55, 0.88}, FRotator(-18.0, 18.0, -24.0));
        for (int32 b = 0; b < 8; ++b)
        {
            Place(ERiverShape::Box, (b % 2 == 0) ? FName("Brick") : FName("Rust"),
                {Rng.FRandRange(-0.68f, 0.68f), Rng.FRandRange(-2.55f, 2.55f), 0.125},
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
    else if (Type == ERiverfrontCoverType::Foxhole)
    {
        const double PitCenterZ = SurfaceZ(Center) - Grade;
        const double RimZ = PitCenterZ + 1.05;
        // Dark-earth pit floor, low interior timber revetment planks, and rounded burlap sandbag firing lip on the front rim
        Place(ERiverShape::Cylinder, "Charred", {0.0, 0.0, PitCenterZ + 0.03}, {2.4, 2.4, 0.04});
        if (Entry.DamageStage < 2)
        {
            // Four low timber revetment logs framing the inside of the dug-out pit
            for (int32 Side = 0; Side < 4; ++Side)
            {
                const double AngDeg = Side * 90.0;
                const double AngRad = FMath::DegreesToRadians(AngDeg);
                Place(ERiverShape::Cylinder, "Timber",
                    {FMath::Cos(AngRad) * 1.15, FMath::Sin(AngRad) * 1.15, PitCenterZ + 0.42},
                    {0.14, 0.14, 1.95}, FRotator(90.0, AngDeg + 90.0, 0.0));
            }
            // Low rounded burlap sandbags stacked along the threat-facing rim of the excavated hole
            for (int32 Layer = 0; Layer < 2; ++Layer)
            {
                const int32 Count = (Layer == 0) ? 5 : 3;
                for (int32 i = 0; i < Count; ++i)
                {
                    const double Ang = (i - (Count - 1) * 0.5) * 0.34;
                    const FName BagMat = ((i + Layer) % 2 == 0) ? FName("BurlapDark") : FName("Sand");
                    Place(ERiverShape::Sphere, BagMat,
                        {FMath::Cos(Ang) * 1.85, FMath::Sin(Ang) * 1.85, RimZ + 0.14 + Layer * 0.22},
                        {0.52, 0.72, 0.26}, FRotator(0.0, FMath::RadiansToDegrees(Ang), 0.0));
                }
            }
        }
    }
}

void ARiverfrontEnvironment::ClearCoverSkirtDecals()
{
    for (TObjectPtr<UDecalComponent>& Decal : CoverSkirtDecals)
    {
        if (Decal)
        {
            Decal->DestroyComponent();
        }
    }
    CoverSkirtDecals.Reset();
}

void ARiverfrontEnvironment::RebuildDestructibleCover()
{
    ClearCoverSkirtDecals();
    LowCover.Reset();
    for (auto& Pair : SandboxCoverBatches)
    {
        if (Pair.Value)
        {
            Pair.Value->ClearInstances();
        }
    }
    for (const FName SandbagKey : {FName("SM_SandbagEmplacement"), FName("SM_SandbagDamaged"), FName("SM_SandbagDestroyed")})
    {
        if (UHierarchicalInstancedStaticMeshComponent* Batch = SandboxCustomMeshBatches.FindRef(SandbagKey))
        {
            Batch->ClearInstances();
        }
    }
    for (const FRiverfrontCoverEntry& Entry : CoverEntries)
    {
        if (Entry.DamageStage < 2 && Entry.bBlocksMovement)
        {
            LowCover.Add(Entry.Bounds);
        }
        if (Entry.Type != ERiverfrontCoverType::HiluxWreck
            && Entry.Type != ERiverfrontCoverType::T72Wreck
            && Entry.Type != ERiverfrontCoverType::BMP2Wreck
            && Entry.Type != ERiverfrontCoverType::TreeTrunk
            && Entry.Type != ERiverfrontCoverType::NaturalBoulder
            && Entry.Type != ERiverfrontCoverType::FallenTrunk)
        {
            EmitCoverEntryVisuals(Entry);
        }
    }
    for (const auto& Pair : Batches)
    {
        if (Pair.Value)
        {
            Pair.Value->BuildTreeIfOutdated(false, true);
        }
    }
    FlushSandboxPropBatches();
}

bool ARiverfrontEnvironment::ApplyCoverExplosionDamage(FVector2D ImpactMetres, float RadiusMetres, int32 StructuralDamage, FVector2D* OutHitCenter)
{
    if (StructuralDamage <= 0 || CoverEntries.IsEmpty())
    {
        return false;
    }
    bool bChangedStage = false;
    for (FRiverfrontCoverEntry& Entry : CoverEntries)
    {
        if (Entry.MaxHitPoints <= 0 || Entry.DamageStage >= 2)
        {
            continue;
        }
        if (!Entry.Bounds.ExpandBy(RadiusMetres).IsInside(ImpactMetres))
        {
            continue;
        }
        Entry.HitPoints = FMath::Max(0, Entry.HitPoints - StructuralDamage);
        const int32 PrevStage = Entry.DamageStage;
        if (Entry.HitPoints <= 0)
        {
            Entry.DamageStage = 2;
            Entry.SmallArmsMult = 1.0f;
            Entry.BlastMult = 1.0f;
            Entry.HeightM = 0.28f;
        }
        else if (Entry.HitPoints <= (Entry.MaxHitPoints * 2) / 3)
        {
            Entry.DamageStage = 1;
            if (Entry.Type == ERiverfrontCoverType::SandbagEmplacement)
            {
                Entry.SmallArmsMult = 0.74f;
                Entry.BlastMult = 1.0f;
                Entry.HeightM = 0.58f;
            }
            else
            {
                Entry.SmallArmsMult = 0.65f;
                Entry.HeightM = 0.90f;
            }
        }
        if (Entry.DamageStage != PrevStage)
        {
            bChangedStage = true;
            // Clear bullet marks on partially or fully destroyed cover so marks never hover in mid-air
            ClearBulletPockmarksInBounds(Entry.Bounds);
            if (OutHitCenter)
            {
                *OutHitCenter = Entry.Center;
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_COVER_DAMAGED type=%s stage=%d hp=%d/%d x=%.1f y=%.1f"),
                CoverTypeLabel(Entry.Type), Entry.DamageStage, Entry.HitPoints, Entry.MaxHitPoints, Entry.Center.X, Entry.Center.Y);
        }
    }
    if (bChangedStage)
    {
        RebuildDestructibleCover();
    }
    return bChangedStage;
}

bool ARiverfrontEnvironment::AddSandboxConcealment(FVector2D Center, bool bNorthSouth, ERiverfrontConcealmentType Type)
{
    if (!IsSandbox() && !IsNaturalValley())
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
    const double BaseCenterZ = IsNaturalValley() ? double(SurfaceZ(Center)) : Grade;
    auto Place = [&](ERiverShape Shape, FName Surface, FVector LocalPos, FVector LocalSize, FRotator LocalRot = FRotator::ZeroRotator)
    {
        const FVector RotOff = BaseQ.RotateVector(LocalPos);
        const double PieceGroundZ = IsNaturalValley() ? double(SurfaceZ(FVector2D(Center.X + RotOff.X, Center.Y + RotOff.Y))) : Grade;
        const FVector WorldPos(Center.X + RotOff.X, Center.Y + RotOff.Y, PieceGroundZ + LocalPos.Z);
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
        SandboxCustomMesh("SM_DenseBrush", FVector(Center.X, Center.Y, BaseCenterZ), FRotator(0.0, BaseYaw, 0.0));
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
            const double TreeZ = IsNaturalValley() ? double(SurfaceZ(FVector2D(Center.X + RotOff.X, Center.Y + RotOff.Y))) : Grade;
            const FVector TreeBase(Center.X + RotOff.X, Center.Y + RotOff.Y, TreeZ);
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
        SandboxCustomMesh("SM_CamoNet", FVector(Center.X, Center.Y, BaseCenterZ), FRotator(0.0, BaseYaw, 0.0));
    }
    else if (Type == ERiverfrontConcealmentType::Cornfield)
    {
        // 5. Cornfield / Crop Rows: 4 walkable rows of 2.0m maize stalks with arching leaves, cobs, & golden tassels!
        SandboxCustomMesh("SM_Cornfield", FVector(Center.X, Center.Y, BaseCenterZ), FRotator(0.0, BaseYaw, 0.0));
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
    if (!IsSandbox() && !IsNaturalValley())
    {
        return;
    }
    ClearHouses();
    LowCover.Reset();
    ClearCoverSkirtDecals();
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
    for (auto& Pair : SandboxCoverBatches)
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
    if (IsNaturalValley())
    {
        PopulateNaturalValleyBattlefieldCover();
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
    Mist->SetFogDensity(0.0022f);
    Mist->SetFogHeightFalloff(0.18f);
    Mist->SetFogInscatteringColor(FLinearColor(0.54f, 0.64f, 0.73f));
    Mist->SetStartDistance(9200.0f);
    AtmosphericHeightFog = Mist;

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
    AtmosphericPostProcess = GradeVolume;

    ConfigureAtmosphericFog(FRiverfrontAtmosphericFogConfig::ForBiome(MapKind, SandboxSize));
}

void ARiverfrontEnvironment::BuildNaturalValleyLighting()
{
    UWorld* World = GetWorld();
    World->SpawnActor<ASkyAtmosphere>();

    // Dramatic late-afternoon cross-valley sun carves crisp relief across ground undulation,
    // road tire ruts, crater lips & dense Nanite foliage. Pure VSM clipmaps (no CSM split seam!).
    ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-19.5f, -54.0f, 0.0f));
    UDirectionalLightComponent* SunLight = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    SunLight->SetMobility(EComponentMobility::Movable);
    SunLight->SetAtmosphereSunLight(true);
    SunLight->SetIntensity(11.2f);
    SunLight->SetLightSourceAngle(0.75f);
    SunLight->SetUseTemperature(true);
    SunLight->SetTemperature(5250.0f);
    SunLight->bCastCloudShadows = false;
    SunLight->DynamicShadowDistanceMovableLight = 0.0f;
    SunLight->ContactShadowLength = 0.08f;
    SunLight->ContactShadowLengthInWS = false;

    ASkyLight* Sky = World->SpawnActor<ASkyLight>();
    USkyLightComponent* SkyComponent = Sky->GetLightComponent();
    SkyComponent->SetMobility(EComponentMobility::Movable);
    SkyComponent->SetIntensity(2.4f);
    SkyComponent->SetLowerHemisphereColor(FLinearColor(0.16f, 0.14f, 0.10f));
    SkyComponent->SetRealTimeCaptureEnabled(true);
    SkyComponent->SetCastShadows(true);
    SkyComponent->OcclusionMaxDistance = 450.0f;
    SkyComponent->MinOcclusion = 0.22f;

    AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0, 0, 120.0), FRotator::ZeroRotator);
    UExponentialHeightFogComponent* Mist = Fog->GetComponent();
    Mist->SetFogDensity(0.0042f);
    Mist->SetFogHeightFalloff(0.22f);
    Mist->SetFogInscatteringColor(FLinearColor(0.64f, 0.72f, 0.82f));
    Mist->SetStartDistance(6500.0f);
    Mist->SetVolumetricFog(true);
    AtmosphericHeightFog = Mist;

    AVolumetricCloud* Clouds = World->SpawnActor<AVolumetricCloud>();
    if (UVolumetricCloudComponent* Layer = Clouds->FindComponentByClass<UVolumetricCloudComponent>())
    {
        Layer->SetLayerBottomAltitude(2.8f);
        Layer->SetLayerHeight(3.6f);
    }

    APostProcessVolume* GradeVolume = World->SpawnActor<APostProcessVolume>();
    GradeVolume->bUnbound = true;
    GradeVolume->Settings.bOverride_DynamicGlobalIlluminationMethod = true;
    GradeVolume->Settings.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
    GradeVolume->Settings.bOverride_ReflectionMethod = true;
    GradeVolume->Settings.ReflectionMethod = EReflectionMethod::Lumen;
    GradeVolume->Settings.bOverride_AmbientOcclusionIntensity = true;
    GradeVolume->Settings.AmbientOcclusionIntensity = 0.68f;
    GradeVolume->Settings.bOverride_AmbientOcclusionRadius = true;
    GradeVolume->Settings.AmbientOcclusionRadius = 180.0f;
    GradeVolume->Settings.bOverride_AutoExposureBias = true;
    GradeVolume->Settings.AutoExposureBias = -0.15f;
    GradeVolume->Settings.bOverride_ColorSaturation = true;
    GradeVolume->Settings.ColorSaturation = FVector4(1.04f, 1.04f, 1.04f, 1.0f);
    GradeVolume->Settings.bOverride_VignetteIntensity = true;
    GradeVolume->Settings.VignetteIntensity = 0.16f;
    GradeVolume->Settings.bOverride_MotionBlurAmount = true;
    GradeVolume->Settings.MotionBlurAmount = 0.0f;
    AtmosphericPostProcess = GradeVolume;

    ConfigureAtmosphericFog(FRiverfrontAtmosphericFogConfig::ForBiome(MapKind, SandboxSize));
}

void ARiverfrontEnvironment::BuildAfghanVillageTerrain()
{
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> UVs;
    TArray<FLinearColor> Colors;
    TArray<int32> Indices;

    constexpr int32 CountX = 440;
    constexpr int32 CountY = 360;
    constexpr double Step = 1.5;
    for (int32 Row = 0; Row < CountY; ++Row)
    {
        const double Y = -270.0 + Row * Step;
        for (int32 Column = 0; Column < CountX; ++Column)
        {
            const double X = -330.0 + Column * Step;
            const float Z = VillageHeightWithPits(X, Y);
            Vertices.Emplace(X * Metre, Y * Metre, Z * Metre);
            const double DX = (VillageHeightWithPits(X + 0.45, Y) - VillageHeightWithPits(X - 0.45, Y)) / 0.9;
            const double DY = (VillageHeightWithPits(X, Y + 0.45) - VillageHeightWithPits(X, Y - 0.45)) / 0.9;
            Normals.Add(FVector(-DX, -DY, 1.0).GetSafeNormal());
            UVs.Emplace(X / 2.0, Y / 2.0);

            const double Noise = FMath::PerlinNoise2D(FVector2D(X * 0.055, Y * 0.055));
            const double Fine = FMath::PerlinNoise2D(FVector2D(X * 0.22, Y * 0.22));
            const double Patch = FMath::PerlinNoise2D(FVector2D(X * 0.016 + 2.3, Y * 0.016 - 1.1));
            const double StreamDist = FMath::Abs(Y - VillageStreamCenterY(X));
            const double Irrigated = (1.0 - Ease(4.0, 26.0, StreamDist)) * (1.0 - Ease(120.0, 145.0, FMath::Abs(X)));
            const double RoadY = VillageRoadCenterY(X);
            const double RoadEdge = FMath::PerlinNoise2D(FVector2D(X * 0.14, Y * 0.14)) * 0.55;
            const double InRoad = (1.0 - Ease(2.5, 4.1, FMath::Abs(Y - RoadY) + RoadEdge)) * (1.0 - Ease(126.0, 140.0, FMath::Abs(X)));
            const double InBridgeSpur = (FMath::Abs(X - 18.0) < 3.4 && Y < RoadY && Y > -56.0) ? 0.85 : 0.0;
            const double DirtRoad = FMath::Max(InRoad, InBridgeSpur);
            const double DitchDark = Ease(0.14, 0.58, Grade - Z) * (1.0 - Ease(130.0, 145.0, FMath::Abs(X)));
            const double RockSlope = Ease(3.5, 20.0, Z - Grade);

            const FLinearColor DryDesert(0.75f + Noise * 0.10f + Fine * 0.05f, 0.63f + Patch * 0.08f + Fine * 0.04f, 0.44f + Noise * 0.06f);
            const FLinearColor ValleyOasis(0.42f + Noise * 0.11f, 0.54f + Patch * 0.10f, 0.27f + Fine * 0.04f);
            const FLinearColor DirtTrack(0.56f + Fine * 0.08f, 0.46f + Noise * 0.07f, 0.31f + Fine * 0.05f);
            const FLinearColor DampDitch(0.28f + Fine * 0.05f, 0.23f + Noise * 0.04f, 0.16f);
            const FLinearColor MountainRock(0.45f + Noise * 0.09f + Fine * 0.05f, 0.41f + Noise * 0.08f, 0.36f + Patch * 0.06f);
            FLinearColor VertexCol = FMath::Lerp(DryDesert, ValleyOasis, Irrigated * 0.74);
            VertexCol = FMath::Lerp(VertexCol, DirtTrack, DirtRoad * 0.88);
            VertexCol = FMath::Lerp(VertexCol, DampDitch, DitchDark * 0.86);
            VertexCol = FMath::Lerp(VertexCol, MountainRock, RockSlope * 0.88);
            Colors.Add(VertexCol);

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

    // Winding shallow mountain stream / wadi
    Vertices.Reset();
    Normals.Reset();
    UVs.Reset();
    Colors.Reset();
    Indices.Reset();
    constexpr int32 StreamRows = 11;
    for (int32 Column = 0; Column < CountX; ++Column)
    {
        const double X = -330.0 + Column * Step;
        const double CenterY = VillageStreamCenterY(X);
        for (int32 Row = 0; Row < StreamRows; ++Row)
        {
            const double V = Row / double(StreamRows - 1);
            const double Y = CenterY + (V * 2.0 - 1.0) * 6.5;
            Vertices.Emplace(X * Metre, Y * Metre, 142.0);
            Normals.Add(FVector::UpVector);
            UVs.Emplace(X * 0.18, Y * 0.18);
            const double Mid = 1.0 - FMath::Abs(V * 2.0 - 1.0);
            Colors.Add(FMath::Lerp(FLinearColor(0.32f, 0.38f, 0.31f), FLinearColor(0.15f, 0.25f, 0.22f), Mid));
            if (Column + 1 < CountX && Row + 1 < StreamRows)
            {
                const int32 I = Column * StreamRows + Row;
                Indices.Append({I, I + 1, I + StreamRows, I + StreamRows, I + 1, I + StreamRows + 1});
            }
        }
    }
    Water->CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, UVs, Colors, Tangents, false);
    Water->SetMaterial(0, GetSurface("Water"));

    // Shallow glistening drainage water in the bottom of both roadside drainage ditches!
    for (int32 SideIdx = 0; SideIdx < 2; ++SideIdx)
    {
        const double SideSign = (SideIdx == 0) ? 1.0 : -1.0;
        Vertices.Reset();
        Normals.Reset();
        UVs.Reset();
        Colors.Reset();
        Indices.Reset();
        constexpr int32 DitchCols = 166;
        constexpr int32 DitchRows = 5;
        for (int32 Col = 0; Col < DitchCols; ++Col)
        {
            const double X = -124.0 + Col * 1.5;
            const double CenterY = VillageRoadCenterY(X) + SideSign * 6.4;
            for (int32 Row = 0; Row < DitchRows; ++Row)
            {
                const double V = Row / double(DitchRows - 1);
                const double Y = CenterY + (V * 2.0 - 1.0) * 1.25;
                Vertices.Emplace(X * Metre, Y * Metre, 128.0);
                Normals.Add(FVector::UpVector);
                UVs.Emplace(X * 0.25, Y * 0.25);
                const double Mid = 1.0 - FMath::Abs(V * 2.0 - 1.0);
                Colors.Add(FMath::Lerp(FLinearColor(0.24f, 0.29f, 0.25f), FLinearColor(0.14f, 0.24f, 0.26f), Mid));
                if (Col + 1 < DitchCols && Row + 1 < DitchRows)
                {
                    const int32 I = Col * DitchRows + Row;
                    Indices.Append({I, I + DitchRows, I + 1, I + DitchRows, I + DitchRows + 1, I + 1});
                }
            }
        }
        Water->CreateMeshSection_LinearColor(SideIdx + 1, Vertices, Indices, Normals, UVs, Colors, Tangents, false);
        Water->SetMaterial(SideIdx + 1, GetSurface("Water"));
    }

    // Flush-conforming winding stone/gravel road ribbon (inherits M_Gravel texture + uneven organic edges)
    if (VillageRoad && FoxholePits.IsEmpty())
    {
        Vertices.Reset();
        Normals.Reset();
        UVs.Reset();
        Colors.Reset();
        Indices.Reset();
        constexpr int32 RoadCols = 186;
        constexpr int32 RoadRows = 9;
        for (int32 Col = 0; Col < RoadCols; ++Col)
        {
            const double X = -138.0 + Col * 1.5;
            const double CenterY = VillageRoadCenterY(X);
            const double EdgeWobble = FMath::PerlinNoise2D(FVector2D(X * 0.14, 1.7)) * 0.55;
            const double HalfW = 3.55 + EdgeWobble;
            for (int32 Row = 0; Row < RoadRows; ++Row)
            {
                const double V = Row / double(RoadRows - 1);
                const double Y = CenterY + (V * 2.0 - 1.0) * HalfW;
                const double Z = VillageHeight(X, Y) + 0.065;
                Vertices.Emplace(X * Metre, Y * Metre, Z * Metre);
                Normals.Add(FVector::UpVector);
                UVs.Emplace(X * 0.32, Y * 0.32);
                const double Rut = 1.0 - FMath::Abs(V * 2.0 - 1.0);
                Colors.Add(FLinearColor(0.84f - Rut * 0.12f, 0.78f - Rut * 0.10f, 0.66f - Rut * 0.08f));
                if (Col + 1 < RoadCols && Row + 1 < RoadRows)
                {
                    const int32 I = Col * RoadRows + Row;
                    Indices.Append({I, I + 1, I + RoadRows, I + RoadRows, I + 1, I + RoadRows + 1});
                }
            }
        }
        VillageRoad->CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, UVs, Colors, Tangents, false);
        VillageRoad->SetMaterial(0, GetSurface("Gravel"));
    }
}

void ARiverfrontEnvironment::AddVillageHouse(FVector2D Center, FVector2D Size, double HeightM, FName WallSurface, bool bSecondStory, FRandomStream& Rng)
{
    const FBox2D Bounds(Center - Size * 0.5, Center + Size * 0.5);
    Obstacles.Add(Bounds);

    if (CoverPropMeshes.Contains(TEXT("SM_AfghanHouse")))
    {
        const FVector Scale(Size.X / 8.0, Size.Y / 6.0, HeightM / 3.4);
        const double Yaw = (Rng.FRand() > 0.5f) ? 0.0 : 180.0;
        SandboxCustomMesh(TEXT("SM_AfghanHouse"), {Center.X, Center.Y, Grade}, FRotator(0.0, Yaw, 0.0), Scale);
        if (bSecondStory)
        {
            const FVector UpperScale(Scale.X * 0.56, Scale.Y * 0.60, 0.72);
            SandboxCustomMesh(TEXT("SM_AfghanHouse"),
                {Center.X - Size.X * 0.14, Center.Y + Size.Y * 0.08, Grade + HeightM * 0.92},
                FRotator(0.0, Yaw + 90.0, 0.0), UpperScale);
        }
        return;
    }

    // Fallback primitive house
    Box(WallSurface, {Center.X, Center.Y, Grade + HeightM * 0.5}, {Size.X, Size.Y, HeightM});
    // Stone foundation plinth (extends 0.65m into ground so houses on ditch/slope edges never overhang)
    Box("Stone", {Center.X, Center.Y, Grade - 0.12}, {Size.X + 0.24, Size.Y + 0.24, 0.96});
    // Flat roof parapet rim
    const double ParapetZ = Grade + HeightM + 0.22;
    Box("AdobeLight", {Center.X, Center.Y - Size.Y * 0.5 + 0.18, ParapetZ}, {Size.X, 0.34, 0.44});
    Box("AdobeLight", {Center.X, Center.Y + Size.Y * 0.5 - 0.18, ParapetZ}, {Size.X, 0.34, 0.44});
    Box("AdobeLight", {Center.X - Size.X * 0.5 + 0.18, Center.Y, ParapetZ}, {0.34, Size.Y - 0.6, 0.44});
    Box("AdobeLight", {Center.X + Size.X * 0.5 - 0.18, Center.Y, ParapetZ}, {0.34, Size.Y - 0.6, 0.44});
    Box("AdobeDark", {Center.X, Center.Y, Grade + HeightM - 0.04}, {Size.X - 0.5, Size.Y - 0.5, 0.10});

    // Projecting cedar roof vigas (beams) along E-W walls
    for (double X = Center.X - Size.X * 0.40; X <= Center.X + Size.X * 0.40; X += 1.35)
    {
        Piece(ERiverShape::Cylinder, "Timber", {X, Center.Y, Grade + HeightM - 0.28},
            {0.14, 0.14, Size.Y + 0.72}, FRotator(90.0, 90.0, 0.0));
    }

    // Wooden door & dark recessed windows
    const double DoorX = Center.X + Rng.FRandRange(-Size.X * 0.20, Size.X * 0.20);
    Box("Timber", {DoorX, Center.Y - Size.Y * 0.5 - 0.03, Grade + 1.05}, {1.05, 0.10, 2.05});
    for (const double Side : {-1.0, 1.0})
    {
        Box("Dark", {Center.X + Side * Size.X * 0.26, Center.Y + Size.Y * 0.5 + 0.02, Grade + HeightM * 0.55}, {0.95, 0.08, 0.90});
        Box("Timber", {Center.X + Side * Size.X * 0.26, Center.Y + Size.Y * 0.5 + 0.03, Grade + HeightM * 0.55 + 0.52}, {1.12, 0.12, 0.10});
    }

    if (bSecondStory)
    {
        const FVector2D UpperSize(Size.X * 0.56, Size.Y * 0.62);
        const FVector2D UpperCenter(Center.X - Size.X * 0.14, Center.Y + Size.Y * 0.10);
        const double UpperBase = Grade + HeightM;
        const double UpperH = 2.65;
        Box("AdobeLight", {UpperCenter.X, UpperCenter.Y, UpperBase + UpperH * 0.5}, {UpperSize.X, UpperSize.Y, UpperH});
        Box("Adobe", {UpperCenter.X, UpperCenter.Y - UpperSize.Y * 0.5 + 0.15, UpperBase + UpperH + 0.18}, {UpperSize.X, 0.28, 0.36});
        Box("Adobe", {UpperCenter.X, UpperCenter.Y + UpperSize.Y * 0.5 - 0.15, UpperBase + UpperH + 0.18}, {UpperSize.X, 0.28, 0.36});
        Box("Dark", {UpperCenter.X, UpperCenter.Y - UpperSize.Y * 0.5 - 0.02, UpperBase + 1.25}, {0.9, 0.08, 1.0});
    }
}

void ARiverfrontEnvironment::AddVillageCompound(FVector2D Center, FVector2D Size, FName WallSurface, int32 GateSide, bool bWatchtower, FRandomStream& Rng)
{
    // Packed-earth courtyard floor
    Lot(Center, Size - FVector2D(0.8, 0.8), "Sand");

    const double WallH = 2.35;
    const double Thick = 0.58;
    const double GateHalf = 2.25;
    auto AddWallSeg = [&](FVector2D SegCenter, FVector2D SegSize)
    {
        if (SegSize.X < 0.3 || SegSize.Y < 0.3)
        {
            return;
        }
        Obstacles.Emplace(SegCenter - SegSize * 0.5, SegCenter + SegSize * 0.5);
        if (CoverPropMeshes.Contains(TEXT("SM_AfghanWallSegment")))
        {
            const bool bLongX = SegSize.X >= SegSize.Y;
            const double Len = bLongX ? SegSize.X : SegSize.Y;
            const double Yaw = bLongX ? 0.0 : 90.0;
            const int32 Tiles = FMath::Max(1, FMath::RoundToInt(Len / 6.0));
            const double TileLen = Len / double(Tiles);
            const FVector2D Dir = bLongX ? FVector2D(1.0, 0.0) : FVector2D(0.0, 1.0);
            for (int32 t = 0; t < Tiles; ++t)
            {
                const double Off = ((t + 0.5) / double(Tiles) - 0.5) * Len;
                const FVector2D P = SegCenter + Dir * Off;
                SandboxCustomMesh(TEXT("SM_AfghanWallSegment"), {P.X, P.Y, Grade},
                    FRotator(0.0, Yaw, 0.0), FVector(TileLen / 6.0, 1.0, 1.0));
            }
            return;
        }
        Box(WallSurface, {SegCenter.X, SegCenter.Y, Grade + WallH * 0.5}, {SegSize.X, SegSize.Y, WallH});
        Box("AdobeLight", {SegCenter.X, SegCenter.Y, Grade + WallH + 0.08}, {SegSize.X + 0.10, SegSize.Y + 0.10, 0.16});
    };

    const double HalfX = Size.X * 0.5;
    const double HalfY = Size.Y * 0.5;
    // West wall (GateSide == 0) & East wall (GateSide == 1)
    for (int32 SideIdx = 0; SideIdx < 2; ++SideIdx)
    {
        const double X = Center.X + (SideIdx == 0 ? -HalfX : HalfX);
        if (GateSide == SideIdx)
        {
            const double SegLen = HalfY - GateHalf;
            AddWallSeg({X, Center.Y - HalfY + SegLen * 0.5}, {Thick, SegLen});
            AddWallSeg({X, Center.Y + HalfY - SegLen * 0.5}, {Thick, SegLen});
        }
        else
        {
            AddWallSeg({X, Center.Y}, {Thick, Size.Y});
        }
    }
    // South wall (GateSide == 2) & North wall (GateSide == 3)
    for (int32 SideIdx = 0; SideIdx < 2; ++SideIdx)
    {
        const double Y = Center.Y + (SideIdx == 0 ? -HalfY : HalfY);
        if (GateSide == SideIdx + 2)
        {
            const double SegLen = HalfX - GateHalf;
            AddWallSeg({Center.X - HalfX + SegLen * 0.5, Y}, {SegLen, Thick});
            AddWallSeg({Center.X + HalfX - SegLen * 0.5, Y}, {SegLen, Thick});
        }
        else
        {
            AddWallSeg({Center.X, Y}, {Size.X, Thick});
        }
    }

    // Corner mud-brick buttress pillars
    for (const double SX : {-1.0, 1.0})
    {
        for (const double SY : {-1.0, 1.0})
        {
            const bool bTowerCorner = bWatchtower && SX < 0.0 && SY > 0.0;
            const double TH = bTowerCorner ? 5.2 : 3.05;
            const double TR = bTowerCorner ? 1.55 : 0.72;
            const FVector2D CornerPos(Center.X + SX * HalfX, Center.Y + SY * HalfY);
            Piece(ERiverShape::Cylinder, WallSurface, {CornerPos.X, CornerPos.Y, Grade + TH * 0.5}, {TR * 2.0, TR * 2.0, TH});
            Piece(ERiverShape::Cylinder, "AdobeLight", {CornerPos.X, CornerPos.Y, Grade + TH + 0.12}, {TR * 2.15, TR * 2.15, 0.24});
            if (bTowerCorner)
            {
                Obstacles.Emplace(CornerPos - FVector2D(TR, TR), CornerPos + FVector2D(TR, TR));
                Box("Timber", {CornerPos.X, CornerPos.Y, Grade + TH - 0.65}, {TR * 2.25, TR * 2.25, 0.14});
            }
        }
    }

    // Interior adobe house(s) tucked away from the gate
    const FVector2D HouseOffset(GateSide == 0 ? Size.X * 0.18 : (GateSide == 1 ? -Size.X * 0.18 : 0.0),
        GateSide == 2 ? Size.Y * 0.16 : (GateSide == 3 ? -Size.Y * 0.16 : 0.0));
    AddVillageHouse(Center + HouseOffset, {FMath::Min(8.5, Size.X * 0.42), FMath::Min(6.5, Size.Y * 0.36)},
        3.15, WallSurface == "Adobe" ? FName("AdobeLight") : FName("Adobe"), bWatchtower, Rng);
}

void ARiverfrontEnvironment::AddVillageMosque(FVector2D Center)
{
    Lot(Center, {20.0, 18.0}, "Gravel");
    const FBox2D HallBounds(Center + FVector2D(-5.5, -2.5), Center + FVector2D(5.5, 6.5));
    Obstacles.Add(HallBounds);

    // Whitewashed prayer hall
    const FVector2D HallCenter(Center.X, Center.Y + 2.0);
    Box("MosqueWhite", {HallCenter.X, HallCenter.Y, Grade + 2.2}, {11.0, 9.0, 4.4});
    Box("AdobeLight", {HallCenter.X, HallCenter.Y, Grade + 4.55}, {11.4, 9.4, 0.30});
    // Central dome
    Piece(ERiverShape::Cylinder, "MosqueWhite", {HallCenter.X, HallCenter.Y, Grade + 5.15}, {4.8, 4.8, 1.1});
    Piece(ERiverShape::Sphere, "MosqueWhite", {HallCenter.X, HallCenter.Y, Grade + 5.75}, {4.5, 4.5, 3.6});
    Piece(ERiverShape::Cylinder, "BazaarOchre", {HallCenter.X, HallCenter.Y, Grade + 7.85}, {0.22, 0.22, 0.85});

    // Slender minaret tower on the SW corner
    const FVector2D MinaretPos(Center.X - 6.8, Center.Y - 4.2);
    Obstacles.Emplace(MinaretPos - FVector2D(1.5, 1.5), MinaretPos + FVector2D(1.5, 1.5));
    Box("AdobeLight", {MinaretPos.X, MinaretPos.Y, Grade + 1.6}, {2.8, 2.8, 3.2});
    Piece(ERiverShape::Cylinder, "MosqueWhite", {MinaretPos.X, MinaretPos.Y, Grade + 7.2}, {2.1, 2.1, 8.8});
    Piece(ERiverShape::Cylinder, "Timber", {MinaretPos.X, MinaretPos.Y, Grade + 10.6}, {2.65, 2.65, 0.35});
    Piece(ERiverShape::Sphere, "BazaarOchre", {MinaretPos.X, MinaretPos.Y, Grade + 12.1}, {1.85, 1.85, 2.1});

    // Low courtyard perimeter wall with wide south entrance
    AddVillageLowWall({Center.X - 6.0, Center.Y - 7.8}, 6.0, false, "MosqueWhite");
    AddVillageLowWall({Center.X + 6.0, Center.Y - 7.8}, 6.0, false, "MosqueWhite");
}

void ARiverfrontEnvironment::AddVillageBazaarStall(FVector2D Center, bool bNorthSouth, FName AwningSurface)
{
    const FVector2D Size = bNorthSouth ? FVector2D(2.8, 5.2) : FVector2D(5.2, 2.8);
    Obstacles.Emplace(Center - Size * 0.45, Center + Size * 0.45);
    for (const double SX : {-1.0, 1.0})
    {
        for (const double SY : {-1.0, 1.0})
        {
            Piece(ERiverShape::Cylinder, "Timber",
                {Center.X + SX * (Size.X * 0.44), Center.Y + SY * (Size.Y * 0.44), Grade + 1.25},
                {0.14, 0.14, 2.5});
        }
    }
    const FRotator Tilt = bNorthSouth ? FRotator(0.0, 0.0, 8.0) : FRotator(8.0, 0.0, 0.0);
    Box(AwningSurface, {Center.X, Center.Y, Grade + 2.48}, {Size.X + 0.5, Size.Y + 0.5, 0.12}, Tilt);
    Box("Timber", {Center.X - Size.X * 0.18, Center.Y, Grade + 0.45}, {0.95, 1.25, 0.90});
    Box("Adobe", {Center.X + Size.X * 0.20, Center.Y + 0.3, Grade + 0.38}, {0.85, 0.85, 0.76});
}

void ARiverfrontEnvironment::AddVillageLowWall(FVector2D Center, double LengthM, bool bNorthSouth, FName Surface)
{
    const FVector2D Size = bNorthSouth ? FVector2D(0.54, LengthM) : FVector2D(LengthM, 0.54);
    const FBox2D Bounds(Center - Size * 0.5, Center + Size * 0.5);
    LowCover.Add(Bounds);
    Box(Surface, {Center.X, Center.Y, Grade + 0.56}, {Size.X, Size.Y, 1.12});
    Box("AdobeLight", {Center.X, Center.Y, Grade + 1.15}, {Size.X + 0.08, Size.Y + 0.08, 0.10});
}

void ARiverfrontEnvironment::AddVillageCover(FVector2D Center, bool bNorthSouth, ERiverfrontCoverType Type, int32 FacingSign)
{
    FRiverfrontCoverEntry Entry;
    Entry.Center = Center;
    Entry.bNorthSouth = bNorthSouth;
    Entry.FacingSign = (FacingSign >= 0) ? 1 : -1;
    Entry.Type = Type;
    if (Type == ERiverfrontCoverType::SandbagEmplacement)
    {
        Entry.Size = bNorthSouth ? FVector2D(1.05, 5.4) : FVector2D(5.4, 1.05);
        Entry.SmallArmsMult = 0.42f;
        Entry.BlastMult = 0.85f;
        Entry.HeightM = 1.15f;
        Entry.MaxHitPoints = 3;
    }
    else if (Type == ERiverfrontCoverType::HescoBastion)
    {
        Entry.Size = bNorthSouth ? FVector2D(1.35, 6.2) : FVector2D(6.2, 1.35);
        Entry.SmallArmsMult = 0.28f;
        Entry.BlastMult = 0.50f;
        Entry.HeightM = 1.55f;
        Entry.MaxHitPoints = 6;
    }
    else if (Type == ERiverfrontCoverType::RubblePile)
    {
        Entry.Size = bNorthSouth ? FVector2D(1.55, 5.4) : FVector2D(5.4, 1.55);
        Entry.SmallArmsMult = 0.44f;
        Entry.BlastMult = 0.65f;
        Entry.bOmnidirectional = true;
        Entry.HeightM = 1.10f;
    }
    else if (Type == ERiverfrontCoverType::HiluxWreck)
    {
        Entry.Size = bNorthSouth ? FVector2D(2.15, 4.9) : FVector2D(4.9, 2.15);
        Entry.SmallArmsMult = 0.34f;
        Entry.BlastMult = 0.60f;
        Entry.bOmnidirectional = true;
        Entry.HeightM = 1.48f;
    }
    else
    {
        Entry.Size = bNorthSouth ? FVector2D(0.84, 6.0) : FVector2D(6.0, 0.84);
        Entry.SmallArmsMult = 0.32f;
        Entry.BlastMult = 0.55f;
        Entry.HeightM = 1.20f;
        Entry.MaxHitPoints = 5;
    }
    Entry.HitPoints = Entry.MaxHitPoints;
    Entry.Bounds = FBox2D(Center - Entry.Size * 0.5, Center + Entry.Size * 0.5);
    LowCover.Add(Entry.Bounds);
    CoverEntries.Add(Entry);
    EmitCoverEntryVisuals(Entry);
}

void ARiverfrontEnvironment::AddVillageConcealment(FVector2D Center, bool bNorthSouth, ERiverfrontConcealmentType Type)
{
    FRiverfrontConcealmentEntry Entry;
    Entry.Center = Center;
    Entry.Type = Type;
    if (Type == ERiverfrontConcealmentType::Cornfield)
    {
        Entry.Radius = 4.6;
        Entry.DetectionMult = 0.42f;
        Entry.SmallArmsAimMult = 0.72f;
        Entry.bBlocksLOSThrough = true;
        Entry.bSlowsMovement = true;
        Entry.Bounds = FBox2D(Center - FVector2D(4.6, 4.6), Center + FVector2D(4.6, 4.6));
        SandboxCustomMesh(TEXT("Cornfield"), {Center.X, Center.Y, Grade}, FRotator(0.0, bNorthSouth ? 0.0 : 90.0, 0.0), FVector(1.0));
    }
    else if (Type == ERiverfrontConcealmentType::DenseBrush)
    {
        Entry.Radius = 3.6;
        Entry.DetectionMult = 0.50f;
        Entry.SmallArmsAimMult = 0.78f;
        Entry.bSlowsMovement = true;
        Entry.Bounds = FBox2D(Center - FVector2D(3.6, 3.6), Center + FVector2D(3.6, 3.6));
        SandboxCustomMesh(TEXT("DenseBrush"), {Center.X, Center.Y, Grade}, FRotator(0.0, bNorthSouth ? 0.0 : 90.0, 0.0), FVector(1.0));
    }
    else
    {
        Entry.Radius = 3.2;
        Entry.DetectionMult = 0.55f;
        Entry.SmallArmsAimMult = 0.80f;
        Entry.Bounds = FBox2D(Center - FVector2D(3.2, 3.2), Center + FVector2D(3.2, 3.2));
        FRandomStream Rng(FMath::RoundToInt(Center.X * 13.0 + Center.Y * 29.0));
        const bool bHasGrass = CoverPropMeshes.Contains(TEXT("SM_DryGrassClump"));
        for (int32 i = 0; i < 12; ++i)
        {
            const double Angle = Rng.FRandRange(0.0f, 360.0f);
            const double Dist = Rng.FRandRange(0.2f, 2.8f);
            const FVector2D P = Center + FVector2D(FMath::Cos(FMath::DegreesToRadians(Angle)), FMath::Sin(FMath::DegreesToRadians(Angle))) * Dist;
            const double PZ = VillageHeight(P.X, P.Y);
            if (bHasGrass)
            {
                const double Sc = Rng.FRandRange(0.75f, 1.35f);
                SandboxCustomMesh(TEXT("SM_DryGrassClump"), {P.X, P.Y, PZ}, FRotator(0.0, Angle, 0.0), FVector(Sc));
            }
            else
            {
                SandboxPropPiece(ERiverShape::Cone, "Leaf", {P.X, P.Y, PZ + 0.45}, {0.34, 0.34, 0.90}, FRotator(0.0, Angle, 0.0));
            }
        }
    }
    ConcealmentEntries.Add(Entry);
}

void ARiverfrontEnvironment::BuildAfghanVillage()
{
    FRandomStream Rng(20261204);

    // 1. Main winding dirt road is sculpted & painted directly into the terrain + VillageRoad stone mesh!
    // Place concrete drainage culvert pipes with dry-stone headwalls where roadside drains cross under the road
    if (CoverPropMeshes.Contains(TEXT("SM_ConcreteCulvert")))
    {
        for (const double CX : {-76.0, -22.0, 36.0, 78.0})
        {
            const double CY = VillageRoadCenterY(CX);
            const double SlopeY = (VillageRoadCenterY(CX + 1.0f) - VillageRoadCenterY(CX - 1.0f)) * 0.5;
            const double RoadYaw = FMath::RadiansToDegrees(FMath::Atan2(SlopeY, 1.0));
            SandboxCustomMesh(TEXT("SM_ConcreteCulvert"), {CX, CY, Grade - 1.15}, FRotator(0.0, RoadYaw, 0.0), FVector(1.0));
        }
    }
    Box("Sand", {6.0, 10.5, Grade - 0.06}, {14.0, 16.0, 0.10});
    Box("Sand", {44.0, -56.0, Grade - 0.06}, {50.0, 6.8, 0.10});

    // 2. Stone & timber bridge crossing the wadi at X = 18
    const double BridgeStreamY = VillageStreamCenterY(18.0f);
    const double DeckZ = Grade + 0.45;
    Box("Stone", {18.0, BridgeStreamY, DeckZ - 0.34}, {7.4, 14.4, 0.68});
    Box("Timber", {18.0, BridgeStreamY, DeckZ - 0.02}, {6.4, 14.0, 0.14});
    for (const double Side : {-1.0, 1.0})
    {
        Box("Stone", {18.0 + Side * 3.45, BridgeStreamY, DeckZ + 0.38}, {0.55, 14.2, 0.76});
        for (const double PierY : {BridgeStreamY - 4.2, BridgeStreamY + 4.2})
        {
            Box("Stone", {18.0 + Side * 2.6, PierY, 1.35}, {1.6, 1.8, 2.1});
        }
    }

    // 3. Gravel ford markers & riverbank boulders at X = -48
    const double FordY = VillageStreamCenterY(-48.0f);
    for (const double Side : {-1.0, 1.0})
    {
        Box("Stone", {-48.0 + Side * 5.2, FordY - 4.8, 1.65}, {1.2, 1.1, 0.75}, FRotator(0.0, 18.0 * Side, 0.0));
        Box("Stone", {-48.0 + Side * 5.2, FordY + 4.8, 1.65}, {1.2, 1.1, 0.75}, FRotator(0.0, -14.0 * Side, 0.0));
    }

    // 4. Six authentic mud-brick Qala compounds across the valley
    AddVillageCompound({-68.0, 22.0}, {22.0, 18.0}, "Adobe", 1, false, Rng);
    AddVillageCompound({-74.0, -48.0}, {20.0, 16.0}, "AdobeLight", 3, false, Rng);
    AddVillageCompound({-24.0, 34.0}, {24.0, 20.0}, "Adobe", 2, true, Rng);
    AddVillageCompound({66.0, 22.0}, {26.0, 22.0}, "Adobe", 0, true, Rng);
    AddVillageCompound({96.0, -14.0}, {20.0, 18.0}, "AdobeLight", 0, false, Rng);
    AddVillageCompound({58.0, -60.0}, {22.0, 18.0}, "AdobeDark", 3, false, Rng);

    // Standalone roadside mud-brick outbuildings
    AddVillageHouse({-36.0, -11.0}, {7.5, 5.5}, 2.95, "AdobeLight", false, Rng);
    AddVillageHouse({34.0, 13.5}, {8.0, 6.0}, 3.10, "Adobe", false, Rng);

    // 5. Central Village Mosque & Minaret landmark
    AddVillageMosque({6.0, 24.0});

    // 6. Bazaar Market Stalls along the central road
    AddVillageBazaarStall({-14.0, 7.2}, false, "BazaarBlue");
    AddVillageBazaarStall({-5.5, 7.2}, false, "BazaarOchre");
    AddVillageBazaarStall({14.0, 7.2}, false, "BazaarCrimson");
    AddVillageBazaarStall({-10.0, -7.2}, false, "BazaarOchre");
    AddVillageBazaarStall({2.0, -7.2}, false, "BazaarBlue");
    AddVillageBazaarStall({28.0, 6.8}, false, "BazaarCrimson");

    // 7. Low mud-brick garden walls & tactical cover positions
    AddVillageLowWall({-52.0, 9.0}, 10.0, false, "Adobe");
    AddVillageLowWall({-34.0, 10.5}, 8.5, false, "AdobeLight");
    AddVillageLowWall({42.0, -9.5}, 9.5, false, "Adobe");
    AddVillageLowWall({78.0, 6.5}, 9.0, false, "AdobeLight");

    // Western Coalition approach checkpoint & cover
    AddVillageCover({-102.0, 5.5}, true, ERiverfrontCoverType::HescoBastion, +1);
    AddVillageCover({-102.0, -5.5}, true, ERiverfrontCoverType::HescoBastion, +1);
    AddVillageCover({-84.0, 2.5}, true, ERiverfrontCoverType::JerseyWall, +1);
    AddVillageCover({-54.0, -4.5}, true, ERiverfrontCoverType::SandbagEmplacement, +1);

    // Mid-valley & eastern Opfor ambush cover
    AddVillageCover({25.0, -10.5}, true, ERiverfrontCoverType::HiluxWreck, -1);
    AddVillageCover({38.0, 2.0}, true, ERiverfrontCoverType::SandbagEmplacement, -1);
    AddVillageCover({46.0, 14.0}, true, ERiverfrontCoverType::SandbagEmplacement, -1);
    AddVillageCover({32.0, -44.0}, true, ERiverfrontCoverType::SandbagEmplacement, -1);
    AddVillageCover({50.0, -14.0}, false, ERiverfrontCoverType::RubblePile, -1);

    // 8. Irrigated terraced fields, roadside ditch brush, tall grass & rocky gulley boulders
    for (const FVector2D& FieldPos : {
        FVector2D(-88.0, -14.0), FVector2D(-62.0, -14.0), FVector2D(-16.0, -44.0),
        FVector2D(42.0, -42.0), FVector2D(82.0, -48.0), FVector2D(92.0, 26.0),
        FVector2D(-40.0, -48.0), FVector2D(72.0, 44.0)})
    {
        AddVillageConcealment(FieldPos, true, ERiverfrontConcealmentType::Cornfield);
    }
    for (const FVector2D& BrushPos : {
        FVector2D(-94.0, 16.0), FVector2D(-42.0, -34.0), FVector2D(-4.0, -34.0),
        FVector2D(28.0, -34.0), FVector2D(76.0, -32.0), FVector2D(44.0, 34.0),
        FVector2D(-72.0, -9.0), FVector2D(-26.0, -10.0), FVector2D(52.0, -9.0),
        FVector2D(98.0, 10.0), FVector2D(-16.0, 52.0), FVector2D(102.0, -38.0)})
    {
        AddVillageConcealment(BrushPos, false, ERiverfrontConcealmentType::DenseBrush);
    }
    for (const FVector2D& GrassPos : {
        FVector2D(-92.0, 8.0), FVector2D(-66.0, -8.5), FVector2D(-38.0, -18.0),
        FVector2D(-12.0, -24.0), FVector2D(12.0, -19.0), FVector2D(38.0, -19.0),
        FVector2D(66.0, -19.0), FVector2D(90.0, -24.0), FVector2D(-90.0, 42.0),
        FVector2D(86.0, 42.0), FVector2D(-18.0, -56.0)})
    {
        AddVillageConcealment(GrassPos, true, ERiverfrontConcealmentType::TallGrass);
    }
    // Scattered natural sculpted boulders along wadi banks, ditches, gulleys & mountain foothills
    FRandomStream RockRng(7319);
    const bool bHasBoulder = CoverPropMeshes.Contains(TEXT("SM_AfghanBoulder"));
    for (int32 r = 0; r < 72; ++r)
    {
        const double RX = RockRng.FRandRange(-132.0f, 132.0f);
        double RY = 0.0;
        if (r < 32)
        {
            RY = VillageStreamCenterY(RX) + (RockRng.FRand() > 0.5f ? 1.0 : -1.0) * RockRng.FRandRange(4.8f, 10.5f);
        }
        else if (r < 54)
        {
            RY = VillageRoadCenterY(RX) + (RockRng.FRand() > 0.5f ? 1.0 : -1.0) * RockRng.FRandRange(7.8f, 11.5f);
        }
        else
        {
            RY = (RockRng.FRand() > 0.5f ? 1.0 : -1.0) * RockRng.FRandRange(62.0f, 108.0f);
        }
        const double RZ = VillageHeight(RX, RY);
        if (RZ > 1.05 && CanMoveTo({RX, RY}, 0.5f))
        {
            const double Sc = RockRng.FRandRange(0.45f, 1.35f);
            if (bHasBoulder)
            {
                SandboxCustomMesh(TEXT("SM_AfghanBoulder"), {RX, RY, RZ - 0.08},
                    FRotator(RockRng.FRandRange(-8.0f, 8.0f), RockRng.FRandRange(0.0f, 360.0f), RockRng.FRandRange(-8.0f, 8.0f)),
                    FVector(Sc, Sc * RockRng.FRandRange(0.8f, 1.25f), Sc * RockRng.FRandRange(0.65f, 1.15f)));
            }
            else
            {
                Box("Stone", {RX, RY, RZ + 0.18}, {Sc, Sc * 0.9, Sc * 0.5}, FRotator(0.0, RockRng.FRandRange(0.0f, 360.0f), 0.0));
            }
        }
    }
    // Dense dry grass & scrub tufts along roadside ditch banks, irrigation canals & valley floor
    if (CoverPropMeshes.Contains(TEXT("SM_DryGrassClump")))
    {
        for (int32 g = 0; g < 160; ++g)
        {
            const double GX = RockRng.FRandRange(-126.0f, 126.0f);
            const double GY = (g < 95)
                ? (VillageRoadCenterY(GX) + (RockRng.FRand() > 0.5f ? 1.0 : -1.0) * RockRng.FRandRange(4.2f, 9.6f))
                : RockRng.FRandRange(-88.0f, 82.0f);
            const double GZ = VillageHeight(GX, GY);
            if (GZ > 0.95 && FMath::Abs(GY - VillageStreamCenterY(GX)) > 3.6)
            {
                const double Sc = RockRng.FRandRange(0.75f, 1.45f);
                SandboxCustomMesh(TEXT("SM_DryGrassClump"), {GX, GY, GZ},
                    FRotator(0.0, RockRng.FRandRange(0.0f, 360.0f), 0.0), FVector(Sc));
            }
        }
    }
    // Authentic rows of slender Afghan poplar trees lining the roadside drainage ditches & irrigation canals
    if (CoverPropMeshes.Contains(TEXT("SM_PoplarTree")))
    {
        for (double PX = -118.0; PX <= 116.0; PX += 7.5)
        {
            if (FMath::Abs(PX - 6.0) < 16.0 || FMath::Abs(PX + 36.0) < 7.0)
            {
                continue;
            }
            const double Side = (FMath::RoundToInt(PX) % 2 == 0) ? 1.0 : -1.0;
            const double PY = VillageRoadCenterY(PX) + Side * RockRng.FRandRange(8.6f, 10.2f);
            const double PZ = VillageHeight(PX, PY);
            if (PZ > 1.55 && CanMoveTo({PX, PY}, 0.8f))
            {
                const double Sc = RockRng.FRandRange(0.78f, 1.18f);
                SandboxCustomMesh(TEXT("SM_PoplarTree"), {PX, PY, PZ},
                    FRotator(0.0, RockRng.FRandRange(0.0f, 360.0f), 0.0), FVector(Sc));
            }
        }
        // Extra sparse poplars along the wadi & foothills
        for (int32 p = 0; p < 28; ++p)
        {
            const double PX = RockRng.FRandRange(-122.0f, 122.0f);
            const double PY = VillageStreamCenterY(PX) + (RockRng.FRand() > 0.5f ? 1.0 : -1.0) * RockRng.FRandRange(5.8f, 14.0f);
            const double PZ = VillageHeight(PX, PY);
            if (PZ > 1.60 && CanMoveTo({PX, PY}, 0.8f))
            {
                SandboxCustomMesh(TEXT("SM_PoplarTree"), {PX, PY, PZ},
                    FRotator(0.0, RockRng.FRandRange(0.0f, 360.0f), 0.0), FVector(RockRng.FRandRange(0.75f, 1.25f)));
            }
        }
    }
    for (const auto& Pair : Batches)
    {
        if (Pair.Value)
        {
            Pair.Value->BuildTreeIfOutdated(false, true);
        }
    }
    FlushSandboxPropBatches();
}

void ARiverfrontEnvironment::BuildAfghanVillageVegetation()
{
    FRandomStream Rng(49281);
    if (!DetailedTrees)
    {
        DetailedTrees = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, TEXT("DetailedTrees"));
        DetailedTrees->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Riverfront/Foliage/SM_RiverfrontTree.SM_RiverfrontTree")));
        DetailedTrees->SetMobility(EComponentMobility::Static);
        DetailedTrees->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        DetailedTrees->SetupAttachment(GetRootComponent());
        DetailedTrees->bAutoRebuildTreeOnInstanceChanges = false;
        AddInstanceComponent(DetailedTrees);
        DetailedTrees->RegisterComponent();
    }

    // Irrigated orchards & poplar windbreak clusters along the wadi, ditches & compound courtyards
    const TArray<FVector2D> OrchardCenters = {
        {-108.0, -28.0}, {-88.0, -36.0}, {-62.0, -34.0}, {-28.0, -32.0}, {4.0, -34.0}, {36.0, -33.0}, {72.0, -34.0},
        {-96.0, 32.0}, {-46.0, 28.0}, {-8.0, 42.0}, {36.0, 32.0}, {88.0, 36.0}, {108.0, -32.0},
        {-112.0, 16.0}, {112.0, 16.0}, {-50.0, -56.0}, {12.0, -64.0}, {96.0, -62.0}
    };
    for (const FVector2D& Cluster : OrchardCenters)
    {
        for (int32 i = 0; i < 6; ++i)
        {
            const FVector2D Pos = Cluster + FVector2D(Rng.FRandRange(-7.5f, 7.5f), Rng.FRandRange(-6.0f, 6.0f));
            const double Z = VillageHeight(Pos.X, Pos.Y);
            if (Z > 1.75)
            {
                const double Scale = Rng.FRandRange(0.75f, 1.25f);
                DetailedTrees->AddInstance(FTransform(FRotator(0.0, Rng.FRandRange(0.0f, 360.0f), 0.0),
                    FVector(Pos.X * Metre, Pos.Y * Metre, Z * Metre), FVector(Scale)));
            }
        }
    }
    DetailedTrees->BuildTreeIfOutdated(false, true);
}

void ARiverfrontEnvironment::BuildAfghanVillageLighting()
{
    UWorld* World = GetWorld();
    World->SpawnActor<ASkyAtmosphere>();

    // Crisp, warm high-altitude Afghan afternoon sun
    ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-38.0f, -125.0f, 0.0f));
    UDirectionalLightComponent* SunLight = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    SunLight->SetMobility(EComponentMobility::Movable);
    SunLight->SetAtmosphereSunLight(true);
    SunLight->SetIntensity(9.4f);
    SunLight->SetLightSourceAngle(5.2f);
    SunLight->SetUseTemperature(true);
    SunLight->SetTemperature(5400.0f);

    ASkyLight* Sky = World->SpawnActor<ASkyLight>();
    USkyLightComponent* SkyComponent = Sky->GetLightComponent();
    SkyComponent->SetMobility(EComponentMobility::Movable);
    SkyComponent->SetIntensity(2.8f);
    SkyComponent->SetLowerHemisphereColor(FLinearColor(0.24f, 0.20f, 0.14f));
    SkyComponent->SetRealTimeCaptureEnabled(true);

    AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0, 0, 140.0), FRotator::ZeroRotator);
    UExponentialHeightFogComponent* Mist = Fog->GetComponent();
    Mist->SetFogDensity(0.0022f);
    Mist->SetFogHeightFalloff(0.16f);
    Mist->SetFogInscatteringColor(FLinearColor(0.76f, 0.72f, 0.64f));
    Mist->SetStartDistance(9500.0f);
    AtmosphericHeightFog = Mist;

    AVolumetricCloud* Clouds = World->SpawnActor<AVolumetricCloud>();
    if (UVolumetricCloudComponent* Layer = Clouds->FindComponentByClass<UVolumetricCloudComponent>())
    {
        Layer->SetLayerBottomAltitude(1.4f);
        Layer->SetLayerHeight(1.2f);
    }

    APostProcessVolume* GradeVolume = World->SpawnActor<APostProcessVolume>();
    GradeVolume->bUnbound = true;
    GradeVolume->Settings.bOverride_AutoExposureBias = true;
    GradeVolume->Settings.AutoExposureBias = -0.22f;
    GradeVolume->Settings.bOverride_ColorSaturation = true;
    GradeVolume->Settings.ColorSaturation = FVector4(0.92f, 0.91f, 0.86f, 1.0f);
    GradeVolume->Settings.bOverride_VignetteIntensity = true;
    GradeVolume->Settings.VignetteIntensity = 0.16f;
    GradeVolume->Settings.bOverride_MotionBlurAmount = true;
    GradeVolume->Settings.MotionBlurAmount = 0.0f;
    AtmosphericPostProcess = GradeVolume;

    ConfigureAtmosphericFog(FRiverfrontAtmosphericFogConfig::ForBiome(MapKind, SandboxSize));
}

void ARiverfrontEnvironment::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    FogViewExtension.Reset();
    Super::EndPlay(EndPlayReason);
}

void ARiverfrontEnvironment::ConfigureAtmosphericFog(const FRiverfrontAtmosphericFogConfig& InConfig)
{
    AtmosphericFogConfig = InConfig;

    const float FogStartCm = AtmosphericFogConfig.GetFogStartCm();
    const float FogEndCm = AtmosphericFogConfig.GetFogEndCm();
    const float FarClipCm = AtmosphericFogConfig.GetFarClipCm();
    const float DensityPerCm = AtmosphericFogConfig.GetEffectiveDensityPerCm();

    // 1) Update per-fragment post-process distance fog shader (BL_SceneColorBeforeDOF)
    if (AtmosphericPostProcess)
    {
        if (!FogPostProcessMID)
        {
            if (UMaterialInterface* FogBaseMat = LoadObject<UMaterialInterface>(
                nullptr, TEXT("/Game/Riverfront/Effects/M_RiverfrontDistanceFog.M_RiverfrontDistanceFog")))
            {
                FogPostProcessMID = UMaterialInstanceDynamic::Create(FogBaseMat, this);
                if (FogPostProcessMID)
                {
                    AtmosphericPostProcess->Settings.WeightedBlendables.Array.Add(
                        FWeightedBlendable(AtmosphericFogConfig.bEnabled ? 1.0f : 0.0f, FogPostProcessMID));
                }
            }
            else
            {
                UE_LOG(LogTemp, Warning, TEXT("RIVERFRONT_FOG_SHADER_MISSING /Game/Riverfront/Effects/M_RiverfrontDistanceFog"));
            }
        }

        if (FogPostProcessMID)
        {
            FogPostProcessMID->SetScalarParameterValue(TEXT("FogFalloffMode"), static_cast<float>(AtmosphericFogConfig.FalloffModel));
            FogPostProcessMID->SetScalarParameterValue(TEXT("FogStart"), FogStartCm);
            FogPostProcessMID->SetScalarParameterValue(TEXT("FogEnd"), FogEndCm);
            FogPostProcessMID->SetScalarParameterValue(TEXT("FogDensity"), DensityPerCm);
            FogPostProcessMID->SetScalarParameterValue(TEXT("FarClipDist"), FarClipCm);
            FogPostProcessMID->SetScalarParameterValue(TEXT("SkyHorizonHeight"), AtmosphericFogConfig.SkyHorizonHeight);
            FogPostProcessMID->SetVectorParameterValue(TEXT("FogColor"), AtmosphericFogConfig.FogColor);

            for (FWeightedBlendable& Blendable : AtmosphericPostProcess->Settings.WeightedBlendables.Array)
            {
                if (Blendable.Object == FogPostProcessMID)
                {
                    Blendable.Weight = AtmosphericFogConfig.bEnabled ? 1.0f : 0.0f;
                }
            }
        }
    }

    // 2) Keep lightweight height fog synced for subtle translucent smoke/particle depth integration
    //    without double-fogging opaque surfaces (which are handled authoritatively by M_RiverfrontDistanceFog).
    if (AtmosphericHeightFog)
    {
        AtmosphericHeightFog->SetFogDensity(AtmosphericFogConfig.bEnabled ? 0.0020f : 0.0f);
        AtmosphericHeightFog->SetFogMaxOpacity(AtmosphericFogConfig.bEnabled ? 0.25f : 0.0f);
        AtmosphericHeightFog->SetStartDistance(FogStartCm);
        AtmosphericHeightFog->SetFogInscatteringColor(AtmosphericFogConfig.FogColor);
    }

    // 3) Synchronize camera hardware far-clipping plane & UE 6-plane ViewFrustum culling
    if (UWorld* World = GetWorld())
    {
        if (!FogViewExtension.IsValid())
        {
            FogViewExtension = FSceneViewExtensions::NewExtension<FRiverfrontFogViewExtension>(World);
        }
        if (FogViewExtension.IsValid())
        {
            FogViewExtension->SetFarClipConfig(AtmosphericFogConfig.bEnabled, FarClipCm);
        }
    }

    // 4) Synchronize CPU HISM cluster culling & static prop draw distances with FogEnd
    const int32 SyncedBatches = SyncEnvironmentDistanceCulling();

    UE_LOG(LogTemp, Display,
        TEXT("RIVERFRONT_ATMOSPHERIC_FOG enabled=%d mode=%s start=%.1fm end=%.1fm far_clip=%.1fm density=%.6f color=(%.2f,%.2f,%.2f) hism_synced=%d"),
        AtmosphericFogConfig.bEnabled ? 1 : 0,
        AtmosphericFogConfig.GetFalloffLabel(),
        AtmosphericFogConfig.FogStartMetres,
        AtmosphericFogConfig.FogEndMetres,
        FarClipCm / 100.0f,
        DensityPerCm,
        AtmosphericFogConfig.FogColor.R,
        AtmosphericFogConfig.FogColor.G,
        AtmosphericFogConfig.FogColor.B,
        SyncedBatches);
}

int32 ARiverfrontEnvironment::SyncEnvironmentDistanceCulling()
{
    const bool bEnable = AtmosphericFogConfig.bEnabled;
    const float FogStartCm = AtmosphericFogConfig.GetFogStartCm();
    const float FogEndCm = AtmosphericFogConfig.GetFogEndCm();
    const float BandCm = FMath::Max(500.0f, FogEndCm - FogStartCm);

    // Full-size props & buildings cull right past 100%-opaque FogEnd (zero visible pop-in)
    const int32 StandardStartCull = bEnable ? FMath::RoundToInt(FogStartCm + BandCm * 0.88f) : 0;
    const int32 StandardEndCull = bEnable ? FMath::RoundToInt(FogEndCm + 150.0f) : 0;

    // Small ground clutter (grass tufts, craters) culls earlier inside dense fog for extra perf
    const int32 DetailStartCull = bEnable ? FMath::RoundToInt(FogStartCm + BandCm * 0.45f) : 0;
    const int32 DetailEndCull = bEnable ? FMath::RoundToInt(FogStartCm + BandCm * 0.78f) : 0;

    int32 Count = 0;
    auto ApplyToHism = [&](UHierarchicalInstancedStaticMeshComponent* Comp, bool bSmallDetail)
    {
        if (!Comp)
        {
            return;
        }
        const int32 StartC = bSmallDetail ? DetailStartCull : StandardStartCull;
        const int32 EndC = bSmallDetail ? DetailEndCull : StandardEndCull;
        Comp->SetCullDistances(StartC, EndC);
        Comp->SetCachedMaxDrawDistance(bEnable ? static_cast<float>(EndC) : 0.0f);
        ++Count;
    };

    for (auto& Pair : Batches)
    {
        ApplyToHism(Pair.Value, false);
    }
    ApplyToHism(DetailedTrees, false);
    ApplyToHism(SandboxGridMesh, false);
    ApplyToHism(SandboxBorderMesh, false);
    ApplyToHism(SandboxWallMesh, false);
    ApplyToHism(SandboxWallCapMesh, false);
    for (auto& Pair : SandboxPropBatches)
    {
        ApplyToHism(Pair.Value, false);
    }
    for (auto& Pair : SandboxCoverBatches)
    {
        ApplyToHism(Pair.Value, false);
    }
    for (auto& Pair : SandboxCustomMeshBatches)
    {
        const bool bFoliageClutter = (Pair.Key == FName("SM_DryGrassClump") || Pair.Key == FName("SM_DenseBrush") || Pair.Key == FName("SM_Cornfield"));
        ApplyToHism(Pair.Value, bFoliageClutter);
    }
    ApplyToHism(BlastCraterMesh, true);

    // Sync world-placed PCG / NaturalValley foliage HISM components with fog horizon & VSM guardrails
    for (const TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>& WeakComp : CachedWorldFoliageHISMs)
    {
        if (UHierarchicalInstancedStaticMeshComponent* Comp = WeakComp.Get())
        {
            const bool bClutter = Comp->GetName().Contains(TEXT("Grass")) || Comp->GetName().Contains(TEXT("Brush"));
            if (bEnable)
            {
                Comp->WorldPositionOffsetDisableDistance = 5000;
            }
            ApplyToHism(Comp, bClutter);
        }
    }

    LastSyncedHismBatchCount = Count;
    return Count;
}

void ARiverfrontEnvironment::BuildNaturalValleyRuntime()
{
    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    BiomeTerrainMPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Riverfront/Terrain/MPC_BiomeTerrain.MPC_BiomeTerrain"));
    POMCraterMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Terrain/M_Crater_RVT_POM.M_Crater_RVT_POM"));
    HeavyCraterRimMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Riverfront/Terrain/SM_HeavyCrater_Rim.SM_HeavyCrater_Rim"));
    HeavyCraterRVTMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Terrain/MI_HeavyCrater_RVT.MI_HeavyCrater_RVT"));
    BiomeTemperateMI = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Terrain/MI_Terrain_TemperateValley.MI_Terrain_TemperateValley"));
    BiomeAridMI = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Terrain/MI_Terrain_AfghanArid.MI_Terrain_AfghanArid"));

    if (BiomeTerrainMPC)
    {
        if (UMaterialParameterCollectionInstance* MPCInst = World->GetParameterCollectionInstance(BiomeTerrainMPC))
        {
            for (int32 i = 0; i < 16; ++i)
            {
                MPCInst->SetVectorParameterValue(*FString::Printf(TEXT("CraterBurn%d"), i), FLinearColor(0, 0, 0, 0));
            }
        }
    }

    for (TActorIterator<ALandscape> It(World); It; ++It)
    {
        NaturalLandscape = *It;
        break;
    }

    CachedWorldFoliageHISMs.Reset();
    for (TActorIterator<AActor> It(World); It; ++It)
    {
        TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> Comps(*It);
        for (UHierarchicalInstancedStaticMeshComponent* Comp : Comps)
        {
            if (Comp && Comp->ComponentHasTag(TEXT("PCGNatureFoliage")))
            {
                CachedWorldFoliageHISMs.Add(Comp);
            }
        }
    }

    if (POMCraterMaterial)
    {
        // Pre-warm M_Crater_RVT_POM deferred decal PSO in far hidden corner so first blast crater has zero black-square flash
        if (UDecalComponent* WarmDecal = NewObject<UDecalComponent>(this))
        {
            WarmDecal->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
            WarmDecal->SetDecalMaterial(POMCraterMaterial);
            WarmDecal->DecalSize = FVector(40.0f, 40.0f, 40.0f);
            WarmDecal->SetWorldLocationAndRotation(FVector(485.0 * Metre, 485.0 * Metre, 0.0), FRotator(-90.0, 0.0, 0.0));
            WarmDecal->RegisterComponent();
        }
    }
    if (CoverSkirtDecalMaterial)
    {
        if (UDecalComponent* WarmSkirt = NewObject<UDecalComponent>(this))
        {
            WarmSkirt->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
            WarmSkirt->SetDecalMaterial(CoverSkirtDecalMaterial);
            WarmSkirt->DecalSize = FVector(40.0f, 40.0f, 40.0f);
            WarmSkirt->SetWorldLocationAndRotation(FVector(486.0 * Metre, 486.0 * Metre, 0.0), FRotator(-90.0, 0.0, 0.0));
            WarmSkirt->RegisterComponent();
        }
    }

    BuildLandscapeHeightCache();
    PopulateNaturalValleyBattlefieldCover();
}

bool ARiverfrontEnvironment::IsVisibilityQA() const
{
    return GetWorld()->GetMapName().EndsWith(TEXT("VisibilityQA"));
}

void ARiverfrontEnvironment::BuildVisibilityCompound(FVector2D Center)
{
    if (!IsVisibilityQA() || !VisibilityBlocks.IsEmpty())
    {
        return;
    }
    const FVector BasePoint(Center, SurfaceZ(Center));
    auto AddBlock = [&](FVector Offset, FVector Size)
    {
        const FVector P = BasePoint + Offset;
        Box("Concrete", P, Size);
        const FBox Bounds(P - Size * 0.5, P + Size * 0.5);
        VisibilityBlocks.Add(Bounds);
        if (Offset.Z < 3.0)
        {
            Obstacles.Emplace(FVector2D(Bounds.Min), FVector2D(Bounds.Max));
        }
    };
    AddBlock({0, 0, 1.5}, {6, 6, 5});
    AddBlock({0, 7, 1.5}, {0.4, 4, 5});
    AddBlock({0, 13, 1.5}, {0.4, 4, 5});
    AddBlock({0, 10, 3.2}, {0.4, 2, 1.6});
    AddBlock({3, 15, 1.5}, {6, 0.4, 5});
    AddBlock({4, -7, 1.5}, {0.4, 6, 5});
    for (auto& Pair : Batches)
    {
        Pair.Value->BuildTreeIfOutdated(false, true);
    }
}

void ARiverfrontEnvironment::PopulateNaturalValleyBattlefieldCover()
{
    if (!IsNaturalValley())
    {
        return;
    }
    if (IsVisibilityQA())
    {
        return;
    }
    HarvestNaturalValleyFoliageGameplay();
    PopulateNaturalValleyRoadsideCover();
}

void ARiverfrontEnvironment::HarvestNaturalValleyFoliageGameplay()
{
    struct FClusterAccum
    {
        FVector2D Sum = FVector2D::ZeroVector;
        FBox2D Bounds = FBox2D(ForceInit);
        int32 Count = 0;
        bool bHasMatureTree = false;
    };

    TMap<FIntPoint, FClusterAccum> TreeClusters;
    TMap<FIntPoint, FClusterAccum> ShrubClusters;
    TMap<FIntPoint, TArray<FVector2D>> TrunkGrid;
    const FBox2D HarvestBounds = PlayableBounds.ExpandBy(6.0);

    int32 TrunkCount = 0;
    int32 BoulderCount = 0;
    int32 LogCount = 0;

    for (const TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>& WeakComp : CachedWorldFoliageHISMs)
    {
        UHierarchicalInstancedStaticMeshComponent* Comp = WeakComp.Get();
        if (!Comp)
        {
            continue;
        }
        const FString Name = Comp->GetName();
        const bool bMatureTree = Name.Contains(TEXT("PCG_PineTrees"))
            || Name.Contains(TEXT("PCG_FirTrees"))
            || Name.Contains(TEXT("PCG_BroadleafTreesA"))
            || Name.Contains(TEXT("PCG_BroadleafTreesB"));
        const bool bSapling = Name.Contains(TEXT("PCG_PineSaplings"));
        const bool bShrub = Name.Contains(TEXT("PCG_WoodlandShrubs")) || Name.Contains(TEXT("PCG_LowShrubs"));
        const bool bDeadTrunk = Name.Contains(TEXT("PCG_DeadTrunks"));
        const bool bBoulder = Name.Contains(TEXT("PCG_BouldersA")) || Name.Contains(TEXT("PCG_BouldersB"));
        if (!bMatureTree && !bSapling && !bShrub && !bDeadTrunk && !bBoulder)
        {
            continue;
        }

        const int32 NumInst = Comp->GetInstanceCount();
        for (int32 i = 0; i < NumInst; ++i)
        {
            FTransform Xform;
            if (!Comp->GetInstanceTransform(i, Xform, true))
            {
                continue;
            }
            const FVector Loc = Xform.GetLocation();
            const FVector2D PosM(Loc.X / Metre, Loc.Y / Metre);
            if (!HarvestBounds.IsInside(PosM))
            {
                continue;
            }
            const FVector Scale = Xform.GetScale3D();

            if (bMatureTree || bSapling)
            {
                const FIntPoint Cell(FMath::FloorToInt(PosM.X / 12.0), FMath::FloorToInt(PosM.Y / 12.0));
                FClusterAccum& Accum = TreeClusters.FindOrAdd(Cell);
                Accum.Sum += PosM;
                Accum.Bounds += PosM;
                ++Accum.Count;
                Accum.bHasMatureTree |= bMatureTree;

                if (bMatureTree)
                {
                    const FIntPoint TCell(FMath::FloorToInt(PosM.X / 2.0), FMath::FloorToInt(PosM.Y / 2.0));
                    bool bTooClose = false;
                    for (int32 dx = -1; dx <= 1 && !bTooClose; ++dx)
                    {
                        for (int32 dy = -1; dy <= 1 && !bTooClose; ++dy)
                        {
                            if (const TArray<FVector2D>* Bucket = TrunkGrid.Find(FIntPoint(TCell.X + dx, TCell.Y + dy)))
                            {
                                for (const FVector2D& Existing : *Bucket)
                                {
                                    if (FVector2D::DistSquared(Existing, PosM) < FMath::Square(1.8))
                                    {
                                        bTooClose = true;
                                        break;
                                    }
                                }
                            }
                        }
                    }
                    if (!bTooClose)
                    {
                        TrunkGrid.FindOrAdd(TCell).Add(PosM);
                        const bool bIsBroadleaf = Name.Contains(TEXT("PCG_BroadleafTreesA")) || Name.Contains(TEXT("PCG_BroadleafTreesB"));
                        const double MaxScaleXY = FMath::Max(Scale.X, Scale.Y);
                        const double TrunkW = bIsBroadleaf
                            ? FMath::Clamp(MaxScaleXY * 1.15, 0.96, 1.55)
                            : FMath::Clamp(MaxScaleXY * 0.78, 0.65, 1.25);
                        FRiverfrontCoverEntry Entry;
                        Entry.Center = PosM;
                        Entry.Size = FVector2D(TrunkW, TrunkW);
                        Entry.Bounds = FBox2D(PosM - Entry.Size * 0.5, PosM + Entry.Size * 0.5);
                        Entry.Type = ERiverfrontCoverType::TreeTrunk;
                        Entry.SmallArmsMult = 0.52f;
                        Entry.BlastMult = 1.00f;
                        Entry.bOmnidirectional = false;
                        Entry.bBlocksMovement = false;
                        Entry.HeightM = 2.60f;
                        CoverEntries.Add(Entry);
                        ++TrunkCount;
                    }
                }
            }
            else if (bShrub)
            {
                const FIntPoint Cell(FMath::FloorToInt(PosM.X / 9.0), FMath::FloorToInt(PosM.Y / 9.0));
                FClusterAccum& Accum = ShrubClusters.FindOrAdd(Cell);
                Accum.Sum += PosM;
                Accum.Bounds += PosM;
                ++Accum.Count;
            }
            else if (bBoulder)
            {
                // Include prone-height field rocks (>= 0.65 m wide, >= 0.35 m tall); PCG_RoadsidePebbles stay excluded
                const double WidthM = FMath::Clamp(FMath::Max(Scale.X, Scale.Y) * 1.65, 0.55, 3.8);
                const float HeightM = static_cast<float>(FMath::Clamp(Scale.Z * 1.15, 0.30, 2.20));
                if (WidthM < 0.65 || HeightM < 0.35f)
                {
                    continue;
                }
                FRiverfrontCoverEntry Entry;
                Entry.Center = PosM;
                Entry.Size = FVector2D(WidthM, WidthM);
                Entry.Bounds = FBox2D(PosM - Entry.Size * 0.5, PosM + Entry.Size * 0.5);
                Entry.Type = ERiverfrontCoverType::NaturalBoulder;
                Entry.SmallArmsMult = (HeightM < 0.85f) ? 0.48f : 0.42f;
                Entry.BlastMult = (HeightM < 0.85f) ? 0.78f : 0.72f;
                Entry.bOmnidirectional = false;
                Entry.bBlocksMovement = (WidthM >= 2.0);
                Entry.HeightM = HeightM;
                CoverEntries.Add(Entry);
                if (Entry.bBlocksMovement)
                {
                    LowCover.Add(Entry.Bounds);
                }
                ++BoulderCount;
            }
            else if (bDeadTrunk)
            {
                const double YawRad = FMath::DegreesToRadians(Xform.Rotator().Yaw);
                const bool bNorthSouth = FMath::Abs(FMath::Cos(YawRad)) < 0.707;
                const double LenM = FMath::Clamp(FMath::Max(Scale.X, Scale.Y) * 2.8, 2.2, 4.2);
                const double ThickM = 0.95;
                FRiverfrontCoverEntry Entry;
                Entry.Center = PosM;
                Entry.bNorthSouth = bNorthSouth;
                Entry.Size = bNorthSouth ? FVector2D(ThickM, LenM) : FVector2D(LenM, ThickM);
                Entry.Bounds = FBox2D(PosM - Entry.Size * 0.5, PosM + Entry.Size * 0.5);
                Entry.Type = ERiverfrontCoverType::FallenTrunk;
                Entry.SmallArmsMult = 0.50f;
                Entry.BlastMult = 0.80f;
                Entry.bOmnidirectional = false;
                Entry.bBlocksMovement = true;
                Entry.HeightM = 0.92f;
                CoverEntries.Add(Entry);
                LowCover.Add(Entry.Bounds);
                ++LogCount;
            }
        }
    }

    int32 WoodsCount = 0;
    for (const auto& Pair : TreeClusters)
    {
        const FClusterAccum& Accum = Pair.Value;
        if (Accum.Count < 2 && !Accum.bHasMatureTree)
        {
            continue;
        }
        const FVector2D Centroid = Accum.Sum / double(Accum.Count);
        const double HalfDiag = Accum.Bounds.GetExtent().Size();
        FRiverfrontConcealmentEntry Entry;
        Entry.Center = Centroid;
        Entry.Radius = FMath::Clamp(HalfDiag + 1.0, 1.5, 6.0);
        Entry.Bounds = FBox2D(Centroid - FVector2D(Entry.Radius), Centroid + FVector2D(Entry.Radius));
        Entry.Type = ERiverfrontConcealmentType::WoodlandCopse;
        Entry.DetectionMult = Accum.Count == 1 ? 0.85f : 0.45f;
        Entry.SmallArmsAimMult = 0.74f;
        ConcealmentEntries.Add(Entry);
        ++WoodsCount;
    }

    int32 BrushCount = 0;
    for (const auto& Pair : ShrubClusters)
    {
        const FClusterAccum& Accum = Pair.Value;
        if (Accum.Count < 2)
        {
            continue;
        }
        const FVector2D Centroid = Accum.Sum / double(Accum.Count);
        const double HalfDiag = Accum.Bounds.GetExtent().Size();
        FRiverfrontConcealmentEntry Entry;
        Entry.Center = Centroid;
        Entry.Radius = FMath::Clamp(HalfDiag + 0.4, 0.8, 3.0);
        Entry.Bounds = FBox2D(Centroid - FVector2D(Entry.Radius), Centroid + FVector2D(Entry.Radius));
        Entry.Type = ERiverfrontConcealmentType::DenseBrush;
        Entry.DetectionMult = Accum.Count < 4 ? 0.85f : 0.55f;
        Entry.SmallArmsAimMult = 0.78f;
        ConcealmentEntries.Add(Entry);
        ++BrushCount;
    }

    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_NATURAL_VALLEY_COVER trunks=%d boulders=%d logs=%d woods=%d brush=%d"),
        TrunkCount, BoulderCount, LogCount, WoodsCount, BrushCount);
}

void ARiverfrontEnvironment::PopulateNaturalValleyRoadsideCover()
{
    // Roadside convoy wreckage & rubble cover along the dirt road shoulders
    // (explicitly NO sandbags, NO Jersey/Hesco walls, and NO camo nets).
    int32 T72Count = 0, BMP2Count = 0, HiluxCount = 0, RubbleCount = 0;

    if (AddSandboxCover(FVector2D(-6.0, 29.4), false, ERiverfrontCoverType::T72Wreck)) { ++T72Count; }

    if (AddSandboxCover(FVector2D(-72.0, 15.6), false, ERiverfrontCoverType::BMP2Wreck)) { ++BMP2Count; }
    if (AddSandboxCover(FVector2D(62.0, 23.4), false, ERiverfrontCoverType::BMP2Wreck)) { ++BMP2Count; }

    if (AddSandboxCover(FVector2D(-122.0, -4.4), false, ERiverfrontCoverType::HiluxWreck)) { ++HiluxCount; }
    if (AddSandboxCover(FVector2D(11.0, 19.6), false, ERiverfrontCoverType::HiluxWreck)) { ++HiluxCount; }
    if (AddSandboxCover(FVector2D(116.0, 40.6), false, ERiverfrontCoverType::HiluxWreck)) { ++HiluxCount; }

    const FVector2D RubbleSpots[] = {
        FVector2D(-96.0, 10.6),
        FVector2D(-44.0, 10.2),
        FVector2D(-14.0, 16.0),
        FVector2D(38.0, 34.0),
        FVector2D(88.0, 25.4),
        FVector2D(148.0, 35.2),
    };
    for (const FVector2D& Pos : RubbleSpots)
    {
        if (AddSandboxCover(Pos, false, ERiverfrontCoverType::RubblePile))
        {
            ++RubbleCount;
        }
    }

    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_NATURAL_VALLEY_ROADSIDE t72=%d bmp2=%d hilux=%d rubble=%d total_cover=%d total_conceal=%d"),
        T72Count, BMP2Count, HiluxCount, RubbleCount, CoverEntries.Num(), ConcealmentEntries.Num());
}

void ARiverfrontEnvironment::BuildLandscapeHeightCache()
{
    LandscapeHeightCache.Reset();
    LandscapeGridSize = 1009;
    LandscapeOriginX = -504.0f;
    LandscapeOriginY = -504.0f;

    const FString RawPath = FPaths::Combine(FPaths::ProjectDir(), TEXT("SourceAssets/Riverfront/Terrain/T_Valley_Height16.r16"));
    TArray<uint8> Bytes;
    const int32 ExpectedVerts = LandscapeGridSize * LandscapeGridSize;
    if (FFileHelper::LoadFileToArray(Bytes, *RawPath) && Bytes.Num() == ExpectedVerts * 2)
    {
        LandscapeHeightCache.SetNumUninitialized(ExpectedVerts);
        const uint16* Raw = reinterpret_cast<const uint16*>(Bytes.GetData());
        for (int32 i = 0; i < ExpectedVerts; ++i)
        {
            LandscapeHeightCache[i] = (static_cast<float>(Raw[i]) - 32768.0f) / 128.0f;
        }
        UE_LOG(LogTemp, Display, TEXT("TERRAIN_HEIGHT_CACHE_OK verts=%d source=r16"), ExpectedVerts);
        return;
    }

    if (ALandscape* Land = NaturalLandscape.Get())
    {
        LandscapeHeightCache.SetNumUninitialized(ExpectedVerts);
        for (int32 y = 0; y < LandscapeGridSize; ++y)
        {
            const float Ym = LandscapeOriginY + y;
            for (int32 x = 0; x < LandscapeGridSize; ++x)
            {
                const float Xm = LandscapeOriginX + x;
                const TOptional<float> H = Land->GetHeightAtLocation(FVector(Xm * Metre, Ym * Metre, 0.0));
                LandscapeHeightCache[y * LandscapeGridSize + x] = H.IsSet() ? (H.GetValue() / 100.0f) : 0.0f;
            }
        }
        UE_LOG(LogTemp, Display, TEXT("TERRAIN_HEIGHT_CACHE_OK verts=%d source=landscape"), ExpectedVerts);
    }
}

void ARiverfrontEnvironment::SetNaturalValleyBiome(bool bAridAfghan)
{
    bNaturalValleyArid = bAridAfghan;
    ALandscape* Land = NaturalLandscape.Get();
    UMaterialInterface* TargetMI = bAridAfghan ? BiomeAridMI.Get() : BiomeTemperateMI.Get();
    if (Land && TargetMI)
    {
        Land->LandscapeMaterial = TargetMI;
        for (ULandscapeComponent* Comp : Land->LandscapeComponents)
        {
            if (Comp)
            {
                Comp->OverrideMaterial = TargetMI;
                Comp->MarkRenderStateDirty();
            }
        }
    }
    // Live zero-stall biome hot-swap across both Nanite Landscape & RVT via MPC_BiomeTerrain!
    if (BiomeTerrainMPC && GetWorld())
    {
        if (UMaterialParameterCollectionInstance* MPCInst = GetWorld()->GetParameterCollectionInstance(BiomeTerrainMPC))
        {
            if (bAridAfghan)
            {
                MPCInst->SetVectorParameterValue(TEXT("GrassTint"), FLinearColor(0.86f, 0.74f, 0.40f, 1.0f));
                MPCInst->SetVectorParameterValue(TEXT("DirtTint"), FLinearColor(1.04f, 0.80f, 0.52f, 1.0f));
                MPCInst->SetVectorParameterValue(TEXT("SandTint"), FLinearColor(1.08f, 0.88f, 0.60f, 1.0f));
                MPCInst->SetVectorParameterValue(TEXT("RockTint"), FLinearColor(0.70f, 0.60f, 0.50f, 1.0f));
                MPCInst->SetVectorParameterValue(TEXT("RoadTint"), FLinearColor(0.72f, 0.68f, 0.60f, 1.0f));
                MPCInst->SetScalarParameterValue(TEXT("BiomeGrassStrength"), 0.22f);
            }
            else
            {
                MPCInst->SetVectorParameterValue(TEXT("GrassTint"), FLinearColor(0.36f, 0.78f, 0.56f, 1.0f));
                MPCInst->SetVectorParameterValue(TEXT("DirtTint"), FLinearColor(0.62f, 0.62f, 0.58f, 1.0f));
                MPCInst->SetVectorParameterValue(TEXT("SandTint"), FLinearColor(0.76f, 0.76f, 0.72f, 1.0f));
                MPCInst->SetVectorParameterValue(TEXT("RockTint"), FLinearColor(0.48f, 0.54f, 0.62f, 1.0f));
                MPCInst->SetVectorParameterValue(TEXT("RoadTint"), FLinearColor(0.58f, 0.68f, 0.76f, 1.0f));
                MPCInst->SetScalarParameterValue(TEXT("BiomeGrassStrength"), 1.18f);
            }
        }
    }
    FRiverfrontAtmosphericFogConfig Cfg = AtmosphericFogConfig;
    Cfg.FogColor = bAridAfghan
        ? FLinearColor(0.80f, 0.73f, 0.62f, 1.0f)
        : FLinearColor(0.64f, 0.72f, 0.82f, 1.0f);
    ConfigureAtmosphericFog(Cfg);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_BIOME_SWITCH arid=%d mat=%s"),
        bAridAfghan ? 1 : 0, TargetMI ? *TargetMI->GetName() : TEXT("MPC"));
}

void ARiverfrontEnvironment::AddHeavyCoverCrater(FVector2D GroundMetres, float RadiusMetres)
{
    if (!IsNaturalValley())
    {
        AddBlastCrater(GroundMetres, RadiusMetres);
        return;
    }
    PendingHeavyCraters.Emplace(GroundMetres, FMath::Clamp(RadiusMetres, 2.2f, 4.5f));
}

void ARiverfrontEnvironment::ProcessPendingHeavyCraters()
{
    if (PendingHeavyCraters.IsEmpty() || !IsNaturalValley())
    {
        return;
    }
    const TPair<FVector2D, float> Req = PendingHeavyCraters[0];
    PendingHeavyCraters.RemoveAt(0);

    const FVector2D GroundMetres = Req.Key;
    const float RadiusMetres = Req.Value;
    const float GroundZ = SurfaceZ(GroundMetres);

    if (HeavyCraterRimMesh && GetWorld())
    {
        const float ScaleXY = RadiusMetres / 3.4f;
        // Spawn slightly ABOVE GroundZ (+2 cm): mesh bowl sits >= +5 cm above flat GPU ALandscape road/grass
        // (zero interior road clipping!), while its -12 cm outer skirt tucks -10 cm cleanly underground.
        const FVector SpawnLoc(GroundMetres.X * Metre, GroundMetres.Y * Metre, GroundZ * Metre + 2.0);
        const FRotator SpawnRot(0.0, FMath::FRandRange(0.0f, 360.0f), 0.0);
        if (AStaticMeshActor* CraterActor = GetWorld()->SpawnActor<AStaticMeshActor>(SpawnLoc, SpawnRot))
        {
            UStaticMeshComponent* SMC = CraterActor->GetStaticMeshComponent();
            SMC->SetMobility(EComponentMobility::Movable);
            SMC->SetStaticMesh(HeavyCraterRimMesh);
            if (HeavyCraterRVTMat)
            {
                SMC->SetMaterial(0, HeavyCraterRVTMat);
            }
            SMC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            SMC->SetCastShadow(true);
            CraterActor->SetActorScale3D(FVector(ScaleXY, ScaleXY, FMath::Clamp(ScaleXY * 0.90f, 0.80f, 1.15f)));
            Tier2HeavyCraterActors.Add(CraterActor);
        }
    }
    // Pair every Tier 2 heavy crater with a wide dark scorch/ejecta decal extending organically past its rim
    if (POMCraterMaterial)
    {
        const double Hx = SurfaceZ(GroundMetres + FVector2D(0.6, 0.0)) - SurfaceZ(GroundMetres - FVector2D(0.6, 0.0));
        const double Hy = SurfaceZ(GroundMetres + FVector2D(0.0, 0.6)) - SurfaceZ(GroundMetres - FVector2D(0.0, 0.6));
        const FVector Normal = FVector(-Hx / 1.2, -Hy / 1.2, 1.0).GetSafeNormal();
        const FRotator DecalRot = FRotationMatrix::MakeFromX(-Normal).Rotator();
        const FVector DecalLoc(GroundMetres.X * Metre, GroundMetres.Y * Metre, GroundZ * Metre + 4.0);
        const float SizeCm = FMath::Max(280.0f, RadiusMetres * 165.0f);
        if (UDecalComponent* Decal = NewObject<UDecalComponent>(this))
        {
            Decal->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
            Decal->SetDecalMaterial(POMCraterMaterial);
            Decal->SetFadeScreenSize(0.002f);
            Decal->DecalSize = FVector(120.0f, SizeCm, SizeCm);
            Decal->RegisterComponent();
            Decal->SetWorldLocationAndRotation(DecalLoc, DecalRot);
            Decal->AddLocalRotation(FRotator(0.0, 0.0, FMath::FRandRange(0.0f, 360.0f)));
            Decal->MarkRenderStateDirty();
            Tier1POMDecals.Add(Decal);
        }
    }
    if (UWorld* World = GetWorld())
    {
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(HeavyCraterPhysMat), true);
        Params.bReturnPhysicalMaterial = true;
        const FVector TraceC(GroundMetres.X * Metre, GroundMetres.Y * Metre, GroundZ * Metre);
        if (World->LineTraceSingleByChannel(Hit, TraceC + FVector(0, 0, 240.0), TraceC - FVector(0, 0, 240.0), ECC_Visibility, Params))
        {
            if (const UPhysicalMaterial* PM = Hit.PhysMaterial.Get())
            {
                LastPhysMatName = PM->GetName();
                ++PhysMatHitCount;
            }
        }
    }

    if (!LandscapeHeightCache.IsEmpty())
    {
        const int32 CX = FMath::RoundToInt(GroundMetres.X - LandscapeOriginX);
        const int32 CY = FMath::RoundToInt(GroundMetres.Y - LandscapeOriginY);
        const int32 RadPx = FMath::CeilToInt(RadiusMetres + 1.0f);
        for (int32 dy = -RadPx; dy <= RadPx; ++dy)
        {
            for (int32 dx = -RadPx; dx <= RadPx; ++dx)
            {
                const int32 Ix = CX + dx;
                const int32 Iy = CY + dy;
                if (Ix < 0 || Iy < 0 || Ix >= LandscapeGridSize || Iy >= LandscapeGridSize) continue;
                const float D = FMath::Sqrt(static_cast<float>(dx * dx + dy * dy));
                if (D < RadiusMetres * 0.48f)
                {
                    const float T = D / (RadiusMetres * 0.48f);
                    LandscapeHeightCache[Iy * LandscapeGridSize + Ix] -= 0.52f * (1.0f - T * T);
                }
            }
        }
    }

    FRiverfrontCoverEntry Entry;
    Entry.Center = GroundMetres;
    Entry.Size = FVector2D(RadiusMetres * 1.4f, RadiusMetres * 1.4f);
    Entry.Bounds = FBox2D(GroundMetres - Entry.Size * 0.5, GroundMetres + Entry.Size * 0.5);
    Entry.Type = ERiverfrontCoverType::Foxhole;
    Entry.SmallArmsMult = 0.45f;
    Entry.BlastMult = 0.65f;
    Entry.bOmnidirectional = true;
    Entry.HeightM = 0.92f;
    Entry.MaxHitPoints = 9999;
    Entry.HitPoints = 9999;
    CoverEntries.Add(Entry);

    RegisterCraterBurnInMPC(GroundMetres, RadiusMetres * 1.15f);
    ClearFoliageAroundBlast(GroundMetres, RadiusMetres * 1.10f);
    ++Tier2HeavyCraterCount;
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_HEAVY_CRATER x=%.1f y=%.1f r=%.2fm total_t2=%d cover_entries=%d"),
        GroundMetres.X, GroundMetres.Y, RadiusMetres, Tier2HeavyCraterCount, CoverEntries.Num());
}

void ARiverfrontEnvironment::RegisterCraterBurnInMPC(FVector2D GroundMetres, float RadiusMetres)
{
    if (!BiomeTerrainMPC || !GetWorld())
    {
        return;
    }
    if (UMaterialParameterCollectionInstance* MPCInst = GetWorld()->GetParameterCollectionInstance(BiomeTerrainMPC))
    {
        const int32 Slot = NextCraterBurnSlot % 8;
        ++NextCraterBurnSlot;
        const FName ParamName(*FString::Printf(TEXT("CraterBurn%d"), Slot));
        MPCInst->SetVectorParameterValue(ParamName, FLinearColor(
            static_cast<float>(GroundMetres.X * Metre),
            static_cast<float>(GroundMetres.Y * Metre),
            RadiusMetres * 115.0f,
            1.0f));
    }
}

int32 ARiverfrontEnvironment::ClearFoliageAroundBlast(FVector2D GroundMetres, float RadiusMetres)
{
    const FVector CenterCm(GroundMetres.X * Metre, GroundMetres.Y * Metre, SurfaceZ(GroundMetres) * Metre);
    const double GrassClearRadSq = FMath::Square((RadiusMetres * 0.95 + 0.8) * Metre);
    // Wide SM_DenseBrush canopies require a larger clearing radius so shrubs never clip into Tier-2 crater rims
    const double BrushClearRadSq = FMath::Square((RadiusMetres + 2.4) * Metre);
    int32 Removed = 0;

    for (const TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>& WeakComp : CachedWorldFoliageHISMs)
    {
        UHierarchicalInstancedStaticMeshComponent* Comp = WeakComp.Get();
        if (!Comp) continue;
        const bool bIsBrush = Comp->GetName().Contains(TEXT("Brush")) || Comp->GetName().Contains(TEXT("Shrub"))
            || Comp->GetName().Contains(TEXT("Scrub")) || Comp->GetName().Contains(TEXT("Branch"));
        const bool bIsGrass = Comp->GetName().Contains(TEXT("Grass")) || Comp->GetName().Contains(TEXT("Fern"));
        if (!bIsGrass && !bIsBrush) continue;
        const double ClearRadSq = bIsBrush ? BrushClearRadSq : GrassClearRadSq;

        TArray<int32> ToRemove;
        const int32 Num = Comp->GetInstanceCount();
        for (int32 i = 0; i < Num; ++i)
        {
            FTransform InstXf;
            if (Comp->GetInstanceTransform(i, InstXf, true))
            {
                if (FVector::DistSquaredXY(InstXf.GetLocation(), CenterCm) <= ClearRadSq)
                {
                    ToRemove.Add(i);
                }
            }
        }
        for (int32 j = ToRemove.Num() - 1; j >= 0; --j)
        {
            Comp->RemoveInstance(ToRemove[j]);
            ++Removed;
        }
        if (!ToRemove.IsEmpty())
        {
            Comp->MarkRenderStateDirty();
        }
    }
    ClearedFoliageCount += Removed;
    return Removed;
}

bool ARiverfrontEnvironment::HasLandscapeNanite() const
{
    const ALandscape* Land = NaturalLandscape.Get();
    return Land ? Land->IsNaniteEnabled() : false;
}

bool ARiverfrontEnvironment::HasActiveRVT() const
{
    const ALandscape* Land = NaturalLandscape.Get();
    return Land ? (Land->RuntimeVirtualTextures.Num() >= 2) : false;
}

ERiverfrontImpactSurface ARiverfrontEnvironment::MapPhysMatToSurface(const UPhysicalMaterial* PhysMat) const
{
    if (!PhysMat) return ERiverfrontImpactSurface::Dirt;
    const FString Name = PhysMat->GetName();
    if (Name.Contains(TEXT("Rock"))) return ERiverfrontImpactSurface::Concrete;
    return ERiverfrontImpactSurface::Dirt;
}

void ARiverfrontEnvironment::RegisterUnit(ARiverfrontUnit* Unit)
{
    if (!Unit)
    {
        return;
    }
    RegisteredUnits.RemoveAll([](const TWeakObjectPtr<ARiverfrontUnit>& Entry) { return !Entry.IsValid(); });
    RegisteredUnits.AddUnique(Unit);
}

void ARiverfrontEnvironment::UnregisterUnit(ARiverfrontUnit* Unit)
{
    if (!Unit)
    {
        return;
    }
    RegisteredUnits.RemoveAll([Unit](const TWeakObjectPtr<ARiverfrontUnit>& Entry)
    {
        return !Entry.IsValid() || Entry.Get() == Unit;
    });
}
