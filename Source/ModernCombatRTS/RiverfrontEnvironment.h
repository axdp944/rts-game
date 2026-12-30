#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverfrontAtmosphericFog.h"
#include "RiverfrontEnvironment.generated.h"

class APostProcessVolume;
class ALandscape;
class ARiverfrontUnit;
class UDecalComponent;
class UExponentialHeightFogComponent;
class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UProceduralMeshComponent;
class UStaticMesh;
class USkeletalMesh;

enum class ERiverShape : uint8 { Box, Cylinder, Sphere, Cone };
enum class ERiverfrontShelter : uint8 { Open, Cover, Concealment };
enum class ERiverfrontHoverCoverKind : uint8 { None, LowCover, BuildingWall, TreeLine, Rock };
enum class ERiverfrontNaturalStance : uint8
{
    Default,
    RockProne,
    TreeStand,
    TreeKneel,
    TreeProne,
};
enum class ERiverfrontMapKind : uint8 { Riverfront, Sandbox, AfghanVillage, NaturalValley };

enum class ERiverfrontCoverType : uint8
{
    JerseyWall,
    SandbagEmplacement,
    HescoBastion,
    RubblePile,
    HiluxWreck,
    T72Wreck,
    BMP2Wreck,
    Foxhole,
    TreeTrunk,
    NaturalBoulder,
    FallenTrunk,
    AfghanHouse,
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
    int32 FacingSign = 1; // +1 faces +X (NS) / +Y (EW); -1 flips 180 deg to face -X / -Y
    ERiverfrontCoverType Type = ERiverfrontCoverType::JerseyWall;
    float SmallArmsMult = 0.50f;
    float BlastMult = 1.00f;
    bool bOmnidirectional = false;
    bool bBlocksMovement = true;
    float HeightM = 1.20f;
    int32 MaxHitPoints = 0;
    int32 HitPoints = 0;
    int32 DamageStage = 0; // 0 = intact, 1 = partially damaged/breached, 2 = destroyed rubble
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
    ERiverfrontNaturalStance NaturalStance = ERiverfrontNaturalStance::Default;
    double LeanSide = 0.0;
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

struct FRiverfrontLOSTraceResult
{
    bool bClear = true;
    double BlockFrac = 1.0;
    FVector BlockWorldCm = FVector::ZeroVector;
    const TCHAR* BlockReason = TEXT("");
    bool bPartialCover = false;
    double PartialFrac = 1.0;
    FVector PartialWorldCm = FVector::ZeroVector;
    const TCHAR* PartialReason = TEXT("");
};

struct FRiverfrontAngleCandidate
{
    FVector2D Position = FVector2D::ZeroVector;
    FVector2D FacingDir = FVector2D(1.0, 0.0);
    FVector2D MountGroundPos = FVector2D::ZeroVector;
    FVector2D EdgeDeckPos = FVector2D::ZeroVector;
    FVector2D HullFwdDir = FVector2D(1.0, 0.0);
    double DeckWorldZ = 0.0;
    double TurretLeanSign = 1.0;
    double ElevationM = 0.0;
    bool bElevatedWreck = false;
    double Score = 0.0;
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

struct FRiverfrontBulletPockmark
{
    TWeakObjectPtr<UDecalComponent> Decal;
    FVector2D PosMetres = FVector2D::ZeroVector;
    double CreatedAt = 0.0;
};

class ARiverfrontEnvironment;
enum class ERiverfrontShotKind : uint8;

struct FRiverfrontHouse
{
    struct FPart
    {
        TWeakObjectPtr<class UInstancedStaticMeshComponent> Mesh;
        int32 Instance;
        int32 Section;
        FTransform Initial;
        double FallsAt = -1;
        bool Removed = false;
    };
    FVector2D Center;
    double Base = 0;
    TArray<FPart> Parts;
    TWeakObjectPtr<ARiverfrontUnit> Occupants[3];
    TArray<TSharedPtr<struct FHouseDebris>> Debris;
    void BreakApart(ARiverfrontEnvironment& Env, int Section, double Now);
    void TickDebris(double Now);
    void ClearDebris();
    // Three bays on each of four faces per storey, then nine roof tiles and twelve parapet sections.
    float Damage[45] = {};
    uint8 Stage[45] = {};
    FVector2D BreachCenters[45] = {};
    TWeakObjectPtr<UInstancedStaticMeshComponent> BrickMesh;
    FVector2D BreachSpan(int Section, int Row) const;
    bool InBreach(int Section, FVector2D Local) const;
    void Fracture(int Section);
    float Total = 0;
    bool bCollapsed = false;
    bool bAnimating = false;
    FBox2D Bounds() const { return FBox2D(Center - FVector2D(6.2), Center + FVector2D(6.2)); }
    int32 FreeFloor(bool RoofOnly = false) const;
    int32 SectionAt(FVector Hit) const;
    bool Trace(FVector A, FVector B, double& Best, FVector& Normal) const;
    void Build(ARiverfrontEnvironment& Env);
    void Animate(double Now);
};

UCLASS()
class ARiverfrontEnvironment : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontEnvironment();
    void Build(ERiverfrontMapKind InMapKind = ERiverfrontMapKind::Riverfront, double InSandboxSize = 80.0);
    void BuildHoloTacticalGrid();
    void SetHoloGridOverlayVisibility(bool bShowMajor, bool bShowMinor);
    void UpdateHoloGridHover(bool bActive, FVector2D CursorPos);
    void UpdateHoloGridAreaBox(bool bActive, const FBox2D& BoxBounds, bool bArtilleryAmber);
    void ResizeSandbox(double NewSizeMetres);
    void SetSandboxGridVisible(bool bVisible);
    bool AddSandboxCoverWall(FVector2D Center, bool bNorthSouth);
    bool AddSandboxCover(FVector2D Center, bool bNorthSouth, ERiverfrontCoverType Type, int32 FacingSign = 1);
    bool AddSandboxConcealment(FVector2D Center, bool bNorthSouth, ERiverfrontConcealmentType Type);
    bool AddFoxhole(FVector2D Center, FVector2D FacingDir);
    void ClearSandboxWalls();
    static const TCHAR* CoverTypeLabel(ERiverfrontCoverType Type);
    static const TCHAR* ConcealmentTypeLabel(ERiverfrontConcealmentType Type);
    bool IsSandbox() const { return MapKind == ERiverfrontMapKind::Sandbox; }
    bool IsAfghanVillage() const { return MapKind == ERiverfrontMapKind::AfghanVillage; }
    bool IsNaturalValley() const { return MapKind == ERiverfrontMapKind::NaturalValley; }
    bool IsNaturalValleyArid() const { return bNaturalValleyArid; }
    bool IsAridTerrainBiome() const { return IsAfghanVillage() || (IsNaturalValley() && bNaturalValleyArid); }
    double GetSandboxSize() const { return SandboxSize; }
    const FBox2D& GetPlayableBounds() const { return PlayableBounds; }
    TConstArrayView<FBox2D> GetLowCoverBounds() const { return LowCover; }
    TConstArrayView<FRiverfrontCoverEntry> GetCoverEntries() const { return CoverEntries; }
    TConstArrayView<FRiverfrontConcealmentEntry> GetConcealmentEntries() const { return ConcealmentEntries; }
    TConstArrayView<FRiverfrontHouse> GetHouses() const { return Houses; }
    TConstArrayView<FBox2D> GetPavedAreas() const { return PavedAreas; }
    bool IsVisibilityQA() const;
    double VegetationTransmission(FVector2D A, FVector2D B, double EyeA, double EyeB, bool bThermal) const;
    FRiverfrontHouse* HouseAt(FVector2D P);
    bool AddHouse(FVector2D Center);
    void ClearHouses();
    void DamageHouse(FVector ImpactCm, ERiverfrontShotKind Kind, double Now);
    FVector HouseImpact(FVector FromCm, FVector EndCm, bool bRoof = false) const;
    bool FragWindow(FVector2D From, FVector2D Target, FVector& Opening, FVector& Inside) const;
    void BuildVisibilityCompound(FVector2D Center);
    bool HasNoObstacles() const { return Obstacles.IsEmpty() && LowCover.IsEmpty() && Houses.IsEmpty(); }
    float SurfaceZ(FVector2D Position) const;
    bool CanTraverse(FVector2D From, FVector2D To, float Clearance) const;
    bool CanMoveTo(FVector2D Position, float Clearance) const;
    bool HasClearShot(FVector2D Origin, FVector2D Target, double OriginEyeOffsetM = 1.65, double TargetEyeOffsetM = 1.65) const;
    FRiverfrontLOSTraceResult TraceLineOfSight(FVector2D Origin, FVector2D Target,
        double OriginEyeOffsetM = 1.65, double TargetEyeOffsetM = 1.65,
        bool bCheckSmoke = true, bool bCheckBarriers = true, bool bShooterProne = false) const;
    bool IsInDirectionalCover(FVector2D DefenderPos, FVector2D AttackerPos) const;
    bool EvaluateCover(FVector2D DefenderPos, FVector2D AttackerPos, ERiverfrontCoverType& OutType,
        float& OutSmallArmsMult, float& OutBlastMult) const;
    bool IsBlastBlockedByHardCover(FVector2D VictimPos, FVector2D BlastPos, ERiverfrontCoverType& OutType) const;
    bool ApplyCoverExplosionDamage(FVector2D ImpactMetres, float RadiusMetres, int32 StructuralDamage, FVector2D* OutHitCenter = nullptr);
    FVector2D SuppressionAxis(FVector2D Center, FVector2D Across) const;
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
    bool FindAlternateCoverWallNear(FVector2D AnchorPos, FVector2D ThreatDir, FVector2D ExcludeCenter, double MaxRadius,
        FBox2D& OutBarrier, FVector2D& OutSafeCenter, FVector2D& OutSafeNormal, FVector2D& OutAlongWall, double& OutWallLength) const;
    bool FindBuildingWallNear(FVector2D TargetPos, FVector2D ApproachFrom, FBox2D& OutBuilding,
        FVector2D& OutWallNormal, FVector2D& OutAlongWall, FVector2D& OutWallCenter, double& OutWallLength) const;
    bool FindHoverCoverNear(FVector2D CursorPos, FVector2D PreferredThreatDir, FVector2D ApproachFrom,
        FVector2D& OutCoverCenter, FVector2D& OutAlongWall, FVector2D& OutSafeNormal,
        double& OutWallLength, ERiverfrontHoverCoverKind& OutKind) const;
    bool FindBoundCover(FVector2D Lane, FVector2D Forward, FVector2D Threat, double Shortfall,
        double Extension, FVector2D& OutAnchor, double& OutOffset) const;
    bool FindBarrierBetween(FVector2D From, FVector2D To, FRiverfrontBarrierCrossInfo& OutInfo) const;
    bool IsPointInsideElevatedWreck(FVector2D Pos, double& OutDeckHeightM) const;
    bool GetElevatedWreckDeckWorldZ(FVector2D Pos, double& OutDeckWorldZ) const;
    void FindLocalAnglePositions(FVector2D AnchorPos, FVector2D ThreatPos,
        const TArray<FVector2D>& Occupied, TArray<FRiverfrontAngleCandidate>& OutCandidates, double SearchRadius) const;
    bool FindFlankCoverPosition(FVector2D SquadPos, FVector2D ThreatPos,
        FVector2D& OutFlankPos, FVector2D& OutFacingDir, FVector2D& OutSmokePoint, bool& OutNeedsSmoke) const;
    FRiverfrontBulletHit TraceBulletImpact(const FVector& MuzzleCm, const FVector& AimTargetCm) const;
    void AddBulletPockmark(const FVector& WorldPosCm, const FVector& Normal, ERiverfrontImpactSurface Surface);
    void ClearBulletPockmarks();
    void ClearBulletPockmarksInBounds(const FBox2D& BoundsMetres);
    void TickBulletPockmarks(double Now);
    void AddBlastCrater(FVector2D GroundMetres, float RadiusMetres);
    void AddHeavyCoverCrater(FVector2D GroundMetres, float RadiusMetres = 2.95f);
    void ClearBlastCraters();
    void SetNaturalValleyBiome(bool bAridAfghan);
    int32 GetTier1CraterCount() const { return Tier1POMCraterCount; }
    int32 GetTier2CraterCount() const { return Tier2HeavyCraterCount; }
    int32 GetClearedFoliageCount() const { return ClearedFoliageCount; }
    int32 GetPhysMatHitCount() const { return PhysMatHitCount; }
    bool HasLandscapeNanite() const;
    bool HasActiveRVT() const;
    const TCHAR* GetLastPhysMatName() const { return *LastPhysMatName; }
    FRiverfrontShelterSpot FindInfantryShelter(FVector2D Position, FVector2D Facing,
        int32 SoldierSeed = 0, const TArray<FVector2D>* ClaimedSpots = nullptr) const;
    UMaterialInterface* GetSurface(FName Name) const;
    USkeletalMesh* GetUSInfantryBody() const { return USInfantryBody; }
    UStaticMesh* GetUSInfantryHead(int32 Index) const { return USInfantryHeads[Index]; }
    USkeletalMesh* GetOpforInfantryBody(int32 Index) const { return OpforInfantryBodies[Index]; }
    UStaticMesh* GetShape(ERiverShape Shape) const;
    UStaticMesh* GetInfantryMesh(FName Name) const { return InfantryMeshes.FindRef(Name); }

