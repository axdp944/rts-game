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
    if (Selected && Selected->IsMortar())
    {
        RequestMortarFire(Target.GetGroundPosition());
        return;
    }
    if (Selected && Selected->OrderAttack(Target))
    {
        Notice.Reset();
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_ATTACK_ORDER attacker=%s target=%s"),
            *Selected->GetCallsign(), *Target.GetCallsign());
    }
}

void ARiverfrontController::StopSelected()
{
    if (!bOperational && Selected)
    {
        bBoundOrderMode = false;
        bFragOrderMode = false;
        bSmokeOrderMode = false;
        bSuppressOrderMode = false;
        bAT4OrderMode = false;
        Selected->StopOrders();
        if (Selected->IsMortar())
        {
            CancelMortarMission();
            if (MortarMode == ERiverfrontMortarMode::Attached)
            {
                MortarSupportSquad.Reset();
            }
        }
        Notice.Reset();
    }
}

void ARiverfrontController::UnloadTransport()
{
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
    const FName LevelName = IsSandboxMode()
        ? FName(TEXT("/Game/Maps/Sandbox"))
        : (IsAfghanVillageMode() ? FName(TEXT("/Game/Maps/AfghanVillage")) : FName(TEXT("/Game/Maps/Riverfront")));
    UGameplayStatics::OpenLevel(this, LevelName);
}

void ARiverfrontController::SwitchMap()
{
    const FName TargetLevel(TEXT("/Game/Maps/Bootstrap"));
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SWITCH_MAP target=%s"), *TargetLevel.ToString());
    UGameplayStatics::OpenLevel(this, TargetLevel);
}

