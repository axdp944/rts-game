#include "RiverfrontUnit.h"

#include "Components/AudioComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "RiverfrontAtmosphericFog.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontGame.h"
#include "RiverfrontNavigation.h"
#include "RiverfrontUnitSpec.h"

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
    if (Environment)
    {
        Environment->RegisterUnit(this);
    }
    Callsign = MoveTemp(Name);
    GroundPosition = Position;
    PatrolHome = Position;
    TeamAnchors[0] = Position;
    TeamAnchors[1] = Position;
    Side = InSide;
    Type = InType;
    ResetRoleDefaultConstraints();
    const FRiverfrontUnitSpec& UnitSpec = GetRiverfrontUnitSpec(Type, Side);
    Combat.MaxHealth = UnitSpec.MaxHealth;
    Combat.Health = UnitSpec.MaxHealth;
    Combat.Damage = UnitSpec.Damage;
    Combat.Range = UnitSpec.Range;
    Combat.Interval = UnitSpec.Interval;
    if (IsHumvee())
    {
        const double SpawnNow = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
        Combat.NextVolley = SpawnNow + FMath::FRandRange(0.7f, 2.9f);
    }
    SetActorLocation(FVector(Position.X, Position.Y, Environment->SurfaceZ(Position)) * Centimeters);
    SetActorRotation(FRotator(0.0, UnitSpec.InitialYawDeg, 0.0));
    TurretAimYaw = GetActorRotation().Yaw;
    AimYaw = GetActorRotation().Yaw;

    if (IsApache() || IsDShK())
    {
        BuildSupportUnit();
        return;
    }
    if (IsBlackHawk())
    {
        BuildBlackHawk();
        return;
    }
    if (IsHumvee())
    {
        BuildHumvee();
        return;
    }
    if (IsTechnical())
    {
        BuildTechnical();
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
    HandGrenadeCount = UnitSpec.FragSupply;
    SmokeGrenadeCount = UnitSpec.SmokeSupply;
    AT4Count = UnitSpec.AT4Supply;
    const TConstArrayView<FRiverfrontSoldierSpec> Roster = GetSoldierRoster();
    Soldiers.Reserve(Roster.Num());
    for (int32 Index = 0; Index < Roster.Num(); ++Index)
    {
        BuildSoldier(Roster[Index], Index);
    }
    if (IsSniperTeam())
    {
        ApplySniperBiomeCamo();
    }
    AnimateSquad(GetWorld()->GetTimeSeconds(), 0.25f, false);
}

void ARiverfrontUnit::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (Environment)
    {
        Environment->UnregisterUnit(this);
    }
    Super::EndPlay(EndPlayReason);
}

