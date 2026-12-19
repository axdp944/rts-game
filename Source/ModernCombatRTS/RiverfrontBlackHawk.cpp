#include "RiverfrontUnit.h"

#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RiverfrontEnvironment.h"

namespace
{
constexpr double BlackHawkCm = 100.0;
constexpr double BlackHawkCruiseAltitude = 6.5;
constexpr double BlackHawkDoorOpenSlideM = -2.18;
constexpr double BlackHawkDoorClosedX = 0.76;
constexpr double BlackHawkBoardingRadiusM = 5.5;
}

void ARiverfrontUnit::BuildBlackHawk()
{
    auto AddArt = [this](const TCHAR* Name, USceneComponent* Parent, const FTransform& Transform)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/BlackHawk/%s.%s"), Name, Name);
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
        checkf(Mesh, TEXT("Missing Riverfront Black Hawk mesh %s"), *Path);
        MeshPart(Mesh, nullptr, Transform, Parent);
    };

    BlackHawkAltitude = BlackHawkCruiseAltitude;
    BlackHawkBody = Pivot(GetRootComponent(), {0.0, 0.0, BlackHawkAltitude});

    // Unreal glTF import maps Blender right-handed (X, Y, Z) -> Unreal left-handed (X, -Y, Z).
    AddArt(TEXT("SM_BlackHawkHull"), BlackHawkBody, FTransform::Identity);

    BlackHawkMainRotor = Pivot(BlackHawkBody, {0.60, 0.0, 3.94});
    AddArt(TEXT("SM_BlackHawkMainRotor"), BlackHawkMainRotor, FTransform::Identity);

    // 20-degree canted tail rotor on starboard side (+Y in Unreal left-handed space)
    BlackHawkTailRotor = Pivot(BlackHawkBody, {-8.86, 0.34, 3.96});
    BlackHawkTailRotor->SetRelativeRotation(FRotator(0.0, 0.0, -20.0));
    AddArt(TEXT("SM_BlackHawkTailRotor"), BlackHawkTailRotor, FTransform::Identity);

    // Sliding troop doors — closed by default at X = 0.76 m; slide aft by -2.18 m to open
    BlackHawkPortDoor = Pivot(BlackHawkBody, {BlackHawkDoorClosedX, -1.16, 1.48});
    AddArt(TEXT("SM_BlackHawkDoorPort"), BlackHawkPortDoor, FTransform::Identity);

    BlackHawkStarboardDoor = Pivot(BlackHawkBody, {BlackHawkDoorClosedX, 1.16, 1.48});
    AddArt(TEXT("SM_BlackHawkDoorStarboard"), BlackHawkStarboardDoor, FTransform::Identity);

    // Dual M134 7.62 mm Miniguns in forward gunner windows
    BlackHawkPortMinigun = Pivot(BlackHawkBody, {2.36, -1.24, 1.38});
    BlackHawkPortMinigun->SetRelativeRotation(FRotator(-5.7, -90.0, 0.0));
    AddArt(TEXT("SM_BlackHawkMinigunPort"), BlackHawkPortMinigun, FTransform::Identity);

    BlackHawkStarboardMinigun = Pivot(BlackHawkBody, {2.36, 1.24, 1.38});
    BlackHawkStarboardMinigun->SetRelativeRotation(FRotator(-5.7, 90.0, 0.0));
    AddArt(TEXT("SM_BlackHawkMinigunStarboard"), BlackHawkStarboardMinigun, FTransform::Identity);
}

bool ARiverfrontUnit::CanEmbark(const ARiverfrontUnit& Squad) const
{
    return IsBlackHawk() && IsAlive() && Squad.IsInfantry() && Squad.IsAlive() && Squad.Side == Side
        && !Squad.IsEmbarked() && !EmbarkedSquad.IsValid();
}

bool ARiverfrontUnit::OrderEmbark(ARiverfrontUnit& Squad)
{
    if (!CanEmbark(Squad))
    {
        return false;
    }
    StopOrders();
    PendingBoardingSquad = &Squad;
    bBlackHawkPendingUnload = false;
    Squad.OrderMove(GroundPosition);
    return true;
}

bool ARiverfrontUnit::OrderUnload()
{
    if (!IsBlackHawk() || !IsAlive() || !EmbarkedSquad.IsValid())
    {
        return false;
    }
    PendingBoardingSquad.Reset();
    bBlackHawkPendingUnload = true;
    return true;
}

