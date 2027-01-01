#include "RiverfrontGame.h"

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontGrenadeImpact.h"
#include "RiverfrontUnit.h"

int32 ARiverfrontController::GetActiveCount(ERiverfrontSide Side) const
{
    int32 Count = 0;
    for (const ARiverfrontUnit* Unit : Units)
    {
        Count += Unit->IsAlive() && Unit->GetSide() == Side;
    }
    return Count;
}

void ARiverfrontController::IssueAttack(ARiverfrontUnit& Target)
{
    PruneInvalidSelections();
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    if (Environment && IsVoiceDaemonConnected(Now))
    {
        if (const FRiverfrontTaskForce* TF = FindActiveTaskForceForSelection())
        {
            const FString GridLbl = RiverfrontGrid::WorldToGrid4(Target.GetGroundPosition(), Environment->GetPlayableBounds());
            SendTaskForceCommandEvent(Now, *TF, TEXT("attack"), GridLbl, Target.GetCallsign());
            Notice = FString::Printf(TEXT("TASK FORCE %s // AI coordinating attack on %s (AB %s)..."),
                *TF->Callsign, *Target.GetCallsign(), *GridLbl);
            return;
        }
    }
    bool bAnyOrdered = false;
    for (ARiverfrontUnit* Unit : SelectedUnits)
    {
        if (!Unit || !Unit->IsAlive() || Unit->IsEmbarked())
        {
            continue;
        }
        if (Unit->IsMortar())
        {
            RequestMortarFire(Target.GetGroundPosition(), ERiverfrontMortarFireKind::Unit, &Target);
            bAnyOrdered = true;
            continue;
        }
        if (!PersonallySpots(*Unit, Target))
        {
            const auto* Contact = EnemyIntel.Find(&Target);
            FString Reason;
            if (Contact && Contact->IsFresh(GetWorld()->GetTimeSeconds()) && Unit->IsInfantry()
                && Unit->OrderSuppressiveFire(Contact->LastKnownPos, nullptr, GetWorld()->GetTimeSeconds(), Reason))
            {
                Unit->SetReportFireEnd(GetWorld()->GetTimeSeconds() + RiverfrontSuppressDuration, &Target);
                auto Report = *Contact;
                if (Report.State == ERiverfrontContact::Spotted) Report.State = ERiverfrontContact::Lost;
                Unit->RefreshSuppression(Target, Report, GetWorld()->GetTimeSeconds());
                bAnyOrdered = true;
            }
            continue;
        }
        if (Unit->OrderAttack(Target))
        {
            bAnyOrdered = true;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_ATTACK_ORDER attacker=%s target=%s"),
                *Unit->GetCallsign(), *Target.GetCallsign());
        }
    }
    if (bAnyOrdered)
    {
        Notice.Reset();
    }
}

void ARiverfrontController::StopSelected()
{
    PruneInvalidSelections();
    if (!bOperational && !SelectedUnits.IsEmpty())
    {
        bBoundOrderMode = false;
        bFragOrderMode = false;
        bSmokeOrderMode = false;
        bSuppressOrderMode = false;
        bAT4OrderMode = false;
        bMortarAreaOrderMode = false;
        bMortarTargetedOrderMode = false;
        bCASZoneOrderMode = false;
        for (ARiverfrontUnit* Unit : SelectedUnits)
        {
            if (!Unit)
            {
                continue;
            }
            Unit->StopOrders();
            if (Unit->IsMortar())
            {
                CancelMortarMission();
            }
        }
        Notice.Reset();
    }
}

void ARiverfrontController::UnloadTransport()
{
    if (!bOperational && FindSelectedMortar() != nullptr)
    {
        ToggleSelectedMortarDeploy();
        return;
    }
    if (!bOperational && Selected && Selected->IsBlackHawk())
    {
        if (Selected->OrderUnload())
        {
            Notice = FString::Printf(TEXT("%s descending to unload"), *Selected->GetCallsign());
        }
        else
        {
            Notice = TEXT("No squad aboard");
        }
    }
}

void ARiverfrontController::RestartEncounter()
{
    if (bBoardMenu)
    {
        return;
    }
    UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}

void ARiverfrontController::SwitchMap()
{
    const FName TargetLevel(TEXT("/Game/Maps/Bootstrap"));
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SWITCH_MAP target=%s"), *TargetLevel.ToString());
    UGameplayStatics::OpenLevel(this, TargetLevel);
}

bool ARiverfrontController::IsTargetVisibleToUnit(const ARiverfrontUnit& Unit, const ARiverfrontUnit& Candidate, double Now) const
{
    return PersonallySpots(Unit, Candidate) && Unit.CanDirectFire(Candidate)
        && Unit.AllowsFire(Now, FVector2D::Distance(Unit.GetGroundPosition(), Candidate.GetGroundPosition()) * RiverfrontTacticalMetresPerUnit);
}

int32 ARiverfrontController::CountFriendly40mmInFlightOn(ERiverfrontSide Side, const ARiverfrontUnit& Target) const
{
    int32 Count = 0;
    for (const FRiverfrontPendingGrenade& G : PendingGrenades)
    {
        if (G.Kind != ERiverfrontShotKind::Grenade)
        {
            continue;
        }
        const ARiverfrontUnit* Attacker = G.Attacker.Get();
        if (Attacker && Attacker->GetSide() == Side && G.Target.Get() == &Target)
        {
            ++Count;
        }
    }
    for (const FRiverfrontPendingShot& S : PendingShots)
    {
        const ARiverfrontUnit* Attacker = S.Attacker.Get();
        if (Attacker && Attacker->IsHumvee() && Attacker->GetSide() == Side && S.Target.Get() == &Target)
        {
            ++Count;
        }
    }
    return Count;
}

double ARiverfrontController::TimeSinceSide40mmOn(ERiverfrontSide Side, const ARiverfrontUnit& Target, double Now) const
{
    const int32 S = (Side == ERiverfrontSide::Allied) ? 0 : 1;
    if (const double* LastAt = Last40mmLaunchOnTarget[S].Find(&Target))
    {
        return FMath::Max(0.0, Now - *LastAt);
    }
    return 1e9;
}

void ARiverfrontController::RecordSide40mmLaunch(ERiverfrontSide Side, const ARiverfrontUnit& Target, double Now, bool bMounted)
{
    const int32 S = (Side == ERiverfrontSide::Allied) ? 0 : 1;
    Last40mmLaunchOnTarget[S].FindOrAdd(&Target) = Now;
    LastSide40mmLaunchAt[S] = FMath::Max(LastSide40mmLaunchAt[S], Now);
    if (bMounted)
    {
        LastSideHumveeBurstAt[S] = FMath::Max(LastSideHumveeBurstAt[S], Now);
    }
    else
    {
        LastSideM203LaunchAt[S] = FMath::Max(LastSideM203LaunchAt[S], Now);
    }
}

ARiverfrontUnit* ARiverfrontController::Select40mmTargetForUnit(const ARiverfrontUnit& Unit, ARiverfrontUnit* PrimaryTarget, double Now) const
{
    if (Unit.GetAttackTarget() != nullptr)
    {
        return PrimaryTarget;
    }

    const ERiverfrontSide Side = Unit.GetSide();
    ARiverfrontUnit* Best = nullptr;
    double BestScore = TNumericLimits<double>::Max();

    for (ARiverfrontUnit* Candidate : Units)
    {
        if (!Candidate || !Candidate->IsAlive() || Candidate->IsEmbarked())
        {
            continue;
        }
        if (!IsTargetVisibleToUnit(Unit, *Candidate, Now))
        {
            continue;
        }
        if (Candidate->IsInfantry() && Candidate->IsAnySoldierInMelee())
        {
            continue;
        }
        const double Dist = FVector2D::Distance(Unit.GetGroundPosition(), Candidate->GetGroundPosition());
        const double TacticalDistM = Dist * RiverfrontTacticalMetresPerUnit;
        if (Side == ERiverfrontSide::Allied && (TacticalDistM > 350.0 || TacticalDistM < Riverfront40mmMinRange))
        {
            continue;
        }

        const int32 InFlight = CountFriendly40mmInFlightOn(Side, *Candidate);
        const double RecentAge = TimeSinceSide40mmOn(Side, *Candidate, Now);
        int32 OtherHumveesTargeting = 0;
        for (const ARiverfrontUnit* Other : Units)
        {
            if (Other && Other != &Unit && Other->IsAlive() && !Other->IsEmbarked()
                && Other->GetSide() == Side && Other->IsHumvee()
                && Other->GetEffectiveEngagementTarget() == Candidate)
            {
                ++OtherHumveesTargeting;
            }
        }

        double Score = Dist;
        Score += InFlight * 85.0;
        if (RecentAge < 10.0)
        {
            Score += (10.0 - RecentAge) * 14.0;
        }
        Score += OtherHumveesTargeting * 70.0;
        if (Candidate->IsInfantry())
        {
            if (Environment && Environment->IsInDirectionalCover(Candidate->GetGroundPosition(), Unit.GetGroundPosition()))
            {
                Score -= 12.0; // Prefer flushing covered enemies with 40 mm HE
            }
            if (Candidate->GetLivingSoldierCount() >= 3)
            {
                Score -= 6.0;
            }
        }
        Score += FMath::FRandRange(0.0f, 8.0f);

        if (Score < BestScore)
        {
            BestScore = Score;
            Best = Candidate;
        }
    }
    return Best ? Best : PrimaryTarget;
}

bool ARiverfrontController::ShouldDefer40mmLaunch(const ARiverfrontUnit& Unit, const ARiverfrontUnit& Target, double Now, bool bMounted) const
{
    const int32 S = (Unit.GetSide() == ERiverfrontSide::Allied) ? 0 : 1;
    const double TargetAge = TimeSinceSide40mmOn(Unit.GetSide(), Target, Now);
    const int32 InFlight = CountFriendly40mmInFlightOn(Unit.GetSide(), Target);

    if (bMounted)
    {
        // Check if ANOTHER friendly Humvee already has queued MK19 follow-up rounds on this target
        for (const FRiverfrontPendingShot& Shot : PendingShots)
        {
            const ARiverfrontUnit* Attacker = Shot.Attacker.Get();
            if (Attacker && Attacker != &Unit && Attacker->IsHumvee()
                && Attacker->GetSide() == Unit.GetSide() && Shot.Target.Get() == &Target)
            {
                return true;
            }
        }
        return (TargetAge < 2.2) || ((Now - LastSideHumveeBurstAt[S]) < 1.15);
    }

    // Infantry M203: never launch into a target with an in-flight friendly 40 mm round or right after another M203
    return (InFlight > 0) || (TargetAge < 3.8) || ((Now - LastSideM203LaunchAt[S]) < 1.25);
}

ARiverfrontUnit* ARiverfrontController::FindGuardTarget(const ARiverfrontUnit& Unit) const
{
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;

    // Collect all currently visible direct-fire candidates
    TArray<ARiverfrontUnit*, TInlineAllocator<12>> Visible;
    for (ARiverfrontUnit* Candidate : Units)
    {
        if (Candidate && IsTargetVisibleToUnit(Unit, *Candidate, Now))
        {
            Visible.Add(Candidate);
        }
    }
    if (Visible.IsEmpty())
    {
        return nullptr;
    }

    // Sticky auto-target reuse prevents frame-to-frame ping-ponging across enemies
    if (ARiverfrontUnit* Prev = Unit.GetAutoEngagementTarget())
    {
        if (Now < Unit.GetAutoTargetHoldUntil() && Visible.Contains(Prev))
        {
            const double PrevDist = FVector2D::Distance(Unit.GetGroundPosition(), Prev->GetGroundPosition());
            bool bCloserThreatEmerges = false;
            if (!Unit.IsHumvee() && PrevDist > 11.0)
            {
                for (const ARiverfrontUnit* Candidate : Visible)
                {
                    if (Candidate != Prev && FVector2D::Distance(Unit.GetGroundPosition(), Candidate->GetGroundPosition()) <= 11.0)
                    {
                        bCloserThreatEmerges = true;
                        break;
                    }
                }
            }
            if (!bCloserThreatEmerges)
            {
                return Prev;
            }
        }
    }

    // The DShK emplacement commits to aircraft first while ground troops can flank it.
    if (Unit.IsDShK())
    {
        ARiverfrontUnit* BestAir = nullptr;
        double BestAirDist = TNumericLimits<double>::Max();
        for (ARiverfrontUnit* Candidate : Visible)
        {
            if (Candidate->IsAircraft())
            {
                const double DistSq = FVector2D::DistSquared(Unit.GetGroundPosition(), Candidate->GetGroundPosition());
                if (DistSq < BestAirDist)
                {
                    BestAirDist = DistSq;
                    BestAir = Candidate;
                }
            }
        }
        if (BestAir)
        {
            return BestAir;
        }
    }

    ARiverfrontUnit* BestTarget = nullptr;
    double BestScore = TNumericLimits<double>::Max();
    for (ARiverfrontUnit* Candidate : Visible)
    {
        const double Dist = FVector2D::Distance(Unit.GetGroundPosition(), Candidate->GetGroundPosition());
        double Score = Dist;

        int32 OtherSameSideHumvees = 0;
        int32 OtherSameSideSquads = 0;
        for (const ARiverfrontUnit* Other : Units)
        {
            if (Other && Other != &Unit && Other->IsAlive() && !Other->IsEmbarked()
                && Other->GetSide() == Unit.GetSide()
                && Other->GetEffectiveEngagementTarget() == Candidate)
            {
                if (Other->IsHumvee())
                {
                    ++OtherSameSideHumvees;
                }
                else if (Other->IsInfantry())
                {
                    ++OtherSameSideSquads;
                }
            }
        }

        const int32 InFlight40mm = CountFriendly40mmInFlightOn(Unit.GetSide(), *Candidate);
        const double Recent40mmAge = TimeSinceSide40mmOn(Unit.GetSide(), *Candidate, Now);

        if (Unit.IsHumvee())
        {
            Score += OtherSameSideHumvees * 95.0;
            Score += InFlight40mm * 40.0;
            if (Recent40mmAge < 7.0)
            {
                Score += (7.0 - Recent40mmAge) * 9.0;
            }
            if ((Candidate->IsInfantry() && Candidate->GetLivingSoldierCount() >= 3)
                || Candidate->IsTechnical() || Candidate->IsDShK())
            {
                Score -= 10.0;
            }
            Score += FMath::FRandRange(0.0f, 10.0f);
        }
        else if (Unit.IsInfantry() && Dist > 11.0)
        {
            Score += OtherSameSideSquads * 9.0 + InFlight40mm * 6.0;
            Score += FMath::FRandRange(0.0f, 3.0f);
        }

        // Honor doctrine target-priority constraints (0 ms GPU cost target focus)
        const ERiverfrontTargetPriority Prio = Unit.GetTacticalConstraints().TargetPriority;
        if (Prio == ERiverfrontTargetPriority::Heavy)
        {
            if (Candidate->IsDShK() || Candidate->IsTechnical() || (Candidate->IsVehicle() && !Candidate->IsAircraft()) || Candidate->IsSniperTeam())
            {
                Score -= 55.0;
            }
        }
        else if (Prio == ERiverfrontTargetPriority::Sniper)
        {
            if (Candidate->IsSniperTeam())
            {
                Score -= 65.0;
            }
        }
        else if (Prio == ERiverfrontTargetPriority::Infantry)
        {
            if (Candidate->IsInfantry() && !Candidate->IsSniperTeam())
            {
                Score -= 35.0;
            }
        }

        if (Score < BestScore)
        {
            BestScore = Score;
            BestTarget = Candidate;
        }
    }
    return BestTarget;
}

