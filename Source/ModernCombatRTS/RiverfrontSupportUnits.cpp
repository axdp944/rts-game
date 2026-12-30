#include "RiverfrontUnit.h"

#include "Components/AudioComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RiverfrontDShKPose.inl"
#include "RiverfrontEnvironment.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace
{
constexpr double ApacheAltitude = 14.0; // Clears the riverfront warehouse roofs and silos.

FString SupportAsset(const TCHAR* Name)
{
    return FString::Printf(TEXT("/Game/Riverfront/SupportUnits/%s.%s"), Name, Name);
}
}

FVector ARiverfrontUnit::CombatAimPoint() const
{
    if (IsGarrisoned()) return FVector(GroundPosition,HouseFloorZ+1.25)*100.;
    if (IsApache() && SupportBody)
    {
        return SupportBody->GetComponentTransform().TransformPosition(FVector(0, 0, 220));
    }
    if (IsBlackHawk() && BlackHawkBody)
    {
        return BlackHawkBody->GetComponentTransform().TransformPosition(FVector(0, 0, 180));
    }
    return GetActorLocation() + FVector(0, 0, IsDShK() ? 140 : (IsVehicle() ? 130 : 115));
}

void ARiverfrontUnit::BuildSupportUnit()
{
    auto Art = [this](const TCHAR* Name, USceneComponent* Parent)
    {
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *SupportAsset(Name));
        checkf(Mesh, TEXT("Missing support mesh %s"), Name);
        MeshPart(Mesh, nullptr, FTransform::Identity, Parent);
    };
    ApacheCurrentAltitude = bAIControlledAsset ? 24.0 : ApacheAltitude;
    ApacheTargetAltitude = ApacheCurrentAltitude;
    SupportBody = Pivot(GetRootComponent(), {0, 0, IsApache() ? ApacheCurrentAltitude : 0});
    SupportYaw = Pivot(SupportBody, FVector::ZeroVector);
    if (IsApache())
    {
        Art(TEXT("SM_ApacheHull"), SupportBody);
        SupportMainRotor = Pivot(SupportBody, {-.4, 0, 4.28});
        SupportTailRotor = Pivot(SupportBody, {-8.57, .53, 4.35});
        Art(TEXT("SM_ApacheMainRotor"), SupportMainRotor);
        Art(TEXT("SM_ApacheTailRotor"), SupportTailRotor);
        SupportElevation = Pivot(SupportYaw, {3.12, 0, 1.29});
        SupportGunLocation = FVector(312, 0, 129);
        SupportRecoil = Pivot(SupportElevation, FVector::ZeroVector);
        Art(TEXT("SM_ApacheGun"), SupportRecoil);

        if (USoundBase* RotorLoop = LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverfront/Audio/SW_ApacheRotorLoop.SW_ApacheRotorLoop")))
        {
            ApacheRotorAudio = NewObject<UAudioComponent>(this);
            ApacheRotorAudio->SetupAttachment(SupportBody);
            ApacheRotorAudio->bAutoActivate = false;
            ApacheRotorAudio->bAllowSpatialization = true;
            ApacheRotorAudio->bOverrideAttenuation = true;
            ApacheRotorAudio->AttenuationOverrides.bAttenuate = true;
            ApacheRotorAudio->AttenuationOverrides.bSpatialize = true;
            ApacheRotorAudio->AttenuationOverrides.AttenuationShapeExtents = FVector(4500.0, 0.0, 0.0);
            ApacheRotorAudio->AttenuationOverrides.FalloffDistance = 16500.0f;
            ApacheRotorAudio->SetSound(RotorLoop);
            ApacheRotorAudio->SetVolumeMultiplier(0.28f);
            AddInstanceComponent(ApacheRotorAudio);
            ApacheRotorAudio->RegisterComponent();
            ApacheRotorAudio->Play();
        }
    }
    else
    {
        Art(TEXT("SM_DShKTripod"), SupportBody);
        Art(TEXT("SM_DShKYoke"), SupportYaw);
        Art(TEXT("SM_DShKLoader"), SupportBody);
        SupportElevation = Pivot(SupportYaw, {0, 0, 1.37});
        Art(TEXT("SM_DShKCradle"), SupportElevation);
        SupportRecoil = Pivot(SupportElevation, FVector::ZeroVector);
        Art(TEXT("SM_DShKGun"), SupportRecoil);
        for (int32 Index = 0; Index < 24; ++Index)
        {
            USceneComponent* Round = Pivot(SupportElevation, FVector::ZeroVector);
            Art(TEXT("SM_DShKCartridge"), Round);
            DShKRounds.Add(Round);
            USceneComponent* Link = Pivot(SupportElevation, FVector::ZeroVector);
            Art(TEXT("SM_DShKLink"), Link);
            Link->SetVisibility(false, true);
            DShKLinks.Add(Link);
        }
        DShKGunner = NewObject<UPoseableMeshComponent>(this);
        DShKGunner->SetupAttachment(SupportYaw);
        USkeletalMesh* Skin = LoadObject<USkeletalMesh>(nullptr, *SupportAsset(TEXT("SK_DShKGunner")));
        check(Skin);
        DShKGunner->SetSkinnedAssetAndUpdate(Skin);
        DShKGunner->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        AddInstanceComponent(DShKGunner);
        DShKGunner->RegisterComponent();
        DShKGunner->AddTickPrerequisiteActor(this);
        const FName RigName = DShKGunner->GetParentBone(TEXT("Hips"));
        const int32 RigIndex = DShKGunner->GetBoneIndex(RigName);
        check(RigIndex != INDEX_NONE);
        GunnerRigRoot = DShKGunner->GetBoneTransform(RigIndex, FTransform::Identity);
        for (const TCHAR* Name : RiverfrontDShKPose::Names)
        {
            const int32 Bone = DShKGunner->GetBoneIndex(Name);
            checkf(Bone != INDEX_NONE, TEXT("Missing DShK gunner bone %s"), Name);
            GunnerBones.Add(Bone);
            GunnerBindRotations.Add(DShKGunner->GetBoneTransform(Bone, FTransform::Identity).GetRotation());
        }
    }

    UMaterialInterface* SmokeMaterial = LoadObject<UMaterialInterface>(nullptr, *SupportAsset(TEXT("M_GunSmoke")));
    UMaterialInterface* CaseMaterial = LoadObject<UMaterialInterface>(nullptr, *SupportAsset(TEXT("M_GunCase")));
    for (int32 Index = 0; Index < 16; ++Index)
    {
        auto Particle = [this](ERiverShape Shape, UMaterialInterface* Material)
        {
            UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
            Mesh->SetupAttachment(GetRootComponent());
            Mesh->SetStaticMesh(Environment->GetShape(Shape));
            Mesh->SetMaterial(0, Material);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCastShadow(false);
            AddInstanceComponent(Mesh);
            Mesh->RegisterComponent();
            Mesh->SetVisibility(false);
            return Mesh;
        };
        UStaticMeshComponent* Smoke = Particle(ERiverShape::Sphere, SmokeMaterial);
        GunSmoke.Add(Smoke);
        GunSmokeMaterials.Add(Smoke->CreateDynamicMaterialInstance(0));
        GunCases.Add(Particle(ERiverShape::Cylinder, CaseMaterial));
        SupportParticles.AddDefaulted();
    }
    AnimateSupportUnit(GetWorld()->GetTimeSeconds(), 0, FVector2D::ZeroVector);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SUPPORT_SPAWN unit=%s type=%s hp=%d"),
        *Callsign, IsApache() ? TEXT("APACHE") : TEXT("DSHK"), Combat.Health);
}

