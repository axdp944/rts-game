#include "RiverfrontGame.h"

#include "AudioMixerBlueprintLibrary.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontUnit.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace
{
constexpr double MortarCentimetresPerMetre = 100.0;
constexpr double MortarInitialLaySec = 1.10;
constexpr double MortarRelayCooldownSec = 3.0;
constexpr int32 MortarRoundDamage = 34;
}

ARiverfrontUnit* ARiverfrontController::ResolveActiveMortar(const ARiverfrontUnit* Preferred) const
{
    if (Preferred && Preferred->IsAlive() && Preferred->IsMortar())
    {
        return const_cast<ARiverfrontUnit*>(Preferred);
    }
    if (Selected && Selected->IsAlive() && Selected->IsMortar())
    {
        return Selected.Get();
    }
    if (MortarSection && MortarSection->IsAlive() && MortarSection->IsMortar())
    {
        return MortarSection.Get();
    }
    for (ARiverfrontUnit* Unit : Units)
    {
        if (Unit && Unit->IsAlive() && Unit->IsMortar() && Unit->GetSide() == ERiverfrontSide::Allied)
        {
            return Unit;
        }
    }
    return nullptr;
}

bool ARiverfrontController::HasFriendlyInMortarZone(FVector2D Point, double Radius) const
{
    const ARiverfrontUnit* Mortar = ResolveActiveMortar();
    const ERiverfrontSide Side = Mortar ? Mortar->GetSide() : ERiverfrontSide::Allied;
    const double RadiusSq = FMath::Square(Radius);
    return Units.ContainsByPredicate([Side, Point, RadiusSq](const ARiverfrontUnit* Unit)
    {
        return Unit && Unit->IsAlive() && !Unit->IsEmbarked() && !Unit->IsAircraft()
            && Unit->GetSide() == Side
            && FVector2D::DistSquared(Unit->GetGroundPosition(), Point) <= RadiusSq;
    });
}

void ARiverfrontController::ToggleSelectedMortarDeploy()
{
    if (bOperational || bEncounterEnded || !Selected || !Selected->IsMortar())
    {
        return;
    }
    bMortarAreaOrderMode = false;
    bMortarTargetedOrderMode = false;
    CancelMortarMission();
    FString DeployMsg;
    if (Selected->ToggleMortarDeploy(GetWorld()->GetTimeSeconds(), DeployMsg))
    {
        Notice = DeployMsg;
    }
}

void ARiverfrontController::ToggleMortarAreaOrderMode()
{
    if (bOperational || bEncounterEnded || !Selected || !Selected->IsMortar())
    {
        bMortarAreaOrderMode = false;
        return;
    }
    if (bMortarAreaOrderMode)
    {
        bMortarAreaOrderMode = false;
        Notice.Reset();
        return;
    }
    if (!Selected->IsMortarDeployed())
    {
        Notice = Selected->GetMortarDeployState() == EMortarDeployState::Deploying
            ? FString::Printf(TEXT("Mortars deploying (%.0fs left) — wait until tubes are ready."), Selected->GetMortarTransitionRemainingSec())
            : TEXT("Mortars are packed — click [U] Deploy (20s) before calling fire.");
        return;
    }
    if (MortarAmmo <= 0)
    {
        Notice = TEXT("Mortar section is out of rounds.");
        return;
    }
    bSandboxPlacing = false;
    bSandboxPlacingWall = false;
    bSandboxPlacingConcealment = false;
    bBoundOrderMode = false;
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    bSuppressOrderMode = false;
    bAT4OrderMode = false;
    bCASZoneOrderMode = false;
    bMortarTargetedOrderMode = false;
    bMortarAreaOrderMode = true;
    Notice = FString::Printf(
        TEXT("Mortar Area Fire (%.0f-%.0fm range, %.0fm dispersion, %d rds) — click target area or suspected location (RMB/Esc cancels)"),
        RiverfrontMortarMinRange, RiverfrontMortarMaxRange, RiverfrontMortarAreaDispersion, RiverfrontMortarAreaRounds);
}

