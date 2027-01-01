#include "RiverfrontGame.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InputComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Landscape.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontGrenadeImpact.h"
#include "RiverfrontUnit.h"
#include "UnrealClient.h"

#include "RiverfrontGameInternal.h"

using namespace RiverfrontUI;

void ARiverfrontController::ParseProofFlags()
{
    struct FRiverfrontProofFlag
    {
        const TCHAR* Flag;
        bool ARiverfrontController::* Member;
    };

    static constexpr FRiverfrontProofFlag RiverfrontProofFlags[] = {
        { TEXT("RiverfrontFrames"),               &ARiverfrontController::bCaptureFrames },
        { TEXT("RiverfrontGrenadeFrames"),        &ARiverfrontController::bCaptureGrenadeFrames },
        { TEXT("RiverfrontCombatProof"),          &ARiverfrontController::bCaptureCombat },
        { TEXT("RiverfrontSquadProof"),           &ARiverfrontController::bCaptureSquad },
        { TEXT("RiverfrontInfantryArtProof"),     &ARiverfrontController::bCaptureInfantryArt },
        { TEXT("RiverfrontHumveeProof"),          &ARiverfrontController::bCaptureHumvee },
        { TEXT("RiverfrontRPGProof"),             &ARiverfrontController::bCaptureRPG },
        { TEXT("RiverfrontSupportUnitsProof"),    &ARiverfrontController::bCaptureSupportUnits },
        { TEXT("RiverfrontMortarProof"),          &ARiverfrontController::bCaptureMortar },
        { TEXT("RiverfrontMortarRadioProof"),     &ARiverfrontController::bCaptureMortarRadio },
        { TEXT("RiverfrontFragProof"),            &ARiverfrontController::bCaptureFrag },
        { TEXT("RiverfrontSmokeProof"),           &ARiverfrontController::bCaptureSmoke },
        { TEXT("RiverfrontCoverShowcaseProof"),   &ARiverfrontController::bCaptureCoverShowcase },
        { TEXT("RiverfrontAT4Proof"),             &ARiverfrontController::bCaptureAT4 },
        { TEXT("RiverfrontTechnicalProof"),       &ARiverfrontController::bCaptureTechnical },
        { TEXT("RiverfrontOrdnanceProof"),        &ARiverfrontController::bCaptureOrdnance },
        { TEXT("RiverfrontVillageProof"),         &ARiverfrontController::bCaptureVillage },
        { TEXT("RiverfrontPostureProof"),         &ARiverfrontController::bCapturePostureProof },
        { TEXT("RiverfrontCQCShowcase"),          &ARiverfrontController::bCaptureCQCShowcase },
        { TEXT("RiverfrontRescueProof"),          &ARiverfrontController::bCaptureRescueProof },
        { TEXT("RiverfrontCASQRFProof"),          &ARiverfrontController::bCaptureCASQRFProof },
        { TEXT("RiverfrontTerrainProof"),         &ARiverfrontController::bCaptureTerrainProof },
        { TEXT("RiverfrontTacticalShowcase"),     &ARiverfrontController::bCaptureTacticalShowcase },
        { TEXT("RiverfrontPerfBench"),            &ARiverfrontController::bCapturePerfBench },
    };

    FString Scenario;
    const bool bHasScenario = FParse::Value(FCommandLine::Get(), TEXT("RiverfrontScenario="), Scenario);
    for (const FRiverfrontProofFlag& Entry : RiverfrontProofFlags)
    {
        const bool bMatchedScenario = bHasScenario && Scenario.Equals(Entry.Flag, ESearchCase::IgnoreCase);
        this->*(Entry.Member) = FParse::Param(FCommandLine::Get(), Entry.Flag) || bMatchedScenario;
    }
}

void ARiverfrontController::Capture(const FString& Name)
{
    FScreenshotRequest::RequestScreenshot(FPaths::Combine(CaptureDirectory, Name + TEXT(".png")), false, false);
}

void ARiverfrontController::RunVillageCapture()
{
    if (!IsAfghanVillageMode() || FScreenshotRequest::IsScreenshotRequested())
    {
        return;
    }
    struct FShotCam { double T; FVector2D Focus; double Zoom; double Yaw; const TCHAR* Name; };
    static const FShotCam Shots[] = {
        {3.5, {0.0, 0.0}, 0.62, -35.0, TEXT("village-overview")},
        {4.4, {6.0, 14.0}, 0.16, -40.0, TEXT("village-mosque-bazaar")},
        {5.3, {36.0, -4.0}, 0.24, -55.0, TEXT("village-bridge-qala")},
        {6.2, {-86.0, 2.0}, 0.20, -28.0, TEXT("village-west-approach")},
    };
    const int32 ShotIdx = CaptureStage / 2;
    if (ShotIdx < UE_ARRAY_COUNT(Shots))
    {
        const FShotCam& S = Shots[ShotIdx];
        if ((CaptureStage % 2) == 0 && CaptureTime >= S.T)
        {
            bLowAngle = true;
            Focus = S.Focus;
            Zoom = S.Zoom;
            CameraYawOffset = S.Yaw;
            UpdateCamera(0.0f, true);
            ++CaptureStage;
        }
        else if ((CaptureStage % 2) == 1 && CaptureTime >= S.T + 0.35)
        {
            Capture(S.Name);
            ++CaptureStage;
        }
    }
    else if (CaptureStage == UE_ARRAY_COUNT(Shots) * 2 && CaptureTime >= 7.0)
    {
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        ++CaptureStage;
    }
}