void ARiverfrontUnit::AimSupportWeapon(const ARiverfrontUnit& Target)
{
    const FVector Origin = SupportElevation->GetComponentLocation();
    const FRotator Aim = (Target.CombatAimPoint() - Origin).Rotation();
    SupportYawAngle = FMath::Clamp(FRotator::NormalizeAxis(Aim.Yaw - GetActorRotation().Yaw),
        IsApache() ? -100.0 : -80.0, IsApache() ? 100.0 : 80.0);
    SupportPitch = FMath::Clamp(double(Aim.Pitch), IsApache() ? -65.0 : -8.0, IsApache() ? 20.0 : 64.0);
    // Gun yaw stays local to its mount. The Apache hull faces the target separately.
    SupportElevation->SetRelativeRotation(FRotator(SupportPitch, 0, 0));
    if (IsApache())
    {
        SupportElevation->SetRelativeRotation(FRotator(SupportPitch - SupportBodyPitch + 2.64, SupportYawAngle, 0));
    }
    else
    {
        SupportYaw->SetRelativeRotation(FRotator(0, SupportYawAngle, 0));
    }
}

void ARiverfrontUnit::UpdateDShKCrew(double Kick)
{
    const double Sample = FMath::Clamp((SupportPitch + 2.6 * Kick + 8) / 2.0, 0.0, 36.0);
    const int32 Low = FMath::FloorToInt(Sample);
    const int32 High = FMath::Min(Low + 1, 36);
    for (int32 Index = 0; Index < GunnerBones.Num(); ++Index)
    {
        const auto At = [Index, Kick](int32 Elevation)
        {
            const auto& A = RiverfrontDShKPose::Poses[Elevation * 2][Index];
            const auto& B = RiverfrontDShKPose::Poses[Elevation * 2 + 1][Index];
            const FQuat QA(A.Q[0], A.Q[1], A.Q[2], A.Q[3]);
            const FQuat QB(B.Q[0], B.Q[1], B.Q[2], B.Q[3]);
            return FTransform(FQuat::Slerp(QA, QB, Kick), FMath::Lerp(
                FVector(A.P[0], A.P[1], A.P[2]), FVector(B.P[0], B.P[1], B.P[2]), Kick));
        };
        FTransform Desired;
        Desired.Blend(At(Low), At(High), Sample - Low);
        FTransform Local = Desired.GetRelativeTransform(GunnerRigRoot);
        Local.SetRotation((Local.GetRotation() * GunnerBindRotations[Index]).GetNormalized());
        DShKGunner->BoneSpaceTransforms[GunnerBones[Index]] = Local;
    }
    DShKGunner->MarkRefreshTransformDirty();
}

