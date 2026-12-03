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
enum class ERiverfrontMapKind : uint8 { Riverfront, Sandbox };

enum class ERiverfrontCoverType : uint8
{
    JerseyWall,
    SandbagEmplacement,
    HescoBastion,
    RubblePile,
    HiluxWreck,
    T72Wreck,
    BMP2Wreck,
};

enum class ERiverfrontConcealmentType : uint8
{
    TallGrass,
    DenseBrush,
    WoodlandCopse,
    CamoNetting,
    Cornfield,
    SmokeScreen,
};

struct FRiverfrontCoverEntry
{
    FBox2D Bounds = FBox2D(ForceInit);
    FVector2D Center = FVector2D::ZeroVector;
    FVector2D Size = FVector2D::ZeroVector;
    bool bNorthSouth = true;
    ERiverfrontCoverType Type = ERiverfrontCoverType::JerseyWall;
    float SmallArmsMult = 0.50f;
    float BlastMult = 1.00f;
    bool bOmnidirectional = false;
    float HeightM = 1.20f;
};

struct FRiverfrontConcealmentEntry
{
    FBox2D Bounds = FBox2D(ForceInit);
    FVector2D Center = FVector2D::ZeroVector;
    double Radius = 2.8;
    ERiverfrontConcealmentType Type = ERiverfrontConcealmentType::TallGrass;
    float DetectionMult = 0.55f;
    float SmallArmsAimMult = 0.75f;
    bool bBlocksLOSThrough = false;
    bool bSlowsMovement = false;
};

struct FRiverfrontDynamicSmokeCloud
{
    uint32 Id = 0;
    FVector2D Center = FVector2D::ZeroVector;
    FVector2D AxisRight = FVector2D(0.0, 1.0);
    double Radius = 4.0;
    double HalfWidth = 3.8;
    double HalfDepth = 2.1;
};

struct FRiverfrontShelterSpot
{
    FVector2D Position;
    ERiverfrontShelter Kind = ERiverfrontShelter::Open;
};

struct FRiverfrontBarrierCrossInfo
{
    FBox2D Bounds = FBox2D(ForceInit);
    FVector2D Center = FVector2D::ZeroVector;
    FVector2D ThroughNormal = FVector2D(1.0, 0.0);
    FVector2D AlongWall = FVector2D(0.0, 1.0);
    double WallLen = 0.0;
    double HalfThick = 0.4;
    double HeightM = 1.20;
    bool bVaultable = false;
};

enum class ERiverfrontImpactSurface : uint8
{
    Dirt,
    Concrete,
    Wood,
    Metal,
};

struct FRiverfrontBulletHit
{
    FVector WorldPos = FVector::ZeroVector;   // Hit point in cm
    FVector Normal = FVector::UpVector;       // Outward surface normal
    ERiverfrontImpactSurface Surface = ERiverfrontImpactSurface::Dirt;
    bool bCanPockmark = false;
    bool bHitVerticalCover = false;
};

