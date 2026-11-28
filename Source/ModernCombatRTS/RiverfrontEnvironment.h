#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverfrontEnvironment.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInterface;
class UProceduralMeshComponent;
class UStaticMesh;
class USkeletalMesh;

enum class ERiverShape : uint8 { Box, Cylinder, Sphere, Cone };
enum class ERiverfrontShelter : uint8 { Open, Cover, Concealment };

struct FRiverfrontShelterSpot
{
    FVector2D Position;
    ERiverfrontShelter Kind = ERiverfrontShelter::Open;
};

UCLASS()
class ARiverfrontEnvironment : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontEnvironment();
    void Build();
    float SurfaceZ(FVector2D Position) const;
    bool CanMoveTo(FVector2D Position, float Clearance) const;
    bool HasClearShot(FVector2D Origin, FVector2D Target) const;
    FRiverfrontShelterSpot FindInfantryShelter(FVector2D Position, FVector2D Facing) const;
    UMaterialInterface* GetSurface(FName Name) const;
    USkeletalMesh* GetUSInfantryBody() const { return USInfantryBody; }
    UStaticMesh* GetUSInfantryHead(int32 Index) const { return USInfantryHeads[Index]; }
    USkeletalMesh* GetOpforInfantryBody(int32 Index) const { return OpforInfantryBodies[Index]; }
    UStaticMesh* GetShape(ERiverShape Shape) const;
    UStaticMesh* GetInfantryMesh(FName Name) const { return InfantryMeshes.FindRef(Name); }

private:
    static float RiverCenter(float Y);
    static float RiverHalfWidth(float Y);
    static float Height(float X, float Y);
    void BuildTerrain();
    void BuildInfrastructure();
    void BuildIndustry();
    void BuildVegetation();
    void BuildLighting();
    void Piece(ERiverShape Shape, FName Surface, FVector Position, FVector Size, FRotator Rotation = FRotator::ZeroRotator);
    void Box(FName Surface, FVector Position, FVector Size, FRotator Rotation = FRotator::ZeroRotator);
    void Beam(FName Surface, FVector A, FVector B, double Width, double Depth);
    void Warehouse(FVector2D Center, FVector2D Size, double Eave, double Rise, FName Surface);
    void Silo(FVector2D Center, double Radius, double Height, FName Surface);
    void Container(FVector2D Center, FName Surface, bool bStacked = false);
    void Tree(FVector2D Position, double Height, FRandomStream& Rng, bool bPine);
    void Crown(FVector Center, FVector Radii, const FLinearColor& Tint, double Seed);
    void Lot(FVector2D Center, FVector2D Size, FName Surface);

    UPROPERTY()
    TObjectPtr<USkeletalMesh> USInfantryBody;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMesh>> USInfantryHeads;

    UPROPERTY()
    TArray<TObjectPtr<USkeletalMesh>> OpforInfantryBodies;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMesh>> Shapes;

    UPROPERTY()
    TMap<FName, TObjectPtr<UMaterialInterface>> Surfaces;

    UPROPERTY()
    TMap<FName, TObjectPtr<UStaticMesh>> InfantryMeshes;

    UPROPERTY()
    TMap<FName, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Batches;

    UPROPERTY()
    TObjectPtr<UHierarchicalInstancedStaticMeshComponent> DetailedTrees;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> Ground;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> Water;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> Canopies;

    TArray<FVector> CrownPositions;
    TArray<FVector> CrownNormals;
    TArray<FVector2D> CrownUVs;
    TArray<FLinearColor> CrownTints;
    TArray<int32> CrownIndices;
    TArray<FBox2D> Obstacles;
    TArray<FBox2D> LowCover;
    TArray<FVector2D> Brush;
    TArray<FBox2D> PavedAreas;
};