bool ARiverfrontUnit::OrderCasevac(ARiverfrontUnit& CasualtySquad)
{
    if (!IsBlackHawk() || !IsAlive() || Side != CasualtySquad.Side || !CasualtySquad.HasUnrecoveredCasualties())
    {
        return false;
    }
    StopOrders();
    CasevacHomePos = GroundPosition;
    CasevacTargetSquad = &CasualtySquad;
    bCasevacReturning = false;
    CasevacLoadStartAt = -10.0;
    const FVector2D Perim = CasualtySquad.IsInCasualtyPerimeter()
        ? CasualtySquad.GetCasualtyPerimeterCenter() : CasualtySquad.GetGroundPosition();
    const FVector2D BaseDir = (GroundPosition - Perim).GetSafeNormal();
    const FVector2D ApproachDir = BaseDir.IsNearlyZero() ? FVector2D(-1.0, 0.0) : BaseDir;
    CasevacLZ = Perim;
    static constexpr double ProbeAngles[] = {0.0, 35.0, -35.0, 75.0, -75.0, 120.0, -120.0, 180.0};
    for (double Ang : ProbeAngles)
    {
        const FVector2D Cand = Perim + ApproachDir.GetRotated(Ang) * 4.5;
        if (!Environment || Environment->CanMoveTo(Cand, 0.9f))
        {
            CasevacLZ = Cand;
            break;
        }
    }
    PlanMove(CasevacLZ);
    ++OrderRevision;
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_CASEVAC_DISPATCHED bird=%s squad=%s lz=(%.1f,%.1f) perim=(%.1f,%.1f)"),
        *Callsign, *CasualtySquad.GetCallsign(), CasevacLZ.X, CasevacLZ.Y, Perim.X, Perim.Y);
    return true;
}

void ARiverfrontUnit::SetEmbarked(bool bInEmbarked, FVector2D DeployPosition)
{
    bEmbarked = bInEmbarked;
    if (bEmbarked)
    {
        StopOrders();
        SetActorHiddenInGame(true);
        SetActorTickEnabled(false);
    }
    else
    {
        GroundPosition = DeployPosition;
        TeamAnchors[0] = DeployPosition;
        TeamAnchors[1] = DeployPosition;
        for (FRiverfrontSoldierVisual& S : Soldiers)
        {
            S.bWorldLocomotionInit = false;
            S.WorldVel = FVector2D::ZeroVector;
        }
        SetActorLocation(FVector(GroundPosition.X, GroundPosition.Y, Environment->SurfaceZ(GroundPosition)) * BlackHawkCm);
        SetActorHiddenInGame(false);
        SetActorTickEnabled(true);
    }
}

void ARiverfrontUnit::CompleteEmbark(ARiverfrontUnit& Squad, double Now)
{
    if (!CanEmbark(Squad))
    {
        PendingBoardingSquad.Reset();
        return;
    }
    EmbarkedSquad = &Squad;
    PendingBoardingSquad.Reset();
    Squad.SetEmbarked(true);
    BlackHawkDoorHoldUntil = Now + 1.0;
}

void ARiverfrontUnit::CompleteUnload(double Now)
{
    bBlackHawkPendingUnload = false;
    ARiverfrontUnit* Squad = EmbarkedSquad.Get();
    EmbarkedSquad.Reset();
    if (!Squad || !Squad->IsAlive())
    {
        return;
    }
    const FVector Right = GetActorRightVector();
    const FVector2D Offset = FVector2D(Right.X, Right.Y).GetSafeNormal() * 4.2;
    Squad->SetEmbarked(false, GroundPosition + Offset);
    BlackHawkDoorHoldUntil = Now + 1.25;
}

void ARiverfrontUnit::EmergencyDisembark()
{
    ARiverfrontUnit* Squad = EmbarkedSquad.Get();
    EmbarkedSquad.Reset();
    PendingBoardingSquad.Reset();
    bBlackHawkPendingUnload = false;
    if (!Squad || !Squad->IsAlive())
    {
        return;
    }
    Squad->SetEmbarked(false, GroundPosition + FVector2D(3.5, 0.0));
    const int32 CrashDamage = FMath::Max(1, FMath::RoundToInt(Squad->Combat.MaxHealth * 0.40f));
    Squad->TakeVolleyDamage(CrashDamage, nullptr);
}