void ARiverfrontController::RunPostureProofCapture()
{
    if (!Environment || (!IsSandboxMode() && !IsNaturalValleyMode()) || FScreenshotRequest::IsScreenshotRequested())
    {
        return;
    }

    auto FindSquad = [&](ERiverfrontSide InSide) -> ARiverfrontUnit*
    {
        for (ARiverfrontUnit* U : Units)
        {
            if (U && U->IsAlive() && U->IsInfantry() && U->GetSide() == InSide)
            {
                return U;
            }
        }
        return nullptr;
    };

    const bool bNV = IsNaturalValleyMode();
    const FVector2D T72Pos = bNV ? FVector2D(-6.0, 29.4) : FVector2D(-6.0, 5.0);
    const FVector2D HiluxPos = bNV ? FVector2D(11.0, 19.6) : FVector2D(13.5, 1.5);
    const FVector2D USStart = bNV ? FVector2D(-11.3, 30.8) : FVector2D(-8.6, 5.0);
    const FVector2D OpStart = bNV ? FVector2D(14.2, 18.0) : FVector2D(15.6, 1.5);
    const FVector2D ToThreat = (HiluxPos - T72Pos).GetSafeNormal();

    static double StageTimerBase = 0.0;
    static bool bCapturedClimb = false;
    static bool bCapturedDismount = false;
    static int32 OverallAuditOk = 1;

    auto RunAudit = [&](ARiverfrontUnit* US, const TCHAR* Label)
    {
        if (!US) return;
        int32 ZOk = 1, FOk = 1, TOk = 1;
        US->LogPostureAudit(Label, T72Pos, ToThreat, ZOk, FOk, TOk);
        if (!ZOk || !FOk || !TOk)
        {
            OverallAuditOk = 0;
        }
    };

    auto SetCam = [&](FVector2D LookAt, double InZoom, double InYawOffset, bool bInLowAngle = true)
    {
        bLowAngle = bInLowAngle;
        Focus = LookAt;
        Zoom = InZoom;
        CameraYawOffset = InYawOffset;
        UpdateCamera(0.0f, true);
    };

    if (CaptureStage == 0)
    {
        bCapturedClimb = false;
        bCapturedDismount = false;
        OverallAuditOk = 1;
        StageTimerBase = CaptureTime;
        if (!bNV)
        {
            Environment->SetSandboxGridVisible(false);
            Environment->ClearSandboxWalls();
            ClearAllSandboxUnits();

            // Fallback Sandbox layout matching Natural Valley orientation (EW T-72!)
            Environment->AddSandboxCover(T72Pos, false, ERiverfrontCoverType::T72Wreck, 1);
            Environment->AddSandboxCover(FVector2D(-4.5, 11.2), true, ERiverfrontCoverType::TreeTrunk, 1);
            Environment->AddSandboxCover(FVector2D(-1.5, 12.6), true, ERiverfrontCoverType::TreeTrunk, 1);
            Environment->AddSandboxCover(HiluxPos, false, ERiverfrontCoverType::HiluxWreck, -1);
            Environment->AddSandboxCover(FVector2D(-2.5, -13.0), false, ERiverfrontCoverType::RubblePile, 1);
            Environment->AddSandboxConcealment(FVector2D(-3.0, 12.0), true, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(13.5, 4.5), false, ERiverfrontConcealmentType::DenseBrush);
        }
        else
        {
            ClearAllSandboxUnits();
        }

        ARiverfrontUnit* US = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, USStart);
        ARiverfrontUnit* Op = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, OpStart);

        const double Now = GetWorld()->GetTimeSeconds();
        bSandboxAIEnabled = true;
        bOppositionAlerted = true;
        Selected = US;
        SelectedUnits.Reset();
        if (US) SelectedUnits.Add(US);

        if (US && Op)
        {
            US->SetCoverThreatHint(ToThreat);
            Op->SetCoverThreatHint(-ToThreat);
            // Suppress RPG/40mm/frag blasts during the posture proof capture ONLY so close-up animation shots aren't obscured by fireballs!
            US->DeferM203Launch(Now, 180.0);
            Op->DeferM203Launch(Now, 180.0);
            US->SetNextAIFragCheckAt(Now + 180.0);
            Op->SetNextAIFragCheckAt(Now + 180.0);
            US->OrderAttack(*Op);
            Op->SetOpforPosture(ERiverfrontOpforPosture::Defend, Now);
            Op->SetNextAITickAt(Now + 180.0);
            Op->OrderAttack(*US);
        }

        // Match user's exact close-up rear-quarter framing over the T-72 engine louvers looking toward the Hilux!
        SetCam(T72Pos + FVector2D(-1.8, 0.3), 0.115, bNV ? 120.0 : -84.0, true);
        CaptureStage = 1;
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_POSTURE_PROOF stage=init map=%s t72=(%.1f,%.1f) hilux=(%.1f,%.1f)"),
            bNV ? TEXT("NaturalValley") : TEXT("Sandbox"), T72Pos.X, T72Pos.Y, HiluxPos.X, HiluxPos.Y);
        return;
    }

    ARiverfrontUnit* US = FindSquad(ERiverfrontSide::Allied);
    if (CaptureStage == 1 && CaptureTime >= 5.6)
    {
        RunAudit(US, TEXT("01-hold"));
        SetCam(T72Pos + FVector2D(-1.8, 0.3), 0.115, bNV ? 120.0 : -84.0, true);
        Capture(TEXT("01-hold-closeup"));
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 6.0)
    {
        if (US)
        {
            US->SetAttackPosture(ERiverfrontAttackPosture::Tactical, GetWorld()->GetTimeSeconds());
        }
        StageTimerBase = CaptureTime;
        // Side-rear close-up for the mantle/climb-up moment
        SetCam(T72Pos + FVector2D(-2.6, 0.0), 0.088, bNV ? 152.0 : -52.0, true);
        CaptureStage = 3;
    }
    else if (CaptureStage == 3)
    {
        int32 CPhase = 0;
        double CProg = 0.0;
        if (US && US->GetClimbingProgress(CPhase, CProg))
        {
            // EClimbPhase::ClimbingUp == 2
            if (CPhase == 2 && CProg >= 0.46 && !bCapturedClimb)
            {
                bCapturedClimb = true;
                RunAudit(US, TEXT("02-climbing-up"));
                SetCam(T72Pos + FVector2D(-2.4, 0.0), 0.088, bNV ? 152.0 : -52.0, true);
                Capture(TEXT("02-climbing-up"));
                CaptureStage = 4;
                StageTimerBase = CaptureTime;
            }
            else if (CPhase == 3)
            {
                // Already reached Perched before capture tick — capture rear-quarter immediately
                bCapturedClimb = true;
                CaptureStage = 4;
                StageTimerBase = CaptureTime;
            }
        }
        else if (CaptureTime - StageTimerBase > 7.0)
        {
            CaptureStage = 4;
            StageTimerBase = CaptureTime;
        }
    }
    else if (CaptureStage == 4 && CaptureTime - StageTimerBase >= 2.6)
    {
        // Match user's exact screenshot framing: close rear-quarter showing louver deck, turret cheek, rear squad, & road!
        RunAudit(US, TEXT("03-perched-rear-quarter"));
        SetCam(T72Pos + FVector2D(-1.2, -0.3), 0.125, bNV ? 120.0 : -84.0, true);
        Capture(TEXT("03-perched-rear-quarter"));
        CaptureStage = 5;
        StageTimerBase = CaptureTime;
    }
    else if (CaptureStage == 5 && CaptureTime - StageTimerBase >= 0.45)
    {
        // Tight low side-profile directly across the T-72 engine louvers & turret dome for millimeter boot-contact check!
        RunAudit(US, TEXT("04-perched-side-profile"));
        SetCam(T72Pos + FVector2D(-1.4, 0.0), 0.072, bNV ? 180.0 : 0.0, true);
        Capture(TEXT("04-perched-side-profile"));
        CaptureStage = 6;
        StageTimerBase = CaptureTime;
    }
    else if (CaptureStage == 6 && CaptureTime - StageTimerBase >= 2.0)
    {
        // Stability check 2s later across frames (ZERO walking in place!)
        RunAudit(US, TEXT("05-angles-stability-t2"));
        SetCam(T72Pos + FVector2D(-1.2, -0.3), 0.125, bNV ? 120.0 : -84.0, true);
        Capture(TEXT("05-angles-stability-t2"));
        CaptureStage = 7;
        StageTimerBase = CaptureTime;
    }
    else if (CaptureStage == 7 && CaptureTime - StageTimerBase >= 0.35)
    {
        if (US)
        {
            US->SetAttackPosture(ERiverfrontAttackPosture::Defensive, GetWorld()->GetTimeSeconds());
        }
        SetCam(T72Pos + FVector2D(-2.6, 0.0), 0.090, bNV ? 152.0 : -52.0, true);
        CaptureStage = 8;
        StageTimerBase = CaptureTime;
    }
    else if (CaptureStage == 8)
    {
        int32 CPhase = 0;
        double CProg = 0.0;
        if (US && US->GetClimbingProgress(CPhase, CProg) && CPhase == 5 && CProg >= 0.46 && !bCapturedDismount)
        {
            // EClimbPhase::ClimbingDown == 5
            bCapturedDismount = true;
            RunAudit(US, TEXT("06-dismount"));
            SetCam(T72Pos + FVector2D(-2.6, 0.0), 0.090, bNV ? 152.0 : -52.0, true);
            Capture(TEXT("06-dismount"));
            CaptureStage = 9;
            StageTimerBase = CaptureTime;
        }
        else if (CaptureTime - StageTimerBase >= 3.2)
        {
            RunAudit(US, TEXT("06-dismount-fallback"));
            Capture(TEXT("06-dismount"));
            CaptureStage = 9;
            StageTimerBase = CaptureTime;
        }
    }
    else if (CaptureStage == 9 && CaptureTime - StageTimerBase >= 2.0)
    {
        RunAudit(US, TEXT("07-dismount-landed"));
        SetCam(T72Pos + FVector2D(-1.4, 0.2), 0.125, bNV ? 120.0 : -84.0, true);
        Capture(TEXT("07-dismount-landed"));
        CaptureStage = 10;
        StageTimerBase = CaptureTime;
    }
    else if (CaptureStage == 10 && CaptureTime - StageTimerBase >= 0.4)
    {
        ARiverfrontUnit* Op = FindSquad(ERiverfrontSide::Opfor);
        const double Now = GetWorld()->GetTimeSeconds();
        if (!Op || !Op->IsAlive())
        {
            Op = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, OpStart);
            if (Op)
            {
                Op->SetCoverThreatHint(-ToThreat);
                Op->DeferM203Launch(Now, 180.0);
                Op->SetNextAIFragCheckAt(Now + 180.0);
                Op->SetOpforPosture(ERiverfrontOpforPosture::Defend, Now);
                Op->SetNextAITickAt(Now + 180.0);
                if (US) Op->OrderAttack(*US);
            }
        }
        if (US && Op)
        {
            US->DeferM203Launch(Now, 180.0);
            US->SetNextAIFragCheckAt(Now + 180.0);
            US->OrderAttack(*Op);
            // Enable Tactical Posture AND Fire & Maneuver Action simultaneously to verify coexistence!
            US->SetAttackPosture(ERiverfrontAttackPosture::Tactical, Now);
            FString ActionReason;
            US->OrderFireAndManeuver(Now, Op, ActionReason);
            Notice = ActionReason;
        }
        SetCam((T72Pos + HiluxPos) * 0.5 + FVector2D(-4.0, -4.0), 0.225, bNV ? 115.0 : -84.0, true);
        CaptureStage = 11;
        StageTimerBase = CaptureTime;
    }
    else if (CaptureStage == 11)
    {
        // Capture Bravo mid-road crossing while BOTH Tactical Posture AND Fire & Maneuver Action are active!
        const FVector2D BPos = US ? US->GetEffectiveTeamAnchor(ERiverfrontTeam::Bravo) : T72Pos;
        const FVector2D APos = US ? US->GetEffectiveTeamAnchor(ERiverfrontTeam::Alpha) : T72Pos;
        const double SplitDist = FVector2D::Distance(BPos, APos);
        const bool bOnRoadLane = (BPos.Y <= 21.0);
        if (bOnRoadLane || CaptureTime - StageTimerBase >= 6.0)
        {
            if (US)
            {
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_POSTURE_PROOF stage=08-action-crossing posture=%s phase=%d action_active=%d smoke_cov=%d split=%d splitDist=%.1f bravo=(%.1f,%.1f)"),
                    ARiverfrontUnit::AttackPostureLabel(US->GetAttackPosture()), static_cast<int32>(US->GetFlankPhase()),
                    US->IsFireAndManeuverActive() ? 1 : 0, US->HasFlankSmokeCover() ? 1 : 0, US->IsFlankSplitActive() ? 1 : 0, SplitDist, BPos.X, BPos.Y);
            }
            SetCam((T72Pos + HiluxPos) * 0.5 + FVector2D(-4.8, -4.5), 0.245, bNV ? 115.0 : -84.0, true);
            Capture(TEXT("03-action-crossing"));
            CaptureStage = 12;
            StageTimerBase = CaptureTime;
        }
    }
    else if (CaptureStage == 12)
    {
        // Wait for Bravo to enter FlankBurst (phase == 3) and capture ~1.0s into the opening bonus-damage burst!
        if (US && (US->GetFlankPhase() == ERiverfrontFlankPhase::FlankBurst || CaptureTime - StageTimerBase >= 5.0))
        {
            static double BurstSeenAt = -1.0;
            if (BurstSeenAt < 0.0) BurstSeenAt = CaptureTime;
            if (CaptureTime - BurstSeenAt >= 0.85 || CaptureTime - StageTimerBase >= 5.5)
            {
                const FVector2D BPos = US->GetEffectiveTeamAnchor(ERiverfrontTeam::Bravo);
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_POSTURE_PROOF stage=09-action-burst posture=%s phase=%d burst_active=%d bravo=(%.1f,%.1f) split=%d"),
                    ARiverfrontUnit::AttackPostureLabel(US->GetAttackPosture()), static_cast<int32>(US->GetFlankPhase()),
                    US->IsFlankBurstActive(GetWorld()->GetTimeSeconds()) ? 1 : 0, BPos.X, BPos.Y, US->IsFlankSplitActive() ? 1 : 0);
                SetCam((T72Pos + HiluxPos) * 0.5 + FVector2D(-5.5, -5.0), 0.260, bNV ? 115.0 : -84.0, true);
                Capture(TEXT("04-action-flank-burst"));
                CaptureStage = 13;
                StageTimerBase = CaptureTime;
                BurstSeenAt = -1.0;
            }
        }
    }
    else if (CaptureStage == 13 && US && (!US->IsFireAndManeuverActive() || CaptureTime - StageTimerBase >= 5.5))
    {
        // Verify Action lifecycle ENDED (phase==0, Fire & Maneuver button reset), Tactical posture STILL lit, Bravo STILL holding RubblePile!
        const FVector2D BPos = US->GetEffectiveTeamAnchor(ERiverfrontTeam::Bravo);
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_POSTURE_PROOF stage=10-action-complete posture=%s phase=%d action_active=%d bravo=(%.1f,%.1f) split=%d"),
            ARiverfrontUnit::AttackPostureLabel(US->GetAttackPosture()), static_cast<int32>(US->GetFlankPhase()),
            US->IsFireAndManeuverActive() ? 1 : 0, BPos.X, BPos.Y, US->IsFlankSplitActive() ? 1 : 0);
        SetCam((T72Pos + HiluxPos) * 0.5 + FVector2D(-5.5, -5.0), 0.260, bNV ? 115.0 : -84.0, true);
        Capture(TEXT("05-action-complete"));
        CaptureStage = 14;
        StageTimerBase = CaptureTime;
    }
    else if (CaptureStage == 14 && CaptureTime - StageTimerBase >= 0.8)
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_POSTURE_PROOF stage=done OVERALL_AUDIT_OK=%d"), OverallAuditOk);
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 15;
    }
}