void ARiverfrontUnit::BuildMortar()
{
    MortarDeployState = EMortarDeployState::Deployed;
    MortarDeployProgress = 1.0;
    MortarTubeLastFiredAt[0] = -10.0;
    MortarTubeLastFiredAt[1] = -10.0;
    for (const double SideOffset : {-1.65, 1.60})
    {
        USceneComponent* Station = Pivot(GetRootComponent(), {0.2, SideOffset, 0});
        UStaticMesh* BaseMesh = Environment->GetInfantryMesh("MortarBaseplate");
        UStaticMesh* BipodMesh = Environment->GetInfantryMesh("MortarBipod");
        UStaticMesh* TubeMesh = Environment->GetInfantryMesh("MortarTube");
        UStaticMesh* AmmoMesh = Environment->GetInfantryMesh("MortarAmmoBox");
        if (BaseMesh && BipodMesh && TubeMesh && AmmoMesh)
        {
            USceneComponent* BasePivot = Pivot(Station, FVector::ZeroVector);
            MeshPart(BaseMesh, nullptr, FTransform::Identity, BasePivot);
            USceneComponent* BipodPivot = Pivot(Station, FVector::ZeroVector);
            MeshPart(BipodMesh, nullptr, FTransform::Identity, BipodPivot);
            USceneComponent* TubePivot = Pivot(Station, FVector::ZeroVector);
            MeshPart(TubeMesh, nullptr, FTransform::Identity, TubePivot);
            USceneComponent* AmmoPivot = Pivot(Station, FVector::ZeroVector);
            MeshPart(AmmoMesh, nullptr, FTransform::Identity, AmmoPivot);
            MortarBaseplateParts.Add(BasePivot);
            MortarBipodParts.Add(BipodPivot);
            MortarTubeParts.Add(TubePivot);
            MortarAmmoBoxParts.Add(AmmoPivot);
        }
        else
        {
            MeshPart(Environment->GetInfantryMesh("LightMortar"), nullptr, FTransform::Identity, Station);
        }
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

double ARiverfrontUnit::GetMortarTransitionRemainingSec() const
{
    if (MortarDeployState == EMortarDeployState::Deploying)
    {
        return FMath::Max(0.0, (1.0 - MortarDeployProgress) * RiverfrontMortarDeployDuration);
    }
    if (MortarDeployState == EMortarDeployState::Undeploying)
    {
        return FMath::Max(0.0, MortarDeployProgress * RiverfrontMortarUndeployDuration);
    }
    return 0.0;
}

bool ARiverfrontUnit::ToggleMortarDeploy(double Now, FString& OutNotice)
{
    if (!IsMortar() || !IsAlive())
    {
        return false;
    }
    if (MortarDeployState == EMortarDeployState::Deployed || MortarDeployState == EMortarDeployState::Deploying)
    {
        MortarDeployState = EMortarDeployState::Undeploying;
        StopMoving();
        OutNotice = FString::Printf(TEXT("%s undeploying mortars for transport (%.0fs)"),
            *Callsign, GetMortarTransitionRemainingSec());
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_UNDEPLOY unit=%s progress=%.2f"), *Callsign, MortarDeployProgress);
        return true;
    }
    // Packed or Undeploying -> halt movement and begin 20s deployment sequence
    StopMoving();
    MortarDeployState = EMortarDeployState::Deploying;
    MortarReadyAt = Now + GetMortarTransitionRemainingSec();
    OutNotice = FString::Printf(TEXT("%s deploying mortar tubes (%.0fs)"),
        *Callsign, GetMortarTransitionRemainingSec());
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_DEPLOY unit=%s progress=%.2f"), *Callsign, MortarDeployProgress);
    return true;
}

void ARiverfrontUnit::UpdateMortarDeploy(double Now, float DeltaSeconds)
{
    if (!IsMortar() || !IsAlive())
    {
        return;
    }
    if (MortarDeployState == EMortarDeployState::Deploying)
    {
        if (IsMoving())
        {
            StopMoving();
        }
        MortarDeployProgress = FMath::Clamp(
            MortarDeployProgress + static_cast<double>(DeltaSeconds) / RiverfrontMortarDeployDuration, 0.0, 1.0);
        if (MortarDeployProgress >= 1.0)
        {
            MortarDeployProgress = 1.0;
            MortarDeployState = EMortarDeployState::Deployed;
            MortarReadyAt = Now;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_DEPLOYED unit=%s t=%.2f"), *Callsign, Now);
        }
    }
    else if (MortarDeployState == EMortarDeployState::Undeploying)
    {
        if (IsMoving())
        {
            StopMoving();
        }
        MortarDeployProgress = FMath::Clamp(
            MortarDeployProgress - static_cast<double>(DeltaSeconds) / RiverfrontMortarUndeployDuration, 0.0, 1.0);
        if (MortarDeployProgress <= 0.0)
        {
            MortarDeployProgress = 0.0;
            MortarDeployState = EMortarDeployState::Packed;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_PACKED unit=%s t=%.2f"), *Callsign, Now);
        }
    }
}

void ARiverfrontUnit::RecordMortarTubeShot(int32 TeamIndex, double Now)
{
    const int32 TubeIdx = FMath::Abs(TeamIndex) % 2;
    MortarTubeLastFiredAt[TubeIdx] = Now;
}

void ARiverfrontUnit::UpdateMortarVisual(double Now)
{
    const double P = MortarDeployProgress;
    const bool bShowBase = P >= 0.22;
    const bool bShowBipod = P >= 0.56;
    const bool bShowTube = P >= 0.88;
    const double BaseSeat = FMath::SmoothStep(0.22, 0.34, P);
    const double BipodSeat = FMath::SmoothStep(0.56, 0.68, P);
    const double TubeSeat = FMath::SmoothStep(0.88, 1.00, P);

    for (int32 Index = 0; Index < MortarStations.Num(); ++Index)
    {
        USceneComponent* Station = MortarStations[Index];
        const FVector World = Station->GetComponentLocation() / Centimeters;
        Station->SetRelativeLocation(FVector(Station->GetRelativeLocation().X, Station->GetRelativeLocation().Y,
            (Environment->SurfaceZ({World.X, World.Y}) - GetActorLocation().Z / Centimeters) * Centimeters));

        if (MortarBaseplateParts.IsValidIndex(Index) && MortarBipodParts.IsValidIndex(Index)
            && MortarTubeParts.IsValidIndex(Index) && MortarAmmoBoxParts.IsValidIndex(Index))
        {
            Station->SetVisibility(bShowBase, false);
            MortarBaseplateParts[Index]->SetVisibility(bShowBase, true);
            MortarBaseplateParts[Index]->SetRelativeLocation(FVector(0.0, 0.0, (1.0 - BaseSeat) * 28.0));
            MortarAmmoBoxParts[Index]->SetVisibility(bShowBase, true);
            MortarAmmoBoxParts[Index]->SetRelativeLocation(FVector(0.0, 0.0, (1.0 - BaseSeat) * 24.0));

            MortarBipodParts[Index]->SetVisibility(bShowBipod, true);
            MortarBipodParts[Index]->SetRelativeLocation(FVector(0.0, 0.0, (1.0 - BipodSeat) * 32.0));
            MortarBipodParts[Index]->SetRelativeRotation(FRotator((1.0 - BipodSeat) * 24.0, 0.0, 0.0));

            const double ShotAge = Now - MortarTubeLastFiredAt[FMath::Clamp(Index, 0, 1)];
            const double Recoil = (ShotAge >= 0.0 && ShotAge < 0.24)
                ? FMath::Sin((ShotAge / 0.24) * UE_DOUBLE_PI) : 0.0;
            MortarTubeParts[Index]->SetVisibility(bShowTube, true);
            MortarTubeParts[Index]->SetRelativeLocation(FVector(-6.0 * Recoil, 0.0, (1.0 - TubeSeat) * 38.0 - 9.0 * Recoil));
            MortarTubeParts[Index]->SetRelativeRotation(FRotator((1.0 - TubeSeat) * -28.0, 0.0, 0.0));
        }
        else
        {
            Station->SetVisibility(IsMortarReady(Now), true);
        }
    }
}

FVector ARiverfrontUnit::MortarLaunchPoint(int32 TeamIndex) const
{
    if (MortarStations.IsEmpty())
    {
        return GetActorLocation() + FVector(0.0, 0.0, 111.0);
    }
    return MortarStations[FMath::Abs(TeamIndex) % MortarStations.Num()]->GetComponentTransform().TransformPosition(FVector(57, 0, 111));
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

UStaticMeshComponent* ARiverfrontUnit::MeshPart(UStaticMesh* Geometry, UMaterialInterface* Material, const FTransform& Transform, USceneComponent* Parent)
{
    UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
    Mesh->SetupAttachment(Parent);
    Mesh->SetStaticMesh(Geometry);
    if (Material)
    {
        Mesh->SetMaterial(0, Material);
    }
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->bCastContactShadow = true;
    Mesh->bAffectDistanceFieldLighting = true;
    Mesh->SetRelativeTransform(Transform);
    AddInstanceComponent(Mesh);
    Mesh->RegisterComponent();
    return Mesh;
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
    if (!IsAlive())
    {
        return false;
    }
    if (IsInfantry() && Environment)
    {
        FBox2D Building;
        FVector2D WallNormal, AlongWall, WallCenter;
        double WallLen = 0.0;
        if (Environment->FindBuildingWallNear(Destination, GroundPosition, Building, WallNormal, AlongWall, WallCenter, WallLen))
        {
            const double HalfSpan = FMath::Max(0.5, WallLen * 0.5 - 1.2);
            const double AlongOffset = FMath::Clamp(FVector2D::DotProduct(Destination - WallCenter, AlongWall), -HalfSpan, HalfSpan);
            const FVector2D Snapped = WallCenter + AlongWall * AlongOffset;
            if (Environment->CanMoveTo(Snapped, 0.35f))
            {
                Destination = Snapped;
            }
        }
    }
    if (!PlanMove(Destination))
    {
        return false;
    }
    ClearAttackPostureManeuver();
    AttackTarget = nullptr;
    bAttackRouteBlocked = false;
    bHasOrderedCoverFacing = false;
    bOrderedNaturalCover = false;
    OrderedCoverFacingDir = FVector2D::ZeroVector;
    bBoundingOverwatch = false;
    bBoundTeamMoving = false;
    bRenderingAid = false;
    AidMedicIndex = INDEX_NONE;
    AidPatientIndex = INDEX_NONE;
    AidProgress = 0.0;
    bAidMedicArrived = false;
    CancelHandGrenadeOrder();
    CancelAT4Order();
    CancelSuppressiveFire();
    if (IsBlackHawk())
    {
        PendingBoardingSquad.Reset();
        bBlackHawkPendingUnload = false;
        CasevacTargetSquad.Reset();
        bCasevacReturning = false;
        CasevacLoadStartAt = -10.0;
    }
    QRFTargetSquad.Reset();
    OrderedHoldAnchor = Destination;
    bHasOrderedHoldAnchor = true;
    ++OrderRevision;
    return true;
}

bool ARiverfrontUnit::QueueMove(FVector2D Destination)
{
    if (!IsAlive())
    {
        return false;
    }
    if (!IsMoving())
    {
        return OrderPlayerMove(Destination);
    }
    QueuedWaypoints.Add(Destination);
    return true;
}

bool ARiverfrontUnit::OrderAttackMove(FVector2D Destination)
{
    if (!OrderMove(Destination))
    {
        return false;
    }
    bAttackMoveActive = true;
    AttackMoveDestination = Destination;
    return true;
}

bool ARiverfrontUnit::OrderMoveToCover(FVector2D Destination, FVector2D FacingDir, bool bNaturalCover)
{
    if (!IsAlive())
    {
        return false;
    }
    // Account for orders already in flight. When another squad is committed
    // to this face, prefer a free section of the same defensive line.
    bool bPlanned = false;
    if (Environment && IsInfantry() && !bNaturalCover && !FacingDir.IsNearlyZero())
    {
        auto IsCommitted = [&](FVector2D Center)
        {
            if (!Environment)
            {
                return false;
            }
            for (const TWeakObjectPtr<ARiverfrontUnit>& WeakOther : Environment->GetRegisteredUnits())
            {
                const ARiverfrontUnit* Other = WeakOther.Get();
                if (!Other || Other == this || Other->Side != Side || !Other->IsInfantry()
                    || !Other->IsAlive() || Other->IsEmbarked()) continue;
                if (Other->Path.IsValidIndex(Other->NextPoint))
                {
                    if (Other->bHasOrderedCoverFacing && Other->Path.Last().Equals(Center, 0.5)) return true;
                }
                else if (Other->Soldiers.ContainsByPredicate([Center](const FRiverfrontSoldierVisual& S)
                {
                    return S.CoverSlot && S.bFrontRank && S.CoverFace.Equals(Center, 0.1);
                })) return true;
            }
            return false;
        };
        FBox2D Barrier;
        FVector2D Alternate, Normal, Along;
        double Length = 0.0;
        if (IsCommitted(Destination)
            && Environment->FindAlternateCoverWallNear(Destination, FacingDir, Destination, 7.5,
                Barrier, Alternate, Normal, Along, Length)
            && FVector2D::DotProduct(Normal, FacingDir.GetSafeNormal()) < -0.9
            && FMath::Abs(FVector2D::DotProduct(Alternate - Destination, Normal)) < 2.0
            && FVector2D::Distance(Alternate, Destination) <= 8.0 && !IsCommitted(Alternate))
        {
            bPlanned = PlanMove(Alternate);
        }
    }
    if (Side == ERiverfrontSide::Allied && IsInfantry() && AttackPosture == ERiverfrontAttackPosture::Tactical)
    {
        if (!OrderBoundMove(bPlanned ? Path.Last() : Destination, false)) return false;
        bHasOrderedCoverFacing = !FacingDir.IsNearlyZero();
        OrderedCoverFacingDir = FacingDir.GetSafeNormal();
        bOrderedNaturalCover = bNaturalCover;
        return true;
    }
    if (!bPlanned && !PlanMove(Destination))
    {
        return false;
    }
    ClearAttackPostureManeuver();
    AttackTarget = nullptr;
    bAttackRouteBlocked = false;
    bBoundingOverwatch = false;
    bBoundTeamMoving = false;
    bRenderingAid = false;
    AidMedicIndex = INDEX_NONE;
    AidPatientIndex = INDEX_NONE;
    AidProgress = 0.0;
    bAidMedicArrived = false;
    CancelHandGrenadeOrder();
    CancelAT4Order();
    CancelSuppressiveFire();
    if (IsBlackHawk())
    {
        PendingBoardingSquad.Reset();
        bBlackHawkPendingUnload = false;
        CasevacTargetSquad.Reset();
        bCasevacReturning = false;
        CasevacLoadStartAt = -10.0;
    }
    QRFTargetSquad.Reset();
    bHasOrderedCoverFacing = !FacingDir.IsNearlyZero();
    OrderedCoverFacingDir = bHasOrderedCoverFacing ? FacingDir.GetSafeNormal() : FVector2D::ZeroVector;
    bOrderedNaturalCover = bNaturalCover;
    ++OrderRevision;
    return true;
}

void ARiverfrontUnit::SetCoverThreatHint(FVector2D Dir)
{
    CoverThreatHint = Dir.IsNearlyZero() ? FVector2D::ZeroVector : Dir.GetSafeNormal();
    if (!Dir.IsNearlyZero())
    {
        BoundThreat = GroundPosition + Dir;
        BoundThreatUntil = GetWorld()->GetTimeSeconds() + 10;
    }
}

bool ARiverfrontUnit::OrderPlayerMove(FVector2D Destination)
{
    // 2-man Sniper Teams and Command HQ move as cohesive teams — never split/freeze in fireteam bounding overwatch!
    if (Side == ERiverfrontSide::Allied && IsInfantry() && !IsSniperTeam() && !IsTaskForceCommander()
        && AttackPosture == ERiverfrontAttackPosture::Tactical)
        return OrderBoundMove(Destination, false);
    return OrderMove(Destination);
}

bool ARiverfrontUnit::OrderBoundMove(FVector2D Destination, bool bForced)
{
    if (!IsAlive() || !IsInfantry() || bEmbarked)
    {
        return false;
    }
    if (IsSniperTeam() || IsTaskForceCommander())
    {
        return OrderMove(Destination);
    }
    const bool bWasOnBuildingWall = IsStackedOnBuildingWall();
    const FVector2D PrevAttackPos = (AttackTarget && AttackTarget->IsAlive()) ? AttackTarget->GetGroundPosition() : FVector2D::ZeroVector;
    const bool bHadAttackTarget = (AttackTarget && AttackTarget->IsAlive());
    FVector2D PathStart = GroundPosition;
    if (bWasOnBuildingWall)
    {
        FBox2D Building;
        FVector2D WallNormal, AlongWall, WallCenter;
        double WallLen = 0.0;
        if (Environment->FindBuildingWallNear(GroundPosition, GroundPosition, Building, WallNormal, AlongWall, WallCenter, WallLen))
        {
            PathStart = GroundPosition + WallNormal * 0.45;
        }
    }
    TArray<FVector2D> Route = FindRiverfrontPath(*Environment, PathStart, Destination, 0.35f);
    if (Route.IsEmpty())
    {
        return false;
    }
    StopOrders();
    bHasOrderedCoverFacing = false;
    bOrderedNaturalCover = false;
    OrderedCoverFacingDir = FVector2D::ZeroVector;
    bPendingBuildingBoundSupport = false;
    if (bWasOnBuildingWall && bForced)
    {
        const FVector2D MoveDir = (Destination - GroundPosition).GetSafeNormal();
        bPendingBuildingBoundSupport = true;
        BuildingBoundSmokeTarget = GroundPosition + MoveDir * 11.0;
        BuildingBoundSuppressTarget = bHadAttackTarget ? PrevAttackPos : (GroundPosition + MoveDir * 34.0);
    }
    BoundRoute.Reset();
    BoundRoute.Add(GroundPosition);
    BoundRoute.Append(Route);
    BoundRouteLength = 0.0;
    for (int32 i = 1; i < BoundRoute.Num(); ++i)
    {
        BoundRouteLength += FVector2D::Distance(BoundRoute[i - 1], BoundRoute[i]);
    }
    if (BoundRouteLength < 3.0)
    {
        return OrderMove(Destination);
    }

    ClearAttackPostureManeuver();
    OrderedHoldAnchor = Destination;
    bHasOrderedHoldAnchor = true;
    BoundFinalDestination = Destination;
    TeamAnchors[0] = TeamAnchors[1] = GroundPosition;
    BoundPartner.Reset();
    BoundLeg.Reset();
    bBoundingOverwatch = true;
    bBoundTurn = true;
    bForcedBound = bForced;
    bBoundWithdrawal = GetWorld()->GetTimeSeconds() < BoundThreatUntil
        && FVector2D::DotProduct(Destination - GroundPosition, BoundThreat - GroundPosition) < 0;
    bBoundTeamMoving = bBoundWaiting = bBoundRetreat = false;
    BoundingTeam = ERiverfrontTeam::Bravo;
    BoundRouteProgress = BoundSettleUntil = 0;
    BoundTeamTarget = Destination;
    AlertUntil = GetWorld()->GetTimeSeconds() + 6.0;
    ++OrderRevision;
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_BOUND_ORDER unit=%s dest=(%.1f,%.1f) len=%.1fm"),
        *Callsign, Destination.X, Destination.Y, BoundRouteLength);
    return true;
}

FVector2D ARiverfrontUnit::SampleBoundRoute(double Distance) const
{
    if (BoundRoute.IsEmpty())
    {
        return GroundPosition;
    }
    if (Distance <= 0.0 || BoundRoute.Num() == 1)
    {
        return BoundRoute[0];
    }
    double Traversed = 0.0;
    for (int32 i = 1; i < BoundRoute.Num(); ++i)
    {
        const double Seg = FVector2D::Distance(BoundRoute[i - 1], BoundRoute[i]);
        if (Traversed + Seg >= Distance && Seg > UE_SMALL_NUMBER)
        {
            const double T = (Distance - Traversed) / Seg;
            return FMath::Lerp(BoundRoute[i - 1], BoundRoute[i], T);
        }
        Traversed += Seg;
    }
    return BoundRoute.Last();
}

FVector2D ARiverfrontUnit::SampleBoundTangent(double Distance) const
{
    if (BoundRoute.Num() < 2)
    {
        return FVector2D(1.0, 0.0);
    }
    double Traversed = 0.0;
    for (int32 i = 1; i < BoundRoute.Num(); ++i)
    {
        const FVector2D Delta = BoundRoute[i] - BoundRoute[i - 1];
        const double Seg = Delta.Size();
        if (Traversed + Seg >= Distance && Seg > UE_SMALL_NUMBER)
        {
            return Delta / Seg;
        }
        Traversed += Seg;
    }
    return (BoundRoute.Last() - BoundRoute[BoundRoute.Num() - 2]).GetSafeNormal();
}

void ARiverfrontUnit::PlanBoundLeg(FVector2D From, double Front, double Now)
{
    const bool bPaired = IsPairedBound();
    const double Scale = FMath::Clamp((BoundRouteLength - 40.0) / 120.0, 0.0, 1.0);
    const double Stride = bPaired ? FMath::Lerp(18.0, 36.0, Scale) : FMath::Lerp(14.0, 30.0, Scale);
    const double Remaining = BoundRouteLength - Front;
    // Leave enough room for a meaningful handoff or finish at the player's exact destination.
    const double FinishMargin = Stride * 0.3;
    BoundRouteProgress = BoundRouteLength;
    BoundTeamTarget = BoundFinalDestination;
    if (Remaining > Stride + FinishMargin)
    {
        BoundRouteProgress = Front + Stride;
        const FVector2D Center = SampleBoundRoute(BoundRouteProgress);
        const FVector2D Forward = SampleBoundTangent(BoundRouteProgress);
        const FVector2D Right(-Forward.Y, Forward.X);
        const double LaneSign = bPaired ? 0 : BoundingTeam == ERiverfrontTeam::Alpha ? -1 : 1;
        const FVector2D Lane = Center + Right * (LaneSign * 6.8);
        const FVector2D Threat = Now < BoundThreatUntil ? BoundThreat : Lane + Forward * 100;
        const double Extension = FMath::Min3(Stride * 0.7, 14.0, Remaining - Stride - FinishMargin);
        FVector2D Cover;
        double Offset = 0;
        if (Environment->FindBoundCover(Lane, Forward, Threat, Stride * 0.35, Extension, Cover, Offset)
            && FVector2D::Distance(Cover, SampleBoundRoute(BoundRouteProgress + Offset) + Right * (LaneSign * 6.8)) <= 5)
        {
            BoundLeg = FindRiverfrontPath(*Environment, From, Cover, 0.35f);
            if (!BoundLeg.IsEmpty())
            {
                BoundTeamTarget = Cover;
                BoundRouteProgress += Offset;
                return;
            }
        }

        // Narrow the lane around obstacles without changing the handoff distance.
        const FVector2D Narrow = Center + Right * (LaneSign * 3.8);
        BoundTeamTarget = Environment->CanMoveTo(Lane, 0.95f) ? Lane :
            Environment->CanMoveTo(Narrow, 0.95f) ? Narrow : Center;
    }
    BoundLeg = FindRiverfrontPath(*Environment, From, BoundTeamTarget, 0.35f);
    if (BoundLeg.IsEmpty())
    {
        BoundTeamTarget = SampleBoundRoute(BoundRouteProgress);
        BoundLeg = FindRiverfrontPath(*Environment, From, BoundTeamTarget, 0.35f);
    }
}

void ARiverfrontUnit::PairBoundWith(ARiverfrontUnit& Partner)
{
    if (!IsBounding() || !Partner.IsBounding() || &Partner == this) return;
    BoundPartner = &Partner;
    Partner.BoundPartner = this;
    Partner.bBoundTurn = false;
    bBoundWithdrawal |= Partner.bBoundWithdrawal;
    Partner.bBoundWithdrawal = bBoundWithdrawal;
}

const TCHAR* ARiverfrontUnit::BoundRole(ERiverfrontTeam Team, double Now) const
{
    if (bBoundTurn && (IsPairedBound() || Team == BoundingTeam))
    {
        if (bBoundWaiting) return TEXT("WAITING FOR SUPPORT");
        if (bBoundTeamMoving) return bBoundRetreat ? TEXT("FALLING BACK") : bBoundWithdrawal ? TEXT("WITHDRAWING") : TEXT("MOVING");
    }
    if (IsPinned(Now)) return TEXT("PINNED");
    return IsSuppressingFire(Now) || (ShotTime() >= 0 && Now - ShotTime() < 1.8) ? TEXT("SUPPRESSING") : TEXT("OVERWATCH");
}

void ARiverfrontUnit::TickBoundingOverwatch(double Now, float DeltaSeconds)
{
    AlertUntil = Now + 1.5;
    ARiverfrontUnit* Partner = BoundPartner.Get();
    if (!BoundPartner.IsExplicitlyNull() && (!Partner || Partner->IsWiped() || Partner->IsEmbarked()
        || !Partner->IsBounding() || Partner->BoundPartner.Get() != this))
    {
        // A detached squad can finish its original order using its own teams.
        auto Remaining = MoveTemp(QueuedWaypoints);
        if (!OrderBoundMove(BoundFinalDestination, bForcedBound)) StopMoving();
        QueuedWaypoints = MoveTemp(Remaining);
        return;
    }
    if (!bBoundTurn || Now < BoundSettleUntil) return;
    if (!Partner && BoundLeg.IsEmpty())
    {
        bool bAlpha = false, bBravo = false;
        for (int32 i = 0; i < Soldiers.Num(); ++i)
        {
            const auto& S = Soldiers[i];
            if (S.IsDown() || S.bEvacuated || S.bCapturedByEnemy) continue;
            if (GetSoldierSpec(i).Team == ERiverfrontTeam::Alpha) bAlpha = true;
            else bBravo = true;
        }
        if (!bAlpha || !bBravo)
        {
            if (!OrderMove(BoundFinalDestination)) StopMoving();
            return;
        }
    }

    const int32 Active = BoundingTeam == ERiverfrontTeam::Alpha ? 0 : 1;
    FVector2D& From = TeamAnchors[Active];
    const FVector2D Support = Partner ? Partner->GroundPosition : TeamAnchors[1 - Active];
    if (BoundLeg.IsEmpty())
    {
        const double Front = Partner ? FMath::Max(BoundRouteProgress, Partner->BoundRouteProgress) : BoundRouteProgress;
        PlanBoundLeg(From, Front, Now);
        if (BoundLeg.IsEmpty()) { StopMoving(); return; }
        BoundLegPoint = 0;
        if (Environment->IsVisibilityQA())
        {
            UE_LOG(LogTemp, Display, TEXT("BOUND_LEG %s mover=%s progress=%.1f withdrawal=%d goal=(%.1f,%.1f)"), *Callsign,
                Partner ? TEXT("SQUAD") : Active ? TEXT("BRAVO") : TEXT("ALPHA"), BoundRouteProgress, bBoundWithdrawal,
                BoundTeamTarget.X, BoundTeamTarget.Y);
        }
    }

    const bool bLostSupport = Partner && Partner->IsPinned(Now);
    const bool bUnderFire = IsSuppressed(Now) || SuppressionPressure >= 0.4f;
    bool bDash = false;
    if (!bBoundWithdrawal && !bBoundRetreat && (bUnderFire || bLostSupport))
    {
        bDash = Now < BoundThreatUntil && BoundLegPoint == BoundLeg.Num() - 1
            && FVector2D::Distance(From, BoundTeamTarget) <= 5.0
            && Environment->IsInDirectionalCover(BoundTeamTarget, BoundThreat);
        if (bDash && Environment->IsVisibilityQA())
        {
            UE_LOG(LogTemp, Display, TEXT("BOUND_DASH %s"), *Callsign);
        }
        const bool bCritical = SuppressionPressure >= 0.9f || (IsPinned(Now) && (Morale < 0.55f || bLostSupport));
        if (!bDash && bCritical && FVector2D::Distance(From, Support) > 5.0)
        {
            const FVector2D Rally = Support + (From - Support).GetSafeNormal() * 3;
            auto Escape = FindRiverfrontPath(*Environment, From, Rally, 0.35f);
            if (!Escape.IsEmpty())
            {
                BoundLeg = MoveTemp(Escape);
                BoundLegPoint = 0;
                BoundTeamTarget = Rally;
                bBoundRetreat = true;
            }
        }
        if (!bDash && !bBoundRetreat && (bUnderFire || Morale < 0.7f || !bBoundTeamMoving || FVector2D::Distance(From, Support) > 12))
        {
            if (!bBoundWaiting) UE_LOG(LogTemp, Display, TEXT("BOUND_WAIT %s"), *Callsign);
            bBoundWaiting = true;
            bBoundTeamMoving = false;
            return;
        }
    }
    bBoundWaiting = false;
    bBoundTeamMoving = true;
    const FVector2D Delta = BoundLeg[BoundLegPoint] - From;
    int32 LimpCount = 0;
    for (int32 i = 0; i < Soldiers.Num(); ++i)
        if (Soldiers[i].IsLimping() && (Partner || GetSoldierSpec(i).Team == BoundingTeam)) ++LimpCount;
    const double Speed = (bDash ? 5.2 : 4.5) * (0.7 + 0.3 * Morale) * Environment->GetMovementSpeedMultiplier(From)
        * FMath::Max(0.72, 1.0 - 0.14 * LimpCount);
    const double Step = FMath::Max(0.1, Speed) * DeltaSeconds;
    const bool bReached = Delta.SizeSquared() <= FMath::Square(Step);
    From += bReached ? Delta : Delta.GetSafeNormal() * Step;
    if (Partner) TeamAnchors[1 - Active] = From;
    GroundPosition = (TeamAnchors[0] + TeamAnchors[1]) * 0.5;
    SetActorLocation(FVector(GroundPosition.X, GroundPosition.Y, Environment->SurfaceZ(GroundPosition)) * Centimeters);
    if (CoverThreatHint.IsNearlyZero() && !Delta.IsNearlyZero()) AimYaw = FVector(Delta.X, Delta.Y, 0).Rotation().Yaw;
    if (!bReached || ++BoundLegPoint < BoundLeg.Num()) return;

    BoundLeg.Reset();
    bBoundTeamMoving = false;
    const bool bDone = From.Equals(BoundFinalDestination, 0.1);
    const bool bOtherDone = Partner ? Partner->GroundPosition.Equals(Partner->BoundFinalDestination, 0.1)
        : Support.Equals(BoundFinalDestination, 0.1);
    if (bBoundRetreat || (bDone && bOtherDone))
    {
        UE_LOG(LogTemp, Display, TEXT("BOUND_END %s paired=%d retreat=%d"), *Callsign, Partner != nullptr, bBoundRetreat);
        bBoundingOverwatch = false;
        BoundPartner.Reset();
        if (Partner)
        {
            Partner->bBoundingOverwatch = false;
            Partner->BoundPartner.Reset();
        }
        if (bBoundRetreat)
        {
            QueuedWaypoints.Reset();
            if (Partner) Partner->QueuedWaypoints.Reset();
        }
        return;
    }
    ARiverfrontUnit* Next = this;
    if (!bOtherDone)
    {
        if (Partner)
        {
            bBoundTurn = false;
            Partner->bBoundTurn = true;
            Next = Partner;
        }
        else BoundingTeam = GetCoveringTeam();
    }
    Next->BoundSettleUntil = Now + 0.65;
}

FVector ARiverfrontUnit::TeamMarkerPosition(ERiverfrontTeam Team) const
{
    const FVector2D Anchor = GetEffectiveTeamAnchor(Team);
    const double Z = Environment ? Environment->SurfaceZ(Anchor) : 2.25;
    return FVector(Anchor.X, Anchor.Y, Z + 2.15) * Centimeters;
}

void ARiverfrontUnit::RecordShot(double Now)
{
    if (!IsRecentlyFiring(Now))
    {
        const double Offset = FMath::FRandRange(1.0, 4.0);
        SignatureUntil = Now + 10 + (FMath::RandBool() ? Offset : -Offset);
    }
    else SignatureUntil += Now - LastCombatShotAt;
    LastCombatShotAt = Now;
    AmbushAt = TNumericLimits<double>::Max();
}

void ARiverfrontUnit::ForgetUnseenTarget(ARiverfrontUnit* Target, bool bSeen)
{
    if (bSeen || IsMortar()) return;
    if (AttackTarget == Target) AttackTarget = nullptr;
    if (AutoEngagementTarget.Get() == Target) AutoEngagementTarget.Reset();
    if (SuppressTargetUnit.Get() == Target) SuppressTargetUnit.Reset();
    if (FlankTargetUnit.Get() == Target) FlankTargetUnit.Reset();
    if (PendingAT4TargetUnit.Get() == Target || AT4TargetUnit.Get() == Target) CancelAT4Order();
}

double ARiverfrontUnit::Signature(double Now, bool bProtected) const
{
    double Result = RiverfrontPostureRules(AttackPosture).Signature;
    if (IsAdvancing()) Result *= AttackPosture == ERiverfrontAttackPosture::Stealth ? 1.12 : 1.55;
    if (bProtected && IsAmbushing(Now)) Result *= 0.65;
    if (!IsMoving()) Result *= 0.8 + 0.2 * Morale;
    return Result * (1 - 0.45 * SuppressionPressure);
}

void ARiverfrontUnit::CycleDiscipline()
{
    Discipline = static_cast<ERiverfrontDiscipline>((static_cast<int>(Discipline) + 1) % 6);
}

const TCHAR* ARiverfrontUnit::DisciplineLabel() const
{
    static const TCHAR* Names[] = {TEXT("Free"), TEXT("Return"), TEXT("Hold"), TEXT("30m"), TEXT("75m"), TEXT("150m")};
    return Names[static_cast<int>(Discipline)];
}

bool ARiverfrontUnit::AllowsFire(double Now, double Metres) const
{
    if (!IsInfantry()) return true;
    if (Now < ReactAt) return false;
    if (Now < ReturnUntil || Discipline == ERiverfrontDiscipline::Free) return true;
    if (Discipline == ERiverfrontDiscipline::Return || Discipline == ERiverfrontDiscipline::Hold) return false;
    if (IsSniperTeam())
    {
        return Metres <= (Discipline == ERiverfrontDiscipline::Close ? 120 : Discipline == ERiverfrontDiscipline::Medium ? 250 : 450);
    }
    return Metres <= (Discipline == ERiverfrontDiscipline::Close ? 30 : Discipline == ERiverfrontDiscipline::Medium ? 75 : 150);
}

const TCHAR* ARiverfrontUnit::AttackPostureLabel(ERiverfrontAttackPosture Posture)
{
    switch (Posture)
    {
    case ERiverfrontAttackPosture::Defensive: return TEXT("DEFENSIVE");
    case ERiverfrontAttackPosture::Tactical: return TEXT("TACTICAL");
    case ERiverfrontAttackPosture::Stealth: return TEXT("STEALTH");
    case ERiverfrontAttackPosture::Aggressive: return TEXT("AGGRESSIVE");
    default: return TEXT("DEFENSIVE");
    }
}

void ARiverfrontUnit::ClearAttackPostureManeuver()
{
    bFlankTeamSplit = false;
    FlankPhase = ERiverfrontFlankPhase::None;
    FlankRoute.Reset();
    FlankRouteIndex = 0;
    bFlankHasSmokeCover = false;
    FlankMoveBoostUntil = 0.0;
    FlankBurstUntil = 0.0;
    FlankBurstNextVolleyAt = 0.0;
    FlankTargetUnit.Reset();
    for (FRiverfrontSoldierVisual& S : Soldiers)
    {
        S.bHasAngleSlot = false;
        S.AngleSlotElevM = 0.0;
        S.AngleSlotLockUntil = 0.0;
        S.bSlotSettled = false;
        S.SlotStuckSec = 0.0;
        // NEVER zero CurrentElevM or force ClimbPhase=None while physically on/above a wreck hull!
        // Let UpdateSoldiers execute StepToDismount -> ClimbingDown cleanly off the rear edge.
        if (S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ApproachMount)
        {
            S.ClimbPhase = FRiverfrontSoldierVisual::EClimbPhase::None;
        }
    }
    if (!bBoundingOverwatch)
    {
        TeamAnchors[0] = GroundPosition;
        TeamAnchors[1] = GroundPosition;
    }
}

void ARiverfrontUnit::SetAttackPosture(ERiverfrontAttackPosture NewPosture, double Now)
{
    if (AttackPosture == NewPosture)
    {
        NextPostureEvalAt = FMath::Min(NextPostureEvalAt, Now);
        return;
    }
    if (bBoundingOverwatch && !bForcedBound && NewPosture != ERiverfrontAttackPosture::Tactical)
    {
        const FVector2D Goal = BoundFinalDestination;
        if (!OrderMove(Goal)) StopMoving();
    }
    AttackPosture = NewPosture;
    Discipline = RiverfrontPostureRules(NewPosture).Discipline;
    AmbushAt = TNumericLimits<double>::Max();
    NextPostureEvalAt = Now;
    // Posture is independent from Action lifecycle: changing Defensive <-> Tactical NEVER cancels Fire & Maneuver or collapses a split flank!
    if (NewPosture == ERiverfrontAttackPosture::Defensive || NewPosture == ERiverfrontAttackPosture::Stealth)
    {
        for (FRiverfrontSoldierVisual& S : Soldiers)
        {
            S.bHasAngleSlot = false;
            S.AngleSlotElevM = 0.0;
            S.AngleSlotLockUntil = 0.0;
            S.bSlotSettled = false;
            S.SlotStuckSec = 0.0;
            if (S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ApproachMount)
            {
                S.ClimbPhase = FRiverfrontSoldierVisual::EClimbPhase::None;
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_POSTURE_SET unit=%s posture=%s"), *Callsign, AttackPostureLabel(NewPosture));
}

bool ARiverfrontUnit::OrderFireAndManeuver(double Now, ARiverfrontUnit* PreferredThreat, FString& OutReason)
{
    if (!IsAlive() || !IsInfantry() || Side != ERiverfrontSide::Allied || bEmbarked || !Environment)
    {
        OutReason = TEXT("Select a living US infantry squad");
        return false;
    }
    if (IsFireAndManeuverActive())
    {
        CancelFireAndManeuver();
        OutReason = TEXT("Fire and Maneuver cancelled");
        return false;
    }
    if (bBoundingOverwatch)
    {
        OutReason = TEXT("Squad is currently bounding");
        return false;
    }
    if (!IsMoving() && QueuedWaypoints.IsEmpty() && PendingArrivalPosture.IsSet() && !bRenderingAid && !bDiggingFoxhole)
    {
        const ERiverfrontAttackPosture TargetPosture = *PendingArrivalPosture;
        PendingArrivalPosture.Reset();
        SetAttackPosture(TargetPosture, Now);
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_ARRIVAL_POSTURE unit=%s posture=%s"),
            *Callsign, AttackPostureLabel(TargetPosture));
    }
    if (bDiggingFoxhole)
    {
        OutReason = TEXT("Squad is digging a foxhole");
        return false;
    }
    if (bCasualtyPerimeterActive && CommanderIntent == ERiverfrontCommanderIntent::Extract)
    {
        OutReason = TEXT("Squad is extracting casualties");
        return false;
    }
    if (Now < FireAndManeuverCooldownUntil)
    {
        OutReason = FString::Printf(TEXT("Fire and Maneuver resetting (%.0fs)"), FMath::CeilToDouble(FireAndManeuverCooldownUntil - Now));
        return false;
    }
    int32 BravoLiving = 0;
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        if (!Soldiers[i].IsDown() && !Soldiers[i].bEvacuated && !Soldiers[i].bCapturedByEnemy
            && !(bRenderingAid && i == AidMedicIndex)
            && GetSoldierSpec(i).Team == ERiverfrontTeam::Bravo)
        {
            ++BravoLiving;
        }
    }
    if (BravoLiving <= 0)
    {
        OutReason = TEXT("Bravo element is down — cannot flank");
        return false;
    }
    ARiverfrontUnit* ThreatUnit = (PreferredThreat && PreferredThreat->IsAlive() && !PreferredThreat->IsEmbarked())
        ? PreferredThreat : GetEffectiveEngagementTarget();
    if (!ThreatUnit || !ThreatUnit->IsAlive() || ThreatUnit->IsEmbarked())
    {
        OutReason = TEXT("No active enemy target to flank");
        return false;
    }

    const FVector2D AlphaStart = GetEffectiveTeamAnchor(ERiverfrontTeam::Alpha);
    const FVector2D BravoStart = GetEffectiveTeamAnchor(ERiverfrontTeam::Bravo);
    FVector2D GoalPos, GoalFace, SmokePt;
    bool bNeedsSmoke = false;
    if (!Environment->FindFlankCoverPosition(AlphaStart, ThreatUnit->GetGroundPosition(),
            GoalPos, GoalFace, SmokePt, bNeedsSmoke))
    {
        OutReason = TEXT("No viable flanking cover in range");
        return false;
    }

    bFlankTeamSplit = true;
    TeamAnchors[0] = AlphaStart;
    TeamAnchors[1] = BravoStart;
    FlankGoalPos = GoalPos;
    FlankGoalFacing = GoalFace;
    FlankSmokeTarget = SmokePt;
    FlankTargetUnit = ThreatUnit;
    FlankBurstUntil = 0.0;
    FlankBurstNextVolleyAt = 0.0;

    // Mandatory Alpha base-of-fire suppression (regardless of smoke availability!)
    FString UnusedReason;
    if (!OrderSuppressiveFire(ThreatUnit->GetGroundPosition(), ThreatUnit, Now, UnusedReason))
    {
        bSuppressingFire = true;
        SuppressTargetGround = ThreatUnit->GetGroundPosition();
        SuppressTargetUnit = ThreatUnit;
        SuppressPattern = {};
        bAutoReportFire = false;
        SuppressContact = ThreatUnit;
        SuppressUntil = Now + 6.5;
        SuppressReloadUntil = SuppressUntil + 1.8;
        SuppressNextTickAt = Now;
        AlertUntil = FMath::Max(AlertUntil, SuppressUntil + 1.5);
    }

    // Optional finite M18 smoke screen between squad and flank cover
    bFlankHasSmokeCover = !bNeedsSmoke;
    if (bNeedsSmoke && SmokeGrenadeCount > 0 && CanThrowSmokeGrenadeNow(Now))
    {
        if (OrderThrowSmokeGrenade(SmokePt, Now, UnusedReason))
        {
            bFlankHasSmokeCover = true;
            FlankPhase = ERiverfrontFlankPhase::SmokeWait;
            FlankDashStartAt = Now + 2.35;
        }
        else
        {
            FlankPhase = ERiverfrontFlankPhase::SmokeWait;
            FlankDashStartAt = Now + 0.55;
        }
    }
    else
    {
        FlankPhase = ERiverfrontFlankPhase::SmokeWait;
        FlankDashStartAt = Now + 0.55;
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FLANK_START unit=%s target=%s goal=(%.1f,%.1f) smoke=%d smoke_left=%d posture=%s"),
        *Callsign, *ThreatUnit->GetCallsign(), GoalPos.X, GoalPos.Y, bFlankHasSmokeCover ? 1 : 0, SmokeGrenadeCount, AttackPostureLabel(AttackPosture));
    OutReason = FString::Printf(TEXT("%s: Fire & Maneuver — Alpha suppressing, Bravo flanking!"), *Callsign);
    return true;
}

void ARiverfrontUnit::CancelFireAndManeuver()
{
    if (!IsFireAndManeuverActive())
    {
        return;
    }
    const bool bIncompleteCrossing = (FlankPhase == ERiverfrontFlankPhase::SmokeWait || FlankPhase == ERiverfrontFlankPhase::Crossing);
    FlankPhase = ERiverfrontFlankPhase::None;
    FlankBurstUntil = 0.0;
    FlankBurstNextVolleyAt = 0.0;
    FlankRoute.Reset();
    FlankRouteIndex = 0;
    bFlankHasSmokeCover = false;
    bSuppressingFire = false;
    if (bIncompleteCrossing)
    {
        bFlankTeamSplit = false;
        TeamAnchors[0] = GroundPosition;
        TeamAnchors[1] = GroundPosition;
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FLANK_CANCELLED unit=%s split=%d"), *Callsign, bFlankTeamSplit ? 1 : 0);
}

bool ARiverfrontUnit::AdvanceFlankBurst(double Now, ARiverfrontUnit*& OutTarget)
{
    OutTarget = nullptr;
    if (!IsFlankBurstActive(Now) || Now < FlankBurstNextVolleyAt)
    {
        return false;
    }
    ARiverfrontUnit* Target = FlankTargetUnit.Get();
    if (!Target || !Target->IsAlive() || Target->IsEmbarked())
    {
        Target = GetEffectiveEngagementTarget();
    }
    if (!Target || !Target->IsAlive() || Target->IsEmbarked())
    {
        return false;
    }
    OutTarget = Target;
    FlankBurstNextVolleyAt = Now + 0.68;
    return true;
}

bool ARiverfrontUnit::HasElevatedShooter() const
{
    for (const FRiverfrontSoldierVisual& S : Soldiers)
    {
        if (!S.IsDown() && !S.bEvacuated && !S.bCapturedByEnemy && (S.bOnElevatedWreck || S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::Perched))
        {
            return true;
        }
    }
    return false;
}

bool ARiverfrontUnit::GetClimbingProgress(int32& OutPhase, double& OutProgress) const
{
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    for (const FRiverfrontSoldierVisual& S : Soldiers)
    {
        if (S.IsDown() || S.bEvacuated || S.bCapturedByEnemy)
        {
            continue;
        }
        if (S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ClimbingUp)
        {
            OutPhase = static_cast<int32>(S.ClimbPhase);
            OutProgress = FMath::Clamp((Now - S.ClimbStartedAt) / 1.15, 0.0, 1.0);
            return true;
        }
        if (S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ClimbingDown)
        {
            OutPhase = static_cast<int32>(S.ClimbPhase);
            OutProgress = FMath::Clamp((Now - S.ClimbStartedAt) / 0.85, 0.0, 1.0);
            return true;
        }
        if (S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::Perched)
        {
            OutPhase = static_cast<int32>(S.ClimbPhase);
            OutProgress = 1.0;
            return true;
        }
    }
    OutPhase = 0;
    OutProgress = 0.0;
    return false;
}

void ARiverfrontUnit::LogPostureAudit(const TCHAR* StageLabel, FVector2D CoverCenter, FVector2D ToThreat,
    int32& OutPerchZOk, int32& OutNoFrontOk, int32& OutNoTreadmillOk) const
{
    OutPerchZOk = 1;
    OutNoFrontOk = 1;
    OutNoTreadmillOk = 1;
    const FVector2D Fwd = ToThreat.GetSafeNormal();
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        const FRiverfrontSoldierVisual& S = Soldiers[i];
        if (S.IsDown() || S.bEvacuated || S.bCapturedByEnemy || !S.Root)
        {
            continue;
        }
        const FVector RootW = S.Root->GetComponentLocation() / 100.0;
        const FVector2D PosXY(RootW.X, RootW.Y);
        const double FrontDot = FVector2D::DotProduct(PosXY - CoverCenter, Fwd);
        const bool bPerched = (S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::Perched);
        const double DeckErr = bPerched ? FMath::Abs(RootW.Z - S.ClimbDeckWorldZ) : 0.0;
        const bool bZOk = !bPerched || (DeckErr <= 0.05);
        // Strict zero-front-exposure check: NO soldier may sit ahead of the cover mid-line (frontDot > -0.35) unless Bravo is executing FlankAssault!
        const bool bFrontOk = (FrontDot <= -0.35) || bFlankTeamSplit;
        const bool bTreadmillOk = !(S.ActiveGaitBlend >= 0.08 && S.NetSpeedMps < 0.22);
        if (!bZOk) OutPerchZOk = 0;
        if (!bFrontOk) OutNoFrontOk = 0;
        if (!bTreadmillOk) OutNoTreadmillOk = 0;
        UE_LOG(LogTemp, Display,
            TEXT("RIVERFRONT_POSTURE_AUDIT stage=%s idx=%d climb=%d pos=(%.2f,%.2f) rootZ=%.2f deckZ=%.2f elev=%.2f netSpd=%.2f gait=%.2f settled=%d frontDot=%.2f zOk=%d frontOk=%d tmOk=%d"),
            StageLabel, i, static_cast<int32>(S.ClimbPhase), PosXY.X, PosXY.Y, RootW.Z,
            S.ClimbDeckWorldZ, S.CurrentElevM, S.NetSpeedMps, S.ActiveGaitBlend,
            S.bSlotSettled ? 1 : 0, FrontDot, bZOk ? 1 : 0, bFrontOk ? 1 : 0, bTreadmillOk ? 1 : 0);
    }
    UE_LOG(LogTemp, Display,
        TEXT("RIVERFRONT_POSTURE_SUMMARY stage=%s PERCH_Z_OK=%d NO_FRONT_EXPOSED_OK=%d NO_TREADMILL_OK=%d"),
        StageLabel, OutPerchZOk, OutNoFrontOk, OutNoTreadmillOk);
}

int32 ARiverfrontUnit::CountAngleSeekingSoldiers() const
{
    int32 Count = 0;
    for (const FRiverfrontSoldierVisual& S : Soldiers)
    {
        if (!S.IsDown() && !S.bEvacuated && !S.bCapturedByEnemy && S.bHasAngleSlot)
        {
            ++Count;
        }
    }
    return Count;
}

FVector2D ARiverfrontUnit::GetEffectiveTeamAnchor(ERiverfrontTeam Team) const
{
    if (bBoundingOverwatch || bFlankTeamSplit)
    {
        return TeamAnchors[Team == ERiverfrontTeam::Alpha ? 0 : 1];
    }
    return GroundPosition;
}

bool ARiverfrontUnit::IsTeamCurrentlyMoving(ERiverfrontTeam Team) const
{
    if (bBoundingOverwatch)
    {
        return IsTeamMoving(Team);
    }
    if (bFlankTeamSplit)
    {
        return FlankPhase == ERiverfrontFlankPhase::Crossing && Team == ERiverfrontTeam::Bravo;
    }
    return NextPoint < Path.Num();
}

void ARiverfrontUnit::UpdateAttackPosture(double Now, float DeltaSeconds, ARiverfrontUnit* ThreatUnit)
{
    if (IsGarrisoned()) return;
    if (!IsAlive() || !IsInfantry() || Side != ERiverfrontSide::Allied || bEmbarked || !Environment)
    {
        return;
    }
    // Sniper teams hold tight 2-man hides and NEVER scatter into infantry SeekAngles / wreck-climb / flanking splits.
    if (IsSniperTeam())
    {
        for (FRiverfrontSoldierVisual& S : Soldiers)
        {
            S.bHasAngleSlot = false;
            S.AngleSlotElevM = 0.0;
            if (S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ApproachMount)
            {
                S.ClimbPhase = FRiverfrontSoldierVisual::EClimbPhase::None;
            }
        }
        return;
    }
    if (bBoundingOverwatch || bDiggingFoxhole || (bCasualtyPerimeterActive && CommanderIntent == ERiverfrontCommanderIntent::Extract))
    {
        return;
    }
    if (NextPoint < Path.Num())
    {
        return;
    }

    // Elevated perches dismount after contact ends. Ground positions belong to the hold order.
    const bool bHasLiveThreat = ThreatUnit && ThreatUnit->IsAlive() && !ThreatUnit->IsEmbarked();
    if (bHasLiveThreat)
    {
        LastThreatSeenAt = Now;
    }

    // Mode 1: Defensive Posture (release local tactical angles cleanly when NOT executing Fire & Maneuver)
    auto ReleaseLocalAngles = [&]()
    {
        for (FRiverfrontSoldierVisual& S : Soldiers)
        {
            if (S.bHasAngleSlot || S.AngleSlotElevM > 0.0)
            {
                S.bHasAngleSlot = false;
                S.AngleSlotElevM = 0.0;
                S.bSlotSettled = false;
                S.SlotStuckSec = 0.0;
            }
            if (S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ApproachMount)
            {
                S.ClimbPhase = FRiverfrontSoldierVisual::EClimbPhase::None;
            }
        }
    };

    // Lifecycle check: if the maneuvering Bravo element is wiped out, end Fire and Maneuver cleanly!
    int32 BravoLiving = 0;
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        if (!Soldiers[i].IsDown() && !Soldiers[i].bEvacuated && !Soldiers[i].bCapturedByEnemy
            && GetSoldierSpec(i).Team == ERiverfrontTeam::Bravo)
        {
            ++BravoLiving;
        }
    }
    if (IsFireAndManeuverActive() && BravoLiving <= 0)
    {
        FlankPhase = ERiverfrontFlankPhase::None;
        bFlankTeamSplit = false;
        FlankBurstUntil = 0.0;
        bSuppressingFire = false;
        TeamAnchors[0] = GroundPosition;
        TeamAnchors[1] = GroundPosition;
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FLANK_ENDED unit=%s reason=bravo_down"), *Callsign);
    }

    // Assign soldiers to local tactical angles (elevated wreck deck, side edges, adjacent trees)
    auto RunSeekAngles = [&](bool bAllowOnlyAlpha)
    {
        if (!bHasLiveThreat)
        {
            if (Now - LastThreatSeenAt > 4.0)
            {
                for (FRiverfrontSoldierVisual& S : Soldiers)
                {
                    if (!S.bHasAngleSlot || S.AngleSlotElevM <= 0.05) continue;
                    S.bHasAngleSlot = false;
                    S.AngleSlotElevM = 0.0;
                    if (S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ApproachMount)
                    {
                        S.ClimbPhase = FRiverfrontSoldierVisual::EClimbPhase::None;
                    }
                }
            }
            return;
        }
        if (Now < NextPostureEvalAt)
        {
            return;
        }
        NextPostureEvalAt = Now + 1.8;

        const FVector2D AnchorPos = bAllowOnlyAlpha ? GetEffectiveTeamAnchor(ERiverfrontTeam::Alpha) : GroundPosition;
        const FVector2D ThreatPos = ThreatUnit->GetGroundPosition();
        TArray<FVector2D> Occupied;
        TArray<int32> CandidatesToMove;
        int32 ActiveElevCount = 0;
        int32 ActiveAngleCount = 0;
        const bool bSpread = !bAllowOnlyAlpha;
        if (bSpread && (IsPinned(Now) || !Constraints.bAllowLocalFlank || Constraints.LeashRadiusM < 5.0)) return;
        const bool bAggressive = AttackPosture == ERiverfrontAttackPosture::Aggressive;
        const int32 Limit = bSpread ? Soldiers.Num() : 5;
        const double BaseRadius = bSpread ? (bAggressive ? 30.0 : 25.0) : 13.5;
        const double Radius = bSpread ? FMath::Clamp(Constraints.LeashRadiusM, 6.0, BaseRadius) : BaseRadius;
        int32 Movers = 0;

        for (int32 i = 0; i < Soldiers.Num(); ++i)
        {
            FRiverfrontSoldierVisual& S = Soldiers[i];
            if (S.IsDown() || S.bEvacuated || S.bCapturedByEnemy || S.bInMelee || (bRenderingAid && i == AidMedicIndex))
            {
                continue;
            }
            const FRiverfrontSoldierSpec& Spec = GetSoldierSpec(i);
            if (bAllowOnlyAlpha && Spec.Team != ERiverfrontTeam::Alpha)
            {
                continue;
            }
            const FVector2D Position = GetSoldierWorldPos2D(i);
            const bool bElevated = S.AngleSlotElevM > 0.05 || S.ClimbPhase != FRiverfrontSoldierVisual::EClimbPhase::None;
            if (S.bHasAngleSlot)
            {
                Occupied.Add(S.AngleSlotWorld);
                const bool bEnRoute = FVector2D::DistSquared(Position, S.AngleSlotWorld) > FMath::Square(1.25);
                if (bEnRoute) ++Movers;
                if (bElevated) ++ActiveElevCount;
                // Hold a settled angle slot whenever the soldier already has a clear shot (zero needless musical chairs!).
                if (!bSpread || bElevated || bEnRoute || Now < S.AngleSlotLockUntil
                    || CanSoldierFireAt(i, *ThreatUnit))
                {
                    ++ActiveAngleCount;
                    continue;
                }
                CandidatesToMove.Add(i);
                continue;
            }
            if (Now < S.AngleSlotLockUntil)
            {
                Occupied.Add(Position);
                continue;
            }

            const bool bRear = S.CoverSlot.IsSet() && !S.bFrontRank;
            const bool bClearHere = CanSoldierFireAt(i, *ThreatUnit);
            const bool bInCoverHere = Environment->IsInDirectionalCover(Position, ThreatPos);
            // If already clear and in cover, stay planted and shoot! Only move blocked, rear-rank, or exposed open soldiers.
            const bool bNeedsAngle = bSpread ? (bRear || !bInCoverHere) : !S.bFrontRank;
            const bool bMove = !bClearHere || bNeedsAngle;
            if (bMove)
            {
                CandidatesToMove.Add(i);
            }
            if (bSpread || !bMove) Occupied.Add(Position);
        }

        const int32 Budget = bSpread ? (bAggressive ? 3 : 2) - Movers : Limit;
        if (Budget <= 0 || CandidatesToMove.IsEmpty() || ActiveAngleCount >= Limit)
        {
            return;
        }

        // Prioritize SAW / Riflemen / Grenadiers who are blocked or stuck in rear prone rank
        CandidatesToMove.Sort([&](int32 A, int32 B)
        {
            const bool ABlocked = !CanSoldierFireAt(A, *ThreatUnit);
            const bool BBlocked = !CanSoldierFireAt(B, *ThreatUnit);
            if (ABlocked != BBlocked) return ABlocked;
            const bool ARear = Soldiers[A].CoverSlot.IsSet() && !Soldiers[A].bFrontRank;
            const bool BRear = Soldiers[B].CoverSlot.IsSet() && !Soldiers[B].bFrontRank;
            if (ARear != BRear) return ARear;
            const auto WA = GetSoldierSpec(A).Weapon;
            const auto WB = GetSoldierSpec(B).Weapon;
            const bool ASaw = (WA == ERiverfrontSquadWeapon::M249SAW);
            const bool BSaw = (WB == ERiverfrontSquadWeapon::M249SAW);
            if (ASaw != BSaw) return ASaw;
            return A < B;
        });

        TArray<FRiverfrontAngleCandidate> Slots;
        Environment->FindLocalAnglePositions(AnchorPos, ThreatPos, Occupied, Slots, Radius);
        if (bSpread)
        {
            Slots.RemoveAll([&](const FRiverfrontAngleCandidate& Slot)
            {
                return !Slot.bElevatedWreck && !Environment->IsInDirectionalCover(Slot.Position, ThreatPos);
            });
        }
        int32 Assigned = 0;
        for (int32 SolIdx : CandidatesToMove)
        {
            if (ActiveAngleCount >= Limit || Assigned >= Budget)
            {
                break;
            }
            FRiverfrontSoldierVisual& S = Soldiers[SolIdx];
            if (S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ClimbingUp
                || S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::Perched
                || S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::StepToDismount
                || S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ClimbingDown)
            {
                continue;
            }
            const FVector2D CurPos = GetSoldierWorldPos2D(SolIdx);
            // Pick the CLOSEST reachable slot that is verified to have an unobstructed 3D firing lane to ThreatPos!
            int32 BestSlotIdx = INDEX_NONE;
            double BestSlotScore = TNumericLimits<double>::Max();
            for (int32 c = 0; c < Slots.Num(); ++c)
            {
                const FRiverfrontAngleCandidate& Cand = Slots[c];
                if (Cand.bElevatedWreck && ActiveElevCount >= 1)
                {
                    continue;
                }
                if (bSpread && !Cand.bElevatedWreck && !Environment->CanTraverse(CurPos, Cand.Position, 0.18f))
                {
                    continue;
                }
                // Verify real 3D firing clearance from this candidate slot before committing the soldier to run there
                const double CandEye = Cand.bElevatedWreck ? (Cand.ElevationM + 1.55) : 1.55;
                const FRiverfrontLOSTraceResult SlotTrace = Environment->TraceLineOfSight(
                    Cand.Position, ThreatPos, CandEye, 1.55, /*bCheckSmoke=*/false, /*bCheckBarriers=*/!Cand.bElevatedWreck, false);
                if (!SlotTrace.bClear)
                {
                    continue;
                }
                const double MoveDist = FVector2D::Distance(CurPos, Cand.Position);
                const double CoverBonus = Environment->IsInDirectionalCover(Cand.Position, ThreatPos) ? 0.0 : 5.5;
                const double ElevBonus = Cand.bElevatedWreck ? -2.0 : 0.0;
                const double Score = MoveDist + CoverBonus + ElevBonus;
                if (Score < BestSlotScore)
                {
                    BestSlotScore = Score;
                    BestSlotIdx = c;
                }
            }
            if (BestSlotIdx != INDEX_NONE)
            {
                const FRiverfrontAngleCandidate Slot = Slots[BestSlotIdx];
                S.bHasAngleSlot = true;
                S.AngleSlotWorld = Slot.Position;
                S.AngleSlotFace = Slot.FacingDir;
                S.AngleSlotElevM = Slot.bElevatedWreck ? Slot.ElevationM : 0.0;
                S.AngleSlotLockUntil = Now + 11.5;
                S.bSlotSettled = false;
                S.SlotStuckSec = 0.0;
                if (Slot.bElevatedWreck)
                {
                    S.ClimbMountGroundPos = Slot.MountGroundPos;
                    S.ClimbEdgeDeckPos = Slot.EdgeDeckPos;
                    S.ClimbPerchPos = Slot.Position;
                    S.ClimbHullFwd = Slot.HullFwdDir;
                    S.ClimbDeckWorldZ = Slot.DeckWorldZ;
                    S.ClimbTurretLeanSign = Slot.TurretLeanSign;
                    S.ClimbPhase = FRiverfrontSoldierVisual::EClimbPhase::ApproachMount;
                    ++ActiveElevCount;
                    for (int32 k = Slots.Num() - 1; k >= 0; --k)
                    {
                        if (k != BestSlotIdx && !Slots[k].bElevatedWreck
                            && FVector2D::DistSquared(Slots[k].Position, Slot.MountGroundPos) < FMath::Square(1.45))
                        {
                            Slots.RemoveAt(k);
                            if (k < BestSlotIdx) --BestSlotIdx;
                        }
                    }
                }
                ++ActiveAngleCount;
                ++Assigned;
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_ANGLE_ASSIGN unit=%s soldier=%d pos=(%.2f,%.2f) elev=%.2f elev_slot=%d mount=(%.2f,%.2f) deckZ=%.2f"),
                    *Callsign, SolIdx, Slot.Position.X, Slot.Position.Y, Slot.ElevationM, Slot.bElevatedWreck ? 1 : 0,
                    Slot.MountGroundPos.X, Slot.MountGroundPos.Y, Slot.DeckWorldZ);
                Slots.RemoveAt(BestSlotIdx);
                if (bSpread)
                {
                    Slots.RemoveAll([&](const FRiverfrontAngleCandidate& Other)
                    {
                        return FVector2D::DistSquared(Slot.Position, Other.Position) < FMath::Square(1.15);
                    });
                }
            }
        }
    };

    // Action takes precedence while active; persistent Posture (Defensive / Tactical) stays active alongside it!
    if (FlankPhase == ERiverfrontFlankPhase::SmokeWait)
    {
        if (bHasLiveThreat)
        {
            SuppressTargetGround = ThreatUnit->GetGroundPosition();
            SuppressTargetUnit = ThreatUnit;
            SuppressPattern = {};
            bAutoReportFire = false;
            SuppressContact = ThreatUnit;
            if (AttackPosture == ERiverfrontAttackPosture::Tactical || AttackPosture == ERiverfrontAttackPosture::Aggressive)
            {
                RunSeekAngles(true);
            }
        }
        if (Now >= FlankDashStartAt)
        {
            TArray<FVector2D> Route = FindRiverfrontPath(*Environment, TeamAnchors[1], FlankGoalPos, 0.45f);
            if (Route.IsEmpty())
            {
                Route.Add(FlankGoalPos);
            }
            FlankRoute = MoveTemp(Route);
            FlankRouteIndex = 0;
            FlankPhase = ERiverfrontFlankPhase::Crossing;
            bSuppressingFire = true;
            SuppressUntil = FMath::Max(SuppressUntil, Now + 4.8);
            SuppressReloadUntil = SuppressUntil + 1.4;
            AlertUntil = FMath::Max(AlertUntil, SuppressUntil + 2.0);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FLANK_CROSSING unit=%s route_pts=%d smoke=%d"),
                *Callsign, FlankRoute.Num(), bFlankHasSmokeCover ? 1 : 0);
        }
        return;
    }

    if (FlankPhase == ERiverfrontFlankPhase::Crossing)
    {
        if (bHasLiveThreat && AttackPosture == ERiverfrontAttackPosture::Tactical)
        {
            RunSeekAngles(true);
        }
        auto FinishCrossing = [&]()
        {
            TeamAnchors[1] = FlankGoalPos;
            bSuppressingFire = false;
            SuppressReloadUntil = FMath::Min(SuppressReloadUntil, Now);
            FlankMoveBoostUntil = Now + 1.5;
            GroundPosition = (TeamAnchors[0] + TeamAnchors[1]) * 0.5;
            SetActorLocation(FVector(GroundPosition.X, GroundPosition.Y, Environment->SurfaceZ(GroundPosition)) * Centimeters);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FLANK_ARRIVED unit=%s bravo=(%.1f,%.1f)"),
                *Callsign, TeamAnchors[1].X, TeamAnchors[1].Y);
            if (bHasLiveThreat)
            {
                FlankPhase = ERiverfrontFlankPhase::FlankBurst;
                FlankBurstUntil = Now + 4.0;
                FlankBurstNextVolleyAt = Now;
                AlertUntil = FMath::Max(AlertUntil, Now + 5.0);
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FLANK_BURST_START unit=%s target=%s duration=4.0"),
                    *Callsign, *ThreatUnit->GetCallsign());
            }
            else
            {
                FlankPhase = ERiverfrontFlankPhase::None;
                FireAndManeuverCooldownUntil = Now + 2.0;
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FLANK_COMPLETE unit=%s posture=%s split=1 reason=no_threat"),
                    *Callsign, AttackPostureLabel(AttackPosture));
            }
        };
        if (FlankRouteIndex >= FlankRoute.Num())
        {
            FinishCrossing();
        }
        else
        {
            int32 LimpCount = 0;
            for (int32 i = 0; i < Soldiers.Num(); ++i)
            {
                if (Soldiers[i].IsLimping() && GetSoldierSpec(i).Team == ERiverfrontTeam::Bravo) ++LimpCount;
            }
            const double Speed = 4.8 * FMath::Max(0.72, 1.0 - 0.14 * LimpCount);
            const FVector2D Waypoint = FlankRoute[FlankRouteIndex];
            const FVector2D ToWp = Waypoint - TeamAnchors[1];
            const double Dist = ToWp.Size();
            const double Step = Speed * DeltaSeconds;
            if (Dist <= Step || Dist < 0.25)
            {
                TeamAnchors[1] = Waypoint;
                ++FlankRouteIndex;
                if (FlankRouteIndex >= FlankRoute.Num())
                {
                    FinishCrossing();
                }
            }
            else
            {
                TeamAnchors[1] += (ToWp / Dist) * Step;
            }
            GroundPosition = (TeamAnchors[0] + TeamAnchors[1]) * 0.5;
            SetActorLocation(FVector(GroundPosition.X, GroundPosition.Y, Environment->SurfaceZ(GroundPosition)) * Centimeters);
            AlertUntil = FMath::Max(AlertUntil, Now + 2.0);
        }
        return;
    }

    if (FlankPhase == ERiverfrontFlankPhase::FlankBurst)
    {
        GroundPosition = (TeamAnchors[0] + TeamAnchors[1]) * 0.5;
        if (!bHasLiveThreat || Now >= FlankBurstUntil)
        {
            FlankPhase = ERiverfrontFlankPhase::None;
            FlankBurstUntil = 0.0;
            FlankBurstNextVolleyAt = 0.0;
            FireAndManeuverCooldownUntil = Now + 2.0;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FLANK_COMPLETE unit=%s posture=%s split=1"),
                *Callsign, AttackPostureLabel(AttackPosture));
        }
        else if (AttackPosture == ERiverfrontAttackPosture::Tactical || AttackPosture == ERiverfrontAttackPosture::Aggressive)
        {
            RunSeekAngles(true);
        }
        return;
    }

    // Persistent Posture behavior (Defensive / Tactical) when no Action lifecycle overrides it
    if (bFlankTeamSplit)
    {
        GroundPosition = (TeamAnchors[0] + TeamAnchors[1]) * 0.5;
    }
    if (AttackPosture == ERiverfrontAttackPosture::Defensive || AttackPosture == ERiverfrontAttackPosture::Stealth)
    {
        ReleaseLocalAngles();
    }
    else
    {
        RunSeekAngles(bFlankTeamSplit);
    }
}

