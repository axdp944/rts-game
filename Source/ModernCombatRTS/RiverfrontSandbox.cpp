#include "RiverfrontGame.h"

#include "Engine/Canvas.h"
#include "Algo/AnyOf.h"
#include "Engine/World.h"
#include "Kismet/KismetSystemLibrary.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontGrenadeImpact.h"
#include "RiverfrontRPGRocket.h"
#include "RiverfrontUnit.h"

namespace
{
constexpr double SandboxMetre = 100.0;
const FLinearColor SandboxPale(0.86f, 0.92f, 0.90f, 1.0f);
const FLinearColor SandboxMuted(0.59f, 0.71f, 0.72f, 1.0f);
const FLinearColor SandboxCyan(0.18f, 0.90f, 0.84f, 1.0f);
const FLinearColor SandboxSlate(0.025f, 0.042f, 0.045f, 0.88f);
const FLinearColor SandboxButtonBg(0.055f, 0.088f, 0.095f, 0.95f);
const FLinearColor SandboxButtonActive(0.11f, 0.27f, 0.27f, 0.98f);
const FLinearColor SandboxWarm(0.98f, 0.76f, 0.41f, 1.0f);
const FLinearColor SandboxAllied(0.42f, 0.72f, 0.97f, 1.0f);
const FLinearColor SandboxOpfor(1.0f, 0.34f, 0.28f, 1.0f);

struct FSandboxUnitOption
{
    const TCHAR* Label;
    ERiverfrontUnitType Type;
};

constexpr FSandboxUnitOption AlliedSpawnOptions[] = {
    {TEXT("US Infantry"), ERiverfrontUnitType::Infantry},
    {TEXT("US Sniper"), ERiverfrontUnitType::SniperTeam},
    {TEXT("Armor"), ERiverfrontUnitType::Armor},
    {TEXT("Humvee"), ERiverfrontUnitType::Humvee},
    {TEXT("Mortar"), ERiverfrontUnitType::Mortar},
    {TEXT("Black Hawk"), ERiverfrontUnitType::BlackHawk},
    {TEXT("Apache"), ERiverfrontUnitType::Apache},
    {TEXT("TF Command"), ERiverfrontUnitType::TaskForceCommander},
};

constexpr FSandboxUnitOption OpforSpawnOptions[] = {
    {TEXT("OPFOR Squad"), ERiverfrontUnitType::Infantry},
    {TEXT("OPFOR Sniper"), ERiverfrontUnitType::SniperTeam},
    {TEXT("OPFOR Armor"), ERiverfrontUnitType::Armor},
    {TEXT("DShK AA"), ERiverfrontUnitType::DShK},
    {TEXT("Technical"), ERiverfrontUnitType::Technical},
};

const TCHAR* SandboxUnitLabel(ERiverfrontUnitType Type, ERiverfrontSide Side)
{
    if (Side == ERiverfrontSide::Opfor)
    {
        for (const FSandboxUnitOption& Opt : OpforSpawnOptions)
        {
            if (Opt.Type == Type) return Opt.Label;
        }
        return TEXT("OPFOR Unit");
    }
    for (const FSandboxUnitOption& Opt : AlliedSpawnOptions)
    {
        if (Opt.Type == Type) return Opt.Label;
    }
    return TEXT("Allied Unit");
}

struct FSandboxCoverOption
{
    const TCHAR* Label;
    ERiverfrontCoverType Type;
};

struct FSandboxConcealOption
{
    const TCHAR* Label;
    ERiverfrontConcealmentType Type;
};

constexpr FSandboxCoverOption CoverOptions[] = {
    {TEXT("Jersey"), ERiverfrontCoverType::JerseyWall},
    {TEXT("Sandbags"), ERiverfrontCoverType::SandbagEmplacement},
    {TEXT("Hesco"), ERiverfrontCoverType::HescoBastion},
    {TEXT("Rubble"), ERiverfrontCoverType::RubblePile},
    {TEXT("Hilux"), ERiverfrontCoverType::HiluxWreck},
    {TEXT("T-72"), ERiverfrontCoverType::T72Wreck},
    {TEXT("BMP-2"), ERiverfrontCoverType::BMP2Wreck},
    {TEXT("House"), ERiverfrontCoverType::AfghanHouse},
};

constexpr FSandboxConcealOption ConcealOptions[] = {
    {TEXT("Tall Grass"), ERiverfrontConcealmentType::TallGrass},
    {TEXT("Brush"), ERiverfrontConcealmentType::DenseBrush},
    {TEXT("Woods"), ERiverfrontConcealmentType::WoodlandCopse},
    {TEXT("Camo Net"), ERiverfrontConcealmentType::CamoNetting},
    {TEXT("Cornfield"), ERiverfrontConcealmentType::Cornfield},
};

FBox2D SandboxPanelBounds()
{
    return FBox2D(FVector2D(17.0, 68.0), FVector2D(229.0, 458.0));
}

FBox2D Size80Bounds() { return FBox2D(FVector2D(23.0, 74.0), FVector2D(120.0, 95.0)); }
FBox2D Size260Bounds() { return FBox2D(FVector2D(126.0, 74.0), FVector2D(223.0, 95.0)); }
FBox2D AIToggleBounds() { return FBox2D(FVector2D(23.0, 99.0), FVector2D(120.0, 120.0)); }
FBox2D SideToggleBounds() { return FBox2D(FVector2D(126.0, 99.0), FVector2D(223.0, 120.0)); }

FBox2D PaletteButtonBounds(int32 Index)
{
    const int32 Col = Index % 2;
    const int32 Row = Index / 2;
    const double X = 23.0 + Col * 103.0;
    const double Y = 138.0 + Row * 23.0;
    return FBox2D(FVector2D(X, Y), FVector2D(X + 97.0, Y + 20.0));
}

FBox2D CoverButtonBounds(int32 Index)
{
    const int32 Col = Index % 2;
    const int32 Row = Index / 2;
    const double X = 23.0 + Col * 103.0;
    const double Y = 247.0 + Row * 23.0;
    return FBox2D(FVector2D(X, Y), FVector2D(X + 97.0, Y + 20.0));
}

FBox2D ConcealButtonBounds(int32 Index)
{
    const int32 Col = Index % 2;
    const int32 Row = Index / 2;
    const double X = 23.0 + Col * 103.0;
    const double Y = 355.0 + Row * 23.0;
    return FBox2D(FVector2D(X, Y), FVector2D(X + 97.0, Y + 20.0));
}

FBox2D ActionButtonBounds(int32 Index)
{
    const double X = 23.0 + Index * 68.0;
    return FBox2D(FVector2D(X, 429.0), FVector2D(X + 64.0, 450.0));
}
}

bool ARiverfrontController::IsSandboxMode() const
{
    return Environment && (Environment->IsSandbox() || Environment->IsNaturalValley());
}

double ARiverfrontController::GetSandboxSize() const
{
    return Environment ? Environment->GetSandboxSize() : 80.0;
}

bool ARiverfrontController::IsSandboxUIHovered() const
{
    if (!IsSandboxMode() || bOperational)
    {
        return false;
    }
    FVector2D Mouse;
    int32 Width = 0, Height = 0;
    GetViewportSize(Width, Height);
    return (Height >= 720 || IsInputKeyDown(EKeys::F3)) && GetMousePosition(Mouse.X, Mouse.Y) && SandboxPanelBounds().IsInsideOrOn(Mouse);
}

