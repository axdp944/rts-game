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

ARiverfrontUnit* ARiverfrontController::ResolveSelectedArtilleryObserver() const
{
    for (ARiverfrontUnit* U : SelectedUnits)
    {
        if (U && U->IsAlive() && !U->IsEmbarked() && U->GetSide() == ERiverfrontSide::Allied && U->IsTaskForceCommander())
        {
            return U;
        }
    }
    if (Selected && Selected->IsAlive() && !Selected->IsEmbarked() && Selected->GetSide() == ERiverfrontSide::Allied && !Selected->IsAIControlledAsset())
    {
        return Selected.Get();
    }
    for (ARiverfrontUnit* U : SelectedUnits)
    {
        if (U && U->IsAlive() && !U->IsEmbarked() && U->GetSide() == ERiverfrontSide::Allied && !U->IsAIControlledAsset())
        {
            return U;
        }
    }
    return nullptr;
}

FVector2D ARiverfrontController::GetMortarObserverPos() const
{
    if (const ARiverfrontUnit* Obs = MortarMission.ObserverUnit.Get(); Obs && Obs->IsAlive())
    {
        return Obs->GetGroundPosition();
    }
    return MortarMission.ObserverOrigin;
}

FVector2D ARiverfrontController::GetOffMapArtyObserverPos() const
{
    if (const ARiverfrontUnit* Obs = OffMapArtyMission.ObserverUnit.Get(); Obs && Obs->IsAlive())
    {
        return Obs->GetGroundPosition();
    }
    return OffMapArtyMission.ObserverOrigin;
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
    ARiverfrontUnit* Mortar = FindSelectedMortar();
    if (bOperational || bEncounterEnded || !Mortar)
    {
        return;
    }
    bMortarAreaOrderMode = false;
    bMortarTargetedOrderMode = false;
    CancelMortarMission();
    FString DeployMsg;
    if (Mortar->ToggleMortarDeploy(GetWorld()->GetTimeSeconds(), DeployMsg))
    {
        Notice = DeployMsg;
    }
}