void ARiverfrontUnit::SetApacheFlightProfile(double TargetAltM, double PitchBiasDeg, bool bDamagedWobble,
    bool bSnapAltitude, double TargetSpeed, double MaxYawRateDeg, bool bArriveSoft)
{
    ApacheTargetAltitude = FMath::Clamp(TargetAltM, 12.0, 46.0);
    ApacheClimbPitchBias = FMath::Clamp(PitchBiasDeg, -14.0, 10.0);
    ApacheTargetSpeed = FMath::Clamp(TargetSpeed, 3.5, 26.0);
    ApacheMaxYawRateDeg = FMath::Clamp(MaxYawRateDeg, 12.0, 48.0);
    bApacheDamagedWobble = bDamagedWobble;
    bApacheArriveSoft = bArriveSoft;
    if (bSnapAltitude)
    {
        ApacheCurrentAltitude = ApacheTargetAltitude;
        ApacheCurrentSpeed = ApacheTargetSpeed;
        ApacheLongAccel = 0.0;
        ApacheYawRateDeg = 0.0;
        const double YawRad = FMath::DegreesToRadians(GetActorRotation().Yaw);
        const FVector2D Fwd(FMath::Cos(YawRad), FMath::Sin(YawRad));
        ApacheVelocity2D = Fwd * ApacheTargetSpeed;
        ApacheAccel2D = FVector2D::ZeroVector;
        ApacheForwardSpeed = ApacheTargetSpeed;
        ApacheSideSpeed = 0.0;
        ApacheForwardAccel = 0.0;
        ApacheSideAccel = 0.0;
        if (SupportBody && IsApache())
        {
            SupportBody->SetRelativeLocation(FVector(0.0, 0.0, ApacheCurrentAltitude * 100.0));
        }
    }
}

void ARiverfrontUnit::SetApacheAimTarget(bool bEnable, FVector2D AimPos)
{
    bApacheHasAimOverride = bEnable;
    if (bEnable)
    {
        ApacheAimOverridePos = AimPos;
    }
}

