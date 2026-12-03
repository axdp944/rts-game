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
    const FName LevelName = IsSandboxMode() ? FName(TEXT("/Game/Maps/Sandbox")) : FName(TEXT("/Game/Maps/Riverfront"));
    UGameplayStatics::OpenLevel(this, LevelName);
}

void ARiverfrontController::SwitchMap()
{
    const FName TargetLevel = IsSandboxMode() ? FName(TEXT("/Game/Maps/Riverfront")) : FName(TEXT("/Game/Maps/Sandbox"));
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

void ARiverfrontController::TickCombat()
{
    const double Now = GetWorld()->GetTimeSeconds();
    ShotEffects.RemoveAll([Now](const FRiverfrontShotEffect& Shot) { return Shot.EndTime() <= Now; });
    ResolveGrenadeImpacts(Now);
    TickMortarRadio(Now);
    UpdateCombatPresentation(Now);

    if (bEncounterEnded)
    {
        return;
    }
    UpdateMortarMission(Now);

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
            PlaySuppressiveVolley(*Unit, SupGround, SupTarget, Now);
            const double EffRatio = FMath::Clamp(static_cast<double>(Unit->GetEffectiveFirepowerPercent()) / 100.0, 0.20, 1.0);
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
                    Candidate->ApplyHeavySuppression(Now, RiverfrontPinnedHoldDuration);
                    ++PinnedCount;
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
        if (Unit->IsSuppressingFire(Now) || Unit->IsSuppressReloading(Now))
        {
            continue;
        }

        Unit->AdvanceAttack(Now);
        ARiverfrontUnit* Target = Unit->GetAttackTarget();
        if (!Target)
        {
            if (Unit->IsBounding())
            {
                // A bounding squad's stationary covering fireteam lays down live overwatch fire on threats along the lane!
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

        // Smart AI frag throw: OPFOR squads occasionally lob an RGD-5 to flush Allied infantry dug in behind cover at 12-30 m
        if (!bCaptureFrag && !bCaptureSmoke && Unit->GetSide() == ERiverfrontSide::Opfor && Unit->IsInfantry()
            && Target->IsInfantry() && Target->IsAlive()
            && !Unit->IsMoving() && !Unit->IsBounding() && !Unit->IsRenderingAid()
            && Unit->CanThrowHandGrenadeNow(Now) && Now >= Unit->GetNextAIFragCheckAt())
        {
            Unit->SetNextAIFragCheckAt(Now + FMath::FRandRange(3.2f, 5.4f));
            const double Dist = FVector2D::Distance(Unit->GetGroundPosition(), Target->GetGroundPosition());
            if (Dist >= 12.0 && Dist <= 30.0
                && Environment && Environment->IsInDirectionalCover(Target->GetGroundPosition(), Unit->GetGroundPosition()))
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
                if (!bFriendlyDangerClose && FMath::FRand() < 0.38f)
                {
                    FString UnusedReason;
                    Unit->OrderThrowHandGrenade(Target->GetGroundPosition(), Now, UnusedReason);
                }
            }
        }

        const int32 Damage = Unit->FireAt(*Target, Now);
        const int32 Grenadier = !Unit->IsVehicle() && (!Unit->IsMoving() || Unit->IsBounding()) && (Damage > 0 || Unit->CanDirectFire(*Target))
            ? Unit->TakeReadyGrenadier(Now) : INDEX_NONE;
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

    if (!IsSandboxMode() && (GetActiveCount(ERiverfrontSide::Allied) == 0 || GetActiveCount(ERiverfrontSide::Opfor) == 0))
    {
        bEncounterEnded = true;
        CancelMortarMission();
        PendingShots.Reset();
        PendingBulletImpacts.Reset();
        SpeakingSquad.Reset();
        for (ARiverfrontUnit* Unit : Units)
        {
            Unit->StopOrders();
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
