#include "RiverfrontSquad.h"

#include "Components/SceneComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontUnit.h"

namespace
{
constexpr double Cm = 100.0;
const FVector StowedPack(-22.0, 0.0, 33.0);

struct FWeaponArt
{
    const TCHAR* Mesh;
    const TCHAR* Name;
    FVector Muzzle;
    FVector SupportGrip;
};

const FWeaponArt WeaponArt[] = {
    {TEXT("M4A1"), TEXT("M4A1"), {39.4, 0, 0.2}, {10.5, -3.0, -3.0}},
    {TEXT("M249_Art"), TEXT("M249 SAW"), {53.2, 0, 0.9}, {11.5, -4.3, -5.4}},
    {TEXT("M16A1_M203_Art"), TEXT("M16A1 + M203"), {49.0, 0, 1.1}, {11.0, -3.8, -8.6}},
    {TEXT("OPFOR_AK47"), TEXT("AK-47"), {45.4, 0, 0}, {15.0, -2.0, -4.0}},
    {TEXT("OPFOR_PKM"), TEXT("PKM"), {66.3, 0, 0}, {14.5, -2.0, -6.2}},
    {TEXT("OPFOR_SVD"), TEXT("SVD Dragunov"), {72.8, 0, 0}, {16.0, -2.0, -4.5}},
    {TEXT("OPFOR_RPG"), TEXT("RPG"), {67.4, 0, 0}, {4.6, -1.3, -6.2}},
};
}

TConstArrayView<FRiverfrontSoldierSpec> ARiverfrontUnit::GetSoldierRoster() const
{
    if (IsMortar())
    {
        return MakeArrayView(RiverfrontMortarRoster);
    }
    return IsOpforInfantry() ? MakeArrayView(RiverfrontOpforRoster) : MakeArrayView(RiverfrontSquadRoster);
}

const FRiverfrontSoldierSpec& ARiverfrontUnit::GetSoldierSpec(int32 Index) const
{
    return GetSoldierRoster()[Index];
}

int32 ARiverfrontUnit::GetTeamLeader(ERiverfrontTeam Team) const
{
    if (IsOpforInfantry())
    {
        return Team == ERiverfrontTeam::Alpha ? 0 : 2;
    }
    return Team == ERiverfrontTeam::Alpha ? RiverfrontAlphaLeader : RiverfrontBravoLeader;
}