double ARiverfrontUnit::GetApacheSideslipDeg() const
{
    if (ApacheCurrentSpeed < 1.0)
    {
        return 0.0;
    }
    const double VelYaw = FVector(ApacheVelocity2D.X, ApacheVelocity2D.Y, 0.0).Rotation().Yaw;
    return FRotator::NormalizeAxis(VelYaw - GetActorRotation().Yaw);
}

double ARiverfrontUnit::GetTargetAngleOffNoseDeg(FVector2D TargetPos2D) const
{
    const FVector2D To = TargetPos2D - GroundPosition;
    if (To.IsNearlyZero())
    {
        return 0.0;
    }
    const double TargetYaw = FVector(To.X, To.Y, 0.0).Rotation().Yaw;
    return FMath::Abs(FRotator::NormalizeAxis(TargetYaw - GetActorRotation().Yaw));
}

FVector ARiverfrontUnit::GetApacheWeaponLaunchPos(bool bHellfire, bool bStarboard) const
{
    if (!SupportBody)
    {
        return CombatAimPoint();
    }
    // AH-64 stub-wing pylon positions in SupportBody local cm:
    // Outer wing rail (AGM-114 Hellfire) vs inboard 19-tube M261 rocket pod (Hydra-70 2.75")
    const double SideSign = bStarboard ? 1.0 : -1.0;
    const FVector LocalOffset = bHellfire
        ? FVector(155.0, SideSign * 245.0, 145.0)
        : FVector(178.0, SideSign * 175.0, 148.0);
    return SupportBody->GetComponentTransform().TransformPosition(LocalOffset);
}

FVector ARiverfrontUnit::GetApacheFlareDispenserPos(bool bStarboard) const
{
    if (!SupportBody)
    {
        return CombatAimPoint();
    }
    // AH-64 tail-boom M130 IR flare dispenser buckets (port & starboard aft boom)
    const double SideSign = bStarboard ? 1.0 : -1.0;
    return SupportBody->GetComponentTransform().TransformPosition(FVector(-560.0, SideSign * 68.0, 132.0));
}

FVector ARiverfrontUnit::FireSupportVisual(const ARiverfrontUnit& Target, double Now)
{
    AimSupportWeapon(Target);
    LastFiredAt = Now;
    SupportFeed += 1.0;
    const FVector Muzzle = SupportRecoil->GetComponentTransform().TransformPosition(
        IsApache() ? FVector(174, 0, -27) : FVector(115.4, 0, 11));
    SpawnSupportGunEffects(Muzzle, Now);
    return Muzzle;
}