void ARiverfrontController::RunCQCShowcaseCapture()
{
    if (CaptureStage == 0)
    {
        if (IsSandboxMode() && Environment)
        {
            // Clean natural Sandbox battlefield: hide grid, place sandbag cover + trees/brush/tall grass
            Environment->SetSandboxGridVisible(false);
            Environment->ClearSandboxWalls();
            ClearAllSandboxUnits();

            // 1 US sandbag emplacement facing East (+X) for a crisp, readable 1v1 squad overrun
            Environment->AddSandboxCover(FVector2D(-4.5, 0.0), true, ERiverfrontCoverType::SandbagEmplacement, 1);

            // Realistic trees (WoodlandCopse) in background, dense brush & tall grass framing the fight (clear camera arc!)
            Environment->AddSandboxConcealment(FVector2D(-20.0, -18.0), true,  ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D( 16.0, -17.0), false, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D( 18.0,  15.0), true,  ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(  0.0, -14.0), false, ERiverfrontConcealmentType::DenseBrush);
            Environment->AddSandboxConcealment(FVector2D(  4.5,  11.5), true,  ERiverfrontConcealmentType::DenseBrush);
            Environment->AddSandboxConcealment(FVector2D(  1.5,  -3.5), true,  ERiverfrontConcealmentType::TallGrass);
            Environment->AddSandboxConcealment(FVector2D(  6.5,   3.0), false, ERiverfrontConcealmentType::TallGrass);
            Environment->AddSandboxConcealment(FVector2D( -9.5,  -5.0), false, ERiverfrontConcealmentType::TallGrass);

            // Clean 1v1: 1 US Infantry squad behind sandbag cover vs 1 Taliban Infantry squad overrunning them
            ARiverfrontUnit* US1 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-6.4, 0.0));
            ARiverfrontUnit* Op1 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor,  FVector2D( 3.2, 0.0));

            const double Now = GetWorld()->GetTimeSeconds();
            bSandboxAIEnabled = true;
            bOppositionAlerted = true;
            Selected = US1;

            if (Op1)
            {
                Op1->SetOpforPosture(ERiverfrontOpforPosture::ChargePosition, Now);
                Op1->SetNextAITickAt(Now + 30.0);
                Op1->SetNextAIFragCheckAt(Now + 30.0);
                Op1->OrderMove(FVector2D(-6.6, 0.0));
            }
            if (US1 && Op1) US1->OrderAttack(*Op1);

            Focus = FVector2D(-3.2, 0.0);
            bLowAngle = true;
            Zoom = 0.092;
            CameraYawOffset = -24.0;
            UpdateCamera(0.0f, true);
        }
        NextFrameCapture = 0.0;
        CaptureStage = 1;
        return;
    }

    // Smooth cinematic camera: track active melee duel closely & slowly orbit
    const float CurDil = FMath::Max(0.10f, UGameplayStatics::GetGlobalTimeDilation(GetWorld()));
    const float RealDt = FMath::Clamp(GetWorld()->GetDeltaSeconds() / CurDil, 0.001f, 0.1f);
    FVector2D DesiredFocus = Focus;
    double DesiredZoom = 0.095;
    if (!ActiveMeleeDuels.IsEmpty())
    {
        // Frame the active 2v1 rescue duel if one is happening, otherwise the active 1v1 duel, cleanly up close!
        int32 TrackIdx = 0;
        for (int32 k = 0; k < ActiveMeleeDuels.Num(); ++k)
        {
            if (ActiveMeleeDuels[k].RescuerSoldier != INDEX_NONE)
            {
                TrackIdx = k;
                break;
            }
        }
        DesiredFocus = ActiveMeleeDuels[TrackIdx].CenterPos;
        DesiredZoom = 0.062;
    }
    else
    {
        DesiredFocus = FVector2D(-4.5, 0.0);
    }
    Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, RealDt, 2.2f);
    Zoom = FMath::FInterpTo(Zoom, DesiredZoom, RealDt, 1.8);
    CameraYawOffset += RealDt * 2.8;
    UpdateCamera(RealDt, false);

    if (CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
    {
        Capture(FString::Printf(TEXT("cqc-%04d"), FrameIndex++));
        NextFrameCapture = CaptureTime + 0.05; // 20 fps real-time so 0.5x slow-mo reads smoothly!
    }
    if (CaptureTime >= 16.0)
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_CQC_SHOWCASE_DONE frames=%d t=%.2f"), FrameIndex, CaptureTime);
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 99;
    }
}