void ARiverfrontController::ToggleMortarTargetedOrderMode()
{
    if (bOperational || bEncounterEnded || !Selected || !Selected->IsMortar())
    {
        bMortarTargetedOrderMode = false;
        return;
    }
    if (bMortarTargetedOrderMode)
    {
        bMortarTargetedOrderMode = false;
        Notice.Reset();
        return;
    }
    if (!Selected->IsMortarDeployed())
    {
        Notice = Selected->GetMortarDeployState() == EMortarDeployState::Deploying
            ? FString::Printf(TEXT("Mortars deploying (%.0fs left) — wait until tubes are ready."), Selected->GetMortarTransitionRemainingSec())
            : TEXT("Mortars are packed — click [U] Deploy (20s) before calling fire.");
        return;
    }
    if (MortarAmmo <= 0)
    {
        Notice = TEXT("Mortar section is out of rounds.");
        return;
    }
    bSandboxPlacing = false;
    bSandboxPlacingWall = false;
    bSandboxPlacingConcealment = false;
    bBoundOrderMode = false;
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    bSuppressOrderMode = false;
    bAT4OrderMode = false;
    bCASZoneOrderMode = false;
    bMortarAreaOrderMode = false;
    bMortarTargetedOrderMode = true;
    Notice = FString::Printf(
        TEXT("Mortar Targeted Area (%.0f-%.0fm range, %.0fm tight dispersion, %d rds) — click exact position (RMB/Esc cancels)"),
        RiverfrontMortarMinRange, RiverfrontMortarMaxRange, RiverfrontMortarTargetedDispersion, RiverfrontMortarTargetedRounds);
}

