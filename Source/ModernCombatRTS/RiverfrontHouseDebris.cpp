#include "RiverfrontEnvironment.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
struct FFlyingShard
{
    int32 First, End;
    FVector Source, Rest;
    FQuat Rotation;
    double Delay, Duration, Bounce;
    bool Settled = false;
};

// One mesh section per material, independent ballistic paths in house-local centimetres.
struct FRubbleBatch
{
    TArray<FVector> Local, LocalNormals, Points, Normals;
    TArray<FVector2D> UV;
    TArray<int32> Triangles;
    TArray<FFlyingShard> Shards;

    void Face(FVector A, FVector B, FVector C)
    {
        const FVector N = ((B-A) ^ (C-A)).GetSafeNormal();
        const FVector U = (B-A).GetSafeNormal(), V = N ^ U;
        for (FVector P : {A,C,B})
        {
            Triangles.Add(Local.Num());
            Local.Add(P);
            LocalNormals.Add(N);
            UV.Emplace((P|U)/105., (P|V)/105.);
        }
    }

    // Chipped prisms: separate split planes, a chipped upper rim and irregular outline.
    void Stone(FRandomStream& Rng, double R, double Width, double H, bool bBeam)
    {
        const int Count = bBeam ? 4 : Rng.RandRange(5,8);
        FVector Bottom[8], Mid[8], Top[8];
        const double Tilt = Rng.FRandRange(-.33f,.33f);
        for (int I=0; I<Count; ++I)
        {
            const double A = (I + .5 + (bBeam ? 0. : Rng.FRandRange(-.21f,.21f)))*2.*UE_DOUBLE_PI/Count;
            const double Rad = bBeam ? 1.414 : Rng.FRandRange(.67f,1.15f);
            FVector Rim(FMath::Cos(A)*R*Rad,FMath::Sin(A)*Width*Rad,0.);
            Bottom[I] = Rim * (bBeam ? 1. : Rng.FRandRange(.76f,1.f)) - FVector(0,0,H);
            Mid[I] = Rim + FVector(0,0,H*(bBeam ? .86 : Rng.FRandRange(-.5f,.61f)));
            Top[I] = Rim * (bBeam ? .975 : Rng.FRandRange(.53f,.89f)) + FVector(0,0,H*(1 + Tilt*Rim.X/R));
        }
        // Share cap vertices and index the side quads. Retain hard edges at each split.
        auto Cap = [&](const FVector* Ring, int Sign)
        {
            const int Base = Local.Num();
            const FVector N = FVector(-Sign*Tilt*H/R,0,Sign).GetSafeNormal();
            for (int I=0; I<=Count; ++I)
            {
                const FVector P = I < Count ? Ring[I] : FVector(0,0,Sign*H*1.05);
                Local.Add(P);
                LocalNormals.Add(N);
                UV.Add(FVector2D(P)/105.);
                if (I == Count) break;
                const int J=(I+1)%Count;
                Triangles.Append({Base+I, Base+(Sign>0 ? Count : J), Base+(Sign>0 ? J : Count)});
            }
        };
        auto Side = [&](FVector A, FVector B, FVector C, FVector D)
        {
            const int Base = Local.Num();
            const FVector N = ((B-A) ^ (D-A)).GetSafeNormal();
            const FVector U = (B-A).GetSafeNormal(), V = N ^ U;
            for (FVector P : {A,B,C,D})
            {
                Local.Add(P);
                LocalNormals.Add(N);
                UV.Emplace((P|U)/105., (P|V)/105.);
            }
            Triangles.Append({Base,Base+2,Base+1,Base,Base+3,Base+2});
        };
        Cap(Top,1);
        Cap(Bottom,-1);
        for (int I=0; I<Count; ++I)
        {
            const int J=(I+1)%Count;
            Side(Bottom[I],Bottom[J],Mid[J],Mid[I]);
            Side(Mid[I],Mid[J],Top[J],Top[I]);
        }
    }