void ARiverfrontController::RunRescueProofCapture()
{
    // Close-up controlled proof of all 3 US 2-on-1 rescues (M9 Sidearm Headshot, KA-BAR Backstab, Buttstock Skull Smash)
    // AND verifies nearby US riflemen hold rifle fire instead of shooting into friendly melee!
    const double Now = GetWorld()->GetTimeSeconds();
    if (CaptureStage == 0)
    {
        if (IsSandboxMode() && Environment)
        {
            Environment->SetSandboxGridVisible(false);
            Environment->ClearSandboxWalls();
            ClearAllSandboxUnits();
            Environment->AddSandboxCover(FVector2D(-5.0, 0.0), true, ERiverfrontCoverType::SandbagEmplacement, 1);
            Environment->AddSandboxConcealment(FVector2D(-16.0, -14.0), true, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(14.0, -14.0), false, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(3.5, 5.5), true, ERiverfrontConcealmentType::TallGrass);

            ARiverfrontUnit* US1 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-0.8, 0.0));
            ARiverfrontUnit* Op1 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(0.4, 0.0));
            bSandboxAIEnabled = true;
            bOppositionAlerted = true;
            Selected = US1;
            if (Op1)
            {
                Op1->SetNextAITickAt(Now + 60.0);
                Op1->SetNextAIFragCheckAt(Now + 60.0);
            }
            if (US1 && Op1)
            {
                US1->OrderAttack(*Op1);
                // Stage 1: close-up M9 Sidearm Execution anchored right at US1[0]'s live position for immediate grapple contact!
                const FVector2D VicPos = US1->GetSoldierWorldPos2D(0);
                const FVector2D Mid = VicPos + FVector2D(0.18, 0.0);
                const FVector2D SpotUS = Mid + FVector2D(-0.18, 0.0);
                const FVector2D SpotOp = Mid + FVector2D(0.18, 0.0);
                US1->StartSoldierMelee(0, ERiverfrontMeleeStyle::GroundGrapple, true, true, SpotUS, 0.0, Now, 6.0);
                Op1->StartSoldierMelee(0, ERiverfrontMeleeStyle::GroundGrapple, false, false, SpotOp, 180.0, Now, 6.0);
                US1->SetSoldierMeleeContact(0, true);
                Op1->SetSoldierMeleeContact(0, true);

                // Kill extra OPFOR soldiers 1..5 so ONLY the 1 active melee attacker exists — proves free US riflemen HOLD rifle fire!
                for (int32 k = 1; k < Op1->GetSoldierCount(); ++k)
                {
                    Op1->EndSoldierMelee(k, true, FVector2D(1.0, 0.0), Now);
                }

                FRiverfrontMeleeDuel D;
                D.UnitA = US1; D.SoldierA = 0;
                D.UnitB = Op1; D.SoldierB = 0;
                D.RescuerUnit = US1; D.RescuerSoldier = 1;
                D.Style = ERiverfrontMeleeStyle::GroundGrapple;
                D.RescueStyle = ERiverfrontMeleeRescueStyle::SidearmExecution;
                D.bAOnBottom = true;
                D.bAWins = true;
                D.CenterPos = Mid;
                D.StartAt = Now;
                D.RescueStartAt = Now;
                D.EndAt = Now + 5.0;
                ActiveMeleeDuels.Add(D);
                US1->StartSoldierMeleeRescue(1, ERiverfrontMeleeRescueStyle::SidearmExecution, SpotOp + FVector2D(0.0, -0.52), 90.0, Now, 5.0, true);
                Focus = Mid;
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_RESCUE_PROOF_STAGE stage=1 style=SidearmExecution"));
            }
            bLowAngle = true;
            Zoom = 0.044;
            CameraYawOffset = -28.0;
            UpdateCamera(0.0f, true);
        }
        NextFrameCapture = 0.0;
        CaptureStage = 1;
        return;
    }

    // Stage 2 (~4.8s): KA-BAR Backstab rescue! Stage 3 (~9.6s): Buttstock Crush rescue!
    // Anchor each stage directly at the chosen US soldier's live world position so ground grapple starts in immediate contact!
    if ((CaptureStage == 1 && CaptureTime >= 4.8 && ActiveMeleeDuels.IsEmpty())
        || (CaptureStage == 2 && CaptureTime >= 9.6 && ActiveMeleeDuels.IsEmpty()))
    {
        ARiverfrontUnit* US1 = nullptr;
        for (ARiverfrontUnit* U : Units)
        {
            if (U && U->IsAlive() && U->IsInfantry() && U->GetSide() == ERiverfrontSide::Allied)
            {
                US1 = U;
                break;
            }
        }
        if (US1)
        {
            const int32 VictimS = (CaptureStage == 1) ? 2 : 4;
            const int32 RescuerS = (CaptureStage == 1) ? 3 : 5;
            const ERiverfrontMeleeRescueStyle Style = (CaptureStage == 1)
                ? ERiverfrontMeleeRescueStyle::KBarBackstab
                : ERiverfrontMeleeRescueStyle::ButtstockCrush;
            const FVector2D VicPos = US1->GetSoldierWorldPos2D(VictimS);
            const FVector2D Mid = VicPos + FVector2D(0.18, 0.0);
            ARiverfrontUnit* FreshOp = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, Mid + FVector2D(0.22, 0.0));
            if (FreshOp)
            {
                FreshOp->SetNextAITickAt(Now + 60.0);
                FreshOp->SetNextAIFragCheckAt(Now + 60.0);
                for (int32 k = 1; k < FreshOp->GetSoldierCount(); ++k)
                {
                    FreshOp->EndSoldierMelee(k, true, FVector2D(1.0, 0.0), Now);
                }
                US1->OrderAttack(*FreshOp);
                US1->StartSoldierMelee(VictimS, ERiverfrontMeleeStyle::GroundGrapple, true, true, Mid + FVector2D(-0.18, 0.0), 0.0, Now, 6.0);
                FreshOp->StartSoldierMelee(0, ERiverfrontMeleeStyle::GroundGrapple, false, false, Mid + FVector2D(0.18, 0.0), 180.0, Now, 6.0);
                US1->SetSoldierMeleeContact(VictimS, true);
                FreshOp->SetSoldierMeleeContact(0, true);

                FRiverfrontMeleeDuel D;
                D.UnitA = US1; D.SoldierA = VictimS;
                D.UnitB = FreshOp; D.SoldierB = 0;
                D.RescuerUnit = US1; D.RescuerSoldier = RescuerS;
                D.Style = ERiverfrontMeleeStyle::GroundGrapple;
                D.RescueStyle = Style;
                D.bAOnBottom = true;
                D.bAWins = true;
                D.CenterPos = Mid;
                D.StartAt = Now;
                D.RescueStartAt = Now;
                D.EndAt = Now + 5.0;
                ActiveMeleeDuels.Add(D);
                US1->StartSoldierMeleeRescue(RescuerS, Style, Mid + FVector2D(0.70, 0.0), 180.0, Now, 5.0, true);
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_RESCUE_PROOF_STAGE stage=%d style=%d"), CaptureStage + 1, static_cast<int32>(Style));
                ++CaptureStage;
            }
        }
    }

    const float CurDil = FMath::Max(0.10f, UGameplayStatics::GetGlobalTimeDilation(GetWorld()));
    const float RealDt = FMath::Clamp(GetWorld()->GetDeltaSeconds() / CurDil, 0.001f, 0.1f);
    if (!ActiveMeleeDuels.IsEmpty())
    {
        Focus = FMath::Vector2DInterpTo(Focus, ActiveMeleeDuels[0].CenterPos, RealDt, 3.2f);
    }
    Zoom = FMath::FInterpTo(Zoom, 0.044, RealDt, 2.5);
    CameraYawOffset += RealDt * 4.0;
    UpdateCamera(RealDt, false);

    if (CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
    {
        Capture(FString::Printf(TEXT("cqc-%04d"), FrameIndex++));
        NextFrameCapture = CaptureTime + 0.05;
    }
    if (CaptureTime >= 15.5)
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_RESCUE_PROOF_DONE frames=%d t=%.2f"), FrameIndex, CaptureTime);
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 99;
    }
}