FVector ARiverfrontUnit::FireBlackHawkVisual(const ARiverfrontUnit& Target, double Now)
{
    LastFiredAt = Now;
    const FVector2D Heading = Target.GroundPosition - GroundPosition;
    const double WorldYaw = FVector(Heading.X, Heading.Y, 0.0).Rotation().Yaw;
    const double RelYaw = FRotator::NormalizeAxis(WorldYaw - GetActorRotation().Yaw);
    // In Unreal left-handed coordinates, +Yaw is starboard (right), -Yaw is port (left).
    const bool bUseStarboard = RelYaw >= 0.0;
    USceneComponent* Gun = bUseStarboard ? BlackHawkStarboardMinigun : BlackHawkPortMinigun;
    if (bUseStarboard)
    {
        BlackHawkStarboardGunYaw = FMath::Clamp(RelYaw, 25.0, 155.0);
        if (Gun)
        {
            Gun->SetRelativeRotation(FRotator(-12.0, BlackHawkStarboardGunYaw, 0.0));
        }
    }
    else
    {
        BlackHawkPortGunYaw = FMath::Clamp(RelYaw, -155.0, -25.0);
        if (Gun)
        {
            Gun->SetRelativeRotation(FRotator(-12.0, BlackHawkPortGunYaw, 0.0));
        }
    }
    if (!Gun)
    {
        return GetActorLocation() + FVector(0.0, 0.0, BlackHawkAltitude * BlackHawkCm);
    }
    // M134 muzzle sits ~74 cm along the gun's forward (+X) axis
    return Gun->GetComponentTransform().TransformPosition(FVector(74.0, 0.0, 2.0));
}

