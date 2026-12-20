#include "RiverfrontLandscapeTerrain.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#if WITH_EDITOR
#include "Components/BrushComponent.h"
#include "Components/RuntimeVirtualTextureComponent.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeProxy.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "PCGComponent.h"
#include "PCGGraph.h"
#include "PCGVolume.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "VT/RuntimeVirtualTexture.h"
#include "VT/RuntimeVirtualTextureVolume.h"
#endif

ARiverfrontValleyRiver::ARiverfrontValleyRiver()
{
    PrimaryActorTick.bCanEverTick = false;

    USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("RiverRoot"));
    SetRootComponent(Root);

    RiverSpline = CreateDefaultSubobject<USplineComponent>(TEXT("RiverSpline"));
    RiverSpline->SetupAttachment(Root);
    RiverSpline->ComponentTags.Add(TEXT("RiverSpline"));

    WaterMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("SingleLayerWaterMesh"));
    WaterMesh->SetupAttachment(Root);
    WaterMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    WaterMesh->SetCastShadow(false);
}

ARiverfrontValleyRoad::ARiverfrontValleyRoad()
{
    PrimaryActorTick.bCanEverTick = false;

    USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("RoadRoot"));
    SetRootComponent(Root);

    RoadSpline = CreateDefaultSubobject<USplineComponent>(TEXT("RoadSpline"));
    RoadSpline->SetupAttachment(Root);
    RoadSpline->ComponentTags.Add(TEXT("RoadSpline"));
}

#if WITH_EDITOR
namespace
{
struct FSplineSamplePt
{
    double XCm = 0.0;
    double YCm = 0.0;
    double ZCm = 0.0;
    double HalfWidthCm = 600.0;
};

static bool LoadValleySplines(TArray<FSplineSamplePt>& OutRiver, TArray<FSplineSamplePt>& OutRoad, float& OutWaterZCm)
{
    const FString JsonPath = FPaths::Combine(FPaths::ProjectDir(), TEXT("SourceAssets/Riverfront/Terrain/valley_splines.json"));
    FString JsonText;
    if (!FFileHelper::LoadFileToString(JsonText, *JsonPath))
    {
        UE_LOG(LogTemp, Error, TEXT("TERRAIN_BUILD failed to read %s"), *JsonPath);
        return false;
    }

    TSharedPtr<FJsonObject> RootObj;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
    if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
    {
        UE_LOG(LogTemp, Error, TEXT("TERRAIN_BUILD invalid JSON in %s"), *JsonPath);
        return false;
    }

    OutWaterZCm = static_cast<float>(RootObj->GetNumberField(TEXT("water_level_m")) * 100.0);

    auto ParseArr = [&](const TCHAR* Key, TArray<FSplineSamplePt>& Out)
    {
        Out.Reset();
        const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
        if (!RootObj->TryGetArrayField(Key, Arr) || !Arr)
        {
            return;
        }
        for (const TSharedPtr<FJsonValue>& Val : *Arr)
        {
            const TSharedPtr<FJsonObject> Obj = Val->AsObject();
            if (!Obj.IsValid()) continue;
            FSplineSamplePt Pt;
            Pt.XCm = Obj->GetNumberField(TEXT("x_cm"));
            Pt.YCm = Obj->GetNumberField(TEXT("y_cm"));
            Pt.ZCm = Obj->GetNumberField(TEXT("z_cm"));
            Pt.HalfWidthCm = Obj->GetNumberField(TEXT("half_width_cm"));
            Out.Add(Pt);
        }
    };

    ParseArr(TEXT("river_spline"), OutRiver);
    ParseArr(TEXT("road_spline"), OutRoad);
    return !OutRiver.IsEmpty() && !OutRoad.IsEmpty();
}

static bool LoadRawU16Heightmap(const FString& FilePath, int32 ExpectedCount, TArray<uint16>& OutHeights)
{
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *FilePath))
    {
        UE_LOG(LogTemp, Error, TEXT("TERRAIN_BUILD missing heightmap %s"), *FilePath);
        return false;
    }
    if (Bytes.Num() != ExpectedCount * 2)
    {
        UE_LOG(LogTemp, Error, TEXT("TERRAIN_BUILD unexpected byte size %d (expected %d) in %s"),
            Bytes.Num(), ExpectedCount * 2, *FilePath);
        return false;
    }
    OutHeights.SetNumUninitialized(ExpectedCount);
    FMemory::Memcpy(OutHeights.GetData(), Bytes.GetData(), Bytes.Num());
    return true;
}

static double MinDistToSplineXY(const FVector2D& PosCm, const TArray<FSplineSamplePt>& Pts, double& OutHalfWidth)
{
    double BestDist = 1e18;
    OutHalfWidth = 600.0;
    for (int32 i = 0; i < Pts.Num() - 1; ++i)
    {
        const FVector2D A(Pts[i].XCm, Pts[i].YCm);
        const FVector2D B(Pts[i + 1].XCm, Pts[i + 1].YCm);
        const FVector2D AB = B - A;
        const double LenSq = AB.SizeSquared();
        const double T = (LenSq > 1.0) ? FMath::Clamp(FVector2D::DotProduct(PosCm - A, AB) / LenSq, 0.0, 1.0) : 0.0;
        const FVector2D Proj = A + AB * T;
        const double D = FVector2D::Distance(PosCm, Proj);
        if (D < BestDist)
        {
            BestDist = D;
            OutHalfWidth = FMath::Lerp(Pts[i].HalfWidthCm, Pts[i + 1].HalfWidthCm, T);
        }
    }
    return BestDist;
}

static void BuildWaterRibbonMesh(ARiverfrontValleyRiver* RiverActor, const TArray<FSplineSamplePt>& RiverPts, float WaterZCm, UMaterialInterface* SLWMat)
{
    if (!RiverActor || RiverPts.Num() < 2)
    {
        return;
    }
    TArray<FVector> Verts, Normals;
    TArray<FVector2D> UVs;
    TArray<int32> Indices;

    double RunLengthCm = 0.0;
    for (int32 i = 0; i < RiverPts.Num(); ++i)
    {
        const FVector2D Cur(RiverPts[i].XCm, RiverPts[i].YCm);
        const FVector2D Prev = (i > 0) ? FVector2D(RiverPts[i - 1].XCm, RiverPts[i - 1].YCm) : Cur;
        const FVector2D Next = (i + 1 < RiverPts.Num()) ? FVector2D(RiverPts[i + 1].XCm, RiverPts[i + 1].YCm) : Cur;
        RunLengthCm += FVector2D::Distance(Prev, Cur);

        const FVector2D Tang = (Next - Prev).GetSafeNormal();
        const FVector2D Right = Tang.IsNearlyZero() ? FVector2D(0.0, 1.0) : FVector2D(-Tang.Y, Tang.X);
        // Extend slightly wider than the water edge so shoreline sits flush into sloped embankments
        const double RibbonHW = RiverPts[i].HalfWidthCm * 1.48;

        const FVector2D LeftXY = Cur - Right * RibbonHW;
        const FVector2D RightXY = Cur + Right * RibbonHW;

        Verts.Emplace(LeftXY.X, LeftXY.Y, WaterZCm);
        Verts.Emplace(RightXY.X, RightXY.Y, WaterZCm);
        Normals.Emplace(0.0f, 0.0f, 1.0f);
        Normals.Emplace(0.0f, 0.0f, 1.0f);
        UVs.Emplace(RunLengthCm / 800.0, 0.0);
        UVs.Emplace(RunLengthCm / 800.0, 1.0);

        if (i > 0)
        {
            const int32 B = (i - 1) * 2;
            // UE5 left-handed CW winding facing +Z upward so water is never back-face culled from above
            Indices.Append({B, B + 1, B + 2, B + 1, B + 3, B + 2});
        }
    }

    RiverActor->WaterLevelZCm = WaterZCm;
    RiverActor->WaterMesh->CreateMeshSection_LinearColor(0, Verts, Indices, Normals, UVs, {}, {}, {}, {}, {}, false);
    if (SLWMat)
    {
        RiverActor->WaterMesh->SetMaterial(0, SLWMat);
    }
}
} // namespace
#endif

