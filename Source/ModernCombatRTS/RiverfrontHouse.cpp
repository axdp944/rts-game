#include "RiverfrontEnvironment.h"
#include "RiverfrontUnit.h"
#include "Engine/World.h"
#include "RiverfrontWeaponEffects.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace
{
const FVector2D HouseFaces[] = {{-1,0}, {0,-1}, {1,0}, {0,1}};

int32 HouseFace(FVector2D D)
{
    if (FMath::Abs(D.X) > FMath::Abs(D.Y)) return D.X < 0 ? 0 : 2;
    return D.Y < 0 ? 1 : 3;
}

int32 HouseBay(double Offset)
{
    return FMath::Clamp(FMath::RoundToInt(Offset / 4.0) + 1, 0, 2);
}
}

int32 FRiverfrontHouse::FreeFloor(bool RoofOnly) const
{
    for (int32 I = RoofOnly ? 2 : 0; I < 3; ++I)
        if (!Occupants[I].IsValid() || Occupants[I]->IsWiped()) return I;
    return INDEX_NONE;
}

int32 FRiverfrontHouse::SectionAt(FVector Hit) const
{
    const FVector2D P = FVector2D(Hit) - Center;
    if (Hit.Z >= Base + 6.15 && Hit.Z <= Base + 6.22) return 24 + 3 * HouseBay(P.X) + HouseBay(P.Y);
    const int32 Face = HouseFace(P);
    const FVector2D N = HouseFaces[Face];
    return (Hit.Z > Base+6.22 ? 33 : Hit.Z >= Base + 3.1 ? 12 : 0) + Face * 3 + HouseBay(P.Y * N.X - P.X * N.Y);
}

// Course coordinates are horizontal/vertical on walls and X/Y on the deck.
namespace
{
bool IsDeck(int Section) { return Section >= 24 && Section < 33; }
int CourseCount(int Section) { return Section >= 33 ? 10 : IsDeck(Section) ? 22 : 18; }
double PanelHeight(int Section) { return Section >= 33 ? 1.69 : IsDeck(Section) ? 4. : 3.1; }

FVector2D PanelPoint(int Section, FVector P)
{
    if (IsDeck(Section))
        return {P.X - 4*((Section-24)/3-1), P.Y - 4*(Section%3-1) + 2};
    const int Wall = Section >= 33 ? Section-33 : Section%12;
    const auto N = HouseFaces[Wall/3];
    return {P.Y*N.X - P.X*N.Y - 4*(Wall%3-1), P.Z - (Section >= 33 ? 6.2 : Section >= 12 ? 3.1 : 0.)};
}
}

FVector2D FRiverfrontHouse::BreachSpan(int Section, int Row) const
{
    const FVector2D C = BreachCenters[Section];
    const double H = PanelHeight(Section);
    constexpr double Scale[] = {0.,.16,.26,.49,.73,1.};
    const double Size = Scale[Stage[Section]];
    const double V = ((Row+.5)*H/CourseCount(Section) - C.Y) / (H*.45*Size);
    if (FMath::Abs(V) >= 1.) return {0,0};
    const double Radius = 1.58 * Size * FMath::Sqrt(1.-V*V);
    FRandomStream Rng(1013*Section + 307*Row + 79);
    double Left = C.X - Radius + Size * Rng.FRandRange(-.22f,.19f);
    double Right = C.X + Radius + Size * Rng.FRandRange(-.18f,.23f);
    if (Stage[Section] == 5 && Section < 24 && Section != 4 && Row >= 4 && Row <= 12)
    {
        Left = FMath::Min(-.87,Left);
        Right = FMath::Max(.87,Right);
    }
    return {FMath::Max(-2.,Left),FMath::Min(2.,Right)};
}

bool FRiverfrontHouse::InBreach(int Section, FVector2D Local) const
{
    if (!Stage[Section] || Local.Y < 0) return false;
    const int Rows = CourseCount(Section);
    const int Row = FMath::Clamp(int(Local.Y * Rows / PanelHeight(Section)),0,Rows-1);
    const FVector2D Span = BreachSpan(Section,Row);
    return Local.X > Span.X && Local.X < Span.Y;
}

