#include "RiverfrontGame.h"

#include "AudioMixerBlueprintLibrary.h"
#include "Engine/World.h"
#include "Sound/SoundAttenuation.h"
#include "Kismet/GameplayStatics.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontUnit.h"
#include "Sound/SoundBase.h"

namespace
{
// These are map balance settings and animation timings for Riverfront.
constexpr double Metre = 100.0;
constexpr double SpotterReach = 48.0;
constexpr double MortarMapReach = 89.0;
constexpr double RequestDelay = 1.10;
constexpr double FollowDistance = 5.7;
}

void ARiverfrontController::MortarGeneral() { SelectMortarMode(ERiverfrontMortarMode::General); }
void ARiverfrontController::MortarDirect() { SelectMortarMode(ERiverfrontMortarMode::Direct); }
void ARiverfrontController::MortarAttached() { SelectMortarMode(ERiverfrontMortarMode::Attached); }

void ARiverfrontController::SelectMortarMode(ERiverfrontMortarMode Mode)
{
    if (bOperational || bEncounterEnded || !MortarSection || Selected != MortarSection || !Selected->IsAlive() || Mode == MortarMode)
    {
        return;
    }
    const bool bNowAttached = Mode == ERiverfrontMortarMode::Attached;
    if (!bNowAttached && MortarSection->IsMortarSplit() &&
        !MortarSection->OrderMove(MortarSection->GetMortarRallyPoint()))
    {
        Notice = TEXT("No route back to the reserve. Move the team closer and try again.");
        return;
    }
    MortarMode = Mode;
    CancelMortarMission();
    if (bNowAttached)
    {
        MortarSection->StopOrders();
        MortarSection->SetMortarAttached(true);
    }
    if (Mode == ERiverfrontMortarMode::General)
    {
        MortarSupportSquad.Reset();
    }
    NextMortarFollowAt = 0.0;
    Notice.Reset();
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_MODE mode=%d"), static_cast<int32>(Mode));
}

bool ARiverfrontController::AssignMortarSupport(ARiverfrontUnit& Squad)
{
    if (MortarMode == ERiverfrontMortarMode::General || !Squad.IsInfantry() ||
        !Squad.IsAlive() || Squad.GetSide() != MortarSection->GetSide())
    {
        return false;
    }
    CancelMortarMission();
    MortarSupportSquad = &Squad;
    if (MortarMode == ERiverfrontMortarMode::Attached)
    {
        MortarSection->StopOrders();
    }
    NextMortarFollowAt = 0.0;
    Notice.Reset();
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_ASSIGN squad=%s"), *Squad.GetCallsign());
    return true;
}

ARiverfrontUnit* ARiverfrontController::FindMortarObserver(FVector2D Point, const ARiverfrontUnit* Requester) const
{
    ARiverfrontUnit* Best = nullptr;
    double MaxDistance = FMath::Square(SpotterReach);
    for (ARiverfrontUnit* Unit : Units)
    {
        if ((Requester && Unit != Requester) || !Unit->IsInfantry() || !Unit->IsAlive() || Unit->GetSide() != MortarSection->GetSide() ||
            (MortarMode != ERiverfrontMortarMode::General && Unit != MortarSupportSquad.Get()))
        {
            continue;
        }
        const double Distance = FVector2D::DistSquared(Unit->GetGroundPosition(), Point);
        if (Distance <= MaxDistance && Environment->HasClearShot(Unit->GetGroundPosition(), Point))
        {
            MaxDistance = Distance;
            Best = Unit;
        }
    }
    return Best;
}

bool ARiverfrontController::HasFriendlyAtMortarPoint(FVector2D Point) const
{
    const bool bReserveNearby = MortarSection->IsMortarSplit() &&
        FVector2D::DistSquared(MortarSection->GetMortarRallyPoint(), Point) <= FMath::Square(RiverfrontMortarMarkedRadius);
    return bReserveNearby || Units.ContainsByPredicate([this, Point](const ARiverfrontUnit* Unit)
    {
        return Unit->IsAlive() && Unit->GetSide() == MortarSection->GetSide() &&
            FVector2D::DistSquared(Unit->GetGroundPosition(), Point) <= FMath::Square(RiverfrontMortarMarkedRadius);
    });
}