void ARiverfrontController::RunCASQRFProofCapture()
{
    // Comprehensive 520x520 m proof of:
    //  1) Graduated Mk 19 40 mm dispersion across short (60 m) vs mid (220 m) vs long (400 m) distances
    //  2) Infantry JTAC CAS Zone designation -> off-board AI VIPER 1 flying IN, orbiting dynamically,
    //     firing AGM-114 Hellfire (armor/Technical), Hydra-70 4-rocket salvos (infantry), and 30mm chain gun -> flying OFF-BOARD
    //  3) AI-controlled QRF driving IN from off-board, engaging dynamically, extracting wounded -> driving OFF-BOARD
    const double Now = GetWorld()->GetTimeSeconds();
    if (CaptureStage == 0)
    {
        if (IsSandboxMode() && Environment)
        {
            Environment->SetSandboxGridVisible(false);
            Environment->ClearSandboxWalls();
            ClearAllSandboxUnits();

            // Rich 520x520 m valley scenery (woodland copses, brush, tall grass, sandbags & wrecks) for unobstructed HUD-free aerial chase footage!
            Environment->AddSandboxCover(FVector2D(-38.0, 0.0), true, ERiverfrontCoverType::SandbagEmplacement, 1);
            Environment->AddSandboxCover(FVector2D(56.0, -20.0), false, ERiverfrontCoverType::RubblePile, -1);
            Environment->AddSandboxCover(FVector2D(86.0, 18.0), true, ERiverfrontCoverType::SandbagEmplacement, -1);
            Environment->AddSandboxConcealment(FVector2D(58.0, -26.0), true, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(76.0, 26.0), false, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(12.0, -34.0), true, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(24.0, 32.0), false, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(-80.0, 28.0), true, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(-60.0, -30.0), false, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(115.0, -28.0), true, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(120.0, 30.0), false, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(42.0, 6.0), true, ERiverfrontConcealmentType::DenseBrush);
            Environment->AddSandboxConcealment(FVector2D(92.0, -14.0), false, ERiverfrontConcealmentType::TallGrass);
            Environment->AddSandboxConcealment(FVector2D(30.0, -12.0), true, ERiverfrontConcealmentType::TallGrass);
            bCASChaseCamInit = false;

            ARiverfrontUnit* USJTAC = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-42.0, 0.0));
            ARiverfrontUnit* QrfThreat = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(-6.0, -4.0));
            ARiverfrontUnit* OpArmor = SpawnSandboxUnit(ERiverfrontUnitType::Armor, ERiverfrontSide::Opfor, FVector2D(74.0, -8.0));
            ARiverfrontUnit* OpTech = SpawnSandboxUnit(ERiverfrontUnitType::Technical, ERiverfrontSide::Opfor, FVector2D(70.0, 12.0));
            ARiverfrontUnit* OpInf1 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(78.0, -14.0));
            ARiverfrontUnit* OpInf2 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(80.0, 14.0));
            ARiverfrontUnit* OpInf3 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(84.0, -2.0));
            (void)OpInf3;

            // Also spawn a test Mk 19 Humvee at (-175, -62) firing long-range (~200 m) at a far OPFOR target at (+25, -62)
            ARiverfrontUnit* Mk19Test = SpawnSandboxUnit(ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied, FVector2D(-175.0, -62.0));
            ARiverfrontUnit* FarOp = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(25.0, -62.0));
            if (Mk19Test && FarOp)
            {
                Mk19Test->OrderAttack(*FarOp);
                for (int32 s = 0; s < 4; ++s)
                {
                    LaunchGrenade(*Mk19Test, *FarOp, 0, Now, 6);
                }
            }
            (void)OpArmor;
            (void)OpTech;
            (void)OpInf1;
            (void)OpInf2;

            bSandboxAIEnabled = true;
            bOppositionAlerted = true;
            Selected = USJTAC;

            // Wound 1 soldier in USJTAC so AI QRF also has a casualty relief mission!
            if (USJTAC && QrfThreat)
            {
                USJTAC->TakeVolleyDamage(28, QrfThreat, false);
            }
            // Immediately designate JTAC CAS Engagement Zone centered on the East OPFOR cluster at (65, 4) + call AI QRF!
            DesignateCASZone(FVector2D(65.0, 4.0));
            CallQRFSupport();

            Focus = FVector2D(40.0, 4.0);
            bLowAngle = false;
            Zoom = 0.42;
            CameraYawOffset = -18.0;
            UpdateCamera(0.0f, true);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_CAS_QRF_PROOF_START"));
        }
        NextFrameCapture = 0.0;
        CaptureStage = 1;
        return;
    }

    // Cinematic rear-3/4 aerial chase camera smoothly trailing behind VIPER 1:
    // Keeps the Apache rock-solid centered in frame while showcasing its speed-coupled nose-down pitch,
    // stub-wing Hellfire/Hydra launches into the Killbox ahead, falling IR flares, and wide valley scenery!
    const float RealDt = FMath::Clamp(GetWorld()->GetDeltaSeconds(), 0.001f, 0.1f);
    if (TacticalCamera && CASMission.Apache.IsValid() && CASMission.Apache->IsAlive())
    {
        ARiverfrontUnit* Bird = CASMission.Apache.Get();
        const FVector Bird3D = Bird->CombatAimPoint();
        const FVector FwdRaw = Bird->GetActorForwardVector();
        const FVector2D BirdFwd2D = FVector2D(FwdRaw.X, FwdRaw.Y).GetSafeNormal();
        if (!bCASChaseCamInit)
        {
            CASChaseHeading = BirdFwd2D.IsNearlyZero() ? FVector2D(1.0, 0.0) : BirdFwd2D;
            const FVector2D Right2D(-CASChaseHeading.Y, CASChaseHeading.X);
            CASChaseCamPos = Bird3D - FVector(CASChaseHeading.X, CASChaseHeading.Y, 0.0) * 2800.0
                + FVector(Right2D.X, Right2D.Y, 0.0) * 1150.0 + FVector(0.0, 0.0, 950.0);
            CASChaseCamLook = Bird3D + FVector(CASChaseHeading.X, CASChaseHeading.Y, 0.0) * 1600.0;
            bCASChaseCamInit = true;
        }
        else if (!BirdFwd2D.IsNearlyZero())
        {
            CASChaseHeading = FMath::Vector2DInterpTo(CASChaseHeading, BirdFwd2D, RealDt, 1.85f).GetSafeNormal();
        }
        const FVector2D Right2D(-CASChaseHeading.Y, CASChaseHeading.X);
        const FVector Fwd3D(CASChaseHeading.X, CASChaseHeading.Y, 0.0);
        const FVector Right3D(Right2D.X, Right2D.Y, 0.0);

        // Rear-3/4 chase offset (~28 m behind, ~12 m side-quarter so nose-down pitch, lateral crab, & pylon blasts read unmistakably)
        const bool bAttacking = (CASMission.Phase == ERiverfrontCASPhase::OrbitEngage
            && CASMission.PassPhase == ERiverfrontApachePassPhase::DiveAttack);
        const FVector DesiredPos = Bird3D - Fwd3D * (bAttacking ? 2750.0 : 2920.0)
            + Right3D * (bAttacking ? 1150.0 : 1280.0)
            + FVector(0.0, 0.0, bAttacking ? 840.0 : 900.0);

        // Keep VIPER 1 cleanly centered with generous sky headroom above the vertical tail fin across every phase!
        FVector DesiredLook = Bird3D + Fwd3D * 1050.0 + FVector(0.0, 0.0, 75.0);
        if (bAttacking && CASMission.CurrentPassTarget.IsValid() && CASMission.CurrentPassTarget->IsAlive())
        {
            const FVector T3D = CASMission.CurrentPassTarget->CombatAimPoint();
            DesiredLook = FMath::Lerp(Bird3D + Fwd3D * 1050.0 + FVector(0.0, 0.0, 40.0), T3D, 0.30);
        }

        CASChaseCamPos = FMath::VInterpTo(CASChaseCamPos, DesiredPos, RealDt, 4.2f);
        CASChaseCamLook = FMath::VInterpTo(CASChaseCamLook, DesiredLook, RealDt, 4.2f);
        TacticalCamera->SetActorLocationAndRotation(CASChaseCamPos, (CASChaseCamLook - CASChaseCamPos).Rotation());
        Focus = Bird->GetGroundPosition();
    }
    else
    {
        Focus = FMath::Vector2DInterpTo(Focus, CASMission.ZoneCenter, RealDt, 2.0f);
        Zoom = FMath::FInterpTo(Zoom, 0.50, RealDt, 1.4);
        UpdateCamera(RealDt, false);
    }

    if (CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
    {
        if (CASMission.Apache.IsValid() && CASMission.Apache->IsAlive() && (FrameIndex % 3 == 0))
        {
            const double DistToCam = TacticalCamera
                ? (FVector::Distance(CASMission.Apache->CombatAimPoint(), TacticalCamera->GetActorLocation()) / 100.0)
                : 32.0;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_APACHE_ROTOR t=%.3f dist=%.1f alt=%.1f"),
                CaptureTime, DistToCam, CASMission.Apache->GetApacheAltitude());
        }
        Capture(FString::Printf(TEXT("casqrf-%04d"), FrameIndex++));
        NextFrameCapture = CaptureTime + 0.099; // Crisp 10 fps real-time synced 1:1 with mixed audio!
    }
    if (CaptureTime >= 62.0 || (CaptureTime >= 15.0 && !CASMission.bIsActive() && !QRFMission.bIsActive()))
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_CAS_QRF_PROOF_DONE frames=%d t=%.2f cas_phase=%d qrf_phase=%d"),
            FrameIndex, CaptureTime, static_cast<int32>(CASMission.Phase), static_cast<int32>(QRFMission.Phase));
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 99;
    }
}