bool URiverfrontTerrainBuilderLibrary::BuildNaturalValleyLandscapeMap()
{
#if !WITH_EDITOR
    return false;
#else
    constexpr int32 QuadsPerSection = 63;
    constexpr int32 SectionsPerComp = 2;
    constexpr int32 ComponentsXY = 8; // 8*126 = 1008 quads -> 1009x1009 vertices (1008m x 1008m @ 1m/quad)
    constexpr int32 MaxXY = ComponentsXY * SectionsPerComp * QuadsPerSection; // 1008
    constexpr int32 VertCount = (MaxXY + 1) * (MaxXY + 1); // 1009*1009

    const FString HeightPath = FPaths::Combine(FPaths::ProjectDir(), TEXT("SourceAssets/Riverfront/Terrain/T_Valley_Height16.r16"));
    TArray<uint16> HeightData;
    if (!LoadRawU16Heightmap(HeightPath, VertCount, HeightData))
    {
        return false;
    }

    const FString GrassWeightPath = FPaths::Combine(FPaths::ProjectDir(), TEXT("SourceAssets/Riverfront/Terrain/T_Valley_GrassWeight8.raw"));
    TArray<uint8> GrassWeightData;
    if (!FFileHelper::LoadFileToArray(GrassWeightData, *GrassWeightPath) || GrassWeightData.Num() != VertCount)
    {
        UE_LOG(LogTemp, Error, TEXT("TERRAIN_BUILD failed to load grass weightmap %s (bytes=%d expected=%d)"),
            *GrassWeightPath, GrassWeightData.Num(), VertCount);
        return false;
    }

    TArray<FSplineSamplePt> RiverPts, RoadPts;
    float WaterZCm = -35.0f;
    if (!LoadValleySplines(RiverPts, RoadPts, WaterZCm))
    {
        return false;
    }

    // 1. Create fresh clean map package
    UWorld* World = UEditorLoadingAndSavingUtils::NewBlankMap(false);
    if (!World)
    {
        UE_LOG(LogTemp, Error, TEXT("TERRAIN_BUILD NewBlankMap failed"));
        return false;
    }

    // Load authored terrain materials & RVTs
    UMaterialInterface* TerrainMI = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Terrain/MI_Terrain_TemperateValley.MI_Terrain_TemperateValley"));
    UMaterialInterface* SLWMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Riverfront/Terrain/M_Riverfront_SLW.M_Riverfront_SLW"));
    URuntimeVirtualTexture* RVTMat = LoadObject<URuntimeVirtualTexture>(nullptr, TEXT("/Game/Riverfront/Terrain/RVT_Terrain_Material.RVT_Terrain_Material"));
    URuntimeVirtualTexture* RVTHeight = LoadObject<URuntimeVirtualTexture>(nullptr, TEXT("/Game/Riverfront/Terrain/RVT_Terrain_Height.RVT_Terrain_Height"));
    UPCGGraph* PCGGraph = LoadObject<UPCGGraph>(nullptr, TEXT("/Game/Riverfront/Terrain/PCG_BiomeNature.PCG_BiomeNature"));

    // 2. Spawn ALandscape centered around (0, 0) covering [-504 m .. +504 m]
    FActorSpawnParameters SpawnParams;
    SpawnParams.Name = TEXT("NaturalValleyLandscape");
    ALandscape* Landscape = World->SpawnActor<ALandscape>(FVector(-50400.0, -50400.0, 0.0), FRotator::ZeroRotator, SpawnParams);
    if (!Landscape)
    {
        UE_LOG(LogTemp, Error, TEXT("TERRAIN_BUILD failed to spawn ALandscape"));
        return false;
    }
    Landscape->SetActorScale3D(FVector(100.0, 100.0, 100.0));
    if (FBoolProperty* NaniteProp = FindFProperty<FBoolProperty>(ALandscapeProxy::StaticClass(), TEXT("bEnableNanite")))
    {
        NaniteProp->SetPropertyValue_InContainer(Landscape, true);
    }
    if (TerrainMI)
    {
        Landscape->LandscapeMaterial = TerrainMI;
    }
    if (RVTMat)
    {
        Landscape->RuntimeVirtualTextures.AddUnique(RVTMat);
    }
    if (RVTHeight)
    {
        Landscape->RuntimeVirtualTextures.AddUnique(RVTHeight);
    }
    if (UPhysicalMaterial* GrassPM = LoadObject<UPhysicalMaterial>(nullptr, TEXT("/Game/Riverfront/Terrain/PhysMats/PM_Grass.PM_Grass")))
    {
        Landscape->DefaultPhysMaterial = GrassPM;
    }

    // Import 1009x1009 eroded valley heightmap
    const FGuid LandscapeGuid = FGuid::NewGuid();
    TMap<FGuid, TArray<uint16>> ImportHeights;
    ImportHeights.Add(FGuid(), HeightData);
    TMap<FGuid, TArray<FLandscapeImportLayerInfo>> ImportLayers;
    ImportLayers.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());
    Landscape->Import(
        LandscapeGuid,
        0, 0, MaxXY, MaxXY,
        SectionsPerComp, QuadsPerSection,
        ImportHeights,
        nullptr,
        ImportLayers,
        ELandscapeImportAlphamapType::Additive,
        TArrayView<const FLandscapeLayer>());

    // Create non-destructive Edit Layer stack metadata so roads, rivers & future earthworks stay editable
    for (const TCHAR* LayerName : {TEXT("L0_BaseMacro"), TEXT("L1_LandmassTactical"), TEXT("L2_HydrologyRivers"), TEXT("L3_RoadCorridors"), TEXT("L4_Earthworks")})
    {
        Landscape->CreateLayer(FName(LayerName));
    }

    Landscape->StaticLightingLOD = 0;
    Landscape->UpdateAllComponentMaterialInstances();
    Landscape->PostEditChange();
    Landscape->BuildGrassMaps();

    // Populate FLandscapeComponentGrassData directly from T_Valley_Height16.r16 + T_Valley_GrassWeight8.raw
    // because BuildGrassMaps() skips GPU rendering under headless -run=pythonscript commandlets.
    const int32 GridN = MaxXY + 1; // 1009
    const FName ValleyGrassName(TEXT("ValleyGrass"));
    int32 GrassValidComps = 0;
    int32 GrassNamedComps = 0;
    for (ULandscapeComponent* Comp : Landscape->LandscapeComponents)
    {
        if (!Comp) continue;
        if (Comp->GetNamedGrassTypes().Contains(ValleyGrassName))
        {
            ++GrassNamedComps;
        }
        const int32 Stride = Comp->ComponentSizeQuads + 1;
        const int32 NumElements = Stride * Stride;
        bool bAnyNonZero = false;
        TArray<uint16> CompHeights;
        TArray<uint8> CompWeights;
        CompHeights.SetNumUninitialized(NumElements);
        CompWeights.SetNumUninitialized(NumElements);
        for (int32 ly = 0; ly < Stride; ++ly)
        {
            const int32 gy = FMath::Clamp(Comp->SectionBaseY + ly, 0, MaxXY);
            for (int32 lx = 0; lx < Stride; ++lx)
            {
                const int32 gx = FMath::Clamp(Comp->SectionBaseX + lx, 0, MaxXY);
                const int32 SrcIdx = gy * GridN + gx;
                const int32 DstIdx = ly * Stride + lx;
                CompHeights[DstIdx] = HeightData[SrcIdx];
                const uint8 W = GrassWeightData[SrcIdx];
                CompWeights[DstIdx] = W;
                if (W > 0)
                {
                    bAnyNonZero = true;
                }
            }
        }
        if (bAnyNonZero)
        {
            const int32 HeightBytes = NumElements * static_cast<int32>(sizeof(uint16));
            const int32 WeightBytes = NumElements * static_cast<int32>(sizeof(uint8));
            Comp->GrassData->NumElements = NumElements;
            Comp->GrassData->WeightOffsets.Empty(1);
            Comp->GrassData->WeightOffsets.Add(ValleyGrassName, HeightBytes);
            Comp->GrassData->HeightWeightData.SetNumUninitialized(HeightBytes + WeightBytes);
            FMemory::Memcpy(Comp->GrassData->HeightWeightData.GetData(), CompHeights.GetData(), HeightBytes);
            FMemory::Memcpy(Comp->GrassData->HeightWeightData.GetData() + HeightBytes, CompWeights.GetData(), WeightBytes);
            ++GrassValidComps;
        }
        else
        {
            Comp->GrassData->NumElements = 0;
            Comp->GrassData->WeightOffsets.Empty();
            Comp->GrassData->HeightWeightData.Empty();
        }
#if WITH_EDITORONLY_DATA
        Comp->GrassData->GenerationHash = Comp->ComputeGrassMapGenerationHash();
#endif
        Comp->MarkPackageDirty();
    }
    UE_LOG(LogTemp, Display, TEXT("TERRAIN_BUILD_GRASS comps=%d valid=%d named=%d outdated=%d"),
        Landscape->LandscapeComponents.Num(), GrassValidComps, GrassNamedComps, Landscape->GetOutdatedGrassMapCount());

    // 3. Spawn aligned Runtime Virtual Texture Volumes (Material + Height)
    auto SpawnRVTVolume = [&](const TCHAR* Label, URuntimeVirtualTexture* RVT)
    {
        if (!RVT) return;
        FActorSpawnParameters P;
        P.Name = Label;
        ARuntimeVirtualTextureVolume* Vol = World->SpawnActor<ARuntimeVirtualTextureVolume>(
            FVector(-50400.0, -50400.0, -1500.0), FRotator::ZeroRotator, P);
        if (Vol && Vol->VirtualTextureComponent)
        {
            Vol->SetActorScale3D(FVector(100800.0, 100800.0, 10500.0));
            Vol->VirtualTextureComponent->SetVirtualTexture(RVT);
            Vol->VirtualTextureComponent->SetBoundsAlignActor(Landscape);
            Vol->MarkComponentsRenderStateDirty();
        }
    };
    SpawnRVTVolume(TEXT("RVTVol_TerrainMaterial"), RVTMat);
    SpawnRVTVolume(TEXT("RVTVol_TerrainHeight"), RVTHeight);

    // 4. Spawn River Spline + Single Layer Water Surface Mesh & Road Spline
    ARiverfrontValleyRiver* RiverActor = World->SpawnActor<ARiverfrontValleyRiver>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (RiverActor)
    {
        RiverActor->RiverSpline->ClearSplinePoints(false);
        for (int32 i = 0; i < RiverPts.Num(); ++i)
        {
            RiverActor->RiverSpline->AddSplinePoint(FVector(RiverPts[i].XCm, RiverPts[i].YCm, WaterZCm), ESplineCoordinateSpace::World, false);
        }
        RiverActor->RiverSpline->UpdateSpline();
        BuildWaterRibbonMesh(RiverActor, RiverPts, WaterZCm, SLWMat);
    }

    ARiverfrontValleyRoad* RoadActor = World->SpawnActor<ARiverfrontValleyRoad>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (RoadActor)
    {
        RoadActor->RoadSpline->ClearSplinePoints(false);
        for (int32 i = 0; i < RoadPts.Num(); ++i)
        {
            RoadActor->RoadSpline->AddSplinePoint(FVector(RoadPts[i].XCm, RoadPts[i].YCm, RoadPts[i].ZCm), ESplineCoordinateSpace::World, false);
        }
        RoadActor->RoadSpline->UpdateSpline();
    }

    // 5. Spawn APCGVolume linked to PCG_BiomeNature + bake crisp deterministic nature HISMs
    //    (slope/height/moisture filtered + River/Road spline excluded + WPO disabled at 50 m!)
    if (PCGGraph)
    {
        APCGVolume* PCGVol = World->SpawnActor<APCGVolume>(FVector::ZeroVector, FRotator::ZeroRotator);
        if (PCGVol && PCGVol->PCGComponent)
        {
            PCGVol->SetActorScale3D(FVector(420.0, 420.0, 120.0));
            PCGVol->PCGComponent->SetGraph(PCGGraph);
        }
    }

    AActor* FoliageHost = World->SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (FoliageHost)
    {
        USceneComponent* Root = NewObject<USceneComponent>(FoliageHost, TEXT("NatureFoliageRoot"));
        FoliageHost->SetRootComponent(Root);
        Root->RegisterComponent();

        auto MakeHism = [&](const TCHAR* CompName, const TCHAR* MeshPath, UMaterialInterface* OverrideMat,
            int32 StartCullCm, int32 EndCullCm, bool bCastShadow) -> UHierarchicalInstancedStaticMeshComponent*
        {
            UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath);
            if (!Mesh)
            {
                UE_LOG(LogTemp, Warning, TEXT("TERRAIN_BUILD_MISSING_MESH %s -> %s"), CompName, MeshPath);
                return nullptr;
            }
            UHierarchicalInstancedStaticMeshComponent* Comp = NewObject<UHierarchicalInstancedStaticMeshComponent>(FoliageHost, CompName);
            Comp->SetupAttachment(Root);
            Comp->SetStaticMesh(Mesh);
            if (OverrideMat) Comp->SetMaterial(0, OverrideMat);
            Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Comp->SetCastShadow(bCastShadow);
            Comp->bCastContactShadow = bCastShadow;
            Comp->SetCullDistances(StartCullCm, EndCullCm);
            Comp->SetCachedMaxDrawDistance(static_cast<float>(EndCullCm));
            Comp->WorldPositionOffsetDisableDistance = 5000; // VSM page cache guardrail!
            Comp->ComponentTags.Add(TEXT("PCGNatureFoliage"));
            FoliageHost->AddInstanceComponent(Comp);
            Comp->RegisterComponent();
            return Comp;
        };

        // Real CC0 Poly Haven photogrammetry Nanite scans (native scanned PBR materials preserved!)
        // Sizes measured in SourceAssets/Riverfront/Terrain/imported_meshes.json (full = 2 * extent_cm).
        auto* Pines = MakeHism(TEXT("PCG_PineTrees"),
            TEXT("/Game/Riverfront/Terrain/Foliage/pine_tree_01/pine_tree_01_prepared.pine_tree_01_prepared"), nullptr, 24000, 31000, true);
        auto* Firs = MakeHism(TEXT("PCG_FirTrees"),
            TEXT("/Game/Riverfront/Terrain/Foliage/fir_tree_01/fir_tree_01_prepared.fir_tree_01_prepared"), nullptr, 24000, 31000, true);
        auto* Saplings = MakeHism(TEXT("PCG_PineSaplings"),
            TEXT("/Game/Riverfront/Terrain/Foliage/pine_sapling_medium/pine_sapling_medium_prepared.pine_sapling_medium_prepared"), nullptr, 20000, 28000, true);
        auto* BroadleafA = MakeHism(TEXT("PCG_BroadleafTreesA"),
            TEXT("/Game/Riverfront/Terrain/Foliage/island_tree_01/island_tree_01_prepared.island_tree_01_prepared"), nullptr, 23000, 30000, true);
        auto* BroadleafB = MakeHism(TEXT("PCG_BroadleafTreesB"),
            TEXT("/Game/Riverfront/Terrain/Foliage/island_tree_02/island_tree_02_prepared.island_tree_02_prepared"), nullptr, 23000, 30000, true);

        // Replace dead dark wild_rooibos_bush with lush leafy multi-stem shrubs (island_tree_02 scaled small & sunk)
        auto* RooibosShrubs = MakeHism(TEXT("PCG_WoodlandShrubs"),
            TEXT("/Game/Riverfront/Terrain/Foliage/island_tree_02/island_tree_02_prepared.island_tree_02_prepared"), nullptr, 15000, 22000, true);
        auto* LowShrubs = MakeHism(TEXT("PCG_LowShrubs"),
            TEXT("/Game/Riverfront/Terrain/Foliage/shrub_03/shrub_03_prepared.shrub_03_prepared"), nullptr, 14000, 20500, false);
        auto* Ferns = MakeHism(TEXT("PCG_Ferns"),
            TEXT("/Game/Riverfront/Terrain/Foliage/fern_02/fern_02_prepared.fern_02_prepared"), nullptr, 9500, 15000, false);
        auto* GrassMed = MakeHism(TEXT("PCG_GrassMedium"),
            TEXT("/Game/Riverfront/Terrain/Foliage/grass_medium_01/grass_medium_01_prepared.grass_medium_01_prepared"), nullptr, 7500, 12800, false);
        auto* GrassBermuda = MakeHism(TEXT("PCG_GrassBermuda"),
            TEXT("/Game/Riverfront/Terrain/Foliage/grass_bermuda_01/grass_bermuda_01_prepared.grass_bermuda_01_prepared"), nullptr, 6500, 11500, false);

        auto* DeadTrunks = MakeHism(TEXT("PCG_DeadTrunks"),
            TEXT("/Game/Riverfront/Terrain/Foliage/dead_tree_trunk/dead_tree_trunk_prepared.dead_tree_trunk_prepared"), nullptr, 16000, 23000, true);
        auto* DryBranches = MakeHism(TEXT("PCG_DryBranches"),
            TEXT("/Game/Riverfront/Terrain/Foliage/dry_branches_medium_01/dry_branches_medium_01_prepared.dry_branches_medium_01_prepared"), nullptr, 11000, 17500, false);

        auto* BouldersA = MakeHism(TEXT("PCG_BouldersA"),
            TEXT("/Game/Riverfront/Terrain/Foliage/boulder_01/boulder_01_prepared.boulder_01_prepared"), nullptr, 22000, 29500, true);
        auto* BouldersB = MakeHism(TEXT("PCG_BouldersB"),
            TEXT("/Game/Riverfront/Terrain/Foliage/namaqualand_boulder_02/namaqualand_boulder_02_prepared.namaqualand_boulder_02_prepared"), nullptr, 22000, 29500, true);
        auto* RoadsidePebbles = MakeHism(TEXT("PCG_RoadsidePebbles"),
            TEXT("/Game/Riverfront/Terrain/Foliage/boulder_01/boulder_01_prepared.boulder_01_prepared"), nullptr, 9000, 15000, false);

        auto SampleH = [&](int32 Ix, int32 Iy) -> float
        {
            const int32 CX = FMath::Clamp(Ix, 0, MaxXY);
            const int32 CY = FMath::Clamp(Iy, 0, MaxXY);
            return (static_cast<float>(HeightData[CY * (MaxXY + 1) + CX]) - 32768.0f) / 128.0f;
        };

        auto RandTreeRot = [&](FRandomStream& R, float MaxTiltDeg) -> FRotator
        {
            return FRotator(R.FRandRange(-MaxTiltDeg, MaxTiltDeg), R.FRandRange(0.0f, 360.0f), R.FRandRange(-MaxTiltDeg, MaxTiltDeg));
        };

        FRandomStream Rng(20261219);
        int32 PineCnt = 0, FirCnt = 0, SaplingCnt = 0, BroadACnt = 0, BroadBCnt = 0;
        int32 RooibosCnt = 0, LowShrubCnt = 0, FernCnt = 0, GrassMCnt = 0, GrassBCnt = 0;
        int32 TrunkCnt = 0, BranchCnt = 0, BoulderACnt = 0, BoulderBCnt = 0, PebbleCnt = 0;

        auto AddTreeAt = [&](double Xm, double Ym, float Hm, bool bRiparian, float HeightScaleMul)
        {
            const FVector LocCm(Xm * 100.0, Ym * 100.0, Hm * 100.0 - 16.0);
            const FRotator Rot = RandTreeRot(Rng, 4.2f);
            const float Pick = Rng.FRand();
            if (bRiparian)
            {
                if (Pick < 0.44f && BroadleafA && BroadACnt < 460)
                {
                    // island_tree_01: native 5.02 m -> target 7.0..11.0 m
                    const float S = Rng.FRandRange(1.40f, 2.18f) * HeightScaleMul;
                    BroadleafA->AddInstance(FTransform(Rot, LocCm, FVector(S, S * Rng.FRandRange(0.92f, 1.08f), S)));
                    ++BroadACnt;
                }
                else if (Pick < 0.80f && BroadleafB && BroadBCnt < 440)
                {
                    // island_tree_02: native 3.41 m -> target 6.5..10.2 m
                    const float S = Rng.FRandRange(1.90f, 2.98f) * HeightScaleMul;
                    BroadleafB->AddInstance(FTransform(Rot, LocCm, FVector(S, S * Rng.FRandRange(0.92f, 1.08f), S)));
                    ++BroadBCnt;
                }
                else if (Saplings && SaplingCnt < 360)
                {
                    // pine_sapling_medium: native 7.01 m -> target 3.2..5.2 m
                    const float S = Rng.FRandRange(0.46f, 0.74f) * HeightScaleMul;
                    Saplings->AddInstance(FTransform(Rot, LocCm, FVector(S, S, S * Rng.FRandRange(0.92f, 1.12f))));
                    ++SaplingCnt;
                }
            }
            else
            {
                if (Pick < 0.34f && Pines && PineCnt < 520)
                {
                    // pine_tree_01: native 14.86 m -> target 10.0..15.2 m
                    const float S = Rng.FRandRange(0.67f, 1.02f) * HeightScaleMul;
                    Pines->AddInstance(FTransform(Rot, LocCm, FVector(S, S, S * Rng.FRandRange(0.92f, 1.10f))));
                    ++PineCnt;
                }
                else if (Pick < 0.64f && Firs && FirCnt < 480)
                {
                    // fir_tree_01: native 14.52 m -> target 9.5..14.8 m
                    const float S = Rng.FRandRange(0.65f, 1.02f) * HeightScaleMul;
                    Firs->AddInstance(FTransform(Rot, LocCm, FVector(S, S, S * Rng.FRandRange(0.92f, 1.10f))));
                    ++FirCnt;
                }
                else if (Pick < 0.80f && Saplings && SaplingCnt < 360)
                {
                    const float S = Rng.FRandRange(0.43f, 0.74f) * HeightScaleMul;
                    Saplings->AddInstance(FTransform(Rot, LocCm, FVector(S, S, S)));
                    ++SaplingCnt;
                }
                else if (Pick < 0.90f && BroadleafA && BroadACnt < 460)
                {
                    const float S = Rng.FRandRange(1.40f, 2.08f) * HeightScaleMul;
                    BroadleafA->AddInstance(FTransform(Rot, LocCm, FVector(S, S, S)));
                    ++BroadACnt;
                }
                else if (BroadleafB && BroadBCnt < 440)
                {
                    const float S = Rng.FRandRange(1.90f, 2.82f) * HeightScaleMul;
                    BroadleafB->AddInstance(FTransform(Rot, LocCm, FVector(S, S, S)));
                    ++BroadBCnt;
                }
            }
        };

        auto AddUnderstoryAt = [&](double Xm, double Ym, float Hm, bool bMoist)
        {
            const FVector LocCm(Xm * 100.0, Ym * 100.0, Hm * 100.0 - 4.0);
            const FRotator Rot = RandTreeRot(Rng, 4.0f);
            const float Pick = Rng.FRand();
            if (bMoist && Pick < 0.42f && Ferns && FernCnt < 1400)
            {
                // fern_02: native 0.43 m -> target 0.45..0.95 m
                const float S = Rng.FRandRange(1.05f, 2.18f);
                Ferns->AddInstance(FTransform(Rot, LocCm, FVector(S, S, S * Rng.FRandRange(0.88f, 1.12f))));
                ++FernCnt;
            }
            else if (Pick < 0.68f && GrassMed && GrassMCnt < 4200)
            {
                // grass_medium_01: native 32x33x15 cm -> target 0.18..0.34 m short meadow tuft
                const float XY = Rng.FRandRange(1.5f, 2.7f);
                const float Z = Rng.FRandRange(1.2f, 2.3f);
                GrassMed->AddInstance(FTransform(Rot, LocCm, FVector(XY, XY, Z)));
                ++GrassMCnt;
            }
            else if (GrassBermuda && GrassBCnt < 2600)
            {
                // grass_bermuda_01: native 7x8x15 cm -> target 0.18..0.36 m clump
                const float XY = Rng.FRandRange(2.2f, 3.8f);
                const float Z = Rng.FRandRange(1.2f, 2.4f);
                GrassBermuda->AddInstance(FTransform(Rot, LocCm, FVector(XY, XY, Z)));
                ++GrassBCnt;
            }
        };

        // 1. Primary multi-scale Perlin woodland groves, foothill conifer stands & open meadows across [-340..+340 m]
        for (int32 i = 0; i < 20000; ++i)
        {
            const double Xm = Rng.FRandRange(-340.0f, 340.0f);
            const double Ym = Rng.FRandRange(-340.0f, 340.0f);
            const int32 Ix = FMath::RoundToInt(Xm + 504.0);
            const int32 Iy = FMath::RoundToInt(Ym + 504.0);
            const float Hm = SampleH(Ix, Iy);
            const float DX = (SampleH(Ix + 1, Iy) - SampleH(Ix - 1, Iy)) * 0.5f;
            const float DY = (SampleH(Ix, Iy + 1) - SampleH(Ix, Iy - 1)) * 0.5f;
            const float SlopeDeg = FMath::RadiansToDegrees(FMath::Atan(FMath::Sqrt(DX * DX + DY * DY)));

            const FVector2D PosCm(Xm * 100.0, Ym * 100.0);
            double RivHW = 1200.0, RdHW = 360.0;
            const double RivDist = MinDistToSplineXY(PosCm, RiverPts, RivHW);
            const double RdDist = MinDistToSplineXY(PosCm, RoadPts, RdHW);

            // Roadside shoulder gravel pebbles, loose rocks, twigs & encroaching irregular grass tufts
            if (RdDist >= RdHW - 90.0 && RdDist <= RdHW + 480.0 && RivDist >= RivHW + 220.0 && SlopeDeg < 22.0f)
            {
                const float VergeN = FMath::PerlinNoise2D(FVector2D(Xm * 0.28 + 1.9, Ym * 0.28 - 4.2)) * 0.5f + 0.5f;
                if (RdDist >= RdHW - 45.0 && RoadsidePebbles && PebbleCnt < 2200 && Rng.FRand() < 0.85f)
                {
                    // boulder_01: native 1.83 m max -> target 0.10..0.48 m loose stones & gravel clumps
                    const float S = Rng.FRandRange(0.06f, 0.28f);
                    RoadsidePebbles->AddInstance(FTransform(RandTreeRot(Rng, 24.0f), FVector(Xm * 100.0, Ym * 100.0, Hm * 100.0 - 3.0),
                        FVector(S, S * Rng.FRandRange(0.65f, 1.25f), S * Rng.FRandRange(0.42f, 0.78f))));
                    ++PebbleCnt;
                }
                else if (RdDist <= RdHW + 240.0 && VergeN > 0.44f && Rng.FRand() < 0.72f)
                {
                    // Irregular grass tufts & low weeds encroaching onto rough dirt road shoulders
                    const FVector VLoc(Xm * 100.0, Ym * 100.0, Hm * 100.0 - 4.0);
                    if (GrassMed && GrassMCnt < 5600 && Rng.FRand() < 0.55f)
                    {
                        const float XY = Rng.FRandRange(1.8f, 3.2f);
                        const float Z = Rng.FRandRange(1.6f, 3.2f);
                        GrassMed->AddInstance(FTransform(RandTreeRot(Rng, 5.0f), VLoc, FVector(XY, XY, Z)));
                        ++GrassMCnt;
                    }
                    else if (GrassBermuda && GrassBCnt < 3800 && Rng.FRand() < 0.80f)
                    {
                        const float XY = Rng.FRandRange(2.8f, 4.8f);
                        const float Z = Rng.FRandRange(1.8f, 3.6f);
                        GrassBermuda->AddInstance(FTransform(RandTreeRot(Rng, 6.0f), VLoc, FVector(XY, XY, Z)));
                        ++GrassBCnt;
                    }
                    else if (LowShrubs && LowShrubCnt < 920)
                    {
                        const float Sc = Rng.FRandRange(1.2f, 2.4f);
                        LowShrubs->AddInstance(FTransform(RandTreeRot(Rng, 6.0f), VLoc, FVector(Sc * 1.1f, Sc * 1.1f, Sc * 0.72f)));
                        ++LowShrubCnt;
                    }
                }
                else if (DryBranches && BranchCnt < 800 && Rng.FRand() < 0.45f)
                {
                    const float S = Rng.FRandRange(0.45f, 1.15f);
                    DryBranches->AddInstance(FTransform(RandTreeRot(Rng, 14.0f), FVector(Xm * 100.0, Ym * 100.0, Hm * 100.0 - 3.5),
                        FVector(S, S, S)));
                    ++BranchCnt;
                }
                continue;
            }

            // Strict spline exclusion buffers for all vegetation & large rocks
            if (RdDist < RdHW + 460.0 || RivDist < RivHW + 220.0 || Hm < WaterZCm / 100.0f + 0.28f)
            {
                continue;
            }

            const float MacroGrove = FMath::PerlinNoise2D(FVector2D(Xm * 0.016 + 3.1, Ym * 0.016 - 1.7)) * 0.5f + 0.5f;
            const float MicroClump = FMath::PerlinNoise2D(FVector2D(Xm * 0.055 - 2.4, Ym * 0.055 + 4.8)) * 0.5f + 0.5f;
            const float GroveDensity = MacroGrove * 0.72f + MicroClump * 0.28f;
            const bool bRiparian = (RivDist < RivHW + 5800.0);

            if (SlopeDeg > 18.0f && SlopeDeg < 48.0f)
            {
                if (Rng.FRand() < 0.42f)
                {
                    const FVector LocCm(Xm * 100.0, Ym * 100.0, Hm * 100.0 - 18.0);
                    if (BouldersA && BoulderACnt < 520 && Rng.FRand() < 0.55f)
                    {
                        const float S = Rng.FRandRange(0.75f, 1.75f);
                        BouldersA->AddInstance(FTransform(RandTreeRot(Rng, 18.0f), LocCm, FVector(S, S * Rng.FRandRange(0.78f, 1.25f), S * 0.85f)));
                        ++BoulderACnt;
                    }
                    else if (BouldersB && BoulderBCnt < 480)
                    {
                        const float S = Rng.FRandRange(0.55f, 1.42f);
                        BouldersB->AddInstance(FTransform(RandTreeRot(Rng, 16.0f), LocCm, FVector(S, S * Rng.FRandRange(0.80f, 1.22f), S * 0.88f)));
                        ++BoulderBCnt;
                    }
                }
                continue;
            }

            if (bRiparian && RivDist < RivHW + 2100.0 && SlopeDeg < 22.0f && Rng.FRand() < 0.16f)
            {
                const FVector LocCm(Xm * 100.0, Ym * 100.0, Hm * 100.0 - 15.0);
                if (BouldersA && BoulderACnt < 420 && Rng.FRand() < 0.55f)
                {
                    const float S = Rng.FRandRange(0.55f, 1.32f);
                    BouldersA->AddInstance(FTransform(RandTreeRot(Rng, 14.0f), LocCm, FVector(S, S * 0.90f, S * 0.72f)));
                    ++BoulderACnt;
                }
                else if (BouldersB && BoulderBCnt < 380)
                {
                    const float S = Rng.FRandRange(0.45f, 1.05f);
                    BouldersB->AddInstance(FTransform(RandTreeRot(Rng, 14.0f), LocCm, FVector(S, S * 0.92f, S * 0.74f)));
                    ++BoulderBCnt;
                }
                continue;
            }

            // Tightly clustered woodland groves & riparian treelines with crisp open meadow corridors
            if (SlopeDeg < 24.0f && Hm < 28.0f && (GroveDensity > 0.54f || (bRiparian && GroveDensity > 0.44f)) && Rng.FRand() < 0.24f)
            {
                AddTreeAt(Xm, Ym, Hm, bRiparian, 1.0f);

                // Spawn 1-2 tight companion trees (2.8..6.8 m apart) so groves read as dense stands!
                const int32 MateTrees = Rng.RandRange(1, 2);
                for (int32 m = 0; m < MateTrees; ++m)
                {
                    const double MAng = Rng.FRandRange(0.0f, 6.283185f);
                    const double MDistM = Rng.FRandRange(2.8f, 6.8f);
                    const double MX = Xm + FMath::Cos(MAng) * MDistM;
                    const double MY = Ym + FMath::Sin(MAng) * MDistM;
                    const FVector2D MPos(MX * 100.0, MY * 100.0);
                    double MRivHW = 1200.0, MRdHW = 360.0;
                    if (MinDistToSplineXY(MPos, RoadPts, MRdHW) < MRdHW + 460.0 ||
                        MinDistToSplineXY(MPos, RiverPts, MRivHW) < MRivHW + 220.0)
                    {
                        continue;
                    }
                    const float MH = SampleH(FMath::RoundToInt(MX + 504.0), FMath::RoundToInt(MY + 504.0));
                    if (MH < WaterZCm / 100.0f + 0.30f) continue;
                    AddTreeAt(MX, MY, MH, bRiparian, Rng.FRandRange(0.84f, 1.12f));
                }

                // Spawn companion understory cluster (shrubs, fern/grass, occasional fallen log) right inside the grove
                const int32 SubCount = Rng.RandRange(2, 4);
                for (int32 s = 0; s < SubCount; ++s)
                {
                    const double Ang = Rng.FRandRange(0.0f, 6.283185f);
                    const double DistM = Rng.FRandRange(1.8f, 6.4f);
                    const double SX = Xm + FMath::Cos(Ang) * DistM;
                    const double SY = Ym + FMath::Sin(Ang) * DistM;
                    const FVector2D SPos(SX * 100.0, SY * 100.0);
                    double SRivHW = 1200.0, SRdHW = 360.0;
                    if (MinDistToSplineXY(SPos, RoadPts, SRdHW) < SRdHW + 460.0 ||
                        MinDistToSplineXY(SPos, RiverPts, SRivHW) < SRivHW + 220.0)
                    {
                        continue;
                    }
                    const float SH = SampleH(FMath::RoundToInt(SX + 504.0), FMath::RoundToInt(SY + 504.0));
                    if (SH < WaterZCm / 100.0f + 0.30f) continue;

                    const float SPick = Rng.FRand();
                    if (SPick < 0.30f && RooibosShrubs && RooibosCnt < 950)
                    {
                        // island_tree_02 scaled small & sunk -35 cm -> lush multi-stem 1.2..2.0 m green bush!
                        const float Sc = Rng.FRandRange(0.36f, 0.58f);
                        RooibosShrubs->AddInstance(FTransform(RandTreeRot(Rng, 6.0f), FVector(SX * 100.0, SY * 100.0, SH * 100.0 - 35.0),
                            FVector(Sc * Rng.FRandRange(0.95f, 1.15f), Sc * Rng.FRandRange(0.95f, 1.15f), Sc * 0.90f)));
                        ++RooibosCnt;
                    }
                    else if (SPick < 0.52f && LowShrubs && LowShrubCnt < 750)
                    {
                        // shrub_03: native 0.40 m tall -> target 0.95..1.90 m
                        const float Sc = Rng.FRandRange(2.38f, 4.75f);
                        LowShrubs->AddInstance(FTransform(RandTreeRot(Rng, 5.0f), FVector(SX * 100.0, SY * 100.0, SH * 100.0 - 10.0),
                            FVector(Sc * 1.15f, Sc * 1.15f, Sc)));
                        ++LowShrubCnt;
                    }
                    else if (SPick < 0.57f && DeadTrunks && TrunkCnt < 120)
                    {
                        // dead_tree_trunk: native 3.05 m long -> target 3.6..6.0 m
                        const float Sc = Rng.FRandRange(1.18f, 1.96f);
                        DeadTrunks->AddInstance(FTransform(RandTreeRot(Rng, 8.0f), FVector(SX * 100.0, SY * 100.0, SH * 100.0 - 10.0),
                            FVector(Sc, Sc * 1.15f, Sc * 1.15f)));
                        ++TrunkCnt;
                    }
                    else if (SPick < 0.66f && DryBranches && BranchCnt < 800)
                    {
                        const float Sc = Rng.FRandRange(0.95f, 1.85f);
                        DryBranches->AddInstance(FTransform(RandTreeRot(Rng, 10.0f), FVector(SX * 100.0, SY * 100.0, SH * 100.0 - 5.0),
                            FVector(Sc, Sc, Sc)));
                        ++BranchCnt;
                    }
                    else
                    {
                        AddUnderstoryAt(SX, SY, SH, bRiparian);
                    }
                }
            }
            else if (SlopeDeg < 26.0f && Hm < 22.0f)
            {
                if (GroveDensity > 0.44f && Rng.FRand() < 0.14f)
                {
                    if (RooibosShrubs && RooibosCnt < 950 && Rng.FRand() < 0.58f)
                    {
                        const float Sc = Rng.FRandRange(0.36f, 0.56f);
                        RooibosShrubs->AddInstance(FTransform(RandTreeRot(Rng, 6.0f), FVector(Xm * 100.0, Ym * 100.0, Hm * 100.0 - 35.0),
                            FVector(Sc * 1.05f, Sc * 1.05f, Sc * 0.88f)));
                        ++RooibosCnt;
                    }
                    else if (LowShrubs && LowShrubCnt < 750)
                    {
                        const float Sc = Rng.FRandRange(2.38f, 4.35f);
                        LowShrubs->AddInstance(FTransform(RandTreeRot(Rng, 5.0f), FVector(Xm * 100.0, Ym * 100.0, Hm * 100.0 - 10.0),
                            FVector(Sc * 1.1f, Sc * 1.1f, Sc)));
                        ++LowShrubCnt;
                    }
                }
                else if (Rng.FRand() < 0.65f)
                {
                    AddUnderstoryAt(Xm, Ym, Hm, bRiparian);
                }
            }
        }

        // 2. Deterministic off-road meadow grass, ferns & shrubs around Act 3 crater impact zone (-22..+4 m, 4..34 m)
        //    (strictly respecting road & river exclusions; names match ClearFoliageAroundBlast!)
        {
            int32 PlacedGround = 0;
            for (int32 i = 0; i < 320 && PlacedGround < 110; ++i)
            {
                const double Xm = Rng.FRandRange(-22.0f, 4.0f);
                const double Ym = Rng.FRandRange(4.0f, 34.0f);
                const FVector2D PosCm(Xm * 100.0, Ym * 100.0);
                double RivHW = 1200.0, RdHW = 360.0;
                const float Hm = SampleH(FMath::RoundToInt(Xm + 504.0), FMath::RoundToInt(Ym + 504.0));
                if (MinDistToSplineXY(PosCm, RoadPts, RdHW) < RdHW + 460.0 ||
                    MinDistToSplineXY(PosCm, RiverPts, RivHW) < RivHW + 220.0 || Hm < WaterZCm / 100.0f + 0.35f)
                {
                    continue;
                }
                AddUnderstoryAt(Xm, Ym, Hm, true);
                ++PlacedGround;
            }
            int32 PlacedShrub = 0;
            for (int32 i = 0; i < 160 && PlacedShrub < 24; ++i)
            {
                const double Xm = Rng.FRandRange(-22.0f, 4.0f);
                const double Ym = Rng.FRandRange(4.0f, 34.0f);
                const FVector2D PosCm(Xm * 100.0, Ym * 100.0);
                double RivHW = 1200.0, RdHW = 360.0;
                const float Hm = SampleH(FMath::RoundToInt(Xm + 504.0), FMath::RoundToInt(Ym + 504.0));
                if (MinDistToSplineXY(PosCm, RoadPts, RdHW) < RdHW + 460.0 ||
                    MinDistToSplineXY(PosCm, RiverPts, RivHW) < RivHW + 220.0 || Hm < WaterZCm / 100.0f + 0.35f)
                {
                    continue;
                }
                if (RooibosShrubs && (i % 2 == 0))
                {
                    const float Sc = Rng.FRandRange(0.34f, 0.54f);
                    RooibosShrubs->AddInstance(FTransform(RandTreeRot(Rng, 5.5f), FVector(Xm * 100.0, Ym * 100.0, Hm * 100.0 - 34.0),
                        FVector(Sc * 1.08f, Sc * 1.08f, Sc * 0.86f)));
                    ++RooibosCnt;
                }
                else if (LowShrubs)
                {
                    const float Sc = Rng.FRandRange(2.45f, 4.25f);
                    LowShrubs->AddInstance(FTransform(RandTreeRot(Rng, 4.5f), FVector(Xm * 100.0, Ym * 100.0, Hm * 100.0 - 10.0),
                        FVector(Sc * 1.15f, Sc * 1.15f, Sc)));
                    ++LowShrubCnt;
                }
                ++PlacedShrub;
            }
        }

        // 3. Curated Act 2 riverbank boulder, broadleaf, fern & driftwood showcase cluster near (-24..+12 m, -36..-12 m)
        for (int32 i = 0; i < 64; ++i)
        {
            const double Xm = Rng.FRandRange(-24.0f, 12.0f);
            const double Ym = Rng.FRandRange(-36.0f, -12.0f);
            const float Hm = SampleH(FMath::RoundToInt(Xm + 504.0), FMath::RoundToInt(Ym + 504.0));
            const FVector2D PosCm(Xm * 100.0, Ym * 100.0);
            double RivHW = 1200.0, RdHW = 360.0;
            const double RivDist = MinDistToSplineXY(PosCm, RiverPts, RivHW);
            const double RdDist = MinDistToSplineXY(PosCm, RoadPts, RdHW);
            if (RivDist < RivHW + 220.0 || RivDist > RivHW + 1250.0 || RdDist < RdHW + 460.0 || Hm < WaterZCm / 100.0f + 0.25f)
            {
                continue;
            }
            const FVector LocCm(Xm * 100.0, Ym * 100.0, Hm * 100.0 - 14.0);
            if (i < 12 && BouldersA)
            {
                const float S = Rng.FRandRange(0.70f, 1.38f);
                BouldersA->AddInstance(FTransform(RandTreeRot(Rng, 14.0f), LocCm, FVector(S, S * 0.90f, S * 0.72f)));
                ++BoulderACnt;
            }
            else if (i < 22 && BouldersB)
            {
                const float S = Rng.FRandRange(0.55f, 1.05f);
                BouldersB->AddInstance(FTransform(RandTreeRot(Rng, 14.0f), LocCm, FVector(S, S * 0.90f, S * 0.75f)));
                ++BoulderBCnt;
            }
            else if (i < 30)
            {
                AddTreeAt(Xm, Ym, Hm, true, 1.0f);
            }
            else if (i < 34 && DeadTrunks)
            {
                const float Sc = Rng.FRandRange(1.25f, 1.85f);
                DeadTrunks->AddInstance(FTransform(RandTreeRot(Rng, 10.0f), LocCm + FVector(0, 0, 4.0), FVector(Sc, Sc * 1.15f, Sc * 1.15f)));
                ++TrunkCnt;
            }
            else
            {
                AddUnderstoryAt(Xm, Ym, Hm, true);
            }
        }

        // 4. Dedicated spline-following roadside scatter pass along RoadPts (both left & right verges)
        //    guarantees dense gravel pebbles, twigs, and encroaching irregular grass tufts along the road edge!
        {
            int32 RdPebblesAdded = 0;
            int32 RdGrassMAdded = 0;
            int32 RdGrassBAdded = 0;
            int32 RdShrubsAdded = 0;
            int32 RdBranchesAdded = 0;
            for (int32 s = 0; s + 1 < RoadPts.Num(); ++s)
            {
                const FVector2D A(RoadPts[s].XCm, RoadPts[s].YCm);
                const FVector2D B(RoadPts[s + 1].XCm, RoadPts[s + 1].YCm);
                const FVector2D Seg = B - A;
                const double SegLen = Seg.Size();
                if (SegLen < 1.0) continue;
                const FVector2D Dir = Seg / SegLen;
                const FVector2D Right(-Dir.Y, Dir.X);
                const double MidHW = 0.5 * (RoadPts[s].HalfWidthCm + RoadPts[s + 1].HalfWidthCm);

                for (double DistAlong = 0.0; DistAlong < SegLen; DistAlong += 36.0)
                {
                    const FVector2D BaseXY = A + Dir * DistAlong;
                    const double BaseXm = BaseXY.X / 100.0;
                    if (BaseXm < -320.0 || BaseXm > 320.0) continue;

                    for (int32 Side = -1; Side <= 1; Side += 2)
                    {
                        const double LatBase = (Side > 0) ? 1.0 : -1.0;
                        // Loose shoulder gravel pebbles / small rocks (clearly visible near boots & road edges!)
                        if (RoadsidePebbles && RdPebblesAdded < 3800 && Rng.FRand() < 0.88f)
                        {
                            const double LatCm = MidHW + Rng.FRandRange(-180.0f, 240.0f);
                            const FVector2D PXY = BaseXY + Right * (LatBase * LatCm) + Dir * Rng.FRandRange(-20.0f, 20.0f);
                            double RivHW = 1200.0;
                            if (MinDistToSplineXY(PXY, RiverPts, RivHW) >= RivHW + 220.0)
                            {
                                const double PXm = PXY.X / 100.0;
                                const double PYm = PXY.Y / 100.0;
                                const float Hm = SampleH(FMath::RoundToInt(PXm + 504.0), FMath::RoundToInt(PYm + 504.0));
                                if (Hm >= WaterZCm / 100.0f + 0.30f)
                                {
                                    const float S = Rng.FRandRange(0.06f, 0.25f);
                                    const float Embed = Rng.FRandRange(0.3f, 1.2f);
                                    RoadsidePebbles->AddInstance(FTransform(
                                        RandTreeRot(Rng, 22.0f),
                                        FVector(PXY.X, PXY.Y, Hm * 100.0 - Embed),
                                        FVector(S, S * Rng.FRandRange(0.65f, 1.30f), S * Rng.FRandRange(0.42f, 0.76f))));
                                    ++PebbleCnt;
                                    ++RdPebblesAdded;
                                }
                            }
                        }

                        // Patchy irregular low verge grass tufts, weeds & occasional twigs encroaching onto road edges
                        const double JitterAlong = Rng.FRandRange(-22.0f, 22.0f);
                        const double VLatCm = MidHW + Rng.FRandRange(-95.0f, 440.0f);
                        const FVector2D VXY = BaseXY + Right * (LatBase * VLatCm) + Dir * JitterAlong;
                        const double VXm = VXY.X / 100.0;
                        const double VYm = VXY.Y / 100.0;
                        const float VergeN = FMath::PerlinNoise2D(FVector2D(VXm * 0.32 + 4.7, VYm * 0.32 - 2.9)) * 0.5f + 0.5f;
                        if (VergeN <= 0.44f) continue;

                        double RivHW = 1200.0;
                        if (MinDistToSplineXY(VXY, RiverPts, RivHW) < RivHW + 220.0) continue;

                        const int32 Ix = FMath::RoundToInt(VXm + 504.0);
                        const int32 Iy = FMath::RoundToInt(VYm + 504.0);
                        const float Hm = SampleH(Ix, Iy);
                        if (Hm < WaterZCm / 100.0f + 0.30f) continue;
                        const float DX = (SampleH(Ix + 1, Iy) - SampleH(Ix - 1, Iy)) * 0.5f;
                        const float DY = (SampleH(Ix, Iy + 1) - SampleH(Ix, Iy - 1)) * 0.5f;
                        const float SlopeDeg = FMath::RadiansToDegrees(FMath::Atan(FMath::Sqrt(DX * DX + DY * DY)));
                        if (SlopeDeg > 24.0f) continue;

                        const FVector VLoc(VXY.X, VXY.Y, Hm * 100.0 - 2.5);
                        const float Pick = Rng.FRand();
                        if (Pick < 0.44f && GrassMed && RdGrassMAdded < 1100)
                        {
                            const float XY = Rng.FRandRange(1.15f, 2.15f);
                            const float Z = Rng.FRandRange(0.70f, 1.48f);
                            GrassMed->AddInstance(FTransform(RandTreeRot(Rng, 6.0f), VLoc, FVector(XY, XY, Z)));
                            ++GrassMCnt;
                            ++RdGrassMAdded;
                        }
                        else if (Pick < 0.80f && GrassBermuda && RdGrassBAdded < 1100)
                        {
                            const float XY = Rng.FRandRange(1.85f, 3.35f);
                            const float Z = Rng.FRandRange(0.80f, 1.55f);
                            GrassBermuda->AddInstance(FTransform(RandTreeRot(Rng, 6.0f), VLoc, FVector(XY, XY, Z)));
                            ++GrassBCnt;
                            ++RdGrassBAdded;
                        }
                        else if (Pick < 0.90f && LowShrubs && RdShrubsAdded < 240)
                        {
                            const float Sc = Rng.FRandRange(0.62f, 1.20f);
                            LowShrubs->AddInstance(FTransform(RandTreeRot(Rng, 6.0f), VLoc, FVector(Sc * 1.1f, Sc * 1.1f, Sc * 0.55f)));
                            ++LowShrubCnt;
                            ++RdShrubsAdded;
                        }
                        else if (DryBranches && RdBranchesAdded < 450)
                        {
                            const float S = Rng.FRandRange(0.40f, 0.95f);
                            DryBranches->AddInstance(FTransform(RandTreeRot(Rng, 12.0f), VLoc, FVector(S, S, S)));
                            ++BranchCnt;
                            ++RdBranchesAdded;
                        }
                    }
                }
            }
        }

        for (auto* C : {Pines, Firs, Saplings, BroadleafA, BroadleafB, RooibosShrubs, LowShrubs, Ferns, GrassMed, GrassBermuda,
                        DeadTrunks, DryBranches, BouldersA, BouldersB, RoadsidePebbles})
        {
            if (C) C->BuildTreeIfOutdated(false, true);
        }
        UE_LOG(LogTemp, Display,
            TEXT("TERRAIN_BUILD_PCG pines=%d firs=%d saplings=%d broadA=%d broadB=%d rooibos=%d lowShrub=%d ferns=%d grassM=%d grassB=%d trunks=%d branches=%d boulderA=%d boulderB=%d pebbles=%d"),
            PineCnt, FirCnt, SaplingCnt, BroadACnt, BroadBCnt, RooibosCnt, LowShrubCnt, FernCnt, GrassMCnt, GrassBCnt,
            TrunkCnt, BranchCnt, BoulderACnt, BoulderBCnt, PebbleCnt);
    }

    // 6. Spawn NavMeshBoundsVolume covering the central operational corridor (840x840x240 m, DynamicModifiersOnly)
    if (ANavMeshBoundsVolume* NavVol = World->SpawnActor<ANavMeshBoundsVolume>(FVector(0.0, 0.0, 1500.0), FRotator::ZeroRotator))
    {
        NavVol->SetActorScale3D(FVector(420.0, 420.0, 120.0));
    }

    // 7. Save map package to /Game/Maps/NaturalValley.umap
    const FString MapFilename = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Maps/NaturalValley.umap"));
    const bool bSaved = UEditorLoadingAndSavingUtils::SaveMap(World, TEXT("/Game/Maps/NaturalValley"));
    UE_LOG(LogTemp, Display, TEXT("TERRAIN_BUILD_MAP saved=%d edit_layers=%d nanite=%d path=%s"),
        bSaved ? 1 : 0, Landscape->GetLayersConst().Num(), Landscape->IsNaniteEnabled() ? 1 : 0, *MapFilename);
    return bSaved;
#endif
}
