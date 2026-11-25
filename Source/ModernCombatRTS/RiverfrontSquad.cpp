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
    {TEXT("M249"), TEXT("M249 SAW"), {53.2, 0, 0.9}, {11.5, -4.3, -5.4}},
    {TEXT("M16A1_M203"), TEXT("M16A1 + M203"), {49.0, 0, 1.1}, {11.0, -3.8, -8.6}},
};
}

void ARiverfrontUnit::BuildSoldier(const FRiverfrontSoldierSpec& Spec, int32 Index)
{
    FRiverfrontSoldierVisual& Soldier = Soldiers.AddDefaulted_GetRef();
    Soldier.Placement = {Spec.X, Spec.Y};
    Soldier.Phase = Index * 2.39996 + (GetTypeHash(Callsign) % 101) * 0.061;
    Soldier.Root = Pivot(GetRootComponent(), {Spec.X, Spec.Y, 0});
    Soldier.Hips = Pivot(Soldier.Root, {0, 0, 0.92});
    Soldier.Torso = Pivot(Soldier.Hips, FVector::ZeroVector);
    Soldier.Head = Pivot(Soldier.Torso, {0.018, 0, 0.57});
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

    const FWeaponArt& Art = WeaponArt[static_cast<int32>(Spec.Weapon)];
    Soldier.MuzzleOffset = Art.Muzzle;
    Soldier.SupportGrip = Art.SupportGrip;
    UMaterialInterface* WeaponFinish = Side == ERiverfrontSide::Allied ? Environment->GetSurface("USGear") : nullptr;
    MeshPart(Environment->GetInfantryMesh(Art.Mesh), WeaponFinish, FTransform::Identity, Soldier.Weapon);
    if (Spec.Role == ERiverfrontSquadRole::SquadLeader || Spec.Role == ERiverfrontSquadRole::TeamLeader)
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
    UPoseableMeshComponent* Body = NewObject<UPoseableMeshComponent>(this);
    Body->SetupAttachment(Soldier.Root);
    Body->SetSkinnedAssetAndUpdate(Environment->GetUSInfantryBody());
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetMaterialByName(TEXT("Uniform"), Environment->GetSurface(UniformRanks[Index]));
    AddInstanceComponent(Body);
    Body->RegisterComponent();
    Body->AddTickPrerequisiteActor(this);
    Soldier.USBody = Body;

    // The skin's joints are siblings under USRig. Copy each animated pivot into
    // that space once per frame, then refresh the skinned mesh once per soldier.
    const int32 Rig = Body->GetBoneIndex(TEXT("USRig"));
    check(Rig != INDEX_NONE);
    Soldier.BodyRigRoot = Body->GetBoneTransform(Rig, FTransform::Identity);
    auto Bind = [&](FName Name, USceneComponent* Pivot)
    {
        const int32 Bone = Body->GetBoneIndex(Name);
        checkf(Bone != INDEX_NONE && Body->GetParentBone(Name) == TEXT("USRig"), TEXT("Invalid US infantry bone %s"), *Name.ToString());
        Soldier.BodyJoints.Add({Pivot, Bone, Body->GetBoneTransform(Bone, FTransform::Identity).GetRotation()});
    };
    Bind("Pelvis", Soldier.Hips);
    Bind("Torso", Soldier.Torso);
    Bind("Ruck", Soldier.Pack);
    Bind("ArmL", Soldier.Arms[0]);
    Bind("ForeL", Soldier.Forearms[0]);
    Bind("ThighL", Soldier.Thighs[0]);
    Bind("ShinL", Soldier.Shins[0]);
    Bind("ArmR", Soldier.Arms[1]);
    Bind("ForeR", Soldier.Forearms[1]);
    Bind("ThighR", Soldier.Thighs[1]);
    Bind("ShinR", Soldier.Shins[1]);
}

FVector ARiverfrontUnit::SoldierDisplayPosition(int32 SoldierIndex) const
{
    const FRiverfrontSoldierVisual& Soldier = Soldiers[SoldierIndex];
    return Soldier.Torso->GetComponentTransform().TransformPosition(FVector(3, 0, 29));
}

const TCHAR* ARiverfrontUnit::SoldierWeaponName(int32 SoldierIndex) const
{
    return WeaponArt[static_cast<int32>(RiverfrontSquadRoster[SoldierIndex].Weapon)].Name;
}

