#include "RiverfrontUnit.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontNavigation.h"

namespace
{
constexpr double Centimeters = 100.0;

double RecoilAt(double Age, double RecoveryTime)
{
    return Age < 0 ? 0.0 : FMath::Square(FMath::Max(0.0, 1.0 - Age / RecoveryTime));
}
}

ARiverfrontUnit::ARiverfrontUnit()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("UnitRoot")));
    PrimaryActorTick.bCanEverTick = true;
}

void ARiverfrontUnit::Initialize(ARiverfrontEnvironment* InEnvironment, FString Name, FVector2D Position,
    ERiverfrontUnitType InType, ERiverfrontSide InSide)
{
    Environment = InEnvironment;
    Callsign = MoveTemp(Name);
    GroundPosition = Position;
    Side = InSide;
    Type = InType;
    if (IsHumvee())
    {
        Combat.MaxHealth = 88;
        Combat.Health = Combat.MaxHealth;
        Combat.Damage = 6;
        Combat.Range = 37.0f;
        Combat.Interval = 4.2;
    }
    else if (IsVehicle())
    {
        Combat.MaxHealth = 160;
        Combat.Health = Combat.MaxHealth;
        Combat.Damage = 20;
        Combat.Range = 44.0f;
        Combat.Interval = 2.15;
    }
    else if (IsMortar())
    {
        Combat.MaxHealth = 76;
        Combat.Health = Combat.MaxHealth;
        Combat.Damage = 0;
    }
    SetActorLocation(FVector(Position.X, Position.Y, Environment->SurfaceZ(Position)) * Centimeters);
    SetActorRotation(FRotator(0, IsVehicle() ? 12.0 : -12.0, 0));
    TurretAimYaw = GetActorRotation().Yaw;
    AimYaw = GetActorRotation().Yaw;

    if (IsHumvee())
    {
        BuildHumvee();
        return;
    }
    if (IsVehicle())
    {
        BuildArmoredVehicle();
        return;
    }
    if (IsMortar())
    {
        BuildMortar();
        return;
    }

    const uint32 SquadHash = GetTypeHash(Callsign);
    Combat.Interval += 0.10 * double(SquadHash % 5) - 0.20;
    NextAutomaticTeam = SquadHash % 2 == 0 ? ERiverfrontTeam::Alpha : ERiverfrontTeam::Bravo;
    const TConstArrayView<FRiverfrontSoldierSpec> Roster = GetSoldierRoster();
    Soldiers.Reserve(Roster.Num());
    for (int32 Index = 0; Index < Roster.Num(); ++Index)
    {
        BuildSoldier(Roster[Index], Index);
    }
    AnimateSquad(GetWorld()->GetTimeSeconds(), 0.25f, false);
}

void ARiverfrontUnit::BuildMortar()
{
    for (const double SideOffset : {-1.65, 1.60})
    {
        USceneComponent* Station = Pivot(GetRootComponent(), {0.2, SideOffset, 0});
        MeshPart(Environment->GetInfantryMesh("LightMortar"), nullptr, FTransform::Identity, Station);
        MortarStations.Add(Station);
    }
    Soldiers.Reserve(UE_ARRAY_COUNT(RiverfrontMortarRoster));
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(RiverfrontMortarRoster); ++Index)
    {
        BuildSoldier(RiverfrontMortarRoster[Index], Index);
    }
    AnimateSquad(GetWorld()->GetTimeSeconds(), .25f, false);
    UpdateMortarVisual(GetWorld()->GetTimeSeconds());
}

void ARiverfrontUnit::SetMortarAttached(bool bAttached)
{
    if (bMortarAttached == bAttached)
    {
        return;
    }
    bMortarAttached = bAttached;
    if (bAttached)
    {
        MortarRallyPoint = GroundPosition;
        MortarReserveTransforms.Add(MortarStations[1]->GetComponentTransform());
        for (int32 Index = 3; Index < Soldiers.Num(); ++Index)
        {
            MortarReserveTransforms.Add(Soldiers[Index].Root->GetComponentTransform());
        }
    }
    else
    {
        MortarStations[1]->SetRelativeLocation(FVector(20, 160, 0));
        MortarReserveTransforms.Reset();
    }
    MortarReadyAt = GetWorld()->GetTimeSeconds() + 0.85;
    UpdateMortarVisual(GetWorld()->GetTimeSeconds());
}