void ARiverfrontController::SetUpSandboxRoster()
{
    ClearAllSandboxUnits();
    if (Environment)
    {
        Environment->ClearSandboxWalls();
    }
    bSandboxAIEnabled = false;
    bSandboxPlacing = false;
    bSandboxPlacingWall = false;
    bSandboxPlacingConcealment = false;
    bBoundOrderMode = false;
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    bOppositionAlerted = false;
    bEncounterEnded = false;
    SandboxSpawnCounter = 0;

    if (Environment->IsVisibilityQA())
    {
        FString Scenario = TEXT("Open");
        FParse::Value(FCommandLine::Get(), TEXT("VisibilityCase="), Scenario);
        double Distance = Scenario == TEXT("Compound") ? 24.0 : 120.0;
        FParse::Value(FCommandLine::Get(), TEXT("VisibilityMetres="), Distance);
        const FVector2D Half(FMath::Clamp(Distance, 2.0, 400.0) / (2 * RiverfrontTacticalMetresPerUnit), 0);
        bool bFound = false;
        for (int Y = -180; Y <= 180 && !bFound; Y += 6)
        {
            for (int X = -110; X <= 110; X += 10)
            {
                const FVector2D Center(X, Y);
                if (!Environment->GetPlayableBounds().IsInside(Center - Half) || !Environment->GetPlayableBounds().IsInside(Center + Half)
                    || Environment->SurfaceZ(Center - Half) < 1 || Environment->SurfaceZ(Center + Half) < 1
                    || Environment->SurfaceZ(Center) < 1)
                {
                    continue;
                }
                if (Scenario.StartsWith(TEXT("House")) && !Environment->AddHouse(Center + Half)) continue;
                if (Scenario.StartsWith(TEXT("House")) || Environment->HasClearShot(Center - Half, Center + Half) != (Scenario == TEXT("Ridge")))
                {
                    Focus = Center;
                    bFound = true;
                    break;
                }
            }
        }
        if (!bFound)
        {
            UE_LOG(LogTemp, Error, TEXT("VisibilityQA no suitable lane for %s"), *Scenario);
            return;
        }
        const FVector2D A = Focus - Half, B = Focus + Half;
        if (Scenario == TEXT("Compound") || Scenario == TEXT("Air"))
        {
            Environment->BuildVisibilityCompound(Focus);
        }
        if (Scenario.StartsWith(TEXT("Cross")) || Scenario == TEXT("Treeline") || Scenario == TEXT("Ambush") || Scenario == TEXT("Located") || Scenario == TEXT("Wipe"))
        {
            Environment->AddSandboxConcealment(B, true, ERiverfrontConcealmentType::WoodlandCopse);
        }
        if (Scenario == TEXT("Smoke"))
        {
            Environment->AddSandboxConcealment(Focus, true, ERiverfrontConcealmentType::SmokeScreen);
        }
        if (Scenario == TEXT("Cover"))
        {
            Environment->AddSandboxCoverWall(B - FVector2D(1, 0), true);
        }
        Selected = SpawnSandboxUnit(Scenario == TEXT("Air") ? ERiverfrontUnitType::Apache : ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, A);
        if (Selected && (Scenario == TEXT("Leadership") || Scenario == TEXT("Orders")))
        {
            SetSingleSelection(Selected);
            Selected->ApplyHeavySuppression(0, Scenario == TEXT("Orders") ? 16 : 12);
            if (Scenario == TEXT("Leadership"))
            {
                ARiverfrontUnit* Supported = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, B);
                if (Supported) Supported->ApplyHeavySuppression(0, 12);
                SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, B - FVector2D(18, 0));
            }
            UE_LOG(LogTemp, Display, TEXT("Visibility QA / %s / %.1f m clear=1"), *Scenario, Distance);
            return;
        }
        if (Selected && Scenario.StartsWith(TEXT("Bound")))
        {
            SetSingleSelection(Selected);
            if (Scenario == TEXT("BoundDash"))
            {
                Environment->AddSandboxCoverWall(A + FVector2D(12, 6.8), true);
                Selected->SetCoverThreatHint(FVector2D(40, 0));
            }
            if (Scenario == TEXT("BoundCover")) Environment->AddSandboxCoverWall(A + FVector2D(23, 6.8), true);
            if (Scenario == TEXT("BoundPairCover")) Environment->AddSandboxCoverWall(A + FVector2D(28, 4.2), true);
            if (Scenario.StartsWith(TEXT("BoundPair")) || Scenario == TEXT("BoundInterrupt") || Scenario == TEXT("BoundSupport"))
            {
                ARiverfrontUnit* Second = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, A + FVector2D(0, 10.5));
                SetMultiSelection({Selected.Get(), Second});
                if (Second && Scenario == TEXT("BoundSupport")) Second->AddSuppressionPressure(0, 0.85f, 3);
            }
            if (Scenario == TEXT("BoundForced"))
            {
                Selected->SetAttackPosture(ERiverfrontAttackPosture::Defensive, 0);
                IssueBoundMove(B);
            }
            else
            {
                if (Scenario == TEXT("BoundWithdraw"))
                {
                    Selected->SetCoverThreatHint(FVector2D(-40, 0));
                    Selected->AddSuppressionPressure(0, 0.95f, 6);
                }
                IssueMove(B + FVector2D(0, SelectedUnits.Num() == 2 ? 5.25 : 0), Scenario == TEXT("BoundDirect"));
            }
            UE_LOG(LogTemp, Display, TEXT("Visibility QA / %s / %.1f m clear=1"), *Scenario, Distance);
            return;
        }
        if (Scenario == TEXT("HouseCombat"))
        {
            // Check direct roof placement and faction exclusion before staging the firefight.
            if (auto* Blue = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, B))
            {
                TSet<FVector2D> Stations;
                for (int I=0; I<Blue->GetSoldierCount(); ++I) Stations.Add(Blue->GetSoldierWorldPos2D(I));
                auto* Mixed = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, B);
                UE_LOG(LogTemp,Display,TEXT("HOUSE_ALLIED roof=%d stations=%d mixedRejected=%d"),
                    Blue->GetHouseFloor()==2,Stations.Num(),!Mixed);
                if (Mixed) DeleteUnit(Mixed);
                DeleteUnit(Blue);
            }
        }
        ARiverfrontUnit* Red = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, B);
        if (Red && Selected && Scenario.StartsWith(TEXT("House")))
        {
            auto* Upper = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, B);
            auto* Roof = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, B);
            auto* Extra = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, B);
            UE_LOG(LogTemp, Display, TEXT("HOUSE_CAPACITY floors=%d,%d,%d fourthRejected=%d blocked=%d"),
                Red->GetHouseFloor(),Upper ? Upper->GetHouseFloor() : -1,Roof ? Roof->GetHouseFloor() : -1,!Extra,!Environment->CanMoveTo(B,.2f));
            Focus = B;
            bSandboxAIEnabled = Scenario == TEXT("HouseCombat");
            if (!bSandboxAIEnabled)
            {
                // Issue the scripted order before automatic return fire can use the frag.
                FString Why;
                const bool Ordered = Selected->OrderThrowHandGrenade(B,GetWorld()->GetTimeSeconds(),Why);
                UE_LOG(LogTemp,Display,TEXT("HOUSE_ORDER frag=%d %s"),Ordered,*Why);
            }
        }
        if (Red && Selected && (Scenario == TEXT("RangeClose") || Scenario == TEXT("RangeCover")))
        {
            if (Scenario == TEXT("RangeCover")) Environment->AddSandboxCoverWall(B - FVector2D(1, 0), true);
            // Feed firing signatures without letting an Allied volley end the range trial.
            Selected->DeferVolleyCooldown(0, 40);
            Selected->DeferM203Launch(0, 40);
            Red->SetNextAITickAt(2.5);
            bSandboxAIEnabled = true;
        }
        if (Red && Selected && (Scenario == TEXT("CASWoods") || Scenario == TEXT("CASSmoke")))
        {
            for (int X = -3; X <= 3; ++X)
                for (int Y = -3; Y <= 3; ++Y)
                    Environment->AddSandboxConcealment(B + FVector2D(X * 5.6, Y * 6.8), true, ERiverfrontConcealmentType::WoodlandCopse);
            const FVector2D Second = B + FVector2D(0, 7);
            SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, Second);
            if (Scenario == TEXT("CASSmoke"))
            {
                Environment->AddSandboxConcealment(B, true, ERiverfrontConcealmentType::SmokeScreen);
                Environment->AddSandboxConcealment(Second, true, ERiverfrontConcealmentType::SmokeScreen);
            }
            DesignateCASZone(B);
        }
        if (Selected && Scenario.StartsWith(TEXT("Spread")))
        {
            Environment->AddSandboxCover(A + FVector2D(1, 0), true, ERiverfrontCoverType::SandbagEmplacement, 1);
            Selected->AddSuppressionPressure(0, 0.05f, 1);
            for (double Y : {-28., -23., -9., 9., 23., 28.})
                Environment->AddSandboxCover(A + FVector2D(-1, Y), true, ERiverfrontCoverType::RubblePile);
            Selected->SetCoverThreatHint(B);
        }
        if (Selected && (Scenario.StartsWith(TEXT("Posture")) || Scenario.StartsWith(TEXT("Cross")) || Scenario.StartsWith(TEXT("Spread"))))
        {
            for (auto Mode : {ERiverfrontAttackPosture::Defensive, ERiverfrontAttackPosture::Tactical,
                ERiverfrontAttackPosture::Stealth, ERiverfrontAttackPosture::Aggressive})
            {
                if (Scenario.EndsWith(ARiverfrontUnit::AttackPostureLabel(Mode)))
                    Selected->SetAttackPosture(Mode, GetWorld()->GetTimeSeconds());
            }
        }
        if (Selected && Red && Scenario.StartsWith(TEXT("Cross")))
        {
            Red->SetAttackPosture(ERiverfrontAttackPosture::Stealth, 0);
            Red->CycleDiscipline();
            Red->CycleDiscipline();
            if (Scenario.StartsWith(TEXT("CrossSupport")))
                SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, A + FVector2D(0, 24));
            bSandboxAIEnabled = true;
        }
        if (Selected && Scenario == TEXT("ScreenMove"))
        {
            Selected->SetAttackPosture(ERiverfrontAttackPosture::Defensive, 0);
            Selected->OrderPlayerMove(A - FVector2D(32, 0));
        }
        if (Red && (Scenario == TEXT("Ambush") || Scenario == TEXT("Located") || Scenario == TEXT("Wipe")))
        {
            Red->SetAttackPosture(ERiverfrontAttackPosture::Stealth, GetWorld()->GetTimeSeconds());
            Red->CycleDiscipline();
            Red->CycleDiscipline();
        }
        if (Scenario == TEXT("Roof"))
        {
            Environment->BuildVisibilityCompound(B);
            const bool bBlocked = !Environment->HasClearShot(B, B, 24.0, 1.65);
            UE_LOG(LogTemp, Display, TEXT("VisibilityQA roof blocked=%d"), bBlocked);
        }
        if (Scenario == TEXT("Reports"))
        {
            SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, B + FVector2D(0, B.Y < 0 ? 190 : -190));
        }
        Zoom = 0.95;
        Notice = FString::Printf(TEXT("Visibility QA / %s / %.1f m"), *Scenario, Half.X * 2 * RiverfrontTacticalMetresPerUnit);
        UE_LOG(LogTemp, Display, TEXT("%s clear=%d"), *Notice, Environment->HasClearShot(A, B));
        return;
    }

    if (IsNaturalValleyMode() && FParse::Param(FCommandLine::Get(), TEXT("ValleyPatrol")))
    {
        Selected = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-124, 20));
        auto* Wing = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-124, -6));
        auto* Ambush = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(42, 28));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(52, -18));
        Ambush->SetAttackPosture(ERiverfrontAttackPosture::Stealth, 0);
        Selected->OrderPlayerMove(FVector2D(15, 20));
        if (!Wing->OrderPlayerMove(FVector2D(-54, -55)))
            Wing->OrderPlayerMove(FVector2D(-100, -48));
        bSandboxAIEnabled = true;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("RiverfrontTFSimTest")))
    {
        bTFSimTest = true;
        TFSimPhase = 0;
        TFSimStartAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
        TFSimNextStatAt = TFSimStartAt + 12.0;
        bSandboxAIEnabled = true;
        bOppositionAlerted = true;
        ARiverfrontUnit* A1 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-157.8, 25.3));
        ARiverfrontUnit* A2 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-155.5, 46.0));
        ARiverfrontUnit* HQ = SpawnSandboxUnit(ERiverfrontUnitType::TaskForceCommander, ERiverfrontSide::Allied, FVector2D(-151.3, 34.7));
        ARiverfrontUnit* SN = SpawnSandboxUnit(ERiverfrontUnitType::SniperTeam, ERiverfrontSide::Allied, FVector2D(-162.3, 7.0));
        ARiverfrontUnit* MT = SpawnSandboxUnit(ERiverfrontUnitType::Mortar, ERiverfrontSide::Allied, FVector2D(-173.5, 28.6));
        TArray<ARiverfrontUnit*> TFMembers;
        for (ARiverfrontUnit* M : {A1, A2, HQ, SN, MT}) { if (M) TFMembers.Add(M); }
        AssignTaskForceSlot(1, TFMembers, TEXT("DELTA 1"));
        SetMultiSelection(TFMembers);
        Focus = FVector2D(40.0, 65.0);
        bLowAngle = false;
        Zoom = 1.05;
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TFSIM_INIT members=%d"), TFMembers.Num());
        return;
    }
    if (IsNaturalValleyMode())
    {
        ARiverfrontUnit* Blue = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-24.0, 20.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(24.0, 20.0));
        Selected = Blue;
        Focus = FVector2D(0.0, 14.0);
        bLowAngle = false;
        Zoom = 0.72;
        CameraYawOffset = 0.0;
        Notice.Reset();
        return;
    }

    const double Span = GetSandboxSize() >= 200.0 ? 45.0 : 18.0;
    ARiverfrontUnit* Blue = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-Span, 0.0));
    SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(Span, 0.0));
    Selected = Blue;
    Focus = FVector2D::ZeroVector;
    bLowAngle = false;
    Zoom = GetSandboxSize() >= 200.0 ? 0.92 : 0.34;
    CameraYawOffset = 0.0;
    Notice = TEXT("Sandbox ready — drop Cover Walls, press G for Frag, V for Smoke, B to Bound, or spawn units");
}

void ARiverfrontController::TickTFSimTest(double Now)
{
    if (!bTFSimTest || !Environment) return;
    const FBox2D Bounds = Environment->GetPlayableBounds();
    const double Elapsed = Now - TFSimStartAt;
    if (TFSimPhase == 0 && IsVoiceDaemonConnected(Now) && Elapsed >= 2.0)
    {
        // Phase 1: Issue MOVE 16 16 with ZERO enemies on map (reproduces blind Steel Rain & HQ-strand test!)
        TFSimPhase = 1;
        SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
        if (const FRiverfrontTaskForce* TF = GetTaskForceBySlot(1))
        {
            SendTaskForceCommandEvent(Now, *TF, TEXT("move"), TEXT("16 16"), TEXT(""));
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TFSIM_PHASE phase=1 cmd=MOVE_16_16 t=%.1f"), Now);
        }
    }
    else if (TFSimPhase == 1 && Elapsed >= 24.0)
    {
        // Phase 2: Spawn 4 Taliban squads in exact match formation after march begins
        TFSimPhase = 2;
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(186.6, 2.1));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(131.8, 11.6));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(180.2, 69.1));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(188.7, 146.5));
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TFSIM_PHASE phase=2 cmd=SPAWN_4_OPFOR t=%.1f"), Now);
    }
    if (Now >= TFSimNextStatAt)
    {
        TFSimNextStatAt = Now + 15.0;
        int32 OpforAlive = 0;
        int32 AlliedAlive = 0;
        for (const ARiverfrontUnit* U : Units)
        {
            if (!U || !U->IsAlive() || U->IsEmbarked()) continue;
            if (U->GetSide() == ERiverfrontSide::Opfor) ++OpforAlive;
            else ++AlliedAlive;
            double MinEnemyM = 9999.0;
            bool bLos = false;
            if (U->GetSide() == ERiverfrontSide::Allied)
            {
                for (const ARiverfrontUnit* E : Units)
                {
                    if (!E || !E->IsAlive() || E->GetSide() != ERiverfrontSide::Opfor) continue;
                    const double D = FVector2D::Distance(U->GetGroundPosition(), E->GetGroundPosition());
                    if (D < MinEnemyM) MinEnemyM = D;
                    if (!bLos && PersonallySpots(*U, *E) && U->CanDirectFire(*E)) bLos = true;
                }
            }
            const FVector2D P = U->GetGroundPosition();
            UE_LOG(LogTemp, Display,
                TEXT("RIVERFRONT_TFSIM_STAT t=%.1f unit=%s grid=%s x=%.1f y=%.1f hp=%d/%d pos=%s disc=%s mov=%d fire=%d los=%d nearE=%.0fm"),
                Now, *U->GetCallsign(), *RiverfrontGrid::WorldToGrid4(P, Bounds), P.X, P.Y,
                U->GetCombat().Health, U->GetCombat().MaxHealth,
                U->IsInfantry() ? ARiverfrontUnit::AttackPostureLabel(U->GetAttackPosture()) : TEXT("STD"),
                U->DisciplineLabel(), U->IsMoving() ? 1 : 0, U->IsRecentlyFiring(Now) ? 1 : 0,
                bLos ? 1 : 0, MinEnemyM < 9000.0 ? MinEnemyM : -1.0);
        }
        if ((TFSimPhase >= 2 && (OpforAlive == 0 || AlliedAlive == 0)) || Elapsed >= 210.0)
        {
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TFSIM_DONE t=%.1f elapsed=%.1f allied=%d opfor=%d"),
                Now, Elapsed, AlliedAlive, OpforAlive);
            UKismetSystemLibrary::QuitGame(GetWorld(), this, EQuitPreference::Quit, true);
        }
    }
}