void FRiverfrontHouse::Fracture(int Section)
{
    const double H = PanelHeight(Section);
    const bool Deck = IsDeck(Section);
    const int Wall = Section >= 33 ? Section-33 : Section%12;
    const FVector2D N = HouseFaces[Wall/3], R(-N.Y,N.X);
    const double Step = H/CourseCount(Section);
    // Cut the actual masonry pieces. This preserves the window, lintel and eaves around a small hole.
    if (Stage[Section] < 5)
    {
        const int OriginalCount = Parts.Num();
        for (int I=0; I<OriginalCount; ++I)
        {
            const FPart Original = Parts[I];
            if (Original.Section != Section || Original.Removed) continue;
            const auto Size = Original.Initial.GetScale3D();
            const auto Local = Original.Initial.GetLocation()/100. - FVector(Center,Base);
            const auto P = PanelPoint(Section,Local);
            const bool Masonry = Original.Mesh == BrickMesh && (Deck ? Local.Z < 6.2 : Size.X >= .37);
            const double Half = .5*(Deck ? Size.X : Size.Y);
            const double Rise = .5*(Deck ? Size.Y : Size.Z);
            bool Cut = false;
            for (int Row=0; Row<CourseCount(Section); ++Row)
            {
                const auto Gap = BreachSpan(Section,Row);
                if (Gap.Y > Gap.X && P.X+Half > Gap.X && P.X-Half < Gap.Y &&
                    P.Y+Rise > Row*Step+.0001 && P.Y-Rise < (Row+1)*Step-.0001) { Cut = true; break; }
            }
            if (!Cut) continue;
            auto* Component = Original.Mesh.Get();
            if (!Component) continue;
            Parts[I].Removed = true;
            Component->UpdateInstanceTransform(Original.Instance,FTransform(FQuat::Identity,Original.Initial.GetLocation(),FVector::ZeroVector), true, true);
            if (!Masonry) continue;
            for (int Row=0; Row<CourseCount(Section); ++Row)
            {
                const double Bottom = FMath::Max(Row*Step,P.Y-Rise), Top = FMath::Min((Row+1)*Step,P.Y+Rise);
                if (Top-Bottom < .001) continue;
                const auto Gap = BreachSpan(Section,Row);
                auto Keep = [&](double A,double B)
                {
                    if (B-A < .015) return;
                    const double DX = (A+B)*.5-P.X, DY = (Top+Bottom)*.5-P.Y;
                    const FVector Shift = Deck ? FVector(DX,DY,0) : FVector(R*DX,DY);
                    FTransform Pose = Original.Initial;
                    Pose.AddToTranslation(Shift*100.);
                    Pose.SetScale3D(Deck ? FVector(B-A,Top-Bottom,Size.Z) : FVector(Size.X,B-A,Top-Bottom));
                    Parts.Add({Component, Component->AddInstance(Pose,true), Section, Pose});
                };
                if (Gap.Y <= Gap.X) Keep(P.X-Half,P.X+Half);
                else
                {
                    Keep(P.X-Half,FMath::Min(P.X+Half,Gap.X));
                    Keep(FMath::Max(P.X-Half,Gap.Y),P.X+Half);
                }
            }
        }
        return;
    }
    auto* Mesh = BrickMesh.Get();
    if (!Mesh) return;
    FRandomStream Rng(379*Section+23);
    for (int Row=0; Row<CourseCount(Section); ++Row)
    {
        const FVector2D Span = BreachSpan(Section,Row);
        for (int Sign : {-1,1})
        {
            const double End = Sign < 0 ? Span.X : Span.Y;
            const double Width = 2.-Sign*End;
            if (Width < .04) continue;
            const double L = (2.*Sign+End)*.5;
            const double V = (Row+.5)*Step;
            const double Depth = Section >= 33 ? .38 : .49;
            const FVector Offset = Deck ? FVector(((Section-24)/3-1)*4.+L,(Section%3-1)*4.+V-2.,6.07)
                : FVector(N*(Section >= 33 ? 5.97 : 5.91) + R*((Wall%3-1)*4.+L),
                    (Section >= 33 ? 6.2 : Section >= 12 ? 3.1 : 0.)+V);
            const FVector Size = Deck ? FVector(Width,Step,.26) : FVector(Depth+Rng.FRandRange(-.025f,.025f),Width,Step);
            const FTransform Pose(FRotator(0,Deck ? 0. : Wall/3*90.,0), (FVector(Center,Base)+Offset)*100.,Size);
            Parts.Add({Mesh,Mesh->AddInstance(Pose,true),-1,Pose});
        }
    }
}

// Coordinates in metres. Only the exterior shell obstructs sight and bullets.
bool FRiverfrontHouse::Trace(FVector A, FVector B, double& Best, FVector& Normal) const
{
    if (bCollapsed || !FBox2D(FVector2D(A).ComponentMin(FVector2D(B)), FVector2D(A).ComponentMax(FVector2D(B))).Intersect(Bounds())) return false;
    const FVector Delta = B - A;
    bool Found = false;
    for (int32 I = 0; I < 5; ++I)
    {
        const FVector N = I == 4 ? FVector::UpVector : FVector(HouseFaces[I], 0);
        const double Denom = Delta | N;
        if (FMath::Abs(Denom) < 0.0001) continue;
        const double T = ((I == 4 ? 6.2 : 6.0) - ((A - FVector(Center, Base)) | N)) / Denom;
        if (T < 0 || T >= Best || T > 1) continue;
        const FVector Hit = A + Delta * T;
        const FVector P = Hit - FVector(Center, Base);
        if (FMath::Max(FMath::Abs(P.X), FMath::Abs(P.Y)) > 6.001 || P.Z < -1 || P.Z > 7.89) continue;
        const double L = P.Y * N.X - P.X * N.Y;
        const double Z = P.Z >= 3.1 ? P.Z - 3.1 : P.Z;
        const bool Parapet = I != 4 && P.Z > 6.2;
        const int32 Section = I == 4 ? 24 + 3 * HouseBay(P.X) + HouseBay(P.Y) : I * 3 + HouseBay(L) + (Parapet ? 33 : P.Z >= 3.1 ? 12 : 0);
        if (Parapet && Z > 3.96 && Z < 4.59)
        {
            const double Port = FMath::Clamp(FMath::RoundToInt(L/2.),-2,2)*2.;
            if (FMath::Abs(L-Port) < .39) continue;
        }
        // The timber wall plate supports the roof sentries even when the deck caves in.
        if (Stage[Section] && (I != 4 || FMath::Max(FMath::Abs(P.X),FMath::Abs(P.Y)) < 4.95)
            && InBreach(Section,PanelPoint(Section,P))) continue;
        if (I != 4 && Section != 4 && FMath::Abs(L - (HouseBay(L) - 1) * 4) < 0.87 && Z > 0.83 && Z < 2.24) continue;
        Best = T;
        Normal = N;
        Found = true;
    }
    return Found;
}