bool ARiverfrontController::RequestMortarFire(FVector2D Point, ERiverfrontMortarFireKind FireKind,
    ARiverfrontUnit* TargetUnit, const ARiverfrontUnit* Requester)
{
    bMortarAreaOrderMode = false;
    bMortarTargetedOrderMode = false;
    ARiverfrontUnit* Mortar = ResolveActiveMortar();
    if (!Mortar || bOperational || bEncounterEnded || !Environment)
    {
        Notice = TEXT("Mortar support is unavailable.");
        return false;
    }
    MortarSection = Mortar;
    const double Now = GetWorld()->GetTimeSeconds();
    if (!Mortar->IsMortarDeployed())
    {
        if (Mortar->GetMortarDeployState() == EMortarDeployState::Deploying)
        {
            Notice = FString::Printf(TEXT("Mortar deploying (%.0fs left) — wait until tubes are set."), Mortar->GetMortarTransitionRemainingSec());
        }
        else if (Mortar->GetMortarDeployState() == EMortarDeployState::Undeploying)
        {
            Notice = FString::Printf(TEXT("Mortar undeploying (%.0fs left) — click [U] Deploy to re-establish pit."), Mortar->GetMortarTransitionRemainingSec());
        }
        else
        {
            Notice = TEXT("Mortar is packed for transport — click [U] Deploy (20s) to fire.");
        }
        return false;
    }
    if (MortarAmmo <= 0)
    {
        Notice = TEXT("Mortar section is out of rounds.");
        return false;
    }
    if (MortarMission.Phase != EMortarMissionPhase::Idle || Now < MortarNextRequestAt)
    {
        Notice = TEXT("Mortar section is executing a fire mission — wait for tubes to clear.");
        return false;
    }
    if (!Environment->GetPlayableBounds().IsInside(Point))
    {
        Notice = TEXT("Target point is outside the playable valley.");
        return false;
    }
    const double DistM = FVector2D::Distance(Mortar->GetGroundPosition(), Point) * RiverfrontTacticalMetresPerUnit;
    if (DistM < RiverfrontMortarMinRange)
    {
        Notice = FString::Printf(TEXT("Target too close for mortar arc (%.0fm < %.0fm min)."), DistM, RiverfrontMortarMinRange);
        return false;
    }
    if (DistM > RiverfrontMortarMaxRange)
    {
        Notice = FString::Printf(TEXT("Target out of mortar range (%.0fm > %.0fm max)."), DistM, RiverfrontMortarMaxRange);
        return false;
    }

    const bool bWideArea = (FireKind == ERiverfrontMortarFireKind::AreaFire);
    const double DispersionM = bWideArea ? RiverfrontMortarAreaDispersion : RiverfrontMortarTargetedDispersion;
    const int32 DesiredRounds = bWideArea ? RiverfrontMortarAreaRounds : RiverfrontMortarTargetedRounds;
    const int32 SalvoRounds = FMath::Min(MortarAmmo, DesiredRounds);

    // Select one of the 10 full 6-element Call-for-Fire dialogues (Viper 6 <-> Steel Rain)
    const int32 DialogueIndex = SelectNextMortarDialogue();
    ClearQueuedMortarRadio(Now);
    QueueMortarRadioEvent(EMortarRadioEvent::ObsID, DialogueIndex, Now);
    QueueMortarRadioEvent(EMortarRadioEvent::FdcID, DialogueIndex, Now);
    QueueMortarRadioEvent(EMortarRadioEvent::ObsGrid, DialogueIndex, Now);
    QueueMortarRadioEvent(EMortarRadioEvent::FdcGrid, DialogueIndex, Now);
    QueueMortarRadioEvent(EMortarRadioEvent::ObsDesc, DialogueIndex, Now);
    QueueMortarRadioEvent(EMortarRadioEvent::FdcDesc, DialogueIndex, Now);
    QueueMortarRadioEvent(EMortarRadioEvent::FdcMTO, DialogueIndex, Now);
    const double MtoDoneAt = QueueMortarRadioEvent(EMortarRadioEvent::ObsMTO, DialogueIndex, Now);

    const int32 LeadTube = FMath::RandBool() ? 0 : 1;
    const int32 TrailTube = 1 - LeadTube;

    MortarMission = {};
    MortarMission.TargetUnit = (FireKind == ERiverfrontMortarFireKind::Unit) ? TargetUnit : nullptr;
    MortarMission.Point = Point;
    MortarMission.FireKind = FireKind;
    MortarMission.Phase = EMortarMissionPhase::CallForFire;
    MortarMission.DispersionRadius = DispersionM;
    MortarMission.DialogueIndex = DialogueIndex;
    MortarMission.TubeNextFireAt[LeadTube] = MtoDoneAt + 0.25;
    MortarMission.TubeNextFireAt[TrailTube] = MortarMission.TubeNextFireAt[LeadTube] + 999.0; // Holds until FFE after adjustment impact
    MortarMission.LastAnyTubeFiredAt = Now - RiverfrontMortarMinTubeStagger;
    MortarMission.RoundsRemaining = SalvoRounds;
    MortarMission.RoundsTotal = SalvoRounds;
    MortarMission.RoundsFired = 0;
    MortarMission.Id = ++NextMortarMissionId;

    const bool bDangerClose = HasFriendlyInMortarZone(Point, DispersionM + 2.0);
    const TCHAR* KindLabel = (FireKind == ERiverfrontMortarFireKind::Unit) ? TEXT("UNIT BARRAGE")
        : (bWideArea ? TEXT("AREA FIRE") : TEXT("TARGETED AREA"));
    Notice = bDangerClose
        ? FString::Printf(TEXT("DANGER CLOSE! Call for Fire (%s, %d rds, %.0fm spread, %.0fm range) — friendlies near zone!"),
            KindLabel, SalvoRounds, DispersionM, DistM)
        : FString::Printf(TEXT("Call for Fire initiated (%s, %d rds, %.0fm range) — Viper 6 transmitting coordinates to Steel Rain."),
            KindLabel, SalvoRounds, DistM);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_REQUEST kind=%d cff=M%02d rounds=%d dist=%.0fm spread=%.1fm x=%.1f y=%.1f"),
        static_cast<int32>(FireKind), DialogueIndex + 1, SalvoRounds, DistM, DispersionM, Point.X, Point.Y);
    return true;
}

void ARiverfrontController::CancelMortarMission()
{
    if (MortarMission.Id == 0 && MortarMission.Phase == EMortarMissionPhase::Idle)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    const int32 ActiveDialogue = MortarMission.DialogueIndex;
    const bool bWasActive = (MortarMission.Phase != EMortarMissionPhase::Idle);
    ClearQueuedMortarRadio(Now);
    if (bWasActive)
    {
        QueueMortarRadioEvent(EMortarRadioEvent::Cancel, ActiveDialogue, Now);
    }
    MortarMission = {};
}