void ARiverfrontUnit::AnimateSupportUnit(double Now, float DeltaSeconds, const FVector2D& Direction)
{
    if (IsApache())
    {
        SupportRotorAngle = FMath::Fmod(SupportRotorAngle + DeltaSeconds * 910, 360.0);
        SupportMainRotor->SetRelativeRotation(FRotator(0, SupportRotorAngle, 0));
        SupportTailRotor->SetRelativeRotation(FRotator(SupportRotorAngle * 2.8, 0, 0));
        const double PrevAlt = ApacheCurrentAltitude;
        ApacheCurrentAltitude = FMath::FInterpTo(ApacheCurrentAltitude, ApacheTargetAltitude, DeltaSeconds, 1.9);
        const double ClimbRateMps = (DeltaSeconds > 1e-4f) ? ((ApacheCurrentAltitude - PrevAlt) / DeltaSeconds) : 0.0;
        const double CurYaw = GetActorRotation().Yaw;
        const double YawRateDeg = (DeltaSeconds > 1e-4f) ? (FRotator::NormalizeAxis(CurYaw - SupportPrevYaw) / DeltaSeconds) : 0.0;
        SupportPrevYaw = CurYaw;
        const bool bFlying = bAIControlledAsset ? (ApacheCurrentSpeed > 0.6) : !Direction.IsNearlyZero();
        // Authentic rotorcraft disc-tilt aerodynamics:
        //   - Body-frame forward speed drives progressive NOSE-DOWN pitch (-0.85 deg per u/s -> -6 deg slow, -15 deg cruise, -20 deg fast dive!)
        //   - Longitudinal rotor-disc acceleration tilts nose steeper down; ONLY active braking (ApacheForwardAccel < 0) flares nose upward!
        //   - Collective lift handles climb smoothly without pitching nose up in forward flight!
        //   - Lateral rotor-disc acceleration (ApacheSideAccel) + sideslip + turn rate bank the rotor disc organically into every turn & strafe!
        const double FwdSpd = bAIControlledAsset ? ApacheForwardSpeed : (bFlying ? ApacheCurrentSpeed : 0.0);
        const double FwdAcc = bAIControlledAsset ? ApacheForwardAccel : ApacheLongAccel;
        const double SpeedNoseDown = FMath::Clamp(-0.85 * FwdSpd, -21.0, 7.0);
        const double AccelCyclicPitch = FMath::Clamp(-1.65 * FwdAcc, -5.5, 13.0);
        const double ClimbCollectivePitch = FMath::Clamp(ClimbRateMps * 0.28, -2.5, 2.8);
        const double GoalPitch = FMath::Clamp(SpeedNoseDown + AccelCyclicPitch + ClimbCollectivePitch + ApacheClimbPitchBias, -24.0, 13.0);
        const double WobbleRoll = bApacheDamagedWobble ? (6.5 * FMath::Sin(Now * 5.4) + 3.0 * FMath::Cos(Now * 9.1)) : 0.0;
        const double ActiveYawRate = bAIControlledAsset ? ApacheYawRateDeg : YawRateDeg;
        const double RawRoll = bAIControlledAsset
            ? (ApacheSideAccel * 2.15 + ApacheSideSpeed * 0.50 + ActiveYawRate * 0.45)
            : (bFlying ? (ActiveYawRate * 1.15) : (1.0 * FMath::Sin(Now)));
        const double GoalRoll = FMath::Clamp(RawRoll, -32.0, 32.0) + WobbleRoll;
        SupportBodyPitch = FMath::FInterpTo(SupportBodyPitch, GoalPitch, DeltaSeconds, 2.8);
        SupportBodyRoll = FMath::FInterpTo(SupportBodyRoll, GoalRoll, DeltaSeconds, 3.0);
        SupportBody->SetRelativeLocation(FVector(0, 0, (ApacheCurrentAltitude + .12 * FMath::Sin(Now * 2.1)) * 100));
        SupportBody->SetRelativeRotation(FRotator(SupportBodyPitch, 0, SupportBodyRoll));
        if (ApacheRotorAudio && ApacheRotorAudio->IsPlaying())
        {
            const float LoadFactor = FMath::Clamp(static_cast<float>(ApacheCurrentSpeed / 22.0 + ApacheAccel2D.Size() / 18.0), 0.0f, 1.2f);
            ApacheRotorAudio->SetPitchMultiplier(FMath::FInterpTo(ApacheRotorAudio->PitchMultiplier, 0.99f + 0.11f * LoadFactor, DeltaSeconds, 2.5f));
            ApacheRotorAudio->SetVolumeMultiplier(FMath::FInterpTo(ApacheRotorAudio->VolumeMultiplier, 0.28f + 0.10f * LoadFactor, DeltaSeconds, 2.5f));
        }
        if (AttackTarget && AttackTarget->IsAlive() && !bFlying && !bAIControlledAsset)
        {
            const FVector2D To = AttackTarget->GroundPosition - GroundPosition;
            SetActorRotation(FMath::RInterpTo(GetActorRotation(), FVector(To.X, To.Y, 0).Rotation(), DeltaSeconds, 3.0f));
        }
    }
    if (AttackTarget && AttackTarget->IsAlive())
    {
        AimSupportWeapon(*AttackTarget);
    }
    const double Kick = FMath::Square(FMath::Clamp(1.0 - (Now - LastFiredAt) / .085, 0.0, 1.0));
    SupportRecoil->SetRelativeLocation(FVector(-(IsApache() ? 5.5 : 2.9) * Kick, 0, 0));
    if (IsDShK())
    {
        // Samples preserve the authored crouch, shoulder contact, hands and planted feet.
        SupportElevation->SetRelativeRotation(FRotator(SupportPitch + 2.6 * Kick, 0, 0));
        UpdateDShKCrew(Kick);
        const double Feed = FMath::Max(0.0, SupportFeed - FMath::Clamp(1.0 - (Now - LastFiredAt) / .065, 0.0, 1.0));
        for (int32 Index = 0; Index < DShKRounds.Num(); ++Index)
        {
            const double Fraction = (Index + FMath::Frac(Feed)) / 24.0;
            const double Sample = Fraction * 96;
            const int32 Low = FMath::Clamp(FMath::FloorToInt(Sample), 0, 95);
            const FVector A = RiverfrontDShKPose::Belt[Low];
            const FVector B = RiverfrontDShKPose::Belt[Low + 1];
            FVector Point = FMath::Lerp(A, B, Sample - Low);
            Point.X -= 2.9 * Kick * Fraction * Fraction;
            DShKRounds[Index]->SetRelativeLocation(Point);
            const FVector Tangent = B - A;
            DShKRounds[Index]->SetRelativeRotation(FQuat(FVector::ForwardVector, FMath::Atan2(-Tangent.Z, -Tangent.Y)));
            const double Fade = FMath::Min(1.0, FMath::Min(Fraction / .045, (1.0 - Fraction) / .041));
            DShKRounds[Index]->SetRelativeScale3D(FVector(Fade));
            const double Travel = FMath::Min(24.0, Feed) - Index;
            DShKLinks[Index]->SetVisibility(Travel > 0, true);
            DShKLinks[Index]->SetRelativeLocation(FVector(-12, -(19 + 20 * (1 - FMath::Exp(-FMath::Max(0.0, Travel) * .16))),
                21 - FMath::Min(FMath::Max(0.0, Travel) * 2.6, 59.0)));
            DShKLinks[Index]->SetRelativeRotation(FQuat(FVector::ForwardVector, UE_PI / 2.0));
        }
    }
    UpdateSupportGunEffects(Now);
}