void ARiverfrontUnit::BuildSoldier(const FRiverfrontSoldierSpec& Spec, int32 Index)
{
    FRiverfrontSoldierVisual& Soldier = Soldiers.AddDefaulted_GetRef();
    Soldier.Placement = {Spec.X, Spec.Y};
    if (Spec.IdlePose == ERiverfrontIdlePose::Wander)
    {
        Soldier.WanderRandom.Initialize(static_cast<int32>(HashCombineFast(GetTypeHash(Callsign), GetTypeHash(Index))));
    }
    Soldier.Phase = Index * 2.39996 + (GetTypeHash(Callsign) % 101) * 0.061;
    Soldier.Root = Pivot(GetRootComponent(), {Spec.X, Spec.Y, 0});
    Soldier.Hips = Pivot(Soldier.Root, {0, 0, 0.92});
    Soldier.Torso = Pivot(Soldier.Hips, FVector::ZeroVector);
    Soldier.Head = Pivot(Soldier.Torso, IsOpforInfantry() ? FVector(-.066, 0, .507) : FVector(.018, 0, .57));
    Soldier.Pack = Pivot(Soldier.Torso, StowedPack / Cm);
    Soldier.Weapon = Pivot(Soldier.Torso, {0.275, 0.135, 0.33});

    for (int32 Limb = 0; Limb < 2; ++Limb)
    {
        const double Lateral = Limb == 0 ? -1.0 : 1.0;
        Soldier.Arms[Limb] = Pivot(Soldier.Torso, {0.03, Lateral * 0.215, 0.40});
        Soldier.Forearms[Limb] = Pivot(Soldier.Torso, FVector::ZeroVector);
        Soldier.Thighs[Limb] = Pivot(Soldier.Hips, {0, Lateral * 0.108, 0});
        Soldier.Shins[Limb] = Pivot(Soldier.Thighs[Limb], {0, 0, -0.43});
    }

    if (Side == ERiverfrontSide::Allied)
    {
        BuildUSInfantryVisual(Soldier, Index);
    }
    else if (IsOpforInfantry())
    {
        BuildSkinnedInfantryVisual(Soldier, Environment->GetOpforInfantryBody(Index), true);
    }
    else
    {
        UMaterialInterface* Uniform = Environment->GetSurface("InfantryOpfor");
        auto Clothing = [this, Uniform](FName Name, USceneComponent* Joint)
        {
            MeshPart(Environment->GetInfantryMesh(Name), Uniform, FTransform::Identity, Joint);
        };
        Clothing("Torso", Soldier.Torso);
        Clothing("Pack", Soldier.Pack);
        Clothing("Head", Soldier.Head);
        Clothing("Pelvis", Soldier.Hips);
        for (int32 Limb = 0; Limb < 2; ++Limb)
        {
            Clothing("Sleeve", Soldier.Arms[Limb]);
            Clothing("Forearm", Soldier.Forearms[Limb]);
            Clothing("Thigh", Soldier.Thighs[Limb]);
            Clothing("Shin", Soldier.Shins[Limb]);
        }
        const FName TeamPatch = Spec.Team == ERiverfrontTeam::Alpha ? FName("Sand") : FName("Steel");
        Part(ERiverShape::Box, TeamPatch, {0, -0.068, -0.075}, {0.066, 0.012, 0.059}, FRotator::ZeroRotator, Soldier.Arms[0]);
    }

    if (IsMortar())
    {
        return;
    }
    const FWeaponArt& Art = WeaponArt[static_cast<int32>(Spec.Weapon)];
    Soldier.MuzzleOffset = Art.Muzzle;
    Soldier.SupportGrip = Art.SupportGrip;
    if (Spec.Weapon == ERiverfrontSquadWeapon::M4A1)
    {
        const int32 Variant = Side == ERiverfrontSide::Allied ? Index % UE_ARRAY_COUNT(RiverfrontCarbines) : RiverfrontIronCarbine;
        const FRiverfrontCarbineArt& Carbine = RiverfrontCarbines[Variant];
        Soldier.SupportGrip = Carbine.bForegrip ? FVector(12.3, -2.0, -6.6) : Soldier.SupportGrip;
        MeshPart(Environment->GetInfantryMesh(Carbine.Mesh), nullptr, FTransform::Identity, Soldier.Weapon);
    }
    else
    {
        MeshPart(Environment->GetInfantryMesh(Art.Mesh), nullptr, FTransform::Identity, Soldier.Weapon);
    }
    if (Spec.Weapon == ERiverfrontSquadWeapon::RPG)
    {
        Soldier.PrimaryGrip = FVector(19.4, 0, -6.5);
        MeshPart(Environment->GetInfantryMesh("OPFOR_RPGPack"), nullptr,
            FTransform(FVector(4.0, 0, 2.0)), Soldier.Pack);
    }
    if (!IsOpforInfantry() && (Spec.Role == ERiverfrontSquadRole::SquadLeader || Spec.Role == ERiverfrontSquadRole::TeamLeader))
    {
        if (Side == ERiverfrontSide::Allied)
        {
            Part(ERiverShape::Cylinder, "Dark", {-0.05, 0.075, 0.22}, {0.006, 0.006, 0.28}, FRotator(-8, 0, 0), Soldier.Pack);
        }
        else
        {
            Part(ERiverShape::Box, "Dark", {-0.07, 0.10, 0.26}, {0.038, 0.035, 0.32}, FRotator(-10, 0, 0), Soldier.Pack);
        }
    }
}

void ARiverfrontUnit::BuildUSInfantryVisual(FRiverfrontSoldierVisual& Soldier, int32 Index)
{
    static const FName UniformRanks[] = {"SSG", "SGT", "PFC", "SPC", "SPC", "PFC", "SGT", "PFC", "SPC", "SPC", "PFC"};
    static_assert(UE_ARRAY_COUNT(UniformRanks) == RiverfrontSquadSize);
    MeshPart(Environment->GetUSInfantryHead(Index), nullptr, FTransform::Identity, Soldier.Head);
    UPoseableMeshComponent* Body = BuildSkinnedInfantryVisual(Soldier, Environment->GetUSInfantryBody(), false);
    Body->SetMaterialByName(TEXT("Uniform"), Environment->GetSurface(UniformRanks[Index]));
}