void ARiverfrontUnit::UpdateMortarVisual(double Now)
{
    for (int32 Index = 0; Index < MortarStations.Num(); ++Index)
    {
        USceneComponent* Station = MortarStations[Index];
        if (Index == 1 && bMortarAttached)
        {
            Station->SetWorldTransform(MortarReserveTransforms[0]);
            Station->SetVisibility(true, true);
            for (int32 Crew = 3; Crew < Soldiers.Num(); ++Crew)
            {
                Soldiers[Crew].Root->SetWorldTransform(MortarReserveTransforms[Crew - 2]);
            }
            continue;
        }
        const FVector World = Station->GetComponentLocation() / Centimeters;
        Station->SetRelativeLocation(FVector(Station->GetRelativeLocation().X, Station->GetRelativeLocation().Y,
            (Environment->SurfaceZ({World.X, World.Y}) - GetActorLocation().Z / Centimeters) * Centimeters));
        Station->SetVisibility(IsMortarReady(Now), true);
    }
}

FVector ARiverfrontUnit::MortarLaunchPoint(int32 TeamIndex) const
{
    return MortarStations[TeamIndex]->GetComponentTransform().TransformPosition(FVector(57, 0, 111));
}

void ARiverfrontUnit::AdvanceAutomaticBurst(double NextAt)
{
    NextAutomaticTeam = NextAutomaticTeam == ERiverfrontTeam::Alpha ? ERiverfrontTeam::Bravo : ERiverfrontTeam::Alpha;
    NextAutomaticBurstAt = NextAt;
}

USceneComponent* ARiverfrontUnit::Pivot(USceneComponent* Parent, FVector Location)
{
    USceneComponent* Joint = NewObject<USceneComponent>(this);
    Joint->SetupAttachment(Parent);
    Joint->SetRelativeLocation(Location * Centimeters);
    AddInstanceComponent(Joint);
    Joint->RegisterComponent();
    return Joint;
}

void ARiverfrontUnit::Part(ERiverShape Shape, FName Material, FVector Location, FVector Size, FRotator Rotation, USceneComponent* Parent)
{
    MeshPart(Environment->GetShape(Shape), Environment->GetSurface(Material),
        FTransform(Rotation, Location * Centimeters, Size), Parent ? Parent : GetRootComponent());
}

void ARiverfrontUnit::MeshPart(UStaticMesh* Geometry, UMaterialInterface* Material, const FTransform& Transform, USceneComponent* Parent)
{
    UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
    Mesh->SetupAttachment(Parent);
    Mesh->SetStaticMesh(Geometry);
    if (Material)
    {
        Mesh->SetMaterial(0, Material);
    }
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetRelativeTransform(Transform);
    AddInstanceComponent(Mesh);
    Mesh->RegisterComponent();
}