bool ARiverfrontUnit::PlanMove(FVector2D Destination)
{
    if (IsGarrisoned()) return false;
    if (IsDShK())
    {
        return false;
    }
    if (IsMortar() && !IsMortarPacked())
    {
        return false;
    }
    if (IsTechnical() && (TechnicalDamage.bDriverDown || TechnicalDamage.CountFlatTires() >= 3 || TechnicalDamage.bCatastrophicKill))
    {
        return false;
    }
    if (IsAircraft())
    {
        Path = {Destination};
        NextPoint = 0;
        return true;
    }
    // The infantry anchor must fit at the .64 m standoff offered by the
    // cover cursor. Each soldier resolves the rest of the footprint locally.
    const float Clearance = (IsHumvee() || IsTechnical()) ? 1.32f : ((IsVehicle() || IsMortar()) ? 1.55f : 0.35f);
    TArray<FVector2D> NewPath = FindRiverfrontPath(*Environment, GroundPosition, Destination, Clearance);
    if (NewPath.IsEmpty())
    {
        return false;
    }
    Path = MoveTemp(NewPath);
    NextPoint = 0;
    PendingArrivalPosture.Reset();
    return true;
}

void ARiverfrontUnit::UpdateMorale(double Now, float DeltaSeconds)
{
    if (Soldiers.IsEmpty()) return;
    auto Available = [&](int32 Index)
    {
        return Soldiers.IsValidIndex(Index) && !Soldiers[Index].IsDown()
            && !Soldiers[Index].bEvacuated && !Soldiers[Index].bCapturedByEnemy;
    };
    if (!Available(LastLeader))
    {
        int32 Successor = INDEX_NONE;
        int32 BestPriority = 3;
        for (int32 i = 0; i < Soldiers.Num(); ++i)
        {
            if (!Available(i)) continue;
            const auto SoldierRole = GetSoldierSpec(i).Role;
            const int32 Priority = SoldierRole == ERiverfrontSquadRole::SquadLeader ? 0 :
                SoldierRole == ERiverfrontSquadRole::TeamLeader ? 1 : 2;
            if (Priority < BestPriority)
            {
                Successor = i;
                BestPriority = Priority;
            }
        }
        if (LastLeader != INDEX_NONE && Successor != INDEX_NONE)
        {
            SuccessionUntil = Now + 5;
            Morale = FMath::Max(0.0f, Morale - 0.15f);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SUCCESSION squad=%s former=%d acting=%d"), *Callsign, LastLeader, Successor);
        }
        LastLeader = Successor;
    }

    if (Now >= NextSupportCheck && Environment)
    {
        NextSupportCheck = Now + 0.5;
        bNearbySupport = Environment->GetRegisteredUnits().ContainsByPredicate([&](const TWeakObjectPtr<ARiverfrontUnit>& Ref)
        {
            const auto* Other = Ref.Get();
            return Other && Other != this && Other->Side == Side && Other->IsInfantry()
                && !Other->IsEmbarked() && !Other->IsPinned(Now) && !Other->IsWiped()
                && FVector2D::DistSquared(GroundPosition, Other->GroundPosition) <= FMath::Square(45.0)
                && Environment->HasClearShot(GroundPosition, Other->GroundPosition);
        });
    }

    // Pressure clears first. Regrouping takes longer and cannot undo casualties.
    if (SuppressionPressure >= 0.4f)
    {
        RegroupAt = Now + 5;
        Morale -= DeltaSeconds * SuppressionPressure * (bNearbySupport ? 0.025f : 0.035f);
    }
    else if (Now >= RegroupAt && !IsChangingCommand(Now) && !IsSuppressed(Now) && SuppressionPressure <= 0.15f)
    {
        const float Recovery = IsAmbushing(Now) ? 0.018f : IsMoving() ? 0.006f : 0.012f;
        Morale += DeltaSeconds * Recovery * (bNearbySupport ? 1.5f : 1.0f);
    }
    float Effective = 0;
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        if (Available(i)) Effective += Soldiers[i].IsLimping() ? 0.5f : 1.0f;
    }
    const float Strength = Effective / Soldiers.Num();
    Morale = FMath::Clamp(Morale, 0.0f, 0.35f + 0.65f * Strength);
}

void ARiverfrontUnit::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bEmbarked)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (const ARiverfrontController* PC = GetWorld() ? Cast<ARiverfrontController>(GetWorld()->GetFirstPlayerController()) : nullptr)
    {
        if (PC->IsTacticalPaused())
        {
            return;
        }
    }
    if (!IsAlive())
    {
        // Keep burning Technical wrecks & flying/settling ragdoll crew animated for 18 s post-defeat!
        if (IsTechnical() && DefeatedAt > -5.0 && (Now - DefeatedAt) <= 18.0)
        {
            AnimateTechnical(Now, DeltaSeconds, FVector2D::ZeroVector);
        }
        // Keep animating fallen infantry squads until all kill animations settle on the ground (~2.2 s), then freeze in place!
        else if (!Soldiers.IsEmpty() && DefeatedAt > -5.0 && (Now - DefeatedAt) <= 2.4)
        {
            AnimateSquad(Now, DeltaSeconds, false);
        }
        else if (DefeatedAt > -5.0 && (Now - DefeatedAt) > (IsTechnical() ? 18.0 : 2.4))
        {
            SetActorTickEnabled(false);
        }
        return;
    }
    if (!IsMoving() && !QueuedWaypoints.IsEmpty() && !bRenderingAid && !bDiggingFoxhole)
    {
        TArray<FVector2D> Remaining = MoveTemp(QueuedWaypoints);
        QueuedWaypoints.Reset();
        const FVector2D NextWp = Remaining[0];
        Remaining.RemoveAt(0);
        const bool bWasAttackMove = bAttackMoveActive;
        const FVector2D SavedAttackDest = AttackMoveDestination;
        if (OrderPlayerMove(NextWp))
        {
            QueuedWaypoints = MoveTemp(Remaining);
            bAttackMoveActive = bWasAttackMove;
            AttackMoveDestination = SavedAttackDest;
        }
    }
    if (!IsMoving() && QueuedWaypoints.IsEmpty() && PendingArrivalPosture.IsSet() && !bRenderingAid && !bDiggingFoxhole)
    {
        const ERiverfrontAttackPosture TargetPosture = *PendingArrivalPosture;
        PendingArrivalPosture.Reset();
        SetAttackPosture(TargetPosture, Now);
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_ARRIVAL_POSTURE unit=%s posture=%s"),
            *Callsign, AttackPostureLabel(TargetPosture));
    }
    if (bDiggingFoxhole)
    {
        if (Now >= FoxholeFinishAt)
        {
            bDiggingFoxhole = false;
            FoxholeFinishAt = -10.0;
            if (Environment)
            {
                const double Rad = FMath::DegreesToRadians(AimYaw);
                Environment->AddFoxhole(GroundPosition, FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)));
            }
        }
    }
    // Active 40 mm vehicle fires deal continuous burn DoT until extinguished or ammo cook-off!
    if (IsTechnical() && TechnicalDamage.bOnFire && !TechnicalDamage.bCatastrophicKill)
    {
        TechnicalDamage.BurnAccumulator += DeltaSeconds * RiverfrontTechnicalBurnDps;
        const int32 BurnTick = FMath::FloorToInt(TechnicalDamage.BurnAccumulator);
        if (BurnTick > 0)
        {
            TechnicalDamage.BurnAccumulator -= BurnTick;
            if (Combat.ApplyDamage(BurnTick))
            {
                TriggerTechnicalCatastrophicBreakup(nullptr, Now);
                StopOrders();
                DefeatedAt = Now;
                return;
            }
        }
    }
    if (!Soldiers.IsEmpty())
    {
        TickInjuriesAndAid(Now, DeltaSeconds);
        if (IsSniperTeam())
        {
            SyncSniperTeamEquipment(Now);
        }
    }
    // Ground QRF Relief Vehicle (Humvee / Armor): auto-extracts stabilized/downed US casualties upon reaching the perimeter!
    if ((IsHumvee() || (IsVehicle() && !IsAircraft() && !IsTechnical())) && QRFTargetSquad.IsValid())
    {
        ARiverfrontUnit* TargetSq = QRFTargetSquad.Get();
        if (!TargetSq || !TargetSq->HasUnrecoveredCasualties())
        {
            QRFTargetSquad.Reset();
        }
        else
        {
            const FVector2D PerimPos = TargetSq->IsInCasualtyPerimeter() ? TargetSq->GetCasualtyPerimeterCenter() : TargetSq->GetGroundPosition();
            if (FVector2D::Distance(GroundPosition, PerimPos) <= 7.5)
            {
                const int32 EvacCount = TargetSq->EvacuateCasualties(Now);
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_QRF_EVAC_COMPLETE qrf=%s squad=%s evacuated=%d"),
                    *Callsign, *TargetSq->GetCallsign(), EvacCount);
                QRFTargetSquad.Reset();
            }
            else if (!IsMoving() && Environment)
            {
                const FVector2D Dir = (GroundPosition - PerimPos).GetSafeNormal();
                const FVector2D Rally = PerimPos + (Dir.IsNearlyZero() ? FVector2D(-1.0, 0.0) : Dir) * 4.5;
                PlanMove(Environment->CanMoveTo(Rally, 0.8f) ? Rally : PerimPos);
            }
        }
    }
    double SquadSpeed = 4.2;
    if (IsInfantry())
    {
        UpdateMorale(Now, DeltaSeconds);
        SquadSpeed *= 0.7 + 0.3 * Morale;
        const double Pace = RiverfrontPostureRules(AttackPosture).Speed;
        SquadSpeed *= IsSuppressed(Now) ? FMath::Min(Pace, 1.0) : Pace;
        if (AttackPosture == ERiverfrontAttackPosture::Stealth && !IsMoving() && !IsSuppressed(Now)
            && !IsRecentlyFiring(Now) && Environment)
        {
            ERiverfrontConcealmentType TypeHere;
            float Detection = 1, Aim = 1;
            const bool bInConcealment = Environment->EvaluateConcealment(GroundPosition, TypeHere, Detection, Aim)
                && TypeHere != ERiverfrontConcealmentType::SmokeScreen;
            const bool bCovered = IsStackedOnBuildingWall() || Environment->IsInDirectionalCover(GroundPosition, GroundPosition + FVector2D(10, 0))
                || Environment->IsInDirectionalCover(GroundPosition, GroundPosition - FVector2D(10, 0))
                || Environment->IsInDirectionalCover(GroundPosition, GroundPosition + FVector2D(0, 10))
                || Environment->IsInDirectionalCover(GroundPosition, GroundPosition - FVector2D(0, 10));
            AmbushAt = bInConcealment || bCovered ? FMath::Min(AmbushAt, Now + 6) : TNumericLimits<double>::Max();
        }
        else AmbushAt = TNumericLimits<double>::Max();
        if (SuppressionPressure > 0.0f && Now >= PressureDecayAt && Now >= SuppressedUntil - 0.5)
        {
            SuppressionPressure = FMath::Max(0.0f, SuppressionPressure - DeltaSeconds * (0.08f + 0.14f * Morale));
        }
        if (bBoundingOverwatch)
        {
            TickBoundingOverwatch(Now, DeltaSeconds);
            if (!Soldiers.IsEmpty() && ShouldRunCosmeticAnimation(Now))
            {
                AnimateSquad(Now, DeltaSeconds, bBoundTeamMoving);
            }
            return;
        }
        int32 LimpCount = 0;
        for (const FRiverfrontSoldierVisual& S : Soldiers)
        {
            if (S.IsLimping()) ++LimpCount;
        }
        SquadSpeed *= FMath::Max(0.70, 1.0 - 0.10 * LimpCount);
        if (bCasualtyPerimeterActive && CommanderIntent == ERiverfrontCommanderIntent::Extract)
        {
            // Buddy-carry extraction peel-back: heavily encumbered slow withdrawal (45% speed) while carrying casualties!
            SquadSpeed *= 0.45;
        }
        if (IsChargingPosition())
        {
            // Charge Position: +15% faster frontal sprint, and 50% suppression negation!
            SquadSpeed *= 1.15;
            if (IsPinned(Now))
            {
                SquadSpeed *= FMath::Lerp(1.0, static_cast<double>(RiverfrontPinnedMoveSpeedMult), 0.5);
            }
            else if (IsSuppressed(Now))
            {
                SquadSpeed *= 0.85;
            }
        }
        else if (IsPinned(Now))
        {
            // Heavy suppression drops soldiers prone and crawls movement sharply
            SquadSpeed *= 0.22;
        }
        else if (IsSuppressed(Now))
        {
            // Suppression slows movement as soldiers hit the dirt / drop prone
            SquadSpeed *= 0.38;
        }
        if (Environment)
        {
            SquadSpeed *= Environment->GetMovementSpeedMultiplier(GroundPosition);
        }
    }
    if (IsTechnical())
    {
        const double Dt = FMath::Min(static_cast<double>(DeltaSeconds), 0.05);
        double MaxTechSpeed = RiverfrontTechnicalBaseSpeed;
        const int32 Flats = TechnicalDamage.CountFlatTires();
        if (TechnicalDamage.bDriverDown || Flats >= 3)
        {
            MaxTechSpeed = 0.0;
        }
        else
        {
            MaxTechSpeed *= FMath::Max(0.28, 1.0 - 0.22 * Flats);
            if (TechnicalDamage.bEngineDamaged)
            {
                MaxTechSpeed *= 0.65;
            }
        }

        // Compute exact remaining path distance so the Technical brakes gradually into stops with realistic nose dive!
        double RemainingDist = 0.0;
        FVector2D DesiredDir = FVector2D::ZeroVector;
        if (IsMoving() && NextPoint < Path.Num())
        {
            const FVector2D ToFirst = Path[NextPoint] - GroundPosition;
            RemainingDist = ToFirst.Size();
            if (RemainingDist > UE_SMALL_NUMBER)
            {
                DesiredDir = ToFirst / RemainingDist;
            }
            for (int32 p = NextPoint; p + 1 < Path.Num(); ++p)
            {
                RemainingDist += FVector2D::Distance(Path[p], Path[p + 1]);
            }
        }

        const FVector ActorFwd3D = GetActorForwardVector();
        const FVector2D CurHeading2D = FVector2D(ActorFwd3D.X, ActorFwd3D.Y).GetSafeNormal();
        double HeadingErrorDeg = 0.0;
        if (!DesiredDir.IsNearlyZero())
        {
            const double TargetYaw = FVector(DesiredDir.X, DesiredDir.Y, 0.0).Rotation().Yaw;
            HeadingErrorDeg = FRotator::NormalizeAxis(TargetYaw - GetActorRotation().Yaw);
        }

        double TargetSpeed = 0.0;
        if (IsMoving() && MaxTechSpeed > 0.05 && RemainingDist > 0.08)
        {
            constexpr double LookAheadBrakeDecel = 5.2; // m/s^2 gradual off-road braking curve
            const double BrakeCap = FMath::Sqrt(FMath::Max(0.0, 2.0 * LookAheadBrakeDecel * RemainingDist));
            const double CornerMult = FMath::Clamp(1.0 - (FMath::Abs(HeadingErrorDeg) / 115.0) * 0.55, 0.35, 1.0);
            TargetSpeed = FMath::Min(MaxTechSpeed * CornerMult, BrakeCap);
        }

        const double PrevSpeed = TechnicalCurrentSpeed;
        const double AccelRate = TechnicalDamage.bEngineDamaged ? 2.9 : 4.6;
        const double BrakeRate = 6.2;
        if (TargetSpeed > TechnicalCurrentSpeed)
        {
            TechnicalCurrentSpeed = FMath::Min(TargetSpeed, TechnicalCurrentSpeed + AccelRate * Dt);
        }
        else
        {
            TechnicalCurrentSpeed = FMath::Max(TargetSpeed, TechnicalCurrentSpeed - BrakeRate * Dt);
        }
        if (TechnicalCurrentSpeed < 0.03 && TargetSpeed < 0.03)
        {
            TechnicalCurrentSpeed = 0.0;
        }
        TechnicalLongAccel = (Dt > 1e-4) ? ((TechnicalCurrentSpeed - PrevSpeed) / Dt) : 0.0;

        double StepDist = TechnicalCurrentSpeed * Dt;
        FVector2D MoveDir = FVector2D::ZeroVector;
        double ActualDist = 0.0;
        if (IsMoving() && StepDist > 0.0)
        {
            while (IsMoving() && StepDist > 0.0)
            {
                const FVector2D ToPoint = Path[NextPoint] - GroundPosition;
                const double Distance = ToPoint.Size();
                if (Distance <= StepDist)
                {
                    if (Distance > UE_SMALL_NUMBER)
                    {
                        MoveDir = ToPoint / Distance;
                    }
                    GroundPosition = Path[NextPoint++];
                    StepDist -= Distance;
                    ActualDist += Distance;
                }
                else
                {
                    MoveDir = ToPoint / Distance;
                    GroundPosition += MoveDir * StepDist;
                    ActualDist += StepDist;
                    StepDist = 0.0;
                }
            }
            if (!IsMoving() && TechnicalCurrentSpeed > 0.4)
            {
                // Reached final waypoint -> crisp final brake pulse into spring-damper settle!
                TechnicalLongAccel = -FMath::Min(6.2, TechnicalCurrentSpeed / FMath::Max(Dt, 0.02));
                TechnicalCurrentSpeed = 0.0;
            }
        }
        else if (StepDist > 0.0 && !CurHeading2D.IsNearlyZero())
        {
            // Smooth coast/brake deceleration along current heading when stopped mid-drive or driver downed!
            const FVector2D Candidate = GroundPosition + CurHeading2D * StepDist;
            if (!Environment || Environment->CanMoveTo(Candidate, 1.32f))
            {
                GroundPosition = Candidate;
                MoveDir = CurHeading2D;
                ActualDist = StepDist;
            }
            else
            {
                TechnicalLongAccel = -FMath::Min(6.5, TechnicalCurrentSpeed / FMath::Max(Dt, 0.02));
                TechnicalCurrentSpeed = 0.0;
            }
        }

        TechnicalLatAccel = 0.0;
        if (ActualDist > 1e-4)
        {
            const double PrevYaw = GetActorRotation().Yaw;
            if (!MoveDir.IsNearlyZero())
            {
                const FRotator Heading = FVector(MoveDir.X, MoveDir.Y, 0.0).Rotation();
                const float TurnInterp = static_cast<float>(FMath::Clamp(1.2 + TechnicalCurrentSpeed * 0.28, 1.2, 4.2));
                SetActorRotation(FMath::RInterpTo(GetActorRotation(), Heading, DeltaSeconds, TurnInterp));
            }
            const double YawDeltaRad = FMath::DegreesToRadians(FRotator::NormalizeAxis(GetActorRotation().Yaw - PrevYaw));
            TechnicalLatAccel = (Dt > 1e-4) ? (TechnicalCurrentSpeed * (YawDeltaRad / Dt)) : 0.0;
            SetActorLocation(FVector(GroundPosition.X, GroundPosition.Y, Environment->SurfaceZ(GroundPosition)) * Centimeters);
            TechnicalOdometer += ActualDist;
            TechnicalWheelPitch = FMath::Fmod(TechnicalWheelPitch - FMath::RadiansToDegrees(ActualDist / 0.41), 360.0);
        }

        AnimateTechnical(Now, DeltaSeconds, MoveDir);
        return;
    }

    if (IsHumvee())
    {
        // Heavy utility truck drivetrain: gradual acceleration, look-ahead braking with nose-dive, and speed-scaled turning
        // feeding the sprung-chassis suspension (same model family as the Technical, tuned stiffer and heavier).
        const double Dt = FMath::Min(static_cast<double>(DeltaSeconds), 0.05);
        constexpr double MaxHumveeSpeed = 12.5;

        double RemainingDist = 0.0;
        FVector2D DesiredDir = FVector2D::ZeroVector;
        if (IsMoving() && NextPoint < Path.Num())
        {
            const FVector2D ToFirst = Path[NextPoint] - GroundPosition;
            RemainingDist = ToFirst.Size();
            if (RemainingDist > UE_SMALL_NUMBER)
            {
                DesiredDir = ToFirst / RemainingDist;
            }
            for (int32 p = NextPoint; p + 1 < Path.Num(); ++p)
            {
                RemainingDist += FVector2D::Distance(Path[p], Path[p + 1]);
            }
        }
        const FVector ActorFwd3D = GetActorForwardVector();
        const FVector2D CurHeading2D = FVector2D(ActorFwd3D.X, ActorFwd3D.Y).GetSafeNormal();
        double HeadingErrorDeg = 0.0;
        if (!DesiredDir.IsNearlyZero())
        {
            const double TargetYaw = FVector(DesiredDir.X, DesiredDir.Y, 0.0).Rotation().Yaw;
            HeadingErrorDeg = FRotator::NormalizeAxis(TargetYaw - GetActorRotation().Yaw);
        }

        double TargetSpeed = 0.0;
        if (IsMoving() && RemainingDist > 0.08)
        {
            constexpr double LookAheadBrakeDecel = 4.4;
            const double BrakeCap = FMath::Sqrt(FMath::Max(0.0, 2.0 * LookAheadBrakeDecel * RemainingDist));
            const double CornerMult = FMath::Clamp(1.0 - (FMath::Abs(HeadingErrorDeg) / 115.0) * 0.55, 0.35, 1.0);
            TargetSpeed = FMath::Min(MaxHumveeSpeed * CornerMult, BrakeCap);
        }

        const double PrevSpeed = HumveeCurrentSpeed;
        constexpr double AccelRate = 3.4;
        constexpr double BrakeRate = 5.4;
        if (TargetSpeed > HumveeCurrentSpeed)
        {
            HumveeCurrentSpeed = FMath::Min(TargetSpeed, HumveeCurrentSpeed + AccelRate * Dt);
        }
        else
        {
            HumveeCurrentSpeed = FMath::Max(TargetSpeed, HumveeCurrentSpeed - BrakeRate * Dt);
        }
        if (HumveeCurrentSpeed < 0.03 && TargetSpeed < 0.03)
        {
            HumveeCurrentSpeed = 0.0;
        }
        HumveeLongAccel = (Dt > 1e-4) ? ((HumveeCurrentSpeed - PrevSpeed) / Dt) : 0.0;

        double StepDist = HumveeCurrentSpeed * Dt;
        FVector2D MoveDir = FVector2D::ZeroVector;
        double ActualDist = 0.0;
        if (IsMoving() && StepDist > 0.0)
        {
            while (IsMoving() && StepDist > 0.0)
            {
                const FVector2D ToPoint = Path[NextPoint] - GroundPosition;
                const double Distance = ToPoint.Size();
                if (Distance <= StepDist)
                {
                    if (Distance > UE_SMALL_NUMBER)
                    {
                        MoveDir = ToPoint / Distance;
                    }
                    GroundPosition = Path[NextPoint++];
                    StepDist -= Distance;
                    ActualDist += Distance;
                }
                else
                {
                    MoveDir = ToPoint / Distance;
                    GroundPosition += MoveDir * StepDist;
                    ActualDist += StepDist;
                    StepDist = 0.0;
                }
            }
            if (!IsMoving() && HumveeCurrentSpeed > 0.4)
            {
                // Reached the final waypoint: crisp brake pulse into the spring-damper settle
                HumveeLongAccel = -FMath::Min(5.4, HumveeCurrentSpeed / FMath::Max(Dt, 0.02));
                HumveeCurrentSpeed = 0.0;
            }
        }
        else if (StepDist > 0.0 && !CurHeading2D.IsNearlyZero())
        {
            // Coast/brake along the current heading when halted mid-drive
            const FVector2D Candidate = GroundPosition + CurHeading2D * StepDist;
            if (!Environment || Environment->CanMoveTo(Candidate, 1.32f))
            {
                GroundPosition = Candidate;
                MoveDir = CurHeading2D;
                ActualDist = StepDist;
            }
            else
            {
                HumveeLongAccel = -FMath::Min(5.4, HumveeCurrentSpeed / FMath::Max(Dt, 0.02));
                HumveeCurrentSpeed = 0.0;
            }
        }

        HumveeLatAccel = 0.0;
        if (ActualDist > 1e-4)
        {
            const double PrevYaw = GetActorRotation().Yaw;
            if (!MoveDir.IsNearlyZero())
            {
                const FRotator Heading = FVector(MoveDir.X, MoveDir.Y, 0.0).Rotation();
                const float TurnInterp = static_cast<float>(FMath::Clamp(1.0 + HumveeCurrentSpeed * 0.22, 1.0, 3.6));
                SetActorRotation(FMath::RInterpTo(GetActorRotation(), Heading, DeltaSeconds, TurnInterp));
            }
            const double YawDeltaRad = FMath::DegreesToRadians(FRotator::NormalizeAxis(GetActorRotation().Yaw - PrevYaw));
            HumveeLatAccel = (Dt > 1e-4) ? (HumveeCurrentSpeed * (YawDeltaRad / Dt)) : 0.0;
            SetActorLocation(FVector(GroundPosition.X, GroundPosition.Y, Environment->SurfaceZ(GroundPosition)) * Centimeters);
            HumveeOdometer += ActualDist;
            HumveeWheelPitch = FMath::Fmod(HumveeWheelPitch - FMath::RadiansToDegrees(ActualDist / 0.50), 360.0);
        }

        if (ShouldRunCosmeticAnimation(Now))
        {
            AnimateHumvee(Now, DeltaSeconds, MoveDir);
        }
        return;
    }

    // Decoupled rotary-wing helicopter flight physics for AI CAS Apache:
    // - True 2D momentum & rotor-disc thrust acceleration (organic curves, drift/sideslip through turns — NOT fixed-wing rails!)
    // - Tail-rotor pedal yaw authority at slow speed (360-deg hover/RTT pivot) blending smoothly into aerodynamic weathercocking at cruise!
    // - Body-frame velocity/acceleration projections drive authentic cyclic nose-down pitch, braking flares, and lateral disc-tilt bank roll!
    if (IsApache() && bAIControlledAsset)
    {
        const double Dt = FMath::Max(1e-4, static_cast<double>(DeltaSeconds));
        FVector2D DesiredVel2D = FVector2D::ZeroVector;
        if (IsMoving())
        {
            const FVector2D Waypoint = Path[NextPoint];
            const FVector2D ToWP = Waypoint - GroundPosition;
            const double DistWP = ToWP.Size();
            if (DistWP > 0.25)
            {
                const FVector2D DirWP = ToWP / DistWP;
                double DesSpeed = ApacheTargetSpeed;
                if (bApacheArriveSoft && DistWP < 30.0)
                {
                    DesSpeed = FMath::Min(ApacheTargetSpeed, FMath::Max(1.6, DistWP * 0.58));
                }
                DesiredVel2D = DirWP * DesSpeed;
            }
            const double ArrivalTol = bApacheArriveSoft ? 3.5 : 8.5;
            if (DistWP <= ArrivalTol)
            {
                ++NextPoint;
            }
        }

        // Rotor-disc cyclic horizontal acceleration with smooth rotor flapping lag
        FVector2D RawAccel = (DesiredVel2D - ApacheVelocity2D) * 0.92;
        const double RawAccelMag = RawAccel.Size();
        const double MaxDiscAccel = 11.5; // Realistic rotor-disc lateral/longitudinal thrust cap
        if (RawAccelMag > MaxDiscAccel)
        {
            RawAccel *= (MaxDiscAccel / RawAccelMag);
        }
        ApacheAccel2D = FMath::Vector2DInterpTo(ApacheAccel2D, RawAccel, DeltaSeconds, 2.8f);
        ApacheVelocity2D += ApacheAccel2D * Dt;

        const double MaxAirspeed = FMath::Max(ApacheTargetSpeed + 3.5, 25.5);
        const double VelMag = ApacheVelocity2D.Size();
        if (VelMag > MaxAirspeed)
        {
            ApacheVelocity2D *= (MaxAirspeed / VelMag);
        }
        ApacheCurrentSpeed = ApacheVelocity2D.Size();
        GroundPosition += ApacheVelocity2D * Dt;

        // Decoupled nose yaw: tail-rotor pedal steering vs high-speed aerodynamic weathercocking
        const double CurYaw = GetActorRotation().Yaw;
        double DesiredYaw = CurYaw;
        const bool bHasVelDir = (ApacheCurrentSpeed > 1.2);
        const double VelYaw = bHasVelDir ? FVector(ApacheVelocity2D.X, ApacheVelocity2D.Y, 0.0).Rotation().Yaw : CurYaw;

        if (bApacheHasAimOverride)
        {
            const FVector2D ToAim = ApacheAimOverridePos - GroundPosition;
            if (!ToAim.IsNearlyZero())
            {
                const double OverrideAimYaw = FVector(ToAim.X, ToAim.Y, 0.0).Rotation().Yaw;
                if (ApacheCurrentSpeed > 13.5 && bHasVelDir)
                {
                    // At high forward airspeed, vertical tail fin weathercocks — limit sideslip crab naturally
                    const double MaxCrabDeg = FMath::Lerp(55.0, 22.0, FMath::Clamp((ApacheCurrentSpeed - 13.5) / 9.5, 0.0, 1.0));
                    const double AimRelVel = FRotator::NormalizeAxis(OverrideAimYaw - VelYaw);
                    DesiredYaw = FRotator::NormalizeAxis(VelYaw + FMath::Clamp(AimRelVel, -MaxCrabDeg, MaxCrabDeg));
                }
                else
                {
                    // Slow speed / hover / RTT pivot: full 360-deg tail-rotor pedal authority!
                    DesiredYaw = OverrideAimYaw;
                }
            }
        }
        else if (bHasVelDir)
        {
            // Natural weathercocking into ground velocity vector (allows organic transient sideslip during banked turns)
            DesiredYaw = VelYaw;
        }

        const double DeltaYaw = FRotator::NormalizeAxis(DesiredYaw - CurYaw);
        const double HighSpeedFactor = FMath::Clamp((ApacheCurrentSpeed - 6.5) / 14.5, 0.0, 1.0);
        const double EffectiveMaxYaw = bApacheHasAimOverride
            ? FMath::Lerp(54.0, ApacheMaxYawRateDeg, HighSpeedFactor)
            : FMath::Lerp(36.0, ApacheMaxYawRateDeg, HighSpeedFactor);
        const double DesiredYawRate = FMath::Clamp(DeltaYaw * 1.45, -EffectiveMaxYaw, EffectiveMaxYaw);
        ApacheYawRateDeg = FMath::FInterpTo(ApacheYawRateDeg, DesiredYawRate, DeltaSeconds, 2.8);
        const double NewYaw = FRotator::NormalizeAxis(CurYaw + ApacheYawRateDeg * Dt);
        const double YawRad = FMath::DegreesToRadians(NewYaw);
        const FVector2D NoseFwd(FMath::Cos(YawRad), FMath::Sin(YawRad));
        const FVector2D NoseRight(-FMath::Sin(YawRad), FMath::Cos(YawRad));

        ApacheForwardSpeed = FVector2D::DotProduct(ApacheVelocity2D, NoseFwd);
        ApacheSideSpeed = FVector2D::DotProduct(ApacheVelocity2D, NoseRight);
        ApacheForwardAccel = FVector2D::DotProduct(ApacheAccel2D, NoseFwd);
        ApacheSideAccel = FVector2D::DotProduct(ApacheAccel2D, NoseRight);
        ApacheLongAccel = ApacheForwardAccel;

        SetActorRotation(FRotator(0.0, NewYaw, 0.0));
        SetActorLocation(FVector(GroundPosition.X, GroundPosition.Y, Environment->SurfaceZ(GroundPosition)) * Centimeters);
        if (ShouldRunCosmeticAnimation(Now))
        {
            AnimateSupportUnit(Now, DeltaSeconds, ApacheCurrentSpeed > 0.35 ? (ApacheVelocity2D / ApacheCurrentSpeed) : NoseFwd);
        }
        return;
    }

    if (IsInfantry() && Path.IsValidIndex(NextPoint))
    {
        const FVector2D ToCorner = Path[NextPoint] - GroundPosition;
        const double Distance = ToCorner.Size();
        // Ease into stops and take sharp bends more slowly than straight legs.
        const bool bLast = NextPoint + 1 == Path.Num();
        const double Alignment = bLast ? -1.0 : FVector2D::DotProduct(ToCorner.GetSafeNormal(),
            (Path[NextPoint + 1] - Path[NextPoint]).GetSafeNormal());
        const double CornerScale = bLast ? 0.22 : 0.74 + 0.26 * Alignment;
        SquadSpeed *= FMath::Lerp(CornerScale, 1.0, FMath::SmoothStep(0.0, 1.7, Distance));
    }
    double Speed = IsApache() ? (bAIControlledAsset ? 18.5 : 15.0) : (IsBlackHawk() ? 13.5 : (IsHumvee() ? 12.5 : (IsVehicle() ? 9.2 : (IsMortar() ? 4.4 : SquadSpeed))));
    if (!IsAircraft() && TaskForceEscortSpeedCapMps >= 0.0)
    {
        Speed = FMath::Min(Speed, TaskForceEscortSpeedCapMps);
    }
    const bool bHoldForDoors = IsBlackHawk() && (PendingBoardingSquad.IsValid() || bBlackHawkPendingUnload || BlackHawkDoorSlide > 0.05);
    double Step = bHoldForDoors ? 0.0 : DeltaSeconds * Speed;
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
        // Keep infantry virtual formation anchor turning smoothly (3.2/s) while each soldier steers independently in world space!
        const float AnchorTurnSpeed = IsVehicle() ? 4.4f : (IsInfantry() ? 3.2f : 8.0f);
        SetActorRotation(FMath::RInterpTo(GetActorRotation(), Heading, DeltaSeconds, AnchorTurnSpeed));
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
        else if (IsTechnical())
        {
            const double DistanceTravelled = DeltaSeconds * Speed - Step;
            TechnicalWheelPitch = FMath::Fmod(TechnicalWheelPitch - FMath::RadiansToDegrees(DistanceTravelled / 0.39), 360.0);
        }
    }
    const bool bRunCosmeticAnim = ShouldRunCosmeticAnimation(Now);
    if (IsMortar())
    {
        UpdateMortarDeploy(Now, DeltaSeconds);
        if (bRunCosmeticAnim)
        {
            UpdateMortarVisual(Now);
        }
    }
    if (bRunCosmeticAnim)
    {
        if (IsApache() || IsDShK())
        {
            AnimateSupportUnit(Now, DeltaSeconds, Direction);
        }
        else if (IsBlackHawk())
        {
            AnimateBlackHawk(Now, DeltaSeconds, Direction);
        }
        else if (IsTechnical())
        {
            AnimateTechnical(Now, DeltaSeconds, Direction);
        }
        else if (IsVehicle())
        {
            AnimateVehicle(Now, DeltaSeconds);
        }
        else if (!Soldiers.IsEmpty())
        {
            AnimateSquad(Now, DeltaSeconds, !Direction.IsNearlyZero());
        }
    }
}