    void ConfigureAtmosphericFog(const FRiverfrontAtmosphericFogConfig& InConfig);
    const FRiverfrontAtmosphericFogConfig& GetAtmosphericFogConfig() const { return AtmosphericFogConfig; }
    int32 SyncEnvironmentDistanceCulling();
    int32 GetLastSyncedHismBatchCount() const { return LastSyncedHismBatchCount; }
    void RegisterUnit(ARiverfrontUnit* Unit);
    void UnregisterUnit(ARiverfrontUnit* Unit);
    const TArray<TWeakObjectPtr<ARiverfrontUnit>>& GetRegisteredUnits() const { return RegisteredUnits; }
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    bool IsWalkableTerrain(FVector2D Position) const;
    static float RiverCenter(float Y);
    static float RiverHalfWidth(float Y);
    static float Height(float X, float Y);
    static float VillageStreamCenterY(float X);
    static float VillageHeight(float X, float Y);
    float VillageHeightWithPits(float X, float Y) const;
    void BuildTerrain();
    void BuildSandboxTerrain();
    void BuildSandboxGrid();
    void BuildAfghanVillageTerrain();
    void BuildAfghanVillage();
    void BuildAfghanVillageVegetation();
    void BuildAfghanVillageLighting();
    void BuildInfrastructure();
    void BuildIndustry();
    void BuildVegetation();
    void BuildLighting();
    void AddVillageCompound(FVector2D Center, FVector2D Size, FName WallSurface, int32 GateSide, bool bWatchtower, FRandomStream& Rng);
    void AddVillageHouse(FVector2D Center, FVector2D Size, double HeightM, FName WallSurface, bool bSecondStory, FRandomStream& Rng);
    void AddVillageMosque(FVector2D Center);
    void AddVillageBazaarStall(FVector2D Center, bool bNorthSouth, FName AwningSurface);
    void AddVillageLowWall(FVector2D Center, double LengthM, bool bNorthSouth, FName Surface);
    void AddVillageCover(FVector2D Center, bool bNorthSouth, ERiverfrontCoverType Type, int32 FacingSign = 1);
    void AddVillageConcealment(FVector2D Center, bool bNorthSouth, ERiverfrontConcealmentType Type);
    void Piece(ERiverShape Shape, FName Surface, FVector Position, FVector Size, FRotator Rotation = FRotator::ZeroRotator);
    void SandboxPropPiece(ERiverShape Shape, FName Surface, FVector Position, FVector Size, FRotator Rotation = FRotator::ZeroRotator);
    void SandboxCoverPiece(ERiverShape Shape, FName Surface, FVector Position, FVector Size, FRotator Rotation = FRotator::ZeroRotator);
    void EmitCoverEntryVisuals(const FRiverfrontCoverEntry& Entry);
    void RebuildDestructibleCover();
    void PopulateNaturalValleyBattlefieldCover();
    void HarvestNaturalValleyFoliageGameplay();
    void PopulateNaturalValleyRoadsideCover();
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
    TObjectPtr<UProceduralMeshComponent> VillageRoad;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> Canopies;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> HoloGridMajorMesh;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> HoloGridMinorMesh;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> HoloGridHoverMesh;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> HoloGridBoxMesh;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> HoloGridMaterial;