bool ARiverfrontController::RequestMortarFire(FVector2D Point, const ARiverfrontUnit* Requester)
{
    if (!MortarSection || !MortarSection->IsAlive() || bOperational || bEncounterEnded)
    {
        if (Requester)
        {
            Notice = TEXT("Mortar support is unavailable.");
        }
        return false;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    const ARiverfrontUnit* Supported = MortarSupportSquad.Get();
    if (MortarAmmo <= 0)
    {
        Notice = TEXT("Mortar section is out of rounds.");
    }
    else if (MortarMission.Id != 0 || Now < MortarNextRequestAt || Now < MortarRadioTail ||
        PendingGrenades.ContainsByPredicate([](const FRiverfrontPendingGrenade& Round)
        {
            return Round.Kind == ERiverfrontShotKind::Mortar;
        }))
    {
        Notice = TEXT("Mortar section is still cycling.");
    }
    else if (MortarMode != ERiverfrontMortarMode::General && (!Supported || !Supported->IsAlive()))
    {
        Notice = TEXT("Right-click a friendly infantry squad to assign support.");
    }
    else if (MortarMode != ERiverfrontMortarMode::General && Requester && Requester != Supported)
    {
        Notice = FString::Printf(TEXT("Mortar support is assigned to %s."), *Supported->GetCallsign());
    }
    else if (MortarMode != ERiverfrontMortarMode::Attached && MortarSection->IsMortarSplit())
    {
        Notice = TEXT("Wait for the teams to regroup.");
    }
    else if (!MortarSection->IsMortarReady(Now) ||
        (MortarMode == ERiverfrontMortarMode::Attached &&
            FVector2D::DistSquared(MortarSection->GetGroundPosition(), Supported->GetGroundPosition()) > FMath::Square(FollowDistance)))
    {
        Notice = TEXT("Wait for the mortar team to set up.");
    }
    else if (!Environment->CanMoveTo(Point, 0.0f) ||
        FVector2D::DistSquared(MortarSection->GetGroundPosition(), Point) > FMath::Square(MortarMapReach))
    {
        Notice = TEXT("Choose a ground point inside the section's game range.");
    }
    else if (HasFriendlyAtMortarPoint(Point))
    {
        Notice = TEXT("Fire request blocked. Friendly unit near the marker.");
    }
    else if (ARiverfrontUnit* Observer = FindMortarObserver(Point, Requester))
    {
        MortarMission = {Observer, Point, Now + RequestDelay,
            FMath::Min(MortarAmmo, MortarMode == ERiverfrontMortarMode::Attached ? 1 : 2), 0, Requester != nullptr};
        MortarMission.Id = ++NextMortarMissionId;
        QueueMortarRadio(EMortarRadioEvent::Request, Observer, Now);
        MortarMission.NextLaunchAt = FMath::Max(MortarMission.NextLaunchAt,
            QueueMortarRadio(EMortarRadioEvent::Confirm, nullptr, Now));
        Notice.Reset();
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_REQUEST mode=%d observer=%s rounds=%d"),
            static_cast<int32>(MortarMode), *Observer->GetCallsign(), MortarMission.RoundsRemaining);
        return true;
    }
    else
    {
        Notice = TEXT("No eligible friendly squad can see that point.");
    }
    return false;
}

void ARiverfrontController::CancelMortarMission()
{
    if (MortarMission.Id == 0)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    ClearQueuedMortarRadio(Now);
    QueueMortarRadio(EMortarRadioEvent::Cancel, nullptr, Now);
    MortarMission.Id = 0;
    MortarMission.RoundsRemaining = 0;
    MortarMission.bAwaitingImpact = false;
}