void ARiverfrontController::UpdateMortarMission(double Now)
{
    ARiverfrontUnit* Mortar = ResolveActiveMortar();
    if (!Mortar)
    {
        CancelMortarMission();
        return;
    }
    MortarSection = Mortar;
    if (MortarMission.Phase == EMortarMissionPhase::Idle)
    {
        return;
    }
    if (!Mortar->IsMortarReady(Now))
    {
        CancelMortarMission();
        return;
    }

    // Track updated unit position while target is visible / fresh
    ARiverfrontUnit* TargetUnit = MortarMission.TargetUnit.Get();
    if (TargetUnit && TargetUnit->IsAlive() && !TargetUnit->IsEmbarked())
    {
        const FRiverfrontIntelContact* Contact = EnemyIntel.Find(TargetUnit);
        if (!bFogOfWarEnabled || !Contact || Contact->State == ERiverfrontContact::Spotted)
        {
            MortarMission.Point = TargetUnit->GetGroundPosition();
        }
        else if (Contact->IsFresh(Now))
        {
            MortarMission.Point = Contact->LastKnownPos;
        }
    }

    // Phase 1 -> 2: MTO complete, launch 1 spotting/adjustment round and announce "Shot"
    if (MortarMission.Phase == EMortarMissionPhase::CallForFire)
    {
        const int32 LeadTube = (MortarMission.TubeNextFireAt[0] <= MortarMission.TubeNextFireAt[1]) ? 0 : 1;
        if (Now < MortarMission.TubeNextFireAt[LeadTube])
        {
            return;
        }
        const bool bIsAdjustRound = (MortarMission.RoundsRemaining > 1);
        const double AdjustMinSpread = bIsAdjustRound ? 6.0 : 0.0;
        const double AdjustMaxSpread = bIsAdjustRound ? FMath::Max(MortarMission.DispersionRadius, 11.0) : MortarMission.DispersionRadius;
        const double FlightSec = LaunchMortarRound(*Mortar, MortarMission.Point, AdjustMaxSpread, TargetUnit, LeadTube, Now, AdjustMinSpread);
        Mortar->RecordMortarTubeShot(LeadTube, Now);
        MortarMission.LastAnyTubeFiredAt = Now;
        ++MortarMission.RoundsFired;
        --MortarMission.RoundsRemaining;
        MortarAmmo = FMath::Max(0, MortarAmmo - 1);
        bOppositionAlerted = true;
        MortarMission.AdjustmentImpactAt = Now + FlightSec;
        MortarMission.Phase = bIsAdjustRound ? EMortarMissionPhase::AdjustmentInFlight : EMortarMissionPhase::AwaitingImpact;

        QueueMortarRadioEvent(EMortarRadioEvent::FdcShot, MortarMission.DialogueIndex, Now + 0.05);
        QueueMortarRadioEvent(EMortarRadioEvent::ObsShot, MortarMission.DialogueIndex, Now + 0.05);
        if (!bIsAdjustRound)
        {
            MortarNextRequestAt = Now + MortarRelayCooldownSec;
        }
        return;
    }

    // Phase 2: Adjustment round in flight — call "Splash" shortly before impact
    if (MortarMission.Phase == EMortarMissionPhase::AdjustmentInFlight)
    {
        if (!MortarMission.bAdjustSplashAnnounced && Now >= MortarMission.AdjustmentImpactAt - 2.6 && Now >= MortarRadioTail - 0.15)
        {
            MortarMission.bAdjustSplashAnnounced = true;
            QueueMortarRadioEvent(EMortarRadioEvent::FdcSplash, MortarMission.DialogueIndex, Now);
            QueueMortarRadioEvent(EMortarRadioEvent::ObsSplash, MortarMission.DialogueIndex, Now);
        }
        return;
    }

    // Phase 3 -> 4: Correction & FFE radio complete, transition into staggered 2-tube Fire for Effect
    if (MortarMission.Phase == EMortarMissionPhase::AdjustingFFE)
    {
        if (Now < FMath::Min(MortarMission.TubeNextFireAt[0], MortarMission.TubeNextFireAt[1]))
        {
            return;
        }
        MortarMission.Phase = EMortarMissionPhase::FireForEffect;
    }

    // Call FFE "Splash" ahead of the first FFE salvo round impact (or single-round adjustment impact)
    if (!MortarMission.bFFEShotAnnounced && MortarMission.Phase == EMortarMissionPhase::AwaitingImpact
        && !MortarMission.bAdjustSplashAnnounced && Now >= MortarMission.AdjustmentImpactAt - 2.6 && Now >= MortarRadioTail - 0.15)
    {
        MortarMission.bAdjustSplashAnnounced = true;
        QueueMortarRadioEvent(EMortarRadioEvent::FdcSplash, MortarMission.DialogueIndex, Now);
        QueueMortarRadioEvent(EMortarRadioEvent::ObsSplash, MortarMission.DialogueIndex, Now);
    }
    if (MortarMission.bFFEShotAnnounced && !MortarMission.bFFESplashAnnounced
        && Now >= MortarMission.FirstFFEImpactAt - 2.6 && Now >= MortarRadioTail - 0.15)
    {
        MortarMission.bFFESplashAnnounced = true;
        QueueMortarRadioEvent(EMortarRadioEvent::FdcSplash, MortarMission.DialogueIndex, Now);
        QueueMortarRadioEvent(EMortarRadioEvent::ObsSplash, MortarMission.DialogueIndex, Now);
    }

    if (MortarMission.Phase == EMortarMissionPhase::AwaitingImpact && MortarMission.RoundsRemaining <= 0)
    {
        const uint32 ActiveId = MortarMission.Id;
        const bool bAnyStillInFlight = PendingGrenades.ContainsByPredicate([ActiveId](const FRiverfrontPendingGrenade& Round)
        {
            return Round.Kind == ERiverfrontShotKind::Mortar && Round.MortarMissionId == ActiveId;
        });
        if (!bAnyStillInFlight)
        {
            QueueMortarRadioEvent(EMortarRadioEvent::ObsEOM, MortarMission.DialogueIndex, Now + 0.35);
            QueueMortarRadioEvent(EMortarRadioEvent::FdcEOM, MortarMission.DialogueIndex, Now + 0.35);
            MortarMission.Id = 0;
            MortarMission.Phase = EMortarMissionPhase::Idle;
        }
        return;
    }

    if (MortarMission.Phase != EMortarMissionPhase::FireForEffect || MortarMission.RoundsRemaining <= 0)
    {
        return;
    }
    if ((Now - MortarMission.LastAnyTubeFiredAt) < RiverfrontMortarMinTubeStagger)
    {
        return;
    }

    // Independent 2-tube staggered Fire for Effect cadence (4-8s per tube, >=1.35s tube separation)
    int32 ReadyTube = INDEX_NONE;
    for (int32 Tube = 0; Tube < 2; ++Tube)
    {
        if (Now >= MortarMission.TubeNextFireAt[Tube])
        {
            if (ReadyTube == INDEX_NONE || MortarMission.TubeNextFireAt[Tube] < MortarMission.TubeNextFireAt[ReadyTube])
            {
                ReadyTube = Tube;
            }
        }
    }
    if (ReadyTube == INDEX_NONE)
    {
        return;
    }

    const int32 OtherTube = 1 - ReadyTube;
    const double FlightSec = LaunchMortarRound(*Mortar, MortarMission.Point, MortarMission.DispersionRadius, TargetUnit, ReadyTube, Now);
    Mortar->RecordMortarTubeShot(ReadyTube, Now);
    MortarMission.LastAnyTubeFiredAt = Now;
    MortarMission.TubeNextFireAt[ReadyTube] = ComputeNextMortarTubeFireTime(Now, MortarMission.TubeNextFireAt[OtherTube], FMath::FRand());
    if (MortarMission.TubeNextFireAt[OtherTube] < Now + RiverfrontMortarMinTubeStagger)
    {
        MortarMission.TubeNextFireAt[OtherTube] = Now + RiverfrontMortarMinTubeStagger + FMath::FRandRange(0.25f, 1.15f);
    }

    ++MortarMission.RoundsFired;
    --MortarMission.RoundsRemaining;
    MortarAmmo = FMath::Max(0, MortarAmmo - 1);
    bOppositionAlerted = true;

    if (!MortarMission.bFFEShotAnnounced)
    {
        MortarMission.bFFEShotAnnounced = true;
        MortarMission.FirstFFEImpactAt = Now + FlightSec;
        QueueMortarRadioEvent(EMortarRadioEvent::FdcShot, MortarMission.DialogueIndex, Now + 0.05);
        QueueMortarRadioEvent(EMortarRadioEvent::ObsShot, MortarMission.DialogueIndex, Now + 0.05);
    }

    if (MortarMission.RoundsRemaining <= 0)
    {
        MortarMission.Phase = EMortarMissionPhase::AwaitingImpact;
        MortarNextRequestAt = Now + MortarRelayCooldownSec;
    }
}