ARiverfrontUnit* ARiverfrontController::SpawnSandboxUnit(ERiverfrontUnitType Type, ERiverfrontSide Side, FVector2D Position)
{
    if (!Environment)
    {
        return nullptr;
    }
    auto* House = Environment->HouseAt(Position);
    const bool RoofOnly = Side == ERiverfrontSide::Allied || IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
    const int Floor = House ? House->FreeFloor(RoofOnly) : INDEX_NONE;
    if (House && ((Type != ERiverfrontUnitType::Infantry && Type != ERiverfrontUnitType::SniperTeam && Type != ERiverfrontUnitType::TaskForceCommander) || Floor == INDEX_NONE ||
        Algo::AnyOf(House->Occupants,[Side](const auto& U)
        { return U.IsValid() && !U->IsWiped() && U->GetSide() != Side; })))
    {
        Notice = TEXT("No friendly infantry position available in this house");
        return nullptr;
    }
    if (House) Position = House->Center;
    ++SandboxSpawnCounter;
    const TCHAR* Prefix = TEXT("UNIT");
    if (Side == ERiverfrontSide::Allied)
    {
        switch (Type)
        {
        case ERiverfrontUnitType::Infantry: Prefix = TEXT("ALPHA"); break;
        case ERiverfrontUnitType::SniperTeam: Prefix = TEXT("LONGBOW"); break;
        case ERiverfrontUnitType::TaskForceCommander: Prefix = TEXT("HQ"); break;
        case ERiverfrontUnitType::Armor: Prefix = TEXT("ROVER"); break;
        case ERiverfrontUnitType::Humvee: Prefix = TEXT("JACKAL"); break;
        case ERiverfrontUnitType::Mortar: Prefix = TEXT("REDLEG"); break;
        case ERiverfrontUnitType::BlackHawk: Prefix = TEXT("CHALK"); break;
        case ERiverfrontUnitType::Apache: Prefix = TEXT("VIPER"); break;
        default: break;
        }
    }
    else
    {
        switch (Type)
        {
        case ERiverfrontUnitType::Infantry: Prefix = TEXT("CINDER"); break;
        case ERiverfrontUnitType::SniperTeam: Prefix = TEXT("SHADE"); break;
        case ERiverfrontUnitType::Armor: Prefix = TEXT("LANCER"); break;
        case ERiverfrontUnitType::DShK: Prefix = TEXT("DSHK"); break;
        case ERiverfrontUnitType::Technical: Prefix = TEXT("TECHNICAL"); break;
        default: break;
        }
    }
    const FString Callsign = FString::Printf(TEXT("%s %d"), Prefix, SandboxSpawnCounter);
    ARiverfrontUnit* Unit = GetWorld()->SpawnActor<ARiverfrontUnit>();
    Unit->Initialize(Environment, Callsign, Position, Type, Side);
    if (House)
    {
        House->Occupants[Floor] = Unit;
        Unit->OccupyHouse(House->Center, House->Base, Floor);
    }
    Units.Add(Unit);
    if (Unit->IsMortar() && (!MortarSection || !MortarSection->IsAlive()))
    {
        MortarSection = Unit;
        MortarAmmo = RiverfrontMortarDefaultAmmo;
    }
    Notice = FString::Printf(TEXT("Spawned %s at (%.0f, %.0f)"), *Callsign, Position.X, Position.Y);
    if (House) Notice = FString::Printf(TEXT("%s occupies %s"),*Callsign,Floor == 2 ? TEXT("roof") : Floor == 1 ? TEXT("upper floor") : TEXT("ground floor"));
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SANDBOX_SPAWN unit=%s side=%s x=%.1f y=%.1f"),
        *Callsign, Side == ERiverfrontSide::Allied ? TEXT("ALLIED") : TEXT("OPFOR"), Position.X, Position.Y);
    return Unit;
}

void ARiverfrontController::DeleteUnit(ARiverfrontUnit* Target)
{
    if (!Target)
    {
        return;
    }
    if (Target->IsBlackHawk() && Target->GetEmbarkedSquad())
    {
        ARiverfrontUnit* Carried = Target->GetEmbarkedSquad();
        Target->StopOrders();
        DeleteUnit(Carried);
    }
    for (ARiverfrontUnit* Other : Units)
    {
        if (Other && Other != Target && Other->GetAttackTarget() == Target)
        {
            Other->StopOrders();
        }
    }
    SelectedUnits.Remove(Target);
    if (Selected == Target)
    {
        Selected = SelectedUnits.IsEmpty() ? nullptr : SelectedUnits[0].Get();
    }
    if (MortarSection == Target)
    {
        CancelMortarMission();
        MortarSection = nullptr;
        for (ARiverfrontUnit* Candidate : Units)
        {
            if (Candidate && Candidate != Target && Candidate->IsAlive() && Candidate->IsMortar())
            {
                MortarSection = Candidate;
                break;
            }
        }
    }
    if (SpeakingSquad.Get() == Target)
    {
        SpeakingSquad.Reset();
    }
    Units.Remove(Target);
    Target->Destroy();
}

void ARiverfrontController::DeleteSelectedSandboxUnit()
{
    PruneInvalidSelections();
    if (!IsSandboxMode() || bOperational || SelectedUnits.IsEmpty())
    {
        return;
    }
    TArray<ARiverfrontUnit*> ToDelete;
    for (ARiverfrontUnit* Unit : SelectedUnits)
    {
        if (Unit)
        {
            ToDelete.Add(Unit);
        }
    }
    const int32 Count = ToDelete.Num();
    const FString FirstName = (Count > 0 && ToDelete[0]) ? ToDelete[0]->GetCallsign() : TEXT("unit");
    for (ARiverfrontUnit* Unit : ToDelete)
    {
        DeleteUnit(Unit);
    }
    Notice = (Count == 1)
        ? FString::Printf(TEXT("Removed %s"), *FirstName)
        : FString::Printf(TEXT("Removed %d units"), Count);
}

const TCHAR* ARiverfrontController::GetSandboxWallOrientationLabel() const
{
    switch (SandboxWallOrientation & 3)
    {
    case 0: return TEXT("E (US)");
    case 1: return TEXT("S");
    case 2: return TEXT("W (OP)");
    default: return TEXT("N");
    }
}

void ARiverfrontController::RotateSandboxPropOrientation()
{
    if (!IsSandboxMode() || bBoardMenu)
    {
        return;
    }
    SandboxWallOrientation = (SandboxWallOrientation + 1) % 4;
    Notice = FString::Printf(TEXT("Prop facing: %s"), GetSandboxWallOrientationLabel());
}

void ARiverfrontController::CancelSandboxPlacement()
{
    if (bSandboxPlacing || bSandboxPlacingWall || bSandboxPlacingConcealment || bBoundOrderMode || bFragOrderMode
        || bSmokeOrderMode || bSuppressOrderMode || bAT4OrderMode || bMortarAreaOrderMode || bMortarTargetedOrderMode
        || bCASZoneOrderMode || bAttackMoveOrderMode || bHasPinnedHoverGridBox)
    {
        bSandboxPlacing = false;
        bSandboxPlacingWall = false;
        bSandboxPlacingConcealment = false;
        bBoundOrderMode = false;
        bFragOrderMode = false;
        bSmokeOrderMode = false;
        bSuppressOrderMode = false;
        bAT4OrderMode = false;
        bMortarAreaOrderMode = false;
        bHasPinnedHoverGridBox = false;
        bMortarTargetedOrderMode = false;
        bCASZoneOrderMode = false;
        bAttackMoveOrderMode = false;
        Notice.Reset();
    }
}

void ARiverfrontController::ClearAllSandboxUnits()
{
    CancelMortarMission();
    CancelOffMapArtillery(false);
    OffMapArtyMission = FRiverfrontOffMapArtyMission();
    MortarAmmo = RiverfrontMortarDefaultAmmo;
    bMortarAreaOrderMode = false;
    bMortarTargetedOrderMode = false;
    CASMission = FRiverfrontCASMission();
    QRFMission = FRiverfrontQRFMission();
    bCASZoneOrderMode = false;
    PendingShots.Reset();
    PendingBulletImpacts.Reset();
    PendingGrenades.Reset();
    PendingApacheRockets.Reset();
    PendingApacheFlares.Reset();
    ApacheRadioQueue.Reset();
    ApacheRadioCaption.Reset();
    ApacheRadioUntil = 0.0;
    ApacheRadioTail = 0.0;
    ActiveBodyCaptures.Reset();
    ShotEffects.Reset();
    if (BulletPuffSystem)
    {
        BulletPuffSystem->ClearAll();
    }
    SpeakingSquad.Reset();
    Selected = nullptr;
    MortarSection = nullptr;
    TArray<TObjectPtr<ARiverfrontUnit>> Copy = Units;
    Units.Reset();
    for (ARiverfrontUnit* Unit : Copy)
    {
        if (Unit)
        {
            Unit->Destroy();
        }
    }
    Notice = TEXT("Arena cleared");
}

void ARiverfrontController::SetSandboxArenaSize(double NewSizeMetres)
{
    if (!Environment || !Environment->IsSandbox())
    {
        return;
    }
    Environment->ResizeSandbox(NewSizeMetres);
    const FBox2D& Bounds = Environment->GetPlayableBounds();
    for (ARiverfrontUnit* Unit : Units)
    {
        if (Unit && Unit->IsAlive() && !Unit->IsEmbarked())
        {
            Unit->ClampToBounds(Bounds);
        }
    }
    Focus = FVector2D::ZeroVector;
    bLowAngle = false;
    Zoom = NewSizeMetres >= 200.0 ? 0.92 : 0.34;
    Notice = FString::Printf(TEXT("Arena resized to %.0fx%.0fm"), NewSizeMetres, NewSizeMetres);
}

bool ARiverfrontController::HandleSandboxClick(FVector2D Mouse, int32 ViewWidth, int32 ViewHeight)
{
    if ((ViewHeight < 720 && !IsInputKeyDown(EKeys::F3)) || !SandboxPanelBounds().IsInsideOrOn(Mouse))
    {
        return false;
    }
    if (Size80Bounds().IsInsideOrOn(Mouse))
    {
        if (IsNaturalValleyMode() && Environment)
        {
            Environment->SetNaturalValleyBiome(false);
            Notice = TEXT("Biome switched to Temperate Valley");
        }
        else
        {
            SetSandboxArenaSize(80.0);
        }
        return true;
    }
    if (Size260Bounds().IsInsideOrOn(Mouse))
    {
        if (IsNaturalValleyMode() && Environment)
        {
            Environment->SetNaturalValleyBiome(true);
            Notice = TEXT("Biome switched to Arid Afghan");
        }
        else
        {
            SetSandboxArenaSize(260.0);
        }
        return true;
    }
    if (AIToggleBounds().IsInsideOrOn(Mouse))
    {
        bSandboxAIEnabled = !bSandboxAIEnabled;
        bOppositionAlerted = bSandboxAIEnabled;
        if (!bSandboxAIEnabled)
        {
            for (ARiverfrontUnit* Unit : Units)
            {
                if (Unit && Unit->IsAlive())
                {
                    Unit->StopOrders();
                }
            }
        }
        Notice = bSandboxAIEnabled ? TEXT("Sandbox AI: ENGAGING") : TEXT("Sandbox AI: HOLD FIRE");
        return true;
    }
    if (SideToggleBounds().IsInsideOrOn(Mouse))
    {
        SandboxSpawnSide = (SandboxSpawnSide == ERiverfrontSide::Allied) ? ERiverfrontSide::Opfor : ERiverfrontSide::Allied;
        SandboxSpawnType = ERiverfrontUnitType::Infantry;
        if (bSandboxPlacing)
        {
            Notice = FString::Printf(TEXT("Click ground to spawn %s"), SandboxUnitLabel(SandboxSpawnType, SandboxSpawnSide));
        }
        return true;
    }

    const int32 OptionCount = (SandboxSpawnSide == ERiverfrontSide::Allied)
        ? UE_ARRAY_COUNT(AlliedSpawnOptions) : UE_ARRAY_COUNT(OpforSpawnOptions);
    for (int32 i = 0; i < OptionCount; ++i)
    {
        if (PaletteButtonBounds(i).IsInsideOrOn(Mouse))
        {
            const ERiverfrontUnitType Picked = (SandboxSpawnSide == ERiverfrontSide::Allied)
                ? AlliedSpawnOptions[i].Type : OpforSpawnOptions[i].Type;
            if (bSandboxPlacing && SandboxSpawnType == Picked)
            {
                CancelSandboxPlacement();
            }
            else
            {
                SandboxSpawnType = Picked;
                bSandboxPlacing = true;
                bSandboxPlacingWall = false;
                bSandboxPlacingConcealment = false;
                bBoundOrderMode = false;
                bFragOrderMode = false;
                bSmokeOrderMode = false;
                Notice = FString::Printf(TEXT("Click ground to spawn %s (RMB/Esc cancels)"),
                    SandboxUnitLabel(SandboxSpawnType, SandboxSpawnSide));
            }
            return true;
        }
    }

    // Cover placement and facing
    for (int32 i = 0; i < UE_ARRAY_COUNT(CoverOptions); ++i)
    {
        if (CoverButtonBounds(i).IsInsideOrOn(Mouse))
        {
            const ERiverfrontCoverType Picked = CoverOptions[i].Type;
            if (bSandboxPlacingWall && SandboxCoverType == Picked)
            {
                CancelSandboxPlacement();
            }
            else
            {
                bSandboxPlacing = false;
                bSandboxPlacingConcealment = false;
                bBoundOrderMode = false;
                bFragOrderMode = false;
                bSmokeOrderMode = false;
                bSandboxPlacingWall = true;
                SandboxCoverType = Picked;
                Notice = FString::Printf(TEXT("Click ground to place %s (%s) — Space to rotate, RMB/Esc cancels"),
                    ARiverfrontEnvironment::CoverTypeLabel(SandboxCoverType),
                    GetSandboxWallOrientationLabel());
            }
            return true;
        }
    }
    if (FBox2D(FVector2D(126,226), FVector2D(223,246)).IsInsideOrOn(Mouse))
    {
        RotateSandboxPropOrientation();
        return true;
    }

    // 5 Concealment types + Clear All Props (index 5)
    for (int32 i = 0; i < UE_ARRAY_COUNT(ConcealOptions); ++i)
    {
        if (ConcealButtonBounds(i).IsInsideOrOn(Mouse))
        {
            const ERiverfrontConcealmentType Picked = ConcealOptions[i].Type;
            if (bSandboxPlacingConcealment && SandboxConcealmentType == Picked)
            {
                CancelSandboxPlacement();
            }
            else
            {
                bSandboxPlacing = false;
                bSandboxPlacingWall = false;
                bBoundOrderMode = false;
                bFragOrderMode = false;
                bSmokeOrderMode = false;
                bSandboxPlacingConcealment = true;
                SandboxConcealmentType = Picked;
                Notice = FString::Printf(TEXT("Click ground to place %s (%s) — Space to rotate, RMB/Esc cancels"),
                    ARiverfrontEnvironment::ConcealmentTypeLabel(SandboxConcealmentType),
                    GetSandboxWallOrientationLabel());
            }
            return true;
        }
    }
    if (ConcealButtonBounds(5).IsInsideOrOn(Mouse))
    {
        if (Environment)
        {
            Environment->ClearSandboxWalls();
        }
        bSandboxPlacingWall = false;
        bSandboxPlacingConcealment = false;
        Notice = TEXT("Cover & concealment cleared");
        return true;
    }

    if (ActionButtonBounds(0).IsInsideOrOn(Mouse))
    {
        DeleteSelectedSandboxUnit();
        return true;
    }
    if (ActionButtonBounds(1).IsInsideOrOn(Mouse))
    {
        ClearAllSandboxUnits();
        return true;
    }
    if (ActionButtonBounds(2).IsInsideOrOn(Mouse))
    {
        SetUpSandboxRoster();
        return true;
    }
    return true;
}