void ARiverfrontController::UpdateMortarMission(double Now)
{
    if (!MortarSection || !MortarSection->IsAlive())
    {
        CancelMortarMission();
        return;
    }
    const ARiverfrontUnit* Supported = MortarSupportSquad.Get();
    if (MortarMode != ERiverfrontMortarMode::Attached && MortarSection->IsMortarSplit() &&
        !MortarSection->IsMoving() && FVector2D::DistSquared(MortarSection->GetGroundPosition(),
            MortarSection->GetMortarRallyPoint()) <= FMath::Square(1.8))
    {
        MortarSection->SetMortarAttached(false);
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_REGROUPED"));
    }
    if (MortarMode == ERiverfrontMortarMode::Attached && Supported && Supported->IsAlive() &&
        Now >= NextMortarFollowAt && FVector2D::DistSquared(MortarSection->GetGroundPosition(), Supported->GetGroundPosition()) >
            FMath::Square(FollowDistance))
    {
        NextMortarFollowAt = Now + .65;
        const FVector Forward = Supported->GetActorForwardVector();
        const FVector2D Destination = Supported->GetGroundPosition() - FVector2D(Forward.X, Forward.Y) * 3.5;
        if (!MortarSection->IsMoving() || FVector2D::DistSquared(MortarSection->GetDestination(), Destination) > FMath::Square(2.0))
        {
            CancelMortarMission();
            if (!MortarSection->OrderMove(Destination) && !MortarSection->IsMoving())
            {
                MortarSection->OrderMove(Supported->GetGroundPosition());
            }
        }
    }
    if (MortarMission.RoundsRemaining <= 0 || MortarMission.bAwaitingImpact ||
        Now < MortarMission.NextLaunchAt || Now < MortarRadioUntil)
    {
        return;
    }
    ARiverfrontUnit* Observer = MortarMission.bLockObserver && !MortarMission.Observer.IsValid()
        ? nullptr : FindMortarObserver(MortarMission.Point, MortarMission.bLockObserver ? MortarMission.Observer.Get() : nullptr);
    if (!MortarSection->IsMortarReady(Now) || !Observer || HasFriendlyAtMortarPoint(MortarMission.Point))
    {
        CancelMortarMission();
        if (Selected == MortarSection)
        {
            Notice = TEXT("Fire request cancelled. Spotter, setup, or safety changed.");
        }
        return;
    }
    MortarMission.Observer = Observer;
    LaunchMortarRound(MortarMission.Point, MortarMission.TeamIndex++, Now);
    --MortarMission.RoundsRemaining;
    --MortarAmmo;
    MortarMission.bAwaitingImpact = true;
    QueueMortarRadio(EMortarRadioEvent::Away, nullptr, Now + .08);
    MortarNextRequestAt = Now + 2.2;
    bOppositionAlerted = true;
}

void ARiverfrontController::OnMortarImpact(uint32 MissionId, const FVector& Impact, double Now)
{
    if (MissionId == 0 || MortarMission.Id != MissionId)
    {
        return;
    }
    MortarMission.bAwaitingImpact = false;
    if (MortarMission.RoundsRemaining == 0)
    {
        QueueMortarRadio(EMortarRadioEvent::Finish, nullptr, Now + .18);
        MortarMission.Id = 0;
        return;
    }
    ARiverfrontUnit* Observer = MortarMission.Observer.Get();
    const FVector2D GroundImpact(Impact.X / Metre, Impact.Y / Metre);
    if (!Observer || !Observer->IsAlive() || !FindMortarObserver(GroundImpact, Observer))
    {
        if (Observer && Observer->IsAlive())
        {
            QueueMortarRadio(EMortarRadioEvent::Lost, Observer, Now + .24);
        }
        QueueMortarRadio(EMortarRadioEvent::Hold, nullptr, Now + .24);
        MortarMission.Id = 0;
        MortarMission.RoundsRemaining = 0;
        Notice = TEXT("Mortar support holding. Observer lost sight of the impact.");
        return;
    }
    // This is a fictional accuracy bonus on another round at the same game marker.
    // A teammate reacts beside the observer. Leave space for the radio reply.
    USoundBase* Local = PlaySpatialTake(MortarLocalVoices, LastMortarVoice, Observer->GetActorLocation(), .62f, LocalVoiceAttenuation);
    const double ReplyAt = Now + (Local ? FMath::Max(.24, Local->GetDuration() - .12) : .24);
    MortarMission.bTightenNext = FVector2D::DistSquared(GroundImpact, MortarMission.Point) > FMath::Square(1.05);
    QueueMortarRadio(MortarMission.bTightenNext ? EMortarRadioEvent::Adjust : EMortarRadioEvent::Keep, Observer, ReplyAt);
    MortarMission.NextLaunchAt = QueueMortarRadio(MortarMission.bTightenNext ? EMortarRadioEvent::ConfirmAdjust :
        EMortarRadioEvent::ConfirmKeep, nullptr, ReplyAt);
}