void ARiverfrontController::OnMortarImpact(uint32 MissionId, const FVector& Impact, double Now)
{
    (void)Impact;
    if (MissionId == 0 || MortarMission.Id != MissionId)
    {
        return;
    }
    // Spotting/adjustment round landed: transmit Element 5 correction & Fire for Effect!
    if (MortarMission.Phase == EMortarMissionPhase::AdjustmentInFlight && MortarMission.RoundsRemaining > 0)
    {
        MortarMission.Phase = EMortarMissionPhase::AdjustingFFE;
        QueueMortarRadioEvent(EMortarRadioEvent::ObsAdjust, MortarMission.DialogueIndex, Now + 0.20);
        const double FfeStartAt = QueueMortarRadioEvent(EMortarRadioEvent::FdcAdjust, MortarMission.DialogueIndex, Now + 0.20);
        const int32 LeadTube = FMath::RandBool() ? 0 : 1;
        const int32 TrailTube = 1 - LeadTube;
        MortarMission.TubeNextFireAt[LeadTube] = FfeStartAt + 0.25;
        MortarMission.TubeNextFireAt[TrailTube] = MortarMission.TubeNextFireAt[LeadTube] + FMath::FRandRange(1.85f, 3.45f);
        return;
    }

    const bool bAnyStillInFlight = PendingGrenades.ContainsByPredicate([MissionId](const FRiverfrontPendingGrenade& Round)
    {
        return Round.Kind == ERiverfrontShotKind::Mortar && Round.MortarMissionId == MissionId;
    });
    if (MortarMission.RoundsRemaining <= 0 && !bAnyStillInFlight)
    {
        // Element 6: End of Mission + BDA readback
        QueueMortarRadioEvent(EMortarRadioEvent::ObsEOM, MortarMission.DialogueIndex, Now + 0.35);
        QueueMortarRadioEvent(EMortarRadioEvent::FdcEOM, MortarMission.DialogueIndex, Now + 0.35);
        MortarMission.Id = 0;
        MortarMission.Phase = EMortarMissionPhase::Idle;
    }
}

