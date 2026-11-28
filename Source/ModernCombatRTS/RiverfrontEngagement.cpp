#include "RiverfrontGame.h"

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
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

void ARiverfrontController::RestartEncounter()
{
    UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/Riverfront")));
}

ARiverfrontUnit* ARiverfrontController::FindGuardTarget(const ARiverfrontUnit& Unit) const
{
    ARiverfrontUnit* Target = nullptr;
    double Closest = TNumericLimits<double>::Max();
    for (ARiverfrontUnit* Candidate : Units)
    {
        if (!Unit.CanDirectFire(*Candidate))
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
        if (!Unit->IsAlive() || Unit->IsMortar())
        {
            continue;
        }

        Unit->AdvanceAttack(Now);
        ARiverfrontUnit* Target = Unit->GetAttackTarget();
        if (!Target && bOppositionAlerted && Unit->GetSide() == ERiverfrontSide::Opfor)
        {
            Target = FindGuardTarget(*Unit);
        }
        if (!Target)
        {
            continue;
        }
        const int32 Damage = Unit->FireAt(*Target, Now);
        const int32 Grenadier = !Unit->IsVehicle() && !Unit->IsMoving() && (Damage > 0 || Unit->CanDirectFire(*Target))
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
        bOppositionAlerted |= bAllied;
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
            ApplyCombatDamage(*Volley.Target, Volley.Attacker, Volley.Damage);
        }
    }

    if (GetActiveCount(ERiverfrontSide::Allied) == 0 || GetActiveCount(ERiverfrontSide::Opfor) == 0)
    {
        bEncounterEnded = true;
        CancelMortarMission();
        PendingShots.Reset();
        SpeakingSquad.Reset();
        for (ARiverfrontUnit* Unit : Units)
        {
            Unit->StopOrders();
        }
    }
}

void ARiverfrontController::ApplyCombatDamage(ARiverfrontUnit& Target, const ARiverfrontUnit* Source, int32 Damage)
{
    if (!Target.TakeVolleyDamage(Damage, Source))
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