void FRiverfrontHouse::Build(ARiverfrontEnvironment& Env)
{
    TMap<TPair<FName,ERiverShape>, UInstancedStaticMeshComponent*> Batches;
    auto Box = [&](int32 Section, FName Material, FVector Offset, FVector Size, double Yaw = 0., double Pitch = 0., double Roll = 0., ERiverShape Shape = ERiverShape::Box)
    {
        auto*& Mesh = Batches.FindOrAdd({Material,Shape});
        if (!Mesh)
        {
            Mesh = NewObject<UInstancedStaticMeshComponent>(&Env);
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetStaticMesh(Env.GetShape(Shape));
            Mesh->SetMaterial(0, Env.GetSurface(Material));
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCanEverAffectNavigation(false);
            Env.AddInstanceComponent(Mesh);
            Mesh->RegisterComponent();
        }
        const FTransform Pose(FRotator(Pitch, Yaw, Roll), (FVector(Center, Base) + Offset) * 100, Size);
        Parts.Add({Mesh, Mesh->AddInstance(Pose, true), Section, Pose});
    };
    auto Rod = [&](int Section, FName Mat, FVector A, FVector B, double Diameter)
    {
        const auto Ang = FRotationMatrix::MakeFromZ(B-A).Rotator();
        Box(Section,Mat,(A+B)*.5,{Diameter,Diameter,(B-A).Size()},Ang.Yaw,Ang.Pitch,Ang.Roll,ERiverShape::Cylinder);
    };
    FRandomStream Rng(821);
    const FName Timber = Env.GetSurface("AfghanTimber") ? FName("AfghanTimber") : FName("Timber");
    const FName Rock = Env.GetSurface("AfghanRiverStone") ? FName("AfghanRiverStone") : FName("Stone");
    const FName Clay = Env.GetSurface("AfghanMudPlaster") ? FName("AfghanMudPlaster") : FName("Adobe");
    for (int32 X = -1; X <= 1; ++X)
    for (int32 Y = -1; Y <= 1; ++Y)
    {
        Box(-1, "AdobeDark", {4.*X,4.*Y,-0.69}, {4,4,1.38});
        Box(-1, "Timber", {4.*X,4.*Y,2.98}, {4,4,0.24});
        Box(24 + (X+1)*3 + Y+1, Clay, {4.*X,4.*Y,6.07}, {4,4,0.26});
    }
    for (int32 Side = 0; Side < 4; ++Side)
    for (int32 Floor = 0; Floor < 2; ++Floor)
    for (int32 Bay = -1; Bay <= 1; ++Bay)
    {
        const int32 Section = Floor * 12 + Side * 3 + Bay + 1;
        const FVector2D N = HouseFaces[Side], R(-N.Y, N.X);
        auto Piece = [&](FName Mat, double D, double L, double Z, double Depth, double W, double H)
        {
            Box(Section, Mat, FVector(N * D + R * (Bay * 4. + L), Floor * 3.1 + Z),
                {Depth,W,H}, FMath::RadiansToDegrees(FMath::Atan2(N.Y,N.X)));
        };
        const bool Door = Side == 1 && Floor == 0 && Bay == 0;
        auto At = [&](double D,double L,double Z) {return FVector(N*D+R*(Bay*4.+L),Floor*3.1+Z);};
        const double Yaw = Side*90.+180.;
        for (double S : {-1., 1.})
        {
            Piece(Clay, 5.91, S*1.44, 1.55, .49, 1.12, 3.1);
            Piece(Timber, 5.98, S*.885, 1.53, .34,.075,1.46);
            if (!Floor) Piece("AdobeDark", 5.94, S*1.44, -.25, .54, 1.12, 1.04);
        }
        Piece(Clay, 5.91, 0, 2.68, .49, 1.76, .84);
        Piece(Timber, 6.04, 0, 2.27, .42, 2.34,.15);
        if (!Floor && !Door)
        {
            Piece(Rock, 6.11, 0, -.27, .25, 4, .99);
            for (int K=0; K<9; ++K)
                Box(Section,Rock,At(6.21,(K-4)*.44,.12),{.17,.43,Rng.FRandRange(.21f,.42f)},Yaw,0,Rng.FRandRange(-6.f,6.f));
        }
        if (!Door)
        {
            // Recessed inner reveal, worn sill and iron shutter pins.
            for (double S : {-1.,1.})
            {
                Piece("AdobeLight",6.161,.94*S,1.53,.045,.12,1.44);
                Piece("Dark",6.20,S*.95,1.93,.09,.07,.09);
                Piece("Dark",6.20,S*.95,1.08,.09,.07,.09);
            }
            Piece("AdobeLight",6.18,0,.81,.33,2.1,.073);
            Piece(Timber,6.13,0,2.38,.18,2.63,.07);
            if ((Bay+Side+Floor+2)%4==0)
            {
                for (int J=-4; J<=4; ++J)
                    Piece(Timber,6.21,J*.207,2.12,.09,.045,.22);
                Piece(Timber,6.21,0,2.02,.1,1.83,.05);
            }
        }
        if (!Door && (Bay+Side+Floor)%3 == 0)
        {
            for (int Slat = 0; Slat < 5; ++Slat)
                Piece("BazaarBlue",6.19,1.02+Slat*.145,1.53,.085,.136,1.32);
            for (double Z : {1.05,1.97}) Piece(Timber,6.25,1.31,Z,.06,.77,.075);
        }
        if (Door)
        {
            for (int J = 0; J < 10; ++J)
                Piece(Timber, 5.88, (J-4.5)*.173, 1.1, .12,.165,2.2);
            for (double H : {.35, 1.72}) Piece("Dark",5.97,0,H,.07,1.68,.085);
            Piece("Stone",6.3,0,.015,.9,2.2,.10);
            Piece(Timber,6.42,0,2.51,1.1,2.6,.12);
        }
        else
        {
            Piece(Clay, 5.91, 0, .415,.49,1.76,.83);
            Piece("AdobeDark",6.02,0,.81,.57,2.0,.10);
            if (!Floor) Piece("AdobeDark",5.94,0,-.25,.54,1.76,1.04);
        }
        Piece("AdobeDark",6.09,0,3.01,.23,4,.18);
        Piece("AdobeLight",6.16,0,3.096,.24,4,.055);
        // Woven reed sunshade and triangular cedar brackets on the courtyard elevation.
        if (Side == 1 && !Floor)
        {
            for (double S : {-1.,1.})
            {
                Piece(Timber,6.85,S*1.64,2.66,1.6,.105,.135);
                Rod(Section,Timber,At(6.18,S*1.64,1.82),At(7.34,S*1.64,2.61),.113);
            }
            Piece(Timber,7.57,0,2.64,.15,4,.16);
            for (int J=-11; J<=11; ++J)
                Box(Section,J%3 ? Timber : FName("AdobeDark"),At(6.88,J*.173,2.77),
                    {Rng.FRandRange(1.65f,1.95f),.14,.061},Yaw,-2.,Rng.FRandRange(-5.f,5.f));
        }
        if (Side == 0 && Floor && Bay == -1)
        {
            // A faded kilim hanging over the sill.
            Piece("BazaarCrimson",6.33,0,.23,.04,1.62,1.19);
            for (double L : {-.69,.69}) Piece("BazaarOchre",6.36,L,.23,.02,.065,1.14);
            for (double Z : {-.26,-.16,.62,.72}) Piece("AdobeLight",6.36,0,Z,.02,1.42,.033);
            for (double L : {-.4,0.,.4})
            {
                Box(Section,"BazaarOchre",At(6.36,L,.23),{.023,.26,.26},Yaw,0,45);
                Box(Section,"BazaarBlue",At(6.38,L,.23),{.025,.15,.15},Yaw,0,45);
            }
            for (int J=-10; J<=10; ++J) Piece("BurlapDark",6.335,J*.074,-.42,.021,.024,.14);
        }
        for (int J = 0; J < 5; ++J)
            Piece(Timber,6.18,(J-2)*.80,2.89,Rng.FRandRange(.46f,.76f),.15,.17);
        if (Floor)
        {
            const int Lip = 33 + Side*3 + Bay+1;
            auto Rim = [&](FName Surface, double L,double Z,double W,double Height,double Depth)
            {
                Box(Lip,Surface,At(5.97,L,3.1+Z),{Depth,W,Height},Yaw);
            };
            Box(-1,Timber,At(5.46,0,2.95),{1.02,4,.26},Yaw);
            Rim(Clay,0,.43,4,.86,.385);
            for (double S : {-1.,1.})
            {
                const double Gap = Bay*S == 1 ? 0. : .43;
                Rim(Clay,S*(1.28-Gap*.5),1.19,1.44-Gap,.66,.38);
                if (Gap > 0) Rim(Timber,S*1.71,1.52,.58,.10,.42);
                // Uneven cut ends of individual bricks around the loophole.
                for (int K=0; K<4; ++K)
                {
                    const double Length=Rng.FRandRange(.12f,.26f);
                    Box(Lip,K%2 ? Rock : Clay,At(5.97,S*(.61-Length*.5),4.04+K*.156),
                        {.39,Length,.143},Yaw,0,Rng.FRandRange(-7.f,7.f));
                }
            }
            Rim(Timber,0,1.52,1.5,.10,.42);
            Rim(Clay,0,1.609,4,.145,.39);
            for (int K=0; K<7; ++K)
                Box(Lip,"AdobeDark",At(5.97,(K-3)*.57,4.80),{.45,.561,Rng.FRandRange(.068f,.112f)},Yaw,0,Rng.FRandRange(-2.f,2.f));
            if (Bay == 1)
                Rod(Lip,"Dark",At(5.66,1.06,3.22),At(6.89,1.06,3.10),.142);
        }
        if (Bay != 0) Piece(Clay,6.14,Bay*1.83,1.52,.31,.39,3.04);
    }
    BrickMesh = Batches.FindRef({Clay,ERiverShape::Box});
    // Lime-edged stair head, framed plank door, ribbed water tank and exposed pipework.
    Box(32,Clay,{3.18,3.18,7.15},{2.42,2.42,1.9});
    Box(32,Timber,{3.18,3.18,8.13},{2.63,2.63,.15});
    Box(32,"AdobeLight",{3.18,3.18,8.24},{2.79,2.79,.1});
    Box(32,"Dark",{1.956,3.18,7.04},{.065,1.13,1.71});
    for (int K=-3; K<=3; ++K) Box(32,Timber,{1.90,3.18+K*.14,7.04},{.056,.13,1.63});
    for (double Z : {6.5,7.57}) Box(32,"Dark",{1.85,3.18,Z},{.066,1.04,.075});
    for (int K=0; K<4; ++K) Box(32,"Charred",{2.57+K*.36,1.96,7.65},{.23,.04,.21});
    for (double S : {-1.,1.}) Box(30,Timber,{3.2,-3.+S*.45,6.3},{1.64,.2,.2});
    Rod(30,"Navy",{3.2,-3,6.4},{3.2,-3,7.88},1.38);
    for (int K=0; K<7; ++K) Rod(30,"BazaarBlue",{3.2,-3,6.45+K*.22},{3.2,-3,6.52+K*.22},1.409);
    Rod(30,"Dark",{3.2,-3,7.88},{3.2,-3,8.01},.71);
    Rod(30,"Steel",{2.6,-3,6.63},{2.02,-3,6.63},.078);
    Rod(30,"Steel",{2.02,-3,6.63},{2.02,-3,6.2},.078);
    Rod(32,"Dark",{3.9,3.9,8.24},{3.9,3.9,10.4},.046);
    for (int K=0; K<4; ++K)
        Rod(32,"Steel",{3.9,3.3+K*.085,9.76+K*.19},{3.9,4.5-K*.085,9.76+K*.19},.025);
    for (int K=0; K<12; ++K)
    {
        auto Wire = [](double T){return FVector(3.9,3.9-6.9*T,9.46-1.6*T-2.35*T*(1-T));};
        Rod(32,"Dark",Wire(K/12.),Wire((K+1)/12.),.023);
    }
    // Low timber stacks and rolled roof mats.
    for (int K=0; K<8; ++K)
    {
        const double Y = -3.5+(K%4)*.23;
        const double Z = 6.31+(K/4)*.21;
        Rod(24,Timber,{-4.23,Y,Z},{-2.2+Rng.FRandRange(-.23f,.23f),Y,Z},.19);
    }
}