void ARiverfrontHUD::DrawSandboxControls(const ARiverfrontController& Controller)
{
    if (Canvas->ClipY < 720 && !Controller.IsInputKeyDown(EKeys::F3))
    {
        Text(TEXT("Hold F3 for placement tools"), {17, 64}, SandboxPale, 0.88f);
        return;
    }
    const FBox2D Panel = SandboxPanelBounds();
    DrawRect(SandboxSlate, Panel.Min.X, Panel.Min.Y, Panel.GetSize().X, Panel.GetSize().Y);
    DrawRect(SandboxCyan, Panel.Min.X, Panel.Min.Y, 2.0f, Panel.GetSize().Y);

    FVector2D Mouse(-1.0, -1.0);
    Controller.GetMousePosition(Mouse.X, Mouse.Y);

    auto DrawBtn = [&](const FBox2D& Rect, const FString& Label, bool bActive, FLinearColor Accent, FLinearColor LabelColor)
    {
        const bool bHover = Rect.IsInsideOrOn(Mouse);
        const FLinearColor Bg = bActive ? SandboxButtonActive : (bHover ? FLinearColor(0.085f, 0.14f, 0.15f, 0.98f) : SandboxButtonBg);
        DrawRect(Bg, Rect.Min.X, Rect.Min.Y, Rect.GetSize().X, Rect.GetSize().Y);
        if (bActive || bHover)
        {
            DrawRect(Accent, Rect.Min.X, Rect.Min.Y, 2.5f, Rect.GetSize().Y);
        }
        Text(Label, {Rect.GetCenter().X, Rect.Min.Y + 3.5}, bActive ? SandboxPale : LabelColor, 0.90f, true);
    };

    if (Controller.IsNaturalValleyMode())
    {
        const bool bArid = Controller.IsNaturalValleyAridBiome();
        DrawBtn(Size80Bounds(), TEXT("TEMPERATE"), !bArid, SandboxCyan, SandboxPale);
        DrawBtn(Size260Bounds(), TEXT("ARID AFGHAN"), bArid, SandboxWarm, SandboxPale);
    }
    else
    {
        const bool bIs80 = Controller.GetSandboxSize() < 150.0;
        DrawBtn(Size80Bounds(), TEXT("160x160m"), bIs80, SandboxCyan, SandboxPale);
        DrawBtn(Size260Bounds(), TEXT("520x520m"), !bIs80, SandboxCyan, SandboxPale);
    }

    const bool bAI = Controller.IsSandboxAIEnabled();
    DrawBtn(AIToggleBounds(), bAI ? TEXT("AI: ENGAGE") : TEXT("AI: HOLD"), bAI, SandboxWarm, SandboxPale);

    const bool bAllied = Controller.GetSandboxSpawnSide() == ERiverfrontSide::Allied;
    DrawBtn(SideToggleBounds(), bAllied ? TEXT("SIDE: ALLIES") : TEXT("SIDE: OPFOR"), true,
        bAllied ? SandboxAllied : SandboxOpfor, SandboxPale);

    Text(Controller.IsSandboxPlacing() ? TEXT("CLICK GROUND TO PLACE") : TEXT("SPAWN UNIT PALETTE"),
        {24.0, 124.0}, Controller.IsSandboxPlacing() ? SandboxWarm : SandboxMuted, 0.84f);

    const int32 OptionCount = bAllied ? UE_ARRAY_COUNT(AlliedSpawnOptions) : UE_ARRAY_COUNT(OpforSpawnOptions);
    const FLinearColor SideColor = bAllied ? SandboxAllied : SandboxOpfor;
    for (int32 i = 0; i < OptionCount; ++i)
    {
        const FSandboxUnitOption& Opt = bAllied ? AlliedSpawnOptions[i] : OpforSpawnOptions[i];
        const bool bArmed = Controller.IsSandboxPlacing() && Controller.GetSandboxSpawnType() == Opt.Type;
        DrawBtn(PaletteButtonBounds(i), Opt.Label, bArmed, SideColor, SandboxPale);
    }

    const FLinearColor ConcealGreen(0.46f, 0.86f, 0.48f, 1.0f);
    Text(Controller.IsSandboxPlacingWall() ? TEXT("PLACE COVER") : TEXT("COVER"),
        {24.0, 233.0}, Controller.IsSandboxPlacingWall() ? SandboxWarm : SandboxMuted, 0.84f);
    for (int32 i = 0; i < UE_ARRAY_COUNT(CoverOptions); ++i)
    {
        const bool bArmed = Controller.IsSandboxPlacingWall() && Controller.GetSandboxCoverType() == CoverOptions[i].Type;
        DrawBtn(CoverButtonBounds(i), CoverOptions[i].Label, bArmed, SandboxCyan, SandboxPale);
    }
    DrawBtn(FBox2D(FVector2D(126,226), FVector2D(223,246)), FString::Printf(TEXT("Face: %s"), Controller.GetSandboxWallOrientationLabel()),
        false, SandboxCyan, SandboxPale);

    Text(Controller.IsSandboxPlacingConcealment() ? TEXT("CLICK GROUND: CONCEAL") : TEXT("CONCEALMENT (5 TYPES)"),
        {24.0, 341.0}, Controller.IsSandboxPlacingConcealment() ? ConcealGreen : SandboxMuted, 0.84f);
    for (int32 i = 0; i < UE_ARRAY_COUNT(ConcealOptions); ++i)
    {
        const bool bArmed = Controller.IsSandboxPlacingConcealment() && Controller.GetSandboxConcealmentType() == ConcealOptions[i].Type;
        DrawBtn(ConcealButtonBounds(i), ConcealOptions[i].Label, bArmed, ConcealGreen, SandboxPale);
    }
    DrawBtn(ConcealButtonBounds(5), TEXT("Clr Props"), false, SandboxWarm, SandboxPale);

    DrawBtn(ActionButtonBounds(0), TEXT("Del"), false, SandboxOpfor, SandboxPale);
    DrawBtn(ActionButtonBounds(1), TEXT("Clear"), false, SandboxWarm, SandboxPale);
    DrawBtn(ActionButtonBounds(2), TEXT("Reset"), false, SandboxCyan, SandboxPale);

    // Live projected 3D footprint outline when placing Cover or Concealment
    if ((Controller.IsSandboxPlacingWall() || Controller.IsSandboxPlacingConcealment()) && !Panel.IsInsideOrOn(Mouse))
    {
        FVector2D Ground;
        if (Controller.GetGroundPointAtCursor(Ground))
        {
            const bool bNS = Controller.IsSandboxWallNorthSouth();
            const bool bIsCover = Controller.IsSandboxPlacingWall();
            double Len = 6.0;
            double Thick = 1.0;
            if (bIsCover)
            {
                switch (Controller.GetSandboxCoverType())
                {
                case ERiverfrontCoverType::AfghanHouse: Len = Thick = 12.4; break;
                case ERiverfrontCoverType::JerseyWall: Len = 6.4; Thick = 0.78; break;
                case ERiverfrontCoverType::SandbagEmplacement: Len = 5.4; Thick = 1.40; break;
                case ERiverfrontCoverType::HescoBastion: Len = 6.0; Thick = 1.18; break;
                case ERiverfrontCoverType::RubblePile: Len = 5.8; Thick = 1.55; break;
                case ERiverfrontCoverType::HiluxWreck: Len = 5.4; Thick = 2.05; break;
                case ERiverfrontCoverType::T72Wreck: Len = 6.9; Thick = 3.55; break;
                case ERiverfrontCoverType::BMP2Wreck: Len = 6.8; Thick = 3.10; break;
                }
            }
            else
            {
                switch (Controller.GetSandboxConcealmentType())
                {
                case ERiverfrontConcealmentType::TallGrass: Len = 6.0; Thick = 4.6; break;
                case ERiverfrontConcealmentType::DenseBrush: Len = 5.8; Thick = 2.2; break;
                case ERiverfrontConcealmentType::WoodlandCopse: Len = 6.8; Thick = 5.6; break;
                case ERiverfrontConcealmentType::CamoNetting: Len = 5.8; Thick = 3.8; break;
                case ERiverfrontConcealmentType::Cornfield: Len = 6.4; Thick = 4.6; break;
                case ERiverfrontConcealmentType::SmokeScreen: Len = 6.8; Thick = 3.2; break;
                }
            }
            const double HX = (bNS ? Thick : Len) * 0.5;
            const double HY = (bNS ? Len : Thick) * 0.5;
            const FLinearColor OutlineColor = bIsCover ? SandboxCyan : ConcealGreen;
            const FVector2D CornerXY[4] = {
                FVector2D(Ground.X - HX, Ground.Y - HY),
                FVector2D(Ground.X + HX, Ground.Y - HY),
                FVector2D(Ground.X + HX, Ground.Y + HY),
                FVector2D(Ground.X - HX, Ground.Y + HY),
            };
            const FVector Corners[4] = {
                FVector(CornerXY[0].X * SandboxMetre, CornerXY[0].Y * SandboxMetre, (Controller.GetSurfaceZ(CornerXY[0]) + 0.15) * SandboxMetre),
                FVector(CornerXY[1].X * SandboxMetre, CornerXY[1].Y * SandboxMetre, (Controller.GetSurfaceZ(CornerXY[1]) + 0.15) * SandboxMetre),
                FVector(CornerXY[2].X * SandboxMetre, CornerXY[2].Y * SandboxMetre, (Controller.GetSurfaceZ(CornerXY[2]) + 0.15) * SandboxMetre),
                FVector(CornerXY[3].X * SandboxMetre, CornerXY[3].Y * SandboxMetre, (Controller.GetSurfaceZ(CornerXY[3]) + 0.15) * SandboxMetre),
            };
            FVector2D Screen[4];
            bool bAllOk = true;
            for (int32 i = 0; i < 4; ++i)
            {
                bAllOk &= Controller.ProjectWorldLocationToScreen(Corners[i], Screen[i]);
            }
            if (bAllOk)
            {
                for (int32 i = 0; i < 4; ++i)
                {
                    DrawLine(Screen[i].X, Screen[i].Y, Screen[(i + 1) % 4].X, Screen[(i + 1) % 4].Y, OutlineColor, 2.0f);
                }
                if (bIsCover)
                {
                    // Draw directional facing arrow showing front parapet direction (+X East/US, +Y South, -X West/OPFOR, -Y North)
                    const int32 Sign = Controller.GetSandboxWallFacingSign();
                    const FVector2D FaceDir = bNS ? FVector2D(double(Sign), 0.0) : FVector2D(0.0, double(Sign));
                    const FVector2D PerpDir(-FaceDir.Y, FaceDir.X);
                    const double FrontDist = (bNS ? HX : HY);
                    const FVector2D BaseW = Ground + FaceDir * FrontDist;
                    const FVector2D TipW = Ground + FaceDir * (FrontDist + 1.65);
                    const FVector2D WingLW = TipW - FaceDir * 0.55 + PerpDir * 0.45;
                    const FVector2D WingRW = TipW - FaceDir * 0.55 - PerpDir * 0.45;
                    FVector2D BaseS, TipS, WingLS, WingRS;
                    const double BaseZCm = (Controller.GetSurfaceZ(BaseW) + 0.20) * SandboxMetre;
                    const double TipZCm = (Controller.GetSurfaceZ(TipW) + 0.20) * SandboxMetre;
                    if (Controller.ProjectWorldLocationToScreen(FVector(BaseW.X * SandboxMetre, BaseW.Y * SandboxMetre, BaseZCm), BaseS)
                        && Controller.ProjectWorldLocationToScreen(FVector(TipW.X * SandboxMetre, TipW.Y * SandboxMetre, TipZCm), TipS)
                        && Controller.ProjectWorldLocationToScreen(FVector(WingLW.X * SandboxMetre, WingLW.Y * SandboxMetre, TipZCm), WingLS)
                        && Controller.ProjectWorldLocationToScreen(FVector(WingRW.X * SandboxMetre, WingRW.Y * SandboxMetre, TipZCm), WingRS))
                    {
                        DrawLine(BaseS.X, BaseS.Y, TipS.X, TipS.Y, SandboxWarm, 2.5f);
                        DrawLine(TipS.X, TipS.Y, WingLS.X, WingLS.Y, SandboxWarm, 2.5f);
                        DrawLine(TipS.X, TipS.Y, WingRS.X, WingRS.Y, SandboxWarm, 2.5f);
                    }
                }
            }
            const TCHAR* PropName = bIsCover
                ? ARiverfrontEnvironment::CoverTypeLabel(Controller.GetSandboxCoverType())
                : ARiverfrontEnvironment::ConcealmentTypeLabel(Controller.GetSandboxConcealmentType());
            Text(FString::Printf(TEXT("+ %s [%s]  (Space: rotate)"), PropName, Controller.GetSandboxWallOrientationLabel()),
                {Mouse.X + 14.0, Mouse.Y - 18.0}, OutlineColor, 0.94f);
        }
    }
    // Live placement cursor reticle when placing a unit on the sandbox ground
    else if (Controller.IsSandboxPlacing() && !Panel.IsInsideOrOn(Mouse))
    {
        FVector2D Ground;
        if (Controller.GetGroundPointAtCursor(Ground))
        {
            const FLinearColor Reticle = bAllied ? SandboxAllied : SandboxOpfor;
            DrawLine(Mouse.X - 10.0f, Mouse.Y, Mouse.X + 10.0f, Mouse.Y, Reticle, 1.8f);
            DrawLine(Mouse.X, Mouse.Y - 10.0f, Mouse.X, Mouse.Y + 10.0f, Reticle, 1.8f);
            Text(FString::Printf(TEXT("+ %s  (%.0f, %.0f)"),
                SandboxUnitLabel(Controller.GetSandboxSpawnType(), Controller.GetSandboxSpawnSide()),
                Ground.X, Ground.Y), {Mouse.X + 14.0, Mouse.Y - 18.0}, Reticle, 0.94f);
        }
    }
}