    int32 LastHoloHoverMinorX = INDEX_NONE;
    int32 LastHoloHoverMinorY = INDEX_NONE;
    bool bLastHoloHoverActive = false;
    FBox2D LastHoloBoxBounds = FBox2D(ForceInit);
    bool bLastHoloBoxActive = false;
    bool bLastHoloBoxAmber = false;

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
    TMap<FName, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> SandboxCoverBatches;

    UPROPERTY()
    TMap<FName, TObjectPtr<UStaticMesh>> CoverPropMeshes;

    UPROPERTY()
    TMap<FName, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> SandboxCustomMeshBatches;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> BulletImpactMaterial;

    UPROPERTY()
    TArray<TObjectPtr<UDecalComponent>> FreeImpactDecals;

    UPROPERTY()
    TObjectPtr<UHierarchicalInstancedStaticMeshComponent> BlastCraterMesh;

    void ReleaseImpactDecal(const FRiverfrontBulletPockmark& Mark);
    TArray<FRiverfrontBulletPockmark> BulletPockmarks;
    double NextPockmarkCleanupAt = 0.0;
    int32 BlastCraterCount = 0;

    ERiverfrontMapKind MapKind = ERiverfrontMapKind::Riverfront;
    double SandboxSize = 80.0;
    FBox2D PlayableBounds = FBox2D(FVector2D(-129.0, -100.0), FVector2D(117.0, 66.0));