void FRiverfrontHouse::Animate(double Now)
{
    bAnimating = false;
    TickDebris(Now);
    TArray<UInstancedStaticMeshComponent*, TInlineAllocator<24>> Dirty;
    for (FPart& Part : Parts)
    {
        if (Part.FallsAt < 0 || !Part.Mesh.IsValid()) continue;
        const double Age = FMath::Max(0., Now - Part.FallsAt);
        const FVector Start = Part.Initial.GetLocation();
        const double Seed = Part.Instance * 13.17 + Part.Section;
        const double T = FMath::Clamp(Age/(bCollapsed ? .64 : .29),0.,1.);
        const FVector Dir = (Start-FVector(Center,Base)*100).GetSafeNormal2D();
        FTransform Pose = Part.Initial;
        Pose.SetLocation(Start + Dir*(T*T*68) - FVector(0,0,490*Age*Age));
        Pose.SetRotation(FRotator(22*T*T*FMath::Sin(Seed), 4*T, 17*T*T).Quaternion() * Part.Initial.GetRotation());
        if (T >= 1) Pose.SetScale3D(FVector::ZeroVector);
        Part.Mesh->UpdateInstanceTransform(Part.Instance, Pose, true, false);
        Dirty.AddUnique(Part.Mesh.Get());
        if (T >= 1) Part.FallsAt = -1;
        else bAnimating = true;
    }
    for (auto* Mesh : Dirty) Mesh->MarkRenderStateDirty();
}

