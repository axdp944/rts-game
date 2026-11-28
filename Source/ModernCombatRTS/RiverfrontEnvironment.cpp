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
}

UStaticMesh* ARiverfrontEnvironment::GetShape(ERiverShape Shape) const
{
    return Shapes[static_cast<int32>(Shape)];
}

UMaterialInterface* ARiverfrontEnvironment::GetSurface(FName Name) const
{
    return Surfaces.FindRef(Name);
}

void ARiverfrontEnvironment::Build()
{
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
        TEXT("Pelvis"), TEXT("Thigh"), TEXT("Shin"), TEXT("M4A1"), TEXT("M249_Art"), TEXT("M16A1_M203_Art"), TEXT("LightMortar")};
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
    for (const TCHAR* Name : {TEXT("OPFOR_AK47"), TEXT("OPFOR_PKM"), TEXT("OPFOR_SVD"), TEXT("OPFOR_RPG"), TEXT("OPFOR_RPGPack")})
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

    BuildTerrain();
    BuildInfrastructure();
    BuildIndustry();
    BuildVegetation();
    BuildLighting();
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SCENE_READY batches=%d"), Batches.Num());
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_INFANTRY_ART meshes=%d"), InfantryMeshes.Num());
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
    if (Position.X < -129 || Position.X > 117 || Position.Y < -100 || Position.Y > 66)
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
    return SurfaceZ(Position) > 1.15f;
}

bool ARiverfrontEnvironment::HasClearShot(FVector2D Origin, FVector2D Target) const
{
    return !Obstacles.ContainsByPredicate([Origin, Target](const FBox2D& Bounds)
    {
        return RiverfrontSegmentHitsBox(Origin, Target, Bounds);
    });
}

FRiverfrontShelterSpot ARiverfrontEnvironment::FindInfantryShelter(FVector2D Position, FVector2D Facing) const
{
    FRiverfrontShelterSpot Best{Position};
    double BestDistance = FMath::Square(2.6);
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
    SkyComponent->SetIntensity(1.38f);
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