void ARiverfrontController::ToggleMortarAreaOrderMode()
{
    ARiverfrontUnit* Mortar = FindSelectedMortar();
    if (bOperational || bEncounterEnded || !Mortar)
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
    if (!Mortar->IsMortarDeployed())
    {
        Notice = Mortar->GetMortarDeployState() == EMortarDeployState::Deploying
            ? FString::Printf(TEXT("Mortars deploying (%.0fs left) — wait until tubes are ready."), Mortar->GetMortarTransitionRemainingSec())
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
    ARiverfrontUnit* Mortar = FindSelectedMortar();
    if (bOperational || bEncounterEnded || !Mortar)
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
    if (!Mortar->IsMortarDeployed())
    {
        Notice = Mortar->GetMortarDeployState() == EMortarDeployState::Deploying
            ? FString::Printf(TEXT("Mortars deploying (%.0fs left) — wait until tubes are ready."), Mortar->GetMortarTransitionRemainingSec())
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
    ARiverfrontUnit* TargetUnit, const ARiverfrontUnit* Observer,
    int32 InitialPrecisionM, const FString& AmmoType, bool bFromAutonomy)
{
    bMortarAreaOrderMode = false;
    bMortarTargetedOrderMode = false;
    ARiverfrontUnit* Mortar = ResolveActiveMortar();
    if (!Mortar || bOperational || bEncounterEnded || !Environment)
    {
        Notice = TEXT("Redleg light mortar support is unavailable.");
        return false;
    }
    MortarSection = Mortar;
    const double Now = GetWorld()->GetTimeSeconds();
    const ARiverfrontUnit* EffectiveObserver = (Observer && Observer->IsAlive()) ? Observer : ResolveSelectedArtilleryObserver();
    if (!EffectiveObserver)
    {
        ClearQueuedMortarRadio(Now, true);
        QueueMortarRadioEvent(EMortarRadioEvent::CannotComply, 0, Now, true);
        Notice = TEXT("General, select a observer unit before calling for artillery support");
        return false;
    }
    if (!Mortar->IsMortarDeployed())
    {
        if (Mortar->GetMortarDeployState() == EMortarDeployState::Deploying)
        {
            Notice = FString::Printf(TEXT("Redleg deploying (%.0fs left) — wait until tubes are set."), Mortar->GetMortarTransitionRemainingSec());
        }
        else if (Mortar->GetMortarDeployState() == EMortarDeployState::Undeploying)
        {
            Notice = FString::Printf(TEXT("Redleg undeploying (%.0fs left) — click [U] Deploy to re-establish pit."), Mortar->GetMortarTransitionRemainingSec());
        }
        else
        {
            Notice = TEXT("Redleg is packed for transport — click [U] Deploy (20s) to fire.");
        }
        return false;
    }
    if (MortarAmmo <= 0)
    {
        Notice = TEXT("Redleg mortar section is out of rounds.");
        return false;
    }
    if (MortarMission.Phase != EMortarMissionPhase::Idle || Now < MortarNextRequestAt)
    {
        Notice = MortarMission.IsAwaitingAdjustment()
            ? TEXT("Redleg awaiting your command — say 'Redleg, fire for effect' or 'Left/Right/Add/Drop 100...'.")
            : TEXT("Redleg mortar section is executing a fire mission — wait for tubes to clear.");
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
    const int32 SpotCount = FMath::Min(SalvoRounds, RiverfrontMortarSpottingRounds);

    // Streamlined fast artillery protocol: single crisp FDC copy ("Redleg, copy. HE, fire for effect.") -> 2 spotting rounds!
    const int32 DialogueIndex = SelectNextMortarDialogue();
    ClearQueuedMortarRadio(Now, true);
    const double CopyDoneAt = QueueMortarRadioEvent(EMortarRadioEvent::RedlegCopyHE, DialogueIndex, Now, true);

    const int32 LeadTube = FMath::RandBool() ? 0 : 1;
    const int32 TrailTube = 1 - LeadTube;

    MortarMission = {};
    MortarMission.TargetUnit = (FireKind == ERiverfrontMortarFireKind::Unit) ? TargetUnit : nullptr;
    MortarMission.ObserverUnit = const_cast<ARiverfrontUnit*>(EffectiveObserver);
    MortarMission.ObserverOrigin = EffectiveObserver->GetGroundPosition();
    MortarMission.ReferencePoint = Point;
    MortarMission.Point = Point;
    MortarMission.AmmoType = AmmoType.IsEmpty() ? TEXT("HE") : AmmoType.ToUpper();
    MortarMission.InitialPrecisionM = InitialPrecisionM;
    MortarMission.FireKind = FireKind;
    MortarMission.Phase = EMortarMissionPhase::CallForFire;
    MortarMission.DispersionRadius = DispersionM;
    MortarMission.DialogueIndex = DialogueIndex;
    MortarMission.TubeNextFireAt[LeadTube] = CopyDoneAt + 0.20;
    MortarMission.TubeNextFireAt[TrailTube] = MortarMission.TubeNextFireAt[LeadTube] + 1.45;
    MortarMission.LastAnyTubeFiredAt = Now - RiverfrontMortarMinTubeStagger;
    MortarMission.SpottingRemaining = SpotCount;
    MortarMission.SpottingImpacted = 0;
    MortarMission.RoundsRemaining = SalvoRounds;
    MortarMission.RoundsTotal = SalvoRounds;
    MortarMission.RoundsFired = 0;
    MortarMission.Id = ++NextMortarMissionId;
    MortarMission.bFromAutonomy = bFromAutonomy;

    const FString GridStr = (InitialPrecisionM <= 5)
        ? RiverfrontGrid::WorldToGrid6(Point, Environment->GetPlayableBounds())
        : RiverfrontGrid::WorldToGrid4(Point, Environment->GetPlayableBounds());
    const bool bDangerClose = HasFriendlyInMortarZone(Point, DispersionM + 2.0);
    Notice = bDangerClose
        ? FString::Printf(TEXT("DANGER CLOSE! Redleg %s on AB %s (Obs: %s) — 2 spotting rounds inbound!"),
            *MortarMission.AmmoType, *GridStr, *EffectiveObserver->GetCallsign())
        : FString::Printf(TEXT("Redleg, copy. %s on AB %s (Obs: %s) — firing 2 spotting rounds!"),
            *MortarMission.AmmoType, *GridStr, *EffectiveObserver->GetCallsign());
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_REQUEST callsign=REDLEG obs=%s ammo=%s prec=%dm rounds=%d dist=%.0fm x=%.1f y=%.1f"),
        *EffectiveObserver->GetCallsign(), *MortarMission.AmmoType, InitialPrecisionM, SalvoRounds, DistM, Point.X, Point.Y);
    if (IsVoiceDaemonConnected(Now))
    {
        SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
    }
    return true;
}

bool ARiverfrontController::ConfirmMortarFireForEffect()
{
    if (MortarMission.Phase != EMortarMissionPhase::AwaitingAdjustment || MortarMission.RoundsRemaining <= 0)
    {
        Notice = TEXT("Redleg is not awaiting Fire for Effect confirmation.");
        return false;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    ClearQueuedMortarRadio(Now, true);
    const double FfeStartAt = QueueMortarRadioEvent(EMortarRadioEvent::RedlegFFE, MortarMission.DialogueIndex, Now, true);
    const int32 LeadTube = FMath::RandBool() ? 0 : 1;
    const int32 TrailTube = 1 - LeadTube;
    MortarMission.Phase = EMortarMissionPhase::AdjustingFFE;
    MortarMission.TubeNextFireAt[LeadTube] = FfeStartAt + 0.15;
    MortarMission.TubeNextFireAt[TrailTube] = MortarMission.TubeNextFireAt[LeadTube] + FMath::FRandRange(1.65f, 2.85f);
    Notice = FString::Printf(TEXT("REDLEG // Fire for Effect (%d %s rounds) on current target!"),
        MortarMission.RoundsRemaining, *MortarMission.AmmoType);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_FFE id=%u rounds=%d x=%.1f y=%.1f"),
        MortarMission.Id, MortarMission.RoundsRemaining, MortarMission.Point.X, MortarMission.Point.Y);
    if (IsVoiceDaemonConnected(Now))
    {
        SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
    }
    return true;
}

bool ARiverfrontController::AdjustMortarMissionOT(int32 RightDelta100, int32 AddDelta100, const FString& RequesterLabel)
{
    if (!Environment || MortarMission.Phase == EMortarMissionPhase::Idle || MortarMission.Phase == EMortarMissionPhase::AwaitingImpact)
    {
        Notice = TEXT("No active Redleg mortar mission to adjust.");
        return false;
    }
    const FVector2D ObsPos = GetMortarObserverPos();
    const FVector2D NewPoint = RiverfrontGrid::ApplyObserverTargetCorrection(
        ObsPos, MortarMission.ReferencePoint, RightDelta100, AddDelta100, Environment->GetPlayableBounds());
    return AdjustMortarMissionPoint(NewPoint, RequesterLabel);
}

bool ARiverfrontController::AdjustMortarMissionPoint(FVector2D NewPoint, const FString& RequesterLabel)
{
    ARiverfrontUnit* Mortar = ResolveActiveMortar();
    if (!Environment || !Mortar || MortarMission.Phase == EMortarMissionPhase::Idle || MortarMission.Phase == EMortarMissionPhase::AwaitingImpact)
    {
        Notice = TEXT("No active Redleg mortar mission to adjust.");
        return false;
    }
    const double DistM = FVector2D::Distance(Mortar->GetGroundPosition(), NewPoint) * RiverfrontTacticalMetresPerUnit;
    if (DistM < RiverfrontMortarMinRange || DistM > RiverfrontMortarMaxRange)
    {
        Notice = FString::Printf(TEXT("Corrected Redleg point out of mortar range (%.0fm)."), DistM);
        return false;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    MortarMission.ReferencePoint = NewPoint;
    MortarMission.Point = NewPoint;
    MortarMission.TargetUnit.Reset();
    const FString NewGrid6 = RiverfrontGrid::WorldToGrid6(NewPoint, Environment->GetPlayableBounds());
    if (MortarMission.Phase == EMortarMissionPhase::AwaitingAdjustment && MortarMission.RoundsRemaining > 0)
    {
        ClearQueuedMortarRadio(Now, true);
        const double FfeStartAt = QueueMortarRadioEvent(EMortarRadioEvent::RedlegAdjust, MortarMission.DialogueIndex, Now, true);
        const int32 LeadTube = FMath::RandBool() ? 0 : 1;
        const int32 TrailTube = 1 - LeadTube;
        MortarMission.Phase = EMortarMissionPhase::AdjustingFFE;
        MortarMission.TubeNextFireAt[LeadTube] = FfeStartAt + 0.15;
        MortarMission.TubeNextFireAt[TrailTube] = MortarMission.TubeNextFireAt[LeadTube] + FMath::FRandRange(1.65f, 2.85f);
        Notice = FString::Printf(TEXT("REDLEG // %s adjusted to AB %s — firing %d FFE rounds!"),
            RequesterLabel.IsEmpty() ? TEXT("ACTUAL") : *RequesterLabel, *NewGrid6, MortarMission.RoundsRemaining);
    }
    else
    {
        Notice = FString::Printf(TEXT("REDLEG // %s shifted remaining rounds to AB %s!"),
            RequesterLabel.IsEmpty() ? TEXT("ACTUAL") : *RequesterLabel, *NewGrid6);
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_ADJUST id=%u req=%s grid6=%s x=%.1f y=%.1f"),
        MortarMission.Id, *RequesterLabel, *NewGrid6, NewPoint.X, NewPoint.Y);
    if (IsVoiceDaemonConnected(Now))
    {
        SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
    }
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
    ClearQueuedMortarRadio(Now, true);
    if (bWasActive)
    {
        QueueMortarRadioEvent(EMortarRadioEvent::Cancel, ActiveDialogue, Now, true);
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

    // Phase 1 -> 2: Single quick copy complete -> launch 2 staggered spotting rounds!
    if (MortarMission.Phase == EMortarMissionPhase::CallForFire)
    {
        if (Now < FMath::Min(MortarMission.TubeNextFireAt[0], MortarMission.TubeNextFireAt[1]))
        {
            return;
        }
        MortarMission.Phase = EMortarMissionPhase::Spotting;
    }

    // Phase 2: Fire 2 staggered spotting rounds across the 2 mortar tubes -> hold in AwaitingAdjustment after both splash
    if (MortarMission.Phase == EMortarMissionPhase::Spotting)
    {
        if (MortarMission.SpottingRemaining > 0 && MortarMission.RoundsRemaining > 0
            && (Now - MortarMission.LastAnyTubeFiredAt) >= RiverfrontMortarMinTubeStagger)
        {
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
            if (ReadyTube != INDEX_NONE)
            {
                const double FlightSec = LaunchMortarRound(*Mortar, MortarMission.Point, 7.5, TargetUnit, ReadyTube, Now, 3.0);
                Mortar->RecordMortarTubeShot(ReadyTube, Now);
                MortarMission.LastAnyTubeFiredAt = Now;
                MortarMission.TubeNextFireAt[ReadyTube] = Now + 999.0; // Each tube fires 1 spotting round
                ++MortarMission.RoundsFired;
                --MortarMission.RoundsRemaining;
                --MortarMission.SpottingRemaining;
                MortarAmmo = FMath::Max(0, MortarAmmo - 1);
                bOppositionAlerted = true;
                if (!MortarMission.bAdjustShotAnnounced)
                {
                    MortarMission.bAdjustShotAnnounced = true;
                    MortarMission.AdjustmentImpactAt = Now + FlightSec;
                    QueueMortarRadioEvent(EMortarRadioEvent::FdcShot, MortarMission.DialogueIndex, Now + 0.05, true);
                }
                if (MortarMission.RoundsRemaining <= 0)
                {
                    MortarMission.Phase = EMortarMissionPhase::AwaitingImpact;
                    MortarNextRequestAt = Now + MortarRelayCooldownSec;
                }
            }
        }
        if (MortarMission.bAdjustShotAnnounced && !MortarMission.bAdjustSplashAnnounced
            && Now >= MortarMission.AdjustmentImpactAt - 2.6 && Now >= MortarRadioTail - 0.15)
        {
            MortarMission.bAdjustSplashAnnounced = true;
            QueueMortarRadioEvent(EMortarRadioEvent::FdcSplash, MortarMission.DialogueIndex, Now, true);
        }
        return;
    }

    // Phase 2b: Hold for caller's "Redleg, fire for effect" OR OT-line Left/Right/Add/Drop adjustment!
    if (MortarMission.Phase == EMortarMissionPhase::AwaitingAdjustment)
    {
        if (MortarMission.bFromAutonomy && MortarMission.AwaitingAdjustDeadline > 0.0 && Now >= MortarMission.AwaitingAdjustDeadline)
        {
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_AUTO_STANDDOWN id=%u reason=awaiting_timeout"), MortarMission.Id);
            CancelMortarMission();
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

    // Call FFE "Splash" ahead of the first FFE salvo round impact (no echo)
    if (!MortarMission.bFFEShotAnnounced && MortarMission.Phase == EMortarMissionPhase::AwaitingImpact
        && !MortarMission.bAdjustSplashAnnounced && Now >= MortarMission.AdjustmentImpactAt - 2.6 && Now >= MortarRadioTail - 0.15)
    {
        MortarMission.bAdjustSplashAnnounced = true;
        QueueMortarRadioEvent(EMortarRadioEvent::FdcSplash, MortarMission.DialogueIndex, Now, true);
    }
    if (MortarMission.bFFEShotAnnounced && !MortarMission.bFFESplashAnnounced
        && Now >= MortarMission.FirstFFEImpactAt - 2.6 && Now >= MortarRadioTail - 0.15)
    {
        MortarMission.bFFESplashAnnounced = true;
        QueueMortarRadioEvent(EMortarRadioEvent::FdcSplash, MortarMission.DialogueIndex, Now, true);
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
            QueueMortarRadioEvent(EMortarRadioEvent::ObsEOM, MortarMission.DialogueIndex, Now + 0.35, true);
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
        QueueMortarRadioEvent(EMortarRadioEvent::FdcShot, MortarMission.DialogueIndex, Now + 0.05, true);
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
    const bool bAnyStillInFlight = PendingGrenades.ContainsByPredicate([MissionId](const FRiverfrontPendingGrenade& Round)
    {
        return Round.Kind == ERiverfrontShotKind::Mortar && Round.MortarMissionId == MissionId;
    });

    // Both spotting rounds landed: hold in AwaitingAdjustment until caller says "Redleg, fire for effect" OR OT Left/Right/Add/Drop!
    if (MortarMission.Phase == EMortarMissionPhase::Spotting)
    {
        ++MortarMission.SpottingImpacted;
        if (MortarMission.SpottingRemaining <= 0 && !bAnyStillInFlight)
        {
            if (MortarMission.RoundsRemaining > 0)
            {
                MortarMission.Phase = EMortarMissionPhase::AwaitingAdjustment;
                MortarMission.AwaitingAdjustDeadline = MortarMission.bFromAutonomy ? (Now + 14.0) : 0.0;
                const FString GridStr = Environment
                    ? RiverfrontGrid::WorldToGrid6(MortarMission.ReferencePoint, Environment->GetPlayableBounds())
                    : FString();
                Notice = FString::Printf(
                    TEXT("REDLEG SPOTTING SPLASHED (AB %s) — say 'Redleg, fire for effect' or 'Left/Right/Add/Drop 100...'"),
                    *GridStr);
                if (IsVoiceDaemonConnected(Now))
                {
                    SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
                }
            }
            else
            {
                MortarMission.Id = 0;
                MortarMission.Phase = EMortarMissionPhase::Idle;
            }
        }
        return;
    }

    if (MortarMission.RoundsRemaining <= 0 && !bAnyStillInFlight)
    {
        MortarMission.Id = 0;
        MortarMission.Phase = EMortarMissionPhase::Idle;
        if (IsVoiceDaemonConnected(Now))
        {
            SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
        }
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
        return FString::Printf(TEXT("FIRE MISSION — REDLEG QUICK CALL (%.0fs)"), SecLeft);
    }
    if (MortarMission.Phase == EMortarMissionPhase::Spotting)
    {
        return FString::Printf(TEXT("SPOTTING ROUNDS (%d/2) — OBSERVING SPLASH"),
            FMath::Clamp(RiverfrontMortarSpottingRounds - MortarMission.SpottingRemaining, 0, RiverfrontMortarSpottingRounds));
    }
    if (MortarMission.Phase == EMortarMissionPhase::AwaitingAdjustment)
    {
        return TEXT("AWAITING COMMAND — SAY 'FIRE FOR EFFECT' OR 'LEFT/RIGHT/ADD/DROP 100'");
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

bool ARiverfrontController::HasAvailableOffMapArty() const
{
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    return !OffMapArtyMission.bIsActive() && Now >= OffMapArtyMission.CooldownUntil;
}

FString ARiverfrontController::GetOffMapArtyStatus() const
{
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    if (!OffMapArtyMission.bIsActive())
    {
        if (Now < OffMapArtyMission.CooldownUntil)
        {
            return FString::Printf(TEXT("REARMING (%.0fs)"), FMath::CeilToDouble(OffMapArtyMission.CooldownUntil - Now));
        }
        return TEXT("READY (VOICE)");
    }
    const FString ShiftTag = OffMapArtyMission.bHasPendingCorrection ? TEXT(" [SHIFT QUEUED]") : TEXT("");
    switch (OffMapArtyMission.Phase)
    {
    case EOffMapArtyPhase::CallForFire:
        return FString::Printf(TEXT("CFF PROTOCOL (%.0fs)%s"), FMath::Max(0.0, OffMapArtyMission.NextShotAt - Now), *ShiftTag);
    case EOffMapArtyPhase::Spotting:
        return FString::Printf(TEXT("SPOTTING %d/%d%s"),
            RiverfrontOffMapArtySpottingRounds - OffMapArtyMission.SpottingRemaining,
            RiverfrontOffMapArtySpottingRounds, *ShiftTag);
    case EOffMapArtyPhase::AwaitingAdjustment:
        return TEXT("AWAITING FFE / OT ADJUST");
    case EOffMapArtyPhase::AdjustingBarrage1:
        return FString::Printf(TEXT("ADJUSTING -> BARRAGE 1%s"), *ShiftTag);
    case EOffMapArtyPhase::Barrage1:
        return FString::Printf(TEXT("BARRAGE 1 (%d/%d)%s"),
            RiverfrontOffMapArtyBarrageRounds - OffMapArtyMission.BarrageRoundsRemaining,
            RiverfrontOffMapArtyBarrageRounds, *ShiftTag);
    case EOffMapArtyPhase::InterBarragePause:
        return FString::Printf(TEXT("BARRAGE 2 IN %.0fs%s"), FMath::Max(0.0, OffMapArtyMission.PhaseResumeAt - Now), *ShiftTag);
    case EOffMapArtyPhase::Barrage2:
        return FString::Printf(TEXT("BARRAGE 2 (%d/%d)"),
            RiverfrontOffMapArtyBarrageRounds - OffMapArtyMission.BarrageRoundsRemaining,
            RiverfrontOffMapArtyBarrageRounds);
    case EOffMapArtyPhase::AwaitingImpact:
        return TEXT("SPLASH INBOUND");
    default:
        return TEXT("READY (VOICE)");
    }
}

bool ARiverfrontController::RequestOffMapArtillery(FVector2D Point, const ARiverfrontUnit* Observer,
    const FString& RequesterLabel, int32 InitialPrecisionM, const FString& AmmoType, bool bFromAutonomy)
{
    if (bOperational || bEncounterEnded || !Environment)
    {
        Notice = TEXT("Steel Rain off-map artillery is unavailable.");
        return false;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    const ARiverfrontUnit* EffectiveObserver = (Observer && Observer->IsAlive()) ? Observer : ResolveSelectedArtilleryObserver();
    if (!EffectiveObserver)
    {
        ClearQueuedMortarRadio(Now, false);
        QueueMortarRadioEvent(EMortarRadioEvent::CannotComply, 0, Now, false);
        Notice = TEXT("General, select a observer unit before calling for artillery support");
        return false;
    }
    if (OffMapArtyMission.bIsActive())
    {
        Notice = OffMapArtyMission.IsAwaitingAdjustment()
            ? TEXT("Steel Rain awaiting your command — say 'Steel Rain, fire for effect' or 'Left/Right/Add/Drop 100...'.")
            : TEXT("Steel Rain is already executing a fire mission — call Left/Right/Add/Drop 100 or a new grid to adjust next barrage.");
        return false;
    }
    if (Now < OffMapArtyMission.CooldownUntil)
    {
        Notice = FString::Printf(TEXT("Steel Rain battery rearming off-board (%.0fs remaining)."),
            FMath::CeilToDouble(OffMapArtyMission.CooldownUntil - Now));
        return false;
    }
    if (!Environment->GetPlayableBounds().IsInside(Point))
    {
        Notice = TEXT("Artillery target grid is outside the playable valley.");
        return false;
    }

    // Streamlined fast artillery protocol: single crisp FDC copy ("Steel Rain, copy. HE, fire for effect.") -> 2 spotting rounds!
    const int32 DialogueIndex = SelectNextMortarDialogue();
    ClearQueuedMortarRadio(Now, false);
    const double CopyDoneAt = QueueMortarRadioEvent(EMortarRadioEvent::SteelRainCopyHE, DialogueIndex, Now, false);

    const double PrevCooldown = OffMapArtyMission.CooldownUntil;
    OffMapArtyMission = {};
    OffMapArtyMission.Phase = EOffMapArtyPhase::CallForFire;
    OffMapArtyMission.ObserverUnit = const_cast<ARiverfrontUnit*>(EffectiveObserver);
    OffMapArtyMission.ObserverOrigin = EffectiveObserver->GetGroundPosition();
    OffMapArtyMission.ReferencePoint = Point;
    OffMapArtyMission.ActivePoint = Point;
    OffMapArtyMission.RequesterLabel = RequesterLabel.IsEmpty() ? TEXT("ACTUAL") : RequesterLabel;
    OffMapArtyMission.AmmoType = AmmoType.IsEmpty() ? TEXT("HE") : AmmoType.ToUpper();
    OffMapArtyMission.InitialPrecisionM = InitialPrecisionM;
    OffMapArtyMission.DialogueIndex = DialogueIndex;
    OffMapArtyMission.SpottingRemaining = RiverfrontOffMapArtySpottingRounds;
    OffMapArtyMission.SpottingImpacted = 0;
    OffMapArtyMission.BarrageIndex = 0;
    OffMapArtyMission.BarrageRoundsRemaining = 0;
    OffMapArtyMission.NextShotAt = CopyDoneAt + 0.25;
    OffMapArtyMission.CooldownUntil = PrevCooldown;
    OffMapArtyMission.Id = ++NextOffMapArtyMissionId;
    OffMapArtyMission.bFromAutonomy = bFromAutonomy;

    const FString GridStr = (InitialPrecisionM <= 5)
        ? RiverfrontGrid::WorldToGrid6(Point, Environment->GetPlayableBounds())
        : RiverfrontGrid::WorldToGrid4(Point, Environment->GetPlayableBounds());
    const bool bDangerClose = HasFriendlyInMortarZone(Point, RiverfrontOffMapArtyDispersion + RiverfrontOffMapArtyEffectRadius);
    Notice = bDangerClose
        ? FString::Printf(TEXT("DANGER CLOSE! STEEL RAIN %s on AB %s (Obs: %s) — 2 spotting rounds inbound!"),
            *OffMapArtyMission.AmmoType, *GridStr, *EffectiveObserver->GetCallsign())
        : FString::Printf(TEXT("Steel Rain, copy. %s on AB %s (Obs: %s) — firing 2 spotting rounds!"),
            *OffMapArtyMission.AmmoType, *GridStr, *EffectiveObserver->GetCallsign());
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_OFFMAP_ARTY_REQUEST id=%u obs=%s req=%s ammo=%s prec=%dm grid=%s x=%.1f y=%.1f"),
        OffMapArtyMission.Id, *EffectiveObserver->GetCallsign(), *OffMapArtyMission.RequesterLabel,
        *OffMapArtyMission.AmmoType, InitialPrecisionM, *GridStr, Point.X, Point.Y);
    if (IsVoiceDaemonConnected(Now))
    {
        SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
    }
    return true;
}

bool ARiverfrontController::ConfirmOffMapArtilleryFireForEffect()
{
    if (OffMapArtyMission.Phase != EOffMapArtyPhase::AwaitingAdjustment)
    {
        Notice = TEXT("Steel Rain is not awaiting Fire for Effect confirmation.");
        return false;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    ClearQueuedMortarRadio(Now, false);
    const double FfeDoneAt = QueueMortarRadioEvent(EMortarRadioEvent::SteelRainFFE, OffMapArtyMission.DialogueIndex, Now, false);
    OffMapArtyMission.Phase = EOffMapArtyPhase::AdjustingBarrage1;
    OffMapArtyMission.PhaseResumeAt = FfeDoneAt + 0.15;
    Notice = TEXT("STEEL RAIN // Fire for Effect — 6+6 heavy 155mm barrages inbound!");
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_OFFMAP_ARTY_FFE id=%u x=%.1f y=%.1f"),
        OffMapArtyMission.Id, OffMapArtyMission.ActivePoint.X, OffMapArtyMission.ActivePoint.Y);
    if (IsVoiceDaemonConnected(Now))
    {
        SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
    }
    return true;
}

bool ARiverfrontController::AdjustOffMapArtilleryOT(int32 RightDelta100, int32 AddDelta100, const FString& RequesterLabel)
{
    if (!Environment || !OffMapArtyMission.bIsActive() || !OffMapArtyMission.CanAcceptCorrection())
    {
        Notice = TEXT("No upcoming Steel Rain barrage left to correct.");
        return false;
    }
    const FVector2D ObsPos = GetOffMapArtyObserverPos();
    const FVector2D BaseRef = OffMapArtyMission.bHasPendingCorrection
        ? OffMapArtyMission.PendingCorrectionPoint : OffMapArtyMission.ReferencePoint;
    const FVector2D NewPoint = RiverfrontGrid::ApplyObserverTargetCorrection(
        ObsPos, BaseRef, RightDelta100, AddDelta100, Environment->GetPlayableBounds());
    return AdjustOffMapArtillery(NewPoint, RequesterLabel);
}

bool ARiverfrontController::AdjustOffMapArtillery(FVector2D NewPoint, const FString& RequesterLabel)
{
    if (bOperational || bEncounterEnded || !Environment)
    {
        Notice = TEXT("Steel Rain off-map artillery is unavailable.");
        return false;
    }
    if (!Environment->GetPlayableBounds().IsInside(NewPoint))
    {
        Notice = TEXT("Corrected artillery grid is outside the playable valley.");
        return false;
    }
    if (!OffMapArtyMission.bIsActive() || !OffMapArtyMission.CanAcceptCorrection())
    {
        Notice = TEXT("No upcoming Steel Rain barrage left to correct.");
        return false;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    const FString NewGrid = RiverfrontGrid::WorldToGrid6(NewPoint, Environment->GetPlayableBounds());
    const FString Req = RequesterLabel.IsEmpty() ? TEXT("ACTUAL") : RequesterLabel;

    if (OffMapArtyMission.Phase == EOffMapArtyPhase::AwaitingAdjustment)
    {
        OffMapArtyMission.ReferencePoint = NewPoint;
        OffMapArtyMission.ActivePoint = NewPoint;
        OffMapArtyMission.bHasPendingCorrection = false;
        OffMapArtyMission.CorrectionRequester = Req;
        ClearQueuedMortarRadio(Now, false);
        const double AdjDoneAt = QueueMortarRadioEvent(EMortarRadioEvent::SteelRainAdjust, OffMapArtyMission.DialogueIndex, Now, false);
        OffMapArtyMission.Phase = EOffMapArtyPhase::AdjustingBarrage1;
        OffMapArtyMission.PhaseResumeAt = AdjDoneAt + 0.15;
        Notice = FString::Printf(TEXT("STEEL RAIN // %s adjusted to AB %s — firing 6+6 155mm Fire for Effect!"), *Req, *NewGrid);
    }
    else if (OffMapArtyMission.Phase == EOffMapArtyPhase::CallForFire
        || OffMapArtyMission.Phase == EOffMapArtyPhase::Spotting
        || OffMapArtyMission.Phase == EOffMapArtyPhase::AdjustingBarrage1)
    {
        OffMapArtyMission.ReferencePoint = NewPoint;
        OffMapArtyMission.PendingCorrectionPoint = NewPoint;
        OffMapArtyMission.bHasPendingCorrection = true;
        OffMapArtyMission.CorrectionRequester = Req;
        if (OffMapArtyMission.Phase == EOffMapArtyPhase::CallForFire)
        {
            OffMapArtyMission.ActivePoint = NewPoint;
            OffMapArtyMission.bHasPendingCorrection = false;
        }
        Notice = FString::Printf(TEXT("STEEL RAIN // %s corrected Barrage 1 target to AB %s."), *Req, *NewGrid);
    }
    else if (OffMapArtyMission.Phase == EOffMapArtyPhase::Barrage2 && OffMapArtyMission.BarrageRoundsRemaining > 0)
    {
        OffMapArtyMission.ReferencePoint = NewPoint;
        OffMapArtyMission.ActivePoint = NewPoint;
        OffMapArtyMission.bHasPendingCorrection = false;
        OffMapArtyMission.CorrectionRequester = Req;
        Notice = FString::Printf(TEXT("STEEL RAIN // %s shifted remaining %d Barrage 2 shells to AB %s!"),
            *Req, OffMapArtyMission.BarrageRoundsRemaining, *NewGrid);
    }
    else
    {
        OffMapArtyMission.ReferencePoint = NewPoint;
        OffMapArtyMission.PendingCorrectionPoint = NewPoint;
        OffMapArtyMission.bHasPendingCorrection = true;
        OffMapArtyMission.CorrectionRequester = Req;
        Notice = FString::Printf(TEXT("STEEL RAIN // %s locked correction: Barrage 2 (6x 155mm) shifting to AB %s!"), *Req, *NewGrid);
    }

    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_OFFMAP_ARTY_ADJUST id=%u phase=%d req=%s new_grid=%s x=%.1f y=%.1f"),
        OffMapArtyMission.Id, static_cast<int32>(OffMapArtyMission.Phase), *Req, *NewGrid, NewPoint.X, NewPoint.Y);
    if (IsVoiceDaemonConnected(Now))
    {
        SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
    }
    return true;
}

void ARiverfrontController::CancelOffMapArtillery(bool bPlayRadio)
{
    if (!OffMapArtyMission.bIsActive())
    {
        return;
    }
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    const int32 ActiveDialogue = OffMapArtyMission.DialogueIndex;
    const bool bFiredAny = (OffMapArtyMission.SpottingRemaining < RiverfrontOffMapArtySpottingRounds || OffMapArtyMission.BarrageIndex > 0);
    ClearQueuedMortarRadio(Now, false);
    if (bPlayRadio)
    {
        QueueMortarRadioEvent(EMortarRadioEvent::Cancel, ActiveDialogue, Now, false);
    }
    const double NextCd = bFiredAny ? (Now + 18.0) : OffMapArtyMission.CooldownUntil;
    OffMapArtyMission = {};
    OffMapArtyMission.CooldownUntil = NextCd;
    if (bPlayRadio)
    {
        Notice = TEXT("STEEL RAIN // Check fire — off-map artillery mission cancelled.");
    }
}

double ARiverfrontController::LaunchOffMapArtilleryRound(FVector2D CenterPoint, double DispersionRadius, double Now, double MinSpreadM)
{
    const double Angle = FMath::FRand() * 2.0 * UE_PI;
    const double RadialFrac = FMath::Sqrt(FMath::FRand());
    const double Spread = FMath::Lerp(MinSpreadM, FMath::Max(MinSpreadM, DispersionRadius), RadialFrac);
    FVector2D Point = CenterPoint + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Spread;
    const FBox2D Bounds = Environment ? Environment->GetPlayableBounds() : FBox2D(FVector2D(-250.0, -250.0), FVector2D(250.0, 250.0));
    Point.X = FMath::Clamp(Point.X, Bounds.Min.X + 2.0, Bounds.Max.X - 2.0);
    Point.Y = FMath::Clamp(Point.Y, Bounds.Min.Y + 2.0, Bounds.Max.Y - 2.0);

    // Off-map friendly battery beyond western perimeter firing plunging 155mm high-angle shells
    const double SurfaceZ = Environment ? Environment->SurfaceZ(Point) : 0.0;
    const FVector Launch(
        (Bounds.Min.X - 260.0) * MortarCentimetresPerMetre,
        (Point.Y * 0.45 + FMath::FRandRange(-25.0, 25.0)) * MortarCentimetresPerMetre,
        (SurfaceZ + 125.0) * MortarCentimetresPerMetre);
    const double FlightSec = FMath::FRandRange(5.60f, 6.90f);
    const FVector TargetCm = FVector(Point, SurfaceZ + 0.06) * MortarCentimetresPerMetre;
    const FVector Impact = Environment ? Environment->HouseImpact(Launch, TargetCm, true) : TargetCm;

    ShotEffects.Add({Launch, Impact, Now, ERiverfrontSide::Allied, ERiverfrontShotKind::HeavyArtillery, FlightSec});
    PendingGrenades.Add({nullptr, nullptr, Impact, Now + FlightSec, RiverfrontOffMapArtyRoundDamage,
        ERiverfrontShotKind::HeavyArtillery, OffMapArtyMission.Id});
    bOppositionAlerted = true;
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_OFFMAP_ARTY_LAUNCH id=%u barrage=%d flight=%.2fs spread=%.1fm x=%.2f y=%.2f"),
        OffMapArtyMission.Id, OffMapArtyMission.BarrageIndex, FlightSec, Spread, Point.X, Point.Y);
    return FlightSec;
}

void ARiverfrontController::UpdateOffMapArtillery(double Now)
{
    if (!OffMapArtyMission.bIsActive() || !Environment)
    {
        return;
    }

    auto AnyShellsInFlight = [this]() -> bool
    {
        const uint32 ActiveId = OffMapArtyMission.Id;
        return PendingGrenades.ContainsByPredicate([ActiveId](const FRiverfrontPendingGrenade& Round)
        {
            return Round.Kind == ERiverfrontShotKind::HeavyArtillery && Round.MortarMissionId == ActiveId;
        });
    };

    // Phase 1: Full 6-element CFF radio protocol complete -> enter Spotting (2 spotting rounds)
    if (OffMapArtyMission.Phase == EOffMapArtyPhase::CallForFire)
    {
        if (Now < OffMapArtyMission.NextShotAt)
        {
            return;
        }
        OffMapArtyMission.Phase = EOffMapArtyPhase::Spotting;
        OffMapArtyMission.bShotAnnounced = false;
        OffMapArtyMission.bSplashAnnounced = false;
    }

    // Phase 2: Fire 2 staggered spotting shots -> wait for both to impact -> hold in AwaitingAdjustment
    if (OffMapArtyMission.Phase == EOffMapArtyPhase::Spotting)
    {
        if (OffMapArtyMission.SpottingRemaining > 0 && Now >= OffMapArtyMission.NextShotAt)
        {
            const double FlightSec = LaunchOffMapArtilleryRound(OffMapArtyMission.ActivePoint, 10.5, Now, 4.5);
            --OffMapArtyMission.SpottingRemaining;
            OffMapArtyMission.NextShotAt = Now + 1.55;
            if (!OffMapArtyMission.bShotAnnounced)
            {
                OffMapArtyMission.bShotAnnounced = true;
                OffMapArtyMission.FirstSalvoImpactAt = Now + FlightSec;
                QueueMortarRadioEvent(EMortarRadioEvent::FdcShot, OffMapArtyMission.DialogueIndex, Now + 0.05, false);
            }
        }
        if (OffMapArtyMission.bShotAnnounced && !OffMapArtyMission.bSplashAnnounced
            && Now >= OffMapArtyMission.FirstSalvoImpactAt - 2.8 && Now >= MortarRadioTail - 0.15)
        {
            OffMapArtyMission.bSplashAnnounced = true;
            QueueMortarRadioEvent(EMortarRadioEvent::FdcSplash, OffMapArtyMission.DialogueIndex, Now, false);
        }
        return;
    }

    // Phase 2b: Hold for caller's "Steel Rain, fire for effect" OR OT-line Left/Right/Add/Drop adjustment!
    if (OffMapArtyMission.Phase == EOffMapArtyPhase::AwaitingAdjustment)
    {
        if (OffMapArtyMission.bFromAutonomy && OffMapArtyMission.PhaseResumeAt > 0.0 && Now >= OffMapArtyMission.PhaseResumeAt)
        {
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_OFFMAP_ARTY_AUTO_STANDDOWN id=%u reason=awaiting_timeout"), OffMapArtyMission.Id);
            CancelOffMapArtillery(false);
        }
        return;
    }

    // Phase 3: FFE/Adjustment confirmation complete -> launch Barrage 1 (6 rounds)
    if (OffMapArtyMission.Phase == EOffMapArtyPhase::AdjustingBarrage1)
    {
        if (Now < OffMapArtyMission.PhaseResumeAt)
        {
            return;
        }
        if (OffMapArtyMission.bHasPendingCorrection)
        {
            OffMapArtyMission.ActivePoint = OffMapArtyMission.PendingCorrectionPoint;
            OffMapArtyMission.ReferencePoint = OffMapArtyMission.ActivePoint;
            OffMapArtyMission.bHasPendingCorrection = false;
        }
        OffMapArtyMission.Phase = EOffMapArtyPhase::Barrage1;
        OffMapArtyMission.BarrageIndex = 1;
        OffMapArtyMission.BarrageRoundsRemaining = RiverfrontOffMapArtyBarrageRounds;
        OffMapArtyMission.NextShotAt = Now;
        OffMapArtyMission.bShotAnnounced = false;
        OffMapArtyMission.bSplashAnnounced = false;
        OffMapArtyMission.bBarrage1CompleteNotified = false;
    }

    // Phase 4 & 6: Barrage 1 (6 shells) and Barrage 2 (6 shells)
    if (OffMapArtyMission.Phase == EOffMapArtyPhase::Barrage1 || OffMapArtyMission.Phase == EOffMapArtyPhase::Barrage2)
    {
        const bool bIsBarrage1 = (OffMapArtyMission.Phase == EOffMapArtyPhase::Barrage1);
        if (OffMapArtyMission.BarrageRoundsRemaining > 0 && Now >= OffMapArtyMission.NextShotAt)
        {
            const double FlightSec = LaunchOffMapArtilleryRound(OffMapArtyMission.ActivePoint, RiverfrontOffMapArtyDispersion, Now, 0.0);
            --OffMapArtyMission.BarrageRoundsRemaining;
            OffMapArtyMission.NextShotAt = Now + FMath::FRandRange(1.35f, 2.15f);
            if (!OffMapArtyMission.bShotAnnounced)
            {
                OffMapArtyMission.bShotAnnounced = true;
                OffMapArtyMission.FirstSalvoImpactAt = Now + FlightSec;
                QueueMortarRadioEvent(EMortarRadioEvent::FdcShot, OffMapArtyMission.DialogueIndex, Now + 0.05, false);
            }
        }
        if (OffMapArtyMission.bShotAnnounced && !OffMapArtyMission.bSplashAnnounced
            && Now >= OffMapArtyMission.FirstSalvoImpactAt - 2.8 && Now >= MortarRadioTail - 0.15)
        {
            OffMapArtyMission.bSplashAnnounced = true;
            QueueMortarRadioEvent(EMortarRadioEvent::FdcSplash, OffMapArtyMission.DialogueIndex, Now, false);
        }
        if (OffMapArtyMission.BarrageRoundsRemaining <= 0)
        {
            if (bIsBarrage1)
            {
                OffMapArtyMission.Phase = EOffMapArtyPhase::InterBarragePause;
                OffMapArtyMission.PhaseResumeAt = 0.0; // Starts 5s window once final Barrage 1 shell splashes
            }
            else
            {
                OffMapArtyMission.Phase = EOffMapArtyPhase::AwaitingImpact;
            }
        }
        return;
    }

    // Phase 5: Inter-barrage reload & correction window between Barrage 1 and Barrage 2
    if (OffMapArtyMission.Phase == EOffMapArtyPhase::InterBarragePause)
    {
        if (OffMapArtyMission.bShotAnnounced && !OffMapArtyMission.bSplashAnnounced
            && Now >= OffMapArtyMission.FirstSalvoImpactAt - 2.8 && Now >= MortarRadioTail - 0.15)
        {
            OffMapArtyMission.bSplashAnnounced = true;
            QueueMortarRadioEvent(EMortarRadioEvent::FdcSplash, OffMapArtyMission.DialogueIndex, Now, false);
        }
        if (AnyShellsInFlight())
        {
            return; // Let Barrage 1 finish splashing before opening the Barrage 2 correction window!
        }
        if (OffMapArtyMission.PhaseResumeAt <= 0.0)
        {
            OffMapArtyMission.PhaseResumeAt = Now + RiverfrontOffMapArtyInterBarragePauseSec;
            if (!OffMapArtyMission.bBarrage1CompleteNotified)
            {
                OffMapArtyMission.bBarrage1CompleteNotified = true;
                if (IsVoiceDaemonConnected(Now))
                {
                    SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
                }
            }
            return;
        }
        if (Now < OffMapArtyMission.PhaseResumeAt)
        {
            return;
        }
        double Barrage2StartAt = Now;
        if (OffMapArtyMission.bHasPendingCorrection)
        {
            OffMapArtyMission.ActivePoint = OffMapArtyMission.PendingCorrectionPoint;
            OffMapArtyMission.ReferencePoint = OffMapArtyMission.ActivePoint;
            OffMapArtyMission.bHasPendingCorrection = false;
            Barrage2StartAt = QueueMortarRadioEvent(EMortarRadioEvent::SteelRainAdjust, OffMapArtyMission.DialogueIndex, Now + 0.05, false) + 0.20;
        }
        OffMapArtyMission.Phase = EOffMapArtyPhase::Barrage2;
        OffMapArtyMission.BarrageIndex = 2;
        OffMapArtyMission.BarrageRoundsRemaining = RiverfrontOffMapArtyBarrageRounds;
        OffMapArtyMission.NextShotAt = Barrage2StartAt;
        OffMapArtyMission.bShotAnnounced = false;
        OffMapArtyMission.bSplashAnnounced = false;
        return;
    }

    // Phase 7: Wait for final Barrage 2 shells to impact -> End of Mission + Cooldown
    if (OffMapArtyMission.Phase == EOffMapArtyPhase::AwaitingImpact)
    {
        if (OffMapArtyMission.bShotAnnounced && !OffMapArtyMission.bSplashAnnounced
            && Now >= OffMapArtyMission.FirstSalvoImpactAt - 2.8 && Now >= MortarRadioTail - 0.15)
        {
            OffMapArtyMission.bSplashAnnounced = true;
            QueueMortarRadioEvent(EMortarRadioEvent::FdcSplash, OffMapArtyMission.DialogueIndex, Now, false);
        }
        if (!AnyShellsInFlight())
        {
            OffMapArtyMission.Id = 0;
            OffMapArtyMission.Phase = EOffMapArtyPhase::Idle;
            OffMapArtyMission.bHasPendingCorrection = false;
            OffMapArtyMission.CooldownUntil = Now + RiverfrontOffMapArtyCooldownSec;
            if (IsVoiceDaemonConnected(Now))
            {
                SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
            }
        }
    }
}

void ARiverfrontController::OnOffMapArtilleryImpact(uint32 MissionId, const FVector& Impact, double Now)
{
    (void)Impact;
    if (MissionId == 0 || OffMapArtyMission.Id != MissionId)
    {
        return;
    }
    if (OffMapArtyMission.Phase == EOffMapArtyPhase::Spotting)
    {
        ++OffMapArtyMission.SpottingImpacted;
        const bool bAnyStillInFlight = PendingGrenades.ContainsByPredicate([MissionId](const FRiverfrontPendingGrenade& Round)
        {
            return Round.Kind == ERiverfrontShotKind::HeavyArtillery && Round.MortarMissionId == MissionId;
        });
        // After BOTH spotting shots impact -> hold in AwaitingAdjustment until caller says "Steel Rain, fire for effect" OR OT Left/Right/Add/Drop!
        if (OffMapArtyMission.SpottingRemaining <= 0 && !bAnyStillInFlight)
        {
            if (OffMapArtyMission.bHasPendingCorrection)
            {
                OffMapArtyMission.ActivePoint = OffMapArtyMission.PendingCorrectionPoint;
                OffMapArtyMission.ReferencePoint = OffMapArtyMission.ActivePoint;
                OffMapArtyMission.bHasPendingCorrection = false;
                OffMapArtyMission.Phase = EOffMapArtyPhase::AdjustingBarrage1;
                const double AdjDoneAt = QueueMortarRadioEvent(EMortarRadioEvent::SteelRainAdjust, OffMapArtyMission.DialogueIndex, Now + 0.15, false);
                OffMapArtyMission.PhaseResumeAt = AdjDoneAt + 0.20;
            }
            else
            {
                OffMapArtyMission.Phase = EOffMapArtyPhase::AwaitingAdjustment;
                OffMapArtyMission.PhaseResumeAt = OffMapArtyMission.bFromAutonomy ? (Now + 14.0) : 0.0;
                const FString GridStr = Environment
                    ? RiverfrontGrid::WorldToGrid6(OffMapArtyMission.ReferencePoint, Environment->GetPlayableBounds())
                    : FString();
                Notice = FString::Printf(
                    TEXT("STEEL RAIN SPOTTING SPLASHED (AB %s) — say 'Steel Rain, fire for effect' or 'Left/Right/Add/Drop 100...'"),
                    *GridStr);
            }
            if (IsVoiceDaemonConnected(Now))
            {
                SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
            }
        }
        return;
    }
    if (OffMapArtyMission.Phase == EOffMapArtyPhase::AwaitingImpact)
    {
        const bool bAnyStillInFlight = PendingGrenades.ContainsByPredicate([MissionId](const FRiverfrontPendingGrenade& Round)
        {
            return Round.Kind == ERiverfrontShotKind::HeavyArtillery && Round.MortarMissionId == MissionId;
        });
        if (!bAnyStillInFlight)
        {
            OffMapArtyMission.Id = 0;
            OffMapArtyMission.Phase = EOffMapArtyPhase::Idle;
            OffMapArtyMission.bHasPendingCorrection = false;
            OffMapArtyMission.CooldownUntil = Now + RiverfrontOffMapArtyCooldownSec;
            if (IsVoiceDaemonConnected(Now))
            {
                SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
            }
        }
    }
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