void ARiverfrontController::TickOpforTacticalAI(double Now)
{
    if (!Environment || !CaptureDirectory.IsEmpty())
    {
        return;
    }
    if (IsSandboxMode() && !bSandboxAIEnabled)
    {
        return;
    }

    TArray<ARiverfrontUnit*, TInlineAllocator<12>> OpforSquads;
    TArray<ARiverfrontUnit*, TInlineAllocator<12>> AlliedTargets;
    for (ARiverfrontUnit* Unit : Units)
    {
        if (!Unit || !Unit->IsAlive() || Unit->IsEmbarked())
        {
            continue;
        }
        if (Unit->IsOpforInfantry())
        {
            OpforSquads.Add(Unit);
        }
        else if (Unit->GetSide() == ERiverfrontSide::Allied && !Unit->IsAircraft())
        {
            AlliedTargets.Add(Unit);
        }
    }
    if (OpforSquads.IsEmpty())
    {
        return;
    }

    const FBox2D SafeBounds = Environment->GetPlayableBounds().ExpandBy(-3.5);
    auto ClampInside = [&](FVector2D P) -> FVector2D
    {
        return FVector2D(
            FMath::Clamp(P.X, SafeBounds.Min.X, SafeBounds.Max.X),
            FMath::Clamp(P.Y, SafeBounds.Min.Y, SafeBounds.Max.Y));
    };

    // Track cover/maneuver positions claimed by OPFOR squads so two squads never pile onto the same wall
    TArray<FVector2D, TInlineAllocator<12>> ClaimedSpots;
    for (const ARiverfrontUnit* Sq : OpforSquads)
    {
        ClaimedSpots.Add(Sq->GetGroundPosition());
        if (!Sq->GetAIManeuverGoal().IsNearlyZero())
        {
            ClaimedSpots.Add(Sq->GetAIManeuverGoal());
        }
    }
    auto IsSpotClaimed = [&](FVector2D Spot, const ARiverfrontUnit* Self) -> bool
    {
        for (const ARiverfrontUnit* Other : OpforSquads)
        {
            if (Other == Self)
            {
                continue;
            }
            if (FVector2D::DistSquared(Spot, Other->GetGroundPosition()) < FMath::Square(4.5))
            {
                return true;
            }
            if (!Other->GetAIManeuverGoal().IsNearlyZero()
                && FVector2D::DistSquared(Spot, Other->GetAIManeuverGoal()) < FMath::Square(4.5))
            {
                return true;
            }
        }
        return false;
    };

    auto FindBestCover = [&](const ARiverfrontUnit* Sq, FVector2D SearchOrigin, FVector2D ThreatPos, double MaxRadius, FVector2D& OutPos) -> bool
    {
        const FVector2D ThreatDir = (ThreatPos - SearchOrigin).GetSafeNormal();
        FBox2D Barrier;
        FVector2D SafeCenter, SafeNormal, AlongWall;
        double WallLen = 0.0;
        if (Environment->FindCoverWallNear(SearchOrigin, ThreatDir, Barrier, SafeCenter, SafeNormal, AlongWall, WallLen)
            && !IsSpotClaimed(SafeCenter, Sq))
        {
            OutPos = SafeCenter;
            return true;
        }
        const FVector2D Exclude = Barrier.bIsValid ? SafeCenter : FVector2D(1e6, 1e6);
        if (Environment->FindAlternateCoverWallNear(SearchOrigin, ThreatDir, Exclude, MaxRadius,
            Barrier, SafeCenter, SafeNormal, AlongWall, WallLen)
            && !IsSpotClaimed(SafeCenter, Sq))
        {
            OutPos = SafeCenter;
            return true;
        }
        FBox2D Building;
        if (Environment->FindBuildingWallNear(SearchOrigin, SearchOrigin, Building, SafeNormal, AlongWall, SafeCenter, WallLen)
            && FVector2D::Distance(SearchOrigin, SafeCenter) <= MaxRadius
            && !IsSpotClaimed(SafeCenter, Sq))
        {
            OutPos = SafeCenter;
            return true;
        }
        const FRiverfrontShelterSpot Spot = Environment->FindInfantryShelter(SearchOrigin, ThreatDir);
        if (Spot.Kind != ERiverfrontShelter::Open
            && FVector2D::Distance(SearchOrigin, Spot.Position) <= MaxRadius
            && Environment->CanMoveTo(Spot.Position, 0.45f)
            && !IsSpotClaimed(Spot.Position, Sq))
        {
            OutPos = Spot.Position;
            return true;
        }
        return false;
    };

    // 2. Identify engaged squads & pick a coordinated Fixing/Base-of-Fire anchor when 2+ Taliban squads are in contact
    const bool bCombatActive = (IsSandboxMode() ? bSandboxAIEnabled : bOppositionAlerted) && !AlliedTargets.IsEmpty();
    TArray<ARiverfrontUnit*, TInlineAllocator<12>> EngagedSquads;
    ARiverfrontUnit* FixerSquad = nullptr;
    double BestFixerScore = -1e9;

    if (bCombatActive)
    {
        for (ARiverfrontUnit* Sq : OpforSquads)
        {
            ARiverfrontUnit* NearestThreat = FindGuardTarget(*Sq);
            if (!NearestThreat)
            {
                continue;
            }
            const double Dist = FVector2D::Distance(Sq->GetGroundPosition(), NearestThreat->GetGroundPosition());
            // FindGuardTarget already requires personal identification and weapon range.
            EngagedSquads.Add(Sq);
            const bool bInCover = Environment->IsInDirectionalCover(Sq->GetGroundPosition(), NearestThreat->GetGroundPosition())
                || Sq->IsStackedOnBuildingWall();
            const double Score = (bInCover ? 65.0 : 0.0) - Dist * 0.5 + (Sq->GetOpforPosture() == ERiverfrontOpforPosture::FixAndSuppress ? 25.0 : 0.0);
            if (Score > BestFixerScore)
            {
                BestFixerScore = Score;
                FixerSquad = Sq;
            }
        }
    }

    // ANTI-CASEVAC LZ AMBUSH FOR HEAVY OPFOR WEAPONS (DShK & Technicals): prioritize descending US Dustoff aircraft!
    if (bCombatActive)
    {
        ARiverfrontUnit* ActiveCasevacBird = nullptr;
        for (ARiverfrontUnit* U : Units)
        {
            if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && U->IsBlackHawk() && U->IsOnCasevacMission())
            {
                ActiveCasevacBird = U;
                break;
            }
        }
        if (ActiveCasevacBird)
        {
            for (ARiverfrontUnit* U : Units)
            {
                if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Opfor && (U->IsDShK() || U->IsTechnical())
                    && FVector2D::Distance(U->GetGroundPosition(), ActiveCasevacBird->GetGroundPosition()) <= 135.0
                    && IsTargetVisibleToUnit(*U, *ActiveCasevacBird, Now))
                {
                    U->OrderAttack(*ActiveCasevacBird);
                }
            }
        }
    }

    int32 FlankerCounter = 0;
    for (int32 SqIdx = 0; SqIdx < OpforSquads.Num(); ++SqIdx)
    {
        ARiverfrontUnit* Sq = OpforSquads[SqIdx];
        if (Sq->IsRenderingAid() || Sq->IsPreparingHandGrenade() || Sq->IsSuppressingFire(Now) || Sq->IsDiggingFoxhole())
        {
            continue;
        }

        if (Sq->IsGarrisoned())
        {
            if (!EngagedSquads.Contains(Sq)) ReactToReports(*Sq, Now);
            continue;
        }
        // Immediate reaction if just took fire and not already reacting; otherwise evaluate every 1.6-2.3 s
        const bool bJustHit = (Sq->GetLastDamagedAt() > Sq->GetPostureChangedAt() + 0.5) && ((Now - Sq->GetLastDamagedAt()) < 2.5);
        if (!bJustHit && Now < Sq->GetNextAITickAt())
        {
            continue;
        }
        Sq->SetNextAITickAt(Now + FMath::FRandRange(1.55f, 2.25f));

        // Dedicated OPFOR Sniper Team AI: hold concealed overwatch hide (never patrol-wander, charge, or seize casualties!)
        if (Sq->IsSniperTeam())
        {
            if (!bCombatActive || !EngagedSquads.Contains(Sq))
            {
                Sq->SetOpforPosture(ERiverfrontOpforPosture::Defend, Now);
                continue;
            }
            ARiverfrontUnit* SniperTarget = FindGuardTarget(*Sq);
            if (!SniperTarget)
            {
                Sq->SetOpforPosture(ERiverfrontOpforPosture::Defend, Now);
                continue;
            }
            const FVector2D SPos = Sq->GetGroundPosition();
            const FVector2D STargetPos = SniperTarget->GetGroundPosition();
            const double SDist = FVector2D::Distance(SPos, STargetPos);
            const bool bSInCover = Environment->IsInDirectionalCover(SPos, STargetPos);
            const bool bSUnderFire = (Now - Sq->GetLastDamagedAt()) < 5.5 || Sq->IsSuppressed(Now);
            if (!Sq->IsPinned(Now) && SDist <= 28.0)
            {
                // Enemy closed into CQC: withdraw back to standoff overwatch
                Sq->SetOpforPosture(ERiverfrontOpforPosture::Fallback, Now);
                const FVector2D AwayDir = (SPos - STargetPos).GetSafeNormal();
                const FVector2D RetreatRaw = ClampInside(SPos + (AwayDir.IsNearlyZero() ? FVector2D(1.0, 0.0) : AwayDir) * 26.0);
                FVector2D RetreatSpot = RetreatRaw;
                FindBestCover(Sq, RetreatRaw, STargetPos, 14.0, RetreatSpot);
                if (!Sq->IsMoving() || FVector2D::Distance(Sq->GetAIManeuverGoal(), RetreatSpot) > 5.0)
                {
                    Sq->SetAIManeuverGoal(RetreatSpot);
                    Sq->OrderMove(RetreatSpot);
                }
            }
            else if (bSUnderFire && !bSInCover && !Sq->IsPinned(Now))
            {
                FVector2D CoverPos;
                if (FindBestCover(Sq, SPos, STargetPos, 14.0, CoverPos) && FVector2D::Distance(SPos, CoverPos) <= 14.0
                    && (!Sq->IsMoving() || FVector2D::Distance(Sq->GetAIManeuverGoal(), CoverPos) > 3.0)
                    && Sq->OrderMove(CoverPos))
                {
                    Sq->SetOpforPosture(ERiverfrontOpforPosture::SeekCover, Now);
                    Sq->SetAIManeuverGoal(CoverPos);
                }
            }
            else
            {
                Sq->SetOpforPosture(ERiverfrontOpforPosture::Defend, Now);
            }
            continue;
        }

        // --- UNALERTED / NO THREAT: PATROL ---
        if (Sq->GetAttackPosture() == ERiverfrontAttackPosture::Stealth && !EngagedSquads.Contains(Sq)) continue;
        if (!bCombatActive || !EngagedSquads.Contains(Sq))
        {
            if (!Sq->IsMoving()) ReactToReports(*Sq, Now);
            if (Sq->IsMoving() || Sq->IsSuppressingFire(Now) || Sq->IsSuppressReloading(Now)
                || Sq->IsPinned(Now) || Sq->IsPreparingSmokeGrenade()) continue;
            Sq->SetOpforPosture(ERiverfrontOpforPosture::Patrol, Now);
            if (!Sq->IsPatrolInitialized())
            {
                Sq->SetPatrolInitialized(true);
                TArray<FVector2D>& WPs = Sq->GetPatrolWaypoints();
                WPs.Reset();
                const FVector2D Home = Sq->GetPatrolHome();
                WPs.Add(Home);
                // Build a 2-3 point local patrol route around the squad's sector
                const double BaseAngle = (SqIdx % 2 == 0) ? 0.45 : -0.65;
                const double Radius = IsSandboxMode() ? 14.0 : 18.0;
                for (int32 k = 0; k < 2; ++k)
                {
                    const double Ang = BaseAngle + k * 2.15;
                    const FVector2D Cand = ClampInside(Home + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * Radius);
                    if (Environment->CanMoveTo(Cand, 0.75f))
                    {
                        WPs.Add(Cand);
                    }
                }
                Sq->SetPatrolWaitUntil(Now + FMath::FRandRange(1.5f, 4.0f));
            }
            const TArray<FVector2D>& WPs = Sq->GetPatrolWaypoints();
            if (WPs.Num() >= 2 && !Sq->IsMoving() && Now >= Sq->GetPatrolWaitUntil())
            {
                const int32 NextIdx = (Sq->GetPatrolWaypointIndex() + 1) % WPs.Num();
                Sq->SetPatrolWaypointIndex(NextIdx);
                Sq->SetAIManeuverGoal(WPs[NextIdx]);
                Sq->OrderMove(WPs[NextIdx]);
                Sq->SetPatrolWaitUntil(Now + FMath::FRandRange(3.5f, 6.0f));
            }
            continue;
        }

        // --- IN CONTACT: CHOOSE TARGET & EVALUATE POSTURE STATE MACHINE ---
        ARiverfrontUnit* Target = FindGuardTarget(*Sq);
        if (!Target)
        {
            continue;
        }

        const FVector2D Pos = Sq->GetGroundPosition();
        const FVector2D TargetPos = Target->GetGroundPosition();
        const double DistToTarget = FVector2D::Distance(Pos, TargetPos);
        const bool bInCover = Environment->IsInDirectionalCover(Pos, TargetPos) || Sq->IsStackedOnBuildingWall();
        const int32 FirepowerPct = Sq->GetEffectiveFirepowerPercent();
        const bool bUnderRecentFire = (Now - Sq->GetLastDamagedAt()) < 5.5 || Sq->IsSuppressed(Now);
        const bool bPinned = Sq->IsPinned(Now);

        // STATE 0A: ANTI-CASEVAC LZ AMBUSH — if a US Black Hawk is inbound/landing for Dustoff, RPG/infantry prioritize the LZ!
        ARiverfrontUnit* CasevacBird = nullptr;
        for (ARiverfrontUnit* U : Units)
        {
            if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && U->IsBlackHawk()
                && U->IsOnCasevacMission() && FVector2D::Distance(Pos, U->GetGroundPosition()) <= 85.0)
            {
                CasevacBird = U;
                break;
            }
        }
        if (CasevacBird && !bPinned && PersonallySpots(*Sq, *CasevacBird))
        {
            Sq->OrderAttack(*CasevacBird);
            if (FVector2D::Distance(Pos, CasevacBird->GetGroundPosition()) <= 60.0)
            {
                Sq->SetOpforPosture(ERiverfrontOpforPosture::FixAndSuppress, Now);
                continue;
            }
        }

        // STATE 0B: BLOOD IN THE WATER ("SEIZE CASUALTY") — Taliban aggressively surge toward any downed US soldier
        // to overrun the casualty perimeter and drag away the body for a catastrophic propaganda victory!
        ARiverfrontUnit* DownedUSSquad = nullptr;
        FVector2D DownedUSPos = FVector2D::ZeroVector;
        double BestCasDist = 70.0;
        for (ARiverfrontUnit* U : Units)
        {
            if (U && U->GetSide() == ERiverfrontSide::Allied && U->IsInfantry() && PersonallySpots(*Sq, *U) && U->HasUnrecoveredCasualties())
            {
                const int32 CasIdx = U->FindFirstUnrecoveredCasualtyIndex();
                if (CasIdx != INDEX_NONE)
                {
                    const FVector2D CPos = U->GetSoldierDownWorldPos(CasIdx);
                    const double D = FVector2D::Distance(Pos, CPos);
                    if (D < BestCasDist)
                    {
                        BestCasDist = D;
                        DownedUSSquad = U;
                        DownedUSPos = CPos;
                    }
                }
            }
        }
        if (DownedUSSquad && FirepowerPct >= 25 && !bPinned)
        {
            Sq->SetOpforPosture(ERiverfrontOpforPosture::SeizeCasualty, Now);
            if (!Sq->IsMoving() || FVector2D::Distance(Sq->GetAIManeuverGoal(), DownedUSPos) > 3.5)
            {
                if (Environment->CanMoveTo(DownedUSPos, 0.35f) && Sq->OrderMove(DownedUSPos))
                {
                    Sq->SetAIManeuverGoal(DownedUSPos);
                }
            }
            continue;
        }

        // STATE 1: FALLBACK — badly mauled & exposed at close range (NEVER fallback if a US casualty is within 40 m!)
        if (!DownedUSSquad && (FirepowerPct <= 35 || Sq->GetLivingSoldierCount() <= 1) && !bInCover && DistToTarget < 36.0)
        {
            Sq->SetOpforPosture(ERiverfrontOpforPosture::Fallback, Now);
            const FVector2D AwayDir = (Pos - TargetPos).GetSafeNormal();
            const FVector2D RetreatRaw = ClampInside(Pos + (AwayDir.IsNearlyZero() ? FVector2D(1.0, 0.0) : AwayDir) * 24.0);
            FVector2D RetreatSpot = RetreatRaw;
            FindBestCover(Sq, RetreatRaw, TargetPos, 16.0, RetreatSpot);
            if (Sq->CanThrowSmokeGrenadeNow(Now))
            {
                FString Unused;
                const FVector2D SmokePoint = Pos + (TargetPos - Pos).GetSafeNormal() * FMath::Min(9.0, DistToTarget * 0.45);
                Sq->OrderThrowSmokeGrenade(SmokePoint, Now, Unused);
            }
            if (!Sq->IsMoving() || FVector2D::Distance(Sq->GetAIManeuverGoal(), RetreatSpot) > 5.0)
            {
                Sq->SetAIManeuverGoal(RetreatSpot);
                Sq->OrderMove(RetreatSpot);
            }
            continue;
        }

        const bool bIsBaseOfFire = (Sq == FixerSquad) || (Sq->GetOpforPosture() == ERiverfrontOpforPosture::FixAndSuppress);
        // STATE 2: SEEK COVER — exposed in the open while under fire / alerted (don't hijack an active healthy flanker or charger!)
        const bool bAlreadyManeuvering = (Sq->GetOpforPosture() == ERiverfrontOpforPosture::Flank
            || Sq->GetOpforPosture() == ERiverfrontOpforPosture::Assault
            || Sq->GetOpforPosture() == ERiverfrontOpforPosture::ChargePosition);
        if (!bInCover && !bPinned && (!bAlreadyManeuvering || FirepowerPct <= 50))
        {
            FVector2D CoverPos;
            const double CoverRadius = bUnderRecentFire ? 28.0 : 20.0;
            if (FindBestCover(Sq, Pos, TargetPos, CoverRadius, CoverPos))
            {
                // Base-of-Fire squads NEVER pop smoke in front of themselves — they must keep clear LOS and fire superiority for flankers!
                if (!bIsBaseOfFire && bUnderRecentFire && FVector2D::Distance(Pos, CoverPos) > 10.0 && Sq->CanThrowSmokeGrenadeNow(Now))
                {
                    FString Unused;
                    const FVector2D MidSmoke = FMath::Lerp(Pos, CoverPos, 0.45) + (TargetPos - Pos).GetSafeNormal() * 4.5;
                    Sq->OrderThrowSmokeGrenade(MidSmoke, Now, Unused);
                }
                if (Sq->IsMoving() && FVector2D::Distance(Sq->GetAIManeuverGoal(), CoverPos) <= 3.0)
                {
                    Sq->SetOpforPosture(ERiverfrontOpforPosture::SeekCover, Now);
                    continue;
                }
                if (Sq->OrderMove(CoverPos))
                {
                    Sq->SetOpforPosture(ERiverfrontOpforPosture::SeekCover, Now);
                    Sq->SetAIManeuverGoal(CoverPos);
                    continue;
                }
            }
        }

        // STATE 2B: SMOKE-SCREENED ASSAULT & CHARGE POSITION
        // If Taliban popped assault smoke, wait ~2.6 s for the smoke bank to establish, then charge straight through it!
        if (Sq->GetAssaultSmokeChargeAt() > 0.0)
        {
            if (Now < Sq->GetAssaultSmokeChargeAt())
            {
                continue;
            }
            Sq->ClearAssaultSmokeCharge();
            const FVector2D ToSelf = (Pos - TargetPos).GetSafeNormal();
            const FVector2D ThroughSmokePt = ClampInside(TargetPos + (ToSelf.IsNearlyZero() ? FVector2D(1.0, 0.0) : ToSelf) * 2.4);
            if (Environment->CanMoveTo(ThroughSmokePt, 0.40f) && Sq->OrderMove(ThroughSmokePt))
            {
                Sq->SetOpforPosture(ERiverfrontOpforPosture::ChargePosition, Now);
                Sq->SetAIManeuverGoal(ThroughSmokePt);
                continue;
            }
        }
        // Direct frontal assault into close quarters (< 10 yards / hand-to-hand) with +15% run speed & 50% suppression resistance!
        // Taliban are ruthless & willing to rush in the open to score even a single US kill!
        const bool bTargetVulnerable = Target->GetCombat().Health <= (Target->GetCombat().MaxHealth * 70) / 100
            || Target->IsSuppressed(Now) || Target->IsPinned(Now) || (DistToTarget <= 26.0);
        const bool bAlreadyCharging = (Sq->GetOpforPosture() == ERiverfrontOpforPosture::ChargePosition) && (FirepowerPct >= 40);
        if ((bAlreadyCharging || (FirepowerPct >= 48 && !bPinned && DistToTarget <= 36.0 && bTargetVulnerable && !bIsBaseOfFire))
            && DistToTarget > 2.2)
        {
            // Pop assault smoke first if available at 12-30 units, then rush through once established!
            if (!bAlreadyCharging && DistToTarget >= 12.0 && DistToTarget <= 30.0 && Sq->CanThrowSmokeGrenadeNow(Now))
            {
                FString Unused;
                const FVector2D SmokeScreenPt = FMath::Lerp(Pos, TargetPos, 0.52);
                if (Sq->OrderThrowSmokeGrenade(SmokeScreenPt, Now, Unused))
                {
                    Sq->SetAssaultSmokeCharge(Now + 2.6, TargetPos);
                    Sq->SetOpforPosture(ERiverfrontOpforPosture::Assault, Now);
                    continue;
                }
            }
            const FVector2D ToSelf = (Pos - TargetPos).GetSafeNormal();
            const FVector2D ChargePt = ClampInside(TargetPos + (ToSelf.IsNearlyZero() ? FVector2D(1.0, 0.0) : ToSelf) * 2.4);
            if (Sq->IsMoving() && Sq->GetOpforPosture() == ERiverfrontOpforPosture::ChargePosition
                && FVector2D::Distance(Sq->GetAIManeuverGoal(), ChargePt) <= 4.5)
            {
                continue;
            }
            if (Environment->CanMoveTo(ChargePt, 0.45f) && Sq->OrderMove(ChargePt))
            {
                const bool bNewlyCharging = Sq->GetOpforPosture() != ERiverfrontOpforPosture::ChargePosition;
                Sq->SetOpforPosture(ERiverfrontOpforPosture::ChargePosition, Now);
                Sq->SetAIManeuverGoal(ChargePt);
                const double VoiceNow = IsCQCShowcaseCapture() ? CaptureTime : FPlatformTime::Seconds();
                if (bNewlyCharging && !OpforMeleeSounds.IsEmpty() && VoiceNow >= MeleeVoiceBusyUntil)
                {
                    const double ZChg = Environment ? Environment->SurfaceZ(Pos) : 0.0;
                    if (USoundBase* Played = PlaySpatialTake(OpforMeleeSounds, LastOpforMeleeSound,
                        FVector(Pos.X * 100.0, Pos.Y * 100.0, (ZChg + 1.6) * 100.0), 1.05f, LocalVoiceAttenuation))
                    {
                        MeleeVoiceBusyUntil = VoiceNow + FMath::Max(1.0, static_cast<double>(Played->GetDuration())) + 0.35;
                    }
                }
                continue;
            }
        }

        // STATE 3: COORDINATED MULTI-SQUAD MANEUVER (Base-of-Fire Fixer + Lateral Flanker/Assault)
        if (EngagedSquads.Num() >= 2 && FixerSquad)
        {
            if (Sq == FixerSquad)
            {
                Sq->SetOpforPosture(ERiverfrontOpforPosture::FixAndSuppress, Now);
                // Check if any sister squad is currently flanking; if so, pour suppressive fire to pin the US squad!
                bool bSisterFlanking = false;
                for (const ARiverfrontUnit* Other : EngagedSquads)
                {
                    if (Other != Sq && Other->GetOpforPosture() == ERiverfrontOpforPosture::Flank)
                    {
                        bSisterFlanking = true;
                        break;
                    }
                }
                if (bSisterFlanking && !Sq->IsMoving() && Sq->CanSuppressiveFireNow(Now) && DistToTarget <= RiverfrontSuppressMaxRange)
                {
                    FString Unused;
                    Sq->OrderSuppressiveFire(TargetPos, Target, Now, Unused);
                }
                continue;
            }
            else if (FirepowerPct >= 58 && !bPinned)
            {
                // Sister squad executes a wide lateral flank around the US target's cover line!
                if (Sq->GetFlankSideSign() == 0)
                {
                    Sq->SetFlankSideSign((FlankerCounter % 2 == 0) ? 1 : -1);
                }
                ++FlankerCounter;
                const int32 PreferredSign = Sq->GetFlankSideSign();
                const FVector2D AxisToFixer = (FixerSquad->GetGroundPosition() - TargetPos).GetSafeNormal();
                const FVector2D BaseDir = AxisToFixer.IsNearlyZero() ? (Pos - TargetPos).GetSafeNormal() : AxisToFixer;

                // Check if we have already reached a flanking angle relative to the Fixer->Target axis
                const FVector2D ToSelf = (Pos - TargetPos).GetSafeNormal();
                const double FrontAlign = FVector2D::DotProduct(ToSelf, BaseDir);
                const bool bArrivedAtFlankGoal = Sq->GetOpforPosture() == ERiverfrontOpforPosture::Flank
                    && !Sq->IsMoving() && !Sq->GetAIManeuverGoal().IsNearlyZero()
                    && FVector2D::Distance(Pos, Sq->GetAIManeuverGoal()) <= 4.5;
                const bool bOnFlank = ((FrontAlign < 0.35) && (DistToTarget <= 38.0)) || bArrivedAtFlankGoal;

                if (bOnFlank)
                {
                    const bool bTargetWeak = Target->GetCombat().Health <= (Target->GetCombat().MaxHealth * 60) / 100 || Target->IsPinned(Now);
                    if ((bTargetWeak || DistToTarget > 24.0) && DistToTarget > 16.0)
                    {
                        const FVector2D AssaultPt = ClampInside(TargetPos + ToSelf * 15.0);
                        if (!Sq->IsMoving() || FVector2D::Distance(Sq->GetAIManeuverGoal(), AssaultPt) > 4.5)
                        {
                            if (Sq->OrderMove(AssaultPt))
                            {
                                Sq->SetAIManeuverGoal(AssaultPt);
                            }
                        }
                        Sq->SetOpforPosture(ERiverfrontOpforPosture::Assault, Now);
                    }
                    else
                    {
                        // Hold flank cover and pour crossfire into the US squad's exposed side!
                        FVector2D FlankCover;
                        if (!bInCover && FindBestCover(Sq, Pos, TargetPos, 14.0, FlankCover) && Sq->OrderMove(FlankCover))
                        {
                            Sq->SetOpforPosture(ERiverfrontOpforPosture::SeekCover, Now);
                            Sq->SetAIManeuverGoal(FlankCover);
                        }
                        else
                        {
                            Sq->SetOpforPosture(ERiverfrontOpforPosture::Assault, Now);
                        }
                    }
                    continue;
                }
                else
                {
                    // If already actively moving along a valid flank path, keep moving without thrashing!
                    if (Sq->GetOpforPosture() == ERiverfrontOpforPosture::Flank && Sq->IsMoving()
                        && FVector2D::Distance(Pos, Sq->GetAIManeuverGoal()) > 4.0)
                    {
                        continue;
                    }
                    // Try both flank sides and several lateral distances so clamped edges or obstacles NEVER stall the flanker!
                    bool bStartedFlank = false;
                    const int32 Signs[2] = {PreferredSign, -PreferredSign};
                    const double Laterals[3] = {24.0, 17.0, 12.0};
                    for (int32 s = 0; s < 2 && !bStartedFlank; ++s)
                    {
                        const FVector2D Lateral(-BaseDir.Y * Signs[s], BaseDir.X * Signs[s]);
                        for (double LatDist : Laterals)
                        {
                            const FVector2D FlankRaw = ClampInside(TargetPos + Lateral * LatDist + BaseDir * 3.0);
                            FVector2D FlankDest = FlankRaw;
                            FindBestCover(Sq, FlankRaw, TargetPos, 10.0, FlankDest);
                            if (FVector2D::Distance(Pos, FlankDest) >= 4.0
                                && Environment->CanMoveTo(FlankDest, 0.55f)
                                && Sq->OrderMove(FlankDest))
                            {
                                Sq->SetFlankSideSign(Signs[s]);
                                Sq->SetAIManeuverGoal(FlankDest);
                                Sq->SetOpforPosture(ERiverfrontOpforPosture::Flank, Now);
                                bStartedFlank = true;
                                break;
                            }
                        }
                    }
                    if (bStartedFlank)
                    {
                        continue;
                    }
                }
            }
        }

        // STATE 4: DEFEND — hold cover or defensive prone position and engage
        Sq->SetOpforPosture(ERiverfrontOpforPosture::Defend, Now);
    }
}

void ARiverfrontController::TickAutonomousAlliedSOPs(double Now)
{
    // Self-sufficient US Infantry Battle Drills (zero player micro required!):
    // 1. Auto-pop M18 smoke immediately when "MAN DOWN!" triggers
    // 2. Auto-suppress rushing enemies while holding a Casualty Perimeter
    // 3. Auto-engage threatening Technicals/Armor/DShK with M136 AT4
    // 4. Auto-lob M67 frags at entrenched enemies behind directional cover (12-36 m, safe friendly clearance)
    if (IsCQCShowcaseCapture() || bCaptureFrag || bCaptureSmoke || bCaptureAT4)
    {
        return;
    }

    for (ARiverfrontUnit* Sq : Units)
    {
        if (!Sq || !Sq->IsAlive() || Sq->IsEmbarked() || !Sq->IsInfantry() || Sq->GetSide() != ERiverfrontSide::Allied)
        {
            continue;
        }

        // 1. Immediate autonomous M18 smoke screen on "MAN DOWN!"
        FVector2D PerimCenter;
        if (Sq->ConsumePendingAutoCasualtySmoke(PerimCenter))
        {
            Notice = FString::Printf(TEXT("MAN DOWN! %s popping smoke & forming perimeter — call CASEVAC / QRF / CAS!"), *Sq->GetCallsign());
            if (Sq->CanThrowSmokeGrenadeNow(Now))
            {
                ARiverfrontUnit* Threat = FindGuardTarget(*Sq);
                if (!Threat)
                {
                    double BestD = 1e9;
                    for (ARiverfrontUnit* U : Units)
                    {
                        if (U && U->IsAlive() && !U->IsEmbarked() && Sq->IsOpponent(*U) && PersonallySpots(*Sq, *U))
                        {
                            const double D = FVector2D::Distance(PerimCenter, U->GetGroundPosition());
                            if (D < BestD) { BestD = D; Threat = U; }
                        }
                    }
                }
                if (Threat)
                {
                    const FVector2D SqPos = Sq->GetGroundPosition();
                    const FVector2D ToThreat = (Threat->GetGroundPosition() - SqPos).GetSafeNormal();
                    const double Dist = FVector2D::Distance(SqPos, Threat->GetGroundPosition());
                    if (Dist >= 8.0 && !ToThreat.IsNearlyZero())
                    {
                        // Aim smoke from squad center toward threat with guaranteed clearance above RiverfrontSmokeGrenadeMinRange (6.0 m) even for forward throwers!
                        const double SmokeDist = FMath::Clamp(Dist * 0.48, 10.5, 20.0);
                        const FVector2D SmokePt = SqPos + ToThreat * SmokeDist;
                        FString Unused;
                        if (Sq->OrderThrowSmokeGrenade(SmokePt, Now, Unused))
                        {
                            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUTO_CASUALTY_SMOKE squad=%s target=(%.1f,%.1f)"),
                                *Sq->GetCallsign(), SmokePt.X, SmokePt.Y);
                            continue;
                        }
                    }
                }
            }
        }

        if (Now < Sq->GetNextAutoSOPCheckAt())
        {
            continue;
        }
        Sq->SetNextAutoSOPCheckAt(Now + FMath::FRandRange(1.4f, 2.2f));

        const FRiverfrontTacticalConstraints& SqConstraints = Sq->GetTacticalConstraints();
        if (!SqConstraints.bAllowAutoOrdnance)
        {
            continue; // Strict hold / conserve-ordnance doctrine — do not auto-spend smoke, frags, or AT4!
        }

        // 1b. Autonomous suppression/pinned smoke screen (0 ms GPU micro-autonomy inside allowed constraints!)
        if (!Sq->IsSniperTeam() && !Sq->IsMoving() && !Sq->IsBounding() && !Sq->IsAnySoldierInMelee()
            && !Sq->IsPreparingSmokeGrenade() && (Sq->IsPinned(Now) || Sq->GetSuppressionPressure() >= 0.72f)
            && Sq->CanThrowSmokeGrenadeNow(Now))
        {
            ARiverfrontUnit* Shooter = Sq->GetEffectiveEngagementTarget();
            if (!Shooter || !Shooter->IsAlive())
            {
                double BestD = 185.0;
                for (ARiverfrontUnit* U : Units)
                {
                    if (U && U->IsAlive() && !U->IsEmbarked() && Sq->IsOpponent(*U) && !U->IsAircraft() && PersonallySpots(*Sq, *U))
                    {
                        const double D = FVector2D::Distance(Sq->GetGroundPosition(), U->GetGroundPosition());
                        if (D >= 24.0 && D < BestD) { BestD = D; Shooter = U; }
                    }
                }
            }
            if (Shooter && Environment)
            {
                const FVector2D SqPos = Sq->GetGroundPosition();
                const FVector2D EnemyPos = Shooter->GetGroundPosition();
                const double Dist = FVector2D::Distance(SqPos, EnemyPos);
                if (Dist >= 24.0 && Dist <= 190.0 && !Environment->IsLineBlockedBySmoke(SqPos, EnemyPos))
                {
                    const FVector2D ToThreat = (EnemyPos - SqPos).GetSafeNormal();
                    const double SmokeDist = FMath::Clamp(Dist * 0.42, 11.0, 22.0);
                    const FVector2D SmokePt = SqPos + ToThreat * SmokeDist;
                    FString Unused;
                    if (Sq->OrderThrowSmokeGrenade(SmokePt, Now, Unused, true))
                    {
                        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUTO_SUPPRESS_SMOKE squad=%s target=%s dist=%.0fm"),
                            *Sq->GetCallsign(), *Shooter->GetCallsign(), Dist);
                        SendUnitFieldReport(Now, *Sq, TEXT("auto_smoke"),
                            FString::Printf(TEXT("Popping M18 smoke under fire from %s"), *Shooter->GetCallsign()),
                            RiverfrontGrid::WorldToGrid4(EnemyPos, Environment->GetPlayableBounds()),
                            FMath::RoundToInt(Dist));
                        continue;
                    }
                }
            }
        }

        if (Sq->IsMoving() || Sq->IsBounding() || Sq->IsAnySoldierInMelee() || Sq->IsSuppressingFire(Now) || Sq->IsPinned(Now) || Sq->IsPreparingSmokeGrenade())
        {
            continue;
        }

        // 2. Auto-AT4 against high-value armor / Technical / DShK threats within 14-95 m
        if (Sq->CanFireAT4Now(Now))
        {
            ARiverfrontUnit* HeavyThreat = nullptr;
            double BestD = 95.0;
            for (ARiverfrontUnit* U : Units)
            {
                if (U && U->IsAlive() && !U->IsEmbarked() && Sq->IsOpponent(*U)
                    && (U->IsTechnical() || U->IsDShK() || (U->IsVehicle() && !U->IsAircraft())))
                {
                    const double D = FVector2D::Distance(Sq->GetGroundPosition(), U->GetGroundPosition());
                    if (D >= 14.0 && D < BestD && IsTargetVisibleToUnit(*Sq, *U, Now))
                    {
                        BestD = D;
                        HeavyThreat = U;
                    }
                }
            }
            if (HeavyThreat)
            {
                FString Unused;
                if (Sq->OrderFireAT4(HeavyThreat->GetGroundPosition(), HeavyThreat, Now, Unused))
                {
                    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUTO_AT4 squad=%s target=%s"),
                        *Sq->GetCallsign(), *HeavyThreat->GetCallsign());
                    continue;
                }
            }
        }

        // 3. Autonomous perimeter suppressive fire ONLY against dug-in enemies in cover at 22-52 m!
        // Never replace lethal aimed US rifle/SAW fire with low-DPS suppression against close-range or open-ground chargers!
        if (Sq->IsInCasualtyPerimeter() && Sq->CanSuppressiveFireNow(Now) && !Sq->IsFireAndManeuverActive())
        {
            ARiverfrontUnit* DugInThreat = nullptr;
            double BestD = 52.0;
            for (ARiverfrontUnit* U : Units)
            {
                if (U && U->IsAlive() && !U->IsEmbarked() && U->IsInfantry() && Sq->IsOpponent(*U) && !U->IsAnySoldierInMelee())
                {
                    const double D = FVector2D::Distance(Sq->GetGroundPosition(), U->GetGroundPosition());
                    const bool bDugIn = Environment && Environment->IsInDirectionalCover(U->GetGroundPosition(), Sq->GetGroundPosition());
                    if (D >= 22.0 && D < BestD && bDugIn && !U->IsMoving() && IsTargetVisibleToUnit(*Sq, *U, Now))
                    {
                        BestD = D;
                        DugInThreat = U;
                    }
                }
            }
            if (DugInThreat)
            {
                FString Unused;
                if (Sq->OrderSuppressiveFire(DugInThreat->GetGroundPosition(), DugInThreat, Now, Unused))
                {
                    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUTO_PERIMETER_SUPPRESS squad=%s target=%s"),
                        *Sq->GetCallsign(), *DugInThreat->GetCallsign());
                    continue;
                }
            }
        }

        // 4. Autonomous M67 frag against entrenched enemies behind directional cover (12-36 m, safe friendly clearance)
        ARiverfrontUnit* Target = Sq->GetAttackTarget() ? Sq->GetAttackTarget() : FindGuardTarget(*Sq);
        if (Target && Target->IsAlive() && Target->IsInfantry() && !Target->IsAnySoldierInMelee()
            && Sq->CanThrowHandGrenadeNow(Now))
        {
            const double Dist = FVector2D::Distance(Sq->GetGroundPosition(), Target->GetGroundPosition());
            const bool bDugIn = Environment && Environment->IsInDirectionalCover(Target->GetGroundPosition(), Sq->GetGroundPosition());
            if (Dist >= 12.0 && Dist <= 36.0 && bDugIn)
            {
                bool bFriendlyNear = false;
                for (const ARiverfrontUnit* Other : Units)
                {
                    if (Other && Other->IsAlive() && !Other->IsEmbarked() && Other->GetSide() == ERiverfrontSide::Allied
                        && FVector2D::Distance(Other->GetGroundPosition(), Target->GetGroundPosition()) <= RiverfrontHandGrenadeBlastRadius + 2.5)
                    {
                        bFriendlyNear = true;
                        break;
                    }
                }
                if (!bFriendlyNear && FMath::FRand() < 0.45f)
                {
                    FString Unused;
                    if (Sq->OrderThrowHandGrenade(Target->GetGroundPosition(), Now, Unused))
                    {
                        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUTO_FRAG squad=%s target=%s"),
                            *Sq->GetCallsign(), *Target->GetCallsign());
                    }
                }
            }
        }
    }
}

