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
    SupportBody = Pivot(GetRootComponent(), {0, 0, IsApache() ? ApacheAltitude : 0});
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
        SupportBodyPitch = FMath::FInterpTo(SupportBodyPitch, Direction.IsNearlyZero() ? 0.0 : -5.5, DeltaSeconds, 3.0);
        SupportBody->SetRelativeLocation(FVector(0, 0, (ApacheAltitude + .10 * FMath::Sin(Now * 2.1)) * 100));
        SupportBody->SetRelativeRotation(FRotator(SupportBodyPitch, 0, Direction.IsNearlyZero() ? 1.0 * FMath::Sin(Now) : 0));
        if (ApacheRotorAudio && ApacheRotorAudio->IsPlaying())
        {
            const bool bFlying = !Direction.IsNearlyZero();
            ApacheRotorAudio->SetPitchMultiplier(FMath::FInterpTo(ApacheRotorAudio->PitchMultiplier, bFlying ? 1.07f : 1.00f, DeltaSeconds, 2.5f));
            ApacheRotorAudio->SetVolumeMultiplier(FMath::FInterpTo(ApacheRotorAudio->VolumeMultiplier, bFlying ? 0.35f : 0.26f, DeltaSeconds, 2.5f));
        }
        if (AttackTarget && AttackTarget->IsAlive() && Direction.IsNearlyZero())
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