    TArray<FVector> CrownPositions;
    TArray<FVector> CrownNormals;
    TArray<FVector2D> CrownUVs;
    TArray<FLinearColor> CrownTints;
    TArray<int32> CrownIndices;
    TArray<FRiverfrontHouse> Houses;
    TArray<FBox> VisibilityBlocks;
    TArray<FBox2D> Obstacles;
    TArray<FBox2D> LowCover;
    TArray<FRiverfrontCoverEntry> CoverEntries;
    TArray<FRiverfrontConcealmentEntry> ConcealmentEntries;
    TArray<FRiverfrontDynamicSmokeCloud> DynamicSmokeClouds;
    TArray<FVector2D> Brush;
    TArray<FBox2D> PavedAreas;
    TArray<FVector2D> FoxholePits;

    FRiverfrontAtmosphericFogConfig AtmosphericFogConfig;
    TSharedPtr<FRiverfrontFogViewExtension> FogViewExtension;
    int32 LastSyncedHismBatchCount = 0;

    UPROPERTY()
    TObjectPtr<APostProcessVolume> AtmosphericPostProcess;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> FogPostProcessMID;

    UPROPERTY()
    TObjectPtr<UExponentialHeightFogComponent> AtmosphericHeightFog;

    void BuildNaturalValleyRuntime();
    void BuildNaturalValleyLighting();
    void BuildLandscapeHeightCache();
    void ProcessPendingHeavyCraters();
    void RegisterCraterBurnInMPC(FVector2D GroundMetres, float RadiusMetres);
    int32 ClearFoliageAroundBlast(FVector2D GroundMetres, float RadiusMetres);
    void ClearCoverSkirtDecals();
    ERiverfrontImpactSurface MapPhysMatToSurface(const UPhysicalMaterial* PhysMat) const;