void ARiverfrontUnit::PoseSoldierArm(FRiverfrontSoldierVisual& Soldier, int32 Limb, const FRotator& RestPose, double GripBlend)
{
    const FVector Down(0.0, 0.0, -1.0);
    constexpr double Length = 25.5;
    USceneComponent& Upper = *Soldier.Arms[Limb];
    USceneComponent& Forearm = *Soldier.Forearms[Limb];
    const FVector Shoulder = Upper.GetRelativeLocation();
    const FQuat Rest = RestPose.Quaternion();
    const FVector RestElbow = Shoulder + Rest.RotateVector(Down * Length);
    const FQuat RestForearm = Rest * FRotator(38, 0, 0).Quaternion();
    const FVector HandAnchor = Limb == 0 ? Soldier.SupportGrip : FVector(-12.0, 0.0, -9.1);
    const FVector Grip = Soldier.Weapon->GetRelativeTransform().TransformPosition(HandAnchor);
    const FVector Direction = (Grip - Shoulder).GetSafeNormal();
    const double HalfReach = FMath::Clamp(FVector::Distance(Grip, Shoulder) * 0.5, 1.0, Length - 0.15);
    const FVector Bend(-0.32, Limb == 0 ? -0.64 : 0.64, -1.0);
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
    const bool bAlert = Now < AlertUntil || (AttackTarget && !IsAttackRouteBlocked());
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
        FRiverfrontSoldierVisual& Soldier = Soldiers[Index];
        const FRiverfrontSoldierSpec& Spec = RiverfrontSquadRoster[Index];
        const bool bWanders = Spec.IdlePose == ERiverfrontIdlePose::Wander;
        const bool bKneels = Spec.IdlePose == ERiverfrontIdlePose::Kneel;
        const double Phase = Soldier.Phase;
        const double IdleTarget = !bMoving && !bAlert ? 1.0 : 0.0;
        Soldier.IdleBlend = FMath::FInterpConstantTo(Soldier.IdleBlend, IdleTarget, DeltaSeconds, IdleTarget > 0.0 ? 1.1 : 4.5);
        const double Idle = Soldier.IdleBlend;
        const double Rest = Spec.IdlePose == ERiverfrontIdlePose::Rest
            ? Idle * FMath::SmoothStep(1.4, 3.3, IdleAge + (Index % 3) * 0.4) : 0.0;
        const double Pack = Spec.IdlePose == ERiverfrontIdlePose::Pack
            ? Idle * FMath::SmoothStep(0.8, 2.8, IdleAge + (Index % 4) * 0.27) : 0.0;
        const double Wandering = bWanders ? Idle : 0.0;
        const double Drift = Now * 0.68 + Phase;
        const double Stride = FMath::Sin(Now * (bMoving ? 16.8 : 10.0) + Phase);
        const double Gait = bMoving ? 1.0 : Wandering * 0.33;
        const double ShotAge = Now - Soldier.LastShotAt;
        const double Kick = FMath::Square(FMath::Max(0.0, 1.0 - ShotAge / 0.19));
        const double Raise = FMath::Max(0.0, 1.0 - (Now - Soldier.LastGrenadeAt) / 0.42);

        FVector2D Goal(Spec.X + (0.17 * Stride * Gait) + Wandering * FMath::Sin(Drift) * 0.68,
            Spec.Y * (bMoving ? 0.74 : 1.0) + Wandering * FMath::Cos(Drift) * 0.55);
        auto InWorld = [&](FVector2D Offset)
        {
            const FVector Horizontal = Rotation.RotateVector(FVector(Offset.X, Offset.Y, 0));
            return GroundPosition + FVector2D(Horizontal.X, Horizontal.Y);
        };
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
        const double Prone = Soldier.ProneBlend * (1.0 - 0.36 * Raise);
        const double Peek = FMath::Max(Kick, 0.30 + 0.25 * FMath::Sin(Now * 2.4 + Phase));
        const double Duck = Soldier.CoverBlend * (1.0 - 0.42 * Peek);
        const double Kneel = FMath::Max(bKneels && !bMoving ? Idle : 0.0,
            FMath::Max(Duck, Soldier.ConcealmentBlend * 0.81));
        // Fold the formation towards its anchor near buildings and water.
        for (int32 Attempt = 0; Attempt < 4 && !Environment->CanMoveTo(InWorld(Goal), 0.19f); ++Attempt)
        {
            Goal *= 0.63;
        }
        if (!Environment->CanMoveTo(InWorld(Goal), 0.19f))
        {
            Goal = FVector2D::ZeroVector;
        }
        const FVector2D Smoothed = FMath::Vector2DInterpTo(Soldier.Placement, Goal, DeltaSeconds, 8.0f);
        Soldier.Placement = Environment->CanMoveTo(InWorld(Smoothed), 0.19f) ? Smoothed : Goal;
        const double StepHeight = Environment->SurfaceZ(InWorld(Soldier.Placement)) - BaseHeight;
        Soldier.Root->SetRelativeLocation(FVector(Soldier.Placement.X, Soldier.Placement.Y, StepHeight) * Cm);
        const double IdleYaw = Idle * (bWanders ? FMath::Sin(Drift) * 38.0 : FMath::Sin(Drift) * 9.0);
        const FRotator DesiredFacing(0, bSeekShelter ? Facing : IdleYaw, 0);
        Soldier.Root->SetRelativeRotation(FMath::RInterpTo(Soldier.Root->GetRelativeRotation(), DesiredFacing, DeltaSeconds, 11.0f));

        const double HipZ = FMath::Max(26.0, 92.0 + 4.4 * Gait * FMath::Abs(Stride) - 39.0 * Kneel - 64.0 * Rest - 65.0 * Prone);
        Soldier.Hips->SetRelativeLocation(FVector(-Rest * 7.0, 0, HipZ));
        const double Breathing = FMath::Sin(Now * 2.35 + Phase) * (Rest > 0.25 ? 1.8 : 0.95);
        const double Lean = 16.0 * Soldier.CoverBlend * Peek * (Index % 2 ? -1.0 : 1.0);
        Soldier.Torso->SetRelativeRotation(FRotator(-7.0 * Gait + 73.0 * Rest - 78.0 * Prone - 12.0 * Duck + 6.0 * Kick + Breathing,
            Stride * Gait * 8.0, 3.2 * Gait * Stride + Lean));
        Soldier.Head->SetRelativeRotation(FRotator(-12.0 * Rest + 57.0 * Prone, 28.0 * Idle * FMath::Sin(Now * 0.85 + Phase), 18.0 * Rest));

        const FVector PackOnGround(12.0, (Index % 2 ? 1.0 : -1.0) * 41.0, -65.0);
        FVector PackPosition = FMath::Lerp(StowedPack, PackOnGround, Pack);
        PackPosition.Z += FMath::Sin(Pack * UE_DOUBLE_PI) * 43.0;
        Soldier.Pack->SetRelativeLocation(PackPosition);
        Soldier.Pack->SetRelativeRotation(FRotator(62.0 * Pack, 22.0 * Pack, 0));
        Soldier.Weapon->SetRelativeLocation(FVector(27.5 - 6.0 * Kick, 13.5, 33.0 - 10.0 * Idle));
        Soldier.Weapon->SetRelativeRotation(FRotator(-24.0 * Idle - 10.0 * Gait + 8.0 * Kick + 76.0 * Prone + 12.0 * Duck + 14.0 * Raise,
            -13.0 * Rest, 0));

        const double GripBlend = 1.0 - FMath::Max(Pack, Rest) * 0.87;
        for (int32 Limb = 0; Limb < 2; ++Limb)
        {
            const double Lateral = Limb == 0 ? -1.0 : 1.0;
            const double Swing = Stride * Lateral * Gait;
            const double Thigh = 46.0 * Swing + (Limb == 0 ? 61.0 : -38.0) * Kneel + 72.0 * Rest - 76.0 * Prone;
            const double Shin = -9.0 - 58.0 * FMath::Max(0.0, -Swing) + (Limb == 0 ? -60.0 : -47.0) * Kneel + 7.0 * Rest;
            const double Arm = 53.0 - 23.0 * Idle - 24.0 * Swing + 10.0 * Kick - 31.0 * Rest + 68.0 * Prone;
            Soldier.Thighs[Limb]->SetRelativeRotation(FRotator(Thigh, 0, Lateral * (4.5 + 11.0 * Rest)));
            Soldier.Shins[Limb]->SetRelativeRotation(FRotator(Shin, 0, 0));
            const FRotator RestArm(Arm - (Limb == 0 ? 1.0 : -1.0) * 39.0 * FMath::Sin(Pack * UE_DOUBLE_PI),
                0, Lateral * (10.0 + 18.0 * Pack));
            PoseSoldierArm(Soldier, Limb, RestArm, GripBlend);
        }
        if (Soldier.USBody)
        {
            const FTransform RigWorld = Soldier.BodyRigRoot * Soldier.Root->GetComponentTransform();
            for (const FRiverfrontSoldierVisual::FBodyJoint& Joint : Soldier.BodyJoints)
            {
                FTransform Pose = Joint.Pivot->GetComponentTransform().GetRelativeTransform(RigWorld);
                Pose.SetRotation(Pose.GetRotation() * Joint.BindRotation);
                Soldier.USBody->BoneSpaceTransforms[Joint.BoneIndex] = Pose;
            }
            Soldier.USBody->MarkRefreshTransformDirty();
        }
    }
}