void ARiverfrontController::LaunchMortarRound(FVector2D Point, int32 TeamIndex, double Now)
{
    const double Angle = FMath::FRand() * 2.0 * UE_PI;
    const float Spread = FMath::FRandRange(0.55f, RiverfrontMortarMaximumScatter) * (MortarMission.bTightenNext ? .46f : 1.0f);
    Point += FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Spread;
    const FVector Launch = MortarSection->MortarLaunchPoint(TeamIndex);
    const FVector Impact(Point.X * Metre, Point.Y * Metre, Environment->SurfaceZ(Point) * Metre + 4.0);
    ShotEffects.Add({Launch, Impact, Now, MortarSection->GetSide(), ERiverfrontShotKind::Mortar});
    PendingGrenades.Add({MortarSection.Get(), nullptr, Impact, Now + RiverfrontMortarFlight, 12,
        ERiverfrontShotKind::Mortar, MortarMission.Id});
    USoundBase* Cue = PlaySpatialTake(MortarLaunchSounds, LastMortarLaunch, Launch, .92f, WeaponAttenuation);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_LAUNCH team=%d x=%.2f y=%.2f ammo=%d cue=%s"),
        TeamIndex + 1, Point.X, Point.Y, MortarAmmo - 1, *GetNameSafe(Cue));
}

FString ARiverfrontController::GetMortarDetail() const
{
    if (MortarMode == ERiverfrontMortarMode::General)
    {
        return TEXT("2 TEAMS  /  ANY SPOTTER");
    }
    const ARiverfrontUnit* Squad = MortarSupportSquad.Get();
    return FString::Printf(TEXT("%s  /  %s"), MortarMode == ERiverfrontMortarMode::Attached ? TEXT("1 TEAM") : TEXT("2 TEAMS"),
        Squad && Squad->IsAlive() ? *Squad->GetCallsign() : TEXT("RMB A FRIENDLY SQUAD"));
}

FString ARiverfrontController::GetMortarStatus() const
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (MortarMode != ERiverfrontMortarMode::Attached && MortarSection->IsMortarSplit())
    {
        return MortarSection->IsMoving() ? TEXT("REGROUPING WITH RESERVE") : TEXT("MOVE TO RESERVE TO REGROUP");
    }
    if (!MortarSection->IsMortarReady(Now))
    {
        return MortarSection->IsMoving() ? TEXT("RELOCATING") : TEXT("SETTING UP");
    }
    if (MortarMission.bAwaitingImpact)
    {
        return TEXT("ROUND IN FLIGHT");
    }
    if (MortarMission.RoundsRemaining > 0)
    {
        const ARiverfrontUnit* Observer = MortarMission.Observer.Get();
        return FString::Printf(TEXT("%s  /  %d QUEUED"), Observer ? *Observer->GetCallsign() : TEXT("REQUEST"),
            MortarMission.RoundsRemaining);
    }
    FVector AimPoint;
    if (GetMortarAimPoint(AimPoint))
    {
        return TEXT("ROUNDS IN FLIGHT");
    }
    return MortarAmmo <= 0 ? TEXT("OUT OF ROUNDS") : (Now < MortarNextRequestAt ? TEXT("CYCLING") : TEXT("READY FOR FIRE REQUEST"));
}

bool ARiverfrontController::GetMortarAimPoint(FVector& Point) const
{
    if (MortarMission.RoundsRemaining <= 0 && !PendingGrenades.ContainsByPredicate([](const FRiverfrontPendingGrenade& Round)
    {
        return Round.Kind == ERiverfrontShotKind::Mortar;
    }))
    {
        return false;
    }
    const FVector2D Ground = MortarMission.Point;
    Point = FVector(Ground.X, Ground.Y, Environment->SurfaceZ(Ground) + .07) * Metre;
    return true;
}