void ARiverfrontController::RunFragCapture()
{
    if (!IsSandboxMode() || !Environment)
    {
        return;
    }
    if (CaptureStage == 0)
    {
        // Long-range (37 m) wall-to-wall M67 frag lob thrown while staying strictly crouched behind cover!
        ClearAllSandboxUnits();
        Environment->ClearSandboxWalls();
        Environment->AddSandboxCoverWall(FVector2D(-17.0, 0.0), true);
        Environment->AddSandboxCoverWall(FVector2D(17.0, 0.0), true);
        ARiverfrontUnit* Alpha = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-18.4, 0.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(18.4, 0.0));
        // Hold AI move-to-engage so both squads stay stacked on their cover walls while Alpha lobs a 37 m frag from behind cover!
        bSandboxAIEnabled = false;
        bOppositionAlerted = false;
        Selected = Alpha;
        bLowAngle = true;
        Focus = FVector2D(-16.8, 0.0);
        Zoom = 0.088;
        CameraYawOffset = 34.0;
        UpdateCamera(0.0f, true);
        CaptureStage = 1;
        return;
    }

    if (CaptureStage == 1 && CaptureTime >= 1.85)
    {
        // Lob M67 frag 37 m directly behind OPFOR's east concrete wall (x = 17.0) without leaving cover!
        IssueHandGrenade(FVector2D(18.8, 0.0));
        CaptureStage = 2;
    }

    if (bCaptureFrames)
    {
        FVector2D DesiredFocus(-16.5, 0.0);
        double DesiredZoom = 0.105;
        if (CaptureTime >= 1.50 && CaptureTime < 3.05)
        {
            // Close-up on thrower staying strictly crouched behind west wall while arm whips over the lip!
            DesiredFocus = FVector2D(-16.8, 0.0);
            DesiredZoom = 0.088;
        }
        else if (CaptureTime >= 3.05 && CaptureTime < 4.35)
        {
            // Track high-arc 38 m lob sailing across the open lane over OPFOR's east wall
            const double T = FMath::SmoothStep(3.05, 4.35, CaptureTime);
            DesiredFocus = FVector2D(FMath::Lerp(-14.0, 17.5, T), 0.0);
            DesiredZoom = 0.21;
        }
        else if (CaptureTime >= 4.35)
        {
            // Close onto OPFOR behind the east wall for the 2 bounces, rolling fuse ring, and M67 shrapnel detonation!
            DesiredFocus = FVector2D(18.4, 0.0);
            DesiredZoom = 0.122;
        }
        Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, 0.05f, 2.8f);
        Zoom = FMath::FInterpTo(Zoom, DesiredZoom, 0.05f, 2.4f);

        if (CaptureTime >= 0.25 && CaptureTime < 8.40 && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("frag-frame-%04d"), FrameIndex++));
        }
        else if (CaptureTime >= 8.55)
        {
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
        return;
    }

    // Still-keyframe proof captures when -RiverfrontFrames is omitted
    if (CaptureStage == 2 && CaptureTime >= 2.05)
    {
        Focus = FVector2D(-5.2, 0.0);
        Zoom = 0.120;
        UpdateCamera(0.0f, true);
        Capture(TEXT("frag-windup"));
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 2.88)
    {
        Focus = FVector2D(3.8, 0.0);
        Zoom = 0.155;
        UpdateCamera(0.0f, true);
        Capture(TEXT("frag-arc-over-wall"));
        CaptureStage = 4;
    }
    else if (CaptureStage == 4 && CaptureTime >= 3.75)
    {
        Focus = FVector2D(11.5, 0.0);
        Zoom = 0.122;
        UpdateCamera(0.0f, true);
        Capture(TEXT("frag-bounce-fuse"));
        CaptureStage = 5;
    }
    else if (CaptureStage == 5 && CaptureTime >= 4.55)
    {
        Capture(TEXT("frag-detonation-behind-cover"));
        CaptureStage = 6;
    }
    else if (CaptureStage == 6 && CaptureTime >= 5.40)
    {
        Capture(TEXT("frag-aftermath-suppressed"));
        CaptureStage = 7;
    }
    else if (CaptureStage == 7 && CaptureTime >= 5.75)
    {
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 8;
    }
}

void ARiverfrontController::RunSmokeCapture()
{
    if (!IsSandboxMode() || !Environment)
    {
        return;
    }
    if (CaptureStage == 0)
    {
        // M18 Smoke Grenade proof: Allied squad throws smoke into open kill zone, smoke blooms & cuts off
        // OPFOR long-range fire, then ALPHA advances straight through the drifting translucent smoke curtain!
        ClearAllSandboxUnits();
        Environment->ClearSandboxWalls();
        Environment->AddSandboxCoverWall(FVector2D(-12.2, 0.0), true);
        Environment->AddSandboxCoverWall(FVector2D(12.2, 0.0), true);
        ARiverfrontUnit* Alpha = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-14.0, 0.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(14.0, 0.0));
        bSandboxAIEnabled = true;
        bOppositionAlerted = true;
        Selected = Alpha;
        bLowAngle = true;
        Focus = FVector2D(-3.5, 0.0);
        Zoom = 0.22;
        CameraYawOffset = 22.0;
        NextFrameCapture = 0.05;
        UpdateCamera(0.0f, true);
        CaptureStage = 1;
        return;
    }

    ARiverfrontUnit* Alpha = Units.Num() >= 1 ? Units[0].Get() : nullptr;

    if (CaptureStage == 1 && CaptureTime >= 1.00)
    {
        // Allied soldier pulls pin & lobs M18 smoke canister right into the advance corridor ("SMOKE OUT!")
        Selected = Alpha;
        IssueSmokeGrenade(FVector2D(-3.2, -1.6));
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 5.10)
    {
        // Smoke curtain has bloomed & severed OPFOR's long-range fire — advance straight through the heart of the cloud!
        if (Alpha && Alpha->IsAlive())
        {
            Alpha->OrderMove(FVector2D(-3.2, -1.6));
            Notice = FString::Printf(TEXT("%s advancing through M18 smoke screen!"), *Alpha->GetCallsign());
        }
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 8.20)
    {
        // Continue seamlessly through the billowing translucent cloud out onto the eastern flank
        if (Alpha && Alpha->IsAlive())
        {
            Alpha->OrderMove(FVector2D(4.8, -1.6));
        }
        CaptureStage = 4;
    }

    if (bCaptureFrames)
    {
        FVector2D DesiredFocus(-3.5, 0.0);
        double DesiredZoom = 0.22;
        double DesiredYaw = 22.0;
        if (CaptureTime >= 1.00 && CaptureTime < 2.25)
        {
            // Close onto Allied soldier behind west cover wall for overhand M18 throw ("SMOKE OUT!")
            DesiredFocus = FVector2D(-11.4, 0.0);
            DesiredZoom = 0.125;
            DesiredYaw = 30.0;
        }
        else if (CaptureTime >= 2.25 && CaptureTime < 3.60)
        {
            // Track cylindrical M18 canister arcing over wall & bouncing onto the open grass
            DesiredFocus = FVector2D(-4.8, 0.0);
            DesiredZoom = 0.165;
            DesiredYaw = 24.0;
        }
        else if (CaptureTime >= 3.60 && CaptureTime < 5.40)
        {
            // Frame translucent white smoke curtain blooming across the kill zone & cutting off OPFOR fire
            DesiredFocus = FVector2D(-1.2, 0.0);
            DesiredZoom = 0.188;
            DesiredYaw = 20.0;
        }
        else if (CaptureTime >= 5.40)
        {
            // Track ALPHA running straight into & emerging through the billowing translucent smoke (CONCEALED: SMOKE)
            const FVector2D AlphaPos = (Alpha && Alpha->IsAlive()) ? Alpha->GetGroundPosition() : FVector2D(-2.5, 0.0);
            DesiredFocus = AlphaPos * 0.62 + FVector2D(-1.5, -0.3) * 0.38;
            DesiredZoom = 0.168;
            DesiredYaw = 24.0;
        }
        Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, 0.05f, 2.4f);
        Zoom = FMath::FInterpTo(Zoom, DesiredZoom, 0.05f, 2.0f);
        CameraYawOffset = FMath::FInterpTo(CameraYawOffset, DesiredYaw, 0.05f, 2.0f);

        if (CaptureTime >= 0.05 && CaptureTime < 13.55 && CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("smoke-frame-%04d"), FrameIndex++));
            NextFrameCapture = CaptureTime + 0.049;
        }
        else if (CaptureTime >= 13.70)
        {
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
        return;
    }

    // Still-keyframe proof captures when -RiverfrontFrames is omitted
    if (CaptureStage == 2 && CaptureTime >= 1.75)
    {
        Focus = FVector2D(-11.4, 0.0);
        Zoom = 0.120;
        CameraYawOffset = 30.0;
        UpdateCamera(0.0f, true);
        Capture(TEXT("smoke-throw-windup"));
        CaptureStage = 10;
    }
    else if (CaptureStage == 10 && CaptureTime >= 2.85)
    {
        Focus = FVector2D(-4.5, 0.0);
        Zoom = 0.160;
        CameraYawOffset = 24.0;
        UpdateCamera(0.0f, true);
        Capture(TEXT("smoke-canister-bounce"));
        CaptureStage = 11;
    }
    else if (CaptureStage == 11 && CaptureTime >= 4.95)
    {
        Focus = FVector2D(-1.2, 0.0);
        Zoom = 0.185;
        CameraYawOffset = 20.0;
        UpdateCamera(0.0f, true);
        Capture(TEXT("smoke-curtain-bloom"));
        if (Alpha && Alpha->IsAlive())
        {
            Alpha->OrderMove(FVector2D(-2.5, 0.0));
        }
        CaptureStage = 12;
    }
    else if (CaptureStage == 12 && CaptureTime >= 8.35)
    {
        if (Alpha && Alpha->IsAlive())
        {
            Alpha->OrderMove(FVector2D(4.5, -1.0));
            Focus = Alpha->GetGroundPosition();
        }
        Zoom = 0.165;
        CameraYawOffset = 24.0;
        UpdateCamera(0.0f, true);
        Capture(TEXT("smoke-squad-advancing-through"));
        CaptureStage = 13;
    }
    else if (CaptureStage == 13 && CaptureTime >= 11.20)
    {
        if (Alpha && Alpha->IsAlive())
        {
            Focus = Alpha->GetGroundPosition();
        }
        Zoom = 0.175;
        UpdateCamera(0.0f, true);
        Capture(TEXT("smoke-flank-emerge"));
        CaptureStage = 14;
    }
    else if (CaptureStage == 14 && CaptureTime >= 11.60)
    {
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 15;
    }
}