void ARiverfrontUnit::BuildArmoredVehicle()
{
    Part(ERiverShape::Box, Side == ERiverfrontSide::Opfor ? "Navy" : "Olive", {0, 0, 0.99}, {5.85, 2.4, 0.77});
    Part(ERiverShape::Box, "Olive", {-0.12, 0, 1.47}, {4.85, 2.65, 0.55});
    Part(ERiverShape::Box, "Olive", {2.19, 0, 1.25}, {1.48, 2.64, 0.35}, FRotator(-22, 0, 0));
    Part(ERiverShape::Box, "OliveLight", {-0.30, 0, 1.76}, {3.40, 2.17, 0.20});
    Part(ERiverShape::Box, "Glass", {1.42, 0, 1.83}, {0.66, 1.52, 0.16}, FRotator(-17, 0, 0));
    Turret = Pivot(GetRootComponent(), {0.02, 0, 2.19});
    BarrelSlide = Pivot(Turret, FVector::ZeroVector);
    Part(ERiverShape::Cylinder, "Olive", {0, 0, -0.27}, {1.40, 1.26, 0.22}, FRotator::ZeroRotator, Turret);
    Part(ERiverShape::Box, "OliveLight", {-0.10, 0, -0.06}, {1.07, 0.88, 0.26}, FRotator::ZeroRotator, Turret);
    Part(ERiverShape::Cylinder, "Steel", {0.93, 0, 0}, {0.11, 0.11, 1.50}, FRotator(90, 0, 0), BarrelSlide);
    for (const double Lateral : {-1.0, 1.0})
    {
        Part(ERiverShape::Box, "Olive", {0, Lateral * 1.32, 1.13}, {5.25, 0.14, 0.31});
        for (const double X : {-2.03, -0.71, 0.71, 2.03})
        {
            Part(ERiverShape::Cylinder, "Dark", {X, Lateral * 1.22, 0.51}, {1.02, 1.02, 0.41}, FRotator(0, 0, 90));
            Part(ERiverShape::Cylinder, "Steel", {X, Lateral * 1.446, 0.51}, {0.45, 0.45, 0.08}, FRotator(0, 0, 90));
        }
        Part(ERiverShape::Box, "Light", {2.86, Lateral * 0.98, 1.11}, {0.13, 0.25, 0.16});
        Part(ERiverShape::Box, "Rust", {-2.93, Lateral * 1.01, 1.13}, {0.08, 0.19, 0.16});
        Part(ERiverShape::Box, "Sand", {-1.75, Lateral * 0.77, 1.99}, {0.72, 0.51, 0.25});
    }
    Part(ERiverShape::Cylinder, "Dark", {-1.7, -0.67, 2.71}, {0.025, 0.025, 1.22}, FRotator(-6, 0, 0));
}

bool ARiverfrontUnit::OrderMove(FVector2D Destination)
{
    if (!IsAlive() || !PlanMove(Destination))
    {
        return false;
    }
    AttackTarget = nullptr;
    bAttackRouteBlocked = false;
    ++OrderRevision;
    return true;
}

bool ARiverfrontUnit::PlanMove(FVector2D Destination)
{
    const float Clearance = IsHumvee() ? 1.32f : ((IsVehicle() || IsMortar()) ? 1.55f : 0.95f);
    TArray<FVector2D> NewPath = FindRiverfrontPath(*Environment, GroundPosition, Destination, Clearance);
    if (NewPath.IsEmpty())
    {
        return false;
    }
    Path = MoveTemp(NewPath);
    NextPoint = 0;
    if (IsMortar())
    {
        MortarReadyAt = GetWorld()->GetTimeSeconds() + 0.85;
    }
    return true;
}

void ARiverfrontUnit::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double Speed = IsHumvee() ? 12.5 : (IsVehicle() ? 9.2 : (IsMortar() ? 5.4 : 5.1));
    double Step = DeltaSeconds * Speed;
    FVector2D Direction = FVector2D::ZeroVector;
    while (IsMoving() && Step > 0)
    {
        const FVector2D ToPoint = Path[NextPoint] - GroundPosition;
        const double Distance = ToPoint.Size();
        if (Distance <= Step)
        {
            if (Distance > UE_SMALL_NUMBER)
            {
                Direction = ToPoint / Distance;
            }
            GroundPosition = Path[NextPoint++];
            Step -= Distance;
        }
        else
        {
            Direction = ToPoint / Distance;
            GroundPosition += Direction * Step;
                Step = 0;
        }
    }
    if (!Direction.IsNearlyZero())
    {
        const FRotator Heading = FVector(Direction.X, Direction.Y, 0).Rotation();
        SetActorRotation(FMath::RInterpTo(GetActorRotation(), Heading, DeltaSeconds, IsVehicle() ? 4.4f : 8.0f));
        SetActorLocation(FVector(GroundPosition.X, GroundPosition.Y, Environment->SurfaceZ(GroundPosition)) * Centimeters);
        if (IsHumvee())
        {
            const double DistanceTravelled = DeltaSeconds * Speed - Step;
            HumveeWheelPitch = FMath::Fmod(HumveeWheelPitch - FMath::RadiansToDegrees(DistanceTravelled / 0.50), 360.0);
            for (USceneComponent* Wheel : HumveeWheels)
            {
                Wheel->SetRelativeRotation(FRotator(HumveeWheelPitch, 0, 0));
            }
        }
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (IsMortar())
    {
        if (!Direction.IsNearlyZero())
        {
            MortarReadyAt = Now + 0.85;
        }
        UpdateMortarVisual(Now);
    }
    if (IsVehicle())
    {
        AnimateVehicle(Now, DeltaSeconds);
    }
    else if (!Soldiers.IsEmpty())
    {
        AnimateSquad(Now, DeltaSeconds, !Direction.IsNearlyZero());
    }
}