void ARiverfrontController::RunTerrainProofCapture()
{
    // HUD-free showcase + quantitative proof of the UE 5.8 NaturalValley Landscape System:
    //  Act 1 (0..6.5s):  Wide angled RTS valley vista (eroded mountains, slope rock/grass/dirt/sand,
    //                    seamless atmospheric fog horizon, SLW river, carved road, PCG trees/boulders)
    //  Act 2 (6.5..12.0s): Low shoreline & boulder RVT blending close-up + live biome swap to AfghanArid!
    //  Act 3 (12.0..20.5s): Dynamic Two-Tier Explosion Crater barrage (Tier 1 POM+scorch+foliage-clear
    //                      craters + Tier 2 Nanite physical cover craters!)
    if (!Environment || !TacticalCamera)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (CaptureStage == 0)
    {
        // Keep the terrain showcase pure & focused on natural terrain (no distracting combat/blood/BlackHawk)
        bEncounterEnded = true;
        bOppositionAlerted = false;
        bSandboxAIEnabled = false;
        PendingGrenades.Reset();
        ShotEffects.Reset();
        for (ARiverfrontUnit* Unit : Units)
        {
            if (Unit)
            {
                Unit->SetActorHiddenInGame(true);
                Unit->SetActorEnableCollision(false);
                Unit->SetActorTickEnabled(false);
            }
        }
        Focus = FVector2D(-18.0, 22.0);
        NextFrameCapture = 0.0;
        CaptureStage = 1;
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TERRAIN_PROOF_START nanite=%d rvt=%d hism=%d"),
            Environment->HasLandscapeNanite() ? 1 : 0, Environment->HasActiveRVT() ? 1 : 0,
            Environment->GetLastSyncedHismBatchCount());
        return;
    }

    auto SetCam = [&](FVector PosCm, FVector LookCm)
    {
        TacticalCamera->SetActorLocationAndRotation(PosCm, (LookCm - PosCm).Rotation());
    };

    // 5.5 s shader-compile warm-up so frame terrain-0000 onward shows fully settled SLW water & Nanite foliage!
    constexpr double WarmupSec = 5.5;
    if (CaptureTime < WarmupSec)
    {
        SetCam(FVector(-15500.0, 21500.0, 7800.0), FVector(3000.0, -14000.0, 2200.0));
        NextFrameCapture = WarmupSec;
        return;
    }
    const double SimT = CaptureTime - WarmupSec;

    if (SimT < 6.5)
    {
        // Act 1: Sweeping elevated RTS valley vista showcasing eroded mountain ridges, river, clean road & horizon!
        const double T = FMath::Clamp(SimT / 6.0, 0.0, 1.0);
        SetCam(
            FMath::Lerp(FVector(-15500.0, 21500.0, 7800.0), FVector(-4500.0, 18500.0, 6400.0), T),
            FMath::Lerp(FVector(3000.0, -14000.0, 2200.0), FVector(6500.0, -15000.0, 1800.0), T));
    }
    else if (SimT < 12.0)
    {
        // Act 2: Riverbank Single Layer Water shoreline foam + RVT rock/grass blending + biome swap!
        const double T = FMath::Clamp((SimT - 6.5) / 5.0, 0.0, 1.0);
        SetCam(
            FMath::Lerp(FVector(-3800.0, -500.0, 1450.0), FVector(-1200.0, 2200.0, 2250.0), T),
            FMath::Lerp(FVector(400.0, -1600.0, -35.0), FVector(3600.0, -800.0, 120.0), T));
        if (CaptureStage == 1 && SimT >= 9.2)
        {
            Environment->SetNaturalValleyBiome(true); // Live hot-swap TemperateValley -> AfghanArid!
            CaptureStage = 2;
        }
    }
    else if (SimT < 19.5)
    {
        // Act 3: Angled close-mid RTS shot over open meadow/roadside for live Tier 1 + Tier 2 explosion craters!
        if (CaptureStage == 2 && SimT >= 12.1)
        {
            Environment->SetNaturalValleyBiome(false); // Switch back to lush TemperateValley so dark scorch craters pop!
            CaptureStage = 3;
        }
        SetCam(FVector(-3800.0, 6200.0, 2350.0), FVector(-800.0, 1400.0, 150.0));

        // Fire staged barrage of Tier 1 POM craters (40mm/Mortar) + Tier 2 Nanite physical cover craters (155mm/Hellfire)!
        if (CaptureStage == 3 && SimT >= 13.0)
        {
            const FVector2D Pt(-14.0, 18.0);
            const FVector W(Pt.X * 100.0, Pt.Y * 100.0, Environment->SurfaceZ(Pt) * 100.0 + 30.0);
            if (ARiverfrontGrenadeImpact* Blast = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
                    ARiverfrontGrenadeImpact::StaticClass(), FTransform(W)))
            {
                Blast->SetStyle(ERiverfrontImpactStyle::Mortar81mm);
                UGameplayStatics::FinishSpawningActor(Blast, FTransform(W));
            }
            PlaySpatialTake(MortarImpactSounds, LastMortarImpact, W, 1.15f, WeaponAttenuation);
            TriggerCameraShake(W, 0.55f);
            Environment->AddBlastCrater(Pt, 2.4f);
            CaptureStage = 4;
        }
        else if (CaptureStage == 4 && SimT >= 14.0)
        {
            const FVector2D Pt(-5.0, 20.0);
            const FVector W(Pt.X * 100.0, Pt.Y * 100.0, Environment->SurfaceZ(Pt) * 100.0 + 30.0);
            if (ARiverfrontGrenadeImpact* Blast = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
                    ARiverfrontGrenadeImpact::StaticClass(), FTransform(W)))
            {
                Blast->SetStyle(ERiverfrontImpactStyle::AT4Impact);
                UGameplayStatics::FinishSpawningActor(Blast, FTransform(W));
            }
            PlaySpatialTake(AT4ImpactSounds, LastAT4ImpactSound, W, 1.28f, WeaponAttenuation);
            TriggerCameraShake(W, 1.15f);
            Environment->AddHeavyCoverCrater(Pt, 3.1f); // Tier 2 sculpted Nanite rim + cover entry!
            CaptureStage = 5;
        }
        else if (CaptureStage == 5 && SimT >= 15.2)
        {
            for (const FVector2D Offset : {FVector2D(-19.0, 14.0), FVector2D(-9.0, 12.0), FVector2D(-2.0, 26.0)})
            {
                const FVector OW(Offset.X * 100.0, Offset.Y * 100.0, Environment->SurfaceZ(Offset) * 100.0 + 30.0);
                if (ARiverfrontGrenadeImpact* Blast = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
                        ARiverfrontGrenadeImpact::StaticClass(), FTransform(OW)))
                {
                    Blast->SetStyle(ERiverfrontImpactStyle::Mortar81mm);
                    UGameplayStatics::FinishSpawningActor(Blast, FTransform(OW));
                }
                Environment->AddBlastCrater(Offset, 2.1f);
            }
            const FVector2D HeavyPt(-11.0, 24.0);
            const FVector HW(HeavyPt.X * 100.0, HeavyPt.Y * 100.0, Environment->SurfaceZ(HeavyPt) * 100.0 + 30.0);
            if (ARiverfrontGrenadeImpact* Blast = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
                    ARiverfrontGrenadeImpact::StaticClass(), FTransform(HW)))
            {
                Blast->SetStyle(ERiverfrontImpactStyle::AT4Impact);
                UGameplayStatics::FinishSpawningActor(Blast, FTransform(HW));
            }
            PlaySpatialTake(MortarImpactSounds, LastMortarImpact, HW + FVector(-800.0, -600.0, 0.0), 1.12f, WeaponAttenuation);
            PlaySpatialTake(AT4ImpactSounds, LastAT4ImpactSound, HW, 1.30f, WeaponAttenuation);
            TriggerCameraShake(HW, 1.25f);
            Environment->AddHeavyCoverCrater(HeavyPt, 2.85f);
            CaptureStage = 6;
        }
    }

    else
    {
        // Act 4: Squad-height close-up on the compacted dirt road / dense short-grass verge showing
        //        soldiers' boots grounded with crisp contact shadows, DFAO, pebbles, grass carpet,
        //        and sandbag wall + rubble pile seated into the terrain with M_CoverProp_DirtSkirt decals!
        if (CaptureStage == 6 && !Units.IsEmpty() && Units[0])
        {
            ARiverfrontUnit* LeadSquad = Units[0];
            LeadSquad->SetActorHiddenInGame(false);
            LeadSquad->SetActorTickEnabled(true);
            const FVector2D BasePos = LeadSquad->GetGroundPosition();
            Environment->AddSandboxCover(BasePos + FVector2D(3.8, -4.6), false, ERiverfrontCoverType::SandbagEmplacement, -1);
            Environment->AddSandboxCover(BasePos + FVector2D(6.2, -0.2), false, ERiverfrontCoverType::RubblePile, -1);
            CaptureStage = 7;
        }
        const FVector2D SquadPos = (!Units.IsEmpty() && Units[0]) ? Units[0]->GetGroundPosition() : FVector2D(-24.0, 20.0);
        const float SquadZ = Environment->SurfaceZ(SquadPos) * 100.0f;
        const double T = FMath::Clamp((SimT - 19.5) / 3.8, 0.0, 1.0);
        SetCam(
            FMath::Lerp(
                FVector(SquadPos.X * 100.0 - 780.0, SquadPos.Y * 100.0 + 420.0, SquadZ + 280.0),
                FVector(SquadPos.X * 100.0 - 540.0, SquadPos.Y * 100.0 + 260.0, SquadZ + 195.0),
                T),
            FVector(SquadPos.X * 100.0 + 80.0, SquadPos.Y * 100.0 + 20.0, SquadZ + 55.0));
    }

    if (CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
    {
        Capture(FString::Printf(TEXT("terrain-%04d"), FrameIndex++));
        NextFrameCapture = CaptureTime + 0.099; // 10 fps
    }
    if (SimT >= 23.8)
    {
        int32 GrassComps = 0;
        for (TActorIterator<ALandscape> It(GetWorld()); It; ++It)
        {
            TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> LandHisMs(*It);
            GrassComps += LandHisMs.Num();
        }
        UE_LOG(LogTemp, Display,
            TEXT("RIVERFRONT_TERRAIN_PROOF_DONE frames=%d nanite=%d rvt=%d t1_pom=%d t2_heavy=%d cleared_foliage=%d physmat_hits=%d last_pm=%s hisms=%d grass_comps=%d"),
            FrameIndex,
            Environment->HasLandscapeNanite() ? 1 : 0,
            Environment->HasActiveRVT() ? 1 : 0,
            Environment->GetTier1CraterCount(),
            Environment->GetTier2CraterCount(),
            Environment->GetClearedFoliageCount(),
            Environment->GetPhysMatHitCount(),
            Environment->GetLastPhysMatName(),
            Environment->GetLastSyncedHismBatchCount(),
            GrassComps);
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 99;
    }
}