void ARiverfrontController::RunCoverShowcaseCapture()
{
    if (!IsSandboxMode() || !Environment)
    {
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("RiverfrontImpactReview")))
    {
        if (CaptureStage == 0)
        {
            ClearAllSandboxUnits();
            Environment->ClearSandboxWalls();
            Environment->AddSandboxCover({0, 0}, true, ERiverfrontCoverType::SandbagEmplacement);
            Environment->AddSandboxCover({0, 8}, true, ERiverfrontCoverType::RubblePile);
            bSandboxAIEnabled = false;
            ++CaptureStage;
        }
        if (CaptureStage == 1 && CaptureTime >= 4.0)
        {
            FRandomStream Stream(397);
            for (int32 I = 0; I < 90; ++I)
            {
                const double Y = (I % 2 ? 800.0 : 0.0) + Stream.FRandRange(-245.f, 245.f);
                const double Z = Environment->SurfaceZ({0, Y / 100.0}) * 100.0 + Stream.FRandRange(12.f, 114.f);
                const auto Hit = Environment->TraceBulletImpact({1400, Y, Z}, {0, Y, Z});
                if (Hit.bCanPockmark && Hit.bHitVerticalCover)
                    Environment->AddBulletPockmark(Hit.WorldPos, Hit.Normal, Hit.Surface);
            }
            ++CaptureStage;
        }
        bLowAngle = true;
        Focus = FVector2D(0.55, CaptureStage >= 4 ? 8.0 : 0.0);
        Zoom = 0.031;
        CameraYawOffset = CaptureStage == 3 || CaptureStage == 5 ? -39.0 : -110.0;
        UpdateCamera(0.0f, true);
        if (CaptureStage >= 2 && CaptureStage <= 5 && CaptureTime >= 4.0 + CaptureStage * 1.5)
        {
            Capture(FString::Printf(TEXT("impact-%d"), CaptureStage));
            ++CaptureStage;
        }
        if (CaptureStage == 6 && CaptureTime >= 12.0)
        {
            Environment->ClearBulletPockmarksInBounds(FBox2D(FVector2D(-1,5), FVector2D(1,11)));
            ++CaptureStage;
        }
        if (CaptureStage == 7 && CaptureTime >= 12.5)
        {
            Capture(TEXT("impact-cleared"));
            ++CaptureStage;
        }
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("RiverfrontLineReview")))
    {
        const bool bSingle = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontSingleWall"));
        if (CaptureStage == 0)
        {
            ClearAllSandboxUnits();
            Environment->ClearSandboxWalls();
            Environment->AddSandboxCover({0, 0}, true, ERiverfrontCoverType::SandbagEmplacement, 1);
            if (!bSingle) Environment->AddSandboxCover({0, 5.6}, true, ERiverfrontCoverType::SandbagEmplacement, 1);
            Selected = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, {-12, 0});
            SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, {33, 0});
            bSandboxAIEnabled = bOppositionAlerted = false;
            CaptureStage = 1;
        }
        if (!Selected || Units.Num() != 2) return;
        bLowAngle = true;
        const bool bIdle = CaptureTime < 5.0;
        Focus = bIdle ? Selected->GetSoldierWorldPos2D(6) :
            (CaptureTime < 16.0 ? FVector2D(-1.8, 2.7) : FVector2D(bSingle ? -3.5 : -1.1, 0.0));
        CameraYawOffset = bIdle ? -100.0 : CaptureTime < 16.0 ? -78.0 : -34.0;
        Zoom = bIdle ? 0.026 : CaptureTime < 16.0 ? 0.10 : 0.042;
        UpdateCamera(0.0f, true);
        if (CaptureStage == 1 && CaptureTime >= 4.5)
        {
            Capture(TEXT("idle-sling"));
            ++CaptureStage;
        }
        else if (CaptureStage == 2 && CaptureTime >= 5.0)
        {
            Selected->OrderMoveToCover({-1.34, 0}, {1, 0}, false);
            ++CaptureStage;
        }
        else if (CaptureStage == 3 && CaptureTime >= 14.0)
        {
            int32 Near = 0, Adjacent = 0;
            double Gap = 1000;
            for (int32 I = 0; I < Selected->GetSoldierCount(); ++I)
            {
                const FVector2D P = Selected->GetSoldierWorldPos2D(I);
                if (FMath::Abs(P.X + 1.22) < 0.3)
                {
                    Near += FMath::Abs(P.Y) < 2.7;
                    Adjacent += FMath::Abs(P.Y - 5.6) < 2.7;
                }
                for (int32 J = 0; J < I; ++J)
                    Gap = FMath::Min(Gap, FVector2D::Distance(P, Selected->GetSoldierWorldPos2D(J)));
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_LINE_REVIEW primary=%d adjacent=%d prone=%d min_gap=%.3f"),
                Near, Adjacent, Selected->CountCombatPoses().X, Gap);
            Capture(TEXT("defensive-line"));
            ++CaptureStage;
        }
        else if (CaptureStage == 4 && CaptureTime >= 15.0)
        {
            bOppositionAlerted = true;
            Selected->OrderAttack(*Units[1]);
            NextFrameCapture = 16.5;
            ++CaptureStage;
        }
        else if (CaptureStage == 5 && CaptureTime >= NextFrameCapture && CaptureTime < 20.0)
        {
            Capture(FString::Printf(TEXT("aim-%02d"), FrameIndex++));
            NextFrameCapture += 0.5;
        }
        return;
    }
    if (CaptureStage == 0)
    {
        ClearAllSandboxUnits();
        Environment->ClearSandboxWalls();
        // Front row (X = -9): all 7 Cover types spaced cleanly along Y = -27, -18, -9, 0, +9, +18, +27
        Environment->AddSandboxCover(FVector2D(-9.0, -27.0), true, ERiverfrontCoverType::JerseyWall);
        Environment->AddSandboxCover(FVector2D(-9.0, -18.0), true, ERiverfrontCoverType::SandbagEmplacement);
        Environment->AddSandboxCover(FVector2D(-9.0, -9.0), true, ERiverfrontCoverType::HescoBastion);
        Environment->AddSandboxCover(FVector2D(-9.0, 0.0), true, ERiverfrontCoverType::RubblePile);
        Environment->AddSandboxCover(FVector2D(-9.0, 9.0), true, ERiverfrontCoverType::HiluxWreck);
        Environment->AddSandboxCover(FVector2D(-9.0, 18.0), true, ERiverfrontCoverType::T72Wreck);
        Environment->AddSandboxCover(FVector2D(-9.0, 27.0), true, ERiverfrontCoverType::BMP2Wreck);

        // Second row (X = +7): all 5 static Concealment types spaced cleanly along Y = -20, -10, 0, +10, +20
        Environment->AddSandboxConcealment(FVector2D(7.0, -20.0), true, ERiverfrontConcealmentType::TallGrass);
        Environment->AddSandboxConcealment(FVector2D(7.0, -10.0), true, ERiverfrontConcealmentType::DenseBrush);
        Environment->AddSandboxConcealment(FVector2D(7.0, 0.0), true, ERiverfrontConcealmentType::WoodlandCopse);
        Environment->AddSandboxConcealment(FVector2D(7.0, 10.0), true, ERiverfrontConcealmentType::CamoNetting);
        Environment->AddSandboxConcealment(FVector2D(7.0, 20.0), true, ERiverfrontConcealmentType::Cornfield);

        // Allied infantry squads occupying Cover (Sandbags, Hilux Wreck, T-72 Wreck) & Concealment (Tall Grass, Sheer Camo Net, Cornfield)
        ARiverfrontUnit* CovSquad = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-11.4, -18.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-11.8, 9.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-12.5, 18.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(7.0, -20.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(7.0, 10.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(7.0, 20.0));
        ARiverfrontUnit* Opfor = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(24.0, -10.0));
        bSandboxAIEnabled = false;
        bOppositionAlerted = false;
        Selected = CovSquad;
        if (CovSquad && Opfor)
        {
            CovSquad->MarkCoverCue(GetWorld()->GetTimeSeconds() + 24.0, ERiverfrontCoverType::SandbagEmplacement, 55);
        }
        bLowAngle = true;
        Focus = FVector2D(-1.0, 0.0);
        Zoom = 0.56;
        CameraYawOffset = 16.0;
        UpdateCamera(0.0f, true);
        CaptureStage = 1;
        return;
    }

    if (bCaptureFrames)
    {
        // Smooth 14.5-second showcase pan: wide overview -> 7 Cover sweep (incl. Hilux, T-72, BMP-2) -> 5 Concealment sweep (Cornfield, sheer Camo Net, Woods, leafy Brush, Tall Grass)!
        FVector2D DesiredFocus(-1.0, 0.0);
        double DesiredZoom = 0.56;
        double DesiredYaw = 16.0;
        if (CaptureTime < 2.2)
        {
            DesiredFocus = FVector2D(-1.0, 0.0);
            DesiredZoom = 0.56;
            DesiredYaw = 16.0;
        }
        else if (CaptureTime < 8.6)
        {
            // Sweep along all 7 Cover types (Jersey -> Sandbags -> Hesco -> Rubble -> Hilux -> T-72 -> BMP-2)
            const double T = FMath::SmoothStep(2.2, 8.4, CaptureTime);
            DesiredFocus = FVector2D(-9.0, FMath::Lerp(-26.0, 27.0, T));
            DesiredZoom = (T > 0.52) ? 0.165 : 0.145;
            DesiredYaw = 34.0;
        }
        else
        {
            // Sweep along all 5 Concealment types (Cornfield -> Sheer Camo Net -> Woods -> Leafy Brush -> Tall Grass)
            const double T = FMath::SmoothStep(8.6, 14.2, CaptureTime);
            DesiredFocus = FVector2D(7.0, FMath::Lerp(20.0, -20.0, T));
            DesiredZoom = 0.165;
            DesiredYaw = 28.0;
        }
        Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, 0.05f, 3.0f);
        Zoom = FMath::FInterpTo(Zoom, DesiredZoom, 0.05f, 2.6f);
        CameraYawOffset = FMath::FInterpTo(CameraYawOffset, DesiredYaw, 0.05f, 2.5f);
        UpdateCamera(0.05f, true);
        if (CaptureTime >= 0.20 && CaptureTime < 14.60 && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("cover-frame-%04d"), FrameIndex++));
        }
        else if (CaptureTime >= 14.80)
        {
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
        return;
    }

    // Keyframe close-up stills when -RiverfrontFrames is omitted
    if (CaptureStage == 1 && CaptureTime >= 0.6)
    {
        Focus = FVector2D(-1.0, 0.0);
        Zoom = 0.56;
        CameraYawOffset = 16.0;
        UpdateCamera(0.0f, true);
        Capture(TEXT("cover-concealment-overview"));
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 1.3)
    {
        Focus = FVector2D(-9.0, 18.0);
        Zoom = 0.20;
        CameraYawOffset = 34.0;
        UpdateCamera(0.0f, true);
        Capture(TEXT("cover-wrecks-hilux-t72-bmp2"));
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 2.0)
    {
        Focus = FVector2D(7.0, 14.0);
        Zoom = 0.18;
        CameraYawOffset = 28.0;
        UpdateCamera(0.0f, true);
        Capture(TEXT("conceal-camonet-cornfield"));
        CaptureStage = 4;
    }
    else if (CaptureStage == 4 && CaptureTime >= 2.7)
    {
        Focus = FVector2D(7.0, -10.0);
        Zoom = 0.165;
        CameraYawOffset = 28.0;
        UpdateCamera(0.0f, true);
        Capture(TEXT("conceal-brush-grass"));
        CaptureStage = 5;
    }
    else if (CaptureStage == 5 && CaptureTime >= 3.2)
    {
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 6;
    }
}