void ARiverfrontUnit::AnimateVehicle(double Now, float DeltaSeconds)
{
    if (!Turret)
    {
        return;
    }
    if (IsMoving())
    {
        TurretAimYaw = GetActorRotation().Yaw;
    }
    const double Aim = TurretAimYaw - GetActorRotation().Yaw;
    const FRotator Heading(0, FRotator::NormalizeAxis(Aim), 0);
    Turret->SetRelativeRotation(FMath::RInterpTo(Turret->GetRelativeRotation(), Heading, DeltaSeconds, 7.5f));
    const double Recoil = IsHumvee() ? 8.0 * RecoilAt(Now - LastFiredAt, 0.16) : 39.0 * RecoilAt(Now - LastFiredAt, 0.29);
    BarrelSlide->SetRelativeLocation(FVector(-Recoil, 0, 0));
}

FVector ARiverfrontUnit::MarkerPosition() const
{
    return GetActorLocation() + FVector(0, 0, IsVehicle() ? 326 : 255);
}

void ARiverfrontUnit::StopOrders()
{
    ++OrderRevision;
    AttackTarget = nullptr;
    StopMoving();
    bAttackRouteBlocked = false;
}

void ARiverfrontUnit::StopMoving()
{
    Path.Reset();
    NextPoint = 0;
}

bool ARiverfrontUnit::IsOpponent(const ARiverfrontUnit& Other) const
{
    return &Other != this && Side != Other.Side;
}

bool ARiverfrontUnit::OrderAttack(ARiverfrontUnit& Target)
{
    if (IsMortar() || !IsAlive() || !Target.IsAlive() || !IsOpponent(Target))
    {
        return false;
    }
    StopOrders();
    AttackTarget = &Target;
    NextAttackPlanAt = 0.0;
    return true;
}

bool ARiverfrontUnit::CanDirectFire(const ARiverfrontUnit& Target) const
{
    return !IsMortar() && IsAlive() && Target.IsAlive() && IsOpponent(Target) && CanFireFrom(GroundPosition, Target);
}

bool ARiverfrontUnit::CanFireFrom(FVector2D From, const ARiverfrontUnit& Target) const
{
    return FVector2D::DistSquared(From, Target.GroundPosition) <= FMath::Square(Combat.Range)
        && Environment->HasClearShot(From, Target.GroundPosition);
}

void ARiverfrontUnit::AdvanceAttack(double Now)
{
    if (!AttackTarget)
    {
        return;
    }
    if (!AttackTarget->IsAlive())
    {
        StopOrders();
        return;
    }
    if (CanDirectFire(*AttackTarget))
    {
        StopMoving();
        bAttackRouteBlocked = false;
        return;
    }
    if (IsMoving() || Now < NextAttackPlanAt)
    {
        return;
    }

    NextAttackPlanAt = Now + 0.85;
    const FVector2D TargetPosition = AttackTarget->GroundPosition;
    const FVector2D Approach = (GroundPosition - TargetPosition).GetSafeNormal();
    const double Radius = Combat.Range * 0.72;
    for (const double Angle : {0.0, -25.0, 25.0, -50.0, 50.0, -85.0, 85.0, 145.0})
    {
        const FVector2D Spot = TargetPosition + Approach.GetRotated(Angle) * Radius;
        if (CanFireFrom(Spot, *AttackTarget) && PlanMove(Spot))
        {
            bAttackRouteBlocked = false;
            return;
        }
    }
    bAttackRouteBlocked = true;
}

int32 ARiverfrontUnit::FireAt(const ARiverfrontUnit& Target, double Now)
{
    if (!CanDirectFire(Target))
    {
        return 0;
    }
    const FVector2D Heading = Target.GroundPosition - GroundPosition;
    AlertUntil = Now + 4.8;
    if (!IsVehicle())
    {
        AimYaw = FVector(Heading.X, Heading.Y, 0).Rotation().Yaw;
    }
    return Combat.TryVolley(Now) ? Combat.Damage : 0;
}