double ARiverfrontController::LaunchMortarRound(ARiverfrontUnit& Mortar, FVector2D CenterPoint, double DispersionRadius,
    ARiverfrontUnit* TargetUnit, int32 TeamIndex, double Now, double MinSpreadM)
{
    const double Angle = FMath::FRand() * 2.0 * UE_PI;
    const double RadialFrac = FMath::Sqrt(FMath::FRand());
    const double Spread = FMath::Lerp(MinSpreadM, FMath::Max(MinSpreadM, DispersionRadius), RadialFrac);
    FVector2D Point = CenterPoint + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Spread;
    if (Environment)
    {
        const FBox2D Bounds = Environment->GetPlayableBounds();
        Point.X = FMath::Clamp(Point.X, Bounds.Min.X + 1.0, Bounds.Max.X - 1.0);
        Point.Y = FMath::Clamp(Point.Y, Bounds.Min.Y + 1.0, Bounds.Max.Y - 1.0);
    }

    const FVector Launch = Mortar.MortarLaunchPoint(TeamIndex);
    const double DistM = FVector2D::Distance(Mortar.GetGroundPosition(), Point) * RiverfrontTacticalMetresPerUnit;
    const double FlightSec = FMath::Clamp(4.8 + DistM / 140.0, 5.00, 8.20);
    const FVector Impact = Environment->HouseImpact(
        Launch, FVector(Point, Environment->SurfaceZ(Point) + 0.04) * MortarCentimetresPerMetre, true);
    ShotEffects.Add({Launch, Impact, Now, Mortar.GetSide(), ERiverfrontShotKind::Mortar, FlightSec});
    PendingGrenades.Add({&Mortar, TargetUnit, Impact, Now + FlightSec, MortarRoundDamage,
        ERiverfrontShotKind::Mortar, MortarMission.Id});
    USoundBase* Cue = PlaySpatialTake(MortarLaunchSounds, LastMortarLaunch, Launch, 0.94f, WeaponAttenuation);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_LAUNCH tube=%d dist=%.0fm flight=%.2fs spread=%.1fm x=%.2f y=%.2f ammo=%d cue=%s"),
        (TeamIndex % 2) + 1, DistM, FlightSec, Spread, Point.X, Point.Y, FMath::Max(0, MortarAmmo - 1), *GetNameSafe(Cue));
    return FlightSec;
}

