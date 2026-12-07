#include "RiverfrontUnit.h"

#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "RiverfrontEnvironment.h"

namespace
{
constexpr double HumCm = 100.0;
// Height of the sprung-mass pivot above the ground (roughly the hull centre of gravity) so pitch/roll rock the body about its CG.
constexpr double HumCgZ = 0.90;
constexpr double HumWheelbase = 3.05;

// Wheel hub positions in metres (+X front, +Y right): 0 LR, 1 LF, 2 RR, 3 RF
const FVector HumWheelCoords[4] = {
    FVector(-1.58, -0.981, 0.506),
    FVector( 1.47, -0.981, 0.506),
    FVector(-1.58,  0.981, 0.506),
    FVector( 1.47,  0.981, 0.506),
};

// Shock tower mount points on the hull in metres (struts run from here down to the moving wheel hub)
const FVector HumStrutTopCoords[4] = {
    FVector(-1.58, -0.72, 0.84),
    FVector( 1.47, -0.72, 0.84),
    FVector(-1.58,  0.72, 0.84),
    FVector( 1.47,  0.72, 0.84),
};
constexpr double HumStrutRestCm = 33.4; // 0.84 - 0.506 m
}

void ARiverfrontUnit::BuildHumvee()
{
    auto AddArt = [this](const TCHAR* Name, USceneComponent* Parent, const FTransform& Transform)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Humvee/%s.%s"), Name, Name);
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
        checkf(Mesh, TEXT("Missing Riverfront Humvee mesh %s"), *Path);
        MeshPart(Mesh, nullptr, Transform, Parent);
    };

    // Sprung body: hull, glass, cupola turret and MK 19 all ride on the chassis pivot at the CG height.
    HumveeChassis = Pivot(GetRootComponent(), {0.0, 0.0, HumCgZ});
    const FTransform Lowered(FRotator::ZeroRotator, FVector(0.0, 0.0, -HumCgZ * HumCm));
    AddArt(TEXT("SM_HumveeHull"), HumveeChassis, Lowered);
    AddArt(TEXT("SM_HumveeGlass"), HumveeChassis, Lowered);

    // Unsprung wheels stay on the root so the chassis moves over them: steer pivot -> spin pivot -> wheel mesh
    HumveeWheels.Reset();
    HumveeWheelPivots.Reset();
    HumveeStrutPivots.Reset();
    for (int32 w = 0; w < 4; ++w)
    {
        const double SideSign = HumWheelCoords[w].Y < 0.0 ? -1.0 : 1.0;
        const FTransform Facing(FRotator(0, SideSign < 0 ? 180.0 : 0.0, 0));
        USceneComponent* SteerPivot = Pivot(GetRootComponent(), HumWheelCoords[w]);
        USceneComponent* SpinPivot = Pivot(SteerPivot, FVector::ZeroVector);
        HumveeWheelPivots.Add(SteerPivot);
        HumveeWheels.Add(SpinPivot);
        AddArt(TEXT("SM_HumveeWheel"), SpinPivot, Facing);

        // Visible shock absorber (dark rod + olive coil sleeve) that compresses/extends between hull tower and wheel hub.
        // Pivot scale Z = strut length in metres; children hang down along -Z.
        USceneComponent* StrutPivot = Pivot(HumveeChassis, HumStrutTopCoords[w] - FVector(0.0, 0.0, HumCgZ));
        Part(ERiverShape::Cylinder, "Steel", {0.0, 0.0, -0.5}, {0.050, 0.050, 1.0}, FRotator::ZeroRotator, StrutPivot);
        Part(ERiverShape::Cylinder, "Olive", {0.0, 0.0, -0.34}, {0.088, 0.088, 0.50}, FRotator::ZeroRotator, StrutPivot);
        StrutPivot->SetRelativeScale3D(FVector(1.0, 1.0, HumStrutRestCm / HumCm));
        HumveeStrutPivots.Add(StrutPivot);
    }

    Turret = Pivot(HumveeChassis, {-0.39, 0, 2.485 - HumCgZ});
    HumveeGunMount = Pivot(Turret, {0.19, 0, 0.163});
    BarrelSlide = Pivot(HumveeGunMount, FVector::ZeroVector);
    AddArt(TEXT("SM_HumveeCupola"), Turret, FTransform::Identity);
    AddArt(TEXT("SM_HumveeCupolaGlass"), Turret, FTransform::Identity);
    AddArt(TEXT("SM_HumveeMK19"), BarrelSlide, FTransform::Identity);

    UMaterialInterface* Uniform = Environment->GetSurface("InfantryPaint");
    USceneComponent* Gunner = Pivot(Turret, {-0.37, 0, -0.42});
    MeshPart(Environment->GetInfantryMesh("Torso"), Uniform, FTransform::Identity, Gunner);
    USceneComponent* Head = Pivot(Gunner, {0.018, 0, 0.57});
    MeshPart(Environment->GetInfantryMesh("Head"), Uniform, FTransform::Identity, Head);
    for (const double SideSign : {-1.0, 1.0})
    {
        USceneComponent* Sleeve = Pivot(Gunner, {0.025, SideSign * 0.215, 0.40});
        Sleeve->SetRelativeRotation(FRotator(47, 0, SideSign * 10));
        MeshPart(Environment->GetInfantryMesh("Sleeve"), Uniform, FTransform::Identity, Sleeve);
        USceneComponent* Forearm = Pivot(Gunner, {0.20, SideSign * 0.19, 0.24});
        Forearm->SetRelativeRotation(FRotator(112, 0, 0));
        MeshPart(Environment->GetInfantryMesh("Forearm"), Uniform, FTransform::Identity, Forearm);
    }

    InitVehicleEngineAudio(
        TEXT("/Game/Riverfront/Audio/SW_HumveeEngineLow.SW_HumveeEngineLow"),
        TEXT("/Game/Riverfront/Audio/SW_HumveeEngineHigh.SW_HumveeEngineHigh"),
        HumveeChassis);
}