int32 ARiverfrontUnit::TakeReadyGrenadier(double Now)
{
    for (int32 Index = 0; Index < Soldiers.Num(); ++Index)
    {
        const FRiverfrontSoldierSpec& Spec = GetSoldierSpec(Index);
        if (Spec.Role != ERiverfrontSquadRole::Grenadier)
        {
            continue;
        }
        FRiverfrontSoldierVisual& Soldier = Soldiers[Index];
        if (Soldier.GrenadeReadyAt < 0.0)
        {
            const double Offset = Spec.Team == ERiverfrontTeam::Alpha ? 0.0 : 3.2;
            Soldier.GrenadeReadyAt = Now + FMath::FRandRange(1.8f, 4.1f) + Offset;
        }
        else if (Now >= Soldier.GrenadeReadyAt)
        {
            Soldier.GrenadeReadyAt = Now + FMath::FRandRange(RiverfrontGrenadeMinDelay, RiverfrontGrenadeMaxDelay);
            return Index;
        }
    }
    return INDEX_NONE;
}

bool ARiverfrontUnit::TakeVolleyDamage(int32 Amount, const ARiverfrontUnit* Source)
{
    if (Amount <= 0 || !IsAlive())
    {
        return false;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Source && Now >= AlertUntil)
    {
        const FVector2D Heading = Source->GroundPosition - GroundPosition;
        AimYaw = FVector(Heading.X, Heading.Y, 0).Rotation().Yaw;
    }
    AlertUntil = Now + 4.8;
    if (!Soldiers.IsEmpty())
    {
        double Covered = 0.0;
        for (const FRiverfrontSoldierVisual& Soldier : Soldiers)
        {
            Covered += Soldier.CoverBlend;
        }
        Amount = FMath::Max(1, FMath::RoundToInt(Amount * (1.0 - 0.32 * Covered / Soldiers.Num())));
    }
    if (!Combat.ApplyDamage(Amount))
    {
        return false;
    }

    StopOrders();
    SetActorHiddenInGame(true);
    SetActorTickEnabled(false);
    return true;
}

FVector ARiverfrontUnit::FireVisual(int32 SoldierIndex, const ARiverfrontUnit& Target, double Now, bool bGrenade)
{
    if (IsVehicle())
    {
        const FVector2D Heading = Target.GroundPosition - GroundPosition;
        const FRotator Aim = FVector(Heading.X, Heading.Y, 0).Rotation();
        LastFiredAt = Now;
        TurretAimYaw = Aim.Yaw;
        Turret->SetWorldRotation(Aim);
        BarrelSlide->SetRelativeLocation(FVector::ZeroVector);
        return BarrelSlide->GetComponentTransform().TransformPosition(FVector(IsHumvee() ? 90.8 : 168, 0, 0));
    }
    FRiverfrontSoldierVisual& Soldier = Soldiers[SoldierIndex];
    Soldier.LastShotAt = Now;
    const FVector ToTarget = Target.GetActorLocation() - Soldier.Root->GetComponentLocation();
    Soldier.Root->SetWorldRotation(FRotator(0, ToTarget.Rotation().Yaw, 0));
    const FVector Muzzle = Soldier.MuzzleOffset;
    if (bGrenade)
    {
        Soldier.LastGrenadeAt = Now;
        return Soldier.Weapon->GetComponentTransform().TransformPosition(Muzzle - FVector(14.5, 0.0, 9.9));
    }
    return Soldier.Weapon->GetComponentTransform().TransformPosition(Muzzle);
}

FVector ARiverfrontUnit::SpeakerPosition(int32 SoldierIndex) const
{
    return Soldiers[SoldierIndex].Head->GetComponentLocation();
}

FIntVector ARiverfrontUnit::CountCombatPoses() const
{
    FIntVector Counts = FIntVector::ZeroValue;
    for (const FRiverfrontSoldierVisual& Soldier : Soldiers)
    {
        Counts.X += Soldier.ProneBlend > 0.7 ? 1 : 0;
        Counts.Y += Soldier.CoverBlend > 0.7 ? 1 : 0;
        Counts.Z += Soldier.ConcealmentBlend > 0.7 ? 1 : 0;
    }
    return Counts;
}