ARiverfrontUnit* ARiverfrontController::FindGuardTarget(const ARiverfrontUnit& Unit) const
{
    ARiverfrontUnit* Target = nullptr;
    double Closest = TNumericLimits<double>::Max();
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    for (ARiverfrontUnit* Candidate : Units)
    {
        if (!Unit.CanDirectFire(*Candidate))
        {
            continue;
        }
        // Tactical Smoke Screen breaks long-range sightlines (> 14 m) in both directions
        if (Environment && Environment->IsLineBlockedBySmoke(Unit.GetGroundPosition(), Candidate->GetGroundPosition()))
        {
            continue;
        }
        // Concealment hides non-firing infantry from auto-acquisition beyond DetectionMult * FireRange!
        if (Environment && Candidate->IsInfantry() && !Candidate->IsRecentlyFiring(Now))
        {
            ERiverfrontConcealmentType ConcType = ERiverfrontConcealmentType::TallGrass;
            float DetectMult = 1.0f;
            float UnusedAim = 1.0f;
            if (Environment->EvaluateConcealment(Candidate->GetGroundPosition(), ConcType, DetectMult, UnusedAim))
            {
                // Overhead tree copse canopy specifically degrades aircraft observation even further
                if (Unit.IsAircraft() && ConcType == ERiverfrontConcealmentType::WoodlandCopse)
                {
                    DetectMult = FMath::Min(DetectMult, 0.40f);
                }
                // Running/standing in Tall Grass reduces stealth compared to crouched/stationary ambush
                if (Candidate->IsMoving() && ConcType == ERiverfrontConcealmentType::TallGrass)
                {
                    DetectMult = FMath::Max(DetectMult, 0.85f);
                }
                const double DistM = FVector2D::Distance(Unit.GetGroundPosition(), Candidate->GetGroundPosition());
                if (DistM > Unit.GetCombatRange() * static_cast<double>(DetectMult))
                {
                    continue;
                }
            }
        }
        // The emplacement commits to aircraft first while ground troops can flank it.
        if (Unit.IsDShK() && Candidate->IsAircraft() && (!Target || !Target->IsAircraft()))
        {
            Target = Candidate;
            Closest = FVector2D::DistSquared(Unit.GetGroundPosition(), Candidate->GetGroundPosition());
            continue;
        }
        if (Unit.IsDShK() && Target && Target->IsAircraft() && !Candidate->IsAircraft())
        {
            continue;
        }
        const double Distance = FVector2D::DistSquared(Unit.GetGroundPosition(), Candidate->GetGroundPosition());
        if (Distance < Closest)
        {
            Closest = Distance;
            Target = Candidate;
        }
    }
    return Target;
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

    // 1. Patrol detection check: spot Allied units within visual range (reduced by concealment/smoke) or react to incoming fire
    if (!IsSandboxMode() && !bOppositionAlerted && !AlliedTargets.IsEmpty())
    {
        for (const ARiverfrontUnit* Sq : OpforSquads)
        {
            if ((Now - Sq->GetLastDamagedAt()) < 5.0 || Sq->IsSuppressed(Now))
            {
                bOppositionAlerted = true;
                break;
            }
            for (const ARiverfrontUnit* Allied : AlliedTargets)
            {
                const double Dist = FVector2D::Distance(Sq->GetGroundPosition(), Allied->GetGroundPosition());
                float DetMult = 1.0f;
                float UnusedAim = 1.0f;
                ERiverfrontConcealmentType ConcType = ERiverfrontConcealmentType::TallGrass;
                if (Environment->EvaluateConcealment(Allied->GetGroundPosition(), ConcType, DetMult, UnusedAim))
                {
                    DetMult = Allied->IsRecentlyFiring(Now) ? 1.0f : DetMult;
                }
                const double SpotRange = 95.0 * DetMult;
                if (Dist <= SpotRange && Environment->HasClearShot(Sq->GetGroundPosition(), Allied->GetGroundPosition())
                    && !Environment->IsLineBlockedBySmoke(Sq->GetGroundPosition(), Allied->GetGroundPosition()))
                {
                    bOppositionAlerted = true;
                    break;
                }
            }
            if (bOppositionAlerted)
            {
                break;
            }
        }
    }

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
                double BestD = 1e9;
                for (ARiverfrontUnit* Allied : AlliedTargets)
                {
                    const double D = FVector2D::Distance(Sq->GetGroundPosition(), Allied->GetGroundPosition());
                    if (D < BestD)
                    {
                        BestD = D;
                        NearestThreat = Allied;
                    }
                }
            }
            if (!NearestThreat)
            {
                continue;
            }
            const double Dist = FVector2D::Distance(Sq->GetGroundPosition(), NearestThreat->GetGroundPosition());
            if (Dist <= 185.0 || (Now - Sq->GetLastDamagedAt()) < 8.0)
            {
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
    }

    int32 FlankerCounter = 0;
    for (int32 SqIdx = 0; SqIdx < OpforSquads.Num(); ++SqIdx)
    {
        ARiverfrontUnit* Sq = OpforSquads[SqIdx];
        if (Sq->IsRenderingAid() || Sq->IsPreparingHandGrenade() || Sq->IsSuppressingFire(Now) || Sq->IsDiggingFoxhole())
        {
            continue;
        }

        // Immediate reaction if just took fire and not already reacting; otherwise evaluate every 1.6-2.3 s
        const bool bJustHit = (Sq->GetLastDamagedAt() > Sq->GetPostureChangedAt() + 0.5) && ((Now - Sq->GetLastDamagedAt()) < 2.5);
        if (!bJustHit && Now < Sq->GetNextAITickAt())
        {
            continue;
        }
        Sq->SetNextAITickAt(Now + FMath::FRandRange(1.55f, 2.25f));

        // --- UNALERTED / NO THREAT: PATROL ---
        if (!bCombatActive || !EngagedSquads.Contains(Sq))
        {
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
            double BestD = 1e9;
            for (ARiverfrontUnit* Allied : AlliedTargets)
            {
                const double D = FVector2D::Distance(Sq->GetGroundPosition(), Allied->GetGroundPosition());
                if (D < BestD)
                {
                    BestD = D;
                    Target = Allied;
                }
            }
        }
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

        // STATE 1: FALLBACK — badly mauled & exposed at close range -> pop smoke & pull back toward rear cover
        if ((FirepowerPct <= 40 || Sq->GetLivingSoldierCount() <= 2) && !bInCover && DistToTarget < 36.0)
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
        const bool bTargetVulnerable = Target->GetCombat().Health <= (Target->GetCombat().MaxHealth * 60) / 100
            || Target->IsSuppressed(Now) || Target->IsPinned(Now);
        const bool bAlreadyCharging = (Sq->GetOpforPosture() == ERiverfrontOpforPosture::ChargePosition) && (FirepowerPct >= 45);
        if ((bAlreadyCharging || (FirepowerPct >= 62 && !bPinned && DistToTarget <= 34.0 && bTargetVulnerable && !bIsBaseOfFire))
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
                Sq->SetOpforPosture(ERiverfrontOpforPosture::ChargePosition, Now);
                Sq->SetAIManeuverGoal(ChargePt);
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

void ARiverfrontController::TickCombat()
{
    const double Now = GetWorld()->GetTimeSeconds();
    ShotEffects.RemoveAll([Now](const FRiverfrontShotEffect& Shot) { return Shot.EndTime() <= Now; });
    ResolveGrenadeImpacts(Now);
    TickMortarRadio(Now);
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
    TickOpforTacticalAI(Now);

    struct FVolley
    {
        ARiverfrontUnit* Attacker;
        ARiverfrontUnit* Target;
        int32 Damage;
        int32 Grenadier;
    };

    TArray<FVolley, TInlineAllocator<9>> Volleys;
    for (ARiverfrontUnit* Unit : Units)
    {
        if (!Unit->IsAlive() || Unit->IsEmbarked() || Unit->IsMortar())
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

        // Intentional Suppressive Fire cyclic volley: saturate the 5.5 m beaten zone, pin enemy heads down behind cover!
        FVector2D SupGround = FVector2D::ZeroVector;
        ARiverfrontUnit* SupTarget = nullptr;
        if (Unit->AdvanceSuppressiveFire(Now, SupGround, SupTarget))
        {
            if (!IsSandboxMode() && Unit->GetSide() == ERiverfrontSide::Allied)
            {
                bOppositionAlerted = true;
            }
            const int32 ActiveShooters = PlaySuppressiveVolley(*Unit, SupGround, SupTarget, Now);
            if (ActiveShooters <= 0)
            {
                // Never suppress or pin any target if zero soldiers in the suppressing squad actually fired live rounds!
                continue;
            }
            const double EffRatio = FMath::Clamp(static_cast<double>(Unit->GetEffectiveFirepowerPercent()) / 100.0, 0.20, 1.0);
            const float FireVolume = FMath::Clamp(static_cast<float>(ActiveShooters) / 6.0f, 0.20f, 1.25f);
            int32 PinnedCount = 0;
            for (ARiverfrontUnit* Candidate : Units)
            {
                if (!Candidate || !Candidate->IsAlive() || Candidate->IsEmbarked() || !Unit->IsOpponent(*Candidate) || !Candidate->IsInfantry())
                {
                    continue;
                }
                const double CenterDist = FVector2D::Distance(Candidate->GetGroundPosition(), SupGround);
                const double SoldierDist = Candidate->NearestLivingSoldierDistanceM(SupGround);
                if (FMath::Min(CenterDist, SoldierDist + 0.85) <= RiverfrontSuppressRadius)
                {
                    const bool bSolidCover = Environment && (Environment->IsInDirectionalCover(Candidate->GetGroundPosition(), Unit->GetGroundPosition())
                        || Candidate->IsStackedOnBuildingWall());
                    // Solid hard cover absorbs 60% of small-arms suppression pressure so modest fire NEVER instantly pins dug-in infantry!
                    const float PressureAdd = (bSolidCover ? 0.16f : 0.42f) * FireVolume;
                    Candidate->AddSuppressionPressure(Now, PressureAdd, RiverfrontPinnedHoldDuration);
                    if (Candidate->IsPinned(Now))
                    {
                        ++PinnedCount;
                    }
                    // Volume over precision: reduced lethal damage per tick (roughly 55% total DPS vs aimed fire)
                    if (FMath::FRand() < 0.42f)
                    {
                        const int32 SupDmg = FMath::Max(1, FMath::RoundToInt(Unit->GetCombat().Damage * RiverfrontSuppressDamageMult * 0.45 * EffRatio));
                        ApplyCombatDamage(*Candidate, Unit, SupDmg, false);
                    }
                }
            }
            if (PinnedCount > 0)
            {
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SUPPRESS_TICK squad=%s pinned=%d zone=(%.1f,%.1f)"),
                    *Unit->GetCallsign(), PinnedCount, SupGround.X, SupGround.Y);
            }
            continue;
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

        Unit->AdvanceAttack(Now);
        ARiverfrontUnit* Target = Unit->GetAttackTarget();
        if (!Target)
        {
            if (Unit->IsBounding() || Unit->IsStackedOnBuildingWall())
            {
                // A bounding squad's covering fireteam or a squad stacked on a building wall lays down defensive fire on threats!
                if (!IsSandboxMode() || bSandboxAIEnabled || Unit->GetSide() == ERiverfrontSide::Allied)
                {
                    Target = FindGuardTarget(*Unit);
                }
            }
            else if (IsSandboxMode())
            {
                if (bSandboxAIEnabled)
                {
                    Target = FindGuardTarget(*Unit);
                }
            }
            else if (bOppositionAlerted && Unit->GetSide() == ERiverfrontSide::Opfor)
            {
                Target = FindGuardTarget(*Unit);
            }
        }
        if (!Target)
        {
            continue;
        }

        // Smart AI frag throw: OPFOR squads aggressively lob RGD-5 frags at close range (12-40 m tactical / 6-20 units)
        // against any nearby US infantry, and also flush covered US squads out to 30 units (60 m tactical)
        if (!bCaptureFrag && !bCaptureSmoke && Unit->GetSide() == ERiverfrontSide::Opfor && Unit->IsInfantry()
            && Target->IsInfantry() && Target->IsAlive()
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

        const int32 Damage = Unit->FireAt(*Target, Now);
        const double TargetTacticalDistM = FVector2D::Distance(Unit->GetGroundPosition(), Target->GetGroundPosition()) * RiverfrontTacticalMetresPerUnit;
        const bool bWithinLauncherRange = (Unit->GetSide() == ERiverfrontSide::Opfor) || (TargetTacticalDistM <= 350.0);
        const int32 Grenadier = !Unit->IsVehicle() && bWithinLauncherRange && (!Unit->IsMoving() || Unit->IsBounding()) && (Damage > 0 || Unit->CanDirectFire(*Target))
            ? Unit->TakeReadyGrenadier(Now, Target) : INDEX_NONE;
        if (Damage > 0 || Grenadier != INDEX_NONE)
        {
            Volleys.Add({Unit, Target, Damage, Grenadier});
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
            LaunchGrenade(*Volley.Attacker, *Volley.Target, Volley.Grenadier, Now);
        }
        if (Volley.Damage > 0)
        {
            if (Volley.Attacker->IsHumvee())
            {
                LaunchGrenade(*Volley.Attacker, *Volley.Target, 0, Now, Volley.Damage);
                for (const double Delay : {0.31, 0.62})
                {
                    PendingShots.Add({Volley.Attacker, Volley.Target, Now + Delay, Volley.Attacker->GetOrderRevision(), 0});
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

    // 1) Advance active melee duels, trigger 2v1 ground rescues, and resolve kills
    for (int32 i = ActiveMeleeDuels.Num() - 1; i >= 0; --i)
    {
        FRiverfrontMeleeDuel& Duel = ActiveMeleeDuels[i];
        ARiverfrontUnit* UA = Duel.UnitA.Get();
        ARiverfrontUnit* UB = Duel.UnitB.Get();
        ARiverfrontUnit* UR = Duel.RescuerUnit.Get();

        const bool bAValid = UA && UA->IsAlive() && !UA->IsSoldierDown(Duel.SoldierA);
        const bool bBValid = UB && UB->IsAlive() && !UB->IsSoldierDown(Duel.SoldierB);
        if (!bAValid || !bBValid)
        {
            if (UA) UA->EndSoldierMelee(Duel.SoldierA, false, FVector2D::ZeroVector, Now);
            if (UB) UB->EndSoldierMelee(Duel.SoldierB, false, FVector2D::ZeroVector, Now);
            if (UR && Duel.RescuerSoldier != INDEX_NONE) UR->EndSoldierMelee(Duel.RescuerSoldier, false, FVector2D::ZeroVector, Now);
            ActiveMeleeDuels.RemoveAtSwap(i);
            continue;
        }

        const double Z = Environment ? Environment->SurfaceZ(Duel.CenterPos) : 0.0;
        const FVector CenterCm(Duel.CenterPos.X * 100.0, Duel.CenterPos.Y * 100.0, (Z + 1.85) * 100.0);

        // Mid-fight brutal yell / swearing bark
        const double Progress = (Now - Duel.StartAt) / FMath::Max(0.1, Duel.EndAt - Duel.StartAt);
        if (!Duel.bMidBarkPlayed && Progress >= 0.42)
        {
            Duel.bMidBarkPlayed = true;
            const bool bBottomSpeaks = (Duel.Style == ERiverfrontMeleeStyle::GroundGrapple);
            ARiverfrontUnit* Speaker = bBottomSpeaks ? (Duel.bAOnBottom ? UA : UB) : (FMath::RandBool() ? UA : UB);
            EmitMeleeBark(CenterCm + FVector(0.0, 0.0, 20.0),
                PickBark(Speaker->GetSide(), 1),
                Speaker->GetSide() == ERiverfrontSide::Allied ? USColor : OpforColor, Now, 1.9);
        }

        // 2-on-1 Ground Rescue: when a soldier is fighting hand-to-hand on the ground, a nearby teammate rushes in!
        if (Duel.Style == ERiverfrontMeleeStyle::GroundGrapple
            && Duel.RescuerSoldier == INDEX_NONE
            && (Now - Duel.StartAt) >= 0.45)
        {
            ARiverfrontUnit* VictimUnit = Duel.bAOnBottom ? UA : UB;
            ARiverfrontUnit* AttackerUnit = Duel.bAOnBottom ? UB : UA;
            const int32 AttackerIdx = Duel.bAOnBottom ? Duel.SoldierB : Duel.SoldierA;

            ARiverfrontUnit* BestUnit = nullptr;
            int32 BestSoldier = INDEX_NONE;
            double BestDist = 7.5; // within 15 m tactical
            for (ARiverfrontUnit* Cand : Units)
            {
                if (!Cand || !Cand->IsAlive() || Cand->IsEmbarked() || !Cand->IsInfantry()
                    || Cand->GetSide() != VictimUnit->GetSide())
                {
                    continue;
                }
                for (int32 S = 0; S < Cand->GetSoldierCount(); ++S)
                {
                    if (Cand->IsSoldierDown(S) || Cand->IsSoldierInMelee(S) || Cand->IsSoldierMedicBusy(S))
                    {
                        continue;
                    }
                    const double D = FVector2D::Distance(Cand->GetSoldierWorldPos2D(S), Duel.CenterPos);
                    if (D < BestDist)
                    {
                        BestDist = D;
                        BestUnit = Cand;
                        BestSoldier = S;
                    }
                }
            }

            if (BestUnit && BestSoldier != INDEX_NONE)
            {
                const int32 StyleRoll = FMath::RandHelper(3);
                const ERiverfrontMeleeRescueStyle RStyle = (StyleRoll == 0)
                    ? ERiverfrontMeleeRescueStyle::SidearmExecution
                    : ((StyleRoll == 1) ? ERiverfrontMeleeRescueStyle::ButtstockCrush : ERiverfrontMeleeRescueStyle::KBarBackstab);

                const FVector2D AttPos = AttackerUnit->GetSoldierWorldPos2D(AttackerIdx);
                FVector2D ApproachDir = (BestUnit->GetSoldierWorldPos2D(BestSoldier) - AttPos).GetSafeNormal();
                if (ApproachDir.IsNearlyZero()) ApproachDir = FVector2D(0.0, 1.0);
                const FVector2D RescueSpot = AttPos + ApproachDir * 0.78;
                const FVector2D ToAtt = (AttPos - RescueSpot).GetSafeNormal();
                const double RescueYaw = FVector(ToAtt.X, ToAtt.Y, 0.0).Rotation().Yaw;
                const double RescueDur = 1.95;

                Duel.RescuerUnit = BestUnit;
                Duel.RescuerSoldier = BestSoldier;
                Duel.RescueStyle = RStyle;
                Duel.RescueStartAt = Now;
                Duel.EndAt = Now + RescueDur;
                Duel.bAWins = Duel.bAOnBottom; // Rescuer saves the pinned teammate!
                UA->UpdateSoldierMeleeWinner(Duel.SoldierA, Duel.bAWins);
                UB->UpdateSoldierMeleeWinner(Duel.SoldierB, !Duel.bAWins);
                BestUnit->StartSoldierMeleeRescue(BestSoldier, RStyle, RescueSpot, RescueYaw, Now, RescueDur);

                EmitMeleeBark(CenterCm + FVector(0.0, 0.0, 48.0),
                    PickBark(BestUnit->GetSide(), 2), RescueColor, Now, 2.0);
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MELEE_RESCUE rescuer=%s[%d] style=%d saved=%s"),
                    *BestUnit->GetCallsign(), BestSoldier, static_cast<int32>(RStyle), *VictimUnit->GetCallsign());
            }
        }

        // Rescue lethal strike impact frame (point-blank M9 headshot / buttstock skull smash / KA-BAR backstab)
        if (Duel.RescuerSoldier != INDEX_NONE && UR && UR->IsAlive() && !UR->IsSoldierDown(Duel.RescuerSoldier)
            && !Duel.bRescueImpactPlayed)
        {
            const double RescuePhase = (Now - Duel.RescueStartAt) / FMath::Max(0.1, Duel.EndAt - Duel.RescueStartAt);
            if (RescuePhase >= 0.72)
            {
                Duel.bRescueImpactPlayed = true;
                const FVector AttackerHeadCm(Duel.CenterPos.X * 100.0, Duel.CenterPos.Y * 100.0, (Z + 0.55) * 100.0);
                if (Duel.RescueStyle == ERiverfrontMeleeRescueStyle::SidearmExecution)
                {
                    const FVector2D RPos = UR->GetSoldierWorldPos2D(Duel.RescuerSoldier);
                    const FVector PistolMuzzleCm(RPos.X * 100.0, RPos.Y * 100.0, (Z + 1.15) * 100.0);
                    FRiverfrontShotEffect PistolShot;
                    PistolShot.Muzzle = PistolMuzzleCm;
                    PistolShot.Impact = AttackerHeadCm;
                    PistolShot.StartsAt = Now;
                    PistolShot.Side = UR->GetSide();
                    PistolShot.Kind = ERiverfrontShotKind::Rifle;
                    PistolShot.bIsTracer = true;
                    ShotEffects.Add(PistolShot);
                    PlaySpatialTake(CarbineFireSounds, LastM4Sound, PistolMuzzleCm, 0.92f, WeaponAttenuation);
                    EmitMeleeBark(CenterCm + FVector(0.0, 0.0, 32.0), TEXT("BLAM! FUCKER'S DONE!"), RescueColor, Now, 1.8);
                }
                else if (Duel.RescueStyle == ERiverfrontMeleeRescueStyle::ButtstockCrush)
                {
                    EmitMeleeBark(CenterCm + FVector(0.0, 0.0, 32.0), TEXT("CRACK! STAY DOWN, BITCH!"), RescueColor, Now, 1.8);
                }
                else
                {
                    EmitMeleeBark(CenterCm + FVector(0.0, 0.0, 32.0), TEXT("KA-BAR IN HIS BACK! DIE!"), RescueColor, Now, 1.8);
                }
                TriggerCameraShake(AttackerHeadCm, 0.14f);
            }
        }

        // Resolve duel kill
        if (Now >= Duel.EndAt)
        {
            const FVector2D DirAB = (UB->GetSoldierWorldPos2D(Duel.SoldierB) - UA->GetSoldierWorldPos2D(Duel.SoldierA)).GetSafeNormal();
            const FVector2D Knock = DirAB.IsNearlyZero() ? FVector2D(1.0, 0.0) : DirAB;
            ARiverfrontUnit* Loser = Duel.bAWins ? UB : UA;
            UA->EndSoldierMelee(Duel.SoldierA, !Duel.bAWins, -Knock, Now);
            UB->EndSoldierMelee(Duel.SoldierB, Duel.bAWins, Knock, Now);
            if (UR && Duel.RescuerSoldier != INDEX_NONE)
            {
                UR->EndSoldierMelee(Duel.RescuerSoldier, false, FVector2D::ZeroVector, Now);
            }
            EmitMeleeBark(CenterCm + FVector(0.0, 0.0, 14.0),
                PickBark(Loser->GetSide(), 3), ScreamColor, Now, 1.9);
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
                if (UA->IsSoldierDown(SA) || UA->IsSoldierInMelee(SA) || UA->IsSoldierMedicBusy(SA))
                {
                    continue;
                }
                const FVector2D PosA = UA->GetSoldierWorldPos2D(SA);
                int32 BestB = INDEX_NONE;
                double BestDist = 3.8; // within ~7.6 m tactical triggers immediate hand-to-hand lunge
                for (int32 SB = 0; SB < UB->GetSoldierCount(); ++SB)
                {
                    if (UB->IsSoldierDown(SB) || UB->IsSoldierInMelee(SB) || UB->IsSoldierMedicBusy(SB))
                    {
                        continue;
                    }
                    const double D = FVector2D::Distance(PosA, UB->GetSoldierWorldPos2D(SB));
                    if (D < BestDist)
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
                FVector2D Dir = (PosB - PosA).GetSafeNormal();
                if (Dir.IsNearlyZero()) Dir = FVector2D(1.0, 0.0);
                const FVector2D Mid = (PosA + PosB) * 0.5;

                // Roll brutal melee style (32% GroundGrapple so ground fights & 2v1 rescues happen regularly!)
                const float StyleRoll = FMath::FRand();
                ERiverfrontMeleeStyle Style = ERiverfrontMeleeStyle::KnifeSlash;
                if (StyleRoll < 0.32f) Style = ERiverfrontMeleeStyle::GroundGrapple;
                else if (StyleRoll < 0.52f) Style = ERiverfrontMeleeStyle::KnifeSlash;
                else if (StyleRoll < 0.70f) Style = ERiverfrontMeleeStyle::RifleButtSmash;
                else if (StyleRoll < 0.85f) Style = ERiverfrontMeleeStyle::BayonetThrust;
                else Style = ERiverfrontMeleeStyle::BrassKnuckleBrawl;

                const bool bGround = (Style == ERiverfrontMeleeStyle::GroundGrapple);
                const double Sep = bGround ? 0.18 : 0.34;
                const FVector2D SpotA = Mid - Dir * Sep;
                const FVector2D SpotB = Mid + Dir * Sep;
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
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MELEE_START A=%s[%d] B=%s[%d] style=%d ground=%d"),
                    *UA->GetCallsign(), SA, *UB->GetCallsign(), BestB, static_cast<int32>(Style), bGround ? 1 : 0);
            }
        }
    }
}

void ARiverfrontController::ApplyCombatDamage(ARiverfrontUnit& Target, const ARiverfrontUnit* Source, int32 Damage,
    bool bExplosive, ERiverfrontDamageClass DamageClass)
{
    int32 FinalDamage = Damage;
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    if (bExplosive && Target.IsInfantry())
    {
        float BlastMult = 1.0f;
        if (Target.IsBounding())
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
            if (Environment->EvaluateCover(Target.GetGroundPosition(), SrcPos, CoverType, UnusedSmall, CoverBlast) && CoverBlast < 0.99f)
            {
                BlastMult *= CoverBlast;
                Target.MarkCoverCue(Now, CoverType, FMath::RoundToInt((1.0f - CoverBlast) * 100.0f));
            }
            else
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
        const FVector2D SrcPos = Source->GetGroundPosition();
        ERiverfrontCoverType CoverType = ERiverfrontCoverType::JerseyWall;
        float CoverSmall = 1.0f;
        float UnusedBlast = 1.0f;
        bool bCover = Environment->EvaluateCover(Target.GetGroundPosition(), SrcPos, CoverType, CoverSmall, UnusedBlast);
        if (!bCover && Target.IsBounding())
        {
            bCover = Environment->EvaluateCover(Target.GetTeamAnchor(Target.GetCoveringTeam()), SrcPos, CoverType, CoverSmall, UnusedBlast);
        }
        float Mult = 1.0f;
        if (Target.IsBounding() && bCover)
        {
            Mult = FMath::Min(0.40f, CoverSmall * 0.72f);
        }
        else if (bCover)
        {
            Mult = CoverSmall;
        }
        else if (Target.IsBounding())
        {
            Mult = 0.60f;
        }
        if (bCover)
        {
            Target.MarkCoverCue(Now, CoverType, FMath::RoundToInt((1.0f - CoverSmall) * 100.0f));
        }
        else
        {
            // Concealment degrades enemy aimed small-arms fire even when firing blindly into foliage/smoke (does NOT stop bullets!)
            ERiverfrontConcealmentType ConcType = ERiverfrontConcealmentType::TallGrass;
            float UnusedDet = 1.0f;
            float AimMult = 1.0f;
            if (Environment->EvaluateConcealment(Target.GetGroundPosition(), ConcType, UnusedDet, AimMult))
            {
                Mult *= Target.IsRecentlyFiring(Now) ? FMath::Lerp(AimMult, 1.0f, 0.35f) : AimMult;
            }
        }
        // Small-arms range accuracy & effectiveness curve (2 tactical metres per world unit):
        //   <= 100 m: high close-quarters lethality
        //   100-300 m: ideal engagement range
        //   300-550 m: long-range harassing fire with very low hit probability
        if (Source->IsInfantry())
        {
            const double TacticalDistM = FVector2D::Distance(SrcPos, Target.GetGroundPosition()) * RiverfrontTacticalMetresPerUnit;
            float RangeMult = 1.0f;
            float HitChance = 1.0f;
            if (TacticalDistM <= 100.0)
            {
                RangeMult = FMath::Lerp(1.30f, 1.05f, static_cast<float>(TacticalDistM / 100.0));
                HitChance = 1.0f;
            }
            else if (TacticalDistM <= 300.0)
            {
                const float T = static_cast<float>((TacticalDistM - 100.0) / 200.0);
                RangeMult = FMath::Lerp(1.05f, 0.58f, T);
                HitChance = FMath::Lerp(0.95f, 0.72f, T);
            }
            else
            {
                const float T = FMath::Clamp(static_cast<float>((TacticalDistM - 300.0) / 250.0), 0.0f, 1.0f);
                RangeMult = FMath::Lerp(0.58f, 0.22f, T);
                HitChance = FMath::Lerp(0.65f, 0.16f, T);
            }
            if (HitChance < 0.999f && FMath::FRand() > HitChance)
            {
                return;
            }
            Mult *= RangeMult;
            // Taliban close-quarters lethality bonus: +15% deadlier within ~10 yards (10 m tactical)
            if (Source->IsOpforInfantry() && TacticalDistM <= 10.0)
            {
                Mult *= 1.15f;
            }
        }
        // Suppressed infantry in the open drop prone: after the brief initial reaction delay (0.85 s),
        // incoming rounds suffer reduced accuracy against the lower prone silhouette (damage stays normalized during the initial drop)
        if (!bCover && Target.IsSuppressedProneReady(Now))
        {
            Mult *= 0.65f;
        }
        FinalDamage = FMath::Max(1, FMath::RoundToInt(Damage * Mult));
    }
    if (!Target.TakeVolleyDamage(FinalDamage, Source, bExplosive, DamageClass))
    {
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_DEFEATED unit=%s"), *Target.GetCallsign());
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

void ARiverfrontController::RunBlackHawkCapture()
{
    auto Found = Units.FindByPredicate([](const ARiverfrontUnit* Unit) { return Unit->IsBlackHawk(); });
    ARiverfrontUnit* Chalk = Found ? Found->Get() : nullptr;
    if (!Chalk || !Chalk->IsBlackHawk())
    {
        return;
    }
    if (CaptureStage == 0)
    {
        Selected = Chalk;
        bLowAngle = true;
        Focus = Chalk->GetGroundPosition();
        Zoom = 0.16;
        CameraYawOffset = 35.0;
        UpdateCamera(0.0f, true);
        CaptureStage = 1;
    }
    else if (CaptureStage == 1 && CaptureTime >= 2.2)
    {
        Capture(TEXT("blackhawk-ingame-hover"));
        // Order Alpha to board Chalk 1 so we also capture landing + sliding doors open!
        Chalk->OrderEmbark(*Units[0]);
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 5.2)
    {
        Capture(TEXT("blackhawk-ingame-doors-open"));
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 3;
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
        Selected = Units[2];
        ReviewSoldier = Reviews[CaptureStage];
    }
    const FVector Subject = Selected->SoldierDisplayPosition(ReviewSoldier) / 100.0;
    Focus = {Subject.X, Subject.Y};
    bLowAngle = true;
    Zoom = 0.026;
    UpdateCamera(0.0f, true);
    if (CaptureTime >= 1.7 + CaptureStage * 1.14)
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