double ARiverfrontUnit::ComputeHumveeGunPitch(const ARiverfrontUnit& Target) const
{
    if (!HumveeGunMount)
    {
        return 0.0;
    }
    // The 40 mm tracer/grenade arc leaves the muzzle along: (Impact - Muzzle) + (0, 0, ArcRise) per unit of flight (see DrawShotEffects),
    // so the barrel must elevate to atan((dz + ArcRise) / horizontalRange) for the round to visibly depart along the tube.
    constexpr double ArcRiseCm = 2160.0;
    const FVector Pivot = HumveeGunMount->GetComponentLocation();
    const FVector Aim = Target.CombatAimPoint();
    const double HorizCm = FMath::Max(60.0, FVector::Dist2D(Pivot, Aim));
    const double DzCm = Aim.Z - Pivot.Z;
    return FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(DzCm + ArcRiseCm, HorizCm)), 8.0, 62.0);
}

void ARiverfrontUnit::AnimateHumvee(double Now, float DeltaSeconds, const FVector2D& Direction)
{
    const double Dt = FMath::Min(static_cast<double>(DeltaSeconds), 0.05);

    // 1. Independent per-wheel terrain/bump travel on stiff, well-damped hub springs
    const double SpeedNorm = FMath::Clamp(HumveeCurrentSpeed / 10.0, 0.0, 1.3);
    const double CenterGroundZ = Environment ? Environment->SurfaceZ(GroundPosition) : (GetActorLocation().Z / HumCm);
    const FTransform ActorWorld = GetActorTransform();

    double WheelAvgCm = 0.0;
    double FrontMinusRearCm = 0.0;
    double RightMinusLeftCm = 0.0;
    for (int32 w = 0; w < 4; ++w)
    {
        const FVector WheelWorld = ActorWorld.TransformPosition(HumWheelCoords[w] * HumCm);
        const double TerrainDeltaCm = Environment
            ? FMath::Clamp((Environment->SurfaceZ(FVector2D(WheelWorld.X / HumCm, WheelWorld.Y / HumCm)) - CenterGroundZ) * HumCm, -9.0, 9.0)
            : 0.0;
        const bool bFront = HumWheelCoords[w].X > 0.0;
        const bool bRight = HumWheelCoords[w].Y > 0.0;
        const double S = HumveeOdometer + (bFront ? 0.0 : -HumWheelbase);
        const double TrackPhase = bRight ? 0.9 : 0.0;
        const double BumpAmp = 2.5 * SpeedNorm;
        const double RoadBumpCm = BumpAmp * (0.62 * FMath::Sin(S * 1.55 + TrackPhase) + 0.38 * FMath::Sin(S * 3.60 - TrackPhase * 1.4));
        const double TargetTravelCm = FMath::Clamp(TerrainDeltaCm + RoadBumpCm, -7.5, 8.5);
        // Stiff unsprung hub spring-damper (wn ~17 rad/s, zeta ~0.8: tracks terrain, no ringing)
        const double WheelAccel = 300.0 * (TargetTravelCm - HumveeWheelTravel[w]) - 27.0 * HumveeWheelTravelVel[w];
        HumveeWheelTravelVel[w] += WheelAccel * Dt;
        HumveeWheelTravel[w] = FMath::Clamp(HumveeWheelTravel[w] + HumveeWheelTravelVel[w] * Dt, -8.0, 8.5);
        WheelAvgCm += HumveeWheelTravel[w] * 0.25;
        FrontMinusRearCm += (bFront ? 0.5 : -0.5) * HumveeWheelTravel[w];
        RightMinusLeftCm += (bRight ? 0.5 : -0.5) * HumveeWheelTravel[w];
    }

    // 2. Sprung hull on firm spring-dampers: accel squats the tail, braking dives the nose, cornering leans the body, bumps heave it
    const double EqPitch = FMath::Clamp(HumveeLongAccel * 0.62, -3.8, 3.2) + FMath::Clamp(FrontMinusRearCm * 0.30, -2.4, 2.4);
    const double EqRoll = FMath::Clamp(-HumveeLatAccel * 0.62, -4.2, 4.2) + FMath::Clamp(-RightMinusLeftCm * 0.36, -2.8, 2.8);
    const double IdleVibCm = 0.18 * FMath::Sin(Now * 31.0) * (1.0 - FMath::Min(1.0, SpeedNorm));
    const double EqHeaveCm = WheelAvgCm * 0.50 - FMath::Abs(HumveeLongAccel) * 0.28 + IdleVibCm;

    // Heavy utility vehicle: wn ~8-9.5 rad/s, zeta ~0.6 -> one small rebound then settled
    const double PitchAcc = 70.0 * (EqPitch - HumveePitchCurrent) - 10.4 * HumveePitchVel;
    HumveePitchVel += PitchAcc * Dt;
    HumveePitchCurrent = FMath::Clamp(HumveePitchCurrent + HumveePitchVel * Dt, -6.0, 6.0);

    const double RollAcc = 78.0 * (EqRoll - HumveeRollCurrent) - 11.2 * HumveeRollVel;
    HumveeRollVel += RollAcc * Dt;
    HumveeRollCurrent = FMath::Clamp(HumveeRollCurrent + HumveeRollVel * Dt, -6.5, 6.5);

    const double HeaveAcc = 90.0 * (EqHeaveCm - HumveeHeaveCurrent) - 12.4 * HumveeHeaveVel;
    HumveeHeaveVel += HeaveAcc * Dt;
    HumveeHeaveCurrent = FMath::Clamp(HumveeHeaveCurrent + HumveeHeaveVel * Dt, -8.0, 8.0);

    if (HumveeChassis)
    {
        HumveeChassis->SetRelativeLocation(FVector(0.0, 0.0, HumCgZ * HumCm + HumveeHeaveCurrent));
        HumveeChassis->SetRelativeRotation(FRotator(HumveePitchCurrent, 0.0, HumveeRollCurrent));
    }

    // 3. Front-wheel steering
    double TargetSteer = 0.0;
    if (!Direction.IsNearlyZero() && HumveeCurrentSpeed > 0.15)
    {
        const double DesiredYaw = FVector(Direction.X, Direction.Y, 0.0).Rotation().Yaw;
        TargetSteer = FMath::Clamp(FRotator::NormalizeAxis(DesiredYaw - GetActorRotation().Yaw) * 1.1, -28.0, 28.0);
    }
    HumveeSteerAngle = FMath::FInterpTo(HumveeSteerAngle, TargetSteer, Dt, 7.5);

    // 4. Wheel hub articulation + live shock absorber compression
    for (int32 w = 0; w < 4 && w < HumveeWheelPivots.Num(); ++w)
    {
        const bool bFront = HumWheelCoords[w].X > 0.0;
        const FVector HubLocalCm = HumWheelCoords[w] * HumCm + FVector(0.0, 0.0, HumveeWheelTravel[w]);
        if (HumveeWheelPivots[w])
        {
            HumveeWheelPivots[w]->SetRelativeLocation(HubLocalCm);
            HumveeWheelPivots[w]->SetRelativeRotation(FRotator(0.0, bFront ? HumveeSteerAngle : 0.0, 0.0));
        }
        if (HumveeWheels.IsValidIndex(w) && HumveeWheels[w])
        {
            HumveeWheels[w]->SetRelativeRotation(FRotator(HumveeWheelPitch, 0.0, 0.0));
        }
        if (HumveeStrutPivots.IsValidIndex(w) && HumveeStrutPivots[w] && HumveeChassis)
        {
            const FVector TopActor = HumveeChassis->GetRelativeTransform().TransformPosition(
                (HumStrutTopCoords[w] - FVector(0.0, 0.0, HumCgZ)) * HumCm);
            const FVector HubActor(HubLocalCm.X, HumStrutTopCoords[w].Y * HumCm, HubLocalCm.Z);
            const FVector UpAxis = TopActor - HubActor;
            const double LenCm = FMath::Clamp(UpAxis.Size(), 20.0, 48.0);
            if (!UpAxis.IsNearlyZero())
            {
                HumveeStrutPivots[w]->SetWorldRotation(FRotationMatrix::MakeFromZ(ActorWorld.TransformVectorNoScale(UpAxis)).ToQuat());
            }
            HumveeStrutPivots[w]->SetRelativeScale3D(FVector(1.0, 1.0, LenCm / HumCm));
        }
    }

    // 5. Turret traverse, MK 19 elevation, barrel recoil, and engine audio
    AnimateVehicle(Now, DeltaSeconds);
    UpdateVehicleEngineAudio(SpeedNorm, HumveeLongAccel, IsAlive(), DeltaSeconds);
}