FString ARiverfrontController::GetMortarDetail() const
{
    const ARiverfrontUnit* Mortar = ResolveActiveMortar();
    const TCHAR* StateTag = TEXT("DEPLOYED");
    if (Mortar)
    {
        switch (Mortar->GetMortarDeployState())
        {
        case EMortarDeployState::Undeploying: StateTag = TEXT("PACKING"); break;
        case EMortarDeployState::Packed: StateTag = TEXT("PACKED (MOBILE)"); break;
        case EMortarDeployState::Deploying: StateTag = TEXT("DEPLOYING"); break;
        default: StateTag = TEXT("DEPLOYED"); break;
        }
    }
    return FString::Printf(TEXT("%s   /   2 TUBES (4-8s)   /   %.0f-%.0fm"),
        StateTag, RiverfrontMortarMinRange, RiverfrontMortarMaxRange);
}

FString ARiverfrontController::GetMortarStatus() const
{
    const double Now = GetWorld()->GetTimeSeconds();
    const ARiverfrontUnit* Mortar = ResolveActiveMortar();
    if (!Mortar)
    {
        return TEXT("MORTAR SECTION DESTROYED");
    }
    if (Mortar->GetMortarDeployState() == EMortarDeployState::Deploying)
    {
        return FString::Printf(TEXT("DEPLOYING TUBES — %.0fs REMAINING (%.0f%%)"),
            Mortar->GetMortarTransitionRemainingSec(), Mortar->GetMortarDeployProgress() * 100.0);
    }
    if (Mortar->GetMortarDeployState() == EMortarDeployState::Undeploying)
    {
        return FString::Printf(TEXT("UNDEPLOYING FOR TRANSPORT — %.0fs REMAINING"),
            Mortar->GetMortarTransitionRemainingSec());
    }
    if (Mortar->IsMortarPacked())
    {
        return Mortar->IsMoving()
            ? TEXT("RELOCATING — CREW CARRYING MORTAR PIECES")
            : TEXT("PACKED FOR TRANSPORT — CLICK [U] DEPLOY (20s) TO FIRE");
    }
    if (MortarMission.Phase == EMortarMissionPhase::CallForFire)
    {
        const double SecLeft = FMath::Max(0.0, FMath::Min(MortarMission.TubeNextFireAt[0], MortarMission.TubeNextFireAt[1]) - Now);
        return FString::Printf(TEXT("CALL FOR FIRE — VIPER 6 / STEEL RAIN (%.0fs)"), SecLeft);
    }
    if (MortarMission.Phase == EMortarMissionPhase::AdjustmentInFlight)
    {
        return TEXT("ADJUSTMENT ROUND IN FLIGHT — OBSERVING SPLASH");
    }
    if (MortarMission.Phase == EMortarMissionPhase::AdjustingFFE)
    {
        return TEXT("ADJUSTING FIRE — PREPARING FIRE FOR EFFECT");
    }
    if (MortarMission.Phase == EMortarMissionPhase::FireForEffect && MortarMission.RoundsRemaining > 0)
    {
        const TCHAR* Kind = MortarMission.FireKind == ERiverfrontMortarFireKind::Unit ? TEXT("UNIT BARRAGE")
            : (MortarMission.FireKind == ERiverfrontMortarFireKind::AreaFire ? TEXT("AREA FIRE") : TEXT("TARGETED AREA"));
        return FString::Printf(TEXT("FIRE FOR EFFECT (%s)  /  %d ROUNDS REMAINING"), Kind, MortarMission.RoundsRemaining);
    }
    FVector AimPoint;
    if (GetMortarAimPoint(AimPoint))
    {
        return TEXT("SPLASH INBOUND — ROUNDS IN FLIGHT");
    }
    return MortarAmmo <= 0 ? TEXT("OUT OF ROUNDS")
        : (Now < MortarNextRequestAt ? TEXT("CYCLING TUBES") : TEXT("DEPLOYED — READY FOR FIRE MISSION"));
}