void ARiverfrontController::TickBodyCaptureAndAccountability(double Now)
{
    if (IsCQCShowcaseCapture())
    {
        return;
    }
    const double Dt = GetWorld() ? FMath::Clamp(static_cast<double>(GetWorld()->GetDeltaSeconds()), 0.005, 0.1) : 0.05;

    // 1) Advance active Taliban body-drag captures!
    for (int32 i = ActiveBodyCaptures.Num() - 1; i >= 0; --i)
    {
        FRiverfrontBodyCapture& Cap = ActiveBodyCaptures[i];
        ARiverfrontUnit* Op = Cap.OpforUnit.Get();
        ARiverfrontUnit* Vic = Cap.VictimUnit.Get();
        const bool bOpValid = Op && Op->IsAlive() && !Op->IsSoldierDown(Cap.OpforSoldier) && !Op->IsSoldierInMelee(Cap.OpforSoldier);
        const bool bVicValid = Vic && !Vic->IsSoldierEvacuated(Cap.VictimSoldier) && !Vic->IsSoldierCaptured(Cap.VictimSoldier);

        if (!bOpValid || !bVicValid)
        {
            if (Op) Op->SetSoldierDraggingBody(Cap.OpforSoldier, false, FVector2D::ZeroVector, 0.0);
            if (Vic) Vic->SetSoldierBeingDragged(Cap.VictimSoldier, false, Vic->GetSoldierDownWorldPos(Cap.VictimSoldier));
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_BODY_SEIZE_STOPPED victim=%s[%d]"),
                Vic ? *Vic->GetCallsign() : TEXT("NONE"), Cap.VictimSoldier);
            ActiveBodyCaptures.RemoveAtSwap(i);
            continue;
        }

        const FVector2D CurOpPos = Op->GetSoldierWorldPos2D(Cap.OpforSoldier);
        FVector2D ToDest = Cap.ExtractDest - CurOpPos;
        const double Rem = ToDest.Size();
        const FVector2D BaseDir = Rem > 0.05 ? (ToDest / Rem) : FVector2D(1.0, 0.0);
        FVector2D Dir = BaseDir;
        FVector2D NextOpPos = CurOpPos + Dir * (2.55 * Dt);
        if (Environment)
        {
            const FBox2D SafeBounds = Environment->GetPlayableBounds().ExpandBy(-2.0);
            auto ClampDrag = [&](FVector2D P)
            {
                return FVector2D(FMath::Clamp(P.X, SafeBounds.Min.X, SafeBounds.Max.X),
                    FMath::Clamp(P.Y, SafeBounds.Min.Y, SafeBounds.Max.Y));
            };
            bool bClearStep = false;
            static constexpr double SteerAngles[] = {0.0, 35.0, -35.0, 70.0, -70.0, 110.0, -110.0};
            for (double Ang : SteerAngles)
            {
                const FVector2D CandDir = BaseDir.GetRotated(Ang);
                const FVector2D CandPos = ClampDrag(CurOpPos + CandDir * (2.55 * Dt));
                if (Environment->CanMoveTo(CandPos, 0.35f))
                {
                    Dir = CandDir;
                    NextOpPos = CandPos;
                    bClearStep = true;
                    break;
                }
            }
            if (!bClearStep)
            {
                NextOpPos = CurOpPos;
            }
        }
        const double Yaw = FVector(Dir.X, Dir.Y, 0.0).Rotation().Yaw;
        const FVector2D DraggedBodyPos = NextOpPos - Dir * 0.78;

        Op->SetSoldierDraggingBody(Cap.OpforSoldier, true, NextOpPos, Yaw);
        Vic->SetSoldierBeingDragged(Cap.VictimSoldier, true, DraggedBodyPos);

        const double HauledDist = FVector2D::Distance(DraggedBodyPos, Cap.OriginPos);
        if (HauledDist >= 16.0 || Rem <= 1.2)
        {
            Op->SetSoldierDraggingBody(Cap.OpforSoldier, false, NextOpPos, Yaw);
            Vic->MarkSoldierCaptured(Cap.VictimSoldier, Now);
            Notice = FString::Printf(TEXT("CRITICAL INCIDENT! Taliban captured fallen US soldier from %s!"), *Vic->GetCallsign());
            ActiveBodyCaptures.RemoveAtSwap(i);
        }
    }

    // 2) Detect new Taliban attempts to latch onto an unguarded / breached US casualty!
    for (ARiverfrontUnit* Vic : Units)
    {
        if (!Vic || Vic->GetSide() != ERiverfrontSide::Allied || !Vic->IsInfantry())
        {
            continue;
        }
        for (int32 VIdx = 0; VIdx < Vic->GetSoldierCount(); ++VIdx)
        {
            if (!Vic->IsSoldierDown(VIdx) || Vic->IsSoldierEvacuated(VIdx)
                || Vic->IsSoldierCaptured(VIdx) || Vic->IsSoldierBeingDragged(VIdx))
            {
                continue;
            }
            const FVector2D BodyPos = Vic->GetSoldierDownWorldPos(VIdx);
            // If ANY healthy, non-melee US soldier (own squad OR neighboring friendly squad) stands right beside the fallen buddy (<= 2.2 m), Taliban must clear them first!
            bool bCloselyGuarded = false;
            for (const ARiverfrontUnit* Friendly : Units)
            {
                if (!Friendly || !Friendly->IsAlive() || Friendly->IsEmbarked()
                    || Friendly->GetSide() != ERiverfrontSide::Allied || !Friendly->IsInfantry())
                {
                    continue;
                }
                for (int32 G = 0; G < Friendly->GetSoldierCount(); ++G)
                {
                    if (!Friendly->IsSoldierDown(G) && !Friendly->IsSoldierInMelee(G)
                        && FVector2D::Distance(Friendly->GetSoldierWorldPos2D(G), BodyPos) <= 2.2)
                    {
                        bCloselyGuarded = true;
                        break;
                    }
                }
                if (bCloselyGuarded)
                {
                    break;
                }
            }
            if (bCloselyGuarded)
            {
                continue;
            }

            // Look for an aggressive healthy Taliban fighter right on the fallen US soldier!
            for (ARiverfrontUnit* Op : Units)
            {
                if (!Op || !Op->IsAlive() || Op->IsEmbarked() || Op->GetSide() != ERiverfrontSide::Opfor || !Op->IsInfantry())
                {
                    continue;
                }
                for (int32 OIdx = 0; OIdx < Op->GetSoldierCount(); ++OIdx)
                {
                    if (Op->IsSoldierDown(OIdx) || Op->IsSoldierInMelee(OIdx) || Op->IsSoldierVaulting(OIdx) || Op->IsSoldierDraggingBody(OIdx))
                    {
                        continue;
                    }
                    const double D = FVector2D::Distance(Op->GetSoldierWorldPos2D(OIdx), BodyPos);
                    if (D <= 2.15)
                    {
                        FRiverfrontBodyCapture Cap;
                        Cap.OpforUnit = Op;
                        Cap.OpforSoldier = OIdx;
                        Cap.VictimUnit = Vic;
                        Cap.VictimSoldier = VIdx;
                        Cap.OriginPos = BodyPos;
                        const FVector2D AwayDir = (Op->GetPatrolHome() - BodyPos).GetSafeNormal();
                        Cap.ExtractDest = BodyPos + (AwayDir.IsNearlyZero() ? FVector2D(1.0, 0.0) : AwayDir) * 20.0;
                        Cap.StartedAt = Now;
                        ActiveBodyCaptures.Add(Cap);
                        Op->SetSoldierDraggingBody(OIdx, true, Op->GetSoldierWorldPos2D(OIdx), 0.0);
                        Vic->SetSoldierBeingDragged(VIdx, true, BodyPos);
                        Notice = FString::Printf(TEXT("! ALERT: TALIBAN SEIZING FALLEN US SOLDIER (%s) — STOP THEM !"), *Vic->GetCallsign());
                        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_BODY_SEIZE_START opfor=%s[%d] victim=%s[%d] pos=(%.1f,%.1f)"),
                            *Op->GetCallsign(), OIdx, *Vic->GetCallsign(), VIdx, BodyPos.X, BodyPos.Y);
                        break;
                    }
                }
                if (Vic->IsSoldierBeingDragged(VIdx))
                {
                    break;
                }
            }
        }
    }
}

