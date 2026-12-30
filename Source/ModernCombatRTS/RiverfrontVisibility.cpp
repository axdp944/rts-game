#include "RiverfrontVisibility.h"
#include "RiverfrontGame.h"
#include "Engine/World.h"

namespace
{
double SightMetres(const ARiverfrontUnit& Observer)
{
    if (Observer.IsApache()) return 650;
    if (Observer.IsAircraft()) return 450;
    if (Observer.IsDShK()) return 275;
    if (Observer.IsTechnical()) return 250;
    if (Observer.IsHumvee()) return 400;
    if (Observer.IsVehicle()) return 500;
    if (Observer.IsSniperTeam())
    {
        return Observer.GetSide() == ERiverfrontSide::Allied
            ? (Observer.HasLivingSpotter() ? 620.0 : 460.0)
            : (Observer.HasLivingSpotter() ? 480.0 : 340.0);
    }
    return Observer.GetSide() == ERiverfrontSide::Allied ? 350 : 200;
}

double ObserverHeight(const ARiverfrontUnit& Unit, const ARiverfrontEnvironment& Environment)
{
    if (Unit.IsAircraft())
    {
        return FMath::Max(12.0, Unit.GetActorLocation().Z / 100.0 - Environment.SurfaceZ(Unit.GetGroundPosition()));
    }
    if (Unit.IsGarrisoned()) return Unit.GetHouseFloor()*3.1 + 1.65;
    return Unit.IsVehicle() ? 2.2 : 1.65;
}

void MergeReport(FRiverfrontIntelContact& Known, const FRiverfrontIntelContact& Report)
{
    if (Report.LastSeenAt > Known.LastSeenAt ||
        (Report.LastSeenAt == Known.LastSeenAt && Report.State == ERiverfrontContact::Spotted
            && (Known.State != ERiverfrontContact::Spotted || !Report.bThermal)))
    {
        Known = Report;
    }
}
}

bool ARiverfrontController::PersonallySpots(const ARiverfrontUnit& Observer, const ARiverfrontUnit& Target) const
{
    const auto* Row = Observations.Find(&Observer);
    const auto* Pair = Row ? Row->Find(&Target) : nullptr;
    return Pair && Pair->Contact.State == ERiverfrontContact::Spotted;
}

void ARiverfrontController::ReactToReports(ARiverfrontUnit& Observer, double Now)
{
    const bool bOpfor = Observer.GetSide() == ERiverfrontSide::Opfor;
    const auto& Shared = bOpfor ? OpforIntel : EnemyIntel;
    FRiverfrontIntelContact Best;
    const ARiverfrontUnit* SourceContact = nullptr;
    for (const auto& Item : Shared)
    {
        if (Item.Key.IsValid() && !Item.Key->IsWiped() && Item.Value.IsFresh(Now) && Item.Value.LastSeenAt > Best.LastSeenAt)
        {
            Best = Item.Value;
            SourceContact = Item.Key.Get();
        }
    }
    if (const auto* Row = Observations.Find(&Observer))
    {
        for (const auto& Item : *Row)
        {
            if (Item.Key.IsValid() && !Item.Key->IsWiped() && Item.Value.Contact.IsFresh(Now) && Item.Value.Contact.LastSeenAt > Best.LastSeenAt)
            {
                Best = Item.Value.Contact;
                SourceContact = Item.Key.Get();
            }
        }
    }
    if (!Best.IsFresh(Now) || Observer.IsPreparingSmokeGrenade()) return;
    const FVector2D Origin = Observer.GetGroundPosition();
    const FVector2D Delta = Best.LastKnownPos - Origin;
    const double Distance = Delta.Size();
    if (Observer.IsSuppressed(Now) && Best.CanSuppress(Now) && Distance > 12 && Observer.CanThrowSmokeGrenadeNow(Now)
        && !Environment->IsInDirectionalCover(Origin, Best.LastKnownPos)
        && !Environment->IsLineBlockedBySmoke(Origin, Best.LastKnownPos))
    {
        FString Reason;
        const double ScreenDistance = FMath::Min(18.0, Distance - 3.0);
        if (Observer.OrderThrowSmokeGrenade(Origin + Delta.GetSafeNormal() * ScreenDistance, Now, Reason, true)) return;
        if (Environment->IsVisibilityQA() && !Reason.IsEmpty() && FMath::Frac(Now) < 0.03)
            UE_LOG(LogTemp, Display, TEXT("VisibilityQA smoke declined %s"), *Reason);
    }
    if (Observer.IsMoving()) return;
    if (Observer.IsSuppressed(Now) && !Observer.IsPinned(Now)
        && !Environment->IsInDirectionalCover(Origin, Best.LastKnownPos))
    {
        const auto Shelter = Environment->FindInfantryShelter(Origin, Delta.GetSafeNormal());
        if (Shelter.Kind == ERiverfrontShelter::Cover && FVector2D::Distance(Origin, Shelter.Position) > 1
            && FVector2D::Distance(Origin, Shelter.Position) <= 7.5 && Observer.OrderMove(Shelter.Position)) return;
    }
    if (Observer.IsSuppressingFire(Now)) return;
    const bool bBeyondRifles = bOpfor && Distance > Observer.GetCombat().Range;
    const bool bProtected = bBeyondRifles && Environment->IsInDirectionalCover(Origin, Best.LastKnownPos);
    const bool bWithdraw = Observer.GetMorale() < 0.4f || Observer.IsSuppressed(Now);
    if (bBeyondRifles && !bProtected && !Observer.IsPinned(Now) && Best.CanSuppress(Now)
        && (bWithdraw || Observer.IsSuppressReloading(Now)))
    {
        const double Step = bWithdraw ? -16.0 : Distance - (Observer.GetCombat().Range - 10.0);
        const FVector2D Goal = Origin + Delta.GetSafeNormal() * Step;
        if (Observer.OrderMove(Goal))
        {
            Observer.SetOpforPosture(bWithdraw ? ERiverfrontOpforPosture::Fallback : ERiverfrontOpforPosture::Assault, Now);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_RANGE_MOVE squad=%s distance=%.1f step=%.1f"), *Observer.GetCallsign(), Distance, Step);
            return;
        }
    }
    if (Best.CanSuppress(Now) && Observer.CanSuppressiveFireNow(Now) && Distance <= RiverfrontSuppressMaxRange
        && Observer.AllowsFire(Now, Distance * RiverfrontTacticalMetresPerUnit))
    {
        for (const ARiverfrontUnit* Friendly : Units)
        {
            if (Friendly && Friendly->IsAlive() && !Observer.IsOpponent(*Friendly)
                && FVector2D::Distance(Friendly->GetGroundPosition(), Best.LastKnownPos) <= RiverfrontSuppressRadius + 2) return;
        }
        FString Reason;
        if (Observer.OrderSuppressiveFire(Best.LastKnownPos, nullptr, Now, Reason, true))
        {
            Observer.SetReportFireEnd(Best.LastSeenAt + 10, SourceContact, true);
            if (SourceContact)
            {
                // Another observer's visual report grants an area, never a personal sightline.
                if (Best.State == ERiverfrontContact::Spotted) Best.State = ERiverfrontContact::Lost;
                Observer.RefreshSuppression(*SourceContact, Best, Now);
                if (bBeyondRifles && PersonallySpots(Observer, *SourceContact))
                    Observer.SetReportFireEnd(Now + RiverfrontSuppressDuration, SourceContact, true);
            }
            return;
        }
    }
    if (bProtected && (Observer.IsSuppressReloading(Now) || Observer.IsSuppressed(Now))) return;
    if (bOpfor && Distance > 20 && !Observer.IsPinned(Now) && Observer.GetAttackPosture() != ERiverfrontAttackPosture::Stealth)
    {
        Observer.OrderMove(Origin + Delta.GetSafeNormal() * (bWithdraw ? -16.0 : FMath::Min(25.0, Distance - 15)));
    }
}