UPoseableMeshComponent* ARiverfrontUnit::BuildSkinnedInfantryVisual(FRiverfrontSoldierVisual& Soldier,
    USkeletalMesh* Mesh, bool bOpfor)
{
    UPoseableMeshComponent* Body = NewObject<UPoseableMeshComponent>(this);
    Body->SetupAttachment(Soldier.Root);
    Body->SetSkinnedAssetAndUpdate(Mesh);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    AddInstanceComponent(Body);
    Body->RegisterComponent();
    Body->AddTickPrerequisiteActor(this);
    Soldier.SkinnedBody = Body;

    // The skin's joints are siblings under the rig root. Copy each animated pivot into
    // that space once per frame, then refresh the skinned mesh once per soldier.
    const FName RigName = Body->GetParentBone(TEXT("Pelvis"));
    const int32 Rig = Body->GetBoneIndex(RigName);
    check(Rig != INDEX_NONE && Body->GetParentBone(RigName).IsNone());
    Soldier.BodyRigRoot = Body->GetBoneTransform(Rig, FTransform::Identity);
    auto Bind = [&](FName Name, USceneComponent* Pivot)
    {
        const int32 Bone = Body->GetBoneIndex(Name);
        checkf(Bone != INDEX_NONE && Body->GetParentBone(Name) == RigName, TEXT("Invalid infantry bone %s"), *Name.ToString());
        Soldier.BodyJoints.Add({Pivot, Bone, Body->GetBoneTransform(Bone, FTransform::Identity).GetRotation()});
    };
    Bind("Pelvis", Soldier.Hips);
    Bind("Torso", Soldier.Torso);
    if (bOpfor)
    {
        Bind("Head", Soldier.Head);
    }
    else
    {
        Bind("Ruck", Soldier.Pack);
    }
    Bind("ArmL", Soldier.Arms[0]);
    Bind("ForeL", Soldier.Forearms[0]);
    Bind("ThighL", Soldier.Thighs[0]);
    Bind("ShinL", Soldier.Shins[0]);
    Bind("ArmR", Soldier.Arms[1]);
    Bind("ForeR", Soldier.Forearms[1]);
    Bind("ThighR", Soldier.Thighs[1]);
    Bind("ShinR", Soldier.Shins[1]);
    return Body;
}

FVector ARiverfrontUnit::SoldierDisplayPosition(int32 SoldierIndex) const
{
    const FRiverfrontSoldierVisual& Soldier = Soldiers[SoldierIndex];
    return Soldier.Torso->GetComponentTransform().TransformPosition(FVector(3, 0, 29));
}

const TCHAR* ARiverfrontUnit::SoldierWeaponName(int32 SoldierIndex) const
{
    const ERiverfrontSquadWeapon Weapon = GetSoldierSpec(SoldierIndex).Weapon;
    if (Weapon == ERiverfrontSquadWeapon::M4A1 && Side == ERiverfrontSide::Allied)
    {
        return RiverfrontCarbines[SoldierIndex % UE_ARRAY_COUNT(RiverfrontCarbines)].Label;
    }
    return WeaponArt[static_cast<int32>(Weapon)].Name;
}