FRiverfrontHouse* ARiverfrontEnvironment::HouseAt(FVector2D P)
{
    return Houses.FindByPredicate([&](const FRiverfrontHouse& H){ return !H.bCollapsed && H.Bounds().IsInside(P); });
}

bool ARiverfrontEnvironment::AddHouse(FVector2D Center)
{
    const FBox2D Area(Center-FVector2D(6.5),Center+FVector2D(6.5));
    if (!CanMoveTo(Center, 6.5f) || !GetPlayableBounds().IsInside(Area.Min) || !GetPlayableBounds().IsInside(Area.Max)) return false;
    for (auto Weak : RegisteredUnits)
        if (Weak.IsValid() && !Weak->IsAircraft() && Area.IsInside(Weak->GetGroundPosition())) return false;
    double Base = SurfaceZ(Center), Low = Base;
    for (int X : {-6,0,6})
    for (int Y : {-6,0,6})
    {
        const double Z = SurfaceZ(Center+FVector2D(X,Y));
        Low = FMath::Min(Low, Z);
        Base = FMath::Max(Base, Z);
    }
    if (Base - Low > 1.25 || Low < .05) return false;
    if (IsNaturalValley() && !IsVisibilityQA()) ClearFoliageAroundBlast(Center, 6.8f);
    auto& H = Houses.AddDefaulted_GetRef();
    H.Center = Center;
    H.Base = Base + .08;
    // The QA landscape still has decorative trees even with the gameplay foliage disabled.
    if (IsVisibilityQA() && FParse::Param(FCommandLine::Get(),TEXT("HouseReview")))
    {
        for (auto Weak : CachedWorldFoliageHISMs)
        {
            auto* Batch = Weak.Get();
            if (!Batch || Batch->GetName().Contains(TEXT("Grass"))) continue;
            for (int I=Batch->GetInstanceCount()-1; I>=0; --I)
            {
                FTransform Pose;
                if (Batch->GetInstanceTransform(I,Pose,true) && FVector2D::Distance(FVector2D(Pose.GetLocation())/100,Center) < 32)
                    Batch->RemoveInstance(I);
            }
        }
    }
    H.Build(*this);
    return true;
}