void ARiverfrontUnit::ApplyDistanceCullingAndLOD(float DistanceCm, const FRiverfrontAtmosphericFogConfig& FogConfig, double Now, bool bForceVisible)
{
    // Never touch embarked squads or dead non-technical vehicles that already hid themselves upon destruction
    if (bEmbarked || (!IsAlive() && Soldiers.IsEmpty() && !IsTechnical()))
    {
        return;
    }

    // Per-object CPU distance culling past 100%-opaque fogEnd threshold:
    // skips all primitive submission & expensive animation on CPU while keeping simulation intact.
    const float CullThresholdCm = FogConfig.GetFogEndCm() + 120.0f;
    const bool bShouldCull = FogConfig.bEnabled && !bForceVisible && (DistanceCm > CullThresholdCm);
    if (bShouldCull != bDistanceCulled)
    {
        bDistanceCulled = bShouldCull;
        SetActorHiddenInGame(bDistanceCulled);
        if (!bDistanceCulled)
        {
            NextFogAnimUpdateAt = 0.0; // Immediately refresh pose on re-entry
        }
    }

    const float FogAlpha = (FogConfig.bEnabled && !bForceVisible) ? FogConfig.EvaluateFogAlpha(DistanceCm) : 0.0f;

    // Disable expensive dynamic shadow casting once deep enough in the fog band,
    // recording only primitives that originally cast shadows so non-shadowing FX/glass stay untouched.
    const bool bDisableShadows = bDistanceCulled || (FogConfig.bEnabled && !bForceVisible && FogAlpha >= FogConfig.ShadowCullFogAlpha);
    if (bDisableShadows != bFogShadowsDisabled)
    {
        bFogShadowsDisabled = bDisableShadows;
        if (bFogShadowsDisabled)
        {
            FogShadowDisabledPrims.Reset();
            TInlineComponentArray<UPrimitiveComponent*> Primitives(this);
            for (UPrimitiveComponent* Prim : Primitives)
            {
                if (Prim && Prim->CastShadow)
                {
                    FogShadowDisabledPrims.Add(Prim);
                    Prim->SetCastShadow(false);
                }
            }
        }
        else
        {
            for (const TWeakObjectPtr<UPrimitiveComponent>& WeakPrim : FogShadowDisabledPrims)
            {
                if (UPrimitiveComponent* Prim = WeakPrim.Get())
                {
                    Prim->SetCastShadow(true);
                }
            }
            FogShadowDisabledPrims.Reset();
        }
    }

    // Progressive animation LOD scaling across the fogStart -> fogEnd band
    if (bDistanceCulled)
    {
        FogAnimLod = 3;
    }
    else if (FogConfig.bEnabled && !bForceVisible && FogAlpha >= FogConfig.Lod2FogAlpha)
    {
        FogAnimLod = 2;
    }
    else if (FogConfig.bEnabled && !bForceVisible && FogAlpha >= FogConfig.Lod1FogAlpha)
    {
        FogAnimLod = 1;
    }
    else
    {
        FogAnimLod = 0;
    }
    (void)Now;
}

bool ARiverfrontUnit::ShouldRunCosmeticAnimation(double Now)
{
    if (bDistanceCulled || FogAnimLod >= 3)
    {
        return false;
    }
    if (FogAnimLod == 0)
    {
        return true;
    }
    const double MinInterval = (FogAnimLod == 1) ? 0.066 : 0.165; // ~15 Hz mid-fog, ~6 Hz deep-fog
    if (Now < NextFogAnimUpdateAt)
    {
        return false;
    }
    NextFogAnimUpdateAt = Now + MinInterval;
    return true;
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
    else if (IsHumvee())
    {
        if (ARiverfrontUnit* AimTarget = GetEffectiveEngagementTarget(); AimTarget && AimTarget->IsAlive())
        {
            // Pre-slew the cupola toward the engaged target while stopped
            const FVector2D ToTarget = AimTarget->GetGroundPosition() - GroundPosition;
            if (!ToTarget.IsNearlyZero())
            {
                TurretAimYaw = FVector(ToTarget.X, ToTarget.Y, 0.0).Rotation().Yaw;
            }
        }
    }
    const double Aim = TurretAimYaw - GetActorRotation().Yaw;
    const FRotator Heading(0, FRotator::NormalizeAxis(Aim), 0);
    Turret->SetRelativeRotation(FMath::RInterpTo(Turret->GetRelativeRotation(), Heading, DeltaSeconds, 7.5f));
    if (IsHumvee() && HumveeGunMount)
    {
        // MK 19 elevates to the grenade lob angle while engaging, holds it briefly after the last shot, then lowers to level
        double Goal = 0.0;
        ARiverfrontUnit* AimTarget = GetEffectiveEngagementTarget();
        if (!IsMoving() && AimTarget && AimTarget->IsAlive())
        {
            HumveeGunPitchGoal = ComputeHumveeGunPitch(*AimTarget);
            Goal = HumveeGunPitchGoal;
        }
        else if (Now - LastFiredAt < 2.0)
        {
            Goal = HumveeGunPitchGoal;
        }
        HumveeGunPitchDeg = FMath::FInterpTo(HumveeGunPitchDeg, Goal, DeltaSeconds, 6.0f);
        HumveeGunMount->SetRelativeRotation(FRotator(HumveeGunPitchDeg, 0.0, 0.0));
    }
    const double Recoil = IsHumvee() ? 8.0 * RecoilAt(Now - LastFiredAt, 0.16) : 39.0 * RecoilAt(Now - LastFiredAt, 0.29);
    BarrelSlide->SetRelativeLocation(FVector(-Recoil, 0, 0));
}

void ARiverfrontUnit::InitVehicleEngineAudio(const TCHAR* LowAssetPath, const TCHAR* HighAssetPath, USceneComponent* AttachParent)
{
    USceneComponent* Parent = AttachParent ? AttachParent : GetRootComponent();
    auto MakeLoop = [&](const TCHAR* Path) -> UAudioComponent*
    {
        USoundBase* Sound = LoadObject<USoundBase>(nullptr, Path);
        if (!Sound)
        {
            return nullptr;
        }
        UAudioComponent* Comp = NewObject<UAudioComponent>(this);
        Comp->SetupAttachment(Parent);
        Comp->bAutoActivate = false;
        Comp->bAllowSpatialization = true;
        Comp->bOverrideAttenuation = true;
        Comp->AttenuationOverrides.bAttenuate = true;
        Comp->AttenuationOverrides.bSpatialize = true;
        Comp->AttenuationOverrides.AttenuationShapeExtents = FVector(1100.0, 0.0, 0.0);
        Comp->AttenuationOverrides.FalloffDistance = 8200.0f;
        Comp->SetSound(Sound);
        Comp->SetVolumeMultiplier(0.0f);
        AddInstanceComponent(Comp);
        Comp->RegisterComponent();
        Comp->Play();
        return Comp;
    };
    VehicleEngineLowAudio = MakeLoop(LowAssetPath);
    VehicleEngineHighAudio = MakeLoop(HighAssetPath);
}

void ARiverfrontUnit::UpdateVehicleEngineAudio(double SpeedNorm, double LongAccel, bool bEngineRunning, float DeltaSeconds)
{
    const bool bInMotion = bEngineRunning && (SpeedNorm > 0.025 || FMath::Abs(LongAccel) > 0.20);
    const double Throttle = bInMotion
        ? FMath::Clamp(SpeedNorm * 0.72 + FMath::Max(0.0, LongAccel) * 0.10, 0.05, 1.0)
        : 0.0;
    const float TargetLowVol = bInMotion ? static_cast<float>((1.0 - Throttle * 0.55) * 0.46) : 0.0f;
    const float TargetHighVol = bInMotion ? static_cast<float>(Throttle * 0.58) : 0.0f;
    const float TargetLowPitch = static_cast<float>(0.92 + Throttle * 0.22);
    const float TargetHighPitch = static_cast<float>(0.88 + Throttle * 0.32);

    if (VehicleEngineLowAudio)
    {
        VehicleEngineLowAudio->SetVolumeMultiplier(FMath::FInterpTo(VehicleEngineLowAudio->VolumeMultiplier, TargetLowVol, DeltaSeconds, 6.0f));
        VehicleEngineLowAudio->SetPitchMultiplier(FMath::FInterpTo(VehicleEngineLowAudio->PitchMultiplier, TargetLowPitch, DeltaSeconds, 5.0f));
    }
    if (VehicleEngineHighAudio)
    {
        VehicleEngineHighAudio->SetVolumeMultiplier(FMath::FInterpTo(VehicleEngineHighAudio->VolumeMultiplier, TargetHighVol, DeltaSeconds, 6.0f));
        VehicleEngineHighAudio->SetPitchMultiplier(FMath::FInterpTo(VehicleEngineHighAudio->PitchMultiplier, TargetHighPitch, DeltaSeconds, 5.0f));
    }
}

void ARiverfrontUnit::GetVehicleEngineAudioState(float& OutLowVol, float& OutLowPitch, float& OutHighVol, float& OutHighPitch) const
{
    OutLowVol = VehicleEngineLowAudio ? VehicleEngineLowAudio->VolumeMultiplier : 0.0f;
    OutLowPitch = VehicleEngineLowAudio ? VehicleEngineLowAudio->PitchMultiplier : 1.0f;
    OutHighVol = VehicleEngineHighAudio ? VehicleEngineHighAudio->VolumeMultiplier : 0.0f;
    OutHighPitch = VehicleEngineHighAudio ? VehicleEngineHighAudio->PitchMultiplier : 1.0f;
}

FVector ARiverfrontUnit::MarkerPosition() const
{
    if (IsApache())
    {
        return CombatAimPoint() + FVector(0, 0, 340);
    }
    if (IsBlackHawk())
    {
        return GetActorLocation() + FVector(0, 0, (BlackHawkAltitude + 4.9) * Centimeters);
    }
    return GetActorLocation() + FVector(0, 0, IsVehicle() ? 326 : 255);
}

void ARiverfrontUnit::SetDirectFlightWaypoint(FVector2D Waypoint)
{
    if (!IsAlive() || !IsAircraft())
    {
        return;
    }
    Path = {Waypoint};
    NextPoint = 0;
}

void ARiverfrontUnit::StopOrders()
{
    // Preserve Bravo's split flank cover when combat ends or burst finishes — only cancel incomplete crossings!
    if (bFlankTeamSplit)
    {
        if (FlankPhase == ERiverfrontFlankPhase::SmokeWait || FlankPhase == ERiverfrontFlankPhase::Crossing)
        {
            CancelFireAndManeuver();
        }
        else if (FlankPhase == ERiverfrontFlankPhase::FlankBurst)
        {
            FlankPhase = ERiverfrontFlankPhase::None;
            FlankBurstUntil = 0.0;
            FlankBurstNextVolleyAt = 0.0;
        }
        for (FRiverfrontSoldierVisual& S : Soldiers)
        {
            S.bHasAngleSlot = false;
            S.AngleSlotElevM = 0.0;
            S.AngleSlotLockUntil = 0.0;
            S.bSlotSettled = false;
            S.SlotStuckSec = 0.0;
            if (S.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ApproachMount)
            {
                S.ClimbPhase = FRiverfrontSoldierVisual::EClimbPhase::None;
            }
        }
    }
    else
    {
        ClearAttackPostureManeuver();
    }
    ++OrderRevision;
    AttackTarget = nullptr;
    bDiggingFoxhole = false;
    FoxholeFinishAt = -10.0;
    StopMoving();
    if (!IsPreparingSmokeGrenade())
    {
        CancelHandGrenadeOrder();
    }
    CancelAT4Order();
    CancelSuppressiveFire();
    bAttackRouteBlocked = false;
    CasevacTargetSquad.Reset();
    bCasevacReturning = false;
    CasevacLoadStartAt = -10.0;
    QRFTargetSquad.Reset();
}

bool ARiverfrontUnit::OrderDigFoxhole(double Now)
{
    if (!IsAlive() || !IsInfantry() || bEmbarked || !Environment)
    {
        return false;
    }
    if (!Environment->CanMoveTo(GroundPosition, 0.75f))
    {
        return false;
    }
    StopOrders();
    bDiggingFoxhole = true;
    FoxholeFinishAt = Now + 4.5;
    ++OrderRevision;
    return true;
}

bool ARiverfrontUnit::IsStackedOnBuildingWall() const
{
    if (!IsInfantry() || !Environment || IsMoving())
    {
        return false;
    }
    FBox2D Building;
    FVector2D WallNormal, AlongWall, WallCenter;
    double WallLen = 0.0;
    return Environment->FindBuildingWallNear(GroundPosition, GroundPosition, Building, WallNormal, AlongWall, WallCenter, WallLen)
        && FVector2D::DistSquared(GroundPosition, WallCenter) <= FMath::Square(FMath::Max(3.5, WallLen * 0.5 + 1.5));
}

bool ARiverfrontUnit::ConsumeBuildingBoundSupport(FVector2D& OutSmokeTarget, FVector2D& OutSuppressTarget)
{
    if (!bPendingBuildingBoundSupport)
    {
        return false;
    }
    bPendingBuildingBoundSupport = false;
    OutSmokeTarget = BuildingBoundSmokeTarget;
    OutSuppressTarget = BuildingBoundSuppressTarget;
    return true;
}

void ARiverfrontUnit::SnapPositionForDemo(FVector2D NewPos)
{
    StopOrders();
    GroundPosition = NewPos;
    const double Z = Environment ? Environment->SurfaceZ(NewPos) : 2.0;
    SetActorLocation(FVector(NewPos.X, NewPos.Y, Z) * 100.0);
    for (FRiverfrontSoldierVisual& S : Soldiers)
    {
        S.bPoseInitialized = false;
    }
}

void ARiverfrontUnit::ClampToBounds(const FBox2D& Bounds)
{
    const FBox2D Safe = Bounds.ExpandBy(-3.5);
    const FVector2D Clamped(
        FMath::Clamp(GroundPosition.X, Safe.Min.X, Safe.Max.X),
        FMath::Clamp(GroundPosition.Y, Safe.Min.Y, Safe.Max.Y));
    if (FVector2D::DistSquared(Clamped, GroundPosition) > 0.01)
    {
        StopOrders();
        GroundPosition = Clamped;
        if (Environment)
        {
            SetActorLocation(FVector(GroundPosition.X, GroundPosition.Y, Environment->SurfaceZ(GroundPosition)) * 100.0);
        }
        for (FRiverfrontSoldierVisual& S : Soldiers)
        {
            S.bWorldLocomotionInit = false;
            S.WorldVel = FVector2D::ZeroVector;
        }
    }
}

void ARiverfrontUnit::StopMoving()
{
    Path.Reset();
    NextPoint = 0;
    QueuedWaypoints.Reset();
    PendingArrivalPosture.Reset();
    bAttackMoveActive = false;
    bBoundingOverwatch = false;
    bBoundTeamMoving = false;
    if (!bFlankTeamSplit)
    {
        TeamAnchors[0] = GroundPosition;
        TeamAnchors[1] = GroundPosition;
    }
}

bool ARiverfrontUnit::OrderBuddyAid()
{
    if (!IsAlive() || !IsInfantry() || bEmbarked || !HasWoundedSoldiers())
    {
        return false;
    }
    // Never halt the entire squad's gunfire — only pause squad movement while the medic treats the casualty!
    StopMoving();
    bRenderingAid = SelectNextAidPair();
    if (bRenderingAid)
    {
        AlertUntil = FMath::Max(AlertUntil, GetWorld()->GetTimeSeconds() + 2.0);
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_BUDDY_AID_START unit=%s medic=%d patient=%d proc=%s"),
            *Callsign, AidMedicIndex, AidPatientIndex, GetAidProcedureLabel());
    }
    return bRenderingAid;
}

bool ARiverfrontUnit::SelectNextAidPair()
{
    AidMedicIndex = INDEX_NONE;
    AidPatientIndex = INDEX_NONE;
    AidProgress = 0.0;
    bAidMedicArrived = false;

    // Prioritize untreated Incapacitated (bleeding out!) soldiers first, then Limping specialists, then Limping riflemen
    int32 BestPatient = INDEX_NONE;
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        if (Soldiers[i].IsIncapacitated() && !Soldiers[i].bStabilizedAwaitingEvac
            && !Soldiers[i].bEvacuated && !Soldiers[i].bCapturedByEnemy && !Soldiers[i].bBeingDraggedByEnemy)
        {
            BestPatient = i;
            break;
        }
    }
    if (BestPatient == INDEX_NONE)
    {
        for (int32 i = 0; i < Soldiers.Num(); ++i)
        {
            if (Soldiers[i].IsLimping() && !Soldiers[i].bEvacuated && !Soldiers[i].bCapturedByEnemy)
            {
                BestPatient = i;
                if (GetSoldierSpec(i).Role != ERiverfrontSquadRole::Rifleman) break;
            }
        }
    }
    if (BestPatient == INDEX_NONE)
    {
        return false;
    }

    const FVector PatientLoc = Soldiers[BestPatient].Root->GetComponentLocation();
    double BestDistSq = TNumericLimits<double>::Max();
    int32 BestMedic = INDEX_NONE;
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        if (i == BestPatient || Soldiers[i].IsDown() || Soldiers[i].IsLimping() || Soldiers[i].bInMelee)
        {
            continue;
        }
        const double D = FVector::DistSquared2D(Soldiers[i].Root->GetComponentLocation(), PatientLoc);
        if (D < BestDistSq)
        {
            BestDistSq = D;
            BestMedic = i;
        }
    }
    // Fallback: a Limping soldier can still stabilize an Incapacitated buddy if no healthy riflemen remain
    if (BestMedic == INDEX_NONE)
    {
        for (int32 i = 0; i < Soldiers.Num(); ++i)
        {
            if (i != BestPatient && !Soldiers[i].IsDown() && !Soldiers[i].bInMelee)
            {
                BestMedic = i;
                break;
            }
        }
    }
    if (BestMedic == INDEX_NONE)
    {
        return false;
    }
    AidMedicIndex = BestMedic;
    AidPatientIndex = BestPatient;
    return true;
}

void ARiverfrontUnit::TickInjuriesAndAid(double Now, float DeltaSeconds)
{
    // Untreated Incapacitated soldiers bleed out after 32 s; stabilized US soldiers enter a 90 s Golden Hour CASEVAC window!
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        FRiverfrontSoldierVisual& S = Soldiers[i];
        if (!S.IsIncapacitated() || S.bEvacuated || S.bCapturedByEnemy)
        {
            continue;
        }
        if (S.bStabilizedAwaitingEvac)
        {
            if (S.GoldenHourDeadline > 0.0 && Now >= S.GoldenHourDeadline)
            {
                S.Health = ERiverfrontSoldierHealth::Killed;
                S.bStabilizedAwaitingEvac = false;
                S.bDown = true;
                S.DownStartHipZ = 22.0;
                S.DownStartProne = 0.0;
                S.DownAt = Now;
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_GOLDEN_HOUR_EXPIRED unit=%s soldier=%d"), *Callsign, i);
            }
            continue;
        }
        const bool bBeingTreated = bRenderingAid && AidPatientIndex == i && bAidMedicArrived;
        if (!bBeingTreated && (Now - S.DownAt) >= 32.0)
        {
            S.Health = ERiverfrontSoldierHealth::Killed;
            S.bDown = true;
            S.DownStartHipZ = 22.0;
            S.DownStartProne = 0.0;
            S.DownAt = Now;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_BLEEDOUT unit=%s soldier=%d"), *Callsign, i);
        }
    }

    // Autonomous US SOP: if any untreated wounded soldier exists and no medic is actively treating, immediately assign one!
    if (Side == ERiverfrontSide::Allied && IsInfantry() && !bRenderingAid && !IsMoving() && !IsBounding())
    {
        if (SelectNextAidPair())
        {
            bRenderingAid = true;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUTO_AID_START unit=%s medic=%d patient=%d proc=%s"),
                *Callsign, AidMedicIndex, AidPatientIndex, GetAidProcedureLabel());
        }
    }

    // If squad is executing a Buddy-Carry Extract peel-back, keep stabilized/downed buddies moving with the squad!
    if (bCasualtyPerimeterActive && CommanderIntent == ERiverfrontCommanderIntent::Extract && IsMoving())
    {
        for (int32 i = 0; i < Soldiers.Num(); ++i)
        {
            FRiverfrontSoldierVisual& S = Soldiers[i];
            if ((S.bStabilizedAwaitingEvac || S.IsIncapacitated() || S.IsKilled())
                && !S.bEvacuated && !S.bCapturedByEnemy && !S.bBeingDraggedByEnemy)
            {
                S.DownWorldPos = GroundPosition + FVector2D(-0.55, (i % 2 == 0 ? 0.45 : -0.45));
                CasualtyPerimeterCenter = GroundPosition;
            }
        }
    }

    if (!bRenderingAid)
    {
        ClearCasualtyPerimeterIfResolved();
        return;
    }
    if (!Soldiers.IsValidIndex(AidMedicIndex) || !Soldiers.IsValidIndex(AidPatientIndex)
        || Soldiers[AidMedicIndex].IsDown() || Soldiers[AidMedicIndex].bInMelee
        || !Soldiers[AidPatientIndex].IsWounded()
        || Soldiers[AidPatientIndex].bStabilizedAwaitingEvac
        || Soldiers[AidPatientIndex].bEvacuated || Soldiers[AidPatientIndex].bCapturedByEnemy
        || Soldiers[AidPatientIndex].bBeingDraggedByEnemy)
    {
        bRenderingAid = SelectNextAidPair();
        return;
    }

    const FVector MedicLoc = Soldiers[AidMedicIndex].Root->GetComponentLocation();
    const FVector PatientLoc = Soldiers[AidPatientIndex].Root->GetComponentLocation();
    const double DistM = FVector::Dist2D(MedicLoc, PatientLoc) / Centimeters;
    if (DistM <= 1.45)
    {
        bAidMedicArrived = true;
        FRiverfrontSoldierVisual& Patient = Soldiers[AidPatientIndex];
        double ProcedureSeconds = 6.2;
        if (Patient.IsLimping())
        {
            ProcedureSeconds = 4.6;
        }
        else if (Patient.InjuryType == ERiverfrontInjuryType::LimbTourniquet)
        {
            ProcedureSeconds = 6.5;
        }
        else if (Patient.InjuryType == ERiverfrontInjuryType::ChestSeal)
        {
            ProcedureSeconds = 6.8;
        }
        AidProgress += DeltaSeconds / ProcedureSeconds;
        if (AidProgress >= 0.34)
        {
            Patient.bDressingApplied = true;
        }
        if (AidProgress >= 1.0)
        {
            if (Patient.IsIncapacitated())
            {
                if (Side == ERiverfrontSide::Allied)
                {
                    // US Accountability Doctrine: Field TCCC stabilizes the soldier into a 90s Golden Hour window
                    // awaiting physical CASEVAC (Black Hawk) or QRF vehicle extraction — squad holds perimeter until evacuated!
                    Patient.bStabilizedAwaitingEvac = true;
                    Patient.bDressingApplied = true;
                    Patient.GoldenHourDeadline = Now + 90.0;
                    Patient.WoundedAt = Now;
                    Combat.Health = FMath::Min(Combat.MaxHealth, Combat.Health + 6);
                    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AID_STABILIZED_AWAITING_EVAC unit=%s soldier=%d proc=%s golden_hr=90s"),
                        *Callsign, AidPatientIndex, GetAidProcedureLabel());
                }
                else
                {
                    Patient.Health = ERiverfrontSoldierHealth::Limping;
                    Patient.bDown = false;
                    Patient.bDressingApplied = true;
                    Patient.WoundedAt = Now;
                    Combat.Health = FMath::Min(Combat.MaxHealth, Combat.Health + 8);
                }
            }
            else if (Patient.IsLimping())
            {
                // Bandaged & restored to Healthy (full firepower + specialist weapon restored!)
                Patient.Health = ERiverfrontSoldierHealth::Healthy;
                Patient.InjuryType = ERiverfrontInjuryType::None;
                Patient.bDressingApplied = false;
                Patient.bDown = false;
                Combat.Health = FMath::Min(Combat.MaxHealth, Combat.Health + 6);
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AID_HEALED unit=%s soldier=%d state=HEALTHY"), *Callsign, AidPatientIndex);
            }
            bRenderingAid = SelectNextAidPair();
        }
    }
    else
    {
        bAidMedicArrived = false;
    }
    ClearCasualtyPerimeterIfResolved();
}

bool ARiverfrontUnit::ConsumePendingAutoCasualtySmoke(FVector2D& OutCenter)
{
    if (!bPendingAutoCasualtySmoke)
    {
        return false;
    }
    bPendingAutoCasualtySmoke = false;
    OutCenter = CasualtyPerimeterCenter;
    return true;
}

int32 ARiverfrontUnit::GetAwaitingEvacCount() const
{
    int32 Count = 0;
    for (const FRiverfrontSoldierVisual& S : Soldiers)
    {
        if (S.IsIncapacitated() && !S.bEvacuated && !S.bCapturedByEnemy)
        {
            ++Count;
        }
    }
    return Count;
}

int32 ARiverfrontUnit::GetEvacuatedCount() const
{
    int32 Count = 0;
    for (const FRiverfrontSoldierVisual& S : Soldiers)
    {
        if (S.bEvacuated) ++Count;
    }
    return Count;
}

int32 ARiverfrontUnit::GetCapturedCount() const
{
    int32 Count = 0;
    for (const FRiverfrontSoldierVisual& S : Soldiers)
    {
        if (S.bCapturedByEnemy) ++Count;
    }
    return Count;
}

int32 ARiverfrontUnit::GetUnrecoveredKIACount() const
{
    int32 Count = 0;
    for (const FRiverfrontSoldierVisual& S : Soldiers)
    {
        if (S.IsKilled() && !S.bEvacuated && !S.bCapturedByEnemy) ++Count;
    }
    return Count;
}

bool ARiverfrontUnit::HasUnrecoveredCasualties() const
{
    for (const FRiverfrontSoldierVisual& S : Soldiers)
    {
        if ((S.IsIncapacitated() || S.IsKilled()) && !S.bEvacuated && !S.bCapturedByEnemy && !S.bBeingDraggedByEnemy)
        {
            return true;
        }
    }
    return false;
}

double ARiverfrontUnit::GetMostUrgentCasualtyTimeRemaining(double Now) const
{
    double BestRem = 999.0;
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        const double Rem = GetSoldierCasualtyTimeRemaining(i, Now);
        if (Rem >= 0.0)
        {
            BestRem = FMath::Min(BestRem, Rem);
        }
    }
    return (BestRem < 900.0) ? BestRem : -1.0;
}

double ARiverfrontUnit::GetSoldierCasualtyTimeRemaining(int32 Index, double Now) const
{
    if (!Soldiers.IsValidIndex(Index))
    {
        return -1.0;
    }
    const FRiverfrontSoldierVisual& S = Soldiers[Index];
    if (!S.IsIncapacitated() || S.bEvacuated || S.bCapturedByEnemy)
    {
        return -1.0;
    }
    return S.bStabilizedAwaitingEvac
        ? FMath::Max(0.0, S.GoldenHourDeadline - Now)
        : FMath::Max(0.0, 32.0 - (Now - S.DownAt));
}

void ARiverfrontUnit::HoldCasualtyTimersDuringEvac(float DeltaSeconds)
{
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    for (FRiverfrontSoldierVisual& S : Soldiers)
    {
        if (!S.IsIncapacitated() || S.bEvacuated || S.bCapturedByEnemy)
        {
            continue;
        }
        if (S.bStabilizedAwaitingEvac && S.GoldenHourDeadline > 0.0)
        {
            S.GoldenHourDeadline = FMath::Min(S.GoldenHourDeadline + DeltaSeconds, Now + 90.0);
        }
        else
        {
            S.DownAt = FMath::Min(S.DownAt + DeltaSeconds, Now);
        }
    }
}

int32 ARiverfrontUnit::FindFirstUnrecoveredCasualtyIndex() const
{
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        const FRiverfrontSoldierVisual& S = Soldiers[i];
        if ((S.IsIncapacitated() || S.IsKilled()) && !S.bEvacuated && !S.bCapturedByEnemy && !S.bBeingDraggedByEnemy)
        {
            return i;
        }
    }
    return INDEX_NONE;
}

FVector2D ARiverfrontUnit::GetSoldierDownWorldPos(int32 Index) const
{
    if (!Soldiers.IsValidIndex(Index))
    {
        return GroundPosition;
    }
    return Soldiers[Index].IsDown() ? Soldiers[Index].DownWorldPos : GetSoldierWorldPos2D(Index);
}

void ARiverfrontUnit::SetSoldierBeingDragged(int32 Index, bool bDragged, FVector2D NewWorldPos)
{
    if (!Soldiers.IsValidIndex(Index))
    {
        return;
    }
    FRiverfrontSoldierVisual& S = Soldiers[Index];
    if (bDragged && !S.bBeingDraggedByEnemy && S.DragOriginalPos.IsNearlyZero())
    {
        S.DragOriginalPos = S.DownWorldPos;
    }
    S.bBeingDraggedByEnemy = bDragged;
    if (bDragged)
    {
        S.DownWorldPos = NewWorldPos;
        S.WorldPos = NewWorldPos;
        if (S.Root && Environment)
        {
            const double Z = Environment->SurfaceZ(NewWorldPos);
            S.Root->SetWorldLocation(FVector(NewWorldPos.X * Centimeters, NewWorldPos.Y * Centimeters, Z * Centimeters));
        }
    }
}

void ARiverfrontUnit::SetSoldierDraggingBody(int32 Index, bool bDragging, FVector2D MovePos, double FacingYaw)
{
    if (!Soldiers.IsValidIndex(Index))
    {
        return;
    }
    FRiverfrontSoldierVisual& S = Soldiers[Index];
    S.bDraggingEnemyBody = bDragging;
    if (bDragging)
    {
        S.WorldPos = MovePos;
        S.WorldYaw = FacingYaw;
        const FVector Loc3 = GetActorQuat().UnrotateVector(FVector(MovePos.X - GroundPosition.X, MovePos.Y - GroundPosition.Y, 0.0));
        S.Placement = FVector2D(Loc3.X, Loc3.Y);
    }
}

void ARiverfrontUnit::MarkSoldierCaptured(int32 Index, double Now)
{
    if (!Soldiers.IsValidIndex(Index))
    {
        return;
    }
    FRiverfrontSoldierVisual& S = Soldiers[Index];
    if (S.bCapturedByEnemy)
    {
        return;
    }
    S.bCapturedByEnemy = true;
    S.bBeingDraggedByEnemy = false;
    S.bStabilizedAwaitingEvac = false;
    S.Health = ERiverfrontSoldierHealth::Killed;
    S.bDown = true;
    if (S.Root) S.Root->SetVisibility(false, true);
    if (S.BloodPoolProp) S.BloodPoolProp->SetVisibility(false, true);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_ACCOUNTABILITY_CAPTURED unit=%s soldier=%d t=%.2f"), *Callsign, Index, Now);
    ClearCasualtyPerimeterIfResolved();
}

int32 ARiverfrontUnit::EvacuateCasualties(double Now)
{
    int32 Evacuated = 0;
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        FRiverfrontSoldierVisual& S = Soldiers[i];
        if ((S.IsIncapacitated() || S.IsKilled()) && !S.bEvacuated && !S.bCapturedByEnemy && !S.bBeingDraggedByEnemy)
        {
            S.bEvacuated = true;
            S.bStabilizedAwaitingEvac = false;
            S.bBeingDraggedByEnemy = false;
            if (S.Root) S.Root->SetVisibility(false, true);
            ++Evacuated;
        }
    }
    bRenderingAid = false;
    AidMedicIndex = INDEX_NONE;
    AidPatientIndex = INDEX_NONE;
    ClearCasualtyPerimeterIfResolved();
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_CASUALTY_EVACUATED unit=%s count=%d t=%.2f"), *Callsign, Evacuated, Now);
    return Evacuated;
}

void ARiverfrontUnit::TriggerAutonomousCasualtyDrill(FVector2D CasualtyPos, double Now)
{
    if (Side != ERiverfrontSide::Allied || !IsInfantry() || !IsAlive())
    {
        return;
    }
    const bool bNewlyTriggered = !bCasualtyPerimeterActive;
    bCasualtyPerimeterActive = true;
    if (bNewlyTriggered)
    {
        // Lock the Casualty Collection Point (CCP) around the initial casualty so subsequent hits do not shift the LZ/perimeter anchor!
        CasualtyPerimeterCenter = CasualtyPos;
    }
    // Mission automatically flips from Press Objective -> Defend & Save the Soldier!
    // Halt forward movement (without canceling weapons!) and immediately dispatch auto-aid + auto-smoke!
    if (CommanderIntent != ERiverfrontCommanderIntent::Extract)
    {
        Path.Reset();
        NextPoint = 0;
        bBoundingOverwatch = false;
        bBoundTeamMoving = false;
    }
    if (!bRenderingAid && SelectNextAidPair())
    {
        bRenderingAid = true;
    }
    if (bNewlyTriggered)
    {
        bPendingAutoCasualtySmoke = true;
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MAN_DOWN_DRILL unit=%s pos=(%.1f,%.1f) aid=%d"),
            *Callsign, CasualtyPos.X, CasualtyPos.Y, bRenderingAid ? 1 : 0);
    }
}