bool ARiverfrontController::GetMortarAimPoint(FVector& Point, double* OutRadius) const
{
    const bool bHasRoundsInFlight = PendingGrenades.ContainsByPredicate([](const FRiverfrontPendingGrenade& Round)
    {
        return Round.Kind == ERiverfrontShotKind::Mortar;
    });
    if (MortarMission.Phase == EMortarMissionPhase::Idle && !bHasRoundsInFlight)
    {
        return false;
    }
    const FVector2D Ground = MortarMission.Point;
    Point = FVector(Ground.X, Ground.Y, Environment ? (Environment->SurfaceZ(Ground) + 0.07) : 0.07) * MortarCentimetresPerMetre;
    if (OutRadius)
    {
        *OutRadius = MortarMission.DispersionRadius > 0.1 ? MortarMission.DispersionRadius : RiverfrontMortarTargetedDispersion;
    }
    return true;
}

void ARiverfrontController::RunMortarCapture()
{
    ARiverfrontUnit* Mortar = ResolveActiveMortar();
    if (!Mortar || Units.Num() <= 6)
    {
        return;
    }
    if (CaptureStage == 0)
    {
        Selected = Mortar;
        FocusSelected();
        Zoom = 0.043;
        CaptureStage = 1;
    }
    else if (CaptureStage == 1 && CaptureTime >= 1.65)
    {
        Capture(TEXT("mortar-section"));
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 2.10)
    {
        Focus = (Mortar->GetGroundPosition() + Units[6]->GetGroundPosition()) * 0.5;
        Zoom = 0.42;
        HighAngle();
        if (RequestMortarFire(Units[6]->GetGroundPosition(), ERiverfrontMortarFireKind::Unit, Units[6]))
        {
            NextFrameCapture = CaptureTime;
            CaptureStage = 3;
        }
    }
    else if (CaptureStage == 3 && CaptureTime >= NextFrameCapture + 0.50)
    {
        Capture(TEXT("mortar-unit-request"));
        CaptureStage = 4;
    }
    else if (CaptureStage == 4 && PendingGrenades.ContainsByPredicate([](const FRiverfrontPendingGrenade& R) { return R.Kind == ERiverfrontShotKind::Mortar; }))
    {
        Capture(TEXT("mortar-in-flight"));
        CaptureStage = 5;
    }
    else if (CaptureStage == 5 && MortarMission.Id == 0)
    {
        Capture(TEXT("mortar-impacts"));
        CaptureStage = 6;
    }
}

void ARiverfrontController::RunMortarRadioCapture()
{
    ARiverfrontUnit* Mortar = ResolveActiveMortar();
    if (!Mortar || Units.Num() <= 6)
    {
        return;
    }
    if (CaptureStage == 0)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("RiverfrontRecordMix")))
        {
            UAudioMixerBlueprintLibrary::StartRecordingOutput(this, 30.f);
        }
        Selected = Mortar;
        Focus = FMath::Lerp(Mortar->GetGroundPosition(), Units[6]->GetGroundPosition(), 0.58);
        Zoom = 0.4;
        HighAngle();
        CaptureStage = 1;
    }
    else if (CaptureStage == 1 && CaptureTime >= 1.5)
    {
        if (RequestMortarFire(Units[6]->GetGroundPosition(), ERiverfrontMortarFireKind::AreaFire, nullptr, Units[2]))
        {
            CaptureStage = 2;
        }
    }
    else if (CaptureStage == 2 && MortarMission.Id == 0 && GetWorld()->GetTimeSeconds() > MortarRadioTail + 0.6)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("RiverfrontRecordMix")))
        {
            UAudioMixerBlueprintLibrary::StopRecordingOutput(this, EAudioRecordingExportType::WavFile,
                TEXT("mortar-mission-mix"), CaptureDirectory);
        }
        CaptureStage = 3;
    }
}