void ARiverfrontController::TickDynamicCASAndQRF(double Now)
{
    if (!Environment)
    {
        return;
    }
    const double Dt = GetWorld() ? FMath::Clamp(static_cast<double>(GetWorld()->GetDeltaSeconds()), 0.005, 0.1) : 0.05;
    const FBox2D Bounds = Environment->GetPlayableBounds();

    // Helper: closest distance from a point to any living Allied ground unit (danger-close safety check for Hellfire/Hydra!)
    auto MinFriendlyGroundDist = [this](FVector2D Point) -> double
    {
        double Best = 1e9;
        for (const ARiverfrontUnit* U : Units)
        {
            if (U && U->IsAlive() && !U->IsEmbarked() && U->GetSide() == ERiverfrontSide::Allied && !U->IsAircraft())
            {
                const double D = U->IsInfantry() ? U->NearestLivingSoldierDistanceM(Point) : FVector2D::Distance(U->GetGroundPosition(), Point);
                Best = FMath::Min(Best, D);
            }
        }
        return Best;
    };

    // =========================================================================
    // 1. AI-CONTROLLED DYNAMIC CAS (AH-64 APACHE: HIGH INGRESS -> TOP-DOWN DIVE -> PULL-UP CLIMB -> SWING AROUND -> EGRESS)
    // =========================================================================
    if (CASMission.bIsActive())
    {
        ARiverfrontUnit* Apache = CASMission.Apache.Get();
        if (!Apache || !Apache->IsAlive())
        {
            if (Apache && !Apache->IsAlive())
            {
                ApacheRadioQueue.Reset();
                Notice = FString::Printf(TEXT("%s SHOT DOWN! CAS unavailable for 35s!"), *Apache->GetCallsign());
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_CAS_LOST bird=%s"), *Apache->GetCallsign());
            }
            CASMission.Apache.Reset();
            CASMission.Phase = ERiverfrontCASPhase::Inactive;
            CASMission.CooldownUntil = Now + 35.0;
        }
        else if (CASMission.Phase == ERiverfrontCASPhase::Ingress)
        {
            // Enter high & steady (36 m, 22 u/s, nose pitched down into cruise!) toward standoff IP ~155 units (310 m) off Killbox
            Apache->SetApacheAimTarget(false);
            Apache->SetApacheFlightProfile(36.0, 0.0, false, false, 22.0, 22.0, false);
            const FVector2D EntryPt = CASMission.ZoneCenter
                + FVector2D(FMath::Cos(CASMission.OrbitAngleRad), FMath::Sin(CASMission.OrbitAngleRad)) * 155.0;
            Apache->SetDirectFlightWaypoint(EntryPt);
            // Call "This is Viper-1 on station." immediately as soon as the Apache appears on the map!
            if (!CASMission.bOnStationRadioSent && Apache->GetGroundPosition().X >= Bounds.Min.X - 6.0)
            {
                CASMission.bOnStationRadioSent = true;
                QueueApacheRadio(EApacheRadioEvent::OnStation, Now);
                Notice = TEXT("VIPER-1: This is Viper-1 on station.");
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_CAS_ON_STATION bird=%s zone=(%.1f,%.1f) alt=%.1fm hf=%d hyd=%d"),
                    *Apache->GetCallsign(), CASMission.ZoneCenter.X, CASMission.ZoneCenter.Y,
                    Apache->GetApacheAltitude(), Apache->GetApacheHellfireAmmo(), Apache->GetApacheHydraAmmo());
            }
            if (FVector2D::Distance(Apache->GetGroundPosition(), CASMission.ZoneCenter) <= 178.0)
            {
                CASMission.Phase = ERiverfrontCASPhase::OrbitEngage;
                CASMission.PassPhase = ERiverfrontApachePassPhase::HighApproach;
                CASMission.AttackStyle = ERiverfrontApacheAttackStyle::DivingFire;
                CASMission.PassCruiseAltM = 36.0;
                CASMission.PassFloorAltM = 21.5;
                CASMission.PassWeaponsFired = 0;
                CASMission.PassPhaseStartedAt = Now;
                CASMission.OnStationUntil = Now + 95.0;
                CASMission.ZoneClearSince = -100.0;
                CASMission.bSpottedRadioSent = false;
                if (!CASMission.bOnStationRadioSent)
                {
                    CASMission.bOnStationRadioSent = true;
                    QueueApacheRadio(EApacheRadioEvent::OnStation, Now);
                }
            }
        }
        else if (CASMission.Phase == ERiverfrontCASPhase::OrbitEngage)
        {
            const FBox2D AirBounds = Bounds.ExpandBy(65.0);
            auto ClampAir = [&](FVector2D P)
            {
                return FVector2D(FMath::Clamp(P.X, AirBounds.Min.X, AirBounds.Max.X),
                    FMath::Clamp(P.Y, AirBounds.Min.Y, AirBounds.Max.Y));
            };
            auto StyleName = [](ERiverfrontApacheAttackStyle S) -> const TCHAR*
            {
                switch (S)
                {
                case ERiverfrontApacheAttackStyle::RunningFire: return TEXT("RunningFire");
                case ERiverfrontApacheAttackStyle::StandoffHoverPop: return TEXT("StandoffHoverPop");
                default: return TEXT("DivingFire");
                }
            };
            auto PhaseName = [](ERiverfrontApachePassPhase P) -> const TCHAR*
            {
                switch (P)
                {
                case ERiverfrontApachePassPhase::DiveAttack: return TEXT("Attack");
                case ERiverfrontApachePassPhase::PullUpBreak: return TEXT("BreakOut");
                case ERiverfrontApachePassPhase::SwingAround: return TEXT("RTTReposition");
                default: return TEXT("Approach");
                }
            };

            // 1) Check Battle-Damage / Out-of-Ammo / Bingo-Fuel RTB triggers first!
            const bool bBattleDamaged = Apache->GetCombat().Health <= (Apache->GetCombat().MaxHealth * 45) / 100;
            const bool bOutOfAmmo = Apache->IsApacheOutOfAmmo();
            const bool bLowFuel = (Now >= CASMission.OnStationUntil);

            // 2) Scan Killbox for highest-priority target (expand slightly if enemies scatter just outside)
            ARiverfrontUnit* BestTarget = nullptr;
            double BestScore = -1e9;
            for (const double SearchRadius : {CASMission.ZoneRadius, CASMission.ZoneRadius + 22.0})
            {
                for (ARiverfrontUnit* U : Units)
                {
                    if (!U || !U->IsAlive() || U->IsEmbarked() || U->GetSide() != ERiverfrontSide::Opfor)
                    {
                        continue;
                    }
                    const double DistToZone = FVector2D::Distance(U->GetGroundPosition(), CASMission.ZoneCenter);
                    if (DistToZone > SearchRadius || !IsTargetVisibleToUnit(*Apache, *U, Now))
                    {
                        continue;
                    }
                    double Score = 40.0 - DistToZone * 0.7;
                    if (U->IsVehicle() && !U->IsTechnical())
                    {
                        Score += Apache->CanFireApacheHellfire(Now) ? 105.0 : 52.0;
                    }
                    else if (U->IsTechnical() || U->IsDShK())
                    {
                        Score += Apache->CanFireApacheHellfire(Now) ? 95.0 : 62.0;
                    }
                    else if (U->IsInfantry())
                    {
                        const double HydraBonus = (Apache->CanFireApacheHydra(Now) && !Apache->CanFireApacheHellfire(Now)) ? 45.0 : 0.0;
                        Score += 35.0 + U->GetLivingSoldierCount() * 5.0 + HydraBonus;
                    }
                    for (const FRiverfrontBodyCapture& Cap : ActiveBodyCaptures)
                    {
                        if (Cap.OpforUnit.Get() == U) { Score += 80.0; break; }
                    }
                    if (Score > BestScore)
                    {
                        BestScore = Score;
                        BestTarget = U;
                    }
                }
                if (BestTarget) break;
            }

            auto AnnounceTargetIfNew = [&](ARiverfrontUnit* T)
            {
                if (!T || CASMission.LastAnnouncedTarget.Get() == T)
                {
                    return;
                }
                CASMission.LastAnnouncedTarget = T;
                if (T->IsTechnical()) QueueApacheRadio(EApacheRadioEvent::Technical, Now);
                else if (T->IsVehicle() || T->IsDShK()) QueueApacheRadio(EApacheRadioEvent::Armor, Now);
                else if (T->IsInfantry()) QueueApacheRadio(EApacheRadioEvent::Infantry, Now);
            };

            if (BestTarget)
            {
                CASMission.ZoneClearSince = -100.0;
                // Call "Viper-1, targets spotted." early during initial high approach before committing to first attack run!
                if (!CASMission.bSpottedRadioSent && CASMission.PassPhase == ERiverfrontApachePassPhase::HighApproach
                    && !CASMission.LastAnnouncedTarget.IsValid() && FVector2D::Distance(Apache->GetGroundPosition(), BestTarget->GetGroundPosition()) > 160.0)
                {
                    CASMission.bSpottedRadioSent = true;
                    QueueApacheRadio(EApacheRadioEvent::TargetsSpotted, Now);
                }
            }
            else if (CASMission.ZoneClearSince < 0.0)
            {
                CASMission.ZoneClearSince = Now;
            }

            // Reports justify a closer search, never a weapons release.
            bool bSearchReportedContact = false;
            if (!BestTarget)
            {
                for (const auto& Item : EnemyIntel)
                {
                    const auto& Report = Item.Value;
                    if (Report.IsFresh(Now) && Now - Report.LastSeenAt <= 20
                        && FVector2D::Distance(Report.LastKnownPos, CASMission.ZoneCenter) <= CASMission.ZoneRadius + 22)
                    {
                        bSearchReportedContact = true;
                        break;
                    }
                }
            }
            const bool bSearchEnded = !BestTarget && Now - CASMission.ZoneClearSince >= (bSearchReportedContact ? 18.0 : 8.0);
            if (bBattleDamaged || bOutOfAmmo || bLowFuel || bSearchEnded)
            {
                CASMission.Phase = ERiverfrontCASPhase::Egress;
                CASMission.EgressPoint = FVector2D(Bounds.Min.X - 34.0,
                    FMath::Clamp(Apache->GetGroundPosition().Y, Bounds.Min.Y + 6.0, Bounds.Max.Y - 6.0));
                Apache->SetApacheAimTarget(false);
                Apache->SetApacheFlightProfile(38.0, 0.0, bBattleDamaged, false, 23.0, 22.0, false);
                Apache->SetDirectFlightWaypoint(CASMission.EgressPoint);
                // Precautionary IR flare burst on battle-damage / egress climb-out!
                if (bBattleDamaged || FMath::FRand() < 0.65f)
                {
                    DispenseApacheFlareSalvo(*Apache, bBattleDamaged ? 6 : 4, Now);
                }

                const TCHAR* ReasonTag = TEXT("CLEAR");
                if (bBattleDamaged)
                {
                    const bool bHydraulics = FMath::RandBool();
                    QueueApacheRadio(bHydraulics ? EApacheRadioEvent::HitHydraulics : EApacheRadioEvent::HitStabilizers, Now);
                    Notice = bHydraulics
                        ? TEXT("VIPER-1: We're hit! Hydraulic pressure is dropping. Returning to base.")
                        : TEXT("VIPER-1: We're hit! Stabilizers are damaged. Returning to base.");
                    ReasonTag = bHydraulics ? TEXT("DAMAGE_HYDRAULICS") : TEXT("DAMAGE_STABILIZERS");
                }
                else if (bOutOfAmmo)
                {
                    QueueApacheRadio(EApacheRadioEvent::OutOfAmmo, Now);
                    Notice = TEXT("VIPER-1: That's all folks. We're out of ammo. Returning to base.");
                    ReasonTag = TEXT("OUT_OF_AMMO");
                }
                else if (bLowFuel)
                {
                    QueueApacheRadio(EApacheRadioEvent::LowFuel, Now);
                    Notice = TEXT("VIPER-1: Running low on fuel. Returning to base.");
                    ReasonTag = TEXT("LOW_FUEL");
                }
                else if (bSearchReportedContact || CASMission.LastAnnouncedTarget.IsExplicitlyNull())
                {
                    ReasonTag = TEXT("NO_VISUAL");
                    Notice = TEXT("VIPER-1: Unable to confirm targets. Returning to base.");
                }
                else
                {
                    QueueApacheRadio(EApacheRadioEvent::KillboxClear, Now);
                    Notice = TEXT("VIPER-1: Killbox clear — climbing out and returning to base.");
                }
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_CAS_EGRESS bird=%s reason=%s alt=%.1fm"),
                    *Apache->GetCallsign(), ReasonTag, Apache->GetApacheAltitude());
            }
            else
            {
                // 3) Varied FM 3-04.126 Rotary-Wing Attack Profiles & Non-Circular RTT Re-Attack:
                //    - DivingFire:       High standoff nose-down dive (36 m -> 21 m), safe break-off at 54 u
                //    - StandoffHoverPop: Slow lateral-crabbing standoff (7 u/s at 88..116 u), pedals hold nose < 3 deg on target
                //    - RunningFire:      Fast shallow offset running-fire pass (28 m -> 23 m) from a fresh compass flank
                //    - BreakOut -> RTTReposition: Irregular figure-8 / L-attack / teardrop climb-out with flares,
                //      then slow braking flare into NextAttackIP where tail-rotor pedals align nose <= 13 deg BEFORE next attack!
                ARiverfrontUnit* PassTarget = CASMission.CurrentPassTarget.Get();
                if (!PassTarget || !IsTargetVisibleToUnit(*Apache, *PassTarget, Now))
                {
                    PassTarget = BestTarget;
                    CASMission.CurrentPassTarget = PassTarget;
                }
                const FVector2D ApachePos = Apache->GetGroundPosition();

                // Periodic helicopter flight telemetry (1 Hz) for verifying non-circular pathing, pitch, roll, & sideslip
                if (Now - CASMission.LastFlightTelemetryAt >= 1.0)
                {
                    CASMission.LastFlightTelemetryAt = Now;
                    const double TelDist = PassTarget ? FVector2D::Distance(ApachePos, PassTarget->GetGroundPosition())
                        : FVector2D::Distance(ApachePos, CASMission.ZoneCenter);
                    const double TelNose = PassTarget ? Apache->GetTargetAngleOffNoseDeg(PassTarget->GetGroundPosition()) : 0.0;
                    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_APACHE_FLIGHT t=%.1f phase=%s style=%s pos=(%.1f,%.1f) alt=%.1fm spd=%.1f pitch=%.1f roll=%.1f slip=%.1f nose=%.1f dist=%.1f"),
                        Now, PhaseName(CASMission.PassPhase), StyleName(CASMission.AttackStyle),
                        ApachePos.X, ApachePos.Y, Apache->GetApacheAltitude(), Apache->GetApacheSpeed(),
                        Apache->GetApachePitchDeg(), Apache->GetApacheRollDeg(), Apache->GetApacheSideslipDeg(),
                        TelNose, TelDist);
                }

                // Helper to initiate an organic non-circular break-off and plan the next varied FM 3-04.126 attack style + IP
                auto CommitBreakAndPlanNextPass = [&]()
                {
                    CASMission.PassPhase = ERiverfrontApachePassPhase::PullUpBreak;
                    CASMission.PassPhaseStartedAt = Now;
                    CASMission.PassCount++;
                    CASMission.BreakTurnSign = -CASMission.BreakTurnSign; // Alternate flanks for figure-8 / S-pattern (NOT circular!)
                    CASMission.PassHoverStrafeSign = -CASMission.PassHoverStrafeSign;
                    Apache->SetApacheAimTarget(false);

                    // Irregular break-off angle (42..74 deg off attack heading) & varied climb altitude (33..39 m)
                    const double BreakAngleDeg = CASMission.BreakTurnSign * FMath::FRandRange(44.0, 72.0);
                    const FVector2D OutDir = CASMission.PassAttackDir.GetRotated(BreakAngleDeg).GetSafeNormal();
                    const double PullDist = FMath::FRandRange(118.0, 138.0);
                    CASMission.PullUpGoal = ClampAir(CASMission.ZoneCenter + OutDir * PullDist);

                    // Select next AttackStyle to showcase authentic tactical variety
                    if (CASMission.PassCount == 1)
                    {
                        CASMission.AttackStyle = ERiverfrontApacheAttackStyle::StandoffHoverPop;
                    }
                    else if (CASMission.PassCount == 2)
                    {
                        CASMission.AttackStyle = ERiverfrontApacheAttackStyle::RunningFire;
                    }
                    else
                    {
                        const int32 Roll = CASMission.PassCount % 3;
                        CASMission.AttackStyle = (Roll == 0) ? ERiverfrontApacheAttackStyle::DivingFire
                            : ((Roll == 1) ? ERiverfrontApacheAttackStyle::StandoffHoverPop : ERiverfrontApacheAttackStyle::RunningFire);
                    }

                    // Choose a fresh non-circular standoff IP (teardrop pitch-back, L-attack cross-flank, or high offset IP)
                    const double OutBearing = FMath::Atan2(OutDir.Y, OutDir.X);
                    double IPBearing = OutBearing;
                    double IPRadius = 122.0;
                    if (CASMission.AttackStyle == ERiverfrontApacheAttackStyle::StandoffHoverPop)
                    {
                        // Teardrop / RTT pitch-back onto a fresh flank at crisp standoff range (96..112 u)
                        IPBearing = OutBearing + CASMission.BreakTurnSign * FMath::FRandRange(0.32, 0.58);
                        IPRadius = FMath::FRandRange(96.0, 112.0);
                        CASMission.PassCruiseAltM = FMath::FRandRange(30.5, 33.5);
                        CASMission.PassFloorAltM = FMath::FRandRange(27.5, 30.0);
                    }
                    else if (CASMission.AttackStyle == ERiverfrontApacheAttackStyle::RunningFire)
                    {
                        // Cross-flank L-attack running-fire IP from a different compass quadrant (112..128 u)
                        IPBearing = OutBearing + CASMission.BreakTurnSign * FMath::FRandRange(0.75, 1.12);
                        IPRadius = FMath::FRandRange(112.0, 128.0);
                        CASMission.PassCruiseAltM = FMath::FRandRange(28.5, 31.5);
                        CASMission.PassFloorAltM = FMath::FRandRange(22.5, 24.5);
                    }
                    else
                    {
                        // High diving-fire IP offset well away from previous attack bearing
                        IPBearing = OutBearing + CASMission.BreakTurnSign * FMath::FRandRange(0.55, 0.95);
                        IPRadius = FMath::FRandRange(118.0, 136.0);
                        CASMission.PassCruiseAltM = FMath::FRandRange(35.0, 38.5);
                        CASMission.PassFloorAltM = FMath::FRandRange(20.5, 22.5);
                    }

                    CASMission.NextAttackIP = ClampAir(CASMission.ZoneCenter
                        + FVector2D(FMath::Cos(IPBearing), FMath::Sin(IPBearing)) * IPRadius);
                    // Smooth outward midpoint so the reposition curve flows like an organic S / teardrop instead of a sharp corner
                    const double MidBearing = OutBearing + FMath::FindDeltaAngleRadians(OutBearing, IPBearing) * 0.52;
                    CASMission.RepositionMidPt = ClampAir(CASMission.ZoneCenter
                        + FVector2D(FMath::Cos(MidBearing), FMath::Sin(MidBearing)) * (IPRadius + 18.0));
                    CASMission.bPassedRepositionMid = (FVector2D::Distance(CASMission.PullUpGoal, CASMission.NextAttackIP) < 42.0);

                    if (CASMission.PassCount == 1 || FMath::FRand() < 0.72f)
                    {
                        DispenseApacheFlareSalvo(*Apache, 5, Now);
                    }
                    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_APACHE_PULLUP bird=%s pass=%d next_style=%s alt=%.1fm pitch=%.1f next_ip=(%.1f,%.1f)"),
                        *Apache->GetCallsign(), CASMission.PassCount, StyleName(CASMission.AttackStyle),
                        Apache->GetApacheAltitude(), Apache->GetApachePitchDeg(),
                        CASMission.NextAttackIP.X, CASMission.NextAttackIP.Y);
                };

                if (CASMission.PassPhase == ERiverfrontApachePassPhase::HighApproach)
                {
                    if (!PassTarget)
                    {
                        Apache->SetApacheAimTarget(false);
                        const FVector2D FromZone = (ApachePos - CASMission.ZoneCenter).GetSafeNormal();
                        const double CurBearing = FromZone.IsNearlyZero() ? CASMission.OrbitAngleRad : FMath::Atan2(FromZone.Y, FromZone.X);
                        const double SearchRadius = bSearchReportedContact ? 96.0 : 124.0;
                        const FVector2D PatrolPt = ClampAir(CASMission.ZoneCenter
                            + FVector2D(FMath::Cos(CurBearing + CASMission.OrbitDir * 0.6), FMath::Sin(CurBearing + CASMission.OrbitDir * 0.6)) * SearchRadius);
                        Apache->SetApacheFlightProfile(bSearchReportedContact ? 42.0 : 35.0, 0.0, false, false, 16.5, 24.0, false);
                        Apache->SetDirectFlightWaypoint(PatrolPt);
                    }
                    else
                    {
                        const FVector2D TPos = PassTarget->GetGroundPosition();
                        const double Dist = FVector2D::Distance(ApachePos, TPos);
                        const double NoseDeg = Apache->GetTargetAngleOffNoseDeg(TPos);
                        // High steady nose-down cruise; gently track target with nose once within 165 u
                        Apache->SetApacheAimTarget(Dist <= 165.0, TPos);
                        const double AppSpeed = (CASMission.AttackStyle == ERiverfrontApacheAttackStyle::RunningFire) ? 20.5 : 21.5;
                        Apache->SetApacheFlightProfile(CASMission.PassCruiseAltM, -1.0, false, false, AppSpeed, 24.0, false);
                        Apache->SetDirectFlightWaypoint(TPos);

                        if (Dist <= 178.0 && NoseDeg <= 36.0)
                        {
                            AnnounceTargetIfNew(PassTarget);
                        }

                        if (Dist <= 136.0 && (NoseDeg <= 14.0 || (NoseDeg <= 22.0 && Dist <= 116.0 && (Now - CASMission.PassPhaseStartedAt) >= 4.0)))
                        {
                            CASMission.PassPhase = ERiverfrontApachePassPhase::DiveAttack;
                            CASMission.PassPhaseStartedAt = Now;
                            CASMission.PassWeaponsFired = 0;
                            const FVector2D Dir = (TPos - ApachePos).GetSafeNormal();
                            CASMission.PassAttackDir = Dir.IsNearlyZero() ? FVector2D(1.0, 0.0) : Dir;
                            CASMission.LastAttackBearingRad = FMath::Atan2(-CASMission.PassAttackDir.Y, -CASMission.PassAttackDir.X);
                            AnnounceTargetIfNew(PassTarget);
                            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_APACHE_DIVE_START bird=%s style=%s target=%s dist=%.1f nose_deg=%.1f alt=%.1fm pitch=%.1f"),
                                *Apache->GetCallsign(), StyleName(CASMission.AttackStyle), *PassTarget->GetCallsign(),
                                Dist, NoseDeg, Apache->GetApacheAltitude(), Apache->GetApachePitchDeg());
                        }
                    }
                }
                else if (CASMission.PassPhase == ERiverfrontApachePassPhase::DiveAttack)
                {
                    if (!PassTarget || !IsTargetVisibleToUnit(*Apache, *PassTarget, Now))
                    {
                        // If hovering at standoff and another target is right in front in the Killbox, shift nose smoothly onto it before breaking!
                        if (CASMission.AttackStyle == ERiverfrontApacheAttackStyle::StandoffHoverPop
                            && BestTarget && BestTarget->IsAlive()
                            && (Now - CASMission.PassPhaseStartedAt) < 3.6
                            && FVector2D::Distance(ApachePos, BestTarget->GetGroundPosition()) >= 72.0)
                        {
                            CASMission.CurrentPassTarget = BestTarget;
                            PassTarget = BestTarget;
                            AnnounceTargetIfNew(PassTarget);
                        }
                        else
                        {
                            CommitBreakAndPlanNextPass();
                        }
                    }

                    if (CASMission.PassPhase == ERiverfrontApachePassPhase::DiveAttack && PassTarget && PassTarget->IsAlive())
                    {
                        const FVector2D TPos = PassTarget->GetGroundPosition();
                        const double Dist = FVector2D::Distance(ApachePos, TPos);
                        const double NoseDeg = Apache->GetTargetAngleOffNoseDeg(TPos);
                        const double Elapsed = Now - CASMission.PassPhaseStartedAt;
                        const FVector2D ToTargetDir = (TPos - ApachePos).GetSafeNormal();
                        const FVector2D LateralPerp(-ToTargetDir.Y, ToTargetDir.X);

                        // Always track PassTarget with decoupled nose aim authority (full pedals at slow speed, weathercock-clamped at fast speed!)
                        Apache->SetApacheAimTarget(true, TPos);

                        if (CASMission.AttackStyle == ERiverfrontApacheAttackStyle::StandoffHoverPop)
                        {
                            // FM 3-04.126 Hovering / Slow-Moving Standoff Fire:
                            // Slow lateral-crabbing strafe (7.5 u/s perpendicular to target) at 86..118 u standoff while pedals hold nose dead-on (< 3 deg)!
                            const double RangeAdjust = (Dist > 112.0) ? 16.0 : ((Dist < 80.0) ? -18.0 : 0.0);
                            const FVector2D StrafeGoal = ClampAir(ApachePos
                                + LateralPerp * (CASMission.PassHoverStrafeSign * 36.0)
                                + ToTargetDir * RangeAdjust);
                            const double GoalAlt = FMath::Lerp(CASMission.PassCruiseAltM, CASMission.PassFloorAltM, FMath::Clamp(Elapsed / 3.5, 0.0, 1.0));
                            Apache->SetApacheFlightProfile(GoalAlt, 0.0, false, false, 7.6, 46.0, false);
                            Apache->SetDirectFlightWaypoint(StrafeGoal);
                        }
                        else if (CASMission.AttackStyle == ERiverfrontApacheAttackStyle::RunningFire)
                        {
                            // FM 3-04.126 Running Fire:
                            // Fast shallow offset run (29 -> 23 m, 20.5 u/s) curving slightly laterally around the Killbox while nose crabs onto target!
                            const double RunT = FMath::Clamp((126.0 - Dist) / 74.0, 0.0, 1.0);
                            const double GoalAlt = FMath::Lerp(CASMission.PassCruiseAltM, CASMission.PassFloorAltM, RunT);
                            const FVector2D OffsetGoal = TPos + LateralPerp * (CASMission.PassHoverStrafeSign * 14.0);
                            Apache->SetApacheFlightProfile(GoalAlt, -2.0, false, false, 20.5, 24.0, false);
                            Apache->SetDirectFlightWaypoint(OffsetGoal);
                        }
                        else
                        {
                            // FM 3-04.126 Diving Fire:
                            // High-to-low steady nose-down dive (36 -> 21 m, 22.0 u/s) straight down the attack corridor!
                            const double DiveT = FMath::Clamp((134.0 - Dist) / 80.0, 0.0, 1.0);
                            const double GoalAlt = FMath::Lerp(CASMission.PassCruiseAltM, CASMission.PassFloorAltM, DiveT);
                            Apache->SetApacheFlightProfile(GoalAlt, -3.0, false, false, 22.0, 22.0, false);
                            Apache->SetDirectFlightWaypoint(TPos);
                        }

                        const double MinFriendly = MinFriendlyGroundDist(TPos);
                        const bool bHardTarget = PassTarget->IsVehicle() || PassTarget->IsTechnical() || PassTarget->IsDShK();

                        // REALISTIC LONGER STANDOFF WEAPON ENVELOPES:
                        // 1) AGM-114 Hellfire (guided): <= 10.0 deg off nose at standoff 54..142 m
                        // 2) Hydra-70 2.75" Rockets (unguided): straight-on <= 6.0 deg at medium standoff 50..112 units (100..224 m)!
                        // 3) M230 30 mm Chain Gun (turreted): standoff bursts 46..112 units (92..224 m)!
                        if (bHardTarget && NoseDeg <= 10.0 && Dist >= 54.0 && Dist <= 142.0
                            && Apache->CanFireApacheHellfire(Now) && MinFriendly >= 8.5)
                        {
                            LaunchApacheHellfire(*Apache, *PassTarget, Now);
                            CASMission.PassWeaponsFired++;
                        }
                        else if (NoseDeg <= 6.0 && Dist >= 50.0 && Dist <= 112.0
                            && Apache->CanFireApacheHydra(Now) && MinFriendly >= 10.0
                            && ((PassTarget->IsInfantry() && PassTarget->GetLivingSoldierCount() >= 2)
                                || (bHardTarget && Apache->GetApacheHellfireAmmo() == 0)))
                        {
                            LaunchApacheHydraSalvo(*Apache, *PassTarget, TPos, Now);
                            CASMission.PassWeaponsFired++;
                        }
                        else if (Dist <= 112.0 && Dist >= 46.0 && NoseDeg <= 36.0 && Apache->CanFireApacheChainGun(Now)
                            && Apache->GetApacheChainGunBursts() > 0
                            && !(PassTarget->IsInfantry() && PassTarget->GetLivingSoldierCount() >= 2
                                && Apache->CanFireApacheHydra(Now) && Dist >= 54.0 && MinFriendly >= 10.0))
                        {
                            const int32 GunDmg = Apache->FireAt(*PassTarget, Now);
                            if (GunDmg > 0)
                            {
                                Apache->ConsumeApacheChainGunBurst();
                                Environment->DamageHouse(Environment->HouseImpact(Apache->GetActorLocation(), PassTarget->CombatAimPoint()), ERiverfrontShotKind::Grenade, Now);
                                CASMission.PassWeaponsFired++;
                                PlayVolleyEffects(*Apache, *PassTarget, Now);
                                ApplyCombatDamage(*PassTarget, Apache, GunDmg, true, ERiverfrontDamageClass::HeavyAntiArmor);
                                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_APACHE_CHAINGUN bird=%s style=%s target=%s dmg=%d nose_deg=%.1f dist=%.1f alt=%.1fm pitch=%.1f"),
                                    *Apache->GetCallsign(), StyleName(CASMission.AttackStyle), *PassTarget->GetCallsign(),
                                    GunDmg, NoseDeg, Dist, Apache->GetApacheAltitude(), Apache->GetApachePitchDeg());
                            }
                        }

                        // Break-off condition tailored to AttackStyle:
                        const bool bHoverDone = (CASMission.AttackStyle == ERiverfrontApacheAttackStyle::StandoffHoverPop)
                            && ((CASMission.PassWeaponsFired >= 2 && Elapsed >= 3.2) || Elapsed >= 4.8 || Dist <= 56.0);
                        const bool bRunDiveDone = (CASMission.AttackStyle != ERiverfrontApacheAttackStyle::StandoffHoverPop)
                            && (Dist <= 54.0 || Elapsed >= 5.2);
                        if (bHoverDone || bRunDiveDone)
                        {
                            CommitBreakAndPlanNextPass();
                        }
                    }
                }
                else if (CASMission.PassPhase == ERiverfrontApachePassPhase::PullUpBreak)
                {
                    // Collective climb outbound while smoothly banking away (nose stays authentically nose-down into forward climb!)
                    Apache->SetApacheAimTarget(false);
                    const double ClimbGoalAlt = FMath::Max(34.5, CASMission.PassCruiseAltM + 2.0);
                    Apache->SetApacheFlightProfile(ClimbGoalAlt, 0.5, false, false, 19.5, 24.0, false);
                    Apache->SetDirectFlightWaypoint(CASMission.PullUpGoal);
                    const double DistZone = FVector2D::Distance(ApachePos, CASMission.ZoneCenter);
                    const double BreakElapsed = Now - CASMission.PassPhaseStartedAt;
                    if ((DistZone >= 102.0 && Apache->GetApacheAltitude() >= 31.0 && BreakElapsed >= 2.6)
                        || FVector2D::Distance(ApachePos, CASMission.PullUpGoal) <= 18.0
                        || BreakElapsed >= 4.8)
                    {
                        CASMission.PassPhase = ERiverfrontApachePassPhase::SwingAround;
                        CASMission.PassPhaseStartedAt = Now;
                        CASMission.CurrentPassTarget.Reset();
                        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_APACHE_TURNAROUND bird=%s next_style=%s dist_zone=%.1f alt=%.1fm spd=%.1f pitch=%.1f"),
                            *Apache->GetCallsign(), StyleName(CASMission.AttackStyle), DistZone,
                            Apache->GetApacheAltitude(), Apache->GetApacheSpeed(), Apache->GetApachePitchDeg());
                    }
                }
                else // SwingAround (FM 3-04.126 Return-to-Target Reposition + Deceleration Flare + Tail-Rotor Pedal Pivot!)
                {
                    const double SwingElapsed = Now - CASMission.PassPhaseStartedAt;
                    if (!CASMission.bPassedRepositionMid)
                    {
                        if (FVector2D::Distance(ApachePos, CASMission.RepositionMidPt) <= 26.0 || SwingElapsed >= 3.2)
                        {
                            CASMission.bPassedRepositionMid = true;
                        }
                    }

                    const FVector2D ActiveWP = CASMission.bPassedRepositionMid ? CASMission.NextAttackIP : CASMission.RepositionMidPt;
                    const double DistToIP = FVector2D::Distance(ApachePos, CASMission.NextAttackIP);
                    const bool bNearIP = CASMission.bPassedRepositionMid && (DistToIP <= 44.0);
                    const bool bPedalPivot = bNearIP || (SwingElapsed >= 3.4);

                    // Fly smoothly to NextAttackIP; decelerate softly into IP so cyclic naturally flares nose briefly & pedals pivot cleanly!
                    const double RepSpeed = bNearIP ? 7.2 : 17.5;
                    const double RepYaw = bPedalPivot ? 48.0 : 28.0;
                    Apache->SetApacheFlightProfile(CASMission.PassCruiseAltM, bNearIP ? 1.5 : 0.0, false, false, RepSpeed, RepYaw, bNearIP);
                    Apache->SetDirectFlightWaypoint(ActiveWP);

                    if (BestTarget)
                    {
                        const FVector2D TPos = BestTarget->GetGroundPosition();
                        const double DistTarget = FVector2D::Distance(ApachePos, TPos);
                        const double NoseDeg = Apache->GetTargetAngleOffNoseDeg(TPos);

                        if (bPedalPivot)
                        {
                            Apache->SetApacheAimTarget(true, TPos);
                            if (DistTarget <= 178.0 && NoseDeg <= 40.0)
                            {
                                AnnounceTargetIfNew(BestTarget);
                            }
                        }
                        else
                        {
                            Apache->SetApacheAimTarget(false);
                        }

                        // GUARANTEED CLEAN MULTI-PASS ALIGNMENT GATE:
                        // Wait until nose is smoothly pedal-aligned (<= 13 deg) at real standoff (>= 74 u) before committing!
                        const bool bAlignedAtIP = bPedalPivot && DistTarget >= 74.0 && NoseDeg <= 13.0
                            && (DistToIP <= 48.0 || SwingElapsed >= 3.6);
                        if (bAlignedAtIP || (SwingElapsed >= 9.0 && DistTarget >= 66.0))
                        {
                            CASMission.CurrentPassTarget = BestTarget;
                            CASMission.PassPhaseStartedAt = Now;
                            CASMission.PassWeaponsFired = 0;
                            const FVector2D Dir = (TPos - ApachePos).GetSafeNormal();
                            CASMission.PassAttackDir = Dir.IsNearlyZero() ? FVector2D(1.0, 0.0) : Dir;
                            CASMission.LastAttackBearingRad = FMath::Atan2(-CASMission.PassAttackDir.Y, -CASMission.PassAttackDir.X);
                            AnnounceTargetIfNew(BestTarget);

                            if (CASMission.AttackStyle == ERiverfrontApacheAttackStyle::StandoffHoverPop && DistTarget <= 126.0)
                            {
                                // Enter slow lateral-crabbing standoff engagement directly — nose is already locked dead-on!
                                CASMission.PassPhase = ERiverfrontApachePassPhase::DiveAttack;
                                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_APACHE_DIVE_START bird=%s style=%s target=%s dist=%.1f nose_deg=%.1f alt=%.1fm pitch=%.1f"),
                                    *Apache->GetCallsign(), StyleName(CASMission.AttackStyle), *BestTarget->GetCallsign(),
                                    DistTarget, NoseDeg, Apache->GetApacheAltitude(), Apache->GetApachePitchDeg());
                            }
                            else
                            {
                                CASMission.PassPhase = ERiverfrontApachePassPhase::HighApproach;
                                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_APACHE_REATTACK_IP bird=%s style=%s target=%s dist=%.1f nose_deg=%.1f alt=%.1fm spd=%.1f pitch=%.1f"),
                                    *Apache->GetCallsign(), StyleName(CASMission.AttackStyle), *BestTarget->GetCallsign(),
                                    DistTarget, NoseDeg, Apache->GetApacheAltitude(), Apache->GetApacheSpeed(), Apache->GetApachePitchDeg());
                            }
                        }
                    }
                    else
                    {
                        Apache->SetApacheAimTarget(false);
                    }
                }
            }
        }
        else if (CASMission.Phase == ERiverfrontCASPhase::Egress)
        {
            Apache->SetDirectFlightWaypoint(CASMission.EgressPoint);
            if (FVector2D::Distance(Apache->GetGroundPosition(), CASMission.EgressPoint) <= 7.0
                || Apache->GetGroundPosition().X <= Bounds.Min.X - 24.0)
            {
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_CAS_EXITED_BOARD bird=%s"), *Apache->GetCallsign());
                DeleteUnit(Apache);
                CASMission.Apache.Reset();
                CASMission.Phase = ERiverfrontCASPhase::Inactive;
                CASMission.CooldownUntil = Now + 22.0;
            }
        }
    }

    // =========================================================================
    // 2. AI-CONTROLLED DYNAMIC QRF (INGRESS -> MOBILE RELIEF/EVAC -> EGRESS)
    // =========================================================================
    if (QRFMission.bIsActive())
    {
        // Prune dead/destroyed QRF vehicles
        QRFMission.Vehicles.RemoveAll([](const TWeakObjectPtr<ARiverfrontUnit>& V) { return !V.IsValid() || !V->IsAlive(); });
        if (QRFMission.Vehicles.IsEmpty())
        {
            Notice = TEXT("QRF element lost! QRF unavailable for 35s!");
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_QRF_LOST"));
            QRFMission.Phase = ERiverfrontQRFPhase::Inactive;
            QRFMission.CooldownUntil = Now + 35.0;
        }
        else
        {
            // Keep RallyCenter updated on the threatened US squad or any squad with unrecovered casualties
            ARiverfrontUnit* ReliefSquad = QRFMission.TargetSquad.Get();
            if (!ReliefSquad || (!ReliefSquad->IsAlive() && !ReliefSquad->HasUnrecoveredCasualties()))
            {
                ReliefSquad = nullptr;
                for (ARiverfrontUnit* U : Units)
                {
                    if (U && U->GetSide() == ERiverfrontSide::Allied && U->IsInfantry() && U->HasUnrecoveredCasualties())
                    {
                        ReliefSquad = U;
                        break;
                    }
                }
                QRFMission.TargetSquad = ReliefSquad;
            }
            if (ReliefSquad)
            {
                QRFMission.RallyCenter = ReliefSquad->IsInCasualtyPerimeter()
                    ? ReliefSquad->GetCasualtyPerimeterCenter() : ReliefSquad->GetGroundPosition();
            }

            if (QRFMission.Phase == ERiverfrontQRFPhase::Ingress)
            {
                bool bAnyArrived = false;
                for (int32 idx = 0; idx < QRFMission.Vehicles.Num(); ++idx)
                {
                    ARiverfrontUnit* Veh = QRFMission.Vehicles[idx].Get();
                    if (!Veh) continue;
                    const double Dist = FVector2D::Distance(Veh->GetGroundPosition(), QRFMission.RallyCenter);
                    if (Dist <= 18.0)
                    {
                        bAnyArrived = true;
                    }
                    else if (!Veh->IsMoving())
                    {
                        const FVector2D Dir = (Veh->GetGroundPosition() - QRFMission.RallyCenter).GetSafeNormal();
                        const FVector2D Lat(-Dir.Y, Dir.X);
                        const FVector2D Dest = QRFMission.RallyCenter + (Dir.IsNearlyZero() ? FVector2D(-1.0, 0.0) : Dir) * 8.5 + Lat * (idx == 0 ? -4.5 : 5.5);
                        Veh->OrderMove(Environment->CanMoveTo(Dest, 1.35f) ? Dest : QRFMission.RallyCenter);
                    }
                }
                if (bAnyArrived)
                {
                    QRFMission.Phase = ERiverfrontQRFPhase::EngageRelieve;
                    QRFMission.OnStationUntil = Now + 34.0;
                    QRFMission.NextRepositionAt = Now + 6.5;
                    QRFMission.AreaClearSince = -100.0;
                    Notice = TEXT("QRF ON STATION — establishing mobile overwatch & casualty relief!");
                    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_QRF_ON_STATION count=%d rally=(%.1f,%.1f)"),
                        QRFMission.Vehicles.Num(), QRFMission.RallyCenter.X, QRFMission.RallyCenter.Y);
                }
            }
            else if (QRFMission.Phase == ERiverfrontQRFPhase::EngageRelieve)
            {
                // Find closest threat near RallyCenter
                ARiverfrontUnit* LocalThreat = nullptr;
                double BestThreatD = 55.0;
                for (ARiverfrontUnit* U : Units)
                {
                    if (U && U->IsAlive() && !U->IsEmbarked() && U->GetSide() == ERiverfrontSide::Opfor)
                    {
                        const double D = FVector2D::Distance(U->GetGroundPosition(), QRFMission.RallyCenter);
                        if (D < BestThreatD) { BestThreatD = D; LocalThreat = U; }
                    }
                }

                // Check if any US squad near RallyCenter still needs casualty pickup!
                ARiverfrontUnit* NeedsPickup = nullptr;
                for (ARiverfrontUnit* U : Units)
                {
                    if (U && U->GetSide() == ERiverfrontSide::Allied && U->IsInfantry() && U->HasUnrecoveredCasualties())
                    {
                        const FVector2D P = U->IsInCasualtyPerimeter() ? U->GetCasualtyPerimeterCenter() : U->GetGroundPosition();
                        if (FVector2D::Distance(P, QRFMission.RallyCenter) <= 36.0)
                        {
                            NeedsPickup = U;
                            break;
                        }
                    }
                }

                // Lead QRF vehicle rolls in to extract casualties; other vehicles shift dynamic flanking overwatch!
                if (NeedsPickup && !QRFMission.Vehicles.IsEmpty())
                {
                    ARiverfrontUnit* Lead = QRFMission.Vehicles[0].Get();
                    const FVector2D CasPt = NeedsPickup->IsInCasualtyPerimeter() ? NeedsPickup->GetCasualtyPerimeterCenter() : NeedsPickup->GetGroundPosition();
                    const double D = FVector2D::Distance(Lead->GetGroundPosition(), CasPt);
                    if (D <= 7.5)
                    {
                        const int32 Evac = NeedsPickup->EvacuateCasualties(Now);
                        if (Evac > 0)
                        {
                            Notice = FString::Printf(TEXT("%s extracted %d casualties from %s!"),
                                *Lead->GetCallsign(), Evac, *NeedsPickup->GetCallsign());
                            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_QRF_EVAC_COMPLETE qrf=%s squad=%s evacuated=%d"),
                                *Lead->GetCallsign(), *NeedsPickup->GetCallsign(), Evac);
                        }
                    }
                    else if (!Lead->IsMoving())
                    {
                        const FVector2D Dir = (Lead->GetGroundPosition() - CasPt).GetSafeNormal();
                        const FVector2D StopPt = CasPt + (Dir.IsNearlyZero() ? FVector2D(-1.0, 0.0) : Dir) * 4.5;
                        Lead->OrderMove(Environment->CanMoveTo(StopPt, 1.35f) ? StopPt : CasPt);
                    }
                }

                // Dynamic mobile repositioning every ~7 s so QRF vehicles NEVER park statically!
                if (Now >= QRFMission.NextRepositionAt)
                {
                    QRFMission.NextRepositionAt = Now + 7.5;
                    ++QRFMission.ManeuverIndex;
                    const FBox2D SafeBounds = Bounds.ExpandBy(-5.0);
                    const FVector2D ThreatDir = LocalThreat
                        ? (LocalThreat->GetGroundPosition() - QRFMission.RallyCenter).GetSafeNormal()
                        : FVector2D(1.0, 0.0);
                    const FVector2D Flank(-ThreatDir.Y, ThreatDir.X);
                    for (int32 idx = 0; idx < QRFMission.Vehicles.Num(); ++idx)
                    {
                        if (idx == 0 && NeedsPickup) continue; // Lead is actively picking up casualties
                        ARiverfrontUnit* Veh = QRFMission.Vehicles[idx].Get();
                        if (!Veh) continue;
                        const double SideSign = ((QRFMission.ManeuverIndex + idx) % 2 == 0) ? 1.0 : -1.0;
                        FVector2D WatchPt = QRFMission.RallyCenter - ThreatDir * 7.0 + Flank * (SideSign * (11.0 + idx * 5.0));
                        WatchPt.X = FMath::Clamp(WatchPt.X, SafeBounds.Min.X, SafeBounds.Max.X);
                        WatchPt.Y = FMath::Clamp(WatchPt.Y, SafeBounds.Min.Y, SafeBounds.Max.Y);
                        if (Environment->CanMoveTo(WatchPt, 1.35f))
                        {
                            Veh->OrderMove(WatchPt);
                        }
                    }
                }

                if (!LocalThreat && !NeedsPickup)
                {
                    if (QRFMission.AreaClearSince < 0.0) QRFMission.AreaClearSince = Now;
                }
                else
                {
                    QRFMission.AreaClearSince = -100.0;
                }

                const bool bSectorClear = (QRFMission.AreaClearSince > 0.0 && (Now - QRFMission.AreaClearSince) >= 5.0);
                const bool bTimeUp = (Now >= QRFMission.OnStationUntil && !NeedsPickup);
                if (bSectorClear || bTimeUp)
                {
                    QRFMission.Phase = ERiverfrontQRFPhase::Egress;
                    QRFMission.OnStationUntil = Now + 22.0; // Egress safety timeout
                    for (int32 idx = 0; idx < QRFMission.Vehicles.Num(); ++idx)
                    {
                        if (ARiverfrontUnit* Veh = QRFMission.Vehicles[idx].Get())
                        {
                            const FVector2D ExitPt(Bounds.Min.X + 2.5,
                                FMath::Clamp(QRFMission.EgressPoint.Y + idx * 5.0, Bounds.Min.Y + 6.0, Bounds.Max.Y - 6.0));
                            Veh->OrderMove(ExitPt);
                        }
                    }
                    Notice = TEXT("QRF: Sector stabilized — exfiltrating back off-board!");
                    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_QRF_EGRESS count=%d"), QRFMission.Vehicles.Num());
                }
            }
            else if (QRFMission.Phase == ERiverfrontQRFPhase::Egress)
            {
                for (int32 i = QRFMission.Vehicles.Num() - 1; i >= 0; --i)
                {
                    ARiverfrontUnit* Veh = QRFMission.Vehicles[i].Get();
                    if (!Veh)
                    {
                        QRFMission.Vehicles.RemoveAtSwap(i);
                        continue;
                    }
                    const bool bAtEdge = (Veh->GetGroundPosition().X <= Bounds.Min.X + 7.5)
                        || (FVector2D::Distance(Veh->GetGroundPosition(), QRFMission.EgressPoint) <= 8.0)
                        || (Now >= QRFMission.OnStationUntil);
                    if (bAtEdge)
                    {
                        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_QRF_EXITED_BOARD veh=%s"), *Veh->GetCallsign());
                        DeleteUnit(Veh);
                        QRFMission.Vehicles.RemoveAtSwap(i);
                    }
                    else if (!Veh->IsMoving())
                    {
                        Veh->OrderMove(QRFMission.EgressPoint);
                    }
                }
                if (QRFMission.Vehicles.IsEmpty())
                {
                    QRFMission.Phase = ERiverfrontQRFPhase::Inactive;
                    QRFMission.CooldownUntil = Now + 22.0;
                }
            }
        }
    }
}

