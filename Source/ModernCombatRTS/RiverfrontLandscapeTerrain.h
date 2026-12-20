#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RiverfrontLandscapeTerrain.generated.h"

class AActor;
class UDecalComponent;
class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialParameterCollection;
class UProceduralMeshComponent;
class UStaticMesh;
class USplineComponent;

/**
 * Runtime actor representing a natural biome river/road spline & Single Layer Water surface
 * authored into /Game/Maps/NaturalValley.umap.
 */
UCLASS()
class ARiverfrontValleyRiver : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontValleyRiver();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Riverfront|Terrain")
    TObjectPtr<UProceduralMeshComponent> WaterMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Riverfront|Terrain")
    TObjectPtr<USplineComponent> RiverSpline;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Riverfront|Terrain")
    float WaterLevelZCm = -35.0f;
};

UCLASS()
class ARiverfrontValleyRoad : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontValleyRoad();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Riverfront|Terrain")
    TObjectPtr<USplineComponent> RoadSpline;
};

/**
 * Editor-only map builder invoked from Tools/build_natural_valley_map.py to generate
 * /Game/Maps/NaturalValley.umap with ALandscape + Edit Layers + Nanite + RVT Volumes +
 * Single Layer Water River + Carved Road Spline + PCG Nature Scatter + Dynamic NavMesh Bounds.
 */
UCLASS()
class URiverfrontTerrainBuilderLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category = "Riverfront|Terrain")
    static bool BuildNaturalValleyLandscapeMap();
};