void ARiverfrontUnit::PoseSoldierArm(FRiverfrontSoldierVisual& Soldier, int32 Limb, const FRotator& RestPose, double GripBlend, double Prone)
{
    const FVector Down(0.0, 0.0, -1.0);
    constexpr double Length = 25.5;
    USceneComponent& Upper = *Soldier.Arms[Limb];
    USceneComponent& Forearm = *Soldier.Forearms[Limb];
    const FVector Shoulder = Upper.GetRelativeLocation();
    const FQuat Rest = RestPose.Quaternion();
    const FVector RestElbow = Shoulder + Rest.RotateVector(Down * Length);
    const FQuat RestForearm = Rest * FRotator(38, 0, 0).Quaternion();
    const FVector HandAnchor = Limb == 0 ? Soldier.SupportGrip : Soldier.PrimaryGrip;
    const FVector Grip = Soldier.Weapon->GetRelativeTransform().TransformPosition(HandAnchor);
    const FVector Direction = (Grip - Shoulder).GetSafeNormal();
    const double HalfReach = FMath::Clamp(FVector::Distance(Grip, Shoulder) * 0.5, 1.0, Length - 0.15);
    const double BendSide = Limb == 0 ? -1.0 : 1.0;
    const FVector StandingBend(-0.32, BendSide * 0.64, -1.0);
    const FVector FloorBend = Soldier.Torso->GetRelativeRotation().UnrotateVector(FVector(0, BendSide * 0.64, -1.0));
    const FVector Bend = FMath::Lerp(StandingBend, FloorBend, Prone);
    const FVector CrossArm = (Bend - Direction * FVector::DotProduct(Bend, Direction)).GetSafeNormal();
    const FVector Elbow = Shoulder + Direction * HalfReach + CrossArm * FMath::Sqrt(Length * Length - HalfReach * HalfReach);
    const FQuat AimedUpper = FQuat::FindBetweenNormals(Down, (Elbow - Shoulder).GetSafeNormal());
    const FQuat AimedForearm = FQuat::FindBetweenNormals(Down, (Shoulder + Direction * (2.0 * HalfReach) - Elbow).GetSafeNormal());
    Upper.SetRelativeRotation(FQuat::Slerp(Rest, AimedUpper, GripBlend));
    Forearm.SetRelativeLocation(FMath::Lerp(RestElbow, Elbow, GripBlend));
    Forearm.SetRelativeRotation(FQuat::Slerp(RestForearm, AimedForearm, GripBlend));
}