void ARiverfrontEnvironment::ClearHouses()
{
    for (auto& H : Houses)
    {
        H.ClearDebris();
        for (auto Weak : RegisteredUnits)
            if (auto* U = Weak.Get(); U && U->IsGarrisoned() && H.Bounds().IsInside(U->GetGroundPosition()))
                U->LeaveHouse(H.Center + FVector2D(0, 3*U->GetHouseFloor() - 3));
        for (auto& Part : H.Parts)
            if (auto* Mesh = Part.Mesh.Get()) Mesh->DestroyComponent();
    }
    Houses.Reset();
}

FVector ARiverfrontEnvironment::HouseImpact(FVector FromCm, FVector EndCm, bool bRoof) const
{
    double Best = 1;
    for (const auto& H : Houses)
    {
        if (H.bCollapsed) continue;
        const FVector2D End = FVector2D(EndCm) / 100;
        if (bRoof)
        {
            if (!H.Bounds().IsInside(End)) continue;
            const FVector Top(End, H.Base+6.2);
            const auto Offset = (End - H.Center).GetAbs();
            const int Tile = H.SectionAt(Top);
            if (FMath::Max(Offset.X,Offset.Y) >= 4.95 || !H.InBreach(Tile,PanelPoint(Tile,Top-FVector(H.Center,H.Base)))) return Top*100;
            return FVector(End,H.Base+3.1)*100;
        }
        FVector Normal;
        H.Trace(FromCm/100, EndCm/100, Best, Normal);
    }
    return FMath::Lerp(FromCm, EndCm, Best);
}

bool ARiverfrontEnvironment::FragWindow(FVector2D From, FVector2D Target, FVector& Opening, FVector& Inside) const
{
    for (const auto& H : Houses)
    {
        if (H.bCollapsed || !H.Bounds().IsInside(Target) || H.Bounds().IsInside(From)) continue;
        const int Side = HouseFace(From-H.Center);
        const FVector2D N = HouseFaces[Side], R(-N.Y,N.X);
        int Bay = HouseBay((Target-H.Center) | R) - 1;
        // Click the near half for the ground floor or the far half to lob upstairs.
        const int Floor = ((Target-H.Center) | N) < -1.5 ? 1 : 0;
        if (Side == 1 && Floor == 0 && Bay == 0 && H.Damage[4] < 1)
            Bay = ((From-H.Center) | R) > 0 ? 1 : -1;
        const FVector2D Window = H.Center + N*6 + R*(Bay*4.);
        Opening = FVector(Window,H.Base+1.6+Floor*3.1)*100;
        Inside = FVector(Window-N*3.0,H.Base+.10+Floor*3.1)*100;
        return true;
    }
    return false;
}