void ARiverfrontUnit::ClearCasualtyPerimeterIfResolved()
{
    if (bCasualtyPerimeterActive && !HasUnrecoveredCasualties())
    {
        bCasualtyPerimeterActive = false;
        if (CommanderIntent == ERiverfrontCommanderIntent::Extract)
        {
            CommanderIntent = ERiverfrontCommanderIntent::Hold;
        }
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_PERIMETER_CLEARED unit=%s"), *Callsign);
    }
}

bool ARiverfrontUnit::OrderQRFRescue(ARiverfrontUnit& CasualtySquad)
{
    if (!IsAlive() || !(IsHumvee() || (IsVehicle() && !IsAircraft() && !IsTechnical()))
        || Side != CasualtySquad.Side || !CasualtySquad.HasUnrecoveredCasualties())
    {
        return false;
    }
    QRFTargetSquad = &CasualtySquad;
    const FVector2D PerimPos = CasualtySquad.IsInCasualtyPerimeter()
        ? CasualtySquad.GetCasualtyPerimeterCenter() : CasualtySquad.GetGroundPosition();
    const FVector2D Dir = (GroundPosition - PerimPos).GetSafeNormal();
    const FVector2D Rally = PerimPos + (Dir.IsNearlyZero() ? FVector2D(-1.0, 0.0) : Dir) * 4.5;
    AttackTarget = nullptr;
    PlanMove((Environment && Environment->CanMoveTo(Rally, 0.8f)) ? Rally : PerimPos);
    ++OrderRevision;
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_QRF_DISPATCHED qrf=%s target_squad=%s"), *Callsign, *CasualtySquad.GetCallsign());
    return true;
}

const TCHAR* ARiverfrontUnit::GetAidProcedureLabel() const
{
    if (!bRenderingAid || !Soldiers.IsValidIndex(AidPatientIndex))
    {
        return TEXT("AID");
    }
    switch (Soldiers[AidPatientIndex].InjuryType)
    {
    case ERiverfrontInjuryType::LimbTourniquet: return TEXT("TOURNIQUET");
    case ERiverfrontInjuryType::ChestSeal: return TEXT("CHEST SEAL");
    case ERiverfrontInjuryType::FieldBandage: return TEXT("BANDAGE");
    default: return TEXT("BANDAGE");
    }
}

FVector ARiverfrontUnit::SoldierWorldMarker(int32 Index) const
{
    if (!Soldiers.IsValidIndex(Index) || !Soldiers[Index].Root)
    {
        return MarkerPosition();
    }
    return Soldiers[Index].Root->GetComponentLocation() + FVector(0.0, 0.0, 125.0);
}

bool ARiverfrontUnit::IsAnySoldierInMelee() const
{
    for (const FRiverfrontSoldierVisual& S : Soldiers)
    {
        if (S.bInMelee && !S.IsDown())
        {
            return true;
        }
    }
    return false;
}

bool ARiverfrontUnit::HasFreeNonMeleeSoldiers() const
{
    if (!IsInfantry())
    {
        return IsAlive();
    }
    for (const FRiverfrontSoldierVisual& S : Soldiers)
    {
        if (!S.IsDown() && !S.bInMelee)
        {
            return true;
        }
    }
    return false;
}

bool ARiverfrontUnit::IsEnemySoldierSafeToTarget(int32 EnemyIdx, FVector2D ShooterPos, const ARiverfrontUnit& AttackerSquad) const
{
    if (!IsInfantry() || !Soldiers.IsValidIndex(EnemyIdx))
    {
        return false;
    }
    const FRiverfrontSoldierVisual& S = Soldiers[EnemyIdx];
    if (S.IsDown() || S.bInMelee || S.bEvacuated || S.bCapturedByEnemy)
    {
        return false;
    }
    const FVector2D EnemyPos = GetSoldierWorldPos2D(EnemyIdx);
    if (!WindowFaces(EnemyIdx, ShooterPos))
    {
        return false;
    }
    const FVector2D ShotVec = EnemyPos - ShooterPos;
    const double ShotLenSq = ShotVec.SizeSquared();
    for (int32 f = 0; f < AttackerSquad.GetSoldierCount(); ++f)
    {
        if (AttackerSquad.IsSoldierDown(f) || !AttackerSquad.IsSoldierInMelee(f))
        {
            continue;
        }
        const FVector2D FPos = AttackerSquad.GetSoldierWorldPos2D(f);
        if (FVector2D::DistSquared(EnemyPos, FPos) < FMath::Square(2.0))
        {
            return false;
        }
        if (ShotLenSq > 0.25 && FVector2D::DistSquared(ShooterPos, FPos) > 0.35)
        {
            const double T = FMath::Clamp(FVector2D::DotProduct(FPos - ShooterPos, ShotVec) / ShotLenSq, 0.0, 1.0);
            const FVector2D Closest = ShooterPos + ShotVec * T;
            if (FVector2D::DistSquared(FPos, Closest) < FMath::Square(1.35))
            {
                return false;
            }
        }
    }
    return true;
}

int32 ARiverfrontUnit::FindSafeFireTargetSoldier(FVector2D ShooterPos, const ARiverfrontUnit& AttackerSquad) const
{
    if (!IsInfantry())
    {
        return INDEX_NONE;
    }
    int32 BestIdx = INDEX_NONE;
    double BestDistSq = TNumericLimits<double>::Max();
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        if (!IsEnemySoldierSafeToTarget(i, ShooterPos, AttackerSquad))
        {
            continue;
        }
        const double D2 = FVector2D::DistSquared(ShooterPos, GetSoldierWorldPos2D(i));
        if (D2 < BestDistSq)
        {
            BestDistSq = D2;
            BestIdx = i;
        }
    }
    return BestIdx;
}

FVector2D ARiverfrontUnit::GetSoldierWorldPos2D(int32 Index) const
{
    if (!Soldiers.IsValidIndex(Index))
    {
        return GroundPosition;
    }
    const FRiverfrontSoldierVisual& S = Soldiers[Index];
    if (S.bWorldLocomotionInit)
    {
        return S.WorldPos;
    }
    if (S.Root)
    {
        const FVector Loc = S.Root->GetComponentLocation();
        return FVector2D(Loc.X / Centimeters, Loc.Y / Centimeters);
    }
    return GroundPosition;
}

FVector ARiverfrontUnit::GetSoldierSidearmMuzzleWorld(int32 Index) const
{
    if (Soldiers.IsValidIndex(Index) && Soldiers[Index].MeleeSidearmProp)
    {
        // Local (+25 cm, 0, +2.6 cm) is the exact barrel tip of MeleeSidearmProp in world space!
        return Soldiers[Index].MeleeSidearmProp->GetComponentTransform().TransformPosition(FVector(25.0, 0.0, 2.6));
    }
    const FVector2D P = GetSoldierWorldPos2D(Index);
    const double Z = Environment ? Environment->SurfaceZ(P) : 0.0;
    return FVector(P.X * Centimeters, P.Y * Centimeters, (Z + 1.10) * Centimeters);
}

void ARiverfrontUnit::StartSoldierMelee(int32 Index, ERiverfrontMeleeStyle Style, bool bOnBottom, bool bWinner,
    FVector2D FightPos, double FacingYaw, double Now, double Duration)
{
    if (!Soldiers.IsValidIndex(Index) || Soldiers[Index].IsDown())
    {
        return;
    }
    FRiverfrontSoldierVisual& S = Soldiers[Index];
    S.bInMelee = true;
    S.bMeleeContact = false;
    S.bMeleeOnBottom = bOnBottom;
    S.bMeleeWinner = bWinner;
    S.bMeleeRescuer = false;
    S.MeleeStyle = Style;
    S.MeleeRescueStyle = ERiverfrontMeleeRescueStyle::None;
    S.MeleeStartAt = Now;
    S.MeleeEndAt = Now + FMath::Max(0.8, Duration);
    S.MeleeWorldPos = FightPos;
    S.MeleeFacingYaw = FacingYaw;
    S.bVaulting = false;
    AlertUntil = FMath::Max(AlertUntil, S.MeleeEndAt + 2.5);
}

void ARiverfrontUnit::StartSoldierMeleeRescue(int32 Index, ERiverfrontMeleeRescueStyle RescueStyle,
    FVector2D RescuePos, double FacingYaw, double Now, double Duration, bool bTargetOnGround)
{
    if (!Soldiers.IsValidIndex(Index) || Soldiers[Index].IsDown())
    {
        return;
    }
    FRiverfrontSoldierVisual& S = Soldiers[Index];
    S.bInMelee = true;
    S.bMeleeContact = false;
    S.bMeleeOnBottom = false;
    S.bMeleeWinner = true;
    S.bMeleeRescuer = true;
    S.bMeleeRescueExecuting = false;
    S.bMeleeRescueTargetGround = bTargetOnGround;
    S.MeleeStyle = ERiverfrontMeleeStyle::GroundGrapple;
    S.MeleeRescueStyle = RescueStyle;
    S.MeleeStartAt = Now;
    S.MeleeEndAt = Now + FMath::Max(0.8, Duration);
    S.MeleeRescueExecStartAt = -10.0;
    S.MeleeWorldPos = RescuePos;
    S.MeleeFacingYaw = FacingYaw;
    S.bVaulting = false;
    AlertUntil = FMath::Max(AlertUntil, S.MeleeEndAt + 2.5);
}

void ARiverfrontUnit::UpdateSoldierMeleeRescueTarget(int32 Index, FVector2D RescuePos, double FacingYaw,
    bool bExecuting, double Now, double ExecDuration, bool bTargetOnGround)
{
    if (!Soldiers.IsValidIndex(Index) || !Soldiers[Index].bInMelee)
    {
        return;
    }
    FRiverfrontSoldierVisual& S = Soldiers[Index];
    S.MeleeWorldPos = RescuePos;
    S.MeleeFacingYaw = FacingYaw;
    S.bMeleeRescueTargetGround = bTargetOnGround;
    if (bExecuting && !S.bMeleeRescueExecuting)
    {
        S.bMeleeRescueExecuting = true;
        S.MeleeRescueExecStartAt = Now;
        S.MeleeEndAt = Now + FMath::Max(0.5, ExecDuration);
    }
    else if (!bExecuting)
    {
        S.MeleeEndAt = FMath::Max(S.MeleeEndAt, Now + 1.5);
    }
}

void ARiverfrontUnit::UpdateSoldierMeleeWinner(int32 Index, bool bWinner)
{
    if (Soldiers.IsValidIndex(Index))
    {
        Soldiers[Index].bMeleeWinner = bWinner;
    }
}

void ARiverfrontUnit::EndSoldierMelee(int32 Index, bool bKillSoldier, FVector2D KnockDir, double Now)
{
    if (!Soldiers.IsValidIndex(Index))
    {
        return;
    }
    FRiverfrontSoldierVisual& S = Soldiers[Index];
    const bool bWasGround = (S.MeleeStyle == ERiverfrontMeleeStyle::GroundGrapple);
    S.bInMelee = false;
    S.bMeleeContact = false;
    S.bMeleeRescuer = false;
    S.bMeleeRescueExecuting = false;
    S.MeleeRescueStyle = ERiverfrontMeleeRescueStyle::None;
    if (!bKillSoldier || S.IsDown())
    {
        return;
    }

    S.Health = ERiverfrontSoldierHealth::Killed;
    S.bDown = true;
    // Start collapse immediately on the kill frame (skip 0.14 s standing recoil delay so headshots/stabs drop instantly!)
    S.DownAt = Now - 0.14;
    S.WoundedAt = Now - 0.14;
    S.DownWorldPos = S.bWorldLocomotionInit ? S.WorldPos : S.MeleeWorldPos;
    S.DownYaw = S.WorldYaw;
    S.DownStartHipZ = bWasGround ? 15.0 : 82.0;
    S.DownStartProne = bWasGround ? 0.9 : 0.0;
    S.DownSideSign = FMath::RandBool() ? 1.0 : -1.0;
    S.KnockbackDir = KnockDir.IsNearlyZero() ? FVector2D(1.0, 0.0) : KnockDir.GetSafeNormal();
    S.DeathStyle = FMath::RandHelper(3);
    S.bKilledByBlast = false;
    S.bHasBloodPool = true;
    S.BloodPoolWorldPos = S.DownWorldPos;
    S.BloodPoolYaw = FMath::FRandRange(0.0f, 360.0f);
    S.BloodPoolScale = 0.85;
    S.InjuryType = ERiverfrontInjuryType::ChestSeal;
    S.bDressingApplied = false;

    const int32 PerSoldierHp = FMath::Max(1, FMath::RoundToInt(double(Combat.MaxHealth) / FMath::Max(1, Soldiers.Num())));
    const int32 AliveLeft = GetLivingSoldierCount();
    const int32 DamageToApply = (AliveLeft <= 0) ? Combat.Health : FMath::Min(Combat.Health - 1, PerSoldierHp);
    if (DamageToApply > 0)
    {
        Combat.ApplyDamage(DamageToApply);
    }
    if (AliveLeft <= 0 || !Combat.IsAlive())
    {
        Combat.ApplyDamage(Combat.Health);
        // CRITICAL: set DefeatedAt so Tick() runs AnimateSquad() for 2.4 s and lets the final slain fighter collapse!
        DefeatedAt = Now;
        StopOrders();
    }
    else if (Side == ERiverfrontSide::Allied && IsInfantry())
    {
        TriggerAutonomousCasualtyDrill(S.DownWorldPos, Now);
    }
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
    bHasOrderedCoverFacing = false;
    bOrderedNaturalCover = false;
    OrderedCoverFacingDir = FVector2D::ZeroVector;
    AttackTarget = &Target;
    NextAttackPlanAt = 0.0;
    return true;
}

bool ARiverfrontUnit::CanDirectFire(const ARiverfrontUnit& Target) const
{
    if (IsTechnical() && (TechnicalDamage.bGunnerDown || TechnicalDamage.bCatastrophicKill))
    {
        return false;
    }
    return !IsMortar() && IsAlive() && Target.IsAlive() && IsOpponent(Target) && CanFireFrom(GroundPosition, Target);
}

bool ARiverfrontUnit::CanFireFrom(FVector2D From, const ARiverfrontUnit& Target) const
{
    if (bEmbarked || Target.bEmbarked || Target.IsWiped() || (IsHumvee() && !Riverfront40mmInRange(From, Target.GroundPosition)))
    {
        return false;
    }
    if (IsSniperTeam())
    {
        if (!HasLivingSniperShooter())
        {
            // While marksman is down, surviving spotter can still engage with M4A1/AK-47 at very close range
            const double DistM = FVector2D::Distance(From, Target.GroundPosition) * RiverfrontTacticalMetresPerUnit;
            if (!HasLivingSpotter() || !RiverfrontSpotterCanProvideCloseFire(DistM))
            {
                return false;
            }
        }
    }
    // Prototype target classes: the DShK & DShK Technical are the dedicated aircraft threats.
    if (Target.IsApache() && !IsDShK() && !IsTechnical())
    {
        return false;
    }
    if (IsDShK())
    {
        const FVector2D To = Target.GroundPosition - From;
        const double Yaw = FVector(To.X, To.Y, 0).Rotation().Yaw;
        if (FMath::Abs(FRotator::NormalizeAxis(Yaw - GetActorRotation().Yaw)) > 80.0)
        {
            return false;
        }
    }
    auto EyeOffsetM = [this](const ARiverfrontUnit& U, FVector2D Pos) -> double
    {
        if (U.IsAircraft())
        {
            return FMath::Max(12.0, U.GetActorLocation().Z / Centimeters - Environment->SurfaceZ(Pos));
        }
        if (U.IsGarrisoned()) return U.HouseFloorZ - Environment->SurfaceZ(Pos) + 1.55;
        return U.IsVehicle() ? 2.2 : 1.65;
    };
    const double SrcEye = EyeOffsetM(*this, From);
    const double TgtEye = EyeOffsetM(Target, Target.GroundPosition);

    if ((IsDShK() || IsTechnical()) && Target.IsAircraft())
    {
        // Unstabilized iron-sighted 12.7 mm DShK AA effective range against fast-moving aircraft is <= 95 m
        const double EffectiveAARange = FMath::Min(static_cast<double>(Combat.Range), 95.0);
        return FVector2D::DistSquared(From, Target.GroundPosition) <= FMath::Square(EffectiveAARange)
            && Environment->HasClearShot(From, Target.GroundPosition, SrcEye, TgtEye);
    }
    if (IsAircraft())
    {
        return FVector2D::DistSquared(From, Target.GroundPosition) <= FMath::Square(Combat.Range)
            && Environment->HasClearShot(From, Target.GroundPosition, SrcEye, TgtEye);
    }
    // Smoke degrades accuracy in ApplyCombatDamage rather than acting as a bulletproof wall — infantry CAN shoot through smoke!
    if (FVector2D::DistSquared(From, Target.GroundPosition) > FMath::Square(Combat.Range))
    {
        return false;
    }
    if (Environment->HasClearShot(From, Target.GroundPosition, SrcEye, TgtEye))
    {
        return true;
    }
    // Unify squad firing gate with individual soldier LOS: if the empty center anchor is behind a corner/wall
    // while individual soldiers have stepped out with a clear firing lane, let those clear shooters engage!
    if (IsInfantry() && !Soldiers.IsEmpty() && From.Equals(GroundPosition, 0.05))
    {
        const double TacticalDistM = FVector2D::Distance(From, Target.GroundPosition) * RiverfrontTacticalMetresPerUnit;
        for (int32 i = 0; i < Soldiers.Num(); ++i)
        {
            if (Soldiers[i].IsDown() || Soldiers[i].bEvacuated || Soldiers[i].bCapturedByEnemy || Soldiers[i].bInMelee)
            {
                continue;
            }
            const ERiverfrontSquadWeapon W = GetSoldierActiveWeapon(i);
            if (W == ERiverfrontSquadWeapon::RPG || W == ERiverfrontSquadWeapon::LeupoldScope || W == ERiverfrontSquadWeapon::Binoculars)
            {
                continue;
            }
            if (IsSniperTeam() && GetSoldierSpec(i).Role == ERiverfrontSquadRole::Spotter && !bSpotterPickedUpSniperRifle
                && !RiverfrontSpotterCanProvideCloseFire(TacticalDistM))
            {
                continue;
            }
            if (CanSoldierFireAt(i, Target))
            {
                return true;
            }
        }
    }
    return false;
}

bool ARiverfrontUnit::RepositionHumveeToStandoff(const ARiverfrontUnit& Threat, double Now)
{
    if (!IsHumvee() || !IsAlive() || bEmbarked || !Environment || IsMoving() || Now < NextAttackPlanAt)
    {
        return false;
    }
    NextAttackPlanAt = Now + 1.25;
    const FVector2D TargetPos = Threat.GroundPosition;
    const FVector2D Delta = GroundPosition - TargetPos;
    const double CurDist = Delta.Size();
    const FVector2D Away = CurDist > 0.5 ? (Delta / CurDist) : FVector2D(-1.0, 0.0);
    const FBox2D Bounds = Environment->GetPlayableBounds();

    // If already past 40m min arming range (just LOS-blocked by cover/tree), try short lateral firing-lane nudges first!
    if (CurDist >= Riverfront40mmMinRange + 6.0)
    {
        const FVector2D LatDir(-Away.Y, Away.X);
        for (const double Lat : { 10.0, -10.0, 18.0, -18.0, 26.0, -26.0 })
        {
            for (const double Back : { 0.0, 8.0, -6.0 })
            {
                const FVector2D Spot = GroundPosition + LatDir * Lat + Away * Back;
                if (Bounds.IsInside(Spot) && CanFireFrom(Spot, Threat) && PlanMove(Spot))
                {
                    bAttackRouteBlocked = false;
                    return true;
                }
            }
        }
    }

    // Inside Mk 19 40m minimum arming dead-zone (or lateral nudges blocked): displace cleanly to 62-96m standoff with clear LOS
    for (const double Dist : { 62.0, 78.0, 96.0 })
    {
        for (const double Angle : { 0.0, -25.0, 25.0, -55.0, 55.0, -90.0, 90.0 })
        {
            const FVector2D Spot = TargetPos + Away.GetRotated(Angle) * Dist;
            if (Bounds.IsInside(Spot) && CanFireFrom(Spot, Threat) && PlanMove(Spot))
            {
                bAttackRouteBlocked = false;
                return true;
            }
        }
    }
    return false;
}

void ARiverfrontUnit::ResetRoleDefaultConstraints()
{
    Constraints = {};
    if (IsSniperTeam())
    {
        Constraints.LeashRadiusM = 38.0;
        Constraints.PullbackThreatM = 115.0;
        Constraints.bAllowLocalFlank = true;
        Constraints.bAllowAutoOrdnance = true;
        Constraints.TargetPriority = ERiverfrontTargetPriority::Heavy;
        Constraints.DoctrineName = TEXT("overwatch");
    }
    else if (IsTaskForceCommander())
    {
        Constraints.LeashRadiusM = 18.0;
        Constraints.PullbackThreatM = 120.0;
        Constraints.bAllowLocalFlank = false;
        Constraints.bAllowAutoOrdnance = true;
        Constraints.TargetPriority = ERiverfrontTargetPriority::Any;
        Constraints.DoctrineName = TEXT("hq_rear");
    }
    else if (IsHumvee() || Type == ERiverfrontUnitType::Armor)
    {
        Constraints.LeashRadiusM = 45.0;
        Constraints.PullbackThreatM = 45.0;
        Constraints.bAllowLocalFlank = true;
        Constraints.bAllowAutoOrdnance = true;
        Constraints.TargetPriority = ERiverfrontTargetPriority::Heavy;
        Constraints.DoctrineName = TEXT("escort");
    }
    else
    {
        Constraints.LeashRadiusM = 28.0;
        Constraints.PullbackThreatM = 0.0;
        Constraints.bAllowLocalFlank = true;
        Constraints.bAllowAutoOrdnance = true;
        Constraints.TargetPriority = ERiverfrontTargetPriority::Any;
        Constraints.DoctrineName = TEXT("tactical");
    }
}

void ARiverfrontUnit::SetTacticalConstraints(const FRiverfrontTacticalConstraints& InConstraints)
{
    Constraints.LeashRadiusM = FMath::Clamp(InConstraints.LeashRadiusM, 0.0, 65.0);
    Constraints.PullbackThreatM = FMath::Clamp(InConstraints.PullbackThreatM, 0.0, 180.0);
    Constraints.bAllowLocalFlank = InConstraints.bAllowLocalFlank;
    Constraints.bAllowAutoOrdnance = InConstraints.bAllowAutoOrdnance;
    Constraints.TargetPriority = InConstraints.TargetPriority;
    if (!InConstraints.DoctrineName.IsEmpty())
    {
        Constraints.DoctrineName = InConstraints.DoctrineName;
    }
}

bool ARiverfrontUnit::AutoPullbackFromThreat(const ARiverfrontUnit& Threat, double Now, FVector2D& OutDest)
{
    if (!IsAlive() || !IsInfantry() || IsMortar() || bEmbarked || !Environment
        || bBoundingOverwatch || IsPinned(Now) || bRenderingAid || bDiggingFoxhole
        || IsAnySoldierInMelee() || Constraints.PullbackThreatM <= 1.0 || Now < NextAutoPullbackAt)
    {
        return false;
    }
    const FVector2D ThreatPos = Threat.GroundPosition;
    const double CurDist = FVector2D::Distance(GroundPosition, ThreatPos);
    if (CurDist > Constraints.PullbackThreatM)
    {
        return false;
    }
    // If already moving cleanly away from the threat, don't interrupt!
    if (IsMoving())
    {
        const FVector2D MoveDir = (GetDestination() - GroundPosition).GetSafeNormal();
        const FVector2D AwayDir = (GroundPosition - ThreatPos).GetSafeNormal();
        if (!MoveDir.IsNearlyZero() && FVector2D::DotProduct(MoveDir, AwayDir) > 0.35
            && FVector2D::Distance(GetDestination(), ThreatPos) > Constraints.PullbackThreatM + 15.0)
        {
            return false;
        }
    }

    NextAutoPullbackAt = Now + 10.0;
    const FVector2D Away = (GroundPosition - ThreatPos).GetSafeNormal();
    const FVector2D SafeAway = Away.IsNearlyZero() ? FVector2D(-1.0, 0.0) : Away;
    const FBox2D Bounds = Environment->GetPlayableBounds();
    const bool bSniper = IsSniperTeam();
    const double TargetStandoff = FMath::Max(Constraints.PullbackThreatM + 35.0, bSniper ? 165.0 : 155.0);
    const double BaseZ = Environment->SurfaceZ(GroundPosition);

    FVector2D BestSpot = FVector2D::ZeroVector;
    double BestScore = -1e9;
    for (const double StepM : { 45.0, 62.0, 80.0 })
    {
        for (const double AngDeg : { 0.0, -25.0, 25.0, -52.0, 52.0 })
        {
            const FVector2D Cand = GroundPosition + SafeAway.GetRotated(AngDeg) * StepM;
            if (!Bounds.IsInside(Cand) || !Environment->CanMoveTo(Cand, 0.45f)) continue;
            const double DistT = FVector2D::Distance(Cand, ThreatPos);
            if (DistT <= CurDist + 18.0) continue;
            double Score = 60.0 - FMath::Abs(DistT - TargetStandoff) * 0.35 - FMath::Abs(AngDeg) * 0.25;
            if (Environment->IsInDirectionalCover(Cand, ThreatPos)) Score += 32.0;
            ERiverfrontConcealmentType ConcType;
            float DetMult = 1.0f, AimMult = 1.0f;
            if (Environment->EvaluateConcealment(Cand, ConcType, DetMult, AimMult) && ConcType != ERiverfrontConcealmentType::SmokeScreen)
            {
                Score += (1.0 - DetMult) * 35.0;
            }
            if (bSniper)
            {
                Score += (Environment->SurfaceZ(Cand) - BaseZ) * 14.0;
                if (Environment->HasClearShot(Cand, ThreatPos, 0.65, 1.45)) Score += 26.0;
            }
            if (Score > BestScore)
            {
                BestScore = Score;
                BestSpot = Cand;
            }
        }
    }
    if (BestScore <= -1e8 || !OrderMove(BestSpot))
    {
        return false;
    }
    OrderedHoldAnchor = BestSpot;
    bHasOrderedHoldAnchor = true;
    OutDest = BestSpot;
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUTO_PULLBACK unit=%s doctrine=%s threat=%s dist=%.0fm limit=%.0fm -> (%.1f,%.1f)"),
        *Callsign, *Constraints.DoctrineName, *Threat.Callsign, CurDist, Constraints.PullbackThreatM, BestSpot.X, BestSpot.Y);
    return true;
}

bool ARiverfrontUnit::RepositionToLocalFiringAngle(const ARiverfrontUnit& Threat, double Now)
{
    if (!IsAlive() || !IsInfantry() || IsMortar() || IsTaskForceCommander() || bEmbarked || !Environment
        || IsMoving() || bBoundingOverwatch || IsPinned(Now) || bRenderingAid || bDiggingFoxhole
        || Now < NextLocalLosShiftAt)
    {
        return false;
    }
    if (Constraints.LeashRadiusM < 5.0)
    {
        return false; // Strict hold doctrine (leash=0m) — hold exact ordered spot!
    }
    if (AttackPosture == ERiverfrontAttackPosture::Stealth || AttackPosture == ERiverfrontAttackPosture::Defensive)
    {
        return false;
    }
    if (CanDirectFire(Threat))
    {
        return false;
    }
    NextLocalLosShiftAt = Now + 6.5;

    const bool bSniper = IsSniperTeam();
    const FVector2D Anchor = bHasOrderedHoldAnchor ? OrderedHoldAnchor : GroundPosition;
    const FVector2D TargetPos = Threat.GroundPosition;
    const FBox2D Bounds = Environment->GetPlayableBounds();
    const double MaxShiftM = Constraints.bAllowLocalFlank
        ? FMath::Clamp(Constraints.LeashRadiusM, 7.0, 52.0)
        : FMath::Clamp(Constraints.LeashRadiusM, 7.0, 18.0);
    const double MinSafeDistM = bSniper ? FMath::Max(110.0, Constraints.PullbackThreatM) : 35.0;
    const double MaxRangeM = bSniper ? 430.0 : 215.0;
    const double BaseZ = Environment->SurfaceZ(GroundPosition);

    FVector2D BestSpot = FVector2D::ZeroVector;
    double BestScore = -1e9;
    const double Radii[] = { 7.0, 14.0, 22.0, 30.0, 38.0, 46.0 };
    for (const double R : Radii)
    {
        if (R > MaxShiftM) continue;
        for (int32 k = 0; k < 16; ++k)
        {
            const double Ang = (2.0 * PI * k) / 16.0;
            const FVector2D Cand = Anchor + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * R;
            if (!Bounds.IsInside(Cand) || !Environment->CanMoveTo(Cand, 0.45f)) continue;
            const double DistToTarget = FVector2D::Distance(Cand, TargetPos);
            if (DistToTarget < MinSafeDistM || DistToTarget > MaxRangeM) continue;
            if (!CanFireFrom(Cand, Threat)) continue;
            // For snipers, also verify true prone muzzle sightline (0.65m eye height) so they don't settle behind a berm!
            if (bSniper && !Environment->HasClearShot(Cand, TargetPos, 0.65, 1.45)) continue;

            const double TravelM = FVector2D::Distance(Cand, GroundPosition);
            const double ElevDelta = Environment->SurfaceZ(Cand) - BaseZ;
            double Score = 80.0 - TravelM * 1.15 - R * 0.45 + ElevDelta * (bSniper ? 18.0 : 8.0);
            ERiverfrontConcealmentType ConcType;
            float DetMult = 1.0f, AimMult = 1.0f;
            if (Environment->EvaluateConcealment(Cand, ConcType, DetMult, AimMult) && ConcType != ERiverfrontConcealmentType::SmokeScreen)
            {
                Score += (1.0 - DetMult) * (bSniper ? 42.0 : 24.0);
            }
            if (!bSniper && Environment->IsInDirectionalCover(Cand, TargetPos))
            {
                Score += 28.0;
            }
            if (bSniper)
            {
                // Ideal M40 standoff band: 150-290m
                Score -= FMath::Abs(DistToTarget - 210.0) * 0.14;
            }
            if (Score > BestScore)
            {
                BestScore = Score;
                BestSpot = Cand;
            }
        }
        // If an inner ring already found a strong firing lane, stop scanning wider rings so the shift stays tight!
        if (BestScore > 65.0 && R >= 14.0)
        {
            break;
        }
    }
    if (BestScore <= -1e8)
    {
        return false;
    }

    // Preserve OrderedHoldAnchor so repeated local micro-shifts never drift far away from the player's/commander's ordered spot!
    const FVector2D SavedAnchor = Anchor;
    if (!OrderMove(BestSpot))
    {
        return false;
    }
    OrderedHoldAnchor = SavedAnchor;
    bHasOrderedHoldAnchor = true;
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_LOCAL_LOS_SHIFT unit=%s from=(%.1f,%.1f) to=(%.1f,%.1f) shift=%.1fm target=%s dist=%.0fm"),
        *Callsign, GroundPosition.X, GroundPosition.Y, BestSpot.X, BestSpot.Y,
        FVector2D::Distance(GroundPosition, BestSpot), *Threat.Callsign, FVector2D::Distance(BestSpot, TargetPos));
    return true;
}