    void Pose(double Age)
    {
        for (FFlyingShard& S : Shards)
        {
            if (S.Settled) continue;
            S.Settled = Age >= S.Delay + S.Duration + .26;
            const double T = FMath::Clamp((Age-S.Delay)/S.Duration,0.,1.);
            const double Hop = FMath::Clamp((Age-S.Delay-S.Duration)/.26,0.,1.);
            FVector Pos = FMath::Lerp(S.Source,S.Rest,T);
            if (S.Bounce > 0) Pos.Z += 490*S.Duration*S.Duration*T*(1-T) + S.Bounce*4*Hop*(1-Hop);
            if (S.Bounce && Age < S.Delay) Pos.Z -= 3000;
            const FQuat Q = S.Bounce == 0 ? FQuat::Identity : S.Rotation * FQuat(FVector(.6,.8,0), (1-T)*4.7 + (1-Hop)*.42);
            for (int V=S.First; V<S.End; ++V)
            {
                Points[V] = Pos + Q.RotateVector(Local[V]);
                Normals[V] = Q.RotateVector(LocalNormals[V]);
            }
        }
    }
};

struct FHouseDust
{
    TWeakObjectPtr<UStaticMeshComponent> Plane;
    TWeakObjectPtr<UMaterialInstanceDynamic> Material;
    FVector Start, Drift;
    double Delay, Life, Diameter, Roll, Opacity;
};
}

static constexpr int32 HouseRubbleMaterials = 5;

struct FHouseDebris
{
    TWeakObjectPtr<UProceduralMeshComponent> Mesh;
    TArray<FRubbleBatch> Batches;
    TArray<FHouseDust> Dust;
    int Section = INDEX_NONE;
    double StartTime = 0;
    double StopMotion = 0;
};