void ARiverfrontController::RunAT4Capture()
{
    if (!IsSandboxMode() || !Environment)
    {
        return;
    }

    if (CaptureStage == 0)
    {
        // Close-up M136 AT4 proof showcase:
        //   1) US Infantry rifleman (Soldier[3]) behind concrete cover with AT4 visibly slung diagonally across his back
        //   2) Smooth unsling -> right-shoulder deployment cleanly ABOVE the 120 cm wall crest -> massive white rear backblast + front muzzle puff + 84 mm HEAT rocket into OPFOR armor -> discard expended tube -> return to M4A1
        //   3) Second US squad in open ground deploying & firing AT4 standing/braced into second OPFOR armor!
        ClearAllSandboxUnits();
        Environment->ClearSandboxWalls();
        Environment->AddSandboxCover(FVector2D(-6.0, -2.0), true, ERiverfrontCoverType::JerseyWall);

        ARiverfrontUnit* AlphaCover = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-7.2, -2.0));
        ARiverfrontUnit* OpforArmor1 = SpawnSandboxUnit(ERiverfrontUnitType::Armor, ERiverfrontSide::Opfor, FVector2D(15.5, -2.0));
        ARiverfrontUnit* BravoOpen = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-5.0, 14.5));
        SpawnSandboxUnit(ERiverfrontUnitType::Armor, ERiverfrontSide::Opfor, FVector2D(17.0, 14.5));

        bSandboxAIEnabled = false;
        bOppositionAlerted = false;
        Selected = AlphaCover;
        if (AlphaCover && OpforArmor1)
        {
            // Face East toward armor while staying calm behind cover so AT4 on back is clearly showcased first
            AlphaCover->MarkCoverCue(GetWorld()->GetTimeSeconds() + 3.0, ERiverfrontCoverType::JerseyWall, 50);
        }
        bLowAngle = true;
        // Start tight behind-3/4 on Soldier[3] (AT4 carrier) so the slung diagonal AT4 tube across his rucksack is unmistakable!
        if (AlphaCover)
        {
            const FVector CarrierCm = AlphaCover->SoldierDisplayPosition(RiverfrontUSAT4CarrierIndex);
            Focus = FVector2D(CarrierCm.X / 100.0, CarrierCm.Y / 100.0);
        }
        else
        {
            Focus = FVector2D(-9.5, -4.5);
        }
        Zoom = 0.036;
        CameraYawOffset = -148.0; // Rear-3/4 view showing back pack & diagonal slung AT4!
        NextFrameCapture = 0.05;
        UpdateCamera(0.0f, true);
        Notice = TEXT("1. M136 AT4 Carried Stowed — diagonally slung across US rifleman's back while carrying M4A1");
        CaptureStage = 1;
        return;
    }

    ARiverfrontUnit* AlphaCover = Units.Num() >= 1 ? Units[0].Get() : nullptr;
    ARiverfrontUnit* OpforArmor1 = Units.Num() >= 2 ? Units[1].Get() : nullptr;
    ARiverfrontUnit* BravoOpen = Units.Num() >= 3 ? Units[2].Get() : nullptr;
    ARiverfrontUnit* OpforArmor2 = Units.Num() >= 4 ? Units[3].Get() : nullptr;

    if (CaptureStage == 1 && CaptureTime >= 2.60 && AlphaCover && OpforArmor1)
    {
        Selected = AlphaCover;
        IssueAT4Fire(OpforArmor1->GetGroundPosition(), OpforArmor1);
        Notice = TEXT("2. Deploying AT4 Over Cover — stowing M4A1, shouldering cleanly above 120 cm concrete wall!");
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 3.92)
    {
        Notice = TEXT("3. BACKBLAST! Fiery+white rear cone, compact forward muzzle mushroom, spinning 84mm dart + vapor wake!");
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 5.35)
    {
        Notice = TEXT("4. Expended single-use AT4 tube physically dropped onto grass — rifleman returns to M4A1!");
        CaptureStage = 4;
    }
    else if (CaptureStage == 4 && CaptureTime >= 7.50 && BravoOpen && OpforArmor2)
    {
        Selected = BravoOpen;
        IssueAT4Fire(OpforArmor2->GetGroundPosition(), OpforArmor2);
        Notice = TEXT("5. Open-Ground Standing AT4 — clear shooter, directional backblast, physical tube drop & HEAT impact!");
        CaptureStage = 5;
    }

    if (bCaptureFrames)
    {
        FVector2D Carrier1(-9.5, -4.5);
        if (AlphaCover && AlphaCover->IsAlive())
        {
            const FVector Pos = AlphaCover->SoldierDisplayPosition(RiverfrontUSAT4CarrierIndex);
            Carrier1 = FVector2D(Pos.X / 100.0, Pos.Y / 100.0);
        }
        FVector2D Carrier2(-7.5, 12.0);
        if (BravoOpen && BravoOpen->IsAlive())
        {
            const FVector Pos = BravoOpen->SoldierDisplayPosition(RiverfrontUSAT4CarrierIndex);
            Carrier2 = FVector2D(Pos.X / 100.0, Pos.Y / 100.0);
        }

        FVector2D DesiredFocus = Carrier1;
        double DesiredZoom = 0.032;
        double DesiredYaw = -152.0;
        if (CaptureTime < 1.95)
        {
            // Tight rear-3/4 orbit showcasing the slung AT4 tube on the carrier's back!
            const double T = FMath::SmoothStep(0.0, 1.95, CaptureTime);
            DesiredFocus = Carrier1;
            DesiredZoom = 0.032;
            DesiredYaw = FMath::Lerp(-152.0, -118.0, T);
        }
        else if (CaptureTime < 4.22)
        {
            // Crisp SIDE-PROFILE close-up through shouldering AND launch (t = 3.95s):
            // proves fiery+white rear backblast & compact forward muzzle mushroom NEVER obscure the shooter!
            DesiredFocus = Carrier1 + FVector2D(0.4, 0.0);
            DesiredZoom = 0.072;
            DesiredYaw = -84.0;
        }
        else if (CaptureTime < 5.35)
        {
            // Smooth pan right tracking the spinning 84mm rocket + wispy vapor/shimmer wake slamming into OPFOR Armor 1!
            DesiredFocus = FMath::Lerp(Carrier1, FVector2D(15.5, -2.0), 0.62);
            DesiredZoom = 0.165;
            DesiredYaw = -72.0;
        }
        else if (CaptureTime < 7.15)
        {
            // Close-up back on Carrier 1 showing the physical dropped AT4 tube resting on the grass beside him while holding M4A1!
            DesiredFocus = Carrier1 + FVector2D(0.0, 0.45);
            DesiredZoom = 0.044;
            DesiredYaw = -96.0;
        }
        else if (CaptureTime < 9.55)
        {
            // Open-ground standing AT4 close side-profile right through launch (t = 8.85s) AND watching the physical tube
            // drop, tumble, and bounce onto the grass beside the soldier (t = 9.19..9.55s)!
            DesiredFocus = Carrier2 + FVector2D(0.5, 0.2);
            DesiredZoom = 0.078;
            DesiredYaw = -86.0;
        }
        else
        {
            // Widen smoothly to show the HEAT detonation on OPFOR Armor 2 while the dropped tube rests on the grass!
            DesiredFocus = FMath::Lerp(Carrier2, FVector2D(17.0, 14.5), 0.56);
            DesiredZoom = 0.185;
            DesiredYaw = -70.0;
        }

        Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, 0.05f, 4.0f);
        Zoom = FMath::FInterpTo(Zoom, DesiredZoom, 0.05f, 3.6f);
        CameraYawOffset = FMath::FInterpTo(CameraYawOffset, DesiredYaw, 0.05f, 3.6f);

        if (CaptureTime >= 0.05 && CaptureTime < 12.20 && CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("at4-frame-%04d"), FrameIndex++));
            NextFrameCapture = CaptureTime + 0.049;
        }
        else if (CaptureTime >= 12.35)
        {
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
    }
}

void ARiverfrontController::RunTechnicalCapture()
{
    if (!IsSandboxMode() || !Environment)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();

    if (CaptureStage == 0)
    {
        ClearAllSandboxUnits();
        SetSandboxArenaSize(80.0);
        Environment->ClearSandboxWalls();

        // US Rifle Squad on the west side vs Revision 2 Taliban Technical (Desert Toyota Pickup + Bed DShK, Driver & Gunner)
        ARiverfrontUnit* Alpha = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-17.0, 1.5));
        ARiverfrontUnit* Tech = SpawnSandboxUnit(ERiverfrontUnitType::Technical, ERiverfrontSide::Opfor, FVector2D(18.0, -2.5));
        bSandboxAIEnabled = false;
        bOppositionAlerted = true;
        Selected = Alpha;

        bLowAngle = true;
        Focus = FVector2D(18.0, -2.5);
        Zoom = 0.064;
        CameraYawOffset = -46.0; // Front-left 3/4 matching reference photo: TOYOTA grille, circular wheel arches, deep-dish rims!
        NextFrameCapture = 1.25; // Allow 1.2s shader warmup so desert livery renders crisp from frame 0!
        UpdateCamera(0.0f, true);
        Notice = TEXT("1. Taliban Technical Rev 2 — Sculpted Toyota Pickup, Circular Arches, Off-Road Tires & Shocks");
        CaptureStage = 1;
        return;
    }

    ARiverfrontUnit* Alpha = Units.Num() >= 1 ? Units[0].Get() : nullptr;
    ARiverfrontUnit* Tech = Units.Num() >= 2 ? Units[1].Get() : nullptr;

    // Stage 1 (t = 1.85 s): Start driving forward -> gradual acceleration (rear squat / nose lift), wheel travel & braking nose-dive!
    if (CaptureStage == 1 && CaptureTime >= 1.85 && Tech && Alpha && Tech->IsAlive())
    {
        Tech->OrderMove(FVector2D(4.5, -2.5));
        Notice = TEXT("2. Gradual Acceleration & Suspension — rear squat, independent wheel travel & smooth braking nose-dive!");
        CaptureStage = 2;
    }
    // Stage 2 (t = 5.10 s): Fire 12.7 mm DShK burst after braking rebound settle -> rocks pickup shocks!
    else if (CaptureStage == 2 && CaptureTime >= 5.10 && Tech && Alpha && Tech->IsAlive())
    {
        PlayVolleyEffects(*Tech, *Alpha, Now);
        Notice = TEXT("3. Bed DShK 12.7mm Firing — recoil visibly rocks the pickup's off-road shocks!");
        CaptureStage = 3;
    }
    // Stage 3 (t = 6.10 s): US small arms rake the Hilux -> bullet holes & shattered windshield/windows!
    else if (CaptureStage == 3 && CaptureTime >= 6.10 && Alpha && Tech && Tech->IsAlive())
    {
        PlayVolleyEffects(*Alpha, *Tech, Now);
        ApplyCombatDamage(*Tech, Alpha, 8, false, ERiverfrontDamageClass::SmallArms);
        Notice = TEXT("4. Small Arms Hits — sheet-metal bullet holes & shattered cab windows!");
        CaptureStage = 4;
    }
    // Stage 4 (t = 7.00 s): Second rifle volley -> flat tires tilting suspension!
    else if (CaptureStage == 4 && CaptureTime >= 7.00 && Alpha && Tech && Tech->IsAlive())
    {
        PlayVolleyEffects(*Alpha, *Tech, Now);
        ApplyCombatDamage(*Tech, Alpha, 9, false, ERiverfrontDamageClass::SmallArms);
        Notice = TEXT("5. Flat Tires & Suspension Tilt — deflated rubber settles flush on grass!");
        CaptureStage = 5;
    }
    // Stage 5 (t = 7.95 s): Third rifle volley -> damaged engine pops hood ajar venting radiator steam & smoke!
    else if (CaptureStage == 5 && CaptureTime >= 7.95 && Alpha && Tech && Tech->IsAlive())
    {
        PlayVolleyEffects(*Alpha, *Tech, Now);
        ApplyCombatDamage(*Tech, Alpha, 8, false, ERiverfrontDamageClass::SmallArms);
        Notice = TEXT("6. Engine Damaged — sculpted hood pops ajar venting smoke & steam!");
        CaptureStage = 6;
    }
    // Stage 6 (t = 9.05 s): US Grenadier launches a 40 mm M203 grenade directly onto the Technical!
    else if (CaptureStage == 6 && CaptureTime >= 9.05 && Alpha && Tech && Tech->IsAlive())
    {
        LaunchGrenade(*Alpha, *Tech, 2, Now, 16);
        Notice = TEXT("7. 40 mm M203 Grenade Incoming — major explosive damage & active vehicle fire!");
        CaptureStage = 7;
    }
    // Stage 7 (t = 10.20 s): Update banner once 40 mm impact ignites flames & black oil smoke
    else if (CaptureStage == 7 && CaptureTime >= 10.20 && Tech && Tech->IsAlive())
    {
        if (!Tech->GetTechnicalDamage().bOnFire)
        {
            ApplyCombatDamage(*Tech, Alpha, 16, true, ERiverfrontDamageClass::Explosive40mm);
        }
        Notice = TEXT("8. 40 mm Hit — Technical ablaze with flickering flames & thick black smoke!");
        CaptureStage = 8;
    }
    // Stage 8 (t = 12.10 s): US Rifleman shoulders & fires the M136 AT-4 84 mm rocket straight into the Technical!
    else if (CaptureStage == 8 && CaptureTime >= 12.10 && Alpha && Tech && Tech->IsAlive())
    {
        Selected = Alpha;
        IssueAT4Fire(Tech->GetGroundPosition(), Tech);
        Notice = TEXT("9. US M136 AT-4 Deploying — 84 mm rocket incoming for catastrophic kill!");
        CaptureStage = 9;
    }
    // Stage 9 (t = 14.30 s): Post-AT4 catastrophic destruction banner!
    else if (CaptureStage == 9 && CaptureTime >= 14.30)
    {
        Notice = TEXT("10. CATASTROPHIC AT-4 KILL — truck breaks into 8 flying pieces & crew hurled as ragdolls!");
        CaptureStage = 10;
    }

    if (bCaptureFrames)
    {
        FVector2D TechPos = Tech ? Tech->GetGroundPosition() : FVector2D(4.5, -2.5);
        FVector2D AlphaPos = Alpha ? Alpha->GetGroundPosition() : FVector2D(-17.0, 1.5);

        FVector2D DesiredFocus = TechPos;
        double DesiredZoom = 0.064;
        double DesiredYaw = -46.0;

        if (CaptureTime < 2.2)
        {
            // Hero close-up showcasing TOYOTA grille, beige/brown retro livery, circular wheel arches & deep-dish rims!
            DesiredFocus = TechPos;
            DesiredZoom = 0.064;
            DesiredYaw = FMath::Lerp(-46.0, -68.0, FMath::Clamp((CaptureTime - 1.25) / 0.95, 0.0, 1.0));
        }
        else if (CaptureTime < 5.8)
        {
            // Tight side-profile tracking acceleration squat, 4-wheel bump travel, shock compression & braking nose-dive rebound!
            DesiredFocus = TechPos;
            DesiredZoom = 0.066;
            DesiredYaw = FMath::Lerp(-68.0, -86.0, (CaptureTime - 2.2) / 3.6);
        }
        else if (CaptureTime < 9.1)
        {
            // Close side-3/4 showcasing bullet holes, broken glass, squashed flat tires & popped smoking hood!
            DesiredFocus = TechPos;
            DesiredZoom = 0.072;
            DesiredYaw = FMath::Lerp(-86.0, -62.0, (CaptureTime - 5.8) / 3.3);
        }
        else if (CaptureTime < 12.2)
        {
            // Framing 40 mm grenade impact + leaping orange flames & thick black oil smoke
            DesiredFocus = TechPos;
            DesiredZoom = 0.092;
            DesiredYaw = FMath::Lerp(-62.0, -52.0, (CaptureTime - 9.1) / 3.1);
        }
        else if (CaptureTime < 13.55)
        {
            // Wide dramatic angle showing US AT-4 carrier firing & blazing backblast + rocket streaking toward Technical!
            DesiredFocus = FMath::Lerp(AlphaPos, TechPos, 0.44);
            DesiredZoom = 0.175;
            DesiredYaw = -78.0;
        }
        else if (CaptureTime < 16.4)
        {
            // Snap cleanly onto Technical for AT-4 impact (~14.25 s), massive fireball, 8 flying pieces & ragdoll crew flight!
            DesiredFocus = TechPos;
            DesiredZoom = 0.148;
            DesiredYaw = -52.0;
        }
        else
        {
            // Orbit around burning scorched skeleton, flat scattered doors/hood/wheels/DShK & sprawled ragdoll crew!
            const double T = FMath::Clamp((CaptureTime - 16.4) / 2.8, 0.0, 1.0);
            DesiredFocus = TechPos;
            DesiredZoom = 0.138;
            DesiredYaw = FMath::Lerp(-52.0, -112.0, T);
        }

        const float InterpSpeed = (CaptureTime < 5.6 || (CaptureTime >= 13.50 && CaptureTime <= 14.20)) ? 11.0f : 4.8f;
        Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, 0.05f, InterpSpeed);
        Zoom = FMath::FInterpTo(Zoom, DesiredZoom, 0.05f, InterpSpeed);
        CameraYawOffset = FMath::FInterpTo(CameraYawOffset, DesiredYaw, 0.05f, InterpSpeed);

        if (CaptureTime >= 1.25 && CaptureTime < 19.25 && CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("technical-frame-%04d"), FrameIndex++));
            NextFrameCapture = CaptureTime + 0.049;
        }
        else if (CaptureTime >= 19.40)
        {
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
    }
}