void ARiverfrontEnvironment::DamageHouse(FVector ImpactCm, ERiverfrontShotKind Kind, double Now)
{
    const FVector Hit = ImpactCm / 100;
    const FVector2D P(Hit);
    for (auto& H : Houses)
    {
        if (H.bCollapsed || !H.Bounds().ExpandBy(.25).IsInside(P)) continue;
        const FVector2D D = (P - H.Center).GetAbs();
        const bool bBullet = Kind == ERiverfrontShotKind::Rifle || Kind == ERiverfrontShotKind::Automatic;
        if (bBullet && FMath::Max(D.X,D.Y) < 5.9 && Hit.Z < H.Base+6.1) continue;
        // Hits inside a room transfer load to the nearest wall on that floor.
        if (Hit.Z < H.Base-1.5 || Hit.Z > H.Base+8.5) continue;
        const int Section = H.SectionAt(Hit);
        float Force;
        switch (Kind)
        {
        case ERiverfrontShotKind::Rifle: Force = .002f; break;
        case ERiverfrontShotKind::Automatic: Force = .003f; break;
        case ERiverfrontShotKind::Grenade: Force = .6f; break;
        case ERiverfrontShotKind::RPG:
        case ERiverfrontShotKind::AT4: Force = 2.f; break;
        case ERiverfrontShotKind::Mortar:
        case ERiverfrontShotKind::HydraRocket: Force = 1.6f; break;
        case ERiverfrontShotKind::HeavyArtillery: Force = 6.5f; break;
        case ERiverfrontShotKind::Hellfire:
        case ERiverfrontShotKind::Armor: Force = 4.f; break;
        default: return;
        }
        float& Loss = H.Damage[Section];
        const uint8 Old = H.Stage[Section];
        if (bBullet && Loss >= .25f) return;
        // Local exposure and structural load are distinct. Bullets can chip through a bay, never level it.
        const float Increment = bBullet ? Force : Force >= 1 ? 1.f : .4f;
        Loss = FMath::Min(bBullet ? .25f : 1.f,Loss + Increment);
        H.Total += bBullet ? 0.f : Force;
        H.bCollapsed = H.Total >= 16.f;
        const uint8 Stage = Loss >= 1 ? 5 : Loss >= .79f ? 4 : Loss >= .39f ? 3 : Loss >= .20f ? 2 : Loss >= .10f ? 1 : 0;
        if (!H.bCollapsed && Stage == Old) return;
        H.Stage[Section] = Stage;
        if (!Old)
        {
            const auto At = PanelPoint(Section,Hit-FVector(H.Center,H.Base));
            const double Height = PanelHeight(Section);
            H.BreachCenters[Section] = {FMath::Clamp(At.X,-1.78,1.78),FMath::Clamp(At.Y,.18,Height-.18)};
        }
        if (Stage == 5)
        {
            auto& C = H.BreachCenters[Section];
            C.X = FMath::Clamp(C.X,-.85,.85);
            C.Y = FMath::Clamp(C.Y,PanelHeight(Section)*.34,PanelHeight(Section)*.66);
        }
        if (H.bCollapsed || Stage == 5)
        {
            for (auto& Part : H.Parts)
            {
                if (Part.Removed || (!H.bCollapsed && Part.Section != Section)) continue;
                Part.Removed = true;
                Part.FallsAt = Now + (Part.Instance % 9) * .027 + (H.bCollapsed ? Part.Initial.GetLocation().Z * .0005 - H.Base * .05 : 0);
            }
        }
        if (H.bCollapsed) ClearBulletPockmarksInBounds(H.Bounds());
        else H.Fracture(Section);
        H.BreakApart(*this, Section, Now);
        H.bAnimating = true;
        UE_LOG(LogTemp,Display,TEXT("HOUSE_DAMAGE kind=%d section=%d total=%.2f collapse=%d stage=%d"),int32(Kind),Section,H.Total,H.bCollapsed,Stage);
        if (!H.bCollapsed) return;
        // A replacement squad may already have taken a wiped squad's station.
        for (auto Weak : RegisteredUnits)
        {
            auto* U = Weak.Get();
            if (!U || !U->IsGarrisoned() || !H.Bounds().IsInside(U->GetGroundPosition())) continue;
            const int Floor = U->GetHouseFloor();
            U->LeaveHouse(H.Center+FVector2D(0, 3*Floor - 3));
            if (U->IsWiped()) continue;
            U->TakeVolleyDamage(Floor ? 38 : 26, nullptr, true, ERiverfrontDamageClass::Explosive40mm);
            U->ApplyHeavySuppression(Now, 6);
        }
        for (auto& Occupant : H.Occupants) Occupant.Reset();
        return;
    }
}

void ARiverfrontUnit::OccupyHouse(FVector2D Center, double Base, int32 Floor)
{
    StopOrders();
    HouseFloor = Floor;
    RoofIncoming = FVector2D::ZeroVector;
    RoofReviewAt = GetWorld()->GetTimeSeconds()+2.5;
    RoofWatch = INDEX_NONE;
    HouseFloorZ = Base + 3.1 * Floor;
    GroundPosition = Floor == 2 ? Center + FVector2D(1.2,0) : Center + FVector2D(0,Floor ? 1.2 : -1.2);
    SetActorLocation(FVector(GroundPosition,HouseFloorZ)*100);
    TeamAnchors[0] = TeamAnchors[1] = GroundPosition;
    const int Sides[] = {0,2,1,0,3,2};
    const int Bays[] = {0,0,1,1,0,-1};
    static_assert(UE_ARRAY_COUNT(RiverfrontOpforRoster) == UE_ARRAY_COUNT(Sides));
    for (int32 I=0; I<Soldiers.Num(); ++I)
    {
        auto& S = Soldiers[I];
        // Keep the marksman on a clear central loophole. Opposite corners share a sector.
        static constexpr int RoofSlots[] = {0,7,3,10,1,6,2,4,5,8,9};
        static_assert(UE_ARRAY_COUNT(RoofSlots) >= RiverfrontSquadSize);
        const int WallSide = Floor == 2 ? RoofSlots[I]/3 : Sides[I] ^ (Floor ? 2 : 0);
        const int Bay = Floor == 2 ? RoofSlots[I]%3-1 : Bays[I];
        const FVector2D N = HouseFaces[WallSide];
        S.WindowNormal = N;
        S.WindowPosition = Center + N*5.31 + FVector2D(-N.Y,N.X)*(4.*Bay);
        S.WorldPos = S.WindowPosition;
        S.bWorldLocomotionInit = true;
    }
    if (IsOpforInfantry()) SetOpforPosture(ERiverfrontOpforPosture::Defend, GetWorld()->GetTimeSeconds());
}