void ARiverfrontUnit::AnimateBlackHawk(double Now, float DeltaSeconds, const FVector2D& Direction)
{
    if (!BlackHawkBody)
    {
        return;
    }

    // Continuous main and 20-deg canted tail rotor rotation
    BlackHawkMainRotorYaw = FMath::Fmod(BlackHawkMainRotorYaw + DeltaSeconds * 760.0, 360.0);
    BlackHawkTailRotorAngle = FMath::Fmod(BlackHawkTailRotorAngle + DeltaSeconds * 1650.0, 360.0);
    if (BlackHawkMainRotor)
    {
        BlackHawkMainRotor->SetRelativeRotation(FRotator(0.0, BlackHawkMainRotorYaw, 0.0));
    }
    if (BlackHawkTailRotor)
    {
        BlackHawkTailRotor->SetRelativeRotation(FRotator(BlackHawkTailRotorAngle, 0.0, -20.0));
    }

    // Check boarding squad status
    ARiverfrontUnit* Boarding = PendingBoardingSquad.Get();
    if (Boarding && (!Boarding->IsAlive() || Boarding->IsEmbarked()))
    {
        PendingBoardingSquad.Reset();
        Boarding = nullptr;
    }

    // Check active Hot-LZ CASEVAC mission state
    ARiverfrontUnit* CasevacSq = CasevacTargetSquad.Get();
    if (CasevacSq && !CasevacSq->HasUnrecoveredCasualties())
    {
        CasevacTargetSquad.Reset();
        CasevacSq = nullptr;
        bCasevacReturning = true;
        BlackHawkDoorHoldUntil = Now + 0.8;
    }
    bool bCasevacAtLZ = false;
    if (CasevacSq)
    {
        const FVector2D Perim = CasevacSq->IsInCasualtyPerimeter()
            ? CasevacSq->GetCasualtyPerimeterCenter() : CasevacSq->GetGroundPosition();
        const double DistToLZ = FVector2D::Distance(GroundPosition, CasevacLZ);
        const double DistToPerim = FVector2D::Distance(GroundPosition, Perim);
        if (DistToLZ <= 2.5 || DistToPerim <= 9.5)
        {
            StopMoving();
            bCasevacAtLZ = true;
            // Pause casualty bleedout / Golden Hour expiration while Dustoff is actively landing/loading on the LZ!
            CasevacSq->HoldCasualtyTimersDuringEvac(DeltaSeconds);
        }
        else if (!IsMoving())
        {
            const FVector2D Dir = (GroundPosition - Perim).GetSafeNormal();
            CasevacLZ = Perim + (Dir.IsNearlyZero() ? FVector2D(-1.0, 0.0) : Dir) * 4.5;
            if (Environment && !Environment->CanMoveTo(CasevacLZ, 0.9f))
            {
                CasevacLZ = Perim;
            }
            PlanMove(CasevacLZ);
        }
    }

    const bool bNeedsLanding = (Boarding != nullptr) || bBlackHawkPendingUnload || bCasevacAtLZ || (Now < BlackHawkDoorHoldUntil);
    const double TargetAlt = bNeedsLanding ? 0.0 : BlackHawkCruiseAltitude;
    BlackHawkAltitude = FMath::FInterpTo(BlackHawkAltitude, TargetAlt, DeltaSeconds, bNeedsLanding ? 3.0 : 2.2);

    // Open sliding troop doors ONLY when near ground for embark/disembark/CASEVAC; keep closed in flight!
    const bool bWantDoorsOpen = bNeedsLanding && BlackHawkAltitude < 0.85;
    BlackHawkDoorSlide = FMath::FInterpTo(BlackHawkDoorSlide, bWantDoorsOpen ? 1.0 : 0.0, DeltaSeconds, 3.6);
    const double DoorX = (BlackHawkDoorClosedX + BlackHawkDoorSlide * BlackHawkDoorOpenSlideM) * BlackHawkCm;
    if (BlackHawkPortDoor)
    {
        BlackHawkPortDoor->SetRelativeLocation(FVector(DoorX, -116.0, 148.0));
    }
    if (BlackHawkStarboardDoor)
    {
        BlackHawkStarboardDoor->SetRelativeLocation(FVector(DoorX, 116.0, 148.0));
    }

    // Complete embark, unload, or Hot-LZ CASEVAC casualty extraction once on ground with doors open!
    if (BlackHawkAltitude < 0.50 && BlackHawkDoorSlide > 0.65)
    {
        if (bCasevacAtLZ && CasevacSq)
        {
            if (CasevacLoadStartAt < 0.0)
            {
                CasevacLoadStartAt = Now;
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_CASEVAC_LZ_TOUCHDOWN bird=%s squad=%s"), *Callsign, *CasevacSq->GetCallsign());
            }
            else if ((Now - CasevacLoadStartAt) >= 1.8)
            {
                const int32 Extracted = CasevacSq->EvacuateCasualties(Now);
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_CASEVAC_COMPLETE bird=%s squad=%s extracted=%d"),
                    *Callsign, *CasevacSq->GetCallsign(), Extracted);
                CasevacTargetSquad.Reset();
                CasevacLoadStartAt = -10.0;
                bCasevacReturning = true;
                BlackHawkDoorHoldUntil = Now + 0.8;
            }
        }
        else if (bBlackHawkPendingUnload)
        {
            CompleteUnload(Now);
        }
        else if (Boarding && FVector2D::Distance(Boarding->GetGroundPosition(), GroundPosition) <= BlackHawkBoardingRadiusM)
        {
            CompleteEmbark(*Boarding, Now);
        }
    }

    // After CASEVAC lift-off back to cruise altitude, fly back to staging base!
    if (bCasevacReturning && BlackHawkAltitude >= BlackHawkCruiseAltitude * 0.80)
    {
        if (FVector2D::Distance(GroundPosition, CasevacHomePos) > 4.0)
        {
            if (!IsMoving())
            {
                PlanMove(CasevacHomePos);
            }
        }
        else
        {
            bCasevacReturning = false;
        }
    }

    // Keep embarked squad coordinates synced with transport
    if (ARiverfrontUnit* Carried = EmbarkedSquad.Get())
    {
        Carried->GroundPosition = GroundPosition;
    }

    // Forward flight pitch and gentle hover bob
    const double TargetPitch = !Direction.IsNearlyZero() ? -6.5 : 0.0;
    BlackHawkPitch = FMath::FInterpTo(BlackHawkPitch, TargetPitch, DeltaSeconds, 3.2);
    const double HoverBob = BlackHawkAltitude > 1.0 ? 0.14 * FMath::Sin(Now * 2.1) : 0.0;
    BlackHawkBody->SetRelativeLocation(FVector(0.0, 0.0, (BlackHawkAltitude + HoverBob) * BlackHawkCm));
    BlackHawkBody->SetRelativeRotation(FRotator(BlackHawkPitch, 0.0, 0.0));

    // Return M134 door guns gently to outboard ready arcs when not actively firing
    if (Now - LastFiredAt > 1.6)
    {
        BlackHawkPortGunYaw = FMath::FInterpTo(BlackHawkPortGunYaw, -90.0, DeltaSeconds, 3.0);
        BlackHawkStarboardGunYaw = FMath::FInterpTo(BlackHawkStarboardGunYaw, 90.0, DeltaSeconds, 3.0);
        if (BlackHawkPortMinigun)
        {
            BlackHawkPortMinigun->SetRelativeRotation(FRotator(-5.7, BlackHawkPortGunYaw, 0.0));
        }
        if (BlackHawkStarboardMinigun)
        {
            BlackHawkStarboardMinigun->SetRelativeRotation(FRotator(-5.7, BlackHawkStarboardGunYaw, 0.0));
        }
    }
}