void ARiverfrontController::RunCapture(float DeltaSeconds)
{
    if (CaptureDirectory.IsEmpty())
    {
        return;
    }

    if (bCaptureCQCShowcase || bCaptureRescueProof)
    {
        const float CurDil = FMath::Max(0.10f, UGameplayStatics::GetGlobalTimeDilation(GetWorld()));
        CaptureTime += DeltaSeconds / CurDil;
        if (bCaptureRescueProof) RunRescueProofCapture();
        else RunCQCShowcaseCapture();
        return;
    }

    CaptureTime += DeltaSeconds;
    if (bCaptureTacticalShowcase)
    {
        RunTacticalShowcaseCapture(DeltaSeconds);
        return;
    }
    if (bCapturePerfBench)
    {
        RunPerfBenchCapture(DeltaSeconds);
        return;
    }
    if (bCaptureTerrainProof)
    {
        RunTerrainProofCapture();
        return;
    }
    if (bCaptureCASQRFProof)
    {
        RunCASQRFProofCapture();
        return;
    }
    if (bCaptureVillage)
    {
        RunVillageCapture();
        return;
    }
    if (bCapturePostureProof)
    {
        RunPostureProofCapture();
        return;
    }
    if (bCaptureOrdnance)
    {
        RunOrdnanceCapture();
        return;
    }
    if (bCaptureTechnical)
    {
        RunTechnicalCapture();
        return;
    }
    if (bCaptureAT4)
    {
        RunAT4Capture();
        return;
    }
    if (bCaptureCoverShowcase)
    {
        RunCoverShowcaseCapture();
        return;
    }
    if (bCaptureFrag)
    {
        RunFragCapture();
        return;
    }
    if (bCaptureSmoke)
    {
        RunSmokeCapture();
        return;
    }
    if (bCaptureSupportUnits)
    {
        RunSupportUnitsCapture();
        return;
    }
    if (bCaptureMortarRadio)
    {
        RunMortarRadioCapture();
        return;
    }
    if (bCaptureMortar)
    {
        RunMortarCapture();
        return;
    }
    if (bCaptureGrenadeFrames && ((bCaptureHumvee && CaptureStage >= 8) || (bCaptureSquad && CaptureStage >= 6)) &&
        CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
    {
        Capture(FString::Printf(TEXT("grenade-frame-%03d"), FrameIndex++));
        NextFrameCapture = CaptureTime + 0.044;
    }
    if (bCaptureRPG)
    {
        RunRPGCapture();
        return;
    }
    if (bCaptureHumvee)
    {
        RunHumveeCapture();
        return;
    }
    if (bCaptureInfantryArt)
    {
        RunInfantryArtCapture();
        return;
    }
    if (bCaptureSquad)
    {
        RunSquadCapture();
        if (bCaptureFrames && !bCaptureGrenadeFrames &&
            ((CaptureTime >= 0.80 && CaptureTime < 3.15) || (CaptureTime >= 3.7 && CaptureTime < 4.6) || (CaptureTime >= 6.35 && CaptureTime < 8.75)) &&
            CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("squad-frame-%03d"), FrameIndex++));
            NextFrameCapture = CaptureTime + 0.065;
        }
        return;
    }
    if (bCaptureCombat)
    {
        RunCombatCapture();
        if (bCaptureFrames && CaptureTime >= 2.65 && CaptureTime < 5.4 &&
            CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("combat-frame-%03d"), FrameIndex++));
            NextFrameCapture = CaptureTime + 0.05;
        }
        return;
    }
    if (CaptureStage == 0 && CaptureTime >= 2.8)
    {
        Capture(TEXT("riverfront-high"));
        CaptureStage = 1;
    }
    else if (CaptureStage == 1 && CaptureTime >= 3.2)
    {
        IssueMove(FVector2D(-42, -16));
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 4.6)
    {
        LowAngle();
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 7.4)
    {
        if (Selected && !Selected->IsMoving())
        {
            const FVector Position = Selected->GetActorLocation() / Metre;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MOVE_COMPLETE unit=%s x=%.1f y=%.1f"), *Selected->GetCallsign(), Position.X, Position.Y);
        }
        Capture(TEXT("riverfront-low"));
        CaptureStage = 4;
    }
    else if (CaptureStage == 4 && CaptureTime >= 8.0)
    {
        bOperational = true;
        CaptureStage = 5;
    }
    else if (CaptureStage == 5 && CaptureTime >= 8.4)
    {
        Capture(TEXT("riverfront-operation"));
        CaptureStage = 6;
    }
    else if (CaptureStage == 6 && CaptureTime >= 9.4)
    {
        bOperational = false;
        CaptureStage = 7;
    }
    else if (bCaptureFrames && CaptureTime >= 1.5 && CaptureTime < 10.2 &&
             CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
    {
        Capture(FString::Printf(TEXT("frame-%03d"), FrameIndex++));
        NextFrameCapture = CaptureTime + 0.12;
    }
}

void ARiverfrontController::RunPerfBenchCapture(float DeltaSeconds)
{
    constexpr double WarmupSec = 1.5;
    constexpr double SampleSec = 6.0;
    if (CaptureStage == 0)
    {
        bLowAngle = false;
        Zoom = 0.72;
        CameraYawOffset = 0.0;
        bFogOfWarEnabled = false;
        UpdateCamera(0.0f, true);
        PerfBenchSamplesMs.Reset();
        PerfBenchSamplesMs.Reserve(1024);
        CaptureStage = 1;
        return;
    }
    if (CaptureStage == 1 && CaptureTime >= WarmupSec)
    {
        CaptureStage = 2;
    }
    if (CaptureStage == 2)
    {
        const double SampleT = CaptureTime - WarmupSec;
        CameraYawOffset = FMath::Sin(SampleT * 0.65) * 35.0;
        Zoom = 0.55 + 0.20 * FMath::Cos(SampleT * 0.5);
        UpdateCamera(DeltaSeconds, false);
        if (DeltaSeconds > 0.0f)
        {
            PerfBenchSamplesMs.Add(static_cast<double>(DeltaSeconds) * 1000.0);
        }
        if (SampleT >= SampleSec)
        {
            const FRiverfrontFrameTimeStats Stats = RiverfrontComputeFrameTimeStats(PerfBenchSamplesMs);
            const FString SummaryCsv = FString::Printf(
                TEXT("frames,median_ms,p95_ms,max_ms,mean_ms\n%d,%.3f,%.3f,%.3f,%.3f\n"),
                Stats.SampleCount, Stats.MedianMs, Stats.P95Ms, Stats.MaxMs, Stats.MeanMs);
            FString FramesCsv = TEXT("frame,dt_ms\n");
            for (int32 i = 0; i < PerfBenchSamplesMs.Num(); ++i)
            {
                FramesCsv += FString::Printf(TEXT("%d,%.3f\n"), i, PerfBenchSamplesMs[i]);
            }
            FFileHelper::SaveStringToFile(SummaryCsv, *FPaths::Combine(CaptureDirectory, TEXT("perf_summary.csv")));
            FFileHelper::SaveStringToFile(FramesCsv, *FPaths::Combine(CaptureDirectory, TEXT("perf_frames.csv")));
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_PERF_LOCK frames=%d median_ms=%.2f p95_ms=%.2f max_ms=%.2f mean_ms=%.2f"),
                Stats.SampleCount, Stats.MedianMs, Stats.P95Ms, Stats.MaxMs, Stats.MeanMs);
            CaptureStage = 3;
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
    }
}