void ARiverfrontUnit::AnimateSquad(double Now, float DeltaSeconds, bool bMoving)
{
    const bool bAlert = !IsMortar() && (Now < AlertUntil || (AttackTarget && !IsAttackRouteBlocked()));
    if (bMoving || bAlert)
    {
        IdleSince = Now;
    }
    const double IdleAge = Now - IdleSince;
    const FQuat Rotation = GetActorQuat();
    const double Facing = FRotator::NormalizeAxis(AimYaw - GetActorRotation().Yaw);
    const FVector Aim = FRotator(0, AimYaw, 0).Vector();
    const double BaseHeight = GetActorLocation().Z / Cm;

    for (int32 Index = 0; Index < Soldiers.Num(); ++Index)
    {
        if (IsMortarSplit() && Index >= 3)
        {
            continue;
        }
        FRiverfrontSoldierVisual& Soldier = Soldiers[Index];
        const FRiverfrontSoldierSpec& Spec = GetSoldierSpec(Index);
        const bool bWanders = Spec.IdlePose == ERiverfrontIdlePose::Wander;
        const bool bKneels = Spec.IdlePose == ERiverfrontIdlePose::Kneel;
        const double Phase = Soldier.Phase;
        const double IdleTarget = !bMoving && !bAlert ? 1.0 : 0.0;
        Soldier.IdleBlend = FMath::FInterpConstantTo(Soldier.IdleBlend, IdleTarget, DeltaSeconds, IdleTarget > 0.0 ? 1.1 : 4.5);
        const double Idle = Soldier.IdleBlend;
        const double RestTarget = Spec.IdlePose == ERiverfrontIdlePose::Rest && IdleTarget > 0.0
            ? FMath::SmoothStep(2.0, 4.3, IdleAge + (Index % 3) * 0.28) : 0.0;
        Soldier.RestBlend = FMath::FInterpConstantTo(Soldier.RestBlend, RestTarget, DeltaSeconds, 2.5);
        const double Rest = Soldier.RestBlend;
        const double Pack = Spec.IdlePose == ERiverfrontIdlePose::Pack
            ? Idle * FMath::SmoothStep(0.8, 2.8, IdleAge + (Index % 4) * 0.27) : 0.0;
        const double Drift = Now * 0.68 + Phase;
        const double Stride = FMath::Sin(Now * 16.8 + Phase);
        const double Gait = bMoving ? 1.0 : 0.0;
        const double ShotAge = Now - Soldier.LastShotAt;
        const double Kick = FMath::Square(FMath::Max(0.0, 1.0 - ShotAge / 0.19));
        const double Raise = FMath::Max(0.0, 1.0 - (Now - Soldier.LastGrenadeAt) / 0.42);

        FVector2D Goal(Spec.X + 0.17 * Stride * Gait, Spec.Y * (bMoving ? 0.74 : 1.0));
        auto InWorld = [&](FVector2D Offset)
        {
            const FVector Horizontal = Rotation.RotateVector(FVector(Offset.X, Offset.Y, 0));
            return GroundPosition + FVector2D(Horizontal.X, Horizontal.Y);
        };
        const bool bIdleWalk = bWanders && !bMoving && !bAlert;
        double IdleYaw = Idle * FMath::Sin(Drift) * 9.0;
        if (bIdleWalk)
        {
            // Each wanderer makes independent decisions and starts from a pause.
            // Choose a destination within the soldier's own part of the formation.
            auto Pause = [&]()
            {
                Soldier.bWanderWalking = false;
                Soldier.WanderNextDecision = Now + Soldier.WanderRandom.FRandRange(0.70f, 2.65f);
            };
            if (Soldier.WanderNextDecision == 0.0)
            {
                Pause();
            }
            if (!Soldier.bWanderWalking && Now >= Soldier.WanderNextDecision)
            {
                const double Angle = Soldier.WanderRandom.FRandRange(-UE_PI, UE_PI);
                const double Radius = Soldier.WanderRandom.FRandRange(0.35f, 0.9f);
                Soldier.WanderDestination = Goal + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
                const FVector2D ToDestination = Soldier.WanderDestination - Soldier.Placement;
                const FVector2D Midpoint = Soldier.Placement + ToDestination * 0.5;
                if (ToDestination.SizeSquared() > FMath::Square(0.32)
                    && Environment->CanMoveTo(InWorld(Midpoint), 0.19f)
                    && Environment->CanMoveTo(InWorld(Soldier.WanderDestination), 0.19f))
                {
                    Soldier.WanderSpeed = Soldier.WanderRandom.FRandRange(0.43f, 0.68f);
                    Soldier.bWanderWalking = true;
                }
                else
                {
                    Pause();
                }
            }

            Goal = Soldier.Placement;
            IdleYaw = Soldier.Root->GetRelativeRotation().Yaw;
            if (Soldier.bWanderWalking)
            {
                const FVector2D ToDestination = Soldier.WanderDestination - Soldier.Placement;
                const double Remaining = ToDestination.Size();
                if (Remaining < 0.025)
                {
                    Pause();
                }
                else
                {
                    const double Heading = FMath::RadiansToDegrees(FMath::Atan2(ToDestination.Y, ToDestination.X));
                    const double Turn = FMath::Abs(FMath::FindDeltaAngleDegrees(IdleYaw, Heading));
                    IdleYaw = Heading;
                    const double Pace = Soldier.WanderSpeed * FMath::SmoothStep(0.0, 0.32, Remaining);
                    if (Turn < 28.0)
                    {
                        const double Step = FMath::Min(Remaining, FMath::Max(0.12, Pace) * DeltaSeconds);
                        const FVector2D Next = Soldier.Placement + ToDestination * (Step / Remaining);
                        if (Environment->CanMoveTo(InWorld(Next), 0.19f))
                        {
                            Goal = Next;
                        }
                        else
                        {
                            Pause();
                        }
                    }
                }
            }
        }
        else
        {
            Soldier.WanderNextDecision = 0.0;
            Soldier.bWanderWalking = false;
        }

        ERiverfrontShelter Shelter = ERiverfrontShelter::Open;
        if (!bMoving && bAlert)
        {
            const FRiverfrontShelterSpot Spot = Environment->FindInfantryShelter(InWorld(Goal), {Aim.X, Aim.Y});
            Shelter = Spot.Kind;
            const FVector2D Shift = Spot.Position - GroundPosition;
            const FVector Local = Rotation.UnrotateVector(FVector(Shift.X, Shift.Y, 0));
            Goal = {Local.X, Local.Y};
        }
        const double BlendSpeed = bMoving ? 6.0 : 2.7 + (Index % 4) * 0.38;
        const bool bSeekShelter = !bMoving && bAlert;
        Soldier.ProneBlend = FMath::FInterpConstantTo(Soldier.ProneBlend,
            bSeekShelter && Shelter == ERiverfrontShelter::Open ? 1.0 : 0.0, DeltaSeconds, BlendSpeed);
        Soldier.CoverBlend = FMath::FInterpConstantTo(Soldier.CoverBlend,
            bSeekShelter && Shelter == ERiverfrontShelter::Cover ? 1.0 : 0.0, DeltaSeconds, BlendSpeed);
        Soldier.ConcealmentBlend = FMath::FInterpConstantTo(Soldier.ConcealmentBlend,
            bSeekShelter && Shelter == ERiverfrontShelter::Concealment ? 1.0 : 0.0, DeltaSeconds, BlendSpeed);
        const double Prone = Soldier.ProneBlend;
        const double Peek = FMath::Max(Kick, 0.30 + 0.25 * FMath::Sin(Now * 2.4 + Phase));
        const double Duck = Soldier.CoverBlend * (1.0 - 0.42 * Peek);
        const double Kneel = FMath::Max(bKneels && !bMoving ? Idle : 0.0,
            FMath::Max(Soldier.CoverBlend, Soldier.ConcealmentBlend));
        // Fold the formation towards its anchor near buildings and water.
        for (int32 Attempt = 0; Attempt < 4 && !Environment->CanMoveTo(InWorld(Goal), 0.19f); ++Attempt)
        {
            Goal *= 0.63;
        }
        if (!Environment->CanMoveTo(InWorld(Goal), 0.19f))
        {
            Goal = FVector2D::ZeroVector;
        }
        const FVector2D PreviousPlacement = Soldier.Placement;
        const FVector2D Smoothed = bIdleWalk ? Goal : FMath::Vector2DInterpTo(Soldier.Placement, Goal, DeltaSeconds, 8.0f);
        Soldier.Placement = Environment->CanMoveTo(InWorld(Smoothed), 0.19f) ? Smoothed : Goal;
        const double StepHeight = Environment->SurfaceZ(InWorld(Soldier.Placement)) - BaseHeight;
        Soldier.Root->SetRelativeLocation(FVector(Soldier.Placement.X, Soldier.Placement.Y, StepHeight) * Cm);
        const FVector2D Displacement = Soldier.Placement - PreviousPlacement;
        const double Distance = Displacement.Size();
        const double WalkSpeed = Distance / FMath::Max(0.001, static_cast<double>(DeltaSeconds));
        const double WalkTarget = bIdleWalk ? FMath::SmoothStep(0.035, 0.31, WalkSpeed) : 0.0;
        Soldier.WanderGait = FMath::FInterpTo(Soldier.WanderGait, WalkTarget, DeltaSeconds, 12.0);
        if (bIdleWalk)
        {
            Soldier.FootTravel = FMath::Fmod(Soldier.FootTravel + Distance * Cm, 54.0);
        }
        const FRotator DesiredFacing(0, bSeekShelter ? Facing : IdleYaw, 0);
        Soldier.Root->SetRelativeRotation(FMath::RInterpTo(Soldier.Root->GetRelativeRotation(), DesiredFacing, DeltaSeconds, 11.0f));

        const double Recline = FMath::SmoothStep(0.24, 1.0, Rest);
        const double Sitting = FMath::SmoothStep(0.0, 0.77, Rest);
        const double HipZ = 92.0 + 4.4 * Gait * FMath::Abs(Stride) - 44.0 * Kneel * (1.0 - Prone);
        const double SupportedZ = FMath::Lerp(FMath::Lerp(HipZ, 16.0, Sitting), 20.0, Prone);
        Soldier.Hips->SetRelativeLocation(FVector(-6.0 * Sitting + 6.0 * Kneel * (1.0 - Prone), 0,
            SupportedZ - 2.8 * Soldier.WanderGait));
        const double Breathing = FMath::Sin(Now * 2.35 + Phase) * (Rest > 0.25 ? 1.8 : 0.95);
        const double Lean = 16.0 * Soldier.CoverBlend * Peek * (Index % 2 ? -1.0 : 1.0);
        const double UprightPitch = -7.0 * Gait - 9.0 * Kneel - 9.0 * Duck + 4.0 * Kick;
        const double RestPitch = FMath::Lerp(UprightPitch, 82.0, Recline);
        const FRotator TorsoRotation(FMath::Lerp(RestPitch, -75.0 + 1.4 * Kick + 3.0 * Raise, Prone) + Breathing,
            Stride * Gait * 8.0, (3.2 * Gait * Stride + Lean) * (1.0 - Prone) + 4.0 * Recline);
        Soldier.Torso->SetRelativeRotation(TorsoRotation);
        Soldier.Head->SetRelativeRotation(FRotator(-14.0 * Recline + 59.0 * Prone,
            23.0 * Idle * (1.0 - Rest) * (1.0 - Soldier.WanderGait) * FMath::Sin(Now * 0.85 + Phase), 9.0 * Recline));

        const FQuat TorsoOrientation = TorsoRotation.Quaternion();
        const double PackSide = Index % 2 ? 1.0 : -1.0;
        const double PackDown = FMath::Max(Pack, Sitting);
        // Set the pack down while sitting, beneath the back of the helmet
        // once the rest pose is fully reclined.
        const FVector PackCenter = FMath::Lerp(FVector(12.0, PackSide * 41.0, 13.0),
            FVector(-75.0, -2.0, 14.0), Sitting);
        const FVector SetDownPack = TorsoOrientation.UnrotateVector(
            PackCenter - Soldier.Hips->GetRelativeLocation());
        FVector PackPosition = FMath::Lerp(StowedPack, SetDownPack, PackDown);
        PackPosition += TorsoOrientation.UnrotateVector(FVector(0, 0, 21.0 * FMath::Sin(Pack * UE_DOUBLE_PI)));
        Soldier.Pack->SetRelativeLocation(PackPosition);
        const FQuat PackOnSide = TorsoOrientation.Inverse() * FRotator(89, 0, 0).Quaternion();
        Soldier.Pack->SetRelativeRotation(FQuat::Slerp(FQuat::Identity, PackOnSide, PackDown));

        const FVector Carry(27.5 - 6.0 * Kick, 13.5, 33.0 - 10.0 * Idle);
        const FVector RestingProp = TorsoOrientation.UnrotateVector(FVector(-14, 5, 26));
        const FVector LowProp = TorsoOrientation.UnrotateVector(FVector(73.0 - 2.0 * Kick, 13.5, 12.0 + 4.0 * Raise));
        Soldier.Weapon->SetRelativeLocation(FMath::Lerp(FMath::Lerp(Carry, RestingProp, Recline), LowProp, Prone));
        const FQuat CarryRotation = FRotator(-24.0 * Idle - 10.0 * Gait + 8.0 * Kick + 12.0 * Duck + 14.0 * Raise, 0, 0).Quaternion();
        const FQuat RestingRotation = TorsoOrientation.Inverse() * FRotator(-4, -46, 15).Quaternion();
        const FQuat LowRotation = TorsoOrientation.Inverse() * FRotator(2.0 * Kick + 8.0 * Raise, 0, 0).Quaternion();
        Soldier.Weapon->SetRelativeRotation(FQuat::Slerp(FQuat::Slerp(CarryRotation, RestingRotation, Recline), LowRotation, Prone));
        if (Spec.Weapon == ERiverfrontSquadWeapon::RPG)
        {
            const FVector ShoulderCarry(8.0, 17.0, 49.0);
            Soldier.Weapon->SetRelativeLocation(FMath::Lerp(ShoulderCarry, LowProp - FVector(16.0, 0, 0), Prone));
            Soldier.Weapon->SetRelativeRotation(FQuat::Slerp(FRotator(12.0, -20.0, 0).Quaternion(), LowRotation, Prone));
        }

        const double GripBlend = IsMortar() ? 0.0 : 1.0 - Pack * 0.87;
        for (int32 Limb = 0; Limb < 2; ++Limb)
        {
            const double Lateral = Limb == 0 ? -1.0 : 1.0;
            const double Swing = Stride * Lateral * Gait;
            // During the idle walk, the planted foot moves back by the distance
            // the character advances. The other foot lifts and swings forward.
            const double FootCycle = FMath::Fmod(Soldier.FootTravel / 54.0 + 0.5 * Limb, 1.0);
            const double SwingCycle = FMath::Clamp((FootCycle - 0.58) / 0.42, 0.0, 1.0);
            const double FootX = FootCycle < 0.58 ? 15.66 - 54.0 * FootCycle
                : FMath::Lerp(-15.66, 15.66, FMath::SmoothStep(0.0, 1.0, SwingCycle));
            const double FootLift = FMath::Sin(UE_DOUBLE_PI * SwingCycle) * 9.0;
            const double Walk = Soldier.WanderGait;
            const FVector Ankle(FootX * Walk, 0, -78.0 + (FootLift + 2.8) * Walk);
            const FVector AnkleDirection = Ankle.GetSafeNormal();
            const double Reach = Ankle.Size();
            constexpr double ThighLength = 43.0;
            constexpr double CalfLength = 36.0;
            const double KneeAlong = (FMath::Square(ThighLength) - FMath::Square(CalfLength) + Reach * Reach) / (2.0 * Reach);
            const double KneeForward = FMath::Sqrt(FMath::Max(0.0, FMath::Square(ThighLength) - FMath::Square(KneeAlong)));
            const FVector Knee = AnkleDirection * KneeAlong + FVector(-AnkleDirection.Z, 0, AnkleDirection.X) * KneeForward;
            const auto PitchFromDown = [](const FVector& Direction)
            {
                return FMath::RadiansToDegrees(FMath::Atan2(Direction.X, -Direction.Z));
            };
            const double StandThigh = FMath::Lerp(0.0, PitchFromDown(Knee), Walk);
            const double StandShin = FMath::Lerp(-9.0, PitchFromDown(Ankle - Knee) - PitchFromDown(Knee), Walk);
            const double StepThigh = StandThigh + 46.0 * Swing;
            const double StepShin = StandShin - 58.0 * FMath::Max(0.0, -Swing);
            const bool bFrontKnee = Limb == 0;
            const double KneelingThigh = bFrontKnee ? 91.0 : -20.0;
            const double KneelingShin = bFrontKnee ? 0.0 : -102.0;
            const double RestingThigh = bFrontKnee ? 120.0 : 89.0;
            const double RestingShin = bFrontKnee ? 52.0 : 87.0;
            const double Thigh = FMath::Lerp(FMath::Lerp(FMath::Lerp(StepThigh, KneelingThigh, Kneel),
                RestingThigh, Sitting), -85.0 - 3.0 * Limb, Prone);
            const double Shin = FMath::Lerp(FMath::Lerp(FMath::Lerp(StepThigh + StepShin, KneelingShin, Kneel),
                RestingShin, Sitting), -91.0 - 3.0 * Limb, Prone);
            const double LegYaw = Lateral * (4.0 * Kneel + (11.0 + 6.0 * Limb) * Sitting - (9.0 + 5.0 * Limb) * Prone);
            const double Arm = 53.0 - 23.0 * Idle - 24.0 * Swing + 10.0 * Kick - 31.0 * Rest + 68.0 * Prone;
            Soldier.Thighs[Limb]->SetRelativeRotation(FRotator(Thigh, LegYaw, Lateral * (4.5 - 4.5 * Prone)));
            Soldier.Shins[Limb]->SetRelativeRotation(FRotator(Shin - Thigh, 0, 0));
            const FRotator RestArm(Arm - (Limb == 0 ? 1.0 : -1.0) * 39.0 * FMath::Sin(Pack * UE_DOUBLE_PI),
                0, Lateral * (10.0 + 18.0 * Pack));
            PoseSoldierArm(Soldier, Limb, RestArm, GripBlend, Prone);
        }
        if (Soldier.SkinnedBody)
        {
            const FTransform RigWorld = Soldier.BodyRigRoot * Soldier.Root->GetComponentTransform();
            for (const FRiverfrontSoldierVisual::FBodyJoint& Joint : Soldier.BodyJoints)
            {
                FTransform Pose = Joint.Pivot->GetComponentTransform().GetRelativeTransform(RigWorld);
                Pose.SetRotation(Pose.GetRotation() * Joint.BindRotation);
                Soldier.SkinnedBody->BoneSpaceTransforms[Joint.BoneIndex] = Pose;
            }
            Soldier.SkinnedBody->MarkRefreshTransformDirty();
        }
    }
}