void ARiverfrontController::TickCombat()
{
    if (bTacticalPaused)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    ShotEffects.RemoveAll([Now](const FRiverfrontShotEffect& Shot) { return Shot.EndTime() <= Now; });
    ResolveGrenadeImpacts(Now);
    TickMortarRadio(Now);
    TickApacheRadio(Now);
    UpdateCombatPresentation(Now);
    if (Environment)
    {
        Environment->TickBulletPockmarks(Now);
    }

    if (bEncounterEnded)
    {
        return;
    }
    UpdateMortarMission(Now);
    UpdateOffMapArtillery(Now);
    TickAutonomousAlliedSOPs(Now);
    TickDynamicCASAndQRF(Now);
    TickBodyCaptureAndAccountability(Now);
    TickOpforTacticalAI(Now);

    struct FVolley
    {
        ARiverfrontUnit* Attacker;
        ARiverfrontUnit* Target;
        int32 Damage;
        int32 Grenadier;
        ARiverfrontUnit* GrenadeTarget = nullptr;
    };

    TArray<FVolley, TInlineAllocator<9>> Volleys;
    for (ARiverfrontUnit* Unit : Units)
    {
        if (!Unit->IsAlive() || Unit->IsEmbarked() || Unit->IsMortar())
        {
            continue;
        }
        if (Unit->IsAttackMoveActive())
        {
            ARiverfrontUnit* Threat = FindGuardTarget(*Unit);
            if (Threat && (!Unit->GetAttackTarget() || !Unit->GetAttackTarget()->IsAlive()))
            {
                Unit->OrderAttack(*Threat);
            }
            else if (!Threat && !Unit->IsMoving())
            {
                if (FVector2D::Distance(Unit->GetGroundPosition(), Unit->GetAttackMoveDestination()) > 2.5)
                {
                    Unit->OrderAttackMove(Unit->GetAttackMoveDestination());
                }
                else
                {
                    Unit->ClearAttackMove();
                }
            }
        }
        if (Unit->IsInfantry())
        {
            FVector2D NearestEnemyDir = FVector2D::ZeroVector;
            double BestEnemyDistSq = FMath::Square(350.0);
            const FVector2D UnitPos = Unit->GetGroundPosition();
            for (const ARiverfrontUnit* Other : Units)
            {
                if (!Other || !Other->IsAlive() || Other->IsEmbarked() || !Unit->IsOpponent(*Other))
                {
                    continue;
                }
                if (!PersonallySpots(*Unit, *Other)) continue;
                const double DSq = FVector2D::DistSquared(UnitPos, Other->GetGroundPosition());
                if (DSq < BestEnemyDistSq && DSq > 1.0)
                {
                    BestEnemyDistSq = DSq;
                    NearestEnemyDir = Other->GetGroundPosition() - UnitPos;
                }
            }
            Unit->SetCoverThreatHint(NearestEnemyDir);
        }
        // AI-controlled CAS Apache handles all target selection, orbit flight, and 3-weapon firing in TickDynamicCASAndQRF!
        if (Unit->IsApache() && Unit->IsAIControlledAsset())
        {
            continue;
        }

        FVector ReleasePos;
        FVector2D FragTarget;
        int32 ThrowerIndex = INDEX_NONE;
        bool bIsSmoke = false;
        if (Unit->AdvanceHandGrenade(Now, ReleasePos, FragTarget, ThrowerIndex, bIsSmoke))
        {
            if (!IsSandboxMode() && Unit->GetSide() == ERiverfrontSide::Allied)
            {
                bOppositionAlerted = true;
            }
            LaunchHandGrenade(*Unit, ReleasePos, FragTarget, ThrowerIndex, Now, bIsSmoke);
        }

        FVector AT4Muzzle, AT4Venturi, AT4TargetPos;
        int32 AT4ShooterIdx = INDEX_NONE;
        ARiverfrontUnit* AT4TargetUnit = nullptr;
        if (Unit->AdvanceAT4(Now, AT4Muzzle, AT4Venturi, AT4TargetPos, AT4ShooterIdx, AT4TargetUnit))
        {
            if (!IsSandboxMode() && Unit->GetSide() == ERiverfrontSide::Allied)
            {
                bOppositionAlerted = true;
            }
            LaunchAT4(*Unit, AT4Muzzle, AT4Venturi, AT4TargetPos, AT4ShooterIdx, AT4TargetUnit, Now);
        }
        FTransform AT4DropXform;
        FVector AT4DropVel;
        if (Unit->PopAT4TubeDrop(Now, AT4DropXform, AT4DropVel))
        {
            if (ARiverfrontDroppedTube* Dropped = GetWorld()->SpawnActor<ARiverfrontDroppedTube>(
                    AT4DropXform.GetLocation(), AT4DropXform.GetRotation().Rotator()))
            {
                Dropped->Drop(Environment, AT4DropXform, AT4DropVel, FRotator(-62.0, 38.0, 92.0));
            }
        }

        // Allied Infantry Persistent Posture (Defensive / Tactical) & Fire and Maneuver Action Lifecycle
        // Must tick BEFORE suppression early-continue so Bravo keeps advancing while Alpha suppresses!
        if (Unit->IsInfantry() && Unit->GetSide() == ERiverfrontSide::Allied
            && (Unit->GetAttackPosture() != ERiverfrontAttackPosture::Defensive
                || Unit->IsFireAndManeuverActive()
                || Unit->IsFlankSplitActive()))
        {
            ARiverfrontUnit* PostureThreat = Unit->GetEffectiveEngagementTarget();
            if (!PostureThreat || !PostureThreat->IsAlive() || PostureThreat->IsEmbarked() || !PersonallySpots(*Unit, *PostureThreat))
            {
                PostureThreat = nullptr;
                double BestDistSq = FMath::Square(static_cast<double>(Unit->GetCombat().Range));
                const FVector2D MyPos = Unit->GetGroundPosition();
                for (ARiverfrontUnit* Cand : Units)
                {
                    if (!Cand || !Cand->IsAlive() || Cand->IsEmbarked() || !Unit->IsOpponent(*Cand) || Cand->IsAircraft() || !PersonallySpots(*Unit, *Cand))
                    {
                        continue;
                    }
                    const double D2 = FVector2D::DistSquared(MyPos, Cand->GetGroundPosition());
                    if (D2 < BestDistSq)
                    {
                        BestDistSq = D2;
                        PostureThreat = Cand;
                    }
                }
            }
            Unit->UpdateAttackPosture(Now, GetWorld()->GetDeltaSeconds(), PostureThreat);
        }

        if (Unit->IsInfantry() && !Unit->IsOpforInfantry() && !Unit->IsSuppressingFire(Now))
        {
            const bool bScreenMove = Unit->IsMoving() && Unit->IsSuppressed(Now)
                && (Unit->IsPinned(Now) || Unit->GetAttackPosture() != ERiverfrontAttackPosture::Aggressive)
                && Unit->CanThrowSmokeGrenadeNow(Now);
            if (bScreenMove || (!Unit->IsMoving() && (bSandboxAIEnabled || Unit->IsSuppressed(Now))
                && !Unit->GetAttackTarget() && !FindGuardTarget(*Unit)))
            {
                ReactToReports(*Unit, Now);
            }
        }
        // Suppressive rounds resolve individually when their traced impacts arrive.
        FVector2D SupGround = FVector2D::ZeroVector;
        ARiverfrontUnit* SupTarget = nullptr;
        if (Unit->AdvanceSuppressiveFire(Now, SupGround, SupTarget))
        {
            if (!IsSandboxMode() && Unit->GetSide() == ERiverfrontSide::Allied)
            {
                bOppositionAlerted = true;
            }
            if (Unit->GetSuppressPattern().ReportAt < 0 && !Environment->HasClearShot(Unit->GetGroundPosition(), SupGround)) continue;
            if (Units.ContainsByPredicate([&](const ARiverfrontUnit* Other)
            {
                return Other && Other != Unit && Other->IsAlive() && !Other->IsEmbarked() && !Unit->IsOpponent(*Other)
                    && FVector2D::Distance(Other->GetGroundPosition(), SupGround) <= RiverfrontSuppressRadius + 2;
            }))
            {
                Unit->CancelSuppressiveFire();
                continue;
            }
            if (Unit->IsPinned(Now) || FMath::FRand() < 0.65f * Unit->GetSuppressionPressure()) continue;
            if (Environment->IsVisibilityQA())
            {
                const auto& Pattern = Unit->GetSuppressPattern();
                UE_LOG(LogTemp, Display, TEXT("VisibilityQA area squad=%s age=%.2f radius=%.1f depth=%.2f center=%s"),
                    *Unit->GetCallsign(), Now - Pattern.ReportAt, Pattern.Radius(Now), Pattern.Depth, *SupGround.ToString());
            }
            if (Unit->IsAutomaticReportFire()) ScheduleInfantryVolley(*Unit, nullptr, Now);
            else PlaySuppressiveVolley(*Unit, SupGround, SupTarget, Now);
            continue;
        }
        // Fire and Maneuver opening heavy-fire burst: Bravo delivers immediate high-damage flanking volleys!
        ARiverfrontUnit* BurstTarget = nullptr;
        if (Unit->AdvanceFlankBurst(Now, BurstTarget) && BurstTarget && IsTargetVisibleToUnit(*Unit, *BurstTarget, Now))
        {
            const int32 BurstShooters = PlaySuppressiveVolley(*Unit, BurstTarget->GetGroundPosition(), BurstTarget, Now, true);
            const int32 ActiveBravo = FMath::Max(1, BurstShooters);
            const FVector2D BravoPos = Unit->GetEffectiveTeamAnchor(ERiverfrontTeam::Bravo);
            ERiverfrontCoverType FlankCovType = ERiverfrontCoverType::JerseyWall;
            float FlankCovSmall = 1.0f, FlankCovBlast = 1.0f;
            const bool bCovFromFlank = Environment && Environment->EvaluateCover(BurstTarget->GetGroundPosition(), BravoPos, FlankCovType, FlankCovSmall, FlankCovBlast);
            const float EffectiveFlankMult = bCovFromFlank ? FlankCovSmall : 1.0f;
            const float ShooterScale = FMath::Clamp(static_cast<float>(ActiveBravo) / 4.0f, 0.55f, 1.35f);
            const int32 BurstDmg = FMath::Max(2, FMath::RoundToInt(Unit->GetCombat().Damage * 1.45f * EffectiveFlankMult * ShooterScale * 0.65f));
            BurstTarget->AddSuppressionPressure(Now, 0.22f, 2.8);
            ApplyCombatDamage(*BurstTarget, Unit, BurstDmg, false);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FLANK_BURST_VOLLEY attacker=%s target=%s shooters=%d dmg=%d flank_cov=%.2f"),
                *Unit->GetCallsign(), *BurstTarget->GetCallsign(), BurstShooters, BurstDmg, EffectiveFlankMult);
        }
        if (Unit->IsDiggingFoxhole())
        {
            continue;
        }
        FVector2D BoundSmokeTarget, BoundSuppressTarget;
        if (Unit->ConsumeBuildingBoundSupport(BoundSmokeTarget, BoundSuppressTarget))
        {
            FString UnusedReason;
            if (Unit->CanThrowSmokeGrenadeNow(Now))
            {
                Unit->OrderThrowSmokeGrenade(BoundSmokeTarget, Now, UnusedReason);
            }
            if (Unit->CanSuppressiveFireNow(Now))
            {
                Unit->OrderSuppressiveFire(BoundSuppressTarget, nullptr, Now, UnusedReason);
            }
        }
        if (Unit->IsSuppressingFire(Now) || Unit->IsSuppressReloading(Now))
        {
            continue;
        }

        // Proximity auto-CASEVAC / QRF extraction: if a player flies an idle Black Hawk or drives a Humvee/Armor right
        // next to a US squad with unrecovered casualties, automatically land/extract them without requiring an extra hotkey!
        if (Unit->GetSide() == ERiverfrontSide::Allied)
        {
            if (Unit->IsBlackHawk() && !Unit->IsMoving() && !Unit->IsOnCasevacMission() && !Unit->GetEmbarkedSquad())
            {
                for (ARiverfrontUnit* Sq : Units)
                {
                    if (Sq && Sq->GetSide() == ERiverfrontSide::Allied && Sq->IsInfantry() && Sq->HasUnrecoveredCasualties())
                    {
                        const FVector2D Perim = Sq->IsInCasualtyPerimeter() ? Sq->GetCasualtyPerimeterCenter() : Sq->GetGroundPosition();
                        if (FVector2D::Distance(Unit->GetGroundPosition(), Perim) <= 9.5)
                        {
                            Unit->OrderCasevac(*Sq);
                            break;
                        }
                    }
                }
            }
            else if (Unit->IsHumvee() || (Unit->IsVehicle() && !Unit->IsAircraft() && !Unit->IsTechnical()))
            {
                for (ARiverfrontUnit* Sq : Units)
                {
                    if (Sq && Sq->GetSide() == ERiverfrontSide::Allied && Sq->IsInfantry() && Sq->HasUnrecoveredCasualties())
                    {
                        const FVector2D Perim = Sq->IsInCasualtyPerimeter() ? Sq->GetCasualtyPerimeterCenter() : Sq->GetGroundPosition();
                        if (FVector2D::Distance(Unit->GetGroundPosition(), Perim) <= 7.5)
                        {
                            const int32 Evac = Sq->EvacuateCasualties(Now);
                            if (Evac > 0)
                            {
                                Notice = FString::Printf(TEXT("%s evacuated %d casualties from %s!"),
                                    *Unit->GetCallsign(), Evac, *Sq->GetCallsign());
                            }
                        }
                    }
                }
            }
        }

        // Continuous 0 ms GPU danger-close pullback inside unit doctrine constraints (Snipers, HQ, Break-Contact)!
        if (Unit->GetSide() == ERiverfrontSide::Allied && Unit->IsInfantry() && !Unit->IsMortar()
            && Unit->GetTacticalConstraints().PullbackThreatM > 1.0
            && (!IsSandboxMode() || bSandboxAIEnabled || bOppositionAlerted))
        {
            const double PullLimitM = Unit->GetTacticalConstraints().PullbackThreatM;
            const ARiverfrontUnit* DangerThreat = nullptr;
            double BestDangerDist = PullLimitM;
            for (const ARiverfrontUnit* Cand : Units)
            {
                if (!Cand || !Cand->IsAlive() || Cand->IsEmbarked() || !Unit->IsOpponent(*Cand) || Cand->IsAircraft()) continue;
                bool bKnown = IsUnitSpottedForPlayer(*Cand);
                if (!bKnown)
                {
                    if (const FRiverfrontIntelContact* Intel = EnemyIntel.Find(Cand))
                    {
                        bKnown = Intel->IsFresh(Now) && (Now - Intel->LastSeenAt) <= 10.0;
                    }
                }
                if (!bKnown) continue;
                const double D = FVector2D::Distance(Unit->GetGroundPosition(), Cand->GetGroundPosition());
                if (D <= BestDangerDist)
                {
                    BestDangerDist = D;
                    DangerThreat = Cand;
                }
            }
            FVector2D PullDest = FVector2D::ZeroVector;
            if (DangerThreat && Unit->AutoPullbackFromThreat(*DangerThreat, Now, PullDest) && Environment)
            {
                SendUnitFieldReport(Now, *Unit, TEXT("auto_pullback"),
                    FString::Printf(TEXT("Displacing away from danger-close %s"), *DangerThreat->GetCallsign()),
                    RiverfrontGrid::WorldToGrid4(PullDest, Environment->GetPlayableBounds()),
                    FMath::RoundToInt(BestDangerDist));
            }
        }

        if (ARiverfrontUnit* Explicit = Unit->GetAttackTarget(); Explicit && !PersonallySpots(*Unit, *Explicit))
        {
            Unit->ForgetUnseenTarget(Explicit, false);
        }
        Unit->AdvanceAttack(Now);
        ARiverfrontUnit* Target = Unit->GetAttackTarget();
        if (!Target)
        {
            if (IsSandboxMode())
            {
                if (bSandboxAIEnabled || Unit->IsSuppressed(Now) || Unit->IsBounding() || Unit->IsStackedOnBuildingWall()
                    || (Unit->IsVehicle() && !Unit->IsAircraft() && (Now - Unit->GetLastDamagedAt() <= 10.0)))
                {
                    Target = FindGuardTarget(*Unit);
                }
            }
            else if (Unit->GetSide() == ERiverfrontSide::Allied || bOppositionAlerted)
            {
                // Self-sufficient US squads ALWAYS engage visible/charging enemies automatically on Riverfront & AfghanVillage!
                Target = FindGuardTarget(*Unit);
            }
            if (Target && Target != Unit->GetAutoEngagementTarget())
            {
                const double HoldSec = Unit->IsHumvee() ? FMath::FRandRange(6.5f, 11.5f) : FMath::FRandRange(4.0f, 7.0f);
                Unit->SetAutoEngagementTarget(Target, Now + HoldSec);
            }
        }
        if (!Target || !PersonallySpots(*Unit, *Target))
        {
            // Prevent Mk 19 Humvee from freezing silently inside <40m minimum arming dead-zone or behind a LOS-blocking tree/wall
            if (Unit->IsHumvee() && !Unit->IsMoving()
                && (!IsSandboxMode() || bSandboxAIEnabled || (Now - Unit->GetLastDamagedAt() <= 10.0)))
            {
                const ARiverfrontUnit* StandoffThreat = nullptr;
                double BestThreatDist = 220.0;
                const bool bInTaskForce = (FindTaskForceForUnit(*Unit) != nullptr);
                for (const ARiverfrontUnit* Cand : Units)
                {
                    if (!Cand || !Cand->IsAlive() || Cand->IsEmbarked() || !Unit->IsOpponent(*Cand) || Cand->IsAircraft()) continue;
                    const double D = FVector2D::Distance(Unit->GetGroundPosition(), Cand->GetGroundPosition());
                    const bool bTooClose = PersonallySpots(*Unit, *Cand) && !Riverfront40mmInRange(Unit->GetGroundPosition(), Cand->GetGroundPosition());
                    const bool bTaskForceSpottedBlocked = bInTaskForce && IsUnitSpottedForPlayer(*Cand) && D <= 220.0
                        && !Unit->CanDirectFire(*Cand);
                    if ((bTooClose || bTaskForceSpottedBlocked) && D < BestThreatDist)
                    {
                        BestThreatDist = D;
                        StandoffThreat = Cand;
                    }
                }
                if (StandoffThreat)
                {
                    Unit->RepositionHumveeToStandoff(*StandoffThreat, Now);
                }
            }
            // Local firing-angle autonomy around ordered position: if a settled US Sniper Team or Rifle Squad in
            // Tactical/Aggressive posture is LOS-blocked from engaging nearby known hostiles, micro-shift 7-38m around its
            // ordered anchor into a clear prone/covered firing lane and immediately engage!
            else if (Unit->GetSide() == ERiverfrontSide::Allied && Unit->IsInfantry()
                && !Unit->IsMortar() && !Unit->IsTaskForceCommander()
                && !Unit->IsMoving() && !Unit->IsBounding() && !Unit->IsPinned(Now)
                && (Unit->GetAttackPosture() == ERiverfrontAttackPosture::Tactical || Unit->GetAttackPosture() == ERiverfrontAttackPosture::Aggressive)
                && (!IsSandboxMode() || bSandboxAIEnabled || bOppositionAlerted))
            {
                const double MaxCheckM = Unit->IsSniperTeam() ? 430.0 : 210.0;
                const ARiverfrontUnit* BlockedThreat = nullptr;
                double BestDist = MaxCheckM;
                for (const ARiverfrontUnit* Cand : Units)
                {
                    if (!Cand || !Cand->IsAlive() || Cand->IsEmbarked() || !Unit->IsOpponent(*Cand) || Cand->IsAircraft()) continue;
                    bool bKnown = IsUnitSpottedForPlayer(*Cand);
                    if (!bKnown)
                    {
                        if (const FRiverfrontIntelContact* Intel = EnemyIntel.Find(Cand))
                        {
                            bKnown = Intel->IsFresh(Now) && (Now - Intel->LastSeenAt) <= 12.0;
                        }
                    }
                    if (!bKnown) continue;
                    const double D = FVector2D::Distance(Unit->GetGroundPosition(), Cand->GetGroundPosition());
                    if (D <= BestDist && !Unit->CanDirectFire(*Cand))
                    {
                        BestDist = D;
                        BlockedThreat = Cand;
                    }
                }
                if (BlockedThreat)
                {
                    Unit->RepositionToLocalFiringAngle(*BlockedThreat, Now);
                }
            }
            continue;
        }

        // Smart AI frag throw: OPFOR squads aggressively lob RGD-5 frags at close range (12-40 m tactical / 6-20 units)
        // against any nearby US infantry, and also flush covered US squads out to 30 m
        if (!bCaptureFrag && !bCaptureSmoke && Unit->GetSide() == ERiverfrontSide::Opfor && Unit->IsInfantry()
            && Target->IsInfantry() && Target->IsAlive()
            && !Unit->IsAnySoldierInMelee() && !Target->IsAnySoldierInMelee()
            && !Unit->IsMoving() && !Unit->IsBounding() && !Unit->IsRenderingAid()
            && Unit->CanThrowHandGrenadeNow(Now) && Now >= Unit->GetNextAIFragCheckAt())
        {
            const double Dist = FVector2D::Distance(Unit->GetGroundPosition(), Target->GetGroundPosition());
            const bool bCloseRange = (Dist >= 6.0 && Dist <= 20.0);
            const bool bCoveredMidRange = (Dist > 20.0 && Dist <= 30.0
                && Environment && Environment->IsInDirectionalCover(Target->GetGroundPosition(), Unit->GetGroundPosition()));
            Unit->SetNextAIFragCheckAt(Now + (bCloseRange ? FMath::FRandRange(1.8f, 3.2f) : FMath::FRandRange(3.2f, 5.4f)));
            if (bCloseRange || bCoveredMidRange)
            {
                bool bFriendlyDangerClose = false;
                for (const ARiverfrontUnit* Other : Units)
                {
                    if (Other && Other->IsAlive() && !Other->IsEmbarked() && Other->GetSide() == Unit->GetSide()
                        && FVector2D::Distance(Other->GetGroundPosition(), Target->GetGroundPosition()) <= RiverfrontHandGrenadeBlastRadius + 1.5)
                    {
                        bFriendlyDangerClose = true;
                        break;
                    }
                }
                const float ThrowChance = bCloseRange ? 0.72f : 0.38f;
                if (!bFriendlyDangerClose && FMath::FRand() < ThrowChance)
                {
                    FString UnusedReason;
                    Unit->OrderThrowHandGrenade(Target->GetGroundPosition(), Now, UnusedReason);
                }
            }
        }

        // Even manually-spawned Sandbox Apaches obey realistic nose-angle firing cones for Hellfire (<= 10 deg) & Hydra (<= 5.5 deg medium range)!
        if (!bCaptureSupportUnits && Unit->IsApache() && Target && Target->IsAlive())
        {
            double MinFriend = 1e9;
            for (const ARiverfrontUnit* Other : Units)
            {
                if (Other && Other->IsAlive() && !Other->IsEmbarked() && Other->GetSide() == Unit->GetSide() && !Other->IsAircraft())
                {
                    MinFriend = FMath::Min(MinFriend, FVector2D::Distance(Other->GetGroundPosition(), Target->GetGroundPosition()));
                }
            }
            const double NoseDeg = Unit->GetTargetAngleOffNoseDeg(Target->GetGroundPosition());
            const double Dist = FVector2D::Distance(Unit->GetGroundPosition(), Target->GetGroundPosition());
            const bool bHard = Target->IsVehicle() || Target->IsTechnical() || Target->IsDShK();
            if (bHard && NoseDeg <= 10.0 && Dist >= 18.0 && Dist <= 100.0 && Unit->CanFireApacheHellfire(Now) && MinFriend >= 8.5)
            {
                LaunchApacheHellfire(*Unit, *Target, Now);
                continue;
            }
            if (NoseDeg <= 5.5 && Dist >= 18.0 && Dist <= 66.0 && Unit->CanFireApacheHydra(Now) && MinFriend >= 10.0
                && ((Target->IsInfantry() && Target->GetLivingSoldierCount() >= 2) || (bHard && Unit->GetApacheHellfireAmmo() == 0)))
            {
                LaunchApacheHydraSalvo(*Unit, *Target, Target->GetGroundPosition(), Now);
                continue;
            }
            if (!Unit->CanFireApacheChainGun(Now))
            {
                continue;
            }
        }

        // Deconflict friendly MK 19 Humvees so multiple vehicles don't open fire on the same tick or pile onto one target
        if (Unit->IsHumvee() && Unit->IsVolleyReady(Now) && ShouldDefer40mmLaunch(*Unit, *Target, Now, true))
        {
            Unit->DeferVolleyCooldown(Now, FMath::FRandRange(1.6f, 3.6f));
            continue;
        }

        // Aim-before-fire gate: raise rifles out of low-ready (and settle snipers prone / on cover bipod) before pulling the trigger!
        if (Unit->IsInfantry() && Unit->IsVolleyReady(Now) && Unit->CanDirectFire(*Target) && !Unit->HasAnySoldierWeaponRaised(Now))
        {
            const FVector2D AimPt = Target->GetGroundPosition();
            Unit->RequestSquadAim(Now + 1.8, &AimPt);
            continue;
        }

        const int32 Damage = Unit->FireAt(*Target, Now);
        if (Unit->IsHumvee() && Damage > 0)
        {
            // Intra-tick claim so later Humvees / M203 squads in this same tick see this target as already engaged
            RecordSide40mmLaunch(Unit->GetSide(), *Target, Now, true);
        }

        int32 Grenadier = INDEX_NONE;
        ARiverfrontUnit* GrenadeTarget = nullptr;
        if (!Unit->IsVehicle() && (!Unit->IsMoving() || Unit->IsBounding()) && (Damage > 0 || Unit->CanDirectFire(*Target)))
        {
            if (Unit->GetSide() == ERiverfrontSide::Allied)
            {
                if (Unit->HasReadyGrenadier(Now, Target))
                {
                    ARiverfrontUnit* M203Target = Select40mmTargetForUnit(*Unit, Target, Now);
                    if (M203Target && !M203Target->IsWiped() && Riverfront40mmInRange(Unit->GetGroundPosition(), M203Target->GetGroundPosition())
                        && (!M203Target->IsInfantry() || !M203Target->IsAnySoldierInMelee())
                        && FVector2D::Distance(Unit->GetGroundPosition(), M203Target->GetGroundPosition()) * RiverfrontTacticalMetresPerUnit <= 350.0)
                    {
                        if (ShouldDefer40mmLaunch(*Unit, *M203Target, Now, false))
                        {
                            Unit->DeferM203Launch(Now, FMath::FRandRange(2.2f, 5.4f));
                        }
                        else
                        {
                            Grenadier = Unit->TakeReadyGrenadier(Now, M203Target, M203Target != Target);
                            if (Grenadier != INDEX_NONE)
                            {
                                GrenadeTarget = M203Target;
                                RecordSide40mmLaunch(Unit->GetSide(), *M203Target, Now, false);
                            }
                        }
                    }
                }
            }
            else
            {
                Grenadier = Unit->TakeReadyGrenadier(Now, Target);
                GrenadeTarget = Target;
            }
        }
        if (Damage > 0 || Grenadier != INDEX_NONE)
        {
            Volleys.Add({Unit, Target, Damage, Grenadier, GrenadeTarget});
        }
    }

    // Resolve both sides' pending volleys after target selection.
    for (const FVolley& Volley : Volleys)
    {
        const bool bAllied = Volley.Attacker->GetSide() == ERiverfrontSide::Allied;
        if (!IsSandboxMode())
        {
            bOppositionAlerted |= bAllied;
        }
        if (Volley.Grenadier != INDEX_NONE)
        {
            ARiverfrontUnit* GTarget = Volley.GrenadeTarget ? Volley.GrenadeTarget : Volley.Target;
            LaunchGrenade(*Volley.Attacker, *GTarget, Volley.Grenadier, Now);
        }
        if (Volley.Damage > 0)
        {
            if (Volley.Attacker->IsHumvee())
            {
                LaunchGrenade(*Volley.Attacker, *Volley.Target, 0, Now, Volley.Damage);
                const float Roll = FMath::FRand();
                const int32 BurstRounds = (Roll < 0.25f) ? 2 : ((Roll < 0.75f) ? 3 : 4);
                double Cursor = 0.0;
                for (int32 RoundIdx = 1; RoundIdx < BurstRounds; ++RoundIdx)
                {
                    Cursor += FMath::FRandRange(0.26f, 0.39f);
                    PendingShots.Add({Volley.Attacker, Volley.Target, Now + Cursor, Volley.Attacker->GetOrderRevision(), 0});
                }
                continue;
            }
            PlayVolleyEffects(*Volley.Attacker, *Volley.Target, Now);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_VOLLEY side=%s attacker=%s target=%s damage=%d"),
                bAllied ? TEXT("ALLIED") : TEXT("OPFOR"), *Volley.Attacker->GetCallsign(),
                *Volley.Target->GetCallsign(), Volley.Damage);
            const bool bHeavyCannon = Volley.Attacker->IsVehicle() && !Volley.Attacker->IsHumvee()
                && !Volley.Attacker->IsTechnical() && !Volley.Attacker->IsBlackHawk();
            const ERiverfrontDamageClass VolleyClass = bHeavyCannon
                ? ERiverfrontDamageClass::HeavyAntiArmor
                : ERiverfrontDamageClass::SmallArms;
            ApplyCombatDamage(*Volley.Target, Volley.Attacker, Volley.Damage, bHeavyCannon, VolleyClass);
            if (Volley.Attacker->IsBounding() && Volley.Target->IsInfantry())
            {
                Volley.Target->ApplySuppression(Now, 1.8);
            }
        }
    }

    TickMeleeCombat(Now);

    if (!IsSandboxMode() && (GetActiveCount(ERiverfrontSide::Allied) == 0 || GetActiveCount(ERiverfrontSide::Opfor) == 0))
    {
        bEncounterEnded = true;
        CancelMortarMission();
        PendingShots.Reset();
        PendingBulletImpacts.Reset();
        ActiveMeleeDuels.Reset();
        MeleeCinematicBlend = 0.0f;
        if (UWorld* W = GetWorld())
        {
            UGameplayStatics::SetGlobalTimeDilation(W, 1.0f);
        }
        SpeakingSquad.Reset();
        for (ARiverfrontUnit* Unit : Units)
        {
            Unit->StopOrders();
        }
    }
}