void ARiverfrontUnit::AdvanceAttack(double Now)
{
    if (!AttackTarget)
    {
        return;
    }
    if (AttackTarget->IsWiped())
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
    if (IsDShK())
    {
        bAttackRouteBlocked = true;
        return;
    }
    if (IsHumvee() && !Riverfront40mmInRange(GroundPosition, AttackTarget->GroundPosition))
    {
        if (!RepositionHumveeToStandoff(*AttackTarget, Now))
        {
            bAttackRouteBlocked = true;
        }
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

double ARiverfrontUnit::InfantryVolleyInterval(double Now, bool bClose) const
{
    if (IsPinned(Now)) return Combat.Interval / RiverfrontPinnedFireRateMult;
    const double Cycle = RiverfrontPostureRules(AttackPosture).VolleyInterval;
    const double Pace = IsSuppressed(Now) ? FMath::Max(Cycle, 1.0) : Cycle;
    return Combat.Interval * ((bClose ? 0.58 : 1.0) * Pace + SuppressionPressure + (1.0 - Morale) * 0.45);
}

int32 ARiverfrontUnit::FireAt(const ARiverfrontUnit& Target, double Now)
{
    if ((IsPairedBound() && bBoundTeamMoving) || !CanDirectFire(Target))
    {
        return 0;
    }
    // Hold small-arms fire if all living enemies in the target squad are locked in hand-to-hand melee or danger-close to friendlies!
    if (IsInfantry() && Target.IsInfantry() && (!Target.HasFreeNonMeleeSoldiers() || Target.FindSafeFireTargetSoldier(GroundPosition, *this) == INDEX_NONE))
    {
        return 0;
    }
    const double FireTacticalDistM = FVector2D::Distance(GroundPosition, Target.GroundPosition) * RiverfrontTacticalMetresPerUnit;
    const bool bAllowCQCRunFire = IsOpforInfantry() && (IsChargingPosition() || OpforPosture == ERiverfrontOpforPosture::Assault) && FireTacticalDistM <= 20.0;
    if (IsInfantry() && ((IsSuppressingFire(Now) && !IsFlankSplitActive()) || (IsSuppressReloading(Now) && !IsFlankSplitActive()) || (IsMoving() && !bBoundingOverwatch && !bAllowCQCRunFire)))
    {
        return 0;
    }
    const FVector2D Heading = Target.GroundPosition - GroundPosition;
    AlertUntil = Now + 4.8;
    if (!IsVehicle())
    {
        AimYaw = FVector(Heading.X, Heading.Y, 0).Rotation().Yaw;
    }
    if (IsHumvee())
    {
        if (LastHumveeTarget.Get() != &Target)
        {
            LastHumveeTarget = &Target;
            HumveeTargetAcquireUntil = Now + FMath::FRandRange(0.55f, 1.85f);
            return 0;
        }
        if (Now < HumveeTargetAcquireUntil)
        {
            return 0;
        }
    }
    if (!Combat.TryVolley(Now))
    {
        return 0;
    }
    if (IsHumvee())
    {
        // Organic MK 19 inter-burst rhythm instead of rigid 4.2 s clockwork
        Combat.NextVolley = Now + FMath::FRandRange(3.4f, 5.9f);
    }
    else if (IsInfantry())
    {
        Combat.NextVolley = Now + InfantryVolleyInterval(Now, FireTacticalDistM <= 20.0);
    }
    RecordShot(Now);
    if (IsApache())
    {
        return Target.IsVehicle() ? 24 : 12;
    }
    if (IsDShK() || IsTechnical())
    {
        return Target.IsAircraft() ? 10 : (Target.IsTechnical() ? 10 : (Target.IsVehicle() ? 3 : 9));
    }
    if (IsInfantry() && !Soldiers.IsEmpty())
    {
        if (IsSniperTeam())
        {
            const bool bSpotterCloseNow = !bSpotterPickedUpSniperRifle && RiverfrontSpotterCanProvideCloseFire(FireTacticalDistM);
            if (bSpotterCloseNow)
            {
                bSpotterCloseSupportActive = true;
                SpotterCloseSupportUntil = Now + 2.6;
            }
            SyncSniperTeamEquipment(Now);
            double SniperEff = 0.0;
            for (int32 i = 0; i < Soldiers.Num(); ++i)
            {
                if (Soldiers[i].IsDown() || Soldiers[i].bEvacuated || Soldiers[i].bCapturedByEnemy
                    || (bRenderingAid && i == AidMedicIndex) || Soldiers[i].bDraggingEnemyBody
                    || IsSoldierBusyThrowing(i, Now) || IsSoldierBusyAT4(i, Now) || IsSoldierReloading(i, Now)
                    || !CanSoldierFireAt(i, Target))
                {
                    continue;
                }
                const ERiverfrontSquadWeapon ActiveW = GetSoldierActiveWeapon(i);
                const double HealthMult = Soldiers[i].IsLimping() ? 0.5 : 1.0;
                if (ActiveW == ERiverfrontSquadWeapon::M40 || ActiveW == ERiverfrontSquadWeapon::SVD)
                {
                    SniperEff += 1.0 * HealthMult;
                }
                else if ((ActiveW == ERiverfrontSquadWeapon::M4A1 || ActiveW == ERiverfrontSquadWeapon::AK47)
                    && RiverfrontSpotterCanProvideCloseFire(FireTacticalDistM))
                {
                    // Spotter close-defense M4A1/AK-47 supporting fire inside 55 m
                    SniperEff += (HasLivingSniperShooter() ? 0.35 : 0.45) * HealthMult;
                }
            }
            if (SniperEff <= 0.01)
            {
                return 0;
            }
            const double SuppressionFactor = 1.0 - 0.35 * SuppressionPressure;
            const double PointBlankMult = (FireTacticalDistM <= 20.0) ? 1.55 : 1.0;
            return FMath::Max(1, FMath::RoundToInt(Combat.Damage * SniperEff * SuppressionFactor * PointBlankMult));
        }
        // Degrading Squad Combat Power: scale actual volley damage directly by effective surviving fireteam strength!
        double Effective = 0.0;
        for (int32 i = 0; i < Soldiers.Num(); ++i)
        {
            const FRiverfrontSoldierSpec& Spec = GetSoldierSpec(i);
            if (Spec.Weapon == ERiverfrontSquadWeapon::RPG)
            {
                continue; // RPG-7 fires via TakeReadyGrenadier, never as small arms!
            }
            if (bRenderingAid && i == AidMedicIndex)
            {
                continue; // Medic kneeling over a wounded buddy is off the firing line!
            }
            if (Soldiers[i].bDraggingEnemyBody)
            {
                continue; // Fighter hauling a fallen body has weapon slung and cannot shoot!
            }
            if (IsSoldierBusyThrowing(i, Now) || IsSoldierBusyAT4(i, Now) || IsSoldierReloading(i, Now))
            {
                continue; // Grenade/AT4 operator pauses rifle fire while deploying ordnance!
            }
            if (bBoundingOverwatch && IsTeamMoving(Spec.Team))
            {
                continue; // Only the stationary covering fireteam shoots while bounding!
            }
            if (bFlankTeamSplit && FlankPhase == ERiverfrontFlankPhase::Crossing && Spec.Team == ERiverfrontTeam::Bravo)
            {
                continue; // Bravo sprints under cover of Alpha suppression + smoke
            }
            if (!CanSoldierFireAt(i, Target))
            {
                continue; // Never deal phantom damage from soldiers who have no valid shot/animation!
            }
            // Role-weighted firepower: M249 SAW / PKM deliver heavier fire superiority (1.45x); SVD delivers standoff precision (1.35x)
            const double WeaponWeight = (Spec.Weapon == ERiverfrontSquadWeapon::M249SAW || Spec.Weapon == ERiverfrontSquadWeapon::PKM)
                ? 1.45 : ((Spec.Weapon == ERiverfrontSquadWeapon::SVD) ? 1.35 : 1.0);
            if (Soldiers[i].Health == ERiverfrontSoldierHealth::Healthy) Effective += WeaponWeight;
            else if (Soldiers[i].IsLimping()) Effective += WeaponWeight * 0.5;
        }
        if (Effective <= 0.01)
        {
            return 0;
        }
        const double Ratio = Effective / double(Soldiers.Num());
        const double SuppressionFactor = 1.0 - 0.35 * SuppressionPressure;
        // Point-blank fire at exposed unengaged enemies (<= 20 m tactical) is decisively lethal even if part of the squad is in melee!
        const double EffectiveRatio = (FireTacticalDistM <= 20.0) ? FMath::Max(Ratio, 0.60) : Ratio;
        const double PointBlankMult = (FireTacticalDistM <= 20.0) ? 1.95 : 1.0;
        return FMath::Max(1, FMath::RoundToInt(Combat.Damage * EffectiveRatio * SuppressionFactor * PointBlankMult));
    }
    return Combat.Damage;
}

bool ARiverfrontUnit::IsVolleyReady(double Now) const
{
    if (!Combat.IsAlive() || Now < Combat.NextVolley)
    {
        return false;
    }
    if (IsHumvee() && Now < HumveeTargetAcquireUntil)
    {
        return false;
    }
    return true;
}

void ARiverfrontUnit::DeferVolleyCooldown(double Now, double DelaySeconds)
{
    Combat.NextVolley = FMath::Max(Combat.NextVolley, Now + DelaySeconds);
}

void ARiverfrontUnit::DeferM203Launch(double Now, double DelaySeconds)
{
    NextSquadM203At = FMath::Max(NextSquadM203At, Now + DelaySeconds);
}

bool ARiverfrontUnit::HasReadyGrenadier(double Now, const ARiverfrontUnit* Target)
{
    if (IsPinned(Now) || IsSuppressingFire(Now) || IsSuppressReloading(Now))
    {
        return false;
    }
    if (Target && Target->IsInfantry() && Target->IsAnySoldierInMelee())
    {
        return false;
    }
    if (Side == ERiverfrontSide::Allied && Target != nullptr && LastM203Target.Get() != Target)
    {
        LastM203Target = Target;
        M203TargetLockUntil = Now + FMath::FRandRange(5.0f, 10.0f);
    }
    if (Now < NextSquadM203At)
    {
        return false;
    }

    // Initialize any uninitialized grenadier timers with randomized staggered offsets so Alpha & Bravo never sync up
    TArray<int32, TInlineAllocator<4>> Grenadiers;
    bool bAnyUninitialized = false;
    for (int32 Index = 0; Index < Soldiers.Num(); ++Index)
    {
        const FRiverfrontSoldierSpec& Spec = GetSoldierSpec(Index);
        if (Spec.Role == ERiverfrontSquadRole::Grenadier || Spec.Role == ERiverfrontSquadRole::Launcher)
        {
            Grenadiers.Add(Index);
            if (Soldiers[Index].GrenadeReadyAt < 0.0)
            {
                bAnyUninitialized = true;
            }
        }
    }
    if (bAnyUninitialized)
    {
        const bool bFlipOrder = FMath::RandBool();
        if (bFlipOrder && Grenadiers.Num() > 1)
        {
            Grenadiers.Swap(0, 1);
        }
        double Cursor = Now + FMath::FRandRange(4.5f, 11.5f);
        for (const int32 GIdx : Grenadiers)
        {
            FRiverfrontSoldierVisual& S = Soldiers[GIdx];
            if (S.GrenadeReadyAt < 0.0)
            {
                const FRiverfrontSoldierSpec& GSpec = GetSoldierSpec(GIdx);
                const double Extra = (GSpec.Role == ERiverfrontSquadRole::Launcher) ? 2.0 : 0.0;
                S.GrenadeReadyAt = Cursor + Extra;
                Cursor += FMath::FRandRange(7.5f, 15.0f);
            }
        }
    }

    for (int32 Index = 0; Index < Soldiers.Num(); ++Index)
    {
        if (Soldiers[Index].Health != ERiverfrontSoldierHealth::Healthy
            || Soldiers[Index].bInMelee
            || (bRenderingAid && Index == AidMedicIndex)
            || IsSoldierBusyThrowing(Index, Now) || IsSoldierReloading(Index, Now))
        {
            continue;
        }
        const FRiverfrontSoldierSpec& Spec = GetSoldierSpec(Index);
        if (Spec.Role != ERiverfrontSquadRole::Grenadier && Spec.Role != ERiverfrontSquadRole::Launcher)
        {
            continue;
        }
        if (Target && !WindowFaces(Index,Target->GroundPosition)) continue;
        if (Target && Spec.Weapon != ERiverfrontSquadWeapon::RPG && !Riverfront40mmInRange(GetSoldierWorldPos2D(Index), Target->GroundPosition))
        {
            continue;
        }
        if (Spec.Role == ERiverfrontSquadRole::Grenadier && Side == ERiverfrontSide::Allied && Now < M203TargetLockUntil)
        {
            continue;
        }
        if (bBoundingOverwatch && IsTeamMoving(Spec.Team))
        {
            continue;
        }
        if (bFlankTeamSplit && FlankPhase == ERiverfrontFlankPhase::Crossing && Spec.Team == ERiverfrontTeam::Bravo)
        {
            continue;
        }
        if (Soldiers[Index].GrenadeReadyAt >= 0.0 && Now >= Soldiers[Index].GrenadeReadyAt)
        {
            return true;
        }
    }
    return false;
}

int32 ARiverfrontUnit::TakeReadyGrenadier(double Now, const ARiverfrontUnit* Target, bool bDeconflictedRetarget)
{
    if (Now < NextSquadM203At)
    {
        return INDEX_NONE;
    }
    if (IsPinned(Now) || IsSuppressingFire(Now) || IsSuppressReloading(Now))
    {
        return INDEX_NONE;
    }
    if (Target && Target->IsInfantry() && Target->IsAnySoldierInMelee())
    {
        return INDEX_NONE; // Never launch 40 mm M203 or RPG-7 explosives into a friendly hand-to-hand brawl!
    }
    if (!bDeconflictedRetarget && Side == ERiverfrontSide::Allied && Target != nullptr && LastM203Target.Get() != Target)
    {
        // Enforce a 5-10 s random target-acquisition delay whenever US infantry spots/targets a new enemy before firing M203
        LastM203Target = Target;
        M203TargetLockUntil = Now + FMath::FRandRange(5.0f, 10.0f);
    }
    if (Side == ERiverfrontSide::Allied && Now < NextSquadM203At)
    {
        return INDEX_NONE;
    }

    // Randomize iteration order across Alpha/Bravo grenadiers so both operators get natural turn-taking
    bool bAnyUninitialized = false;
    TArray<int32, TInlineAllocator<4>> AllLaunchers;
    for (int32 Index = 0; Index < Soldiers.Num(); ++Index)
    {
        const FRiverfrontSoldierSpec& Spec = GetSoldierSpec(Index);
        if (Spec.Role == ERiverfrontSquadRole::Grenadier || Spec.Role == ERiverfrontSquadRole::Launcher)
        {
            AllLaunchers.Add(Index);
            if (Soldiers[Index].GrenadeReadyAt < 0.0)
            {
                bAnyUninitialized = true;
            }
        }
    }
    if (bAnyUninitialized)
    {
        if (FMath::RandBool() && AllLaunchers.Num() > 1)
        {
            AllLaunchers.Swap(0, 1);
        }
        double Cursor = Now + FMath::FRandRange(4.5f, 11.5f);
        for (const int32 GIdx : AllLaunchers)
        {
            FRiverfrontSoldierVisual& S = Soldiers[GIdx];
            if (S.GrenadeReadyAt < 0.0)
            {
                const FRiverfrontSoldierSpec& GSpec = GetSoldierSpec(GIdx);
                const double Extra = (GSpec.Role == ERiverfrontSquadRole::Launcher) ? 2.0 : 0.0;
                S.GrenadeReadyAt = Cursor + Extra;
                Cursor += FMath::FRandRange(7.5f, 15.0f);
            }
        }
    }

    const int32 StartOffset = Soldiers.Num() > 0 ? FMath::RandHelper(Soldiers.Num()) : 0;
    for (int32 Step = 0; Step < Soldiers.Num(); ++Step)
    {
        const int32 Index = (StartOffset + Step) % Soldiers.Num();
        // Specialist heavy launchers (M203 / RPG-7) require a Healthy, non-busy operator!
        if (Soldiers[Index].Health != ERiverfrontSoldierHealth::Healthy
            || Soldiers[Index].bInMelee
            || (bRenderingAid && Index == AidMedicIndex)
            || IsSoldierBusyThrowing(Index, Now) || IsSoldierReloading(Index, Now))
        {
            continue;
        }
        const FRiverfrontSoldierSpec& Spec = GetSoldierSpec(Index);
        if (Spec.Role != ERiverfrontSquadRole::Grenadier && Spec.Role != ERiverfrontSquadRole::Launcher)
        {
            continue;
        }
        if (Target && !WindowFaces(Index,Target->GroundPosition)) continue;
        if (Target && Spec.Weapon != ERiverfrontSquadWeapon::RPG && !Riverfront40mmInRange(GetSoldierWorldPos2D(Index), Target->GroundPosition))
        {
            continue;
        }
        if (Spec.Role == ERiverfrontSquadRole::Grenadier && Side == ERiverfrontSide::Allied && Now < M203TargetLockUntil)
        {
            continue;
        }
        if (bBoundingOverwatch && IsTeamMoving(Spec.Team))
        {
            continue;
        }
        if (bFlankTeamSplit && FlankPhase == ERiverfrontFlankPhase::Crossing && Spec.Team == ERiverfrontTeam::Bravo)
        {
            continue;
        }
        FRiverfrontSoldierVisual& Soldier = Soldiers[Index];
        if (Soldier.GrenadeReadyAt >= 0.0 && Now >= Soldier.GrenadeReadyAt)
        {
            const float MinWait = Spec.Role == ERiverfrontSquadRole::Launcher ? 18.0f : RiverfrontGrenadeMinDelay;
            const float MaxWait = Spec.Role == ERiverfrontSquadRole::Launcher ? 28.0f : (RiverfrontGrenadeMaxDelay + 6.0f);
            Soldier.GrenadeReadyAt = Now + FMath::FRandRange(MinWait, MaxWait);
            if (Spec.Role == ERiverfrontSquadRole::Grenadier && Side == ERiverfrontSide::Allied)
            {
                // Guarantee the other grenadier in this same squad cannot launch right on top of this shot
                NextSquadM203At = Now + FMath::FRandRange(5.5f, 11.5f);
            }
            return Index;
        }
    }
    return INDEX_NONE;
}

const TCHAR* ARiverfrontUnit::GetOpforPostureLabel() const
{
    switch (OpforPosture)
    {
    case ERiverfrontOpforPosture::Patrol: return TEXT("PATROL");
    case ERiverfrontOpforPosture::SeekCover: return TEXT("SEEK COVER");
    case ERiverfrontOpforPosture::Defend: return TEXT("DEFEND");
    case ERiverfrontOpforPosture::FixAndSuppress: return TEXT("BASE OF FIRE");
    case ERiverfrontOpforPosture::Flank: return TEXT("FLANKING");
    case ERiverfrontOpforPosture::Assault: return TEXT("ASSAULT");
    case ERiverfrontOpforPosture::ChargePosition: return TEXT("CHARGE POSITION");
    case ERiverfrontOpforPosture::Fallback: return TEXT("FALLBACK");
    case ERiverfrontOpforPosture::SeizeCasualty: return TEXT("SEIZE CASUALTY!");
    default: return TEXT("DEFEND");
    }
}

void ARiverfrontUnit::SetOpforPosture(ERiverfrontOpforPosture NewPosture, double Now)
{
    if (OpforPosture != NewPosture)
    {
        OpforPosture = NewPosture;
        PostureChangedAt = Now;
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_OPFOR_POSTURE squad=%s posture=%s hp=%d"),
            *Callsign, GetOpforPostureLabel(), Combat.Health);
    }
}

int32 ARiverfrontUnit::GetHealthySoldierCount() const
{
    int32 Count = 0;
    for (const FRiverfrontSoldierVisual& S : Soldiers) if (S.Health == ERiverfrontSoldierHealth::Healthy) ++Count;
    return Count;
}

int32 ARiverfrontUnit::GetWoundedSoldierCount() const
{
    int32 Count = 0;
    for (const FRiverfrontSoldierVisual& S : Soldiers) if (S.IsWounded() && !S.bEvacuated && !S.bCapturedByEnemy) ++Count;
    return Count;
}

int32 ARiverfrontUnit::GetIncapacitatedSoldierCount() const
{
    int32 Count = 0;
    for (const FRiverfrontSoldierVisual& S : Soldiers) if (S.IsIncapacitated() && !S.bEvacuated && !S.bCapturedByEnemy) ++Count;
    return Count;
}

int32 ARiverfrontUnit::GetKilledSoldierCount() const
{
    int32 Count = 0;
    for (const FRiverfrontSoldierVisual& S : Soldiers) if (S.IsKilled() && !S.bEvacuated && !S.bCapturedByEnemy) ++Count;
    return Count;
}

int32 ARiverfrontUnit::GetLivingSoldierCount() const
{
    int32 Alive = 0;
    for (const FRiverfrontSoldierVisual& S : Soldiers) if (!S.IsKilled() && !S.bEvacuated && !S.bCapturedByEnemy) ++Alive;
    return Alive;
}

bool ARiverfrontUnit::IsSoldierProne(int32 Index) const
{
    return Soldiers.IsValidIndex(Index) && Soldiers[Index].ProneBlend > 0.45 && !Soldiers[Index].bOnElevatedWreck;
}

double ARiverfrontUnit::GetSoldierEyeOffsetM(int32 Index) const
{
    if (!Soldiers.IsValidIndex(Index))
    {
        return 1.65;
    }
    const FRiverfrontSoldierVisual& S = Soldiers[Index];
    if (IsGarrisoned())
    {
        return (Environment ? (HouseFloorZ - Environment->SurfaceZ(GetSoldierWorldPos2D(Index))) : (HouseFloor * 3.1))
            + (HouseFloor == 2 ? 1.33 : 1.55);
    }
    if (S.bOnElevatedWreck || S.CurrentElevM > 0.25)
    {
        return S.CurrentElevM + 1.55;
    }
    if (S.SpotterSitBlend > 0.45)
    {
        return 0.85;
    }
    if (S.ProneBlend > 0.45)
    {
        return 0.45;
    }
    if (S.CoverBlend > 0.45)
    {
        return 1.15;
    }
    return 1.65;
}

bool ARiverfrontUnit::HasLivingSpotter() const
{
    if (bSpotterPickedUpSniperRifle)
    {
        return false; // Spotter has taken over the sniper rifle and is no longer spotting
    }
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        if (!Soldiers[i].IsDown() && !Soldiers[i].bEvacuated && !Soldiers[i].bCapturedByEnemy
            && GetSoldierSpec(i).Role == ERiverfrontSquadRole::Spotter)
        {
            return true;
        }
    }
    return false;
}

bool ARiverfrontUnit::HasLivingSniperShooter() const
{
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        if (Soldiers[i].IsDown() || Soldiers[i].bEvacuated || Soldiers[i].bCapturedByEnemy)
        {
            continue;
        }
        const ERiverfrontSquadRole SoldierRole = GetSoldierSpec(i).Role;
        if (SoldierRole == ERiverfrontSquadRole::Marksman || (bSpotterPickedUpSniperRifle && SoldierRole == ERiverfrontSquadRole::Spotter))
        {
            return true;
        }
    }
    return false;
}

ERiverfrontSquadWeapon ARiverfrontUnit::GetSoldierActiveWeapon(int32 Index) const
{
    const FRiverfrontSoldierSpec& Spec = GetSoldierSpec(Index);
    if (!IsSniperTeam() || Spec.Role != ERiverfrontSquadRole::Spotter)
    {
        return Spec.Weapon;
    }
    if (bSpotterPickedUpSniperRifle)
    {
        return Side == ERiverfrontSide::Opfor ? ERiverfrontSquadWeapon::SVD : ERiverfrontSquadWeapon::M40;
    }
    if (bSpotterCloseSupportActive)
    {
        return Side == ERiverfrontSide::Opfor ? ERiverfrontSquadWeapon::AK47 : ERiverfrontSquadWeapon::M4A1;
    }
    return Spec.Weapon;
}

void ARiverfrontUnit::ApplySniperBiomeCamo()
{
    if (!IsSniperTeam() || !Environment)
    {
        return;
    }
    const bool bArid = Environment->IsAridTerrainBiome();
    const int8 BiomeCode = bArid ? 1 : 0;
    if (AppliedSniperCamoBiome == BiomeCode)
    {
        return;
    }
    AppliedSniperCamoBiome = BiomeCode;

    UMaterialInterface* BaseMat = Environment->GetSurface(bArid ? FName("GhillieBaseArid") : FName("GhillieBaseWoodland"));
    UMaterialInterface* ScrimMat = Environment->GetSurface(bArid ? FName("GhillieScrimArid") : FName("GhillieScrimWoodland"));
    UMaterialInterface* FoliageMat = Environment->GetSurface(bArid ? FName("GhillieFoliageArid") : FName("GhillieFoliageWoodland"));
    UMaterialInterface* UniformMat = Environment->GetSurface(bArid ? FName("SniperUniformArid") : FName("SniperUniformWoodland"));

    for (FRiverfrontSoldierVisual& Soldier : Soldiers)
    {
        if (Side == ERiverfrontSide::Allied && Soldier.SkinnedBody && UniformMat)
        {
            Soldier.SkinnedBody->SetMaterialByName(TEXT("Uniform"), UniformMat);
        }
        for (UStaticMeshComponent* GhillieComp : Soldier.GhillieMeshes)
        {
            if (!GhillieComp)
            {
                continue;
            }
            const int32 NumMats = GhillieComp->GetNumMaterials();
            for (int32 SlotIdx = 0; SlotIdx < NumMats; ++SlotIdx)
            {
                const FName SlotName = GhillieComp->GetMaterialSlotNames().IsValidIndex(SlotIdx)
                    ? GhillieComp->GetMaterialSlotNames()[SlotIdx] : NAME_None;
                const FString NameStr = SlotName.ToString();
                if (NameStr.Contains(TEXT("Foliage")) && FoliageMat)
                {
                    GhillieComp->SetMaterial(SlotIdx, FoliageMat);
                }
                else if (NameStr.Contains(TEXT("Scrim")) && ScrimMat)
                {
                    GhillieComp->SetMaterial(SlotIdx, ScrimMat);
                }
                else if (BaseMat)
                {
                    GhillieComp->SetMaterial(SlotIdx, BaseMat);
                }
            }
        }
    }
}

void ARiverfrontUnit::RequestSoldierAim(int32 SoldierIndex, double UntilTime)
{
    AlertUntil = FMath::Max(AlertUntil, UntilTime);
    if (Soldiers.IsValidIndex(SoldierIndex))
    {
        Soldiers[SoldierIndex].PendingAimUntil = FMath::Max(Soldiers[SoldierIndex].PendingAimUntil, UntilTime);
    }
}

void ARiverfrontUnit::RequestSquadAim(double UntilTime, const FVector2D* TargetGround)
{
    AlertUntil = FMath::Max(AlertUntil, UntilTime);
    if (TargetGround && !IsVehicle())
    {
        const FVector2D Heading = *TargetGround - GroundPosition;
        if (!Heading.IsNearlyZero())
        {
            AimYaw = FVector(Heading.X, Heading.Y, 0.0).Rotation().Yaw;
        }
    }
    for (FRiverfrontSoldierVisual& Soldier : Soldiers)
    {
        if (!Soldier.IsDown() && !Soldier.bEvacuated && !Soldier.bCapturedByEnemy)
        {
            Soldier.PendingAimUntil = FMath::Max(Soldier.PendingAimUntil, UntilTime);
        }
    }
}

bool ARiverfrontUnit::IsSoldierWeaponRaisedToFire(int32 SoldierIndex, double Now) const
{
    if (!IsInfantry() || !Soldiers.IsValidIndex(SoldierIndex))
    {
        return true;
    }
    const FRiverfrontSoldierVisual& Soldier = Soldiers[SoldierIndex];
    if (Soldier.IsDown() || Soldier.bEvacuated || Soldier.bCapturedByEnemy)
    {
        return false;
    }
    const ERiverfrontSquadWeapon ActiveW = GetSoldierActiveWeapon(SoldierIndex);
    if (ActiveW == ERiverfrontSquadWeapon::RPG)
    {
        return true;
    }
    if (Soldier.WallIdleBlend > 0.15)
    {
        return false;
    }
    if (Soldier.CoverBlend > 0.25 && Soldier.CoverPeekBlend < 0.78)
    {
        return false;
    }
    const bool bSniperRifle = IsSniperTeam() && (ActiveW == ERiverfrontSquadWeapon::M40 || ActiveW == ERiverfrontSquadWeapon::SVD);
    // Strict weapon-raised rule: a soldier NEVER fires unless their weapon is genuinely drawn/raised (shouldered, hip-fire, or blind-fire)!
    const bool bWeaponRaised = (!IsSniperTeam() && (Soldier.HipFireBlend >= 0.78 || Soldier.OverheadBlindBlend >= 0.78))
        || (Soldier.AimShoulderBlend >= (bSniperRifle ? 0.80 : 0.82));
    if (!bWeaponRaised)
    {
        return false;
    }
    if (bSniperRifle)
    {
        // Snipers fire strictly from prone or a braced cover/garrison position off their bipod (never standing/moving)
        if (IsMoving() || (!IsGarrisoned() && Soldier.CoverBlend < 0.50 && Soldier.ProneBlend < 0.72))
        {
            return false;
        }
    }
    return true;
}

bool ARiverfrontUnit::HasAnySoldierWeaponRaised(double Now) const
{
    if (!IsInfantry() || Soldiers.IsEmpty())
    {
        return true;
    }
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        const ERiverfrontSquadWeapon W = GetSoldierActiveWeapon(i);
        if (W == ERiverfrontSquadWeapon::RPG || W == ERiverfrontSquadWeapon::LeupoldScope || W == ERiverfrontSquadWeapon::Binoculars)
        {
            continue;
        }
        if (IsSoldierWeaponRaisedToFire(i, Now))
        {
            return true;
        }
    }
    return false;
}

void ARiverfrontUnit::SyncSniperTeamEquipment(double Now)
{
    if (!IsSniperTeam() || Soldiers.Num() < 2)
    {
        return;
    }
    ApplySniperBiomeCamo();
    int32 MarksmanIdx = INDEX_NONE;
    int32 SpotterIdx = INDEX_NONE;
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        const ERiverfrontSquadRole SoldierRole = GetSoldierSpec(i).Role;
        if (SoldierRole == ERiverfrontSquadRole::Marksman) MarksmanIdx = i;
        else if (SoldierRole == ERiverfrontSquadRole::Spotter) SpotterIdx = i;
    }
    if (MarksmanIdx == INDEX_NONE || SpotterIdx == INDEX_NONE)
    {
        return;
    }

    FRiverfrontSoldierVisual& Marksman = Soldiers[MarksmanIdx];
    FRiverfrontSoldierVisual& Spotter = Soldiers[SpotterIdx];
    const bool bMarksmanDown = Marksman.IsDown() || Marksman.bEvacuated || Marksman.bCapturedByEnemy;
    const bool bSpotterAlive = !Spotter.IsDown() && !Spotter.bEvacuated && !Spotter.bCapturedByEnemy;

    if (bMarksmanDown && bSpotterAlive && !bSpotterPickedUpSniperRifle)
    {
        if (SniperRiflePickupStartedAt < -5.0 && !IsSoldierMedicBusy(SpotterIdx))
        {
            SniperRiflePickupStartedAt = Now;
            SniperRiflePickupDoneAt = Now + RiverfrontSniperRiflePickupSec;
        }
        if (SniperRiflePickupStartedAt > -5.0 && Now >= SniperRiflePickupDoneAt)
        {
            bSpotterPickedUpSniperRifle = true;
            bSpotterCloseSupportActive = false;
            if (Marksman.Weapon)
            {
                Marksman.Weapon->SetVisibility(false, true);
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SNIPER_RIFLE_PICKUP unit=%s weapon=%s"),
                *Callsign, Side == ERiverfrontSide::Opfor ? TEXT("SVD") : TEXT("M40"));
        }
    }
    else if (!bSpotterPickedUpSniperRifle)
    {
        bool bCloseThreat = (Now < SpotterCloseSupportUntil);
        if (!bCloseThreat)
        {
            if (const ARiverfrontUnit* Threat = GetEffectiveEngagementTarget())
            {
                if (Threat->IsAlive() && !Threat->IsWiped())
                {
                    const double DistM = FVector2D::Distance(GroundPosition, Threat->GetGroundPosition()) * RiverfrontTacticalMetresPerUnit;
                    bCloseThreat = RiverfrontSpotterCanProvideCloseFire(DistM);
                }
            }
        }
        bSpotterCloseSupportActive = bSpotterAlive && bCloseThreat;
    }

    const ERiverfrontSquadWeapon ActiveW = GetSoldierActiveWeapon(SpotterIdx);
    const bool bShowSniper = (ActiveW == ERiverfrontSquadWeapon::M40 || ActiveW == ERiverfrontSquadWeapon::SVD);
    const bool bShowCarbine = (ActiveW == ERiverfrontSquadWeapon::M4A1 || ActiveW == ERiverfrontSquadWeapon::AK47);
    const bool bShowOptics = !bShowSniper && !bShowCarbine;

    if (Spotter.SpotterOpticsProp)
    {
        Spotter.SpotterOpticsProp->SetVisibility(bShowOptics, true);
        Spotter.SpotterOpticsProp->SetHiddenInGame(!bShowOptics, true);
    }
    if (!bShowOptics && Spotter.ScopeTripodKneelProp)
    {
        Spotter.ScopeTripodKneelProp->SetVisibility(false, true);
        Spotter.ScopeTripodKneelProp->SetHiddenInGame(true, true);
    }
    if (Spotter.SpotterCarbineProp)
    {
        Spotter.SpotterCarbineProp->SetVisibility(bShowCarbine, true);
        Spotter.SpotterCarbineProp->SetHiddenInGame(!bShowCarbine, true);
    }
    if (Spotter.SpotterSniperRifleProp)
    {
        Spotter.SpotterSniperRifleProp->SetVisibility(bShowSniper, true);
        Spotter.SpotterSniperRifleProp->SetHiddenInGame(!bShowSniper, true);
    }
    if (Spotter.SlungCarbineProp)
    {
        Spotter.SlungCarbineProp->SetVisibility(!bShowCarbine, true);
        Spotter.SlungCarbineProp->SetHiddenInGame(bShowCarbine, true);
    }
    if (!bShowSniper)
    {
        // Strictly hide the recovered sniper rifle's bipods whenever optics or carbine are equipped
        if (Spotter.BipodFoldedProp)
        {
            Spotter.BipodFoldedProp->SetVisibility(false, true);
            Spotter.BipodFoldedProp->SetHiddenInGame(true, true);
        }
        if (Spotter.BipodDeployedProp)
        {
            Spotter.BipodDeployedProp->SetVisibility(false, true);
            Spotter.BipodDeployedProp->SetHiddenInGame(true, true);
        }
    }

    if (ActiveW == ERiverfrontSquadWeapon::M40)
    {
        Spotter.MuzzleOffset = FVector(70.0, 0.0, 1.2);
        Spotter.SupportGrip = FVector(17.0, -2.0, -4.5);
        Spotter.PrimaryGrip = FVector(-12.0, 0.0, -8.5);
        Spotter.bVerticalGrip = false;
    }
    else if (ActiveW == ERiverfrontSquadWeapon::SVD)
    {
        Spotter.MuzzleOffset = FVector(72.8, 0.0, 0.0);
        Spotter.SupportGrip = FVector(16.0, -2.0, -4.5);
        Spotter.PrimaryGrip = FVector(-12.0, 0.0, -9.1);
        Spotter.bVerticalGrip = false;
    }
    else if (ActiveW == ERiverfrontSquadWeapon::M4A1)
    {
        Spotter.MuzzleOffset = FVector(39.4, 0.0, 0.2);
        Spotter.SupportGrip = FVector(12.3, -2.0, -6.6);
        Spotter.PrimaryGrip = FVector(-12.0, 0.0, -9.1);
        Spotter.bVerticalGrip = true;
    }
    else if (ActiveW == ERiverfrontSquadWeapon::AK47)
    {
        Spotter.MuzzleOffset = FVector(45.4, 0.0, 0.0);
        Spotter.SupportGrip = FVector(15.0, -2.0, -4.0);
        Spotter.PrimaryGrip = FVector(-12.0, 0.0, -9.1);
        Spotter.bVerticalGrip = false;
    }
    else if (ActiveW == ERiverfrontSquadWeapon::LeupoldScope)
    {
        Spotter.MuzzleOffset = FVector(22.0, 0.0, 0.0);
        Spotter.SupportGrip = FVector(9.0, -4.0, -2.0);
        Spotter.PrimaryGrip = FVector(1.0, 4.0, -2.0);
        Spotter.bVerticalGrip = false;
    }
    else
    {
        Spotter.MuzzleOffset = FVector(10.0, 0.0, 0.0);
        Spotter.SupportGrip = FVector(4.0, -4.5, -1.5);
        Spotter.PrimaryGrip = FVector(0.0, 4.5, -1.5);
        Spotter.bVerticalGrip = false;
    }
}

int32 ARiverfrontUnit::GetEffectiveFirepowerPercent() const
{
    if (Soldiers.IsEmpty())
    {
        return IsAlive() ? 100 : 0;
    }
    if (IsSniperTeam())
    {
        int32 ActiveIdx = INDEX_NONE;
        bool bUsingRecoveredRifle = false;
        for (int32 i = 0; i < Soldiers.Num(); ++i)
        {
            if (Soldiers[i].IsDown() || Soldiers[i].bEvacuated || Soldiers[i].bCapturedByEnemy)
            {
                continue;
            }
            const ERiverfrontSquadRole SoldierRole = GetSoldierSpec(i).Role;
            if (SoldierRole == ERiverfrontSquadRole::Marksman)
            {
                ActiveIdx = i;
                bUsingRecoveredRifle = false;
                break;
            }
            if (bSpotterPickedUpSniperRifle && SoldierRole == ERiverfrontSquadRole::Spotter)
            {
                ActiveIdx = i;
                bUsingRecoveredRifle = true;
            }
        }
        if (ActiveIdx != INDEX_NONE)
        {
            if (Soldiers[ActiveIdx].IsLimping())
            {
                return bUsingRecoveredRifle ? 45 : 50;
            }
            return (!bUsingRecoveredRifle && HasLivingSpotter()) ? 100 : 80;
        }
        return HasLivingSpotter() ? 25 : 0;
    }
    double Eff = 0.0;
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        if (bRenderingAid && i == AidMedicIndex) continue;
        if (Soldiers[i].Health == ERiverfrontSoldierHealth::Healthy) Eff += 1.0;
        else if (Soldiers[i].IsLimping()) Eff += 0.5;
    }
    return FMath::Clamp(FMath::RoundToInt(100.0 * Eff / double(Soldiers.Num())), 0, 100);
}