void ARiverfrontController::RunMortarCapture()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (CaptureStage == 0)
    {
        Selected = MortarSection;
        FocusSelected();
        Zoom = .043;
        CaptureStage = 1;
    }
    else if (CaptureStage == 1 && CaptureTime >= 1.65)
    {
        Capture(TEXT("mortar-section"));
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 1.95)
    {
        SelectMortarMode(ERiverfrontMortarMode::Direct);
        AssignMortarSupport(*Units[2]);
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 2.35)
    {
        RequestMortarFire(Units[6]->GetGroundPosition(), Units[1]);
        Capture(TEXT("mortar-direct-support"));
        CaptureStage = 4;
    }
    else if (CaptureStage == 4 && CaptureTime >= 2.65)
    {
        Selected = Units[2];
        Focus = (MortarSection->GetGroundPosition() + Units[6]->GetGroundPosition()) * .5;
        Zoom = .42;
        HighAngle();
        if (RequestMortarFire(Units[6]->GetGroundPosition(), Selected.Get()))
        {
            CaptureStage = 5;
        }
    }
    else if (CaptureStage == 5 && CaptureTime >= 3.10)
    {
        Selected = MortarSection;
        Capture(TEXT("mortar-direct-request"));
        CaptureStage = 6;
    }
    else if (CaptureStage == 6 && MortarMission.Id == 0 && Now >= MortarRadioTail)
    {
        SelectMortarMode(ERiverfrontMortarMode::Attached);
        NextFrameCapture = CaptureTime;
        CaptureStage = 7;
    }
    else if (CaptureStage == 7 && CaptureTime >= NextFrameCapture + 4.95)
    {
        Focus = (MortarSection->GetGroundPosition() + MortarSection->GetMortarRallyPoint()) * .5;
        Zoom = .18;
        LowAngle();
        UpdateCamera(0.0f, true);
        CaptureStage = 8;
    }
    else if (CaptureStage == 8 && CaptureTime >= NextFrameCapture + 5.45)
    {
        RequestMortarFire(Units[6]->GetGroundPosition(), Units[2]);
        Capture(TEXT("mortar-attached"));
        CaptureStage = 9;
    }
    else if (CaptureStage == 9 && MortarMission.Id == 0 && Now >= MortarRadioTail)
    {
        SelectMortarMode(ERiverfrontMortarMode::General);
        Focus = (MortarSection->GetMortarRallyPoint() + Units[6]->GetGroundPosition()) * .5;
        Zoom = .42;
        HighAngle();
        CaptureStage = 10;
    }
    else if (CaptureStage == 10 && !MortarSection->IsMortarSplit() &&
        MortarSection->IsMortarReady(GetWorld()->GetTimeSeconds()))
    {
        if (RequestMortarFire(Units[6]->GetGroundPosition()))
        {
            NextFrameCapture = CaptureTime;
            CaptureStage = 11;
        }
    }
    else if (CaptureStage == 11 && CaptureTime >= NextFrameCapture + .50)
    {
        Capture(TEXT("mortar-general-request"));
        CaptureStage = 12;
    }
    else if (CaptureStage == 12 && MortarMission.bAwaitingImpact)
    {
        Capture(TEXT("mortar-in-flight"));
        CaptureStage = 13;
    }
    else if (CaptureStage == 13 && MortarMission.TeamIndex == 2 && MortarMission.Id == 0)
    {
        Capture(TEXT("mortar-impacts"));
        CaptureStage = 14;
    }
}

void ARiverfrontController::RunMortarRadioCapture()
{
    if (CaptureStage == 0)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("RiverfrontRecordMix")))
        {
            UAudioMixerBlueprintLibrary::StartRecordingOutput(this, 30.f);
        }
        Selected = MortarSection;
        Focus = FMath::Lerp(MortarSection->GetGroundPosition(), Units[6]->GetGroundPosition(), .58);
        Zoom = .4;
        HighAngle();
        CaptureStage = 1;
    }
    else if (CaptureStage == 1 && CaptureTime >= 1.5)
    {
        if (RequestMortarFire(Units[6]->GetGroundPosition(), Units[2]))
        {
            CaptureStage = 2;
        }
    }
    else if (CaptureStage == 2 && MortarMission.Id == 0 && GetWorld()->GetTimeSeconds() > MortarRadioTail + .6)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("RiverfrontRecordMix")))
        {
            UAudioMixerBlueprintLibrary::StopRecordingOutput(this, EAudioRecordingExportType::WavFile,
                TEXT("mortar-mission-mix"), CaptureDirectory);
        }
        if (RequestMortarFire(Units[6]->GetGroundPosition(), Units[2]))
        {
            CaptureStage = 3;
        }
    }
}