void ARiverfrontUnit::SpawnSupportGunEffects(FVector Muzzle, double Now)
{
    FSupportParticle& Particle = SupportParticles[NextSupportParticle];
    Particle.Muzzle = Muzzle;
    Particle.Eject = SupportRecoil->GetComponentTransform().TransformPosition(IsApache() ? FVector(15, 18, -20) : FVector(-30, -6.5, 1));
    Particle.Velocity = SupportRecoil->GetComponentTransform().TransformVectorNoScale(FVector(-25, -100, 80));
    Particle.Born = Now;
    NextSupportParticle = (NextSupportParticle + 1) % SupportParticles.Num();
}

void ARiverfrontUnit::UpdateSupportGunEffects(double Now)
{
    for (int32 Index = 0; Index < SupportParticles.Num(); ++Index)
    {
        const FSupportParticle& Particle = SupportParticles[Index];
        const double Age = Now - Particle.Born;
        const bool SmokeVisible = Age >= 0 && Age < .65;
        const bool CaseVisible = Age >= 0 && Age < 1.2;
        GunSmoke[Index]->SetVisibility(SmokeVisible);
        GunCases[Index]->SetVisibility(CaseVisible);
        if (SmokeVisible)
        {
            GunSmoke[Index]->SetWorldLocation(Particle.Muzzle + FVector(15 * Age, 8 * Age, 65 * Age));
            GunSmoke[Index]->SetWorldScale3D(FVector(.08 + .40 * Age));
            GunSmokeMaterials[Index]->SetScalarParameterValue(TEXT("Opacity"), .23 * (1.0 - Age / .65));
        }
        if (CaseVisible)
        {
            GunCases[Index]->SetWorldLocation(Particle.Eject + Particle.Velocity * Age + FVector(0, 0, -490 * Age * Age));
            GunCases[Index]->SetWorldRotation(FRotator(Age * 630, Age * 270, Index * 19));
            GunCases[Index]->SetWorldScale3D(IsApache() ? FVector(.035,.035,.13) : FVector(.018,.018,.095));
        }
    }
}