void ARiverfrontUnit::UpdateRoofWatch(double Now)
{
    if (Now < RoofReviewAt || IsPinned(Now)) return;
    RoofReviewAt = Now+1.;
    const FVector2D Center = GroundPosition - FVector2D(1.2,0);
    // A hit gives only a bearing. Never use an unseen attacker's position as an aim point.
    const int Face = Now-LastDamagedAt < 6. && !RoofIncoming.IsNearlyZero() ? HouseFace(RoofIncoming)
        : IsSuppressingFire(Now) ? HouseFace(SuppressTargetGround-Center)
        : Now < BoundThreatUntil ? HouseFace(BoundThreat-Center) : INDEX_NONE;
    if (Face == RoofWatch) return;
    RoofWatch = Face;
    RoofReviewAt = Now+4.;
    const int Facing = Face == INDEX_NONE ? 0 : Face;
    const auto N = HouseFaces[Facing];
    const FVector2D R(-N.Y,N.X);
    // Fill the threatened wall first, retain a lookout and cover the flanks with larger squads.
    const FVector2D Posts[] = {{5.31,0},{5.31,-4},{5.31,4},{5.31,-2},{5.31,2},
        {-5.31,0},{4,5.31},{4,-5.31},{0,5.31},{0,-5.31},{-5.31,4}};
    const int Patrol[] = {0,5,8,9,1,10,2,6,7,3,4};
    static_assert(UE_ARRAY_COUNT(Posts) == RiverfrontSquadSize && UE_ARRAY_COUNT(Patrol) == RiverfrontSquadSize);
    TBitArray<> Assigned(false,Soldiers.Num());
    int Alive = 0;
    for (const auto& S : Soldiers)
        if (!S.IsDown() && !S.bEvacuated && !S.bCapturedByEnemy) ++Alive;
    for (int I=0; I<Alive; ++I)
    {
        const int Slot = Face == INDEX_NONE ? Patrol[I] : (Alive >= 4 && Alive <= 5 && I == Alive-1 ? 5 : I);
        const auto P = Posts[Slot];
        const FVector2D Offset = N*P.X+R*P.Y;
        int Best = INDEX_NONE;
        double Shortest = TNumericLimits<double>::Max();
        for (int J=0; J<Soldiers.Num(); ++J)
        {
            const auto& S = Soldiers[J];
            if (Assigned[J] || S.IsDown() || S.bEvacuated || S.bCapturedByEnemy) continue;
            const double Cost = GetSoldierSpec(J).Role == ERiverfrontSquadRole::Marksman && I == 0
                ? -1. : FVector2D::DistSquared(S.WorldPos,Center+Offset);
            if (Cost < Shortest) { Best = J; Shortest = Cost; }
        }
        if (Best == INDEX_NONE) break;
        Assigned[Best] = true;
        Soldiers[Best].WindowNormal = HouseFaces[HouseFace(Offset)];
        Soldiers[Best].WindowPosition = Center+Offset;
    }
}

void ARiverfrontUnit::StepAlongRoof(FRiverfrontSoldierVisual& S, double Dt) const
{
    // Unwrap the parapet to take the shorter route around the stair head, tank and open deck.
    constexpr double Radius = 5.31, SideLength = 2*Radius;
    const FVector2D Center = GroundPosition - FVector2D(1.2,0);
    auto Distance = [&](FVector2D World)
    {
        const auto D = World-Center;
        const int Face = HouseFace(D);
        const auto N = HouseFaces[Face];
        return Face*SideLength + Radius + D.Y*N.X - D.X*N.Y;
    };
    const double Start = Distance(S.WorldPos);
    const double Delta = FMath::Fmod(Distance(S.WindowPosition)-Start+SideLength*6,SideLength*4)-SideLength*2;
    const double Limit = Dt*(S.IsLimping() ? 1.55 : 3.35);
    const double At = FMath::Fmod(Start+FMath::Clamp(Delta,-Limit,Limit)+SideLength*4,SideLength*4);
    const int Face = FMath::Clamp(int(At/SideLength),0,3);
    const auto N = HouseFaces[Face];
    const auto Next = FMath::Abs(Delta) <= Limit ? S.WindowPosition
        : Center + N*Radius + FVector2D(-N.Y,N.X)*(At-Face*SideLength-Radius);
    S.WorldVel = (Next-S.WorldPos)/Dt;
    S.WorldYaw = FVector(S.WorldVel,0).Rotation().Yaw;
    S.WorldPos = Next;
}

void ARiverfrontUnit::LeaveHouse(FVector2D Exit)
{
    HouseFloor = -1;
    GroundPosition = Exit;
    SetActorLocation(FVector(Exit,Environment->SurfaceZ(Exit))*100);
    StopOrders();
    for (auto& S : Soldiers)
    {
        // Dead units stop ticking after 2.4 s. Move their frozen roots explicitly as well.
        const FVector2D Pos = S.IsDown() ? S.DownWorldPos : S.WorldPos;
        if (S.Root && !S.bEvacuated && !S.bCapturedByEnemy)
            S.Root->SetWorldLocation(FVector(Pos, Environment->SurfaceZ(Pos))*100.);
        S.CurrentElevM = 0;
        S.bSlotSettled = false;
        S.WindowNormal = FVector2D::ZeroVector;
    }
}

bool ARiverfrontUnit::WindowFaces(int32 Index, FVector2D Target) const
{
    if (!IsGarrisoned()) return true;
    if (!Soldiers.IsValidIndex(Index)) return false;
    const auto& S = Soldiers[Index];
    if (HouseFloor == 2 && !S.WorldPos.Equals(S.WindowPosition,.08)) return false;
    return ((Target - S.WindowPosition).GetSafeNormal() | S.WindowNormal) > .67;
}