void ARiverfrontController::UpdateFogOfWar(double Now)
{
    if (!Environment || Now - LastObservationAt < 0.1) return;
    const double Dt = LastObservationAt < 0 ? 0.0 : FMath::Clamp(Now - LastObservationAt, 0.0, 0.25);
    LastObservationAt = Now;
    for (auto It = Observations.CreateIterator(); It; ++It)
    {
        if (!It.Key().IsValid()) It.RemoveCurrent();
    }
    for (auto It = OpforIntel.CreateIterator(); It; ++It)
    {
        if (!It.Value().IsFresh(Now)) It.RemoveCurrent();
    }
    for (auto It = EnemyIntel.CreateIterator(); It; ++It)
    {
        if (!It.Value().IsFresh(Now)) It.RemoveCurrent();
    }
    for (auto It = DelayedReports.CreateIterator(); It; ++It)
    {
        if (!It->Target.IsValid() || Now >= It->Intel.LastSeenAt + 30)
        {
            if (It->Target.IsValid() && !It->Target->IsWiped())
            {
                if (Environment->IsVisibilityQA())
                {
                    UE_LOG(LogTemp, Display, TEXT("VisibilityQA report age=%.2f"), Now - It->Intel.LastSeenAt);
                }
                MergeReport(OpforIntel.FindOrAdd(It->Target), It->Intel);
            }
            It.RemoveCurrent();
        }
    }

    FString Scenario;
    if (Environment->IsVisibilityQA()) FParse::Value(FCommandLine::Get(), TEXT("VisibilityCase="), Scenario);
    static const bool bValleyPatrol = FParse::Param(FCommandLine::Get(), TEXT("ValleyPatrol"));
    if (bValleyPatrol && Environment->IsNaturalValley() && !Environment->IsVisibilityQA() && Units.Num() == 4)
    {
        if (Now >= 32 && Now - Dt < 32)
        {
            for (int32 i = 0; i < 2; ++i)
            {
                if (Units[i]->IsWiped()) continue;
                SetSingleSelection(Units[i]);
                IssueMove(FVector2D(-148, i ? -55 : 20));
            }
        }
        if (FMath::Frac(Now) < 0.1)
        {
            for (const auto& Squad : Units)
            {
                UE_LOG(LogTemp, Display, TEXT("ValleyPatrol t=%.1f unit=%s x=%.1f y=%.1f living=%d pressure=%.2f morale=%.2f area=%d moving=%d"),
                    Now, *Squad->GetCallsign(), Squad->GetGroundPosition().X, Squad->GetGroundPosition().Y,
                    Squad->GetLivingSoldierCount(), Squad->GetSuppressionPressure(), Squad->GetMorale(), Squad->IsSuppressingFire(Now), Squad->IsMoving());
            }
        }
    }
    if ((Scenario == TEXT("RangeClose") || Scenario == TEXT("RangeCover")) && Selected && Units.Num() == 2)
    {
        auto& Red = *Units[1];
        if (Now - Selected->ShotTime() >= 2) Selected->RecordShot(Now);
        const double Range = FVector2D::Distance(Selected->GetGroundPosition(), Red.GetGroundPosition());
        if (FMath::Frac(Now) < 0.1)
        {
            UE_LOG(LogTemp, Display, TEXT("VisibilityQA range t=%.1f distance=%.1f personal=%d direct=%d area=%d moving=%d covered=%d"),
                Now, Range, PersonallySpots(Red, *Selected), IsTargetVisibleToUnit(Red, *Selected, Now),
                Red.IsSuppressingFire(Now), Red.IsMoving(), Environment->IsInDirectionalCover(Red.GetGroundPosition(), Selected->GetGroundPosition()));
        }
    }
    if (Scenario == TEXT("HouseCombat") && Selected && Units.Num() == 4 && Now >= 12 && Now-Dt<12)
    {
        UE_LOG(LogTemp, Display, TEXT("HOUSE_LIVE floor0=%.2f floor1=%.2f roof=%.2f allied=%.2f held=%d"),
            Units[1]->ShotTime(),Units[2]->ShotTime(),Units[3]->ShotTime(),Selected->ShotTime(),Units[1]->IsGarrisoned()+Units[2]->IsGarrisoned()+Units[3]->IsGarrisoned());
    }
    // Exercise actual 40 mm launch/trace after sampling the unmodified live firefight.
    if (Scenario == TEXT("HouseCombat") && Selected && Units.Num() == 4 && Now >= 13 && Now-Dt<13)
    {
        if (auto* H = Environment->HouseAt(Focus))
        {
            for (int I : {2,3})
            {
                const int Before = PendingGrenades.Num();
                LaunchGrenade(*Selected,*Units[I],I == 2 ? 5 : 10,Now,1);
                if (PendingGrenades.Num() == Before) continue;
                const FVector Impact = PendingGrenades.Last().Impact / 100.;
                UE_LOG(LogTemp,Display,TEXT("HOUSE_AIM level=%d section=%d z=%.2f"),I,H->SectionAt(Impact),Impact.Z-H->Base);
            }
        }
    }
    if (Scenario == TEXT("House") && Selected && Units.Num() == 4)
    {
        auto At = [&](double Time){ return Now >= Time && Now - Dt < Time; };
        if (auto* H = Environment->HouseAt(Focus))
        {
            const FVector Origin(H->Center,H->Base);
            if (At(2) || At(9))
            {
                ERiverfrontCoverType Type;
                float Small, Blast;
                Environment->EvaluateCover(Focus,Selected->GetGroundPosition(),Type,Small,Blast);
                double T = 1;
                FVector Normal;
                const bool Solid = H->Trace(Origin+FVector(-12,1.45,1.4),Origin+FVector(0,1.45,1.4),T,Normal);
                UE_LOG(LogTemp,Display,TEXT("HOUSE_TEST t=%d small=%.2f blast=%.2f solid=%d"),int32(Now),Small,Blast,Solid);
            }
            if (At(2))
            {
                int32 Open = 0;
                for (double Height : {1.45,4.55,7.38})
                for (FVector Dir : {FVector(1,0,0),FVector(-1,0,0),FVector(0,1,0),FVector(0,-1,0)})
                {
                    double T = 1;
                    FVector Normal;
                    const FVector Start = Origin + FVector(0,0,Height) + (Dir.Y < 0 && Height < 3 ? FVector(4,0,0) : FVector::ZeroVector);
                    Open += !H->Trace(Start, Start+Dir*12,T,Normal);
                }
                double DoorT = 1;
                FVector DoorN;
                const bool Door = H->Trace(Origin+FVector(0,0,1.45),Origin+FVector(0,-12,1.45),DoorT,DoorN);
                UE_LOG(LogTemp,Display,TEXT("HOUSE_WINDOWS open=%d doorBlocked=%d"),Open,Door);
                for (int I : {1,2,3})
                {
                    int32 Shooters = 0;
                    for (int J=0; J<Units[I]->GetSoldierCount(); ++J)
                        Shooters += Units[I]->CanSoldierFireAt(J,*Selected);
                    int Sides = 0;
                    for (FVector2D Dir : {FVector2D(1,0),FVector2D(-1,0),FVector2D(0,1),FVector2D(0,-1)})
                    {
                        for (int J=0; J<Units[I]->GetSoldierCount(); ++J)
                        {
                            if (!Units[I]->CanSoldierFireAtPoint(J,H->Center+Dir*24)) continue;
                            ++Sides;
                            break;
                        }
                    }
                    UE_LOG(LogTemp,Display,TEXT("HOUSE_FLOOR level=%d shooters=%d sides=%d z=%.2f"), I,Shooters,Sides,Units[I]->SoldierDisplayPosition(0).Z/100-H->Base);
                    Units[I]->RecordShot(Now);
                }
                double RoofT = 1;
                FVector RoofN;
                const bool Blocked = H->Trace(Origin+FVector(0,1.5,7.38),Origin+FVector(-12,1.5,7.38),RoofT,RoofN);
                ERiverfrontCoverType Cover;
                float Small, Blast;
                Environment->EvaluateCover(Units[3]->GetGroundPosition(),Selected->GetGroundPosition(),Cover,Small,Blast);
                UE_LOG(LogTemp,Display,TEXT("HOUSE_ROOF solid=%d marksman=%d small=%.2f blast=%.2f"),
                    Blocked,Units[3]->CanSoldierFireAtPoint(4,H->Center-FVector2D(24,0)),Small,Blast);
            }
            if (Now >= 2 && Now < 11) Units[3]->SetCoverThreatHint(FVector2D(-24,0));
            if (At(11))
            {
                int Front = 0, Ready = 0;
                for (int J=0; J<Units[3]->GetSoldierCount(); ++J)
                {
                    Front += Units[3]->GetSoldierWorldPos2D(J).X < H->Center.X-5.;
                    Ready += Units[3]->CanSoldierFireAtPoint(J,H->Center-FVector2D(75,0));
                }
                double T = 1;
                FVector Normal;
                const bool Corner = H->Trace(Origin+FVector(-12,1.86,5.99),Origin+FVector(0,1.86,5.99),T,Normal);
                UE_LOG(LogTemp,Display,TEXT("HOUSE_WATCH front=%d ready=%d corner=%d"),Front,Ready,Corner);
            }
            // Leave enough time for both dead squads to stop ticking before collapse.
            if (At(11.8))
                for (int I : {2,3}) Units[I]->TakeVolleyDamage(10000,nullptr,true,ERiverfrontDamageClass::Explosive40mm);
            if (At(3) || At(7))
            {
                FRandomStream Pattern(976);
                for (int J=0; J<(Now<6 ? 24 : 60); ++J)
                {
                    const FVector Point = Origin + FVector(-6,Pattern.FRandRange(1.05f,1.79f),Pattern.FRandRange(3.59f,5.08f));
                    const auto Hit = Environment->TraceBulletImpact((Point-FVector(10,0,0))*100,Point*100);
                    PendingBulletImpacts.Add({Hit.WorldPos, Hit.Normal, Hit.Surface, Now, Hit.bCanPockmark, nullptr, FVector2D::ZeroVector, true});
                }
            }
            auto Hit = [&](double Time,ERiverfrontShotKind Kind,FVector Offset)
            {
                if (At(Time)) PendingGrenades.Add({Selected.Get(),nullptr,(Origin+Offset)*100,Now,1,Kind});
            };
            Hit(8,ERiverfrontShotKind::Grenade,{-6,1.45,1.4});
            Hit(9.3,ERiverfrontShotKind::Grenade,{-6,1.45,1.4});
            Hit(10,ERiverfrontShotKind::RPG,{2,-6,4});
            Hit(12,ERiverfrontShotKind::AT4,{-6,-4,.5});
            Hit(14,ERiverfrontShotKind::Mortar,{0,0,6.2});
            Hit(14.4,ERiverfrontShotKind::HydraRocket,{-4,0,6.2});
            if (At(15.5))
            {
                const auto Deck = Environment->HouseImpact((Origin+FVector(0,0,25))*100,Origin*100,true);
                UE_LOG(LogTemp,Display,TEXT("HOUSE_PROGRESS bullet=%d grenade=%d at=%d mortar=%d rocket=%d deck=%.1f"),
                    H->Stage[13],H->Stage[1],H->Stage[2],H->Stage[28],H->Stage[25],Deck.Z/100-H->Base);
            }
            Hit(15.6,ERiverfrontShotKind::Hellfire,{4,4,6.2});
            Hit(16,ERiverfrontShotKind::Hellfire,{4,-4,6.2});
        }
        if (At(19))
        {
            int Floating = 0, Dead = 0;
            for (int I : {2,3})
            for (int J=0; J<Units[I]->GetSoldierCount(); ++J)
            {
                const FVector P = Units[I]->SoldierDisplayPosition(J)/100.;
                Floating += P.Z > Environment->SurfaceZ(FVector2D(P)) + 1.;
                Dead += Units[I]->IsSoldierDown(J);
            }
            UE_LOG(LogTemp,Display,TEXT("HOUSE_BODIES down=%d floating=%d"),Dead,Floating);
        }
        if (At(19)) UE_LOG(LogTemp, Display, TEXT("HOUSE_END clear=%d walk=%d occupants=%d"),
            Environment->HouseAt(Focus)==nullptr, Environment->CanMoveTo(Focus,.2f), Units[1]->IsGarrisoned()+Units[2]->IsGarrisoned()+Units[3]->IsGarrisoned());
    }
    if (Scenario.StartsWith(TEXT("Spread")) && Selected && Units.Num() == 2)
    {
        if (Now < 25 && Now - Selected->ShotTime() >= 2) Selected->RecordShot(Now);
        if (Now >= 25 && Now < 43) Environment->SetDynamicSmokeCloud(1, Focus, 7);
        else if (Now >= 43) Environment->RemoveDynamicSmokeCloud(1);
        if (FMath::FloorToInt(Now) != FMath::FloorToInt(Now - Dt))
        {
            int32 Safe = 0;
            double Width = 0;
            for (int32 i = 0; i < Selected->GetSoldierCount(); ++i)
            {
                const FVector2D Pos = Selected->GetSoldierWorldPos2D(i);
                if ((Now >= 24 && Now < 25) || (Now >= 40 && Now < 41))
                    UE_LOG(LogTemp, Display, TEXT("VisibilityQA hold t=%d soldier=%d x=%.2f y=%.2f sight=%d"),
                        FMath::FloorToInt(Now), i, Pos.X, Pos.Y, PersonallySpots(*Selected, *Units[1]));
                if (Environment->IsInDirectionalCover(Pos, Units[1]->GetGroundPosition()) && Selected->CanSoldierFireAt(i, *Units[1]))
                {
                    ++Safe;
                    Width = FMath::Max(Width, FMath::Abs(Pos.Y - Focus.Y));
                }
            }
            UE_LOG(LogTemp, Display, TEXT("VisibilityQA spread t=%d protected=%d flank=%.1f"), FMath::FloorToInt(Now), Safe, Width);
        }
    }
    if (Scenario == TEXT("Reload") && Selected && Units.Num() == 2)
    {
        if (Now >= 2 && Now - Dt < 2)
        {
            FString Reason;
            Selected->OrderSuppressiveFire(Units[1]->GetGroundPosition() + FVector2D(0, 25), nullptr, Now, Reason);
        }
        if ((Now >= 9 && Now - Dt < 9) || (Now >= 12 && Now - Dt < 12))
        {
            int32 Count = 0;
            for (int32 i = 0; i < Selected->GetSoldierCount(); ++i)
                Count += Selected->IsSoldierReloading(i, Now);
            UE_LOG(LogTemp, Display, TEXT("VisibilityQA reload t=%d active=%d"), FMath::FloorToInt(Now), Count);
        }
    }
    if (Scenario == TEXT("ScreenMove") && Selected)
    {
        if (Now >= 3 && Now - Dt < 3) Selected->ApplyHeavySuppression(Now, 5);
        if (Now >= 4 && Now - Dt < 4)
        {
            const auto* Report = EnemyIntel.Find(Units[1]);
            UE_LOG(LogTemp, Display, TEXT("VisibilityQA screen moving=%d pinned=%d usable=%d report=%d covered=%d"),
                Selected->IsMoving(), Selected->IsPinned(Now), Selected->CanThrowSmokeGrenadeNow(Now),
                Report && Report->CanSuppress(Now), Report && Environment->IsInDirectionalCover(Selected->GetGroundPosition(), Report->LastKnownPos));
        }
        if (Now >= 21 && Now - Dt < 21)
            UE_LOG(LogTemp, Display, TEXT("VisibilityQA screen completed=%d smoke=%d"),
                !Selected->IsMoving() && Selected->GetGroundPosition().Equals(Focus - FVector2D(92, 0), 1.0),
                Selected->GetSmokeGrenadeCount());
    }
    if (Scenario.StartsWith(TEXT("Cross")) && Selected && Units.Num() >= 2)
    {
        auto& Red = *Units[1];
        if (Now >= 7 && Now - Dt < 7)
        {
            const bool bStarted = Selected->OrderPlayerMove(Focus + FVector2D(24, 0));
            UE_LOG(LogTemp, Display, TEXT("VisibilityQA crossing start=%d ambush=%d trigger=%s"), bStarted, Red.IsAmbushing(Now), Red.DisciplineLabel());
        }
        if (Units.Num() == 3 && Now >= 15 && Now - Dt < 15)
        {
            FString Reason;
            Units[2]->OrderSuppressiveFire(Focus + FVector2D(70, 2), nullptr, Now, Reason);
        }
        if (FMath::Frac(Now) < 0.1)
        {
            UE_LOG(LogTemp, Display, TEXT("VisibilityQA crossing t=%.1f progress=%.1f living=%d pressure=%.2f smoke=%d redLiving=%d redPressure=%.2f ready=%d"),
                Now, Selected->GetGroundPosition().X - Focus.X + 70, Selected->GetLivingSoldierCount(),
                Selected->GetSuppressionPressure(), Selected->GetSmokeGrenadeCount(), Red.GetLivingSoldierCount(),
                Red.GetSuppressionPressure(), Red.IsAmbushing(Now));
        }
    }
    if (Scenario == TEXT("Leadership") && Units.Num() == 3)
    {
        for (int32 i = 0; i < 2; ++i)
        {
            auto& Squad = *Units[i];
            if (Now >= 1 && !Squad.IsSoldierDown(0)) Squad.DebugInflictProofKIA(0);
            if (Now >= 2 && !Squad.IsSoldierDown(RiverfrontAlphaLeader)) Squad.DebugInflictProofKIA(RiverfrontAlphaLeader);
            if ((Now >= 4 && Now < 4.2) || (Now >= 18 && Now < 18.2) || (Now >= 28 && Now < 28.2))
            {
                UE_LOG(LogTemp, Display, TEXT("VisibilityQA leadership t=%d squad=%d leader=%d changing=%d support=%d morale=%.3f pressure=%.3f"),
                    FMath::FloorToInt(Now), i, Squad.GetActingLeader(), Squad.IsChangingCommand(Now),
                    Squad.HasNearbySupport(), Squad.GetMorale(), Squad.GetSuppressionPressure());
            }
        }
    }
    if (Scenario == TEXT("Orders") && Selected && Now >= 12.5 && Units.Num() == 1)
    {
        const FVector2D Start = Selected->GetGroundPosition();
        const FVector2D Goal = Start + FVector2D(20, 0);
        auto* Enemy = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, Start + FVector2D(380, 0));
        if (!Enemy) return;
        EnemyIntel.Add(Enemy, FRiverfrontIntelContact{Enemy->GetGroundPosition(), Now, ERiverfrontContact::Located});
        const uint32 Revision = Selected->GetOrderRevision();
        IssueMove(Goal);
        IssueMove(Goal, true);
        IssueBoundMove(Goal);
        IssueAttackMoveOrWaypoint(Goal, false);
        IssueAttackMoveOrWaypoint(Goal, true);
        const bool bRefused = Revision == Selected->GetOrderRevision() && !Selected->IsMoving()
            && Selected->GetQueuedWaypoints().IsEmpty() && Notice.Contains(TEXT("Pinned down"));
        IssueMove(Start - FVector2D(12, 0));
        UE_LOG(LogTemp, Display, TEXT("VisibilityQA orders refused=%d withdrawing=%d pinned=%d"),
            bRefused, Selected->IsMoving(), Selected->IsPinned(Now));
    }
    if (Scenario.StartsWith(TEXT("Bound")) && Selected)
    {
        if (Scenario == TEXT("BoundDirect") && Now >= 15 && Now < 15.2 && !Selected->IsMoving()
            && FVector2D::Distance(Selected->GetGroundPosition(), Focus + FVector2D(20, 0)) < 1)
        {
            UE_LOG(LogTemp, Display, TEXT("BOUND_DIRECT_COMPLETE"));
        }
        if (Now >= 2.5 && Now < 2.6)
        {
            if (Scenario == TEXT("BoundDash")) Selected->AddSuppressionPressure(Now, 0.55f, 2);
            if (Scenario == TEXT("BoundRetreat")) Selected->AddSuppressionPressure(Now, 1, 4);
            if (Scenario == TEXT("BoundInterrupt") && SelectedUnits.Num() == 2) SelectedUnits[1]->StopOrders();
        }
        if (Selected->IsPairedBound() && SelectedUnits.Num() != 2)
            UE_LOG(LogTemp, Error, TEXT("Bound missing partner"));
        if (Selected->IsPairedBound() && SelectedUnits.Num() == 2
            && Selected->IsTeamMoving(ERiverfrontTeam::Bravo) && SelectedUnits[1]->IsTeamMoving(ERiverfrontTeam::Bravo))
            UE_LOG(LogTemp, Error, TEXT("Bound simultaneous advance"));
    }
    const bool bRenew = Scenario == TEXT("Renew");
    const bool bDisplace = Scenario == TEXT("LostLeft") || Scenario == TEXT("LostRight") || bRenew;
    const bool bLocatedCase = Scenario == TEXT("Located") || Scenario == TEXT("Wipe");
    for (ARiverfrontUnit* Target : Units)
    {
        if (!Target || Target->IsEmbarked()) continue;
        if (Scenario == TEXT("Wipe") && Now >= 4 && Target->GetSide() == ERiverfrontSide::Opfor
            && Selected && Selected->IsSuppressingFire(Now) && !Target->IsWiped())
        {
            Target->TakeVolleyDamage(10000, Selected);
        }
        if (Target->IsWiped())
        {
            EnemyIntel.Remove(Target);
            OpforIntel.Remove(Target);
            for (auto& Row : Observations) Row.Value.Remove(Target);
            continue;
        }
        const bool bEnemy = Target->GetSide() == ERiverfrontSide::Opfor;
        const FVector2D B = Target->GetGroundPosition();
        const double HeightB = ObserverHeight(*Target, *Environment);
        if (bEnemy && ((bLocatedCase && Now >= 2) || (bRenew && Now >= 8)) && Target->ShotTime() < 0)
        {
            Target->RecordShot(Now);
        }
        if (bEnemy && (Scenario == TEXT("CASWoods") || Scenario == TEXT("CASSmoke")) && Now - Target->ShotTime() > 2)
        {
            Target->RecordShot(Now);
            Target->ApplyHeavySuppression(Now, 2.1);
        }
        if (Scenario == TEXT("Cadence") && bEnemy && Selected)
        {
            if (Now >= 10 && Now < 18) Environment->SetDynamicSmokeCloud(1, Focus, 5);
            else if (Now >= 18) Environment->RemoveDynamicSmokeCloud(1);
        }
        const bool bFiring = Target->IsRecentlyFiring(Now);
        const bool bWasKnown = bEnemy && EnemyIntel.Contains(Target) && EnemyIntel[Target].State == ERiverfrontContact::Spotted;
        if (Scenario == TEXT("Air") && bEnemy && Selected && Now >= 2.5)
        {
            Selected->SetActorRotation(FRotator(0, 180, 0));
            if (bWasKnown) Target->OrderMove(B + FVector2D(0, 22));
        }
        if (bDisplace && bWasKnown && Selected && Now >= 2.5 && !Target->IsMoving())
        {
            Selected->OrderAttack(*Target);
            Environment->AddSandboxConcealment(Selected->GetGroundPosition() + FVector2D(12, 0), true, ERiverfrontConcealmentType::SmokeScreen);
            Target->OrderMove(B + FVector2D(0, Scenario == TEXT("LostLeft") ? -22 : 22));
        }
        FRiverfrontIntelContact Shared;
        for (ARiverfrontUnit* Observer : Units)
        {
            if (!Observer || Observer->IsWiped() || Observer->IsEmbarked() || !Observer->IsOpponent(*Target)) continue;
            auto& Pair = Observations.FindOrAdd(Observer).FindOrAdd(Target);
            auto& Contact = Pair.Contact;
            const FVector2D A = Observer->GetGroundPosition();
            const bool bThermal = Observer->IsApache();
            const double HeightA = ObserverHeight(*Observer, *Environment);
            double Distance = FVector2D::Distance(A, B) * RiverfrontTacticalMetresPerUnit;
            if (Observer->IsAircraft() || Target->IsAircraft())
            {
                // An overflight is not point-blank contact with troops below.
                const double Vertical = Environment->SurfaceZ(A) + HeightA - Environment->SurfaceZ(B) - HeightB;
                Distance = FMath::Sqrt(Distance * Distance + Vertical * Vertical);
            }
            const bool bInArc = !Observer->IsAircraft() || FVector2D::DotProduct(
                FVector2D(Observer->GetActorForwardVector()), (B - A).GetSafeNormal()) >= -0.5;
            FVector2D SightOrigin = A;
            double SightHeightA = HeightA;
            bool bClear = (bInArc || Distance <= 30) && Distance <= 1000 && Environment->HasClearShot(A, B, HeightA, HeightB);
            // If the squad's center anchor is behind a corner/obstacle while individual soldiers have stepped out
            // to a clear vantage (e.g. Tactical Angles, perched wreck, or spotter optics), let them spot!
            if (!bClear && bInArc && Distance <= 1000 && Observer->IsInfantry() && !Observer->IsGarrisoned())
            {
                for (int32 s = 0; s < Observer->GetSoldierCount(); ++s)
                {
                    if (Observer->IsSoldierDown(s)) continue;
                    const FVector2D SolPos = Observer->GetSoldierWorldPos2D(s);
                    const double SolEye = FMath::Max(1.05, Observer->GetSoldierEyeOffsetM(s));
                    if (Environment->HasClearShot(SolPos, B, SolEye, HeightB))
                    {
                        bClear = true;
                        SightOrigin = SolPos;
                        SightHeightA = SolEye;
                        break;
                    }
                }
            }
            const bool bSmoke = bClear && Environment->IsLineBlockedBySmoke(SightOrigin, B);
            const bool bSniperOptics = Observer->IsSniperTeam() && Observer->HasLivingSpotter() && !Observer->IsMoving();
            const bool bAlliedSniperOptics = bSniperOptics && Observer->GetSide() == ERiverfrontSide::Allied;
            double Range = SightMetres(*Observer) * (1 - (bSniperOptics ? 0.40 : 0.75) * Observer->GetSuppressionPressure());
            if (Target->IsAircraft()) Range *= 3;
            else if (Target->IsVehicle()) Range *= Target->IsMoving() ? 1.9 : 1.5;
            else if (Target->IsInfantry())
            {
                const bool bCover = Environment->IsInDirectionalCover(B, A);
                ERiverfrontConcealmentType Type;
                float Detection = 1, Aim = 1;
                const bool bInConcealment = Environment->EvaluateConcealment(B, Type, Detection, Aim);
                double Signature = Target->Signature(Now, bCover || bInConcealment);
                if (bInConcealment && bThermal)
                {
                    const bool bWoods = Type == ERiverfrontConcealmentType::WoodlandCopse;
                    Detection = FMath::Lerp(Detection, 1.0f, bWoods ? 0.30f : 0.65f);
                    // Firing exposes a heat source even when the squad is pinned under canopy.
                    if (bWoods && bFiring) Signature = FMath::Max(Signature, 0.9);
                }
                else if (bSniperOptics)
                {
                    // High-magnification spotting scope (US Leupold 40x) / spotter binos (OPFOR) pierce cover & brush far better than iron sights
                    if (bInConcealment)
                    {
                        Detection = FMath::Lerp(Detection, 1.0f, bAlliedSniperOptics ? 0.62f : 0.42f);
                    }
                    Signature = FMath::Max(Signature, bAlliedSniperOptics ? 0.66 : 0.54);
                }
                const double CoverMult = bCover ? (bSniperOptics ? (bAlliedSniperOptics ? 0.84 : 0.74) : 0.55) : 1.0;
                Range *= Signature * CoverMult * Detection;
            }
            if (bClear)
            {
                double VegT = Environment->VegetationTransmission(SightOrigin, B, SightHeightA, HeightB, bThermal);
                if (bSniperOptics)
                {
                    VegT = FMath::Lerp(VegT, 1.0, bAlliedSniperOptics ? 0.48 : 0.28);
                }
                Range *= VegT;
            }
            if (bFiring) Range = FMath::Min(SightMetres(*Observer) * (Target->IsVehicle() ? 2 : 1), Range * 1.65);
            const double ObserveDt = Dt * (bSniperOptics ? (bAlliedSniperOptics ? 1.85 : 1.45) : 1.0);
            const bool bSaw = Pair.Observe(ObserveDt, Distance, Range, bClear, bSmoke, bFiring);
            const bool bWasSeen = Contact.State == ERiverfrontContact::Spotted;
            if (bSaw)
            {
                Pair.HeardAt = Now;
                const bool bMoving = Target->IsAdvancing();
                const FVector2D Direction = bMoving && bWasSeen ? (B - Contact.LastKnownPos).GetSafeNormal() : FVector2D::ZeroVector;
                Contact = {B, Now, ERiverfrontContact::Spotted, bThermal, bMoving, Direction};
            }
            else
            {
                if (bWasSeen) Contact.State = ERiverfrontContact::Lost;
                if (!Contact.IsFresh(Now)) Contact = {};
                const bool bShot = bFiring && Target->ShotTime() > Pair.HeardAt && Now - Target->ShotTime() <= 0.5;
                const bool bEngine = Target->IsVehicle() && Target->IsMoving() && Now - Pair.HeardAt > 4;
                const double ShotHearMax = bSniperOptics ? 600.0 : 450.0;
                const double ShotLocateMax = bSniperOptics ? 420.0 : 275.0;
                if ((bShot || bEngine) && Distance <= (bShot ? ShotHearMax : 180))
                {
                    Pair.HeardAt = Now;
                    const bool bLocated = bShot && bClear && (Distance <= ShotLocateMax || Observer->IsSuppressed(Now));
                    if (bLocated || !Contact.CanSuppress(Now))
                    {
                        const double Error = bLocated ? 4 : 14;
                        const FVector2D Estimate = B + FVector2D(1, 0).GetRotated(ObservationRandom.FRandRange(0, 360))
                            * ObservationRandom.FRandRange(0.35, 1.0) * Error;
                        Contact = {Estimate, Now, bLocated ? ERiverfrontContact::Located : ERiverfrontContact::Suspected};
                    }
                }
            }
            if (!bSaw && bWasSeen && Observer->IsInfantry() && !Observer->IsSniperTeam() && Observer->GetEffectiveEngagementTarget() == Target
                && !Observer->IsMoving() && Observer->CanSuppressiveFireNow(Now) && Observer->AllowsFire(Now, FVector2D::Distance(A, Contact.LastKnownPos) * RiverfrontTacticalMetresPerUnit))
            {
                FString Reason;
                if (Observer->OrderSuppressiveFire(Contact.LastKnownPos, nullptr, Now, Reason, true))
                    Observer->SetReportFireEnd(Contact.LastSeenAt + 10, Target, true);
            }
            if (Environment->IsVisibilityQA() && bSaw != bWasSeen)
            {
                if (Scenario.StartsWith(TEXT("Posture")) && bEnemy && bSaw && Observer == Selected)
                {
                    // Compare default ROE first, then time one authorized volley for each posture.
                    const bool bInitiates = Observer->AllowsFire(Now, Distance);
                    for (int32 Step = 0; Step < 6 && !Observer->AllowsFire(Now, Distance); ++Step) Observer->CycleDiscipline();
                    const int32 Damage = Observer->AllowsFire(Now, Distance) ? Observer->FireAt(*Target, Now) : 0;
                    UE_LOG(LogTemp, Display, TEXT("VisibilityQA initiates=%d volley=%d interval=%.3f"), bInitiates, Damage, Observer->GetCombat().NextVolley - Now);
                }
                UE_LOG(LogTemp, Display, TEXT("VisibilityQA t=%.2f observer=%s target=%s distance=%.1f range=%.1f clear=%d smoke=%d seen=%d"),
                    Now, *Observer->GetCallsign(), *Target->GetCallsign(), Distance, Range, bClear, bSmoke, bSaw);
            }
            if (bEnemy) MergeReport(Shared, Contact);
            else if (Contact.LastSeenAt > Pair.LastReportAt && (Now - Pair.LastReportAt >= 2 || bSaw != bWasSeen))
            {
                auto Report = Contact;
                if (bSaw) Report.State = ERiverfrontContact::Lost;
                DelayedReports.Add(FDelayedReport{FIntelKey(Target), Report});
                Pair.LastReportAt = Now;
            }
            if (Observer->IsSuppressingFire(Now))
            {
                const auto* SharedReport = (bEnemy ? EnemyIntel : OpforIntel).Find(Target);
                if (!bSaw && SharedReport && SharedReport->CanSuppress(Now) && SharedReport->LastSeenAt > Contact.LastSeenAt)
                {
                    auto Report = *SharedReport;
                    if (Report.State == ERiverfrontContact::Spotted) Report.State = ERiverfrontContact::Lost;
                    Observer->RefreshSuppression(*Target, Report, Now);
                }
                else Observer->RefreshSuppression(*Target, Contact, Now);
            }
            Observer->ForgetUnseenTarget(Target, bSaw);
        }
        if (bEnemy)
        {
            auto& Known = EnemyIntel.FindOrAdd(Target);
            if (Known.State == ERiverfrontContact::Spotted) Known.State = ERiverfrontContact::Lost;
            MergeReport(Known, Shared);
            if (!Known.IsFresh(Now)) Known = {};
            using EPressure = FRiverfrontIntelContact::EPressure;
            Known.Pressure = EPressure::Unknown;
            if (Known.State == ERiverfrontContact::Spotted && Target->IsInfantry())
            {
                const float Pressure = Target->GetSuppressionPressure();
                if (Pressure >= 0.8f && !Target->IsAdvancing()) Known.Pressure = EPressure::LikelyPinned;
                else if (Pressure >= 0.4f) Known.Pressure = EPressure::UnderFire;
            }
            if (Scenario == TEXT("Cadence") && Selected)
            {
                if (bWasKnown && Known.State == ERiverfrontContact::Lost) ReactToReports(*Selected, Now);
                if (PersonallySpots(*Selected, *Target) && Selected->FireAt(*Target, Now) > 0)
                    PlayVolleyEffects(*Selected, *Target, Now);
            }
            if (Scenario == TEXT("Air") && Selected)
            {
                if (Now >= 1 && Now < 1.2) Target->ApplyHeavySuppression(Now, 1);
                if ((Now >= 1.5 && Now < 1.7) || (Now >= 4 && Now < 4.2) || (Now >= 8 && Now < 8.2))
                {
                    UE_LOG(LogTemp, Display, TEXT("VisibilityQA air t=%d thermal=%d memory=%d personal=%d pressure=%d fix=%s moved=%d"),
                        FMath::FloorToInt(Now), Known.bThermal, Known.HasThermalMemory(Now), PersonallySpots(*Selected, *Target),
                        int32(Known.Pressure), *Known.LastKnownPos.ToString(), FVector2D::Distance(B, Known.LastKnownPos) > 1);
                }
            }
            if (bDisplace && Selected && Now > 3)
            {
                const FVector2D Aim = Selected->GetSuppressTargetGround();
                const double Age = Now - Known.LastSeenAt;
                const auto Expected = bRenew && Now >= 8 ? ERiverfrontContact::Located : ERiverfrontContact::Lost;
                if (Known.State != Expected || IsUnitSpottedForPlayer(*Target)
                    || Selected->GetEffectiveEngagementTarget() || Selected->GetSuppressTargetUnit()
                    || !Aim.Equals(Known.LastKnownPos, 0.01) || Selected->IsSuppressingFire(Now) != (Age < 10))
                {
                    UE_LOG(LogTemp, Error, TEXT("VisibilityQA tracking failure age=%.2f state=%d aim=%s"), Age, int32(Known.State), *Aim.ToString());
                }
                if (bRenew && Now >= 18.4 && Now < 18.6)
                {
                    UE_LOG(LogTemp, Display, TEXT("VisibilityQA renewed age=%.2f active=%d"), Age, Selected->IsSuppressingFire(Now));
                }
                if (Now >= 13 && Now < 13.2)
                {
                    UE_LOG(LogTemp, Display, TEXT("VisibilityQA frozen=%s aim=%s displacement=%.1f"),
                        *Known.LastKnownPos.ToString(), *Aim.ToString(), B.Y - Known.LastKnownPos.Y);
                }
            }
            if (!bWasKnown && Now >= ApacheRadioUntil && Known.State == ERiverfrontContact::Spotted && Known.bThermal && !CASMission.Apache.IsValid())
            {
                QueueApacheRadio(EApacheRadioEvent::TargetsSpotted, Now);
            }
            if (Scenario == TEXT("Located") && Now >= 2 && Now < 8 && FMath::Frac(Now) < 0.1)
            {
                UE_LOG(LogTemp, Display, TEXT("VisibilityQA pressure=%.3f"), Target->GetSuppressionPressure());
            }
            if (Environment->IsVisibilityQA() && Known.State == ERiverfrontContact::Located && Known.LastSeenAt == Now)
            {
                UE_LOG(LogTemp, Display, TEXT("VisibilityQA located estimate=%s"), *Known.LastKnownPos.ToString());
                if (bLocatedCase && Selected) ReactToReports(*Selected, Now);
            }
        }
    }
}