void ARiverfrontController::EmitMeleeBark(const FVector& WorldPosCm, const FString& Text, FLinearColor Color, double Now, double Duration)
{
    FRiverfrontMeleeBark Bark;
    Bark.WorldPos = WorldPosCm;
    Bark.Text = Text;
    Bark.Color = Color;
    Bark.CreatedAt = Now;
    Bark.ExpiresAt = Now + Duration;
    MeleeBarks.Add(Bark);
    if (MeleeBarks.Num() > 24)
    {
        MeleeBarks.RemoveAt(0);
    }
}

void ARiverfrontController::TickMeleeCombat(double Now)
{
    // Prune expired CQC barks
    for (int32 i = MeleeBarks.Num() - 1; i >= 0; --i)
    {
        if (Now >= MeleeBarks[i].ExpiresAt)
        {
            MeleeBarks.RemoveAtSwap(i);
        }
    }

    auto PickBark = [](ERiverfrontSide Side, int32 Category) -> FString
    {
        if (Side == ERiverfrontSide::Allied)
        {
            static const TCHAR* Clash[] = {
                TEXT("HAND TO HAND! FUCK HIM UP!"),
                TEXT("GET SOME, MOTHERFUCKER!"),
                TEXT("FIX BAYONETS! KILL HIM!"),
                TEXT("DROP HIM! WATCH THE KNIFE!"),
                TEXT("COME HERE, YOU BASTARD!")
            };
            static const TCHAR* Brawl[] = {
                TEXT("GET OFF ME, MOTHERFUCKER!"),
                TEXT("FUCK YOU! EAT THIS!"),
                TEXT("AAGH! SON OF A BITCH!"),
                TEXT("DIE, YOU FUCKER!"),
                TEXT("BREAK HIS FUCKING JAW!")
            };
            static const TCHAR* Rescue[] = {
                TEXT("GET OFF HIM, MOTHERFUCKER!"),
                TEXT("HANG ON! I GOT THIS FUCKER!"),
                TEXT("HOLD HIM! DRAWING SIDEARM!"),
                TEXT("DON'T MOVE, BROTHER!")
            };
            static const TCHAR* Scream[] = {
                TEXT("AAAARGH! FUCK!"),
                TEXT("HE'S DOWN! CLEAR!"),
                TEXT("FUCK YEAH! STAY DEAD!"),
                TEXT("SHIT! CHECK YOUR SIX!")
            };
            const TCHAR** Arr = (Category == 0) ? Clash : ((Category == 1) ? Brawl : ((Category == 2) ? Rescue : Scream));
            const int32 Count = (Category == 0 || Category == 1) ? 5 : 4;
            return Arr[FMath::RandHelper(Count)];
        }
        else
        {
            static const TCHAR* Clash[] = {
                TEXT("ALLAHU AKBAR!"),
                TEXT("KILL THE INFIDEL!"),
                TEXT("CUT HIS THROAT!"),
                TEXT("TAKE HIM DOWN!")
            };
            static const TCHAR* Brawl[] = {
                TEXT("DIE, AMERICAN DOG!"),
                TEXT("AAARGH! KILL HIM!"),
                TEXT("GRAB HIS RIFLE!"),
                TEXT("STAB HIM! STAB HIM!")
            };
            static const TCHAR* Rescue[] = {
                TEXT("BROTHER! I AM HERE!"),
                TEXT("KILL HIM FROM BEHIND!"),
                TEXT("OFF HIM, DOG!")
            };
            static const TCHAR* Scream[] = {
                TEXT("AAAAAGH!!"),
                TEXT("AARGH!!"),
                TEXT("HE IS DEAD! PUSH!")
            };
            const TCHAR** Arr = (Category == 0) ? Clash : ((Category == 1) ? Brawl : ((Category == 2) ? Rescue : Scream));
            const int32 Count = (Category == 0 || Category == 1) ? 4 : 3;
            return Arr[FMath::RandHelper(Count)];
        }
    };

    const FLinearColor USColor(0.62f, 0.92f, 1.0f, 1.0f);
    const FLinearColor OpforColor(1.0f, 0.48f, 0.36f, 1.0f);
    const FLinearColor RescueColor(1.0f, 0.88f, 0.32f, 1.0f);
    const FLinearColor ScreamColor(1.0f, 0.28f, 0.24f, 1.0f);

    // Serialize all CQC vocal dialogue & bursts using real-time (or fixed-timestep capture) clock so voices NEVER overlap!
    const double VoiceClock = IsCQCShowcaseCapture() ? CaptureTime : FPlatformTime::Seconds();
    auto TryPlayMeleeDialogue = [&](TArray<TObjectPtr<USoundBase>>& Bank, int32& LastIdx, const FVector& PosCm, float Vol, double GapSec = 0.35) -> bool
    {
        if (Bank.IsEmpty() || VoiceClock < MeleeVoiceBusyUntil)
        {
            return false;
        }
        if (USoundBase* Played = PlaySpatialTake(Bank, LastIdx, PosCm, Vol, LocalVoiceAttenuation))
        {
            MeleeVoiceBusyUntil = VoiceClock + FMath::Max(0.85, static_cast<double>(Played->GetDuration())) + GapSec;
            LastMeleeVoiceAt = VoiceClock;
            return true;
        }
        return false;
    };

    // 1) Advance active melee duels, trigger 2v1 ground rescues, and resolve kills
    for (int32 i = ActiveMeleeDuels.Num() - 1; i >= 0; --i)
    {
        FRiverfrontMeleeDuel& Duel = ActiveMeleeDuels[i];
        ARiverfrontUnit* UA = Duel.UnitA.Get();
        ARiverfrontUnit* UB = Duel.UnitB.Get();
        ARiverfrontUnit* UR = Duel.RescuerUnit.Get();

        const bool bAValid = UA && UA->IsAlive() && !UA->IsSoldierDown(Duel.SoldierA) && UA->IsSoldierInMelee(Duel.SoldierA);
        const bool bBValid = UB && UB->IsAlive() && !UB->IsSoldierDown(Duel.SoldierB) && UB->IsSoldierInMelee(Duel.SoldierB);
        const bool bRescueFollowThrough = Duel.bAttackerKilledByRescue && UR && UR->IsAlive() && !UR->IsSoldierDown(Duel.RescuerSoldier);
        const bool bAOwnedStart = !Duel.bAttackerKilledByRescue || (Duel.bAWins && !Duel.bVictimReleased);
        const bool bBOwnedStart = !Duel.bAttackerKilledByRescue || (!Duel.bAWins && !Duel.bVictimReleased);
        if (!bRescueFollowThrough && (!bAValid || !bBValid))
        {
            if (bAOwnedStart && UA && UA->IsSoldierInMelee(Duel.SoldierA)) UA->EndSoldierMelee(Duel.SoldierA, false, FVector2D::ZeroVector, Now);
            if (bBOwnedStart && UB && UB->IsSoldierInMelee(Duel.SoldierB)) UB->EndSoldierMelee(Duel.SoldierB, false, FVector2D::ZeroVector, Now);
            if (UR && Duel.RescuerSoldier != INDEX_NONE && UR->IsSoldierInMelee(Duel.RescuerSoldier)) UR->EndSoldierMelee(Duel.RescuerSoldier, false, FVector2D::ZeroVector, Now);
            ActiveMeleeDuels.RemoveAtSwap(i);
            continue;
        }

        const double Z = Environment ? Environment->SurfaceZ(Duel.CenterPos) : 0.0;
        const FVector CenterCm(Duel.CenterPos.X * 100.0, Duel.CenterPos.Y * 100.0, (Z + 1.85) * 100.0);

        // Live body-to-body contact check: fighters NEVER swing or grapple until physically face-to-face (<= 1.15 m)!
        // If blocked by a barrier for > 1.0 s without closing, abort the duel cleanly so nobody fights a ghost!
        const FVector2D LivePosA = UA ? UA->GetSoldierWorldPos2D(Duel.SoldierA) : Duel.CenterPos;
        const FVector2D LivePosB = UB ? UB->GetSoldierWorldPos2D(Duel.SoldierB) : Duel.CenterPos;
        const double LiveSep = FVector2D::Distance(LivePosA, LivePosB);
        const bool bInContact = bRescueFollowThrough || (LiveSep <= 1.15);
        if (bAOwnedStart && UA && !UA->IsSoldierDown(Duel.SoldierA)) UA->SetSoldierMeleeContact(Duel.SoldierA, bInContact);
        if (bBOwnedStart && UB && !UB->IsSoldierDown(Duel.SoldierB)) UB->SetSoldierMeleeContact(Duel.SoldierB, bInContact);
        if (!bInContact && (Now - Duel.StartAt) > 1.05)
        {
            if (bAOwnedStart && UA && UA->IsSoldierInMelee(Duel.SoldierA)) UA->EndSoldierMelee(Duel.SoldierA, false, FVector2D::ZeroVector, Now);
            if (bBOwnedStart && UB && UB->IsSoldierInMelee(Duel.SoldierB)) UB->EndSoldierMelee(Duel.SoldierB, false, FVector2D::ZeroVector, Now);
            if (UR && Duel.RescuerSoldier != INDEX_NONE && UR->IsSoldierInMelee(Duel.RescuerSoldier)) UR->EndSoldierMelee(Duel.RescuerSoldier, false, FVector2D::ZeroVector, Now);
            ActiveMeleeDuels.RemoveAtSwap(i);
            continue;
        }
        if (bInContact && !bRescueFollowThrough)
        {
            Duel.CenterPos = (LivePosA + LivePosB) * 0.5;
        }

        // Mid-fight brutal yell / swearing bark & occasional raw combat exertion grunts
        const double Progress = (Now - Duel.StartAt) / FMath::Max(0.1, Duel.EndAt - Duel.StartAt);
        if (!bRescueFollowThrough && !Duel.bMidBarkPlayed && Progress >= 0.42)
        {
            Duel.bMidBarkPlayed = true;
            const bool bBottomSpeaks = (Duel.Style == ERiverfrontMeleeStyle::GroundGrapple);
            ARiverfrontUnit* Speaker = bBottomSpeaks ? (Duel.bAOnBottom ? UA : UB) : (FMath::RandBool() ? UA : UB);
            EmitMeleeBark(CenterCm + FVector(0.0, 0.0, 20.0),
                PickBark(Speaker->GetSide(), 1),
                Speaker->GetSide() == ERiverfrontSide::Allied ? USColor : OpforColor, Now, 1.9);
            if (!MeleeGruntSounds.IsEmpty() && (VoiceClock - LastMeleeGruntAt) >= 4.2 && FMath::FRand() < 0.35f)
            {
                if (TryPlayMeleeDialogue(MeleeGruntSounds, LastMeleeGruntSound, CenterCm, 0.96f, 0.30))
                {
                    LastMeleeGruntAt = VoiceClock;
                }
            }
            else if (Speaker->GetSide() == ERiverfrontSide::Allied)
            {
                TryPlayMeleeDialogue(USMeleeClashSounds, LastUSMeleeSound, CenterCm, 1.15f);
            }
            else if (Speaker->GetSide() == ERiverfrontSide::Opfor)
            {
                TryPlayMeleeDialogue(OpforMeleeSounds, LastOpforMeleeSound, CenterCm, 1.15f);
            }
        }

        // 2-on-1 Rescue assignment: prioritize GroundGrapple (teammate pinned!) AND also rescue losing standing brawls!
        const bool bEligibleForRescue = !bRescueFollowThrough && bInContact
            && Duel.RescuerSoldier == INDEX_NONE
            && (Now - Duel.StartAt) >= 0.35
            && (Duel.Style == ERiverfrontMeleeStyle::GroundGrapple
                || Duel.Style == ERiverfrontMeleeStyle::KnifeSlash
                || Duel.Style == ERiverfrontMeleeStyle::BrassKnuckleBrawl
                || Duel.Style == ERiverfrontMeleeStyle::RifleButtSmash);
        if (bEligibleForRescue)
        {
            const bool bVictimIsA = (Duel.Style == ERiverfrontMeleeStyle::GroundGrapple) ? Duel.bAOnBottom : !Duel.bAWins;
            ARiverfrontUnit* VictimUnit = bVictimIsA ? UA : UB;
            ARiverfrontUnit* AttackerUnit = bVictimIsA ? UB : UA;
            const int32 AttackerIdx = bVictimIsA ? Duel.SoldierB : Duel.SoldierA;
            const FVector2D AttPos = AttackerUnit->GetSoldierWorldPos2D(AttackerIdx);

            ARiverfrontUnit* BestUnit = nullptr;
            int32 BestSoldier = INDEX_NONE;
            double BestScore = 10.5; // within ~21 m tactical
            for (ARiverfrontUnit* Cand : Units)
            {
                if (!Cand || !Cand->IsAlive() || Cand->IsEmbarked() || !Cand->IsInfantry()
                    || Cand->GetSide() != VictimUnit->GetSide())
                {
                    continue;
                }
                for (int32 S = 0; S < Cand->GetSoldierCount(); ++S)
                {
                    if (Cand->IsSoldierDown(S) || Cand->IsSoldierInMelee(S) || Cand->IsSoldierMedicBusy(S) || Cand->IsSoldierVaulting(S))
                    {
                        continue;
                    }
                    const FVector2D CPos = Cand->GetSoldierWorldPos2D(S);
                    const double D = FVector2D::Distance(CPos, AttPos);
                    if (D >= 10.5)
                    {
                        continue;
                    }
                    // Prefer teammates with a clear barrier-free sprint lane to the attacker!
                    bool bClearLane = true;
                    if (Environment)
                    {
                        for (int32 Step = 1; Step <= 4; ++Step)
                        {
                            if (!Environment->CanMoveTo(FMath::Lerp(CPos, AttPos, Step / 5.0), 0.30f))
                            {
                                bClearLane = false;
                                break;
                            }
                        }
                    }
                    const double Score = D + (bClearLane ? 0.0 : 4.5);
                    if (Score < BestScore)
                    {
                        BestScore = Score;
                        BestUnit = Cand;
                        BestSoldier = S;
                    }
                }
            }

            if (BestUnit && BestSoldier != INDEX_NONE)
            {
                // Strongly favor SidearmExecution (55%) so US buddies regularly draw M9 & shoot attackers in the head!
                const float RRoll = FMath::FRand();
                const ERiverfrontMeleeRescueStyle RStyle = (RRoll < 0.55f)
                    ? ERiverfrontMeleeRescueStyle::SidearmExecution
                    : ((RRoll < 0.80f) ? ERiverfrontMeleeRescueStyle::KBarBackstab : ERiverfrontMeleeRescueStyle::ButtstockCrush);

                FVector2D ApproachDir = (BestUnit->GetSoldierWorldPos2D(BestSoldier) - AttPos).GetSafeNormal();
                if (ApproachDir.IsNearlyZero()) ApproachDir = FVector2D(0.0, 1.0);
                FVector2D RescueSpot = AttPos + ApproachDir * 0.54;
                if (Environment && !Environment->CanMoveTo(RescueSpot, 0.30f))
                {
                    for (const double Ang : {45.0, -45.0, 90.0, -90.0, 135.0, -135.0, 180.0})
                    {
                        const FVector2D Cand = AttPos + ApproachDir.GetRotated(Ang) * 0.60;
                        if (Environment->CanMoveTo(Cand, 0.30f))
                        {
                            RescueSpot = Cand;
                            break;
                        }
                    }
                }
                const FVector2D ToAtt = (AttPos - RescueSpot).GetSafeNormal();
                const double RescueYaw = FVector(ToAtt.X, ToAtt.Y, 0.0).Rotation().Yaw;
                const double MaxApproachDur = 3.2;
                const bool bTargetGround = (Duel.Style == ERiverfrontMeleeStyle::GroundGrapple);

                Duel.RescuerUnit = BestUnit;
                Duel.RescuerSoldier = BestSoldier;
                Duel.RescueStyle = RStyle;
                Duel.RescueStartAt = Now;
                Duel.bRescuerArrived = false;
                Duel.bAttackerKilledByRescue = false;
                Duel.bSecondPistolShotPlayed = false;
                Duel.EndAt = FMath::Max(Duel.EndAt, Now + MaxApproachDur);
                Duel.bAWins = bVictimIsA; // Rescuer saves the threatened teammate!
                UA->UpdateSoldierMeleeWinner(Duel.SoldierA, Duel.bAWins);
                UB->UpdateSoldierMeleeWinner(Duel.SoldierB, !Duel.bAWins);
                BestUnit->StartSoldierMeleeRescue(BestSoldier, RStyle, RescueSpot, RescueYaw, Now, MaxApproachDur, bTargetGround);

                EmitMeleeBark(CenterCm + FVector(0.0, 0.0, 48.0),
                    PickBark(BestUnit->GetSide(), 2), RescueColor, Now, 2.0);
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MELEE_RESCUE rescuer=%s[%d] style=%d saved=%s"),
                    *BestUnit->GetCallsign(), BestSoldier, static_cast<int32>(RStyle), *VictimUnit->GetCallsign());
            }
        }

        // Point-blank pistol shots during PistolPointBlank 1v1 duels (fires at 38% and 66% progress!)
        if (!bRescueFollowThrough && Duel.Style == ERiverfrontMeleeStyle::PistolPointBlank && bInContact)
        {
            ARiverfrontUnit* Shooter = Duel.bAWins ? UA : UB;
            const int32 ShooterIdx = Duel.bAWins ? Duel.SoldierA : Duel.SoldierB;
            ARiverfrontUnit* TargetU = Duel.bAWins ? UB : UA;
            const int32 TargetIdx = Duel.bAWins ? Duel.SoldierB : Duel.SoldierA;
            auto FireCQCShot = [&]()
            {
                const FVector2D TPos = TargetU->GetSoldierWorldPos2D(TargetIdx);
                const FVector MuzzleCm = Shooter->GetSoldierSidearmMuzzleWorld(ShooterIdx);
                const FVector ChestCm(TPos.X * 100.0, TPos.Y * 100.0, (Z + 1.25) * 100.0);
                FRiverfrontShotEffect PShot;
                PShot.Muzzle = MuzzleCm;
                PShot.Impact = ChestCm;
                PShot.StartsAt = Now;
                PShot.Side = Shooter->GetSide();
                PShot.Kind = ERiverfrontShotKind::Rifle;
                PShot.CustomTravel = 0.14;
                PShot.bIsTracer = true;
                ShotEffects.Add(PShot);
                if (BulletPuffSystem) BulletPuffSystem->SpawnMuzzleWisp(MuzzleCm, (ChestCm - MuzzleCm).GetSafeNormal());
                PlaySpatialTake(CarbineFireSounds, LastM4Sound, MuzzleCm, 0.96f, WeaponAttenuation);
            };
            if (!Duel.bRescueImpactPlayed && Progress >= 0.36)
            {
                Duel.bRescueImpactPlayed = true;
                FireCQCShot();
            }
            else if (!Duel.bSecondPistolShotPlayed && Progress >= 0.64)
            {
                Duel.bSecondPistolShotPlayed = true;
                FireCQCShot();
            }
        }

        // 2-on-1 Rescue Approach -> Arrival -> Instant Lethal Execution -> Follow-Through!
        if (Duel.RescuerSoldier != INDEX_NONE && UR && UR->IsAlive() && !UR->IsSoldierDown(Duel.RescuerSoldier))
        {
            ARiverfrontUnit* VictimUnit = Duel.bAWins ? UA : UB;
            const int32 VictimIdx = Duel.bAWins ? Duel.SoldierA : Duel.SoldierB;
            ARiverfrontUnit* AttackerUnit = Duel.bAWins ? UB : UA;
            const int32 AttackerIdx = Duel.bAWins ? Duel.SoldierB : Duel.SoldierA;

            const FVector2D RescuerPos = UR->GetSoldierWorldPos2D(Duel.RescuerSoldier);
            const FVector2D AttPos = (AttackerUnit && !AttackerUnit->IsSoldierDown(AttackerIdx))
                ? AttackerUnit->GetSoldierWorldPos2D(AttackerIdx) : Duel.CenterPos;

            if (!Duel.bRescuerArrived)
            {
                // Keep RescueSpot dynamically locked 0.54 m beside the live attacker on open ground
                FVector2D ApproachDir = (RescuerPos - AttPos).GetSafeNormal();
                if (ApproachDir.IsNearlyZero()) ApproachDir = FVector2D(0.0, 1.0);
                FVector2D RescueSpot = AttPos + ApproachDir * 0.54;
                if (Environment && !Environment->CanMoveTo(RescueSpot, 0.30f))
                {
                    for (const double Ang : {45.0, -45.0, 90.0, -90.0, 135.0, -135.0})
                    {
                        const FVector2D Cand = AttPos + ApproachDir.GetRotated(Ang) * 0.60;
                        if (Environment->CanMoveTo(Cand, 0.30f)) { RescueSpot = Cand; break; }
                    }
                }
                const FVector2D ToAtt = (AttPos - RescueSpot).GetSafeNormal();
                const double RescueYaw = FVector(ToAtt.X, ToAtt.Y, 0.0).Rotation().Yaw;
                const double DistToAtt = FVector2D::Distance(RescuerPos, AttPos);
                const bool bTargetGround = (Duel.Style == ERiverfrontMeleeStyle::GroundGrapple);

                if (DistToAtt <= 0.80 || ((Now - Duel.RescueStartAt) >= 2.2 && DistToAtt <= 1.25))
                {
                    // Rescuer arrived right over the attacker -> begin crisp 1.55 s execution animation!
                    const double ExecDur = 1.55;
                    Duel.bRescuerArrived = true;
                    Duel.RescueExecStartAt = Now;
                    Duel.EndAt = Now + ExecDur;
                    UR->UpdateSoldierMeleeRescueTarget(Duel.RescuerSoldier, RescueSpot, RescueYaw, true, Now, ExecDur, bTargetGround);
                    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MELEE_RESCUE_ARRIVED rescuer=%s[%d] style=%d dist=%.2f"),
                        *UR->GetCallsign(), Duel.RescuerSoldier, static_cast<int32>(Duel.RescueStyle), DistToAtt);

                    // Deliver the dedicated rescue shout right as the rescuer draws & aims over the attacker!
                    if (UR->GetSide() == ERiverfrontSide::Allied && !USMeleeRescueSounds.IsEmpty() && VoiceClock >= MeleeVoiceBusyUntil)
                    {
                        if (Duel.RescueStyle == ERiverfrontMeleeRescueStyle::SidearmExecution && USMeleeRescueSounds.Num() >= 2 && USMeleeRescueSounds[1])
                        {
                            UGameplayStatics::PlaySoundAtLocation(GetWorld(), USMeleeRescueSounds[1], CenterCm, 1.25f, 1.0f, 0.0f, LocalVoiceAttenuation);
                            MeleeVoiceBusyUntil = VoiceClock + FMath::Max(1.0, static_cast<double>(USMeleeRescueSounds[1]->GetDuration())) + 0.35;
                            LastMeleeVoiceAt = VoiceClock;
                            if (IsCQCShowcaseCapture())
                            {
                                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=1.25 pitch=1.00"),
                                    FrameIndex, CaptureTime, *USMeleeRescueSounds[1]->GetName());
                            }
                            LastUSMeleeRescueSound = 1;
                        }
                        else
                        {
                            TryPlayMeleeDialogue(USMeleeRescueSounds, LastUSMeleeRescueSound, CenterCm, 1.22f);
                        }
                    }
                    else if (UR->GetSide() == ERiverfrontSide::Opfor)
                    {
                        TryPlayMeleeDialogue(OpforMeleeSounds, LastOpforMeleeSound, CenterCm, 1.18f);
                    }
                }
                else
                {
                    UR->UpdateSoldierMeleeRescueTarget(Duel.RescuerSoldier, RescueSpot, RescueYaw, false, Now, 1.55, bTargetGround);
                    if ((Now - Duel.RescueStartAt) < 2.6)
                    {
                        Duel.EndAt = FMath::Max(Duel.EndAt, Now + 1.65);
                    }
                }
            }
            else
            {
                const double ExecDur = FMath::Max(0.2, Duel.EndAt - Duel.RescueExecStartAt);
                const double ExecPhase = (Now - Duel.RescueExecStartAt) / ExecDur;
                const bool bTargetGround = (Duel.Style == ERiverfrontMeleeStyle::GroundGrapple);
                if (!Duel.bRescueImpactPlayed)
                {
                    // Keep rescuer tightly locked 0.52 m beside the live attacker and facing straight at his head until impact!
                    FVector2D LiveDir = (RescuerPos - AttPos).GetSafeNormal();
                    if (LiveDir.IsNearlyZero()) LiveDir = FVector2D(0.0, 1.0);
                    FVector2D LiveSpot = AttPos + LiveDir * 0.52;
                    if (Environment && !Environment->CanMoveTo(LiveSpot, 0.28f))
                    {
                        LiveSpot = RescuerPos;
                    }
                    const FVector2D ToLiveAtt = (AttPos - RescuerPos).GetSafeNormal();
                    const double LiveYaw = !ToLiveAtt.IsNearlyZero()
                        ? FVector(ToLiveAtt.X, ToLiveAtt.Y, 0.0).Rotation().Yaw
                        : FVector(-LiveDir.X, -LiveDir.Y, 0.0).Rotation().Yaw;
                    UR->UpdateSoldierMeleeRescueTarget(Duel.RescuerSoldier, LiveSpot, LiveYaw, true, Duel.RescueExecStartAt, ExecDur, bTargetGround);
                }
                const double HeadZ = bTargetGround ? (Z + 0.55) : (Z + 1.48);
                const FVector AttackerHeadCm(AttPos.X * 100.0, AttPos.Y * 100.0, HeadZ * 100.0);
                const FVector PistolMuzzleCm = UR->GetSoldierSidearmMuzzleWorld(Duel.RescuerSoldier);

                // IMPACT FRAME (ExecPhase >= 0.48): instant lethal execution!
                if (!Duel.bRescueImpactPlayed && ExecPhase >= 0.48)
                {
                    Duel.bRescueImpactPlayed = true;
                    Duel.bAttackerKilledByRescue = true;
                    const FVector2D KnockDir = (AttPos - RescuerPos).GetSafeNormal();
                    if (AttackerUnit && !AttackerUnit->IsSoldierDown(AttackerIdx))
                    {
                        AttackerUnit->EndSoldierMelee(AttackerIdx, true, KnockDir, Now);
                    }

                    if (Duel.RescueStyle == ERiverfrontMeleeRescueStyle::SidearmExecution)
                    {
                        FRiverfrontShotEffect PistolShot;
                        PistolShot.Muzzle = PistolMuzzleCm;
                        PistolShot.Impact = AttackerHeadCm;
                        PistolShot.StartsAt = Now;
                        PistolShot.Side = UR->GetSide();
                        PistolShot.Kind = ERiverfrontShotKind::Rifle;
                        PistolShot.CustomTravel = 0.14; // bright clearly visible point-blank tracer across multiple frames!
                        PistolShot.bIsTracer = true;
                        ShotEffects.Add(PistolShot);
                        if (BulletPuffSystem) BulletPuffSystem->SpawnMuzzleWisp(PistolMuzzleCm, (AttackerHeadCm - PistolMuzzleCm).GetSafeNormal());
                        PlaySpatialTake(CarbineFireSounds, LastM4Sound, PistolMuzzleCm, 1.08f, WeaponAttenuation);
                    }
                    else if ((VoiceClock - LastMeleeGruntAt) >= 3.8 && FMath::FRand() < 0.45f
                        && TryPlayMeleeDialogue(MeleeDeathSounds, LastMeleeDeathSound, AttackerHeadCm, 1.05f, 0.30))
                    {
                        LastMeleeGruntAt = VoiceClock;
                    }
                    TriggerCameraShake(AttackerHeadCm, 0.16f);
                    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MELEE_RESCUE_EXEC rescuer=%s[%d] style=%d saved=%s killed=%s[%d] dist=%.2f"),
                        *UR->GetCallsign(), Duel.RescuerSoldier, static_cast<int32>(Duel.RescueStyle),
                        VictimUnit ? *VictimUnit->GetCallsign() : TEXT("NONE"),
                        AttackerUnit ? *AttackerUnit->GetCallsign() : TEXT("NONE"), AttackerIdx,
                        FVector2D::Distance(RescuerPos, AttPos));
                }
                // Double-tap 2nd M9 headshot at ExecPhase >= 0.62!
                if (Duel.RescueStyle == ERiverfrontMeleeRescueStyle::SidearmExecution
                    && Duel.bRescueImpactPlayed && !Duel.bSecondPistolShotPlayed && ExecPhase >= 0.62)
                {
                    Duel.bSecondPistolShotPlayed = true;
                    FRiverfrontShotEffect PistolShot2;
                    PistolShot2.Muzzle = PistolMuzzleCm;
                    PistolShot2.Impact = AttackerHeadCm;
                    PistolShot2.StartsAt = Now;
                    PistolShot2.Side = UR->GetSide();
                    PistolShot2.Kind = ERiverfrontShotKind::Rifle;
                    PistolShot2.CustomTravel = 0.14;
                    PistolShot2.bIsTracer = true;
                    ShotEffects.Add(PistolShot2);
                    if (BulletPuffSystem) BulletPuffSystem->SpawnMuzzleWisp(PistolMuzzleCm, (AttackerHeadCm - PistolMuzzleCm).GetSafeNormal());
                    PlaySpatialTake(CarbineFireSounds, LastM4Sound, PistolMuzzleCm, 1.02f, WeaponAttenuation);
                }
                // Free the rescued buddy ONCE right after attacker collapses so he NEVER grapples empty air —
                // and set bVictimReleased so this finishing follow-through duel NEVER stomps a subsequent duel!
                if (Duel.bAttackerKilledByRescue && !Duel.bVictimReleased && ExecPhase >= 0.54)
                {
                    Duel.bVictimReleased = true;
                    if (VictimUnit && VictimUnit->IsSoldierInMelee(VictimIdx))
                    {
                        VictimUnit->EndSoldierMelee(VictimIdx, false, FVector2D::ZeroVector, Now);
                    }
                }
            }
        }

        // Resolve duel kill (if not already executed on impact by a 2v1 rescuer)
        if (Now >= Duel.EndAt)
        {
            const FVector2D DirAB = (LivePosB - LivePosA).GetSafeNormal();
            const FVector2D Knock = DirAB.IsNearlyZero() ? FVector2D(1.0, 0.0) : DirAB;
            ARiverfrontUnit* Loser = Duel.bAWins ? UB : UA;
            const bool bAOwnedEnd = !Duel.bAttackerKilledByRescue || (Duel.bAWins && !Duel.bVictimReleased);
            const bool bBOwnedEnd = !Duel.bAttackerKilledByRescue || (!Duel.bAWins && !Duel.bVictimReleased);
            if (bAOwnedEnd && UA && UA->IsSoldierInMelee(Duel.SoldierA))
            {
                UA->EndSoldierMelee(Duel.SoldierA, !Duel.bAWins && !Duel.bAttackerKilledByRescue, -Knock, Now);
            }
            if (bBOwnedEnd && UB && UB->IsSoldierInMelee(Duel.SoldierB))
            {
                UB->EndSoldierMelee(Duel.SoldierB, Duel.bAWins && !Duel.bAttackerKilledByRescue, Knock, Now);
            }
            if (UR && Duel.RescuerSoldier != INDEX_NONE && UR->IsSoldierInMelee(Duel.RescuerSoldier))
            {
                UR->EndSoldierMelee(Duel.RescuerSoldier, false, FVector2D::ZeroVector, Now);
            }
            if (Loser)
            {
                EmitMeleeBark(CenterCm + FVector(0.0, 0.0, 14.0),
                    PickBark(Loser->GetSide(), 3), ScreamColor, Now, 1.9);
            }
            if (!Duel.bRescueImpactPlayed
                && (VoiceClock - LastMeleeGruntAt) >= 3.8 && FMath::FRand() < 0.38f
                && TryPlayMeleeDialogue(MeleeDeathSounds, LastMeleeDeathSound, CenterCm, 1.05f, 0.30))
            {
                LastMeleeGruntAt = VoiceClock;
            }
            ActiveMeleeDuels.RemoveAtSwap(i);
        }
    }

    // 2) Pair newly colliding opposing infantry soldiers into brutal 1v1 hand-to-hand fights
    for (int32 i = 0; i < Units.Num(); ++i)
    {
        ARiverfrontUnit* UA = Units[i];
        if (!UA || !UA->IsAlive() || UA->IsEmbarked() || !UA->IsInfantry())
        {
            continue;
        }
        for (int32 j = i + 1; j < Units.Num(); ++j)
        {
            ARiverfrontUnit* UB = Units[j];
            if (!UB || !UB->IsAlive() || UB->IsEmbarked() || !UB->IsInfantry() || !UA->IsOpponent(*UB))
            {
                continue;
            }
            if (FVector2D::Distance(UA->GetGroundPosition(), UB->GetGroundPosition()) > 12.5)
            {
                continue;
            }

            for (int32 SA = 0; SA < UA->GetSoldierCount(); ++SA)
            {
                if (UA->IsSoldierDown(SA) || UA->IsSoldierInMelee(SA) || UA->IsSoldierMedicBusy(SA) || UA->IsSoldierVaulting(SA))
                {
                    continue;
                }
                const FVector2D PosA = UA->GetSoldierWorldPos2D(SA);
                int32 BestB = INDEX_NONE;
                double BestDist = 2.6; // require close physical proximity on the same open ground before locking melee
                for (int32 SB = 0; SB < UB->GetSoldierCount(); ++SB)
                {
                    if (UB->IsSoldierDown(SB) || UB->IsSoldierInMelee(SB) || UB->IsSoldierMedicBusy(SB) || UB->IsSoldierVaulting(SB))
                    {
                        continue;
                    }
                    const FVector2D CandB = UB->GetSoldierWorldPos2D(SB);
                    const double D = FVector2D::Distance(PosA, CandB);
                    if (D >= BestDist)
                    {
                        continue;
                    }
                    // Strict 6-point collision-free corridor check: guarantees ZERO sandbag wings or walls between A and B!
                    bool bClearCorridor = true;
                    if (Environment)
                    {
                        for (int32 Step = 0; Step <= 5; ++Step)
                        {
                            const FVector2D Sample = FMath::Lerp(PosA, CandB, Step / 5.0);
                            if (!Environment->CanMoveTo(Sample, 0.34f))
                            {
                                bClearCorridor = false;
                                break;
                            }
                        }
                    }
                    if (bClearCorridor)
                    {
                        BestDist = D;
                        BestB = SB;
                    }
                }
                if (BestB == INDEX_NONE)
                {
                    continue;
                }

                const FVector2D PosB = UB->GetSoldierWorldPos2D(BestB);
                // NEVER pair two fighters who still have a sandbag/jersey barrier between them — wait until they are on the SAME clear side!
                if (Environment)
                {
                    FRiverfrontBarrierCrossInfo BetweenWall;
                    if (Environment->FindBarrierBetween(PosA, PosB, BetweenWall))
                    {
                        continue;
                    }
                }
                FVector2D Dir = (PosB - PosA).GetSafeNormal();
                if (Dir.IsNearlyZero()) Dir = FVector2D(1.0, 0.0);
                FVector2D Mid = (PosA + PosB) * 0.5;

                // Roll brutal melee style (30% GroundGrapple for 2v1 rescues, 22% PistolPointBlank, 20% KnifeSlash, 10% ButtSmash, 10% Bayonet, 8% BrassKnuckles)
                const float StyleRoll = FMath::FRand();
                ERiverfrontMeleeStyle Style = ERiverfrontMeleeStyle::KnifeSlash;
                if (StyleRoll < 0.30f) Style = ERiverfrontMeleeStyle::GroundGrapple;
                else if (StyleRoll < 0.52f) Style = ERiverfrontMeleeStyle::PistolPointBlank;
                else if (StyleRoll < 0.72f) Style = ERiverfrontMeleeStyle::KnifeSlash;
                else if (StyleRoll < 0.82f) Style = ERiverfrontMeleeStyle::RifleButtSmash;
                else if (StyleRoll < 0.92f) Style = ERiverfrontMeleeStyle::BayonetThrust;
                else Style = ERiverfrontMeleeStyle::BrassKnuckleBrawl;

                const bool bGround = (Style == ERiverfrontMeleeStyle::GroundGrapple);
                const bool bPistol = (Style == ERiverfrontMeleeStyle::PistolPointBlank);
                const double Sep = bGround ? 0.18 : (bPistol ? 0.48 : 0.32);

                // Enforce clean open-ground duel arenas: NEVER stack multiple duels on top of each other or hug a sandbag corner!
                auto IsClearDuelArena = [&](const FVector2D& CandMid) -> bool
                {
                    if (Environment && !Environment->CanMoveTo(CandMid, 0.78f))
                    {
                        return false;
                    }
                    for (const FRiverfrontMeleeDuel& Existing : ActiveMeleeDuels)
                    {
                        if (FVector2D::Distance(CandMid, Existing.CenterPos) < 2.35)
                        {
                            return false;
                        }
                    }
                    if (Environment)
                    {
                        FRiverfrontBarrierCrossInfo WallChk;
                        if (Environment->FindBarrierBetween(PosA, CandMid, WallChk)
                            || Environment->FindBarrierBetween(PosB, CandMid, WallChk))
                        {
                            return false;
                        }
                    }
                    return true;
                };

                if (!IsClearDuelArena(Mid))
                {
                    bool bFoundArena = false;
                    FVector2D BestArena = Mid;
                    double BestScore = 1e9;
                    for (const double Rad : {0.95, 1.65, 2.35})
                    {
                        for (int32 k = 0; k < 12; ++k)
                        {
                            const double AngRad = FMath::DegreesToRadians(k * 30.0);
                            const FVector2D Cand = Mid + FVector2D(FMath::Cos(AngRad), FMath::Sin(AngRad)) * Rad;
                            if (!IsClearDuelArena(Cand)) continue;
                            const double MoveCost = FVector2D::Distance(Cand, Mid);
                            if (MoveCost < BestScore)
                            {
                                BestScore = MoveCost;
                                BestArena = Cand;
                                bFoundArena = true;
                            }
                        }
                        if (bFoundArena) break;
                    }
                    if (!bFoundArena)
                    {
                        continue; // Corner/area already crowded by an active duel — let fighters spread out first!
                    }
                    Mid = BestArena;
                }

                FVector2D SpotA = Mid - Dir * Sep;
                FVector2D SpotB = Mid + Dir * Sep;
                if (Environment && (!Environment->CanMoveTo(SpotA, 0.45f) || !Environment->CanMoveTo(SpotB, 0.45f)))
                {
                    // Rotate fight axis tangentially along open ground if the direct line hits a wall
                    bool bPlaced = false;
                    for (const double Ang : {90.0, -90.0, 45.0, -45.0, 135.0, -135.0})
                    {
                        const FVector2D RotDir = Dir.GetRotated(Ang);
                        const FVector2D CandA = Mid - RotDir * Sep;
                        const FVector2D CandB = Mid + RotDir * Sep;
                        if (Environment->CanMoveTo(CandA, 0.45f) && Environment->CanMoveTo(CandB, 0.45f))
                        {
                            Dir = RotDir;
                            SpotA = CandA;
                            SpotB = CandB;
                            bPlaced = true;
                            break;
                        }
                    }
                    if (!bPlaced)
                    {
                        continue; // Wait until soldiers have clear room outside the barrier
                    }
                }
                const double YawA = FVector(Dir.X, Dir.Y, 0.0).Rotation().Yaw;
                const double YawB = FVector(-Dir.X, -Dir.Y, 0.0).Rotation().Yaw;
                const double Duration = bGround ? FMath::FRandRange(3.4f, 4.4f) : FMath::FRandRange(2.2f, 3.4f);

                // Slight edge to healthy soldier & trained US CQC, though 2v1 rescues override ground duels!
                float WinChanceA = (UA->GetSide() == ERiverfrontSide::Allied) ? 0.56f : 0.44f;
                if (UA->IsSoldierLimping(SA)) WinChanceA -= 0.15f;
                if (UB->IsSoldierLimping(BestB)) WinChanceA += 0.15f;
                const bool bAWins = FMath::FRand() < FMath::Clamp(WinChanceA, 0.20f, 0.80f);
                const bool bAOnBottom = bGround ? (FMath::FRand() < 0.55f) : false;

                UA->StartSoldierMelee(SA, Style, bAOnBottom, bAWins, SpotA, YawA, Now, Duration);
                UB->StartSoldierMelee(BestB, Style, bGround && !bAOnBottom, !bAWins, SpotB, YawB, Now, Duration);

                FRiverfrontMeleeDuel Duel;
                Duel.UnitA = UA;
                Duel.SoldierA = SA;
                Duel.UnitB = UB;
                Duel.SoldierB = BestB;
                Duel.Style = Style;
                Duel.bAOnBottom = bAOnBottom;
                Duel.bAWins = bAWins;
                Duel.CenterPos = Mid;
                Duel.StartAt = Now;
                Duel.EndAt = Now + Duration;
                ActiveMeleeDuels.Add(Duel);

                const double Z = Environment ? Environment->SurfaceZ(Mid) : 0.0;
                const FVector BarkPos(Mid.X * 100.0, Mid.Y * 100.0, (Z + 1.95) * 100.0);
                ARiverfrontUnit* Yeller = FMath::RandBool() ? UA : UB;
                EmitMeleeBark(BarkPos, PickBark(Yeller->GetSide(), 0),
                    Yeller->GetSide() == ERiverfrontSide::Allied ? USColor : OpforColor, Now, 2.0);
                if (Yeller->GetSide() == ERiverfrontSide::Allied)
                {
                    TryPlayMeleeDialogue(USMeleeClashSounds, LastUSMeleeSound, BarkPos, 1.18f);
                }
                else
                {
                    TryPlayMeleeDialogue(OpforMeleeSounds, LastOpforMeleeSound, BarkPos, 1.18f);
                }
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MELEE_START A=%s[%d] B=%s[%d] style=%d ground=%d"),
                    *UA->GetCallsign(), SA, *UB->GetCallsign(), BestB, static_cast<int32>(Style), bGround ? 1 : 0);
            }
        }
    }

        // 3) Cinematic 50% slow-motion & sub-bass adrenaline drop while hand-to-hand melee is active
        // Camera-scoped per Charter (Fantasy > Challenge > Sensation): only slow global time when zoomed close or in CQC showcase!
    if (UWorld* W = GetWorld())
    {
        const bool bCameraCloseForSlowMo = IsCQCShowcaseCapture() || (bLowAngle && Zoom <= 0.16);
        const bool bAnyMelee = !ActiveMeleeDuels.IsEmpty() && bCameraCloseForSlowMo;
        const float PrevBlend = MeleeCinematicBlend;
        const float CurDil = FMath::Max(0.10f, UGameplayStatics::GetGlobalTimeDilation(W));
        const float RealDt = FMath::Clamp(W->GetDeltaSeconds() / CurDil, 0.001f, 0.1f);
        const float TargetBlend = bAnyMelee ? 1.0f : 0.0f;
        const float Rate = bAnyMelee ? 4.8f : 2.6f; // fast cinematic drop into 0.5x, smooth release back to 1.0x
        MeleeCinematicBlend = FMath::FInterpConstantTo(MeleeCinematicBlend, TargetBlend, RealDt, Rate);
        const float NewDil = FMath::Lerp(1.0f, 0.50f, MeleeCinematicBlend);
        if (FMath::Abs(NewDil - CurDil) > 0.002f)
        {
            UGameplayStatics::SetGlobalTimeDilation(W, NewDil);
        }

        // Trigger cinematic slow-mo bass drop & subtle camera pulse when melee slow-mo engages
        const double RealNow = FPlatformTime::Seconds();
        if (bAnyMelee && PrevBlend < 0.05f && (RealNow - LastMeleeSlowMoCueAt) >= 3.5)
        {
            LastMeleeSlowMoCueAt = RealNow;
            USoundBase* DropSound = !GrenadeImpactSounds.IsEmpty() ? GrenadeImpactSounds[0].Get() : ArmorFireSound.Get();
            if (DropSound)
            {
                // Pitching deep impact down to 0.28x produces a visceral sub-bass slow-mo time-drop thump
                UGameplayStatics::PlaySound2D(W, DropSound, 0.58f, 0.28f);
                if (IsCQCShowcaseCapture())
                {
                    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=0.58 pitch=0.28"),
                        FrameIndex, CaptureTime, *DropSound->GetName());
                }
            }
            const FVector2D FirstCenter = ActiveMeleeDuels[0].CenterPos;
            const double Z0 = Environment ? Environment->SurfaceZ(FirstCenter) : 0.0;
            TriggerCameraShake(FVector(FirstCenter.X * 100.0, FirstCenter.Y * 100.0, Z0 * 100.0), 0.16f);
        }
    }
}