FString ARiverfrontUnit::GetLostSpecialistsSummary() const
{
    if (!IsInfantry() || Soldiers.IsEmpty())
    {
        return FString();
    }
    if (IsSniperTeam())
    {
        if (bSpotterPickedUpSniperRifle)
        {
            return HasLivingSniperShooter() ? TEXT("SPOTTER ON RIFLE") : TEXT("NO SNIPER");
        }
        TArray<FString> Lost;
        if (!HasLivingSniperShooter()) Lost.Add(HasLivingSpotter() ? TEXT("RECOVERING RIFLE") : TEXT("NO SNIPER"));
        if (!HasLivingSpotter()) Lost.Add(TEXT("NO SPOTTER"));
        return FString::Join(Lost, TEXT("  |  "));
    }
    bool bHasSAW = false, bSAWWorking = false;
    bool bHasM203 = false, bM203Working = false;
    bool bHasPKM = false, bPKMWorking = false;
    bool bHasRPG = false, bRPGWorking = false;
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        const ERiverfrontSquadWeapon W = GetSoldierSpec(i).Weapon;
        const bool bHealthy = Soldiers[i].Health == ERiverfrontSoldierHealth::Healthy;
        if (W == ERiverfrontSquadWeapon::M249SAW) { bHasSAW = true; bSAWWorking |= bHealthy; }
        else if (W == ERiverfrontSquadWeapon::M16A1WithM203) { bHasM203 = true; bM203Working |= bHealthy; }
        else if (W == ERiverfrontSquadWeapon::PKM) { bHasPKM = true; bPKMWorking |= bHealthy; }
        else if (W == ERiverfrontSquadWeapon::RPG) { bHasRPG = true; bRPGWorking |= bHealthy; }
    }
    TArray<FString> Lost;
    if (bHasSAW && !bSAWWorking) Lost.Add(TEXT("SAW DOWN"));
    if (bHasM203 && !bM203Working) Lost.Add(TEXT("M203 DOWN"));
    if (bHasPKM && !bPKMWorking) Lost.Add(TEXT("PKM DOWN"));
    if (bHasRPG && !bRPGWorking) Lost.Add(TEXT("RPG DOWN"));
    return FString::Join(Lost, TEXT("  |  "));
}

void ARiverfrontUnit::ConsumePendingHitVocalEvents(TArray<FRiverfrontHitVocalEvent>& OutEvents)
{
    if (PendingHitVocalEvents.IsEmpty())
    {
        return;
    }
    OutEvents.Append(PendingHitVocalEvents);
    PendingHitVocalEvents.Reset();
}

bool ARiverfrontUnit::TakeVolleyDamage(int32 Amount, const ARiverfrontUnit* Source, bool bExplosive, ERiverfrontDamageClass DamageClass)
{
    if (Amount <= 0 || !IsAlive())
    {
        return false;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    LastDamagedAt = Now;
    if (Source && IsOpponent(*Source) && IsInfantry())
    {
        if (HouseFloor == 2) RoofIncoming = (Source->GroundPosition-GroundPosition).GetSafeNormal();
        if (Now >= ReturnUntil) ReactAt = Now + (IsMoving() ? 2.5 : 0.8);
        ReturnUntil = Now + 10;
        if (Discipline != ERiverfrontDiscipline::Free) Discipline = ERiverfrontDiscipline::Return;
    }
    if (Source && Now >= AlertUntil)
    {
        const FVector2D Heading = Source->GroundPosition - GroundPosition;
        AimYaw = FVector(Heading.X, Heading.Y, 0).Rotation().Yaw;
    }
    AlertUntil = FMath::Max(AlertUntil, Now + 4.8);
    if (!bExplosive && !Soldiers.IsEmpty())
    {
        double Covered = 0.0;
        int32 Standing = 0;
        for (const FRiverfrontSoldierVisual& Soldier : Soldiers)
        {
            if (!Soldier.IsDown())
            {
                Covered += Soldier.CoverBlend;
                ++Standing;
            }
        }
        if (Standing > 0)
        {
            Amount = FMath::Max(1, FMath::RoundToInt(Amount * (1.0 - 0.32 * Covered / Standing)));
        }
    }
    const bool bSmallArmsFilter = !bExplosive && DamageClass == ERiverfrontDamageClass::SmallArms && Source && !Soldiers.IsEmpty();
    TBitArray<> bExposedMask;
    if (bSmallArmsFilter)
    {
        bExposedMask.Init(false, Soldiers.Num());
        double TotalEffective = 0.0;
        double ExposedEffective = 0.0;
        for (int32 i = 0; i < Soldiers.Num(); ++i)
        {
            const FRiverfrontSoldierVisual& S = Soldiers[i];
            if (S.IsDown() || S.bEvacuated || S.bCapturedByEnemy)
            {
                continue;
            }
            const double Eff = (S.Health == ERiverfrontSoldierHealth::Healthy) ? 1.0 : (S.IsLimping() ? 0.5 : 0.0);
            TotalEffective += Eff;
            if (IsSoldierExposedToSmallArmsFrom(i, *Source))
            {
                bExposedMask[i] = true;
                ExposedEffective += Eff;
            }
        }
        if (ExposedEffective <= 0.01)
        {
            return false;
        }
        const double UnexposedEffective = FMath::Max(0.0, TotalEffective - ExposedEffective);
        if (UnexposedEffective > 0.01)
        {
            const int32 MinHealthToProtectUnexposed = FMath::CeilToInt(double(Combat.MaxHealth) * (UnexposedEffective / double(Soldiers.Num())));
            const int32 MaxAllowedDamage = FMath::Max(0, Combat.Health - MinHealthToProtectUnexposed);
            if (MaxAllowedDamage <= 0)
            {
                return false;
            }
            Amount = FMath::Min(Amount, MaxAllowedDamage);
        }
    }
    const int32 EffectiveAmount = (IsTechnical() && DamageClass == ERiverfrontDamageClass::HeavyAntiArmor)
        ? FMath::Max(Amount, Combat.Health)
        : Amount;
    const bool bDefeated = Combat.ApplyDamage(EffectiveAmount);
    if (IsTechnical())
    {
        ApplyTechnicalHit(EffectiveAmount, Source, DamageClass, Now);
    }

    // Map HP losses into realistic Healthy -> Limping / Incapacitated / Killed casualties!
    if (!Soldiers.IsEmpty())
    {
        FVector2D KnockDir = Source ? (GroundPosition - Source->GroundPosition).GetSafeNormal() : FVector2D(1.0, 0.0);
        if (KnockDir.IsNearlyZero()) KnockDir = FVector2D(1.0, 0.0);
        double Stagger = 0.0;

        auto AssignInjuryType = [](FRiverfrontSoldierVisual& Victim, int32 VictimIdx, bool bBlast)
        {
            if (Victim.InjuryType != ERiverfrontInjuryType::None)
            {
                return;
            }
            const int32 Roll = (VictimIdx + FMath::RandHelper(3)) % 3;
            if (bBlast)
            {
                Victim.InjuryType = (Roll == 0) ? ERiverfrontInjuryType::LimbTourniquet
                    : ((Roll == 1) ? ERiverfrontInjuryType::ChestSeal : ERiverfrontInjuryType::FieldBandage);
            }
            else
            {
                Victim.InjuryType = (Roll == 0) ? ERiverfrontInjuryType::LimbTourniquet
                    : ((Roll == 1) ? ERiverfrontInjuryType::ChestSeal : ERiverfrontInjuryType::FieldBandage);
            }
            Victim.bDressingApplied = false;
        };

        auto MarkDownState = [&](FRiverfrontSoldierVisual& Victim, ERiverfrontSoldierHealth NewState)
        {
            const bool bWasAlreadyDown = Victim.IsDown();
            if (HouseFloor == 2 && NewState != ERiverfrontSoldierHealth::Limping) RoofWatch = INDEX_NONE;
            const int32 VictimIdx = static_cast<int32>(&Victim - Soldiers.GetData());
            const FVector VocalBaseLoc = Victim.Root ? Victim.Root->GetComponentLocation() : GetActorLocation();
            Victim.Health = NewState;
            Victim.bDown = Victim.IsDown();
            if (NewState == ERiverfrontSoldierHealth::Limping)
            {
                AssignInjuryType(Victim, VictimIdx, bExplosive);
                Victim.WoundedAt = Now;
                Victim.DownSideSign = FMath::RandBool() ? 1.0 : -1.0;
                PendingHitVocalEvents.Add({VocalBaseLoc + FVector(0.0, 0.0, 140.0), false, false, bExplosive});
            }
            else if (Victim.IsDown() && !bWasAlreadyDown)
            {
                if (NewState == ERiverfrontSoldierHealth::Incapacitated)
                {
                    AssignInjuryType(Victim, VictimIdx, bExplosive);
                }
                PendingHitVocalEvents.Add({VocalBaseLoc + FVector(0.0, 0.0, 140.0),
                    NewState == ERiverfrontSoldierHealth::Killed,
                    NewState == ERiverfrontSoldierHealth::Incapacitated,
                    bExplosive});
                Victim.DownAt = Now + Stagger;
                Victim.WoundedAt = Now + Stagger;
                const FVector WorldLoc = Victim.Root->GetComponentLocation();
                Victim.DownWorldPos = FVector2D(WorldLoc.X / Centimeters, WorldLoc.Y / Centimeters);
                Victim.DownYaw = Victim.Root->GetComponentRotation().Yaw;
                Victim.DownStartHipZ = Victim.Hips ? Victim.Hips->GetRelativeLocation().Z : 82.0;
                Victim.DownStartProne = Victim.ProneBlend;
                Victim.DownSideSign = FMath::RandBool() ? 1.0 : -1.0;
                Victim.KnockbackDir = KnockDir.GetRotated(FMath::FRandRange(-25.0f, 25.0f));
                Victim.DeathStyle = FMath::RandHelper(3);
                Victim.bKilledByBlast = bExplosive;
                Stagger += FMath::FRandRange(0.04f, 0.11f);
                if (Side == ERiverfrontSide::Allied && IsInfantry())
                {
                    // Autonomous US "Man Down!" Battle Drill: immediately shift mission from Objective -> Defend & Save Soldier!
                    TriggerAutonomousCasualtyDrill(Victim.DownWorldPos, Now);
                }
            }
            else if (NewState == ERiverfrontSoldierHealth::Killed && bWasAlreadyDown)
            {
                // Incapacitated soldier finishes slumping flat to Killed
                Victim.bStabilizedAwaitingEvac = false;
                Victim.DownStartHipZ = 22.0;
                Victim.DownStartProne = 0.0;
                Victim.DownAt = Now + Stagger;
                Stagger += 0.05;
            }
            if (NewState == ERiverfrontSoldierHealth::Killed)
            {
                Victim.bStabilizedAwaitingEvac = false;
            }
        };

        if (bDefeated)
        {
            for (FRiverfrontSoldierVisual& S : Soldiers)
            {
                if (!S.IsKilled() && !S.bEvacuated && !S.bCapturedByEnemy)
                {
                    MarkDownState(S, ERiverfrontSoldierHealth::Killed);
                }
            }
        }
        else
        {
            // Target effective standing headcount tracks HP ratio (Healthy = 1.0, Limping = 0.5)
            const double TargetEffective = FMath::Max(1.0, Soldiers.Num() * (double(Combat.Health) / double(FMath::Max(1, Combat.MaxHealth))));
            auto CurrentEffective = [&]()
            {
                double E = 0.0;
                for (const FRiverfrontSoldierVisual& S : Soldiers)
                {
                    if (S.Health == ERiverfrontSoldierHealth::Healthy) E += 1.0;
                    else if (S.IsLimping()) E += 0.5;
                }
                return E;
            };
            int32 Guard = 0;
            while (CurrentEffective() > TargetEffective + 0.35 && Guard++ < 12)
            {
                TArray<int32, TInlineAllocator<12>> HealthyAll;
                TArray<int32, TInlineAllocator<12>> LimpingAll;
                for (int32 i = 0; i < Soldiers.Num(); ++i)
                {
                    if (!bExplosive && Soldiers[i].bInMelee)
                    {
                        continue; // Small-arms volleys target unengaged enemies — never mysteriously kill a melee duelist!
                    }
                    if (bSmallArmsFilter && !bExposedMask[i])
                    {
                        continue; // Solid cover completely shields this soldier from direct small-arms wounds/kills!
                    }
                    if (Soldiers[i].Health == ERiverfrontSoldierHealth::Healthy)
                    {
                        HealthyAll.Add(i);
                    }
                    else if (Soldiers[i].IsLimping())
                    {
                        LimpingAll.Add(i);
                    }
                }
                if (!LimpingAll.IsEmpty() && FMath::FRand() < 0.38f)
                {
                    // A walking-wounded soldier takes another hit -> drops Incapacitated or Killed
                    const int32 Idx = LimpingAll[FMath::RandHelper(LimpingAll.Num())];
                    MarkDownState(Soldiers[Idx], (bExplosive || FMath::FRand() < 0.55f)
                        ? ERiverfrontSoldierHealth::Killed : ERiverfrontSoldierHealth::Incapacitated);
                }
                else if (!HealthyAll.IsEmpty())
                {
                    // Eligibility already accounts for exposure. Equipment and roster order carry no weight.
                    const int32 Idx = HealthyAll[FMath::RandHelper(HealthyAll.Num())];
                    const float Roll = FMath::FRand();
                    // Explosives are deadlier; rifle fire produces a vivid mix of Limping, Incapacitated, and Killed!
                    const ERiverfrontSoldierHealth Outcome = bExplosive
                        ? (Roll < 0.45f ? ERiverfrontSoldierHealth::Killed : (Roll < 0.80f ? ERiverfrontSoldierHealth::Incapacitated : ERiverfrontSoldierHealth::Limping))
                        : (Roll < 0.28f ? ERiverfrontSoldierHealth::Killed : (Roll < 0.64f ? ERiverfrontSoldierHealth::Incapacitated : ERiverfrontSoldierHealth::Limping));
                    MarkDownState(Soldiers[Idx], Outcome);
                }
                else
                {
                    break;
                }
            }
        }
    }

    if (!bDefeated)
    {
        return false;
    }

    if (IsBlackHawk())
    {
        EmergencyDisembark();
    }
    if (ApacheRotorAudio)
    {
        ApacheRotorAudio->Stop();
    }
    StopOrders();
    DefeatedAt = Now;
    if (Soldiers.IsEmpty() && !IsTechnical())
    {
        SetActorHiddenInGame(true);
        SetActorTickEnabled(false);
    }
    return true;
}

FVector ARiverfrontUnit::FireVisual(int32 SoldierIndex, const ARiverfrontUnit& Target, double Now, bool bGrenade)
{
    if (IsApache() || IsDShK())
    {
        return FireSupportVisual(Target, Now);
    }
    if (IsTechnical())
    {
        return FireTechnicalVisual(Target, Now);
    }
    if (IsBlackHawk())
    {
        return FireBlackHawkVisual(Target, Now);
    }
    if (IsVehicle())
    {
        const FVector2D Heading = Target.GroundPosition - GroundPosition;
        const FRotator Aim = FVector(Heading.X, Heading.Y, 0).Rotation();
        LastFiredAt = Now;
        TurretAimYaw = Aim.Yaw;
        if (IsHumvee())
        {
            // Sprung chassis may tilt, so traverse in chassis-relative space and elevate the MK 19 cradle to the lob angle
            Turret->SetRelativeRotation(FRotator(0.0, FRotator::NormalizeAxis(Aim.Yaw - GetActorRotation().Yaw), 0.0));
            HumveeGunPitchGoal = ComputeHumveeGunPitch(Target);
            HumveeGunPitchDeg = HumveeGunPitchGoal;
            if (HumveeGunMount)
            {
                HumveeGunMount->SetRelativeRotation(FRotator(HumveeGunPitchDeg, 0.0, 0.0));
            }
            // Launcher recoil kicks the hull suspension
            HumveePitchVel += 7.0;
            HumveeHeaveVel -= 5.0;
        }
        else
        {
            Turret->SetWorldRotation(Aim);
        }
        BarrelSlide->SetRelativeLocation(FVector::ZeroVector);
        return BarrelSlide->GetComponentTransform().TransformPosition(FVector(IsHumvee() ? 90.8 : 168, 0, 0));
    }
    FRiverfrontSoldierVisual& Soldier = Soldiers[SoldierIndex];
    Soldier.LastShotAt = Now;
    if (!bGrenade) RecordSmallArmsShot(SoldierIndex, Now);
    const FVector ToTarget = Target.GetActorLocation() - Soldier.Root->GetComponentLocation();
    Soldier.Root->SetWorldRotation(FRotator(0, ToTarget.Rotation().Yaw, 0));
    const FVector Muzzle = Soldier.MuzzleOffset;
    if (bGrenade)
    {
        Soldier.LastGrenadeAt = Now;
        if (GetSoldierSpec(SoldierIndex).Weapon == ERiverfrontSquadWeapon::RPG)
        {
            Soldier.GrenadeReadyAt = FMath::Max(Soldier.GrenadeReadyAt, Now + 5.5);
            return Soldier.Weapon->GetComponentTransform().TransformPosition(Muzzle);
        }
        return Soldier.Weapon->GetComponentTransform().TransformPosition(Muzzle - FVector(14.5, 0.0, 9.9));
    }
    return Soldier.Weapon->GetComponentTransform().TransformPosition(Muzzle);
}

void ARiverfrontUnit::RecordSmallArmsShot(int32 Index, double Now)
{
    const auto Weapon = GetSoldierActiveWeapon(Index);
    if (Weapon == ERiverfrontSquadWeapon::RPG) return;
    const bool bBelt = Weapon == ERiverfrontSquadWeapon::M249SAW || Weapon == ERiverfrontSquadWeapon::PKM;
    const int32 MagCap = bBelt ? 100
        : (Weapon == ERiverfrontSquadWeapon::M40 ? 5
            : (Weapon == ERiverfrontSquadWeapon::SVD ? 10 : 30));
    FRiverfrontSoldierVisual& S = Soldiers[Index];
    if (++S.RoundsFired < MagCap) return;
    S.RoundsFired = 0;
    S.ReloadStart = Now + 0.12;
    S.ReloadEnd = S.ReloadStart + (bBelt ? 4.4 : 2.35);
}

FVector ARiverfrontUnit::FireVisualAtPoint(int32 SoldierIndex, FVector2D TargetGround, double Now)
{
    if (!Soldiers.IsValidIndex(SoldierIndex) || !Soldiers[SoldierIndex].Root || !Soldiers[SoldierIndex].Weapon)
    {
        return GetActorLocation() + FVector(0.0, 0.0, 120.0);
    }
    FRiverfrontSoldierVisual& Soldier = Soldiers[SoldierIndex];
    Soldier.LastShotAt = Now;
    RecordSmallArmsShot(SoldierIndex, Now);
    const double TargetZ = Environment ? Environment->SurfaceZ(TargetGround) : (GetActorLocation().Z / Centimeters);
    const FVector TargetWorld(TargetGround.X * Centimeters, TargetGround.Y * Centimeters, (TargetZ + 1.0) * Centimeters);
    const FVector ToTarget = TargetWorld - Soldier.Root->GetComponentLocation();
    Soldier.Root->SetWorldRotation(FRotator(0.0, ToTarget.Rotation().Yaw, 0.0));
    return Soldier.Weapon->GetComponentTransform().TransformPosition(Soldier.MuzzleOffset);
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

bool ARiverfrontUnit::CanThrowHandGrenadeNow(double Now) const
{
    return IsAlive() && IsInfantry() && !bEmbarked && HandGrenadeCount > 0
        && Now >= NextHandGrenadeAt && !IsPreparingHandGrenade()
        && SelectHandGrenadeThrower(GroundPosition) != INDEX_NONE;
}

bool ARiverfrontUnit::CanThrowSmokeGrenadeNow(double Now) const
{
    return IsAlive() && IsInfantry() && !bEmbarked && SmokeGrenadeCount > 0
        && Now >= NextSmokeGrenadeAt && !IsPreparingHandGrenade()
        && SelectHandGrenadeThrower(GroundPosition) != INDEX_NONE;
}

bool ARiverfrontUnit::IsSoldierThrowingGrenade(int32 SoldierIndex, double Now, double& OutPhase) const
{
    OutPhase = 0.0;
    if (HandGrenadeThrowerIndex == INDEX_NONE || SoldierIndex != HandGrenadeThrowerIndex
        || !Soldiers.IsValidIndex(SoldierIndex) || Soldiers[SoldierIndex].IsDown())
    {
        return false;
    }
    if (Now < HandGrenadeWindupStart || Now > HandGrenadeFollowThroughEnd)
    {
        return false;
    }
    if (Now < HandGrenadeReleaseAt)
    {
        const double Denom = FMath::Max(0.01, HandGrenadeReleaseAt - HandGrenadeWindupStart);
        OutPhase = FMath::Clamp((Now - HandGrenadeWindupStart) / Denom, 0.0, 1.0);
    }
    else
    {
        const double Denom = FMath::Max(0.01, HandGrenadeFollowThroughEnd - HandGrenadeReleaseAt);
        OutPhase = 1.0 + 0.35 * FMath::Clamp((Now - HandGrenadeReleaseAt) / Denom, 0.0, 1.0);
    }
    return true;
}

bool ARiverfrontUnit::IsSoldierBusyThrowing(int32 SoldierIndex, double Now) const
{
    double Phase = 0.0;
    return IsSoldierThrowingGrenade(SoldierIndex, Now, Phase);
}

bool ARiverfrontUnit::IsInCoverPosition(FVector2D ThreatPos) const
{
    if (!Environment || !IsInfantry() || IsMoving())
    {
        return false;
    }
    if (Environment->IsInDirectionalCover(GroundPosition, ThreatPos))
    {
        return true;
    }
    const FVector2D ThreatDir = (ThreatPos - GroundPosition).GetSafeNormal();
    FBox2D Barrier;
    FVector2D SafeCenter, SafeNormal, AlongWall;
    double WallLen = 0.0;
    if (!ThreatDir.IsNearlyZero()
        && Environment->FindCoverWallNear(GroundPosition, ThreatDir, Barrier, SafeCenter, SafeNormal, AlongWall, WallLen))
    {
        return true;
    }
    for (const FRiverfrontSoldierVisual& Soldier : Soldiers)
    {
        if (!Soldier.IsDown() && Soldier.Root)
        {
            const FVector Loc = Soldier.Root->GetComponentLocation();
            if (Environment->IsInDirectionalCover(FVector2D(Loc.X / Centimeters, Loc.Y / Centimeters), ThreatPos))
            {
                return true;
            }
        }
    }
    return false;
}

int32 ARiverfrontUnit::SelectHandGrenadeThrower(FVector2D TargetGround) const
{
    if (!IsInfantry() || Soldiers.IsEmpty())
    {
        return INDEX_NONE;
    }
    const FVector TargetCm(TargetGround.X * Centimeters, TargetGround.Y * Centimeters, 0.0);
    int32 BestCoveredLight = INDEX_NONE;
    double BestCoveredLightDistSq = TNumericLimits<double>::Max();
    int32 BestCoveredAny = INDEX_NONE;
    double BestCoveredAnyDistSq = TNumericLimits<double>::Max();
    int32 BestPreferred = INDEX_NONE;
    double BestPreferredDistSq = TNumericLimits<double>::Max();
    int32 BestFallback = INDEX_NONE;
    double BestFallbackDistSq = TNumericLimits<double>::Max();

    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        if (Soldiers[i].IsDown() || IsSoldierMedicBusy(i) || !Soldiers[i].Root)
        {
            continue;
        }
        const FVector Loc = Soldiers[i].Root->GetComponentLocation();
        const FVector2D Pos2D(Loc.X / Centimeters, Loc.Y / Centimeters);
        const double DistSq = FVector::DistSquared2D(Loc, TargetCm);
        const ERiverfrontSquadWeapon Weapon = GetSoldierSpec(i).Weapon;
        const bool bLightRifleman = Soldiers[i].Health == ERiverfrontSoldierHealth::Healthy
            && Weapon != ERiverfrontSquadWeapon::M249SAW
            && Weapon != ERiverfrontSquadWeapon::PKM
            && Weapon != ERiverfrontSquadWeapon::RPG;
        const bool bInCover = Environment && Environment->IsInDirectionalCover(Pos2D, TargetGround);
        if (bInCover)
        {
            if (bLightRifleman && DistSq < BestCoveredLightDistSq)
            {
                BestCoveredLightDistSq = DistSq;
                BestCoveredLight = i;
            }
            if (DistSq < BestCoveredAnyDistSq)
            {
                BestCoveredAnyDistSq = DistSq;
                BestCoveredAny = i;
            }
        }
        if (bLightRifleman)
        {
            if (DistSq < BestPreferredDistSq)
            {
                BestPreferredDistSq = DistSq;
                BestPreferred = i;
            }
        }
        else if (DistSq < BestFallbackDistSq)
        {
            BestFallbackDistSq = DistSq;
            BestFallback = i;
        }
    }
    if (BestCoveredLight != INDEX_NONE) return BestCoveredLight;
    if (BestCoveredAny != INDEX_NONE) return BestCoveredAny;
    return BestPreferred != INDEX_NONE ? BestPreferred : BestFallback;
}

void ARiverfrontUnit::CancelHandGrenadeOrder()
{
    bPendingHandGrenadeOrder = false;
    if (!bHandGrenadeReleased)
    {
        HandGrenadeThrowerIndex = INDEX_NONE;
        HandGrenadeWindupStart = -10.0;
        HandGrenadeReleaseAt = -10.0;
        HandGrenadeFollowThroughEnd = -10.0;
    }
}

bool ARiverfrontUnit::BeginHandGrenadeWindup(FVector2D TargetGround, double Now, ERiverfrontThrowKind InThrowKind)
{
    const int32 Thrower = SelectHandGrenadeThrower(TargetGround);
    const int32 SupplyLeft = (InThrowKind == ERiverfrontThrowKind::Smoke) ? SmokeGrenadeCount : HandGrenadeCount;
    if (Thrower == INDEX_NONE || SupplyLeft <= 0)
    {
        return false;
    }
    const double WindupDur = (InThrowKind == ERiverfrontThrowKind::Smoke) ? RiverfrontSmokeGrenadeWindup : RiverfrontHandGrenadeWindup;
    const double FollowDur = (InThrowKind == ERiverfrontThrowKind::Smoke) ? RiverfrontSmokeGrenadeFollowThrough : RiverfrontHandGrenadeFollowThrough;
    ActiveThrowKind = InThrowKind;
    HandGrenadeThrowerIndex = Thrower;
    HandGrenadeWindupStart = Now;
    HandGrenadeReleaseAt = Now + WindupDur;
    HandGrenadeFollowThroughEnd = HandGrenadeReleaseAt + FollowDur;
    HandGrenadeTargetWorld = TargetGround;
    bHandGrenadeReleased = false;
    AlertUntil = FMath::Max(AlertUntil, Now + 5.0);

    const FVector2D Heading = TargetGround - GroundPosition;
    if (!Heading.IsNearlyZero())
    {
        AimYaw = FVector(Heading.X, Heading.Y, 0.0).Rotation().Yaw;
        if (Soldiers[Thrower].Root)
        {
            const FVector ThrowerLoc = Soldiers[Thrower].Root->GetComponentLocation();
            const FVector ToTarget(TargetGround.X * Centimeters - ThrowerLoc.X, TargetGround.Y * Centimeters - ThrowerLoc.Y, 0.0);
            if (!ToTarget.IsNearlyZero())
            {
                Soldiers[Thrower].Root->SetWorldRotation(FRotator(0.0, ToTarget.Rotation().Yaw, 0.0));
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_%s_WINDUP squad=%s thrower=%d target=(%.1f,%.1f) remaining=%d"),
        InThrowKind == ERiverfrontThrowKind::Smoke ? TEXT("SMOKE_GRENADE") : TEXT("HAND_GRENADE"),
        *Callsign, Thrower, TargetGround.X, TargetGround.Y, SupplyLeft);
    return true;
}

bool ARiverfrontUnit::OrderThrowHandGrenade(FVector2D TargetGround, double Now, FString& OutReason)
{
    OutReason.Reset();
    if (!IsAlive() || !IsInfantry() || bEmbarked)
    {
        OutReason = TEXT("Only active infantry squads can throw frag grenades");
        return false;
    }
    if (HandGrenadeCount <= 0)
    {
        OutReason = FString::Printf(TEXT("%s has no frag grenades remaining"), *Callsign);
        return false;
    }
    if (IsPreparingHandGrenade())
    {
        OutReason = FString::Printf(TEXT("%s is already throwing a grenade"), *Callsign);
        return false;
    }
    if (Now < NextHandGrenadeAt)
    {
        OutReason = FString::Printf(TEXT("Frag cooldown: %.1fs remaining"), NextHandGrenadeAt - Now);
        return false;
    }
    FVector Window, Inside;
    if (Environment && Environment->FragWindow(GroundPosition, TargetGround, Window, Inside))
    {
        const double Range = FVector2D::Distance(GroundPosition,FVector2D(Window)/100);
        if (Range < RiverfrontHandGrenadeMinRange || Range > RiverfrontHandGrenadeMaxRange)
        {
            OutReason = TEXT("Move into grenade range of the window");
            return false;
        }
        if (!Environment->HasClearShot(GroundPosition, FVector2D(Window)/100, 1.6, Window.Z/100 - Environment->SurfaceZ(FVector2D(Window)/100)))
        {
            OutReason = TEXT("No clear throw to that window");
            return false;
        }
        StopMoving();
        bPendingHandGrenadeOrder = false;
        ++OrderRevision;
        return BeginHandGrenadeWindup(TargetGround, Now, ERiverfrontThrowKind::Frag);
    }
    const int32 ThrowerIdx = SelectHandGrenadeThrower(TargetGround);
    if (ThrowerIdx == INDEX_NONE)
    {
        OutReason = TEXT("No able soldier available to throw frag");
        return false;
    }

    double Dist = FVector2D::Distance(GroundPosition, TargetGround);
    if (Soldiers.IsValidIndex(ThrowerIdx) && Soldiers[ThrowerIdx].Root)
    {
        const FVector TLoc = Soldiers[ThrowerIdx].Root->GetComponentLocation();
        const double ThrowerDist = FVector2D::Distance(FVector2D(TLoc.X / Centimeters, TLoc.Y / Centimeters), TargetGround);
        Dist = FMath::Min(Dist, ThrowerDist);
    }
    if (Dist < RiverfrontHandGrenadeMinRange)
    {
        OutReason = FString::Printf(TEXT("Target too close (%.0fm < %.0fm min safe range)"), Dist, RiverfrontHandGrenadeMinRange);
        return false;
    }
    if (Dist <= RiverfrontHandGrenadeMaxRange)
    {
        StopMoving();
        bPendingHandGrenadeOrder = false;
        ++OrderRevision;
        return BeginHandGrenadeWindup(TargetGround, Now, ERiverfrontThrowKind::Frag);
    }

    // NEVER pull a covered squad out of cover into enemy fire just to throw an out-of-range grenade!
    if (IsInCoverPosition(TargetGround))
    {
        OutReason = FString::Printf(TEXT("Out of frag range (%.0fm > %.0fm max) — holding cover"), Dist, RiverfrontHandGrenadeMaxRange);
        return false;
    }

    // Open-ground squad beyond max throw range: move into throw range and throw automatically
    const FVector2D Approach = (GroundPosition - TargetGround).GetSafeNormal();
    const double ThrowApproachDist = FMath::Max(double(RiverfrontHandGrenadeMinRange) + 4.0, double(RiverfrontHandGrenadeMaxRange) - 4.0);
    for (const double Angle : {0.0, -20.0, 20.0, -45.0, 45.0, -75.0, 75.0})
    {
        const FVector2D Spot = TargetGround + Approach.GetRotated(Angle) * ThrowApproachDist;
        if (Environment && Environment->CanMoveTo(Spot, 0.95f) && PlanMove(Spot))
        {
            AttackTarget = nullptr;
            bAttackRouteBlocked = false;
            bBoundingOverwatch = false;
            bBoundTeamMoving = false;
            bRenderingAid = false;
            AidMedicIndex = INDEX_NONE;
            AidPatientIndex = INDEX_NONE;
            AidProgress = 0.0;
            bAidMedicArrived = false;
            bPendingHandGrenadeOrder = true;
            PendingThrowKind = ERiverfrontThrowKind::Frag;
            PendingHandGrenadeTarget = TargetGround;
            ++OrderRevision;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_HAND_GRENADE_APPROACH squad=%s target=(%.1f,%.1f) dist=%.1fm"),
                *Callsign, TargetGround.X, TargetGround.Y, Dist);
            return true;
        }
    }
    OutReason = TEXT("No clear route into frag throw range");
    return false;
}

bool ARiverfrontUnit::OrderThrowSmokeGrenade(FVector2D TargetGround, double Now, FString& OutReason, bool bAutomatic)
{
    OutReason.Reset();
    if (!IsAlive() || !IsInfantry() || bEmbarked)
    {
        OutReason = TEXT("Only active infantry squads can throw smoke grenades");
        return false;
    }
    if (SmokeGrenadeCount <= 0)
    {
        OutReason = FString::Printf(TEXT("%s has no smoke grenades remaining"), *Callsign);
        return false;
    }
    if (IsPreparingHandGrenade())
    {
        OutReason = FString::Printf(TEXT("%s is already throwing a grenade"), *Callsign);
        return false;
    }
    if (Now < NextSmokeGrenadeAt)
    {
        OutReason = FString::Printf(TEXT("Smoke cooldown: %.1fs remaining"), NextSmokeGrenadeAt - Now);
        return false;
    }
    const int32 ThrowerIdx = SelectHandGrenadeThrower(TargetGround);
    if (ThrowerIdx == INDEX_NONE)
    {
        OutReason = TEXT("No able soldier available to throw smoke");
        return false;
    }

    double Dist = FVector2D::Distance(GroundPosition, TargetGround);
    if (Soldiers.IsValidIndex(ThrowerIdx) && Soldiers[ThrowerIdx].Root)
    {
        const FVector TLoc = Soldiers[ThrowerIdx].Root->GetComponentLocation();
        const double ThrowerDist = FVector2D::Distance(FVector2D(TLoc.X / Centimeters, TLoc.Y / Centimeters), TargetGround);
        Dist = FMath::Min(Dist, ThrowerDist);
    }
    if (Dist < RiverfrontSmokeGrenadeMinRange)
    {
        OutReason = FString::Printf(TEXT("Target too close (%.0fm < %.0fm min smoke range)"), Dist, RiverfrontSmokeGrenadeMinRange);
        return false;
    }
    if (bAutomatic)
    {
        // A defensive throw must not replace a route, a queued attack or a player's grenade order.
        if (Dist > RiverfrontSmokeGrenadeMaxRange || HasPendingHandGrenadeOrder() || HasPendingAT4Order()
            || IsPreparingAT4() || Now < ReactAt) return false;
        return BeginHandGrenadeWindup(TargetGround, Now, ERiverfrontThrowKind::Smoke);
    }
    if (Dist <= RiverfrontSmokeGrenadeMaxRange)
    {
        StopMoving();
        bPendingHandGrenadeOrder = false;
        ++OrderRevision;
        return BeginHandGrenadeWindup(TargetGround, Now, ERiverfrontThrowKind::Smoke);
    }

    // NEVER pull a covered squad out of cover into enemy fire just to throw an out-of-range smoke grenade!
    if (IsInCoverPosition(TargetGround))
    {
        OutReason = FString::Printf(TEXT("Out of smoke range (%.0fm > %.0fm max) — holding cover"), Dist, RiverfrontSmokeGrenadeMaxRange);
        return false;
    }

    // Open-ground squad beyond max smoke throw range: move into throw range and throw automatically
    const FVector2D Approach = (GroundPosition - TargetGround).GetSafeNormal();
    const double ThrowApproachDist = FMath::Max(double(RiverfrontSmokeGrenadeMinRange) + 4.0, double(RiverfrontSmokeGrenadeMaxRange) - 4.0);
    for (const double Angle : {0.0, -20.0, 20.0, -45.0, 45.0, -75.0, 75.0})
    {
        const FVector2D Spot = TargetGround + Approach.GetRotated(Angle) * ThrowApproachDist;
        if (Environment && Environment->CanMoveTo(Spot, 0.95f) && PlanMove(Spot))
        {
            AttackTarget = nullptr;
            bAttackRouteBlocked = false;
            bBoundingOverwatch = false;
            bBoundTeamMoving = false;
            bRenderingAid = false;
            AidMedicIndex = INDEX_NONE;
            AidPatientIndex = INDEX_NONE;
            AidProgress = 0.0;
            bAidMedicArrived = false;
            bPendingHandGrenadeOrder = true;
            PendingThrowKind = ERiverfrontThrowKind::Smoke;
            PendingHandGrenadeTarget = TargetGround;
            ++OrderRevision;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SMOKE_GRENADE_APPROACH squad=%s target=(%.1f,%.1f) dist=%.1fm"),
                *Callsign, TargetGround.X, TargetGround.Y, Dist);
            return true;
        }
    }
    OutReason = TEXT("No clear route into smoke throw range");
    return false;
}

bool ARiverfrontUnit::AdvanceHandGrenade(double Now, FVector& OutReleasePos, FVector2D& OutTargetGround, int32& OutThrowerIndex, bool& OutIsSmoke)
{
    OutReleasePos = FVector::ZeroVector;
    OutTargetGround = FVector2D::ZeroVector;
    OutThrowerIndex = INDEX_NONE;
    OutIsSmoke = false;

    if (!IsAlive() || !IsInfantry() || bEmbarked)
    {
        CancelHandGrenadeOrder();
        return false;
    }

    if (bPendingHandGrenadeOrder)
    {
        const bool bPendingSmoke = (PendingThrowKind == ERiverfrontThrowKind::Smoke);
        const int32 SupplyLeft = bPendingSmoke ? SmokeGrenadeCount : HandGrenadeCount;
        const double NextReady = bPendingSmoke ? NextSmokeGrenadeAt : NextHandGrenadeAt;
        const double MinR = bPendingSmoke ? double(RiverfrontSmokeGrenadeMinRange) : double(RiverfrontHandGrenadeMinRange);
        const double MaxR = bPendingSmoke ? double(RiverfrontSmokeGrenadeMaxRange) : double(RiverfrontHandGrenadeMaxRange);
        if (SupplyLeft <= 0)
        {
            bPendingHandGrenadeOrder = false;
            return false;
        }
        const double Dist = FVector2D::Distance(GroundPosition, PendingHandGrenadeTarget);
        if (Dist >= MinR && Dist <= MaxR - 0.5 && Now >= NextReady)
        {
            const FVector2D Target = PendingHandGrenadeTarget;
            const ERiverfrontThrowKind KindToThrow = PendingThrowKind;
            bPendingHandGrenadeOrder = false;
            StopMoving();
            BeginHandGrenadeWindup(Target, Now, KindToThrow);
        }
        else if (!IsMoving())
        {
            if (Dist >= MinR && Dist <= MaxR && Now >= NextReady)
            {
                const FVector2D Target = PendingHandGrenadeTarget;
                const ERiverfrontThrowKind KindToThrow = PendingThrowKind;
                bPendingHandGrenadeOrder = false;
                BeginHandGrenadeWindup(Target, Now, KindToThrow);
            }
            else
            {
                bPendingHandGrenadeOrder = false;
            }
        }
    }

    if (HandGrenadeThrowerIndex == INDEX_NONE)
    {
        return false;
    }

    if (!Soldiers.IsValidIndex(HandGrenadeThrowerIndex) || Soldiers[HandGrenadeThrowerIndex].IsDown())
    {
        if (!bHandGrenadeReleased)
        {
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_%s_ABORTED squad=%s thrower=%d"),
                ActiveThrowKind == ERiverfrontThrowKind::Smoke ? TEXT("SMOKE_GRENADE") : TEXT("HAND_GRENADE"),
                *Callsign, HandGrenadeThrowerIndex);
        }
        HandGrenadeThrowerIndex = INDEX_NONE;
        bHandGrenadeReleased = false;
        return false;
    }

    if (!bHandGrenadeReleased && Now >= HandGrenadeReleaseAt)
    {
        bHandGrenadeReleased = true;
        const bool bSmoke = (ActiveThrowKind == ERiverfrontThrowKind::Smoke);
        if (bSmoke)
        {
            SmokeGrenadeCount = FMath::Max(0, SmokeGrenadeCount - 1);
            NextSmokeGrenadeAt = Now + RiverfrontSmokeGrenadeCooldown;
        }
        else
        {
            HandGrenadeCount = FMath::Max(0, HandGrenadeCount - 1);
            NextHandGrenadeAt = Now + RiverfrontHandGrenadeCooldown;
        }

        const FRiverfrontSoldierVisual& Thrower = Soldiers[HandGrenadeThrowerIndex];
        const FVector BaseLoc = Thrower.Root ? Thrower.Root->GetComponentLocation() : GetActorLocation();
        const FVector2D Dir2D = (HandGrenadeTargetWorld - FVector2D(BaseLoc.X / Centimeters, BaseLoc.Y / Centimeters)).GetSafeNormal();
        const FVector ForwardCm = Dir2D.IsNearlyZero() ? GetActorForwardVector() : FVector(Dir2D.X, Dir2D.Y, 0.0);
        const FVector RightCm(-ForwardCm.Y, ForwardCm.X, 0.0);
        // Over-wall crouched hand release (~1.52 m clearing the 1.2 m barrier while keeping head low behind cover)
        const bool bThrowerCovered = Environment
            && Environment->IsInDirectionalCover(FVector2D(BaseLoc.X / Centimeters, BaseLoc.Y / Centimeters), HandGrenadeTargetWorld);
        const double ReleaseZ = bThrowerCovered ? 152.0 : 170.0;
        OutReleasePos = BaseLoc + ForwardCm * 26.0 + RightCm * 16.0 + FVector(0.0, 0.0, ReleaseZ);
        OutTargetGround = HandGrenadeTargetWorld;
        OutThrowerIndex = HandGrenadeThrowerIndex;
        OutIsSmoke = bSmoke;
        return true;
    }

    if (bHandGrenadeReleased && Now > HandGrenadeFollowThroughEnd)
    {
        HandGrenadeThrowerIndex = INDEX_NONE;
        bHandGrenadeReleased = false;
    }
    return false;
}