void FRiverfrontHouse::BreakApart(ARiverfrontEnvironment& Env, int Section, double Now)
{
    for (auto& Earlier : Debris)
        if ((bCollapsed || Earlier->Section == Section) && Earlier->Mesh.IsValid())
            Earlier->Mesh->ClearMeshSection(HouseRubbleMaterials);
    const double Scale = bCollapsed ? 1. : Stage[Section] * .2;
    auto& Burst = *Debris.Add_GetRef(MakeShared<FHouseDebris>());
    Burst.Section = Section;
    Burst.StartTime = Now;
    auto* Mesh = NewObject<UProceduralMeshComponent>(&Env);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCanEverAffectNavigation(false);
    Env.AddInstanceComponent(Mesh);
    Mesh->RegisterComponent();
    Burst.Mesh = Mesh;
    const FVector Home(Center,Base);
    Mesh->SetWorldLocation(Home*100.);
    const FName Materials[] = {"AfghanMudPlaster","AfghanRiverStone","AdobeDark","AfghanTimber","Gravel"};
    static_assert(UE_ARRAY_COUNT(Materials) == HouseRubbleMaterials);
    Burst.Batches.SetNum(HouseRubbleMaterials);
    FRandomStream Rng(10471+Section*313+int(Total*91));
    auto Random = [&](double A, double B) { return FMath::Lerp(A, B, double(Rng.FRand())); };
    const bool Roof = Section >= 24 && Section < 33;
    const int Wall = Section >= 33 ? Section-33 : Section%12;
    const FVector2D N = FVector2D(-1,0).GetRotated(90.*(Wall/3)), R(-N.Y,N.X);
    const FVector2D Foot = bCollapsed ? FVector2D::ZeroVector : Roof ?
        FVector2D((Section-24)/3-1,(Section-24)%3-1)*400 : N*600+R*((Wall%3-1)*400. + BreachCenters[Section].X*100);
    const double Height = bCollapsed ? 660 : Roof || Section >= 33 ? 645 : Section>=12 ? 457 : 147;
    const double Radius = bCollapsed ? 910 : (Roof ? 250 : 300)*Scale;
    auto Surface = [&](FVector2D XY)
    {
        const double Ground = (Env.SurfaceZ(Center+XY*.01)-Base)*100;
        const FVector2D V = (XY-Foot)/Radius;
        const double D = V.Size();
        const double Ridge = FMath::Clamp(1.-D*D,0.,1.);
        const double Noise = FMath::PerlinNoise2D(XY*.004)*.62 + FMath::PerlinNoise2D(XY*.011)*.32;
        return Ground + Ridge*(bCollapsed ? 133. : 41.*Scale)*(1.+Noise);
    };
    // Broken mortar and fines fill the spaces underneath the slabs.
    auto& Bed = Burst.Batches[4];
    const int Steps = bCollapsed ? 32 : 11;
    TArray<FVector> Grid;
    for (int Y=0; Y<=Steps; ++Y)
    for (int X=0; X<=Steps; ++X)
    {
        const FVector2D XY = Foot + FVector2D(2.*X/Steps-1,2.*Y/Steps-1)*Radius;
        const double Z = Surface(XY) + Random(-10,4) - 10;
        Grid.Add(FVector(XY,Z));
        const int I = Grid.Num()-1;
        if (X && Y && (XY-Foot).Size() < Radius*1.09)
        {
            Bed.Face(Grid[I-Steps-2],Grid[I-Steps-1],Grid[I]);
            Bed.Face(Grid[I-Steps-2],Grid[I],Grid[I-1]);
        }
    }
    // The talus rises under the first impacts, leaving a nonuniform silhouette.
    Bed.Shards.Add({0,Bed.Local.Num(),FVector(0,0,-235),FVector::ZeroVector,FQuat::Identity, bCollapsed?.43:.12,.59,0});
    const int Count = bCollapsed ? 920 : int(106*Scale);
    for (int I=0; I<Count; ++I)
    {
        const bool Beam = Scale >= .6 && I%31==0;
        const int Mat = Beam ? 3 : I%9 < 4 ? 0 : I%9 < 7 ? 1 : 2;
        auto& Batch = Burst.Batches[Mat];
        const double Angle = Random(0,2*UE_PI);
        const double D = FMath::Sqrt(Random(.001,1.));
        const FVector2D Radial(FMath::Cos(Angle),FMath::Sin(Angle));
        const FVector2D XY = Foot + Radial*Radius*D*(I%6==0 ? 1.29 : .98);
        const double Size = (1.1-.58*D)*(bCollapsed ? 1.25 : .93*Scale);
        const double Length = Beam ? Random(70,182) : (I%8==0 ? Random(63,139) : Random(7,51))*Size;
        const double Width = Beam ? Random(4,9) : Length*Random(.44,.96);
        const double Thick = Beam ? Width : FMath::Clamp(Width*Random(.21,.73),3.,28.);
        const int First = Batch.Local.Num();
        Batch.Stone(Rng,Length,Width,Thick,Beam);
        const FVector End(XY,Surface(XY) + Thick*.43 - 4.);
        const FVector Start(Foot + Radial*(bCollapsed ? D*579 : Random(10,140)), Height*Random(.55,1.1));
        const double Flight = FMath::Sqrt(FMath::Max(0.,Start.Z-End.Z)/490.) + Random(.07,.33);
        const double Delay = bCollapsed ? Random(0,.53) : Random(0,.13);
        const FQuat Q = FRotator(Random(-19,19),Random(0,360),Random(-29,29)).Quaternion();
        Batch.Shards.Add({First,Batch.Local.Num(),Start,End,Q,Delay,Flight,Random(2,14)});
        Burst.StopMotion = FMath::Max(Burst.StopMotion,Delay+Flight+.27);
    }
    for (int I=0; I<Burst.Batches.Num(); ++I)
    {
        auto& B = Burst.Batches[I];
        B.Points = B.Local;
        B.Normals = B.LocalNormals;
        B.Pose(0);
        Mesh->CreateMeshSection(I,B.Points,B.Triangles,B.Normals,B.UV,{}, {},false);
        auto* Mat = Env.GetSurface(Materials[I]);
        Mesh->SetMaterial(I,Mat ? Mat : Env.GetSurface("AdobeDark"));
    }

    if (!bCollapsed && Section < 24 && Stage[Section] >= 3)
    {
        // Chipped brick ends follow the same irregular courses as the shot test.
        FRubbleBatch Edge;
        for (int Row=0; Row<18; ++Row)
        {
            const FVector2D Span = BreachSpan(Section,Row);
            if (Span.X >= Span.Y) continue;
            for (int Side : {-1,1})
            {
                const double L = Side < 0 ? Span.X : Span.Y;
                if (FMath::Abs(L) > 1.95) continue;
                const int First = Edge.Local.Num();
                Edge.Stone(Rng,Random(9,19),Random(24,30),Random(8,13),false);
                const FVector Pos(Foot + R*(L*100+Side*5) - N*9,(Section/12)*310+(Row+.5)*310./18);
                const FQuat Q = FRotator(Random(-11,11),FVector(R,0).Rotation().Yaw,Random(-12,12)).Quaternion();
                for (int V=First; V<Edge.Local.Num(); ++V)
                {
                    Edge.Local[V] = Pos + Q.RotateVector(Edge.Local[V]);
                    Edge.LocalNormals[V] = Q.RotateVector(Edge.LocalNormals[V]);
                }
            }
        }
        Mesh->CreateMeshSection(HouseRubbleMaterials,Edge.Local,Edge.Triangles,Edge.LocalNormals,Edge.UV,{}, {},false);
        Mesh->SetMaterial(HouseRubbleMaterials,Mesh->GetMaterial(2));
    }
    auto* PlaneMesh = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane"));
    auto* Plume = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Riverfront/Effects/M_SmokePlume.M_SmokePlume"));
    if (!PlaneMesh || !Plume) return;
    for (int I=0; I<(bCollapsed ? 42 : int(9*Scale)+1); ++I)
    {
        auto* Plane = NewObject<UStaticMeshComponent>(&Env);
        Plane->SetStaticMesh(PlaneMesh);
        Plane->SetMaterial(0,Plume);
        Plane->SetCastShadow(false);
        Plane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Plane->SetVisibility(false);
        Env.AddInstanceComponent(Plane);
        Plane->RegisterComponent();
        auto* MID = Plane->CreateDynamicMaterialInstance(0);
        const float L = Rng.FRandRange(.38f,.74f);
        MID->SetVectorParameterValue("Tint",FLinearColor(L,L*.76f,L*.5f));
        MID->SetScalarParameterValue("Phase",Rng.FRand());
        const FVector2D Dir = FVector2D(1,0).GetRotated(Random(0,360));
        const bool High = I%4==0;
        const FVector Start = Home*100 + FVector(Foot+Dir*Radius*Random(.04,.75),High ? Height*.85 : 64.);
        const FVector Drift = FVector(Dir*Random(.3,.85)*Radius,High ? Random(170,390) : Random(40,170));
        Burst.Dust.Add({Plane,MID,Start,Drift,Random(0,.38)+(High ? 0 : Height/870),
            bCollapsed ? Random(7,13) : Random(3,6), (bCollapsed ? 11. : 5.*Scale)*Random(.65,1.4), Random(0,360),Random(.36,.69)});
    }
}