float ARiverfrontController::ComputeSmallArmsHitChance(const ARiverfrontUnit& Target, const ARiverfrontUnit& Source, double Now,
    bool bCover, float CoverSmall, bool bConcealed, float ConcealAimMult, bool bThroughSmoke,
    int32 ExposedCount, int32 LivingCount, bool bHasElevatedExposed, double TacticalDistM,
    float VolumeOverride) const
{
    if (LivingCount > 0 && ExposedCount <= 0)
    {
        return 0.0f;
    }

    // 1. Base range hit probability (landscape metres)
    float RangeHit = 0.92f;
    if (Source.IsSniperTeam())
    {
        RangeHit = RiverfrontSniperRangeHitChance(
            Source.GetSide() == ERiverfrontSide::Allied,
            Source.HasLivingSpotter(),
            TacticalDistM);
    }
    else if (TacticalDistM <= 25.0)
    {
        RangeHit = 0.92f;
    }
    else if (TacticalDistM <= 100.0)
    {
        RangeHit = FMath::Lerp(0.92f, 0.72f, static_cast<float>((TacticalDistM - 25.0) / 75.0));
    }
    else if (TacticalDistM <= 300.0)
    {
        RangeHit = FMath::Lerp(0.72f, 0.40f, static_cast<float>((TacticalDistM - 100.0) / 200.0));
    }
    else
    {
        RangeHit = FMath::Lerp(0.40f, 0.12f, FMath::Clamp(static_cast<float>((TacticalDistM - 300.0) / 250.0), 0.0f, 1.0f));
    }

    // 2. Proportional exposed-soldier ratio with realistic tactical floor (higher floor for skylined elevated perches)
    const float ExposedRatio = (LivingCount > 0) ? (float(ExposedCount) / float(LivingCount)) : 1.0f;
    const float Floor = bHasElevatedExposed ? 0.35f : 0.12f;
    const float ExposureHitMult = FMath::Clamp(FMath::Max(Floor, ExposedRatio), 0.0f, 1.0f);
    float HitChance = RangeHit * ExposureHitMult * (1.0f - 0.35f * Source.GetSuppressionPressure());

    // 3. Hard-cover silhouette reduction (shifts partial cover protection onto hit probability instead of 1 HP chip ticks)
    const bool bSpottedUSSniper = Source.IsSniperTeam() && Source.GetSide() == ERiverfrontSide::Allied && Source.HasLivingSpotter();
    if (bCover)
    {
        HitChance *= FMath::Lerp(bSpottedUSSniper ? 0.82f : 0.65f, 1.0f, FMath::Clamp(CoverSmall, 0.0f, 1.0f));
    }

    // 4. Shooter volume-of-fire factor (governs blind/area fire effectiveness through concealment and smoke)
    const float BaseVol = (VolumeOverride >= 0.0f)
        ? VolumeOverride
        : (Source.IsInfantry() ? (float(Source.GetEffectiveFirepowerPercent()) / 100.0f) : 1.0f);
    const float BonusVol = (Source.IsInfantry() && (Source.IsFlankBurstActive(Now) || Source.IsSuppressingFire(Now))) ? 0.18f : 0.0f;
    const float VolumeMult = FMath::Lerp(0.78f, 1.12f, FMath::Clamp(BaseVol + BonusVol, 0.0f, 1.25f) / 1.25f);

    // 5. Concealment (no hard barrier — enemy fires at known position without direct sight)
    if (bConcealed && !bHasElevatedExposed)
    {
        float ConcHit = FMath::Clamp((ConcealAimMult - 0.35f) / 0.65f, 0.28f, 0.75f);
        if (Target.IsRecentlyFiring(Now))
        {
            ConcHit = FMath::Lerp(ConcHit, 1.0f, 0.30f);
        }
        const float EffectiveConc = FMath::Clamp(ConcHit * VolumeMult, 0.20f, 0.90f);
        HitChance *= bSpottedUSSniper ? FMath::Max(0.85f, EffectiveConc) : EffectiveConc;
    }

    // 6. Firing through smoke screen beyond 10 m
    if (bThroughSmoke)
    {
        HitChance *= FMath::Clamp(0.42f * VolumeMult, 0.30f, 0.56f);
    }

    // 7. Exposed / moving in the open penalty (scales sharply closer to the shooter)
    if (!bCover && !bConcealed && !bThroughSmoke)
    {
        const float CloseFactor = 1.0f - static_cast<float>(FMath::Clamp((TacticalDistM - 20.0) / 380.0, 0.0, 1.0));
        if (Target.IsAdvancing() && !Target.IsSplitBound() && !Target.IsFlankCrossing())
        {
            HitChance *= FMath::Lerp(1.25f, 1.65f, CloseFactor);
        }
        else
        {
            HitChance *= FMath::Lerp(1.12f, 1.45f, CloseFactor);
        }
        if (Target.IsSuppressedProneReady(Now))
        {
            HitChance *= 0.65f;
        }
        else if (Target.IsInfantry() && !Target.IsMoving())
        {
            HitChance *= RiverfrontPostureRules(Target.GetAttackPosture()).OpenExposure;
        }
    }

    // 8. Flank Burst ("turkey shoot") hit-probability boost when Bravo opens fire on uncovered flank
    if (Source.IsInfantry() && Source.IsFlankBurstActive(Now) && !bCover)
    {
        HitChance *= 1.35f;
    }

    return FMath::Clamp(HitChance, 0.0f, 1.0f);
}