UCLASS()
class ARiverfrontEnvironment : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontEnvironment();
    void Build(ERiverfrontMapKind InMapKind = ERiverfrontMapKind::Riverfront, double InSandboxSize = 80.0);
    void ResizeSandbox(double NewSizeMetres);
    bool AddSandboxCoverWall(FVector2D Center, bool bNorthSouth);
    bool AddSandboxCover(FVector2D Center, bool bNorthSouth, ERiverfrontCoverType Type);
    bool AddSandboxConcealment(FVector2D Center, bool bNorthSouth, ERiverfrontConcealmentType Type);
    void ClearSandboxWalls();
    static const TCHAR* CoverTypeLabel(ERiverfrontCoverType Type);
    static const TCHAR* ConcealmentTypeLabel(ERiverfrontConcealmentType Type);
    bool IsSandbox() const { return MapKind == ERiverfrontMapKind::Sandbox; }
    double GetSandboxSize() const { return SandboxSize; }
    const FBox2D& GetPlayableBounds() const { return PlayableBounds; }
    bool HasNoObstacles() const { return Obstacles.IsEmpty() && LowCover.IsEmpty(); }
    float SurfaceZ(FVector2D Position) const;
    bool CanMoveTo(FVector2D Position, float Clearance) const;
    bool HasClearShot(FVector2D Origin, FVector2D Target) const;
    bool IsInDirectionalCover(FVector2D DefenderPos, FVector2D AttackerPos) const;
    bool EvaluateCover(FVector2D DefenderPos, FVector2D AttackerPos, ERiverfrontCoverType& OutType,
        float& OutSmallArmsMult, float& OutBlastMult) const;
    bool EvaluateConcealment(FVector2D Position, ERiverfrontConcealmentType& OutType,
        float& OutDetectionMult, float& OutSmallArmsAimMult) const;
    bool IsLineBlockedBySmoke(FVector2D Origin, FVector2D Target) const;
    void SetDynamicSmokeCloud(uint32 CloudId, FVector2D Center, double Radius,
        FVector2D AxisRight = FVector2D(0.0, 1.0), double HalfWidth = 3.8, double HalfDepth = 2.1);
    void RemoveDynamicSmokeCloud(uint32 CloudId);
    void ClearDynamicSmokeClouds();
    float GetMovementSpeedMultiplier(FVector2D Position) const;
    bool FindCoverWallNear(FVector2D AnchorPos, FVector2D ThreatDir, FBox2D& OutBarrier,
        FVector2D& OutSafeCenter, FVector2D& OutSafeNormal, FVector2D& OutAlongWall, double& OutWallLength) const;
    bool FindCoverWallAheadOnLane(FVector2D TeamPos, FVector2D RouteOrigin, FVector2D Forward, FVector2D Right,
        double LaneSign, double MinForward, double MaxForward, FVector2D& OutAnchor, double& OutRouteAdvance) const;
    bool FindBarrierBetween(FVector2D From, FVector2D To, FRiverfrontBarrierCrossInfo& OutInfo) const;
    FRiverfrontBulletHit TraceBulletImpact(const FVector& MuzzleCm, const FVector& AimTargetCm) const;
    void AddBulletPockmark(const FVector& WorldPosCm, const FVector& Normal, ERiverfrontImpactSurface Surface);
    void ClearBulletPockmarks();
    void AddBlastCrater(FVector2D GroundMetres, float RadiusMetres);
    void ClearBlastCraters();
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
    void BuildSandboxTerrain();
    void BuildSandboxGrid();
    void BuildInfrastructure();
    void BuildIndustry();
    void BuildVegetation();
    void BuildLighting();
    void Piece(ERiverShape Shape, FName Surface, FVector Position, FVector Size, FRotator Rotation = FRotator::ZeroRotator);
    void SandboxPropPiece(ERiverShape Shape, FName Surface, FVector Position, FVector Size, FRotator Rotation = FRotator::ZeroRotator);
    void SandboxCustomMesh(FName MeshKey, FVector Position, FRotator Rotation = FRotator::ZeroRotator, FVector Scale = FVector::OneVector);
    void FlushSandboxPropBatches();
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

    UPROPERTY()
    TObjectPtr<UHierarchicalInstancedStaticMeshComponent> SandboxGridMesh;

    UPROPERTY()
    TObjectPtr<UHierarchicalInstancedStaticMeshComponent> SandboxBorderMesh;

    UPROPERTY()
    TObjectPtr<UHierarchicalInstancedStaticMeshComponent> SandboxWallMesh;

    UPROPERTY()
    TObjectPtr<UHierarchicalInstancedStaticMeshComponent> SandboxWallCapMesh;

    UPROPERTY()
    TMap<FName, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> SandboxPropBatches;

    UPROPERTY()
    TMap<FName, TObjectPtr<UStaticMesh>> CoverPropMeshes;

    UPROPERTY()
    TMap<FName, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> SandboxCustomMeshBatches;

    UPROPERTY()
    TObjectPtr<UHierarchicalInstancedStaticMeshComponent> BulletPockmarkOuterMesh;

    UPROPERTY()
    TObjectPtr<UHierarchicalInstancedStaticMeshComponent> BulletPockmarkCoreMesh;

    UPROPERTY()
    TObjectPtr<UHierarchicalInstancedStaticMeshComponent> BlastCraterMesh;

    int32 BulletPockmarkCount = 0;
    int32 BlastCraterCount = 0;

    ERiverfrontMapKind MapKind = ERiverfrontMapKind::Riverfront;
    double SandboxSize = 80.0;
    FBox2D PlayableBounds = FBox2D(FVector2D(-129.0, -100.0), FVector2D(117.0, 66.0));

    TArray<FVector> CrownPositions;
    TArray<FVector> CrownNormals;
    TArray<FVector2D> CrownUVs;
    TArray<FLinearColor> CrownTints;
    TArray<int32> CrownIndices;
    TArray<FBox2D> Obstacles;
    TArray<FBox2D> LowCover;
    TArray<FRiverfrontCoverEntry> CoverEntries;
    TArray<FRiverfrontConcealmentEntry> ConcealmentEntries;
    TArray<FRiverfrontDynamicSmokeCloud> DynamicSmokeClouds;
    TArray<FVector2D> Brush;
    TArray<FBox2D> PavedAreas;
};