void ARiverfrontController::RunTacticalShowcaseCapture(float DeltaSeconds)
{
    const double Now = GetWorld()->GetTimeSeconds();
    auto FindByName = [&](const TCHAR* Name) -> ARiverfrontUnit*
    {
        for (ARiverfrontUnit* U : Units)
        {
            if (U && U->GetCallsign().Equals(Name, ESearchCase::IgnoreCase))
            {
                return U;
            }
        }
        return nullptr;
    };

    ARiverfrontUnit* Alpha = FindByName(TEXT("ALPHA"));
    ARiverfrontUnit* Bravo = FindByName(TEXT("BRAVO"));
    ARiverfrontUnit* Charlie = FindByName(TEXT("CHARLIE"));
    ARiverfrontUnit* Rover1 = FindByName(TEXT("ROVER 1"));
    ARiverfrontUnit* Cinder = FindByName(TEXT("CINDER"));
    ARiverfrontUnit* Flint = FindByName(TEXT("FLINT"));
    ARiverfrontUnit* Lancer = FindByName(TEXT("LANCER"));
    ARiverfrontUnit* DShK = FindByName(TEXT("DSHK 1"));

    // Act 1 (0.0 .. 4.2s): DPI-Scaled HUD, Minimap, Control Groups & Queued Waypoints
    if (CaptureStage == 0)
    {
        bHudCollapsed = false;
        bFogOfWarEnabled = false;
        bTacticalPaused = false;
        bOppositionAlerted = false;
        if (Alpha)
        {
            SetSingleSelection(Alpha);
            TArray<ARiverfrontUnit*> Group0;
            Group0.Add(Alpha);
            if (Bravo) Group0.Add(Bravo);
            AssignTaskForceSlot(1, Group0);
            Alpha->OrderMove(FVector2D(-34.0, -14.0));
            Alpha->QueueMove(FVector2D(-18.0, -10.0));
            Alpha->QueueMove(FVector2D(-4.0, -14.0));
        }
        bLowAngle = false;
        Focus = FVector2D(-16.0, -14.0);
        Zoom = 0.60;
        CameraYawOffset = -12.0;
        UpdateCamera(0.0f, true);
        NextFrameCapture = 0.0;
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SHOWCASE_EVENT t=%.3f event=ACT1_START"), CaptureTime);
        CaptureStage = 1;
    }

    if (CaptureTime < 4.2)
    {
        const double T = FMath::Clamp(CaptureTime / 4.2, 0.0, 1.0);
        Focus = FMath::Lerp(FVector2D(-16.0, -14.0), FVector2D(-4.0, -12.0), T);
        Zoom = FMath::Lerp(0.60, 0.44, T);
        CameraYawOffset = FMath::Lerp(-12.0, 6.0, T);
        UpdateCamera(DeltaSeconds, false);
    }
    // Act 2 (4.2 .. 8.2s): Fog of War, ? LAST SEEN Ghosts & Tactical Pause
    else if (CaptureTime < 8.2)
    {
        if (CaptureStage == 1)
        {
            bFogOfWarEnabled = true;
            bOppositionAlerted = true;
            EnemyIntel.Reset();
            if (Lancer && Lancer->IsAlive())
            {
                EnemyIntel.Add(Lancer, {Lancer->GetGroundPosition(), Now - 2.0, ERiverfrontContact::Lost});
            }
            if (DShK && DShK->IsAlive())
            {
                EnemyIntel.Add(DShK, {DShK->GetGroundPosition(), Now - 2.0, ERiverfrontContact::Lost});
            }
            if (Bravo) Bravo->OrderAttackMove(FVector2D(10.0, -8.0));
            if (Charlie) Charlie->OrderAttackMove(FVector2D(18.0, -24.0));
            if (Rover1 && Flint && Flint->IsAlive()) Rover1->OrderAttack(*Flint);
            UpdateFogOfWar(Now);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SHOWCASE_EVENT t=%.3f event=ACT2_FOW_ON"), CaptureTime);
            CaptureStage = 2;
        }
        if (CaptureStage == 2 && CaptureTime >= 6.4)
        {
            bTacticalPaused = true;
            Notice = TEXT("Tactical Pause ON (Space to resume)");
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SHOWCASE_EVENT t=%.3f event=PAUSE_ON"), CaptureTime);
            CaptureStage = 3;
        }
        if (CaptureStage == 3 && CaptureTime >= 8.0)
        {
            bTacticalPaused = false;
            Notice.Reset();
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SHOWCASE_EVENT t=%.3f event=PAUSE_OFF"), CaptureTime);
            CaptureStage = 4;
        }
        const double T = FMath::Clamp((CaptureTime - 4.2) / 4.0, 0.0, 1.0);
        Focus = FMath::Lerp(FVector2D(-4.0, -12.0), FVector2D(22.0, -14.0), T);
        Zoom = FMath::Lerp(0.44, 0.50, T);
        CameraYawOffset += (bTacticalPaused ? 10.0 : 2.5) * DeltaSeconds;
        UpdateCamera(DeltaSeconds, false);
    }
    // Act 3 (8.2 .. 13.8s): 3D Depth-Tested Tracers, Muzzle Flashes, Mortar & Grenade Arcs
    else if (CaptureTime < 13.8)
    {
        if (CaptureStage < 5)
        {
            bTacticalPaused = false;
            bFogOfWarEnabled = false;
            Notice.Reset();
            bLowAngle = true;
            Focus = FVector2D(4.0, -14.0);
            Zoom = 0.34;
            CameraYawOffset = -18.0;
            UpdateCamera(0.0f, true);
            if (MortarSection && MortarSection->IsAlive())
            {
                LaunchMortarRound(*MortarSection, FVector2D(22.0, -30.0), RiverfrontMortarTargetedDispersion, nullptr, 0, Now);
                LaunchMortarRound(*MortarSection, FVector2D(26.0, -34.0), RiverfrontMortarTargetedDispersion, nullptr, 1, Now + 0.45);
            }
            if (Charlie && Charlie->IsAlive() && Flint && Flint->IsAlive())
            {
                const FVector Rel = Charlie->GetActorLocation() + FVector(0.0, 0.0, 145.0);
                LaunchHandGrenade(*Charlie, Rel, Flint->GetGroundPosition(), 0, Now, false);
            }
            if (Rover1 && Cinder && Cinder->IsAlive())
            {
                Rover1->OrderAttack(*Cinder);
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SHOWCASE_EVENT t=%.3f event=ACT3_3D_VFX"), CaptureTime);
            CaptureStage = 5;
        }
        // Keep visible crisp tracer volleys flowing during Act 3 camera sweep
        if (FMath::FloorToInt((CaptureTime - DeltaSeconds) * 2.0) != FMath::FloorToInt(CaptureTime * 2.0))
        {
            if (Charlie && Cinder && Charlie->IsAlive() && Cinder->IsAlive())
            {
                const FVector Mz = Charlie->GetActorLocation() + FVector(40.0, 0.0, 145.0);
                const FVector Im = Cinder->GetActorLocation() + FVector(0.0, 0.0, 110.0);
                ShotEffects.Add({Mz, Im, Now, ERiverfrontSide::Allied, ERiverfrontShotKind::Automatic, 0.22, true, false});
            }
            if (DShK && Bravo && DShK->IsAlive() && Bravo->IsAlive())
            {
                const FVector Mz = DShK->GetActorLocation() + FVector(-40.0, 0.0, 140.0);
                const FVector Im = Bravo->GetActorLocation() + FVector(0.0, 0.0, 110.0);
                ShotEffects.Add({Mz, Im, Now, ERiverfrontSide::Opfor, ERiverfrontShotKind::Automatic, 0.24, true, false});
            }
        }
        const double T = FMath::Clamp((CaptureTime - 8.2) / 5.6, 0.0, 1.0);
        Focus = FMath::Lerp(FVector2D(4.0, -14.0), FVector2D(18.0, -22.0), T);
        CameraYawOffset = FMath::Lerp(-18.0, 12.0, T);
        Zoom = 0.34;
        UpdateCamera(DeltaSeconds, false);
    }
    // Act 4 (13.8 .. 18.8s): Directional Vehicle Armor (FRONT DEFLECT -> REAR PEN 2.0x)
    else if (CaptureTime < 18.8)
    {
        if (CaptureStage < 6)
        {
            if (!Lancer || !Lancer->IsAlive())
            {
                Lancer = GetWorld()->SpawnActor<ARiverfrontUnit>();
                if (Lancer)
                {
                    Lancer->Initialize(Environment, TEXT("LANCER 2"), FVector2D(60.0, -12.0), ERiverfrontUnitType::Armor, ERiverfrontSide::Opfor);
                    Units.Add(Lancer);
                }
            }
            const FVector2D TargetPos2D = (Lancer && Lancer->IsAlive()) ? Lancer->GetGroundPosition() : FVector2D(60.0, -12.0);
            bLowAngle = true;
            bFogOfWarEnabled = false;
            Focus = TargetPos2D;
            Zoom = 0.20;
            CameraYawOffset = -32.0;
            UpdateCamera(0.0f, true);
            if (Lancer) SetSingleSelection(Lancer);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SHOWCASE_EVENT t=%.3f event=ACT4_ARMOR"), CaptureTime);
            CaptureStage = 6;
        }
        ARiverfrontUnit* ArmorTarget = (Lancer && Lancer->IsAlive()) ? Lancer : FindByName(TEXT("LANCER 2"));
        const FVector2D LancerPos = (ArmorTarget && ArmorTarget->IsAlive()) ? ArmorTarget->GetGroundPosition() : FVector2D(60.0, -12.0);
        if (CaptureStage == 6 && CaptureTime >= 14.3 && ArmorTarget && ArmorTarget->IsAlive())
        {
            // Fire frontal small-arms burst from West directly into Lancer's front hull (180 deg facing West)
            const FVector SrcWorld((LancerPos.X - 18.0) * Metre, LancerPos.Y * Metre, GetSurfaceZ(LancerPos - FVector2D(18.0, 0.0)) * Metre + 135.0);
            const FVector DstWorld(LancerPos.X * Metre - 220.0, LancerPos.Y * Metre, GetSurfaceZ(LancerPos) * Metre + 135.0);
            ShotEffects.Add({SrcWorld, DstWorld, Now, ERiverfrontSide::Allied, ERiverfrontShotKind::Automatic, 0.24, true, false});
            ApplyCombatDamage(*ArmorTarget, Charlie ? Charlie : Alpha, 10, false, ERiverfrontDamageClass::SmallArms);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SHOWCASE_EVENT t=%.3f event=FRONT_DEFLECT"), CaptureTime);
            CaptureStage = 7;
        }
        if (CaptureStage == 7 && CaptureTime >= 16.0 && ArmorTarget && ArmorTarget->IsAlive())
        {
            // Flanking AT4 shot from East-Northeast directly into Lancer's rear arc
            const FVector2D RearSrc2D = LancerPos + FVector2D(14.0, 3.0);
            const FVector MuzzlePos(RearSrc2D.X * Metre, RearSrc2D.Y * Metre, GetSurfaceZ(RearSrc2D) * Metre + 150.0);
            const FVector VenturiPos = MuzzlePos + FVector(95.0, 18.0, 0.0);
            const FVector TargetPos(LancerPos.X * Metre + 180.0, LancerPos.Y * Metre, GetSurfaceZ(LancerPos) * Metre + 135.0);
            if (Alpha)
            {
                LaunchAT4(*Alpha, MuzzlePos, VenturiPos, TargetPos, 0, ArmorTarget, Now);
            }
            ApplyCombatDamage(*ArmorTarget, Alpha ? Alpha : Rover1, RiverfrontAT4ArmorDamage, true, ERiverfrontDamageClass::HeavyAntiArmor);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SHOWCASE_EVENT t=%.3f event=REAR_PEN_AT4"), CaptureTime);
            CaptureStage = 8;
        }
        const double T = FMath::Clamp((CaptureTime - 13.8) / 5.0, 0.0, 1.0);
        Focus = LancerPos;
        Zoom = FMath::Lerp(0.20, 0.24, T);
        CameraYawOffset = FMath::Lerp(-32.0, 55.0, T);
        UpdateCamera(DeltaSeconds, false);
    }
    // Act 5 (18.8 .. 21.5s): Wide Combined-Arms Vista & Clean Exit
    else
    {
        if (CaptureStage < 9)
        {
            bLowAngle = false;
            bFogOfWarEnabled = false;
            if (Alpha) SetSingleSelection(Alpha);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SHOWCASE_EVENT t=%.3f event=ACT5_OUTRO"), CaptureTime);
            CaptureStage = 9;
        }
        const double T = FMath::Clamp((CaptureTime - 18.8) / 2.7, 0.0, 1.0);
        Focus = FMath::Lerp(FVector2D(40.0, -12.0), FVector2D(14.0, -14.0), T);
        Zoom = FMath::Lerp(0.42, 0.78, T);
        CameraYawOffset += 5.0 * DeltaSeconds;
        UpdateCamera(DeltaSeconds, false);
    }

    if (CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
    {
        Capture(FString::Printf(TEXT("tactical-%04d"), FrameIndex++));
        NextFrameCapture += 0.05;
    }

    if (CaptureTime >= 21.5)
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TACTICAL_SHOWCASE_DONE frames=%d t=%.2f"), FrameIndex, CaptureTime);
        CaptureStage = 99;
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
    }
}