void ARiverfrontController::RunOrdnanceCapture()
{
    if (!IsSandboxMode() || !Environment)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();

    if (CaptureStage == 0)
    {
        ClearAllSandboxUnits();
        SetSandboxArenaSize(80.0);
        Environment->ClearSandboxWalls();
        Environment->ClearBulletPockmarks();

        // Stage a rich tactical firing range:
        // [0] US Rifle Squad (west), [1] OPFOR Squad w/ AK-47, PKM & RPG-7 (east), [2] OPFOR Taliban Technical (northeast)
        ARiverfrontUnit* Alpha = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-14.0, 0.0));
        ARiverfrontUnit* Opfor = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(13.0, -3.5));
        ARiverfrontUnit* Tech = SpawnSandboxUnit(ERiverfrontUnitType::Technical, ERiverfrontSide::Opfor, FVector2D(14.5, 5.5));
        // Add a low jersey cover wall near OPFOR so 40 mm & frag blasts show clear terrain/cover scale
        Environment->AddSandboxCover(FVector2D(10.0, -3.5), true, ERiverfrontCoverType::JerseyWall);
        bSandboxAIEnabled = false;
        bOppositionAlerted = true;
        Selected = Alpha;

        bLowAngle = true;
        Focus = FVector2D(-12.5, 0.0);
        Zoom = 0.095;
        CameraYawOffset = -45.0;
        NextFrameCapture = 1.25; // Shader warmup so volumetric flipbook PSOs are hot on frame 0
        UpdateCamera(0.0f, true);
        Notice = TEXT("1. US Rifle Squad — Real 5.56 mm M4A1 & 800 RPM M249 SAW Live Fire");
        CaptureStage = 1;
        return;
    }

    ARiverfrontUnit* Alpha = Units.Num() >= 1 ? Units[0].Get() : nullptr;
    ARiverfrontUnit* Opfor = Units.Num() >= 2 ? Units[1].Get() : nullptr;
    ARiverfrontUnit* Tech = Units.Num() >= 3 ? Units[2].Get() : nullptr;

    // Stage 1 (t = 1.45 s): US M4A1 controlled shots + M249 SAW burst
    if (CaptureStage == 1 && CaptureTime >= 1.45 && Alpha && Opfor && Alpha->IsAlive() && Opfor->IsAlive())
    {
        EmitShot(*Alpha, *Opfor, 0, Now, 0);
        PendingShots.Add({Alpha, Opfor, Now + 0.35, Alpha->GetOrderRevision(), 1, 0, false, FVector2D::ZeroVector});
        PendingShots.Add({Alpha, Opfor, Now + 0.72, Alpha->GetOrderRevision(), 3, 0, false, FVector2D::ZeroVector});
        // Real 6-round M249 SAW burst from US SAW gunner
        int32 SawIdx = 1;
        for (int32 i = 0; i < Alpha->GetSoldierCount(); ++i)
        {
            if (Alpha->GetSoldierSpec(i).Weapon == ERiverfrontSquadWeapon::M249SAW)
            {
                SawIdx = i;
                break;
            }
        }
        const double SawAt = Now + 1.15;
        PendingShots.Add({Alpha, Opfor, SawAt, Alpha->GetOrderRevision(), SawIdx, 1, false, FVector2D::ZeroVector});
        for (int32 p = 1; p < 6; ++p)
        {
            PendingShots.Add({Alpha, Opfor, SawAt + p * 0.075, Alpha->GetOrderRevision(), SawIdx, INDEX_NONE, false, FVector2D::ZeroVector});
        }
        CaptureStage = 2;
    }
    // Stage 2 (t = 4.05 s): OPFOR AK-47 shots + heavy 7.62x54R PKM burst!
    else if (CaptureStage == 2 && CaptureTime >= 4.05 && Opfor && Alpha && Opfor->IsAlive() && Alpha->IsAlive())
    {
        Notice = TEXT("2. OPFOR Squad — Real 7.62x39 mm AK-47 & Heavy 650 RPM 7.62x54R PKM Burst");
        EmitShot(*Opfor, *Alpha, 0, Now, 0);
        PendingShots.Add({Opfor, Alpha, Now + 0.38, Opfor->GetOrderRevision(), 1, 0, false, FVector2D::ZeroVector});
        PendingShots.Add({Opfor, Alpha, Now + 0.74, Opfor->GetOrderRevision(), 3, 0, false, FVector2D::ZeroVector});
        // Real 6-round PKM burst from OPFOR PKM gunner
        int32 PkmIdx = 2;
        for (int32 i = 0; i < Opfor->GetSoldierCount(); ++i)
        {
            if (Opfor->GetSoldierSpec(i).Weapon == ERiverfrontSquadWeapon::PKM)
            {
                PkmIdx = i;
                break;
            }
        }
        const double PkmAt = Now + 1.12;
        PendingShots.Add({Opfor, Alpha, PkmAt, Opfor->GetOrderRevision(), PkmIdx, 1, false, FVector2D::ZeroVector});
        for (int32 p = 1; p < 6; ++p)
        {
            PendingShots.Add({Opfor, Alpha, PkmAt + p * 0.093, Opfor->GetOrderRevision(), PkmIdx, INDEX_NONE, false, FVector2D::ZeroVector});
        }
        CaptureStage = 3;
    }
    // Stage 3 (t = 6.75 s): 40 mm M203 HE grenade launch & volumetric vertical earth/dirt geyser!
    else if (CaptureStage == 3 && CaptureTime >= 6.75 && Alpha && Opfor && Alpha->IsAlive() && Opfor->IsAlive())
    {
        Notice = TEXT("3. 40 mm M203 HE Grenade — 3D Volumetric Dirt Geyser, Scorch Crater & Real Blast Audio");
        LaunchGrenade(*Alpha, *Opfor, 2, Now, 4);
        CaptureStage = 4;
    }
    // Stage 4 (t = 9.55 s): M67 Frag Hand Grenade detonation right in front of the wall!
    else if (CaptureStage == 4 && CaptureTime >= 9.55 && Alpha && Alpha->IsAlive())
    {
        Notice = TEXT("4. M67 Frag Grenade — Crisp Flash, Volumetric Soot/Dirt Burst & Radial Steel Shrapnel");
        FRiverfrontPendingGrenade Frag;
        Frag.Attacker = Alpha;
        Frag.Target = nullptr;
        const FVector2D FragPt(7.2, -2.5);
        Frag.Impact = FVector(FragPt.X * 100.0, FragPt.Y * 100.0, Environment->SurfaceZ(FragPt) * 100.0 + 6.0);
        Frag.LandedAt = Now;
        Frag.ArrivesAt = Now + 0.25;
        Frag.Damage = 4;
        Frag.Kind = ERiverfrontShotKind::HandGrenade;
        Frag.bBounceCuePlayed = true;
        PendingGrenades.Add(Frag);
        CaptureStage = 5;
    }
    // Stage 5 (t = 12.15 s): OPFOR RPG-7 launch & blazing 3D volumetric fireball + supersonic shockwave!
    else if (CaptureStage == 5 && CaptureTime >= 12.15 && Opfor && Alpha && Opfor->IsAlive() && Alpha->IsAlive())
    {
        Notice = TEXT("5. RPG-7 Warhead — 3D Volumetric Fireball Mushroom, Ground Shockwave Ring & Crater");
        int32 RpgIdx = Opfor->GetSoldierCount() - 1;
        for (int32 i = 0; i < Opfor->GetSoldierCount(); ++i)
        {
            if (Opfor->GetSoldierSpec(i).Weapon == ERiverfrontSquadWeapon::RPG)
            {
                RpgIdx = i;
                break;
            }
        }
        // Launch real 3D RPG-7 warhead striking 4.5 m in front of US squad (full dramatic fireball + crater without killing AT4 carrier!)
        const FVector LaunchMuzzle = Opfor->FireVisual(RpgIdx, *Alpha, Now, true);
        const FVector2D RpgHitPt(-8.8, -1.8);
        const FVector DirectImpact(RpgHitPt.X * 100.0, RpgHitPt.Y * 100.0, Environment->SurfaceZ(RpgHitPt) * 100.0 + 52.0);
        const double FlightTime = 0.52;
        ShotEffects.Add({LaunchMuzzle, DirectImpact, Now, Opfor->GetSide(), ERiverfrontShotKind::RPG});
        PendingGrenades.Add({Opfor, Alpha, DirectImpact, Now + FlightTime, 0, ERiverfrontShotKind::RPG});
        if (ARiverfrontRPGRocket* Rocket = GetWorld()->SpawnActor<ARiverfrontRPGRocket>(LaunchMuzzle, (DirectImpact - LaunchMuzzle).Rotation()))
        {
            Rocket->Launch(LaunchMuzzle, DirectImpact, FlightTime);
        }
        PlaySpatialTake(RPGLaunchSounds, LastRPGLaunchSound, LaunchMuzzle, 0.88f, WeaponAttenuation);
        TriggerCameraShake(LaunchMuzzle, 0.20f);
        CaptureStage = 6;
    }
    // Stage 6 (t = 15.10 s): US M136 AT-4 84 mm anti-armor rocket destroying the Taliban Technical!
    else if (CaptureStage == 6 && CaptureTime >= 15.10 && Alpha && Tech && Alpha->IsAlive() && Tech->IsAlive())
    {
        Notice = TEXT("6. US M136 AT-4 vs Taliban Technical — Colossal Volumetric Fireball, Cook-Off & Camera Shake!");
        Selected = Alpha;
        IssueAT4Fire(Tech->GetGroundPosition(), Tech);
        CaptureStage = 7;
    }

    if (bCaptureFrames)
    {
        FVector2D DesiredFocus = FVector2D(0.0, 0.0);
        double DesiredZoom = 0.125;
        double DesiredYaw = -45.0;

        if (CaptureTime < 3.85)
        {
            // Close on US Rifle Squad firing M4A1 + M249 SAW
            DesiredFocus = FVector2D(-13.0, 0.0);
            DesiredZoom = 0.095;
            DesiredYaw = -45.0;
        }
        else if (CaptureTime < 6.60)
        {
            // Close on OPFOR Squad firing AK-47 + PKM
            DesiredFocus = FVector2D(12.2, -3.5);
            DesiredZoom = 0.098;
            DesiredYaw = -125.0;
        }
        else if (CaptureTime < 9.40)
        {
            // Frame 40 mm M203 detonation & towering volumetric earth geyser!
            DesiredFocus = FVector2D(11.8, -3.5);
            DesiredZoom = 0.125;
            DesiredYaw = -72.0;
        }
        else if (CaptureTime < 12.00)
        {
            // Frame M67 Frag detonation + crater + radial shrapnel fan!
            DesiredFocus = FVector2D(7.2, -2.5);
            DesiredZoom = 0.118;
            DesiredYaw = -65.0;
        }
        else if (CaptureTime < 15.00)
        {
            // Frame RPG-7 flight & blazing volumetric fireball + shockwave ring right in front of US squad!
            DesiredFocus = (CaptureTime < 12.55) ? FVector2D(1.5, -2.0) : FVector2D(-9.2, -1.5);
            DesiredZoom = (CaptureTime < 12.55) ? 0.165 : 0.128;
            DesiredYaw = -55.0;
        }
        else
        {
            // Frame US AT-4 firing -> slamming into Taliban Technical -> colossal volumetric fireball + cook-off!
            const FVector2D TechPos = Tech ? Tech->GetGroundPosition() : FVector2D(14.5, 5.5);
            DesiredFocus = (CaptureTime < 16.95) ? FVector2D(-2.0, 2.5) : TechPos;
            DesiredZoom = (CaptureTime < 16.95) ? 0.175 : 0.145;
            DesiredYaw = (CaptureTime < 16.95) ? -74.0 : -52.0;
        }

        Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, 0.05f, 6.5f);
        Zoom = FMath::FInterpTo(Zoom, DesiredZoom, 0.05f, 6.0f);
        CameraYawOffset = FMath::FInterpTo(CameraYawOffset, DesiredYaw, 0.05f, 6.0f);

        if (CaptureTime >= 1.25 && CaptureTime < 21.65 && CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("ordnance-frame-%04d"), FrameIndex++));
            NextFrameCapture = CaptureTime + 0.049;
        }
        else if (CaptureTime >= 21.80)
        {
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
    }
}