void FRiverfrontHouse::TickDebris(double Now)
{
    for (auto& Burst : Debris)
    {
        const double Age = Now-Burst->StartTime;
        auto* Mesh = Burst->Mesh.Get();
        if (!Mesh) continue;
        for (int I=0; I<Burst->Batches.Num(); ++I)
        {
            auto& B = Burst->Batches[I];
            B.Pose(Age);
            Mesh->UpdateMeshSection(I,B.Points,B.Normals,{}, {}, {});
        }
        if (Age > Burst->StopMotion) Burst->Batches.Empty();
        bAnimating |= !Burst->Batches.IsEmpty();
        if (Burst->Dust.IsEmpty()) continue;
        auto* PC = Mesh->GetWorld()->GetFirstPlayerController();
        const FVector Camera = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector(0,0,10000);
        Burst->Dust.RemoveAll([&](const FHouseDust& P)
        {
            if (!P.Plane.IsValid() || !P.Material.IsValid()) return true;
            const double T = (Age-P.Delay)/P.Life;
            if (T >= 1) { P.Plane->DestroyComponent(); return true; }
            if (T <= 0) return false;
            const double Bloom = 1-FMath::Exp(-7*T);
            const FVector Pos = P.Start + P.Drift*Bloom + FVector(28,-12,14)*(Age-P.Delay);
            const FQuat Face = FRotationMatrix::MakeFromZ(Camera-Pos).ToQuat();
            P.Plane->SetWorldLocationAndRotation(Pos, Face*FQuat(FVector::UpVector,FMath::DegreesToRadians(P.Roll+35*T)));
            P.Plane->SetWorldScale3D(FVector(P.Diameter*(.18+.82*Bloom+.35*T)));
            P.Material->SetScalarParameterValue("Opacity", P.Opacity*FMath::SmoothStep(0.,.08,T)*(1-FMath::SmoothStep(.16,1.,T)));
            P.Plane->SetVisibility(true);
            return false;
        });
        bAnimating |= !Burst->Dust.IsEmpty() || !Burst->Batches.IsEmpty();
    }
}

void FRiverfrontHouse::ClearDebris()
{
    for (auto& Burst : Debris)
    {
        if (Burst->Mesh.IsValid()) Burst->Mesh->DestroyComponent();
        for (auto& P : Burst->Dust)
            if (P.Plane.IsValid()) P.Plane->DestroyComponent();
    }
    Debris.Empty();
}