int32 ARiverfrontUnit::GetAT4CarrierIndex() const
{
    if (!IsAlive() || !IsInfantry() || Side != ERiverfrontSide::Allied || bEmbarked)
    {
        return INDEX_NONE;
    }
    if (Soldiers.IsValidIndex(RiverfrontUSAT4CarrierIndex) && !Soldiers[RiverfrontUSAT4CarrierIndex].IsDown())
    {
        return RiverfrontUSAT4CarrierIndex;
    }
    return INDEX_NONE;
}

bool ARiverfrontUnit::CanFireAT4Now(double Now) const
{
    return IsAlive() && IsInfantry() && Side == ERiverfrontSide::Allied && !bEmbarked
        && AT4Count > 0 && AT4ShooterIndex == INDEX_NONE && GetAT4CarrierIndex() != INDEX_NONE;
}

bool ARiverfrontUnit::IsSoldierDeployingAT4(int32 SoldierIndex, double Now, double& OutPhase) const
{
    OutPhase = 0.0;
    if (AT4ShooterIndex != SoldierIndex || SoldierIndex == INDEX_NONE)
    {
        return false;
    }
    if (Now < AT4WindupStart || Now > AT4FollowThroughEnd)
    {
        return false;
    }
    if (Now <= AT4FireAt)
    {
        const double Denom = FMath::Max(0.05, AT4FireAt - AT4WindupStart);
        OutPhase = FMath::Clamp((Now - AT4WindupStart) / Denom, 0.0, 1.0);
    }
    else
    {
        const double Denom = FMath::Max(0.05, AT4FollowThroughEnd - AT4FireAt);
        OutPhase = 1.0 + 0.48 * FMath::Clamp((Now - AT4FireAt) / Denom, 0.0, 1.0);
    }
    return true;
}

bool ARiverfrontUnit::IsSoldierBusyAT4(int32 SoldierIndex, double Now) const
{
    double Phase = 0.0;
    return IsSoldierDeployingAT4(SoldierIndex, Now, Phase);
}

void ARiverfrontUnit::CancelAT4Order()
{
    bPendingAT4Order = false;
    PendingAT4TargetUnit.Reset();
    if (!bAT4Fired)
    {
        AT4ShooterIndex = INDEX_NONE;
        AT4TargetUnit.Reset();
    }
}

bool ARiverfrontUnit::BeginAT4Windup(FVector2D TargetGround, ARiverfrontUnit* TargetUnit, double Now)
{
    if (!IsAlive() || !IsInfantry() || Side != ERiverfrontSide::Allied || bEmbarked || AT4Count <= 0)
    {
        return false;
    }
    const int32 CarrierIdx = GetAT4CarrierIndex();
    if (CarrierIdx == INDEX_NONE)
    {
        return false;
    }
    // Cancel medic aid or suppressive fire if the AT4 carrier was busy
    if (bRenderingAid && AidMedicIndex == CarrierIdx)
    {
        bRenderingAid = false;
        AidMedicIndex = INDEX_NONE;
        AidPatientIndex = INDEX_NONE;
        AidProgress = 0.0;
        bAidMedicArrived = false;
    }
    if (HandGrenadeThrowerIndex == CarrierIdx && !bHandGrenadeReleased)
    {
        CancelHandGrenadeOrder();
    }
    CancelSuppressiveFire();

    AT4ShooterIndex = CarrierIdx;
    AT4WindupStart = Now;
    AT4FireAt = Now + RiverfrontAT4Windup;
    AT4FollowThroughEnd = AT4FireAt + RiverfrontAT4FollowThrough;
    AT4TargetWorld = (TargetUnit && TargetUnit->IsAlive()) ? TargetUnit->GetGroundPosition() : TargetGround;
    AT4TargetUnit = TargetUnit;
    bAT4Fired = false;
    bAT4TubeDropped = false;
    AlertUntil = FMath::Max(AlertUntil, Now + 7.5);
    const FVector2D Delta = AT4TargetWorld - GroundPosition;
    if (!Delta.IsNearlyZero())
    {
        AimYaw = FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X));
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AT4_DEPLOY squad=%s carrier=%d target=(%.1f,%.1f) unit=%s"),
        *Callsign, CarrierIdx, AT4TargetWorld.X, AT4TargetWorld.Y, TargetUnit ? *TargetUnit->GetCallsign() : TEXT("GROUND"));
    return true;
}

bool ARiverfrontUnit::OrderFireAT4(FVector2D TargetGround, ARiverfrontUnit* TargetUnit, double Now, FString& OutReason, TOptional<double> HouseZ)
{
    OutReason.Reset();
    if (!IsAlive() || !IsInfantry() || Side != ERiverfrontSide::Allied || bEmbarked)
    {
        OutReason = TEXT("Only active US Infantry squads carry the M136 AT4");
        return false;
    }
    if (AT4Count <= 0)
    {
        OutReason = FString::Printf(TEXT("%s has already expended its disposable AT4"), *Callsign);
        return false;
    }
    if (IsPreparingAT4())
    {
        OutReason = FString::Printf(TEXT("%s is already shouldering the AT4"), *Callsign);
        return false;
    }
    const int32 CarrierIdx = GetAT4CarrierIndex();
    if (CarrierIdx == INDEX_NONE)
    {
        OutReason = FString::Printf(TEXT("%s AT4 gunner is down"), *Callsign);
        return false;
    }

    const FVector2D EffectiveTarget = (TargetUnit && TargetUnit->IsAlive()) ? TargetUnit->GetGroundPosition() : TargetGround;
    double Dist = FVector2D::Distance(GroundPosition, EffectiveTarget);
    if (Soldiers.IsValidIndex(CarrierIdx) && Soldiers[CarrierIdx].Root)
    {
        const FVector CLoc = Soldiers[CarrierIdx].Root->GetComponentLocation();
        Dist = FMath::Min(Dist, FVector2D::Distance(FVector2D(CLoc.X / Centimeters, CLoc.Y / Centimeters), EffectiveTarget));
    }
    if (Dist < RiverfrontAT4MinRange)
    {
        OutReason = FString::Printf(TEXT("Target too close for AT4 arming (%.0fm < %.0fm min)"), Dist, RiverfrontAT4MinRange);
        return false;
    }
    if (Dist <= RiverfrontAT4MaxRange)
    {
        StopMoving();
        bPendingAT4Order = false;
        PendingAT4TargetUnit.Reset();
        ++OrderRevision;
        AT4HouseZ = HouseZ;
        return BeginAT4Windup(EffectiveTarget, TargetUnit, Now);
    }

    if (IsInCoverPosition(EffectiveTarget))
    {
        OutReason = FString::Printf(TEXT("Out of AT4 range (%.0fm > %.0fm max) — holding cover"), Dist, RiverfrontAT4MaxRange);
        return false;
    }

    // Open-ground squad beyond max AT4 range: advance into range and deploy automatically
    const FVector2D Approach = (GroundPosition - EffectiveTarget).GetSafeNormal();
    const double ApproachDist = FMath::Max(double(RiverfrontAT4MinRange) + 5.0, double(RiverfrontAT4MaxRange) - 4.0);
    for (const double Angle : {0.0, -20.0, 20.0, -45.0, 45.0})
    {
        const FVector2D Spot = EffectiveTarget + Approach.GetRotated(Angle) * ApproachDist;
        if (Environment && Environment->CanMoveTo(Spot, 0.95f) && PlanMove(Spot))
        {
            AttackTarget = nullptr;
            bAttackRouteBlocked = false;
            bBoundingOverwatch = false;
            bBoundTeamMoving = false;
            bPendingAT4Order = true;
            AT4HouseZ = HouseZ;
            PendingAT4Target = EffectiveTarget;
            PendingAT4TargetUnit = TargetUnit;
            ++OrderRevision;
            return true;
        }
    }
    OutReason = TEXT("No clear route into AT4 firing range");
    return false;
}

bool ARiverfrontUnit::AdvanceAT4(double Now, FVector& OutMuzzlePos, FVector& OutVenturiPos, FVector& OutTargetPos, int32& OutShooterIndex, ARiverfrontUnit*& OutTargetUnit)
{
    OutMuzzlePos = FVector::ZeroVector;
    OutVenturiPos = FVector::ZeroVector;
    OutTargetPos = FVector::ZeroVector;
    OutShooterIndex = INDEX_NONE;
    OutTargetUnit = nullptr;

    if (!IsAlive() || !IsInfantry() || Side != ERiverfrontSide::Allied || bEmbarked)
    {
        CancelAT4Order();
        return false;
    }

    if (bPendingAT4Order)
    {
        if (AT4Count <= 0 || GetAT4CarrierIndex() == INDEX_NONE)
        {
            bPendingAT4Order = false;
            PendingAT4TargetUnit.Reset();
            return false;
        }
        ARiverfrontUnit* PendingUnit = PendingAT4TargetUnit.Get();
        const FVector2D Target2D = (PendingUnit && PendingUnit->IsAlive()) ? PendingUnit->GetGroundPosition() : PendingAT4Target;
        const double Dist = FVector2D::Distance(GroundPosition, Target2D);
        if (Dist >= RiverfrontAT4MinRange && Dist <= RiverfrontAT4MaxRange - 0.5)
        {
            bPendingAT4Order = false;
            PendingAT4TargetUnit.Reset();
            StopMoving();
            BeginAT4Windup(Target2D, PendingUnit, Now);
        }
        else if (!IsMoving())
        {
            bPendingAT4Order = false;
            PendingAT4TargetUnit.Reset();
            if (Dist >= RiverfrontAT4MinRange && Dist <= RiverfrontAT4MaxRange)
            {
                BeginAT4Windup(Target2D, PendingUnit, Now);
            }
        }
    }

    if (AT4ShooterIndex == INDEX_NONE)
    {
        return false;
    }

    if (!Soldiers.IsValidIndex(AT4ShooterIndex) || Soldiers[AT4ShooterIndex].IsDown())
    {
        if (!bAT4Fired)
        {
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AT4_ABORTED squad=%s carrier=%d"), *Callsign, AT4ShooterIndex);
        }
        AT4ShooterIndex = INDEX_NONE;
        bAT4Fired = false;
        AT4TargetUnit.Reset();
        return false;
    }

    // Keep tracking moving target during shoulder windup
    if (!bAT4Fired && AT4TargetUnit.IsValid() && AT4TargetUnit->IsAlive())
    {
        AT4TargetWorld = AT4TargetUnit->GetGroundPosition();
    }

    if (!bAT4Fired && Now >= AT4FireAt)
    {
        bAT4Fired = true;
        AT4Count = FMath::Max(0, AT4Count - 1);
        RecordShot(Now);
        LastAT4BackblastAt = Now;
        AlertUntil = FMath::Max(AlertUntil, Now + 8.5);

        const FRiverfrontSoldierVisual& Carrier = Soldiers[AT4ShooterIndex];
        ARiverfrontUnit* LiveTarget = AT4TargetUnit.Get();
        if (LiveTarget && LiveTarget->IsAlive())
        {
            OutTargetPos = LiveTarget->CombatAimPoint();
            OutTargetUnit = LiveTarget;
        }
        else
        {
            const double GroundZ = Environment ? Environment->SurfaceZ(AT4TargetWorld) * Centimeters : 0.0;
            OutTargetPos = FVector(AT4TargetWorld.X * Centimeters, AT4TargetWorld.Y * Centimeters, AT4HouseZ.Get(GroundZ + 85.0));
        }

        if (Carrier.AT4TubeProp)
        {
            const FTransform TubeWorld = Carrier.AT4TubeProp->GetComponentTransform();
            OutMuzzlePos = TubeWorld.TransformPosition(FVector(52.0, 0.0, 0.0));
            OutVenturiPos = TubeWorld.TransformPosition(FVector(-51.0, 0.0, 0.0));
        }
        else
        {
            const FVector BaseLoc = Carrier.Root ? Carrier.Root->GetComponentLocation() : GetActorLocation();
            const FVector AimDir = (OutTargetPos - (BaseLoc + FVector(0.0, 0.0, 140.0))).GetSafeNormal();
            OutMuzzlePos = BaseLoc + FVector(0.0, 0.0, 140.0) + AimDir * 55.0;
            OutVenturiPos = BaseLoc + FVector(0.0, 0.0, 140.0) - AimDir * 52.0;
        }
        OutShooterIndex = AT4ShooterIndex;
        return true;
    }

    if (bAT4Fired && Now > AT4FollowThroughEnd)
    {
        AT4ShooterIndex = INDEX_NONE;
        bAT4Fired = false;
        AT4TargetUnit.Reset();
    }
    return false;
}

bool ARiverfrontUnit::PopAT4TubeDrop(double Now, FTransform& OutDropTransform, FVector& OutTossVel)
{
    if (!bAT4Fired || bAT4TubeDropped || AT4ShooterIndex == INDEX_NONE || !Soldiers.IsValidIndex(AT4ShooterIndex))
    {
        return false;
    }
    // Release the expended single-use tube right after the ~0.30 s recoil kick as the shooter drops it to the side
    const double DropAt = AT4FireAt + 0.34;
    if (Now < DropAt)
    {
        return false;
    }
    bAT4TubeDropped = true;
    const FRiverfrontSoldierVisual& Carrier = Soldiers[AT4ShooterIndex];
    if (Carrier.AT4TubeProp)
    {
        OutDropTransform = Carrier.AT4TubeProp->GetComponentTransform();
        Carrier.AT4TubeProp->SetVisibility(false, true);
    }
    else
    {
        const FVector Base = Carrier.Root ? Carrier.Root->GetComponentLocation() : GetActorLocation();
        OutDropTransform = FTransform(GetActorRotation(), Base + FVector(0.0, 0.0, 120.0));
    }
    const FVector TubeFwd = OutDropTransform.GetRotation().RotateVector(FVector(1.0, 0.0, 0.0));
    const FVector TubeRight = OutDropTransform.GetRotation().RotateVector(FVector(0.0, 1.0, 0.0));
    // Toss gently outward to the shooter's right-rear so it tumbles cleanly onto the grass beside/behind him
    OutTossVel = TubeRight * 115.0 - TubeFwd * 38.0 + FVector(0.0, 0.0, 48.0);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AT4_TUBE_DROP squad=%s carrier=%d pos=(%.0f,%.0f,%.0f)"),
        *Callsign, AT4ShooterIndex,
        OutDropTransform.GetLocation().X, OutDropTransform.GetLocation().Y, OutDropTransform.GetLocation().Z);
    return true;
}

void ARiverfrontUnit::ApplySuppression(double Now, double Duration)
{
    if (!IsAlive() || !IsInfantry())
    {
        return;
    }
    const bool bWasSuppressed = IsSuppressed(Now);
    const double EffDuration = IsChargingPosition() ? (Duration * 0.75) : Duration;
    if (!bWasSuppressed)
    {
        SuppressionStartedAt = Now;
    }
    SuppressionPressure = FMath::Max(SuppressionPressure, 0.40f);
    SuppressedUntil = FMath::Max(SuppressedUntil, Now + EffDuration);
    Combat.NextVolley = FMath::Max(Combat.NextVolley, Now + FMath::Min(EffDuration, 2.2));
    AlertUntil = FMath::Max(AlertUntil, Now + EffDuration + 2.0);
}

void ARiverfrontUnit::ApplyHeavySuppression(double Now, double Duration)
{
    if (!IsAlive() || !IsInfantry())
    {
        return;
    }
    const bool bWasSuppressed = IsSuppressed(Now);
    const double EffDuration = IsChargingPosition() ? (Duration * 0.75) : Duration;
    if (!bWasSuppressed)
    {
        SuppressionStartedAt = Now;
    }
    SuppressionPressure = 1.0f;
    PinnedUntil = FMath::Max(PinnedUntil, Now + EffDuration);
    SuppressedUntil = FMath::Max(SuppressedUntil, Now + EffDuration + (IsChargingPosition() ? 0.5 : 1.0));
    Combat.NextVolley = FMath::Max(Combat.NextVolley, Now + FMath::Min(EffDuration, 1.9));
    AlertUntil = FMath::Max(AlertUntil, Now + EffDuration + 2.4);
}

void ARiverfrontUnit::AddSuppressionPressure(double Now, float Amount, double HoldDuration, double DecayDelay)
{
    if (!IsAlive() || !IsInfantry() || Amount <= 0.0f)
    {
        return;
    }
    if (Now >= ReturnUntil)
    {
        ReactAt = Now + (IsMoving() ? 2.5 : 0.8) + (Now < SuccessionUntil ? 1 : 0);
    }
    ReturnUntil = Now + 10;
    if (Discipline != ERiverfrontDiscipline::Free) Discipline = ERiverfrontDiscipline::Return;
    PressureDecayAt = FMath::Max(PressureDecayAt, Now + DecayDelay);
    const float EffAmount = IsChargingPosition() ? (Amount * 0.75f) : Amount;
    const double EffDuration = IsChargingPosition() ? (HoldDuration * 0.75) : HoldDuration;
    SuppressionPressure = FMath::Clamp(SuppressionPressure + EffAmount, 0.0f, 1.0f);
    if (SuppressionPressure >= 0.8f)
    {
        ApplyHeavySuppression(Now, EffDuration);
    }
    else if (SuppressionPressure >= 0.4f)
    {
        ApplySuppression(Now, EffDuration);
    }
}

bool ARiverfrontUnit::CanSuppressiveFireNow(double Now) const
{
    if (!IsAlive() || !IsInfantry() || bEmbarked || IsSuppressingFire(Now) || IsSuppressReloading(Now) || Now < SuppressCooldownUntil)
    {
        return false;
    }
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        if (!Soldiers[i].IsDown() && !(bRenderingAid && i == AidMedicIndex))
        {
            return true;
        }
    }
    return false;
}

void ARiverfrontUnit::RefreshSuppression(const ARiverfrontUnit& Target, const FRiverfrontIntelContact& Intel, double Now)
{
    if (!IsSuppressingFire(Now) || SuppressContact.Get() != &Target || !Intel.CanSuppress(Now)
        || Intel.LastSeenAt <= SuppressPattern.ReportAt || IsFlankSplitActive()) return;
    if (Intel.State == ERiverfrontContact::Spotted)
    {
        if (bAutoReportFire && CanDirectFire(Target))
        {
            CancelSuppressiveFire();
            SuppressReloadUntil = Now;
        }
        else
        {
            SuppressPattern = {};
            SuppressTargetGround = Intel.LastKnownPos;
        }
        return;
    }
    const FVector2D Delta = Intel.LastKnownPos - GroundPosition;
    if (Delta.Size() > RiverfrontSuppressMaxRange) return;
    SuppressTargetGround = Intel.LastKnownPos;
    SuppressTargetUnit.Reset();
    SuppressPattern.ReportAt = Intel.LastSeenAt;
    SuppressPattern.bMoving = Intel.bMoving;
    const FVector2D Across = FVector2D(-Delta.Y, Delta.X).GetSafeNormal();
    const FVector2D Edge = Environment->SuppressionAxis(SuppressTargetGround, Across);
    SuppressPattern.Axis = !Intel.ObservedDirection.IsNearlyZero() ? Intel.ObservedDirection :
        !Edge.IsNearlyZero() ? Edge : Across;
    SuppressPattern.Depth = !Edge.IsNearlyZero() ? 0.45 : Intel.bMoving ? 0.68 : 0.82;
    // Outside rifle range, finish the current volley before choosing whether to close or hold.
    if (bAutoReportFire && (!IsOpforInfantry() || Delta.Size() <= Combat.Range))
        SetReportFireEnd(Intel.LastSeenAt + 10, &Target, true);
}

bool ARiverfrontUnit::OrderSuppressiveFire(FVector2D TargetGround, ARiverfrontUnit* TargetUnit, double Now, FString& OutReason, bool bAreaReport, TOptional<double> HouseZ)
{
    if (!IsAlive() || !IsInfantry() || bEmbarked)
    {
        OutReason = TEXT("Only active infantry squads can lay down suppressive fire");
        return false;
    }
    if (IsSuppressingFire(Now))
    {
        OutReason = FString::Printf(TEXT("%s is already laying down suppressive fire"), *Callsign);
        return false;
    }
    if (IsSuppressReloading(Now))
    {
        OutReason = FString::Printf(TEXT("%s reloading after suppressive volley (%.1fs)"), *Callsign, SuppressReloadUntil - Now);
        return false;
    }
    if (Now < SuppressCooldownUntil)
    {
        OutReason = FString::Printf(TEXT("Suppressive fire cooldown: %.1fs"), SuppressCooldownUntil - Now);
        return false;
    }
    const double DistM = FVector2D::Distance(GroundPosition, TargetGround);
    if (DistM > RiverfrontSuppressMaxRange)
    {
        OutReason = FString::Printf(TEXT("Out of suppressive fire range (%.0fm > %.0fm max)"), DistM * RiverfrontTacticalMetresPerUnit, RiverfrontSuppressMaxRange * RiverfrontTacticalMetresPerUnit);
        return false;
    }
    // Orders against a wall aim at its near surface instead of requiring sight through the room.
    if (!bAreaReport && Environment && !TargetUnit && Environment->HouseAt(TargetGround))
    {
        const FVector Start(GroundPosition,Environment->SurfaceZ(GroundPosition)+1.5);
        const FVector End(TargetGround,HouseZ.IsSet() ? HouseZ.GetValue()/100. : Environment->SurfaceZ(TargetGround)+1.5);
        const FVector Wall = Environment->HouseImpact(Start*100,End*100)/100;
        if (Environment->HouseAt(FVector2D(Wall)) == Environment->HouseAt(TargetGround))
            TargetGround = FVector2D(Wall) + (GroundPosition-FVector2D(Wall)).GetSafeNormal()*.3;
    }
    if (!bAreaReport && Environment && !Environment->HasClearShot(GroundPosition, TargetGround))
    {
        OutReason = TEXT("Solid building/obstacle blocks suppressive fire lane");
        return false;
    }

    StopMoving();
    if (!IsPreparingSmokeGrenade())
    {
        CancelHandGrenadeOrder();
    }
    CancelAT4Order();
    AttackTarget = (TargetUnit && TargetUnit->IsAlive() && IsOpponent(*TargetUnit)) ? TargetUnit : nullptr;
    bAttackRouteBlocked = false;
    bSuppressingFire = true;
    SuppressHouseZ = TargetUnit && TargetUnit->IsGarrisoned() ? TOptional<double>(TargetUnit->CombatAimPoint().Z) : HouseZ;
    SuppressTargetGround = TargetGround;
    SuppressTargetUnit = AttackTarget;
    SuppressPattern = {};
    bAutoReportFire = false;
    SuppressContact = TargetUnit;
    SuppressUntil = Now + RiverfrontSuppressDuration;
    SuppressReloadUntil = SuppressUntil + RiverfrontSuppressReloadPause;
    SuppressCooldownUntil = Now + RiverfrontSuppressCooldown;
    SuppressNextTickAt = Now;
    AlertUntil = FMath::Max(AlertUntil, SuppressReloadUntil + 1.5);
    const FVector2D Heading = TargetGround - GroundPosition;
    if (!Heading.IsNearlyZero())
    {
        AimYaw = FVector(Heading.X, Heading.Y, 0.0).Rotation().Yaw;
    }
    ++OrderRevision;
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SUPPRESS_START squad=%s target=(%.1f,%.1f) dist=%.1fm dur=%.1fs"),
        *Callsign, TargetGround.X, TargetGround.Y, DistM, RiverfrontSuppressDuration);
    return true;
}

void ARiverfrontUnit::CancelSuppressiveFire()
{
    SuppressHouseZ.Reset();
    if (bSuppressingFire)
    {
        bSuppressingFire = false;
        SuppressTargetUnit.Reset();
        SuppressContact.Reset();
        SuppressUntil = -10.0;
        SuppressNextTickAt = -10.0;
        // Preserve SuppressCooldownUntil so cancelling does not reset the ability cooldown
    }
}

void ARiverfrontUnit::StopSuppressionOnWipe(double Now)
{
    CancelSuppressiveFire();
    SuppressReloadUntil = Now;
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SUPPRESS_WIPE squad=%s"), *Callsign);
}

bool ARiverfrontUnit::AdvanceSuppressiveFire(double Now, FVector2D& OutTargetGround, ARiverfrontUnit*& OutTargetUnit)
{
    OutTargetGround = FVector2D::ZeroVector;
    OutTargetUnit = nullptr;
    if (!bSuppressingFire)
    {
        return false;
    }
    if (SuppressContactLost())
    {
        StopSuppressionOnWipe(Now);
        return false;
    }
    if (!IsAlive() || !IsInfantry() || bEmbarked || IsMoving())
    {
        CancelSuppressiveFire();
        return false;
    }
    if (Now >= SuppressUntil)
    {
        bSuppressingFire = false;
        SuppressTargetUnit.Reset();
        // Only soldiers who fired in the final burst top off during the existing lull.
        for (FRiverfrontSoldierVisual& S : Soldiers)
        {
            if (!S.IsDown() && S.RoundsFired > 0 && S.LastShotAt >= SuppressUntil - 3.0
                && S.ReloadEnd < Now && SuppressReloadUntil - Now > 1.0)
            {
                S.ReloadStart = Now;
                S.ReloadEnd = SuppressReloadUntil;
                S.RoundsFired = 0;
            }
        }
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SUPPRESS_RELOAD squad=%s reload_dur=%.1fs"),
            *Callsign, RiverfrontSuppressReloadPause);
        return false;
    }
    if (ARiverfrontUnit* Tracked = SuppressTargetUnit.Get())
    {
        if (Tracked->IsAlive() && !Tracked->IsEmbarked())
        {
            const double TrackDist = FVector2D::Distance(GroundPosition, Tracked->GetGroundPosition());
            if (TrackDist <= RiverfrontSuppressMaxRange)
            {
                SuppressTargetGround = Tracked->GetGroundPosition();
            }
        }
        else
        {
            SuppressTargetUnit.Reset();
        }
    }
    AlertUntil = FMath::Max(AlertUntil, Now + 3.0);
    const FVector2D Heading = SuppressTargetGround - GroundPosition;
    if (!Heading.IsNearlyZero())
    {
        AimYaw = FVector(Heading.X, Heading.Y, 0.0).Rotation().Yaw;
    }

    if (bAutoReportFire)
    {
        // Share the aimed-fire clock across loss and reacquisition.
        if (Now < Combat.NextVolley || IsPinned(Now)) return false;
        Combat.NextVolley = Now + InfantryVolleyInterval(Now, false);
    }
    else
    {
        if (Now < SuppressNextTickAt) return false;
        SuppressNextTickAt = Now + RiverfrontSuppressTickInterval + FMath::FRandRange(-0.07f, 0.08f);
    }
    OutTargetGround = SuppressTargetGround;
    OutTargetUnit = SuppressTargetUnit.Get();
    return true;
}

double ARiverfrontUnit::NearestLivingSoldierDistanceM(FVector2D Point) const
{
    double BestDist = FVector2D::Distance(GroundPosition, Point);
    if (IsBounding() || IsFlankSplitActive())
    {
        BestDist = FMath::Min(BestDist, FVector2D::Distance(TeamAnchors[0], Point));
        BestDist = FMath::Min(BestDist, FVector2D::Distance(TeamAnchors[1], Point));
    }
    for (const FRiverfrontSoldierVisual& Soldier : Soldiers)
    {
        if (!Soldier.IsKilled() && Soldier.Root)
        {
            const FVector Loc = Soldier.Root->GetComponentLocation();
            const double D = FVector2D::Distance(FVector2D(Loc.X / Centimeters, Loc.Y / Centimeters), Point);
            BestDist = FMath::Min(BestDist, D);
        }
    }
    return BestDist;
}