    TWeakObjectPtr<ALandscape> NaturalLandscape;
    TArray<float> LandscapeHeightCache;
    int32 LandscapeGridSize = 1009;
    float LandscapeOriginX = -504.0f;
    float LandscapeOriginY = -504.0f;

    UPROPERTY()
    TObjectPtr<UMaterialParameterCollection> BiomeTerrainMPC;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> POMCraterMaterial;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> CoverSkirtDecalMaterial;

    UPROPERTY()
    TArray<TObjectPtr<UDecalComponent>> CoverSkirtDecals;

    UPROPERTY()
    TObjectPtr<UStaticMesh> HeavyCraterRimMesh;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> HeavyCraterRVTMat;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> BiomeTemperateMI;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> BiomeAridMI;

    UPROPERTY()
    TArray<TObjectPtr<UDecalComponent>> Tier1POMDecals;

    UPROPERTY()
    TArray<TObjectPtr<AActor>> Tier2HeavyCraterActors;

    TArray<TPair<FVector2D, float>> PendingHeavyCraters;
    TArray<TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>> CachedWorldFoliageHISMs;
    TArray<TWeakObjectPtr<ARiverfrontUnit>> RegisteredUnits;
    int32 NextCraterBurnSlot = 0;
    int32 NextTier1DecalSlot = 0;
    int32 Tier1POMCraterCount = 0;
    int32 Tier2HeavyCraterCount = 0;
    int32 ClearedFoliageCount = 0;
    bool bNaturalValleyArid = false;
    mutable int32 PhysMatHitCount = 0;
    mutable FString LastPhysMatName = TEXT("None");
};