void ARiverfrontController::ApplyCombatDamage(ARiverfrontUnit& Target, const ARiverfrontUnit* Source, int32 Damage,
    bool bExplosive, ERiverfrontDamageClass DamageClass)
{
    int32 FinalDamage = Damage;
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    if (bExplosive && Target.IsInfantry())
    {
        float BlastMult = 1.0f;
        if (Target.IsSplitBound())
        {
            // Dispersed fireteam bounding (~3.5-4.5 m spacing across two wide lanes) cuts single-blast frag/mortar/RPG casualties!
            BlastMult *= 0.55f;
        }
        if (Environment)
        {
            // Deliberate hard cover (Sandbags -35%, Hesco -25%, Rubble -15%) absorbs shrapnel; Jersey walls & Wrecks do NOT!
            const FVector2D SrcPos = Source ? Source->GetGroundPosition() : (Target.GetGroundPosition() + FVector2D(10.0, 0.0));
            ERiverfrontCoverType CoverType = ERiverfrontCoverType::JerseyWall;
            float UnusedSmall = 1.0f;
            float CoverBlast = 1.0f;
            bool bBlastCovered = Environment->EvaluateCover(Target.GetGroundPosition(), SrcPos, CoverType, UnusedSmall, CoverBlast) && CoverBlast < 0.99f;
            if (!bBlastCovered && Target.GetSoldierCount() > 0)
            {
                int32 Living = 0, Covered = 0;
                float SumBlast = 0.0f;
                ERiverfrontCoverType BestSolType = ERiverfrontCoverType::NaturalBoulder;
                float BestSolBlast = 1.0f;
                for (int32 i = 0; i < Target.GetSoldierCount(); ++i)
                {
                    if (Target.IsSoldierDown(i)) continue;
                    ++Living;
                    ERiverfrontCoverType SolType = ERiverfrontCoverType::NaturalBoulder;
                    float SolSmall = 1.0f, SolBlast = 1.0f;
                    if (Environment->EvaluateCover(Target.GetSoldierWorldPos2D(i), SrcPos, SolType, SolSmall, SolBlast) && SolBlast < 0.99f)
                    {
                        ++Covered;
                        SumBlast += SolBlast;
                        if (SolBlast < BestSolBlast)
                        {
                            BestSolBlast = SolBlast;
                            BestSolType = SolType;
                        }
                    }
                    else
                    {
                        SumBlast += 1.0f;
                    }
                }
                if (Covered > 0 && Living > 0)
                {
                    CoverBlast = SumBlast / float(Living);
                    CoverType = BestSolType;
                    bBlastCovered = true;
                }
            }
            if (bBlastCovered)
            {
                BlastMult *= CoverBlast;
                Target.MarkCoverCue(Now, CoverType, FMath::RoundToInt((1.0f - CoverBlast) * 100.0f));
            }
            if (Target.IsInfantry() && Target.HasElevatedShooter())
            {
                BlastMult *= 1.25f;
            }
            else if (!bBlastCovered)
            {
                // Concealment offers ZERO blast protection — and Woodland Copse canopy causes +10% tree-burst shrapnel lethality!
                ERiverfrontConcealmentType ConcType = ERiverfrontConcealmentType::TallGrass;
                float UnusedDet = 1.0f;
                float UnusedAim = 1.0f;
                if (Environment->EvaluateConcealment(Target.GetGroundPosition(), ConcType, UnusedDet, UnusedAim)
                    && ConcType == ERiverfrontConcealmentType::WoodlandCopse)
                {
                    BlastMult *= 1.10f;
                }
            }
        }
        FinalDamage = FMath::Max(1, FMath::RoundToInt(Damage * BlastMult));
    }
    else if (!bExplosive && Target.IsTechnical())
    {
        // Unarmored pickup sheet-metal still resists small arms better than exposed infantry (~35% reduction)
        FinalDamage = FMath::Max(1, FMath::RoundToInt(Damage * 0.65f));
    }
    else if (!bExplosive && Target.IsInfantry() && Source && Environment)
    {
        int32 ExposedCount = Target.GetLivingSoldierCount();
        int32 LivingCount = ExposedCount;
        bool bHasElevatedExposed = Target.HasElevatedShooter();
        if (DamageClass == ERiverfrontDamageClass::SmallArms)
        {
            TArray<int32> ExposedSoldiers;
            Target.GetSoldiersExposedToSmallArmsFrom(*Source, ExposedSoldiers);
            LivingCount = 0;
            for (int32 i = 0; i < Target.GetSoldierCount(); ++i)
            {
                if (!Target.IsSoldierDown(i) && !Target.IsSoldierEvacuated(i)
                    && !Target.IsSoldierCaptured(i) && !Target.IsSoldierInMelee(i))
                {
                    ++LivingCount;
                }
            }
            ExposedCount = ExposedSoldiers.Num();
            bHasElevatedExposed = false;
            for (int32 Idx : ExposedSoldiers)
            {
                if (Target.IsSoldierOnElevatedWreck(Idx))
                {
                    bHasElevatedExposed = true;
                    break;
                }
            }
            if (LivingCount > 0 && ExposedCount == 0)
            {
                Target.AddSuppressionPressure(Now, 0.08f, 1.8);
                UE_LOG(LogTemp, Verbose, TEXT("RIVERFRONT_SMALL_ARMS_OCCLUDED shooter=%s target=%s living=%d"),
                    *Source->GetCallsign(), *Target.GetCallsign(), LivingCount);
                return;
            }
        }
        const FVector2D SrcPos = Source->GetGroundPosition();
        ERiverfrontCoverType CoverType = ERiverfrontCoverType::JerseyWall;
        float CoverSmall = 1.0f;
        float UnusedBlast = 1.0f;
        bool bCover = Environment->EvaluateCover(Target.GetGroundPosition(), SrcPos, CoverType, CoverSmall, UnusedBlast);
        if (!bCover && Target.IsSplitBound())
        {
            bCover = Environment->EvaluateCover(Target.GetTeamAnchor(Target.GetCoveringTeam()), SrcPos, CoverType, CoverSmall, UnusedBlast);
        }
        // Split Flank & Assault enfilade evaluation: Alpha & Bravo evaluate target cover from their own distinct positions!
        if (Source->IsInfantry() && Source->IsFlankSplitActive())
        {
            const FVector2D AlphaPos = Source->GetEffectiveTeamAnchor(ERiverfrontTeam::Alpha);
            const FVector2D BravoPos = Source->GetEffectiveTeamAnchor(ERiverfrontTeam::Bravo);
            ERiverfrontCoverType AlphaType = ERiverfrontCoverType::JerseyWall, BravoType = ERiverfrontCoverType::JerseyWall;
            float AlphaSmall = 1.0f, BravoSmall = 1.0f, AlphaBlast = 1.0f, BravoBlast = 1.0f;
            const bool bAlphaCov = Environment->EvaluateCover(Target.GetGroundPosition(), AlphaPos, AlphaType, AlphaSmall, AlphaBlast);
            const bool bBravoCov = Environment->EvaluateCover(Target.GetGroundPosition(), BravoPos, BravoType, BravoSmall, BravoBlast);
            const float AlphaEff = bAlphaCov ? AlphaSmall : 1.0f;
            const float BravoEff = bBravoCov ? BravoSmall : 1.0f;
            if (!Source->IsFlankCrossing())
            {
                int32 AlphaLiving = 0, BravoLiving = 0;
                for (int32 i = 0; i < Source->GetSoldierCount(); ++i)
                {
                    if (Source->IsSoldierDown(i)) continue;
                    if (Source->GetSoldierSpec(i).Team == ERiverfrontTeam::Alpha) ++AlphaLiving;
                    else ++BravoLiving;
                }
                const float Total = FMath::Max(1.0f, float(AlphaLiving + BravoLiving));
                CoverSmall = (AlphaEff * AlphaLiving + BravoEff * BravoLiving) / Total;
                bCover = (CoverSmall < 0.99f);
                CoverType = bBravoCov ? BravoType : AlphaType;
                if (BravoEff >= 0.90f && AlphaEff < 0.70f && BravoLiving > 0)
                {
                    Target.AddSuppressionPressure(Now, 0.14f, 2.5);
                }
            }
            else
            {
                CoverSmall = AlphaEff;
                bCover = bAlphaCov;
                CoverType = AlphaType;
            }
        }
        // Per-soldier natural cover fallback (soldiers spread behind individual rocks/tree trunks)
        if (!bCover && Target.GetSoldierCount() > 0)
        {
            int32 Living = 0, Covered = 0;
            float SumSmall = 0.0f;
            ERiverfrontCoverType BestSolType = ERiverfrontCoverType::TreeTrunk;
            float BestSolSmall = 1.0f;
            for (int32 i = 0; i < Target.GetSoldierCount(); ++i)
            {
                if (Target.IsSoldierDown(i)) continue;
                ++Living;
                ERiverfrontCoverType SolType = ERiverfrontCoverType::TreeTrunk;
                float SolSmall = 1.0f, SolBlast = 1.0f;
                if (Environment->EvaluateCover(Target.GetSoldierWorldPos2D(i), SrcPos, SolType, SolSmall, SolBlast))
                {
                    ++Covered;
                    SumSmall += SolSmall;
                    if (SolSmall < BestSolSmall)
                    {
                        BestSolSmall = SolSmall;
                        BestSolType = SolType;
                    }
                }
                else
                {
                    SumSmall += 1.0f;
                }
            }
            if (Covered > 0 && Living > 0)
            {
                CoverSmall = SumSmall / float(Living);
                CoverType = BestSolType;
                bCover = true;
            }
        }
        // Elevated wreck perch advantage: shooters elevated on a T-72/BMP-2/rubble crest partially bypass enemy low/mid cover!
        if (bCover && Source->IsInfantry() && Source->HasElevatedShooter()
            && CoverType != ERiverfrontCoverType::HescoBastion
            && CoverType != ERiverfrontCoverType::T72Wreck
            && CoverType != ERiverfrontCoverType::BMP2Wreck)
        {
            CoverSmall = FMath::Lerp(CoverSmall, 1.0f, 0.35f);
        }
        float Mult = 1.0f;
        if (Target.IsSplitBound() && bCover)
        {
            Mult = FMath::Min(0.40f, CoverSmall * 0.72f);
        }
        else if (bCover)
        {
            // Connecting small-arms bullets retain lethal flesh impact (cover reduction lives mainly on hit probability!)
            Mult = (DamageClass == ERiverfrontDamageClass::SmallArms)
                ? FMath::Lerp(0.72f, 1.0f, CoverSmall)
                : CoverSmall;
        }
        else if (Target.IsSplitBound())
        {
            Mult = 0.60f;
        }
        const bool bTargetElevated = Target.IsInfantry() && Target.HasElevatedShooter();
        if (bCover)
        {
            Target.MarkCoverCue(Now, CoverType, FMath::RoundToInt((1.0f - CoverSmall) * 100.0f));
        }
        // Evaluate concealment independently — reduces hit probability rather than bullet velocity/lethality
        ERiverfrontConcealmentType ConcType = ERiverfrontConcealmentType::TallGrass;
        float UnusedDet = 1.0f;
        float ConcealAimMult = 1.0f;
        const bool bConcealed = !bTargetElevated
            && Environment->EvaluateConcealment(Target.GetGroundPosition(), ConcType, UnusedDet, ConcealAimMult);
        // Exposed silhouette penalty for perched tank-top shooters: no concealment + 20% higher incoming small arms
        if (bTargetElevated)
        {
            Mult *= 1.20f;
        }
        // Fire and Maneuver opening heavy-fire burst bonus damage when Bravo opens up from flank cover!
        if (Source->IsInfantry() && Source->IsFlankBurstActive(Now))
        {
            Mult *= 1.45f;
            Target.AddSuppressionPressure(Now, 0.18f, 2.5);
        }
        // Smoke degrades hit probability beyond 10 m rather than acting as a bulletproof wall or softening bullet damage
        const bool bThroughSmoke = Environment->IsLineBlockedBySmoke(SrcPos, Target.GetGroundPosition())
            && FVector2D::Distance(SrcPos, Target.GetGroundPosition()) > 10.0;
        // Flank & Assault crossing defense:
        //  - Smoke + Alpha suppression combined: short defensive boost (0.65x) during crossing + 1.5 s settle window!
        //  - Suppression only (0 smoke canisters left): modest 0.90x (riskier against unpinned threats, no reckless 1.55x penalty).
        if (Target.IsFlankCrossing() || Target.HasFlankCombinedBoost(Now))
        {
            if (Target.HasFlankCombinedBoost(Now))
            {
                Mult *= 0.65f;
            }
            else if (!Target.HasFlankSmokeCover())
            {
                Mult *= 0.90f;
            }
        }
        // Exposed open-ground charge vulnerability: sprinting across open ground without cover into rifle/SAW fire is brutally lethal!
        else if (!bCover && Target.IsAdvancing() && !Target.IsSplitBound())
        {
            const bool bRecklessCharge = Target.IsChargingPosition() || Target.GetOpforPosture() == ERiverfrontOpforPosture::SeizeCasualty;
            Mult *= bRecklessCharge ? 1.85f : 1.55f;
            if (Source->GetSide() == ERiverfrontSide::Allied && Source->IsInfantry())
            {
                Target.AddSuppressionPressure(Now, bRecklessCharge ? 0.24f : 0.16f, 2.2);
            }
        }
        const double TacticalDistM = FVector2D::Distance(SrcPos, Target.GetGroundPosition()) * RiverfrontTacticalMetresPerUnit;
        // Unified GWOT-inspired small-arms hit probability across cover, concealment, smoke, volume, and exposed flank fire!
        if (DamageClass == ERiverfrontDamageClass::SmallArms)
        {
            const float HitChance = ComputeSmallArmsHitChance(Target, *Source, Now,
                bCover, CoverSmall, bConcealed, ConcealAimMult, bThroughSmoke,
                ExposedCount, LivingCount, bHasElevatedExposed, TacticalDistM);
            const bool bSourceSniper = Source->IsSniperTeam();
            const bool bAlliedSniper = Source->GetSide() == ERiverfrontSide::Allied;
            if (HitChance < 0.999f && FMath::FRand() > HitChance)
            {
                if (bSourceSniper)
                {
                    const float Sup = RiverfrontSniperSuppressionAmount(bAlliedSniper, false);
                    Target.AddSuppressionPressure(Now, Sup, bAlliedSniper ? 2.0 : 3.2);
                    if (!bAlliedSniper)
                    {
                        Target.ApplySuppression(Now, 3.2);
                    }
                    else
                    {
                        NotifyUSSniperShotResult(*Source, false, Now);
                    }
                }
                else
                {
                    // Missed volleys still deliver suppressive pressure onto known positions!
                    Target.AddSuppressionPressure(Now, bCover ? 0.07f : (bConcealed ? 0.09f : 0.08f), 2.0);
                }
                return;
            }
            if (bSourceSniper)
            {
                const float Sup = RiverfrontSniperSuppressionAmount(bAlliedSniper, true);
                Target.AddSuppressionPressure(Now, Sup, bAlliedSniper ? 2.2 : 3.6);
                if (!bAlliedSniper)
                {
                    Target.ApplySuppression(Now, 3.6);
                }
                else
                {
                    NotifyUSSniperShotResult(*Source, true, Now);
                }
            }
        }
        // Small-arms range damage effectiveness curve (landscape metres; sniper precision rounds retain full energy across range)
        if (Source->IsInfantry() && !Source->IsSniperTeam())
        {
            float RangeMult = 1.0f;
            if (TacticalDistM <= 100.0)
            {
                RangeMult = FMath::Lerp(1.30f, 1.05f, static_cast<float>(TacticalDistM / 100.0));
            }
            else if (TacticalDistM <= 300.0)
            {
                const float T = static_cast<float>((TacticalDistM - 100.0) / 200.0);
                RangeMult = FMath::Lerp(1.05f, 0.58f, T);
            }
            else
            {
                const float T = FMath::Clamp(static_cast<float>((TacticalDistM - 300.0) / 250.0), 0.0f, 1.0f);
                RangeMult = FMath::Lerp(0.58f, 0.22f, T);
            }
            Mult *= RangeMult;
            // Taliban close-quarters lethality bonus: +15% deadlier within ~10 yards (10 m tactical)
            if (Source->IsOpforInfantry() && TacticalDistM <= 10.0)
            {
                Mult *= 1.15f;
            }
        }
        FinalDamage = FMath::Max(1, FMath::RoundToInt(Damage * Mult));
    }
    if (Source && (Target.GetUnitType() == ERiverfrontUnitType::Armor || Target.IsHumvee()) && FinalDamage > 0)
    {
        const bool bHeavyArmor = (Target.GetUnitType() == ERiverfrontUnitType::Armor);
        const bool bLightArmor = Target.IsHumvee();
        const ERiverfrontArmorArc Arc = RiverfrontComputeArmorArc(
            Target.GetActorRotation().Yaw, Target.GetGroundPosition(), Source->GetGroundPosition());
        const float ArmorMult = RiverfrontArmorDamageMultiplier(bHeavyArmor, bLightArmor, DamageClass, Arc);
        if (bHeavyArmor && DamageClass == ERiverfrontDamageClass::SmallArms && Arc == ERiverfrontArmorArc::Front)
        {
            FinalDamage = FMath::RoundToInt(FinalDamage * ArmorMult);
        }
        else
        {
            FinalDamage = FMath::Max(1, FMath::RoundToInt(FinalDamage * ArmorMult));
        }

        static double LastArmorCueAt = -10.0;
        if (Now - LastArmorCueAt > 1.8)
        {
            if (bHeavyArmor && DamageClass == ERiverfrontDamageClass::SmallArms && Arc == ERiverfrontArmorArc::Front)
            {
                EmitMeleeBark(Target.CombatAimPoint() + FVector(0.0, 0.0, 120.0),
                    TEXT("FRONT DEFLECT"), FLinearColor(0.76f, 0.86f, 0.96f, 1.0f), Now, 1.3);
                LastArmorCueAt = Now;
            }
            else if (DamageClass == ERiverfrontDamageClass::HeavyAntiArmor && Arc == ERiverfrontArmorArc::Flank)
            {
                EmitMeleeBark(Target.CombatAimPoint() + FVector(0.0, 0.0, 120.0),
                    FString::Printf(TEXT("FLANK HIT %.1fx"), ArmorMult), FLinearColor(1.0f, 0.72f, 0.25f, 1.0f), Now, 1.6);
                LastArmorCueAt = Now;
            }
            else if (DamageClass == ERiverfrontDamageClass::HeavyAntiArmor && Arc == ERiverfrontArmorArc::Rear)
            {
                EmitMeleeBark(Target.CombatAimPoint() + FVector(0.0, 0.0, 120.0),
                    FString::Printf(TEXT("REAR PEN %.1fx"), ArmorMult), FLinearColor(1.0f, 0.34f, 0.24f, 1.0f), Now, 1.8);
                LastArmorCueAt = Now;
            }
        }
    }
    const bool bDefeatedTarget = Target.TakeVolleyDamage(FinalDamage, Source, bExplosive, DamageClass);
    if (Target.IsInfantry() && Target.IsWiped())
    {
        for (ARiverfrontUnit* Gunner : Units)
        {
            if (!Gunner || !Gunner->IsSuppressingGroundOnly() || !Gunner->IsOpponent(Target)) continue;
            const FVector2D Zone = Gunner->GetSuppressTargetGround();
            if (FVector2D::Distance(Target.GetGroundPosition(), Zone) > RiverfrontSuppressRadius) continue;
            const bool bOccupied = Units.ContainsByPredicate([&](const ARiverfrontUnit* Other)
            {
                return Other && Other->IsInfantry() && !Other->IsWiped() && !Other->IsEmbarked() && Gunner->IsOpponent(*Other)
                    && Other->NearestLivingSoldierDistanceM(Zone) <= RiverfrontSuppressRadius;
            });
            if (!bOccupied) Gunner->StopSuppressionOnWipe(GetWorld()->GetTimeSeconds());
        }
    }
    ProcessHitVocalEvents(Target, Now);
    if (!bDefeatedTarget)
    {
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_DEFEATED unit=%s"), *Target.GetCallsign());
    if (Environment && IsVoiceDaemonConnected(Now))
    {
        SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
    }
    if (&Target == Selected)
    {
        Selected = nullptr;
        Notice = TEXT("Unit defeated");
    }
    else if (Selected && Source == Selected)
    {
        Notice = FString::Printf(TEXT("%s defeated"), *Target.GetCallsign());
    }
}

void ARiverfrontController::RunRPGCapture()
{
    ARiverfrontUnit* Bravo = Units[1];
    ARiverfrontUnit* Cinder = Units[5];
    if (!Bravo || !Cinder)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    static double LaunchCaptureAt = 0.0;
    static double ImpactCaptureAt = 0.0;
    if (CaptureStage == 0)
    {
        LaunchCaptureAt = 0.0;
        ImpactCaptureAt = 0.0;
        Bravo->OrderAttack(*Cinder);
        Cinder->OrderAttack(*Bravo);
        bOppositionAlerted = true;
        bLowAngle = true;
        Focus = Cinder->GetGroundPosition() * 0.52 + Bravo->GetGroundPosition() * 0.48;
        Zoom = 0.14;
        CameraYawOffset = 165.0;
        UpdateCamera(0.0f, true);
        CaptureStage = 1;
    }
    else if (CaptureStage == 1 && CaptureTime >= 1.80)
    {
        // Launch straight RPG-7 rocket from Cinder into Bravo
        LaunchGrenade(*Cinder, *Bravo, 5, Now, 12);
        LaunchCaptureAt = CaptureTime;
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= LaunchCaptureAt + 0.16)
    {
        // Mid-flight (~40% downrange): kneeling gunner + rear backblast + 3D PG-7V rocket & crisp 3D exhaust smoke trail
        Capture(TEXT("rpg-ingame-flight"));
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= LaunchCaptureAt + 0.22)
    {
        // Snap onto Bravo before impact
        bLowAngle = true;
        Focus = Bravo->GetGroundPosition();
        Zoom = 0.13;
        CameraYawOffset = 22.0;
        UpdateCamera(0.0f, true);
        CaptureStage = 4;
    }
    else if (CaptureStage == 4)
    {
        // Wait until the RPG actually impacts Bravo, then capture 0.08 s later at peak HDR fireball + shrapnel + smoke
        const bool bStillInFlight = PendingGrenades.ContainsByPredicate([Cinder](const FRiverfrontPendingGrenade& G)
        {
            return G.Kind == ERiverfrontShotKind::RPG && G.Attacker.Get() == Cinder;
        });
        if (!bStillInFlight)
        {
            ImpactCaptureAt = CaptureTime + 0.08;
            CaptureStage = 5;
        }
    }
    else if (CaptureStage == 5 && CaptureTime >= ImpactCaptureAt)
    {
        // Peak impact: HD incandescent fireball, 68 glowing radial shrapnel streaks, and thick billowing smoke on Bravo
        Capture(TEXT("rpg-ingame-impact-shrapnel"));
        CaptureStage = 6;
    }
    else if (CaptureStage == 6 && CaptureTime >= ImpactCaptureAt + 0.12)
    {
        // Snap close-up onto Cinder's kneeling RPG gunner during reload
        bLowAngle = true;
        Focus = Cinder->GetGroundPosition() + FVector2D(-2.0, 0.0);
        Zoom = 0.058;
        CameraYawOffset = 155.0;
        UpdateCamera(0.0f, true);
        CaptureStage = 7;
    }
    else if (CaptureStage == 7 && CaptureTime >= LaunchCaptureAt + 2.25)
    {
        Capture(TEXT("rpg-ingame-kneel-reload"));
        CaptureStage = 8;
    }
    else if (CaptureStage == 8 && CaptureTime >= LaunchCaptureAt + 2.45)
    {
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 9;
    }
}

void ARiverfrontController::RunCombatCapture()
{
    if (CaptureStage == 0 && CaptureTime >= 2.1)
    {
        Selected = Units[3];
        Capture(TEXT("combat-contact"));
        CaptureStage = 1;
    }
    else if (CaptureStage == 1 && CaptureTime >= 2.7)
    {
        IssueAttack(*Units[5]);
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && ShotEffects.ContainsByPredicate([](const FRiverfrontShotEffect& Shot)
    {
        return Shot.Side == ERiverfrontSide::Opfor;
    }))
    {
        Capture(TEXT("combat-return-fire"));
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && !Units[5]->IsAlive())
    {
        Capture(TEXT("combat-result"));
        CaptureStage = 4;
    }
}

void ARiverfrontController::RunSquadCapture()
{
    if (CaptureStage == 0)
    {
        Selected = Units[0];
        FocusSelected();
        UpdateCamera(0.0f, true);
        CaptureStage = 1;
    }
    else if (CaptureStage == 1 && CaptureTime >= 3.2)
    {
        Capture(TEXT("squad-idle"));
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 3.6)
    {
        Selected = Units[0];
        IssueMove({-38, -16});
        Focus.X += 4.0;
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 4.5)
    {
        if (Units[0]->IsMoving())
        {
            Capture(TEXT("squad-movement"));
        }
        CaptureStage = 4;
    }
    else if (CaptureStage == 4 && CaptureTime >= 5.15)
    {
        Selected = Units[2];
        FocusSelected();
        Focus += FVector2D(7.0, -1.0);
        Zoom = 0.30;
        CaptureStage = 5;
    }
    else if (CaptureStage == 5 && CaptureTime >= 6.35)
    {
        Selected = Units[2];
        IssueAttack(*Units[6]);
        CaptureStage = 6;
    }
    else if (CaptureStage == 6 && CaptureTime >= 7.1 && !ShotEffects.IsEmpty())
    {
        Capture(TEXT("squad-engaged"));
        const FIntVector Open = Units[2]->CountCombatPoses();
        const FIntVector Brush = Units[6]->CountCombatPoses();
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_POSTURE open_prone=%d brush_concealed=%d"), Open.X, Brush.Z);
        CaptureStage = 7;
    }
    else if (CaptureStage == 7)
    {
        const double Now = GetWorld()->GetTimeSeconds();
        if (ShotEffects.ContainsByPredicate([Now](const FRiverfrontShotEffect& Shot)
        {
            const double Age = Now - Shot.StartsAt;
            return Shot.Kind == ERiverfrontShotKind::Grenade && Shot.Side == ERiverfrontSide::Allied && Age > 0.2 && Age < 0.70;
        }))
        {
            Capture(TEXT("squad-grenade"));
            CaptureStage = 8;
        }
    }
    else if (CaptureStage == 8 && CaptureTime >= 11.7)
    {
        Selected = Units[2]->IsAlive() ? Units[2].Get() : nullptr;
        IssueMove({8.4, -28.0});
        Focus.X += 9.0;
        CaptureStage = 9;
    }
    else if (CaptureStage == 9 && Units[2]->IsAlive() && !Units[2]->IsMoving())
    {
        Selected = Units[2];
        IssueAttack(*Units[6]);
        CaptureStage = 10;
    }
    else if (CaptureStage == 10 && Units[2]->CountCombatPoses().Y > 0)
    {
        Capture(TEXT("squad-cover"));
        const FIntVector Cover = Units[2]->CountCombatPoses();
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_POSTURE cover_ducking=%d open_prone=%d"), Cover.Y, Cover.X);
        CaptureStage = 11;
    }
}

void ARiverfrontController::RunInfantryArtCapture()
{
    const bool bOpfor = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontOpforArt"));
    static constexpr int32 Reviews[] = {0, 1, 2, 3, 4, 10};
    static const TCHAR* Filenames[] = {TEXT("infantry-m4a1"), TEXT("infantry-m4a1-holo"), TEXT("infantry-m4a1-reddot"),
        TEXT("infantry-m4a1-iron"), TEXT("infantry-m249"), TEXT("infantry-grenadier")};
    if (CaptureStage >= (bOpfor ? UE_ARRAY_COUNT(RiverfrontOpforRoster) : UE_ARRAY_COUNT(Reviews)))
    {
        return;
    }
    if (bOpfor)
    {
        const auto* Unit = Units.FindByPredicate([](const ARiverfrontUnit* Search) { return Search->IsOpforInfantry(); });
        if (!Unit)
        {
            return;
        }
        Selected = *Unit;
        ReviewSoldier = CaptureStage;
    }
    else
    {
        // Hold-fire sandbox starts with just one squad per side.
        Selected = Units[IsSandboxMode() ? 0 : 2];
        ReviewSoldier = Reviews[CaptureStage];
    }
    const FVector Subject = Selected->SoldierDisplayPosition(ReviewSoldier) / 100.0;
    Focus = {Subject.X, Subject.Y};
    bLowAngle = true;
    Zoom = 0.026;
    UpdateCamera(0.0f, true);
    const double Warmup = IsSandboxMode() ? 6.0 : 1.7;
    if (CaptureTime >= Warmup + CaptureStage * 1.14)
    {
        Capture(bOpfor ? FString::Printf(TEXT("opfor-%02d"), ReviewSoldier + 1) : FString(Filenames[CaptureStage]));
        ++CaptureStage;
    }
}

void ARiverfrontController::RunHumveeCapture()
{
    if (CaptureStage == 0)
    {
        const TObjectPtr<ARiverfrontUnit>* Humvee = Units.FindByPredicate([](const ARiverfrontUnit* Unit) { return Unit->IsHumvee(); });
        if (!Humvee)
        {
            return;
        }
        Selected = *Humvee;
        FocusSelected();
        Zoom = 0.048;
        UpdateCamera(0.0f, true);
        CaptureStage = 1;
    }
    else if (CaptureStage == 1 && CaptureTime >= 1.65)
    {
        Capture(TEXT("humvee-closeup"));
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 1.90)
    {
        UpdateCamera(0.0f, true);
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 3.65)
    {
        Capture(TEXT("humvee-front-quarter"));
        CaptureStage = 4;
    }
    else if (CaptureStage == 4 && CaptureTime >= 4.20)
    {
        Zoom = 0.016;
        CaptureStage = 5;
        UpdateCamera(0.0f, true);
    }
    else if (CaptureStage == 5 && CaptureTime >= 5.70)
    {
        Capture(TEXT("humvee-turret-detail"));
        CaptureStage = 6;
    }
    else if (CaptureStage == 6 && CaptureTime >= 6.10)
    {
        Zoom = 0.048;
        CaptureStage = 7;
        IssueMove({-5.0, -13.0});
    }
    else if (CaptureStage == 7 && !Selected->IsMoving())
    {
        ARiverfrontUnit& Target = *Units[6];
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_HUMVEE_READY x=%.2f y=%.2f target_hp=%d"),
            Selected->GetGroundPosition().X, Selected->GetGroundPosition().Y, Target.GetCombat().Health);
        IssueAttack(Target);
        Focus = FMath::Lerp(Selected->GetGroundPosition(), Target.GetGroundPosition(), bCaptureGrenadeFrames ? 0.60 : 0.50);
        Zoom = bCaptureGrenadeFrames ? 0.34 : 0.28;
        HighAngle();
        CaptureStage = 8;
        UpdateCamera(0.0f, true);
    }
    else if (CaptureStage == 8)
    {
        const double Now = GetWorld()->GetTimeSeconds();
        if (PendingGrenades.ContainsByPredicate([this, Now](const FRiverfrontPendingGrenade& Grenade)
        {
            return Grenade.Attacker.Get() == Selected.Get() && Grenade.ArrivesAt - Now < 0.31;
        }))
        {
            Capture(TEXT("humvee-engagement"));
            CaptureStage = 9;
        }
    }
}
