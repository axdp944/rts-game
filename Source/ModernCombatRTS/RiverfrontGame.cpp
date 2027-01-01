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
#include "Sound/SoundBase.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontGrenadeImpact.h"
#include "RiverfrontUnit.h"
#include "UnrealClient.h"

#include "RiverfrontGameInternal.h"

using namespace RiverfrontUI;

bool FRiverfrontShipment::Advance(double Seconds)
{
    if (bDelivered)
    {
        return false;
    }
    TimeRemaining = FMath::Max(0.0, TimeRemaining - Seconds);
    if (TimeRemaining > 0.0)
    {
        return false;
    }
    AvailableAmmo += CargoAmmo;
    bDelivered = true;
    return true;
}

ARiverfrontGameMode::ARiverfrontGameMode()
{
    DefaultPawnClass = nullptr;
    PlayerControllerClass = ARiverfrontController::StaticClass();
    HUDClass = ARiverfrontHUD::StaticClass();
}

void ARiverfrontGameMode::BeginPlay()
{
    Super::BeginPlay();
    const FString MapName = GetWorld()->GetMapName();
    if (MapName.Contains(TEXT("Bootstrap")))
    {
        FString CaptureDir;
        if (FParse::Value(FCommandLine::Get(), TEXT("RiverfrontCaptureDir="), CaptureDir)
            || FParse::Param(FCommandLine::Get(), TEXT("RiverfrontNaturalValley"))
            || FParse::Param(FCommandLine::Get(), TEXT("RiverfrontTFSimTest")))
        {
            UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/NaturalValley")));
            return;
        }
        if (ARiverfrontController* Controller = Cast<ARiverfrontController>(GetWorld()->GetFirstPlayerController()))
        {
            Controller->SetUpBoardMenu();
        }
        return;
    }
    ARiverfrontEnvironment* Environment = GetWorld()->SpawnActor<ARiverfrontEnvironment>();
    Environment->Build(ERiverfrontMapKind::NaturalValley);
    if (ARiverfrontController* Controller = Cast<ARiverfrontController>(GetWorld()->GetFirstPlayerController()))
    {
        Controller->SetUpRiverfront(Environment);
    }
}

ARiverfrontController::ARiverfrontController()
{
    PrimaryActorTick.bCanEverTick = true;
    bShowMouseCursor = true;
}

void ARiverfrontController::SetUpBoardMenu()
{
    bBoardMenu = true;
    bShowMouseCursor = true;
    CurrentMouseCursor = EMouseCursor::Default;
    SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_BOARD_MENU ready"));
}

void ARiverfrontController::SetUpRiverfront(ARiverfrontEnvironment* InEnvironment)
{
    Environment = InEnvironment;
    TacticalCamera = GetWorld()->SpawnActor<ACameraActor>();
    TacticalCamera->GetCameraComponent()->SetFieldOfView(52.0f);
    TacticalCamera->GetCameraComponent()->bConstrainAspectRatio = false;
    SetViewTarget(TacticalCamera);
    SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));

    int32 SoldierCount = 0;
    if (IsSandboxMode())
    {
        SetUpSandboxRoster();
        if (SelectedUnits.IsEmpty()) SetSingleSelection(Selected);
        for (const ARiverfrontUnit* Unit : Units)
        {
            SoldierCount += Unit->GetSoldierCount();
        }
    }
    else if (IsAfghanVillageMode())
    {
        const bool bLegacyVehicleCapture = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontHumveeProof"))
            || FParse::Param(FCommandLine::Get(), TEXT("RiverfrontSupportUnitsProof"));
        const struct FPlacements
        {
            const TCHAR* Name;
            FVector2D Position;
            ERiverfrontUnitType Type;
            ERiverfrontSide Side = ERiverfrontSide::Allied;
            bool bOnlyLegacyProof = false;
        } Placements[] = {
            {TEXT("HQ 1"), {-98.0, -4.0}, ERiverfrontUnitType::TaskForceCommander},
            {TEXT("ALPHA"), {-86.0, 2.0}, ERiverfrontUnitType::Infantry},
            {TEXT("BRAVO"), {-56.5, -4.5}, ERiverfrontUnitType::Infantry},
            {TEXT("CHARLIE"), {-94.0, -14.0}, ERiverfrontUnitType::Infantry},
            {TEXT("LONGBOW 1"), {-102.0, 18.0}, ERiverfrontUnitType::SniperTeam},
            {TEXT("JACKAL 1"), {-108.0, 0.0}, ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied, true},
            {TEXT("ROVER 1"), {-114.0, -8.0}, ERiverfrontUnitType::Armor},
            {TEXT("REDLEG 1"), {-118.0, 14.0}, ERiverfrontUnitType::Mortar},
            {TEXT("CHALK 1"), {-124.0, -24.0}, ERiverfrontUnitType::BlackHawk},
            {TEXT("VIPER 1"), {-126.0, 24.0}, ERiverfrontUnitType::Apache, ERiverfrontSide::Allied, true},
            {TEXT("CINDER"), {40.0, 2.0}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor},
            {TEXT("FLINT"), {48.0, 14.0}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor},
            {TEXT("EMBER"), {34.0, -44.0}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor},
            {TEXT("SHADE 1"), {62.0, -24.0}, ERiverfrontUnitType::SniperTeam, ERiverfrontSide::Opfor},
            {TEXT("TECH 1"), {76.0, -2.0}, ERiverfrontUnitType::Technical, ERiverfrontSide::Opfor},
            {TEXT("DSHK 1"), {56.0, 22.0}, ERiverfrontUnitType::DShK, ERiverfrontSide::Opfor},
            {TEXT("LANCER"), {88.0, -42.0}, ERiverfrontUnitType::Armor, ERiverfrontSide::Opfor},
        };
        for (const FPlacements& Placement : Placements)
        {
            if (Placement.bOnlyLegacyProof && !bLegacyVehicleCapture)
            {
                continue; // QRF (Humvee) & CAS (Apache) are off-board AI Theatre Assets that enter/exit dynamically!
            }
            ARiverfrontUnit* Unit = GetWorld()->SpawnActor<ARiverfrontUnit>();
            Unit->Initialize(Environment, Placement.Name, Placement.Position, Placement.Type, Placement.Side);
            Units.Add(Unit);
            if (Unit->IsMortar())
            {
                MortarSection = Unit;
            }
            SoldierCount += Unit->GetSoldierCount();
        }
        SetSingleSelection(Units[0]);
    }
    else
    {
        const bool bLegacyVehicleCapture = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontHumveeProof"))
            || FParse::Param(FCommandLine::Get(), TEXT("RiverfrontSupportUnitsProof"));
        const struct FPlacements
        {
            const TCHAR* Name;
            FVector2D Position;
            ERiverfrontUnitType Type;
            ERiverfrontSide Side = ERiverfrontSide::Allied;
            bool bOnlyLegacyProof = false;
        } Placements[] = {
            {TEXT("HQ 1"), {-42.0, -14.0}, ERiverfrontUnitType::TaskForceCommander},
            {TEXT("ALPHA"), {-57, -16}, ERiverfrontUnitType::Infantry},
            {TEXT("BRAVO"), {-29, -2}, ERiverfrontUnitType::Infantry},
            {TEXT("CHARLIE"), {-5, -28}, ERiverfrontUnitType::Infantry},
            {TEXT("ROVER 1"), {11, -12}, ERiverfrontUnitType::Armor},
            {TEXT("ROVER 2"), {-80, 0}, ERiverfrontUnitType::Armor},
            {TEXT("CINDER"), {-2, 7.8}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor},
            {TEXT("FLINT"), {24, -34}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor},
            {TEXT("LANCER"), {60, -12}, ERiverfrontUnitType::Armor, ERiverfrontSide::Opfor},
            {TEXT("JACKAL 1"), {-13, -11}, ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied, true},
            {TEXT("REDLEG 1"), {-25, -33}, ERiverfrontUnitType::Mortar},
            {TEXT("CHALK 1"), {-34, -17}, ERiverfrontUnitType::BlackHawk},
            {TEXT("VIPER 1"), {-48, -25}, ERiverfrontUnitType::Apache, ERiverfrontSide::Allied, true},
            {TEXT("DSHK 1"), {34, -12}, ERiverfrontUnitType::DShK, ERiverfrontSide::Opfor},
        };
        for (const FPlacements& Placement : Placements)
        {
            if (Placement.bOnlyLegacyProof && !bLegacyVehicleCapture)
            {
                continue; // QRF (Humvee) & CAS (Apache) are off-board AI Theatre Assets that enter/exit dynamically!
            }
            ARiverfrontUnit* Unit = GetWorld()->SpawnActor<ARiverfrontUnit>();
            Unit->Initialize(Environment, Placement.Name, Placement.Position, Placement.Type, Placement.Side);
            Units.Add(Unit);
            if (Unit->IsMortar())
            {
                MortarSection = Unit;
            }
            SoldierCount += Unit->GetSoldierCount();
        }
        SetSingleSelection(Units[0]);
    }
    LoadWeaponAudio();
    LoadMortarRadio();
    LoadApacheRadio();
    InitVoiceCommandSocket();
    BulletPuffSystem = GetWorld()->SpawnActor<ARiverfrontBulletPuffSystem>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (BulletPuffSystem)
    {
        BulletPuffSystem->Initialize(Environment);
    }
    // Pre-warm M_RPGImpact D3D12 PSO silently underground on match start so the very first RPG launch renders smoke/fire on frame 0
    if (ARiverfrontGrenadeImpact* Warmup = GetWorld()->SpawnActor<ARiverfrontGrenadeImpact>(
            FVector(0.0, 0.0, -4000.0), FRotator::ZeroRotator))
    {
        Warmup->SetLifeSpan(0.4f);
    }

    if (FParse::Value(FCommandLine::Get(), TEXT("RiverfrontCaptureDir="), CaptureDirectory))
    {
        CaptureDirectory = FPaths::ConvertRelativePathToFull(CaptureDirectory);
        IFileManager::Get().MakeDirectory(*CaptureDirectory, true);
        ParseProofFlags();
        bFogOfWarEnabled = false;
        if (bCaptureTerrainProof)
        {
            bEncounterEnded = true;
            bOppositionAlerted = false;
            bSandboxAIEnabled = false;
        }
        Shipment.TotalTravelTime = 6.5;
        Shipment.TimeRemaining = Shipment.TotalTravelTime;
    }
    else
    {
        UpdateFogOfWar(GetWorld()->GetTimeSeconds());
        for (ARiverfrontUnit* Unit : Units)
        {
            if (!IsUnitSpottedForPlayer(*Unit)) Unit->SetActorHiddenInGame(true);
        }
    }
    UpdateCamera(0.0f, true);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_INTERACTIVE units=%d soldiers=%d ammo=%d"), Units.Num(), SoldierCount, Shipment.AvailableAmmo);
}

void ARiverfrontController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::F1, IE_Pressed, this, &ARiverfrontController::HighAngle);
    InputComponent->BindKey(EKeys::F2, IE_Pressed, this, &ARiverfrontController::LowAngle);
    const FKey NumKeys[9] = {
        EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five,
        EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine
    };
    for (int32 Slot = 1; Slot <= 9; ++Slot)
    {
        FInputKeyBinding KeyBind(FInputChord(NumKeys[Slot - 1]), IE_Pressed);
        KeyBind.KeyDelegate.GetDelegateForManualSet().BindUObject(this, &ARiverfrontController::HandleNumberKey, Slot);
        InputComponent->KeyBindings.Add(MoveTemp(KeyBind));
    }
    InputComponent->BindKey(EKeys::O, IE_Pressed, this, &ARiverfrontController::ToggleAttackMoveOrderMode);
    InputComponent->BindKey(EKeys::L, IE_Pressed, this, &ARiverfrontController::ToggleFogOfWar);
    InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &ARiverfrontController::ZoomIn);
    InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &ARiverfrontController::ZoomOut);
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ARiverfrontController::BeginSelectionDrag);
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &ARiverfrontController::EndSelectionDrag);
    InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ARiverfrontController::OrderAtCursor);
    InputComponent->BindKey(EKeys::X, IE_Pressed, this, &ARiverfrontController::StopSelected);
    InputComponent->BindKey(EKeys::U, IE_Pressed, this, &ARiverfrontController::UnloadTransport);
    InputComponent->BindKey(EKeys::B, IE_Pressed, this, &ARiverfrontController::ToggleBoundOrderMode);
    InputComponent->BindKey(EKeys::G, IE_Pressed, this, &ARiverfrontController::ToggleFragOrderMode);
    InputComponent->BindKey(EKeys::V, IE_Pressed, this, &ARiverfrontController::ToggleSmokeOrderMode);
    InputComponent->BindKey(EKeys::C, IE_Pressed, this, &ARiverfrontController::ToggleSuppressOrderMode);
    InputComponent->BindKey(EKeys::T, IE_Pressed, this, &ARiverfrontController::ToggleAT4OrderMode);
    InputComponent->BindKey(EKeys::H, IE_Pressed, this, &ARiverfrontController::OrderSelectedBuddyAid);
    InputComponent->BindKey(EKeys::K, IE_Pressed, this, &ARiverfrontController::OrderSelectedDigFoxhole);
    InputComponent->BindKey(EKeys::Y, IE_Pressed, this, &ARiverfrontController::CycleSelectedAttackPosture);
    InputComponent->BindKey(FInputChord(EKeys::Y, true, false, false, false), IE_Pressed, this, &ARiverfrontController::CycleSelectedAttackPosture);
    InputComponent->BindKey(EKeys::M, IE_Pressed, this, &ARiverfrontController::InvokeSelectedFireAndManeuver);
    InputComponent->BindKey(EKeys::Z, IE_Pressed, this, &ARiverfrontController::CallCasevacSupport);
    InputComponent->BindKey(EKeys::N, IE_Pressed, this, &ARiverfrontController::CallQRFSupport);
    InputComponent->BindKey(EKeys::J, IE_Pressed, this, &ARiverfrontController::ToggleCASZoneOrderMode);
    InputComponent->BindKey(EKeys::P, IE_Pressed, this, &ARiverfrontController::ToggleExtractIntent);
    InputComponent->BindKey(EKeys::R, IE_Pressed, this, &ARiverfrontController::RestartEncounter);
    InputComponent->BindKey(EKeys::F, IE_Pressed, this, &ARiverfrontController::FocusSelected);
    InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &ARiverfrontController::ToggleOperationalMap);
    InputComponent->BindKey(EKeys::Delete, IE_Pressed, this, &ARiverfrontController::DeleteSelectedSandboxUnit);
    InputComponent->BindKey(EKeys::BackSpace, IE_Pressed, this, &ARiverfrontController::DeleteSelectedSandboxUnit);
    InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ARiverfrontController::CancelSandboxPlacement);
    InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ARiverfrontController::HandleSpaceBar);
    // Local GPU Voice Command PTT (~, Mouse4, F6), 3D Tactical Grid Overlay (F7), Hybrid/Commander Mode toggle (F8)
    InputComponent->BindKey(EKeys::Tilde, IE_Pressed, this, &ARiverfrontController::BeginVoicePTT);
    InputComponent->BindKey(EKeys::Tilde, IE_Released, this, &ARiverfrontController::EndVoicePTT);
    InputComponent->BindKey(EKeys::ThumbMouseButton, IE_Pressed, this, &ARiverfrontController::BeginVoicePTT);
    InputComponent->BindKey(EKeys::ThumbMouseButton, IE_Released, this, &ARiverfrontController::EndVoicePTT);
    InputComponent->BindKey(EKeys::F6, IE_Pressed, this, &ARiverfrontController::BeginVoicePTT);
    InputComponent->BindKey(EKeys::F6, IE_Released, this, &ARiverfrontController::EndVoicePTT);
    InputComponent->BindKey(EKeys::F7, IE_Pressed, this, &ARiverfrontController::ToggleTacticalGridOverlay);
    InputComponent->BindKey(EKeys::F8, IE_Pressed, this, &ARiverfrontController::ToggleVoiceCommanderMode);
    InputComponent->BindKey(EKeys::F9, IE_Pressed, this, &ARiverfrontController::ToggleMissionCommandAutonomy);
    InputComponent->BindKey(EKeys::F10, IE_Pressed, this, &ARiverfrontController::ToggleDynamicVocalDialogue);
}

void ARiverfrontController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ShutdownVoiceCommandSocket();
    Super::EndPlay(EndPlayReason);
}

void ARiverfrontController::HighAngle()
{
    bLowAngle = false;
}

void ARiverfrontController::LowAngle()
{
    bLowAngle = true;
}

void ARiverfrontController::ZoomIn()
{
    Zoom = FMath::Max(0.052, Zoom - Zoom * 0.13);
}

void ARiverfrontController::ZoomOut()
{
    Zoom = FMath::Min(2.20, Zoom / 0.87);
}

void ARiverfrontController::FocusSelected()
{
    PruneInvalidSelections();
    if (!bOperational && !SelectedUnits.IsEmpty())
    {
        FVector2D Sum = FVector2D::ZeroVector;
        int32 Count = 0;
        for (const ARiverfrontUnit* Unit : SelectedUnits)
        {
            if (Unit && Unit->IsAlive())
            {
                Sum += Unit->GetGroundPosition();
                ++Count;
            }
        }
        if (Count > 0)
        {
            bLowAngle = true;
            Focus = Sum / double(Count);
            Zoom = 0.145;
        }
    }
}

void ARiverfrontController::ToggleOperationalMap()
{
    if (bBoardMenu)
    {
        return;
    }
    bOperational = !bOperational;
}

void ARiverfrontController::GetUSAccountabilityTotals(int32& OutWIA, int32& OutEvac, int32& OutKIA, int32& OutCaptured, bool& OutBodyBeingSeized) const
{
    OutWIA = 0;
    OutEvac = 0;
    OutKIA = 0;
    OutCaptured = 0;
    OutBodyBeingSeized = !ActiveBodyCaptures.IsEmpty();
    for (const ARiverfrontUnit* U : Units)
    {
        if (!U || U->GetSide() != ERiverfrontSide::Allied || !U->IsInfantry())
        {
            continue;
        }
        OutWIA += U->GetAwaitingEvacCount();
        OutEvac += U->GetEvacuatedCount();
        OutKIA += U->GetUnrecoveredKIACount();
        OutCaptured += U->GetCapturedCount();
    }
}

bool ARiverfrontController::HasAvailableCasevac() const
{
    for (const ARiverfrontUnit* U : Units)
    {
        if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && U->IsBlackHawk() && !U->IsOnCasevacMission())
        {
            return true;
        }
    }
    return false;
}

bool ARiverfrontController::HasAvailableQRF() const
{
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    return !QRFMission.bIsActive() && Now >= QRFMission.CooldownUntil;
}

bool ARiverfrontController::HasAvailableCAS() const
{
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    return !CASMission.bIsActive() && Now >= CASMission.CooldownUntil;
}

void ARiverfrontController::ToggleExtractIntent()
{
    if (!Selected || !Selected->IsAlive() || !Selected->IsInfantry() || Selected->GetSide() != ERiverfrontSide::Allied)
    {
        Notice = TEXT("Select a US infantry squad to toggle Buddy-Carry Extract");
        return;
    }
    const ERiverfrontCommanderIntent Next = (Selected->GetCommanderIntent() == ERiverfrontCommanderIntent::Extract)
        ? ERiverfrontCommanderIntent::Hold : ERiverfrontCommanderIntent::Extract;
    SetSelectedCommanderIntent(Next);
}

void ARiverfrontController::SetSelectedCommanderIntent(ERiverfrontCommanderIntent Intent)
{
    if (!Selected || !Selected->IsAlive() || !Selected->IsInfantry() || Selected->GetSide() != ERiverfrontSide::Allied)
    {
        return;
    }
    Selected->SetCommanderIntent(Intent);
    const TCHAR* Label = Intent == ERiverfrontCommanderIntent::Advance ? TEXT("ADVANCE")
        : (Intent == ERiverfrontCommanderIntent::Hold ? TEXT("HOLD / OVERWATCH") : TEXT("EXTRACT / PEEL BACK"));
    Notice = FString::Printf(TEXT("%s intent: %s"), *Selected->GetCallsign(), Label);
}

void ARiverfrontController::CycleSelectedAttackPosture()
{
    ARiverfrontUnit* Inf = FindSelectedInfantry();
    if (!Inf || Inf->GetSide() != ERiverfrontSide::Allied)
    {
        return;
    }
    if (IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift))
    {
        Inf->CycleDiscipline();
        Notice = FString::Printf(TEXT("Fire discipline / %s"), Inf->DisciplineLabel());
        return;
    }
    const auto Next = static_cast<ERiverfrontAttackPosture>((static_cast<int>(Inf->GetAttackPosture()) + 1) % 4);
    SetSelectedAttackPosture(Next);
}

void ARiverfrontController::SetSelectedAttackPosture(ERiverfrontAttackPosture Posture)
{
    ARiverfrontUnit* Inf = FindSelectedInfantry();
    if (!Inf || Inf->GetSide() != ERiverfrontSide::Allied)
    {
        return;
    }
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    for (ARiverfrontUnit* Squad : SelectedUnits)
    {
        if (Squad && Squad != Inf && Squad->IsAlive() && Squad->IsInfantry() && Squad->GetSide() == ERiverfrontSide::Allied)
            Squad->SetAttackPosture(Posture, Now);
    }
    Inf->SetAttackPosture(Posture, Now);
    Notice = FString::Printf(TEXT("%s / %s / %s"), *Inf->GetCallsign(),
        ARiverfrontUnit::AttackPostureLabel(Posture), RiverfrontPostureRules(Posture).Description);
}

void ARiverfrontController::InvokeSelectedFireAndManeuver()
{
    ARiverfrontUnit* Inf = FindSelectedInfantry();
    if (!Inf || Inf->GetSide() != ERiverfrontSide::Allied)
    {
        return;
    }
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    ARiverfrontUnit* Threat = Inf->GetEffectiveEngagementTarget();
    if (!Threat || !Threat->IsAlive() || Threat->IsEmbarked())
    {
        Threat = nullptr;
        double BestDistSq = FMath::Square(48.0);
        const FVector2D MyPos = Inf->GetGroundPosition();
        for (ARiverfrontUnit* Cand : Units)
        {
            if (!Cand || !Cand->IsAlive() || Cand->IsEmbarked() || !Inf->IsOpponent(*Cand) || Cand->IsAircraft() || !PersonallySpots(*Inf, *Cand))
            {
                continue;
            }
            const double D2 = FVector2D::DistSquared(MyPos, Cand->GetGroundPosition());
            if (D2 < BestDistSq)
            {
                BestDistSq = D2;
                Threat = Cand;
            }
        }
    }
    FString Reason;
    Inf->OrderFireAndManeuver(Now, Threat, Reason);
    Notice = Reason;
}

void ARiverfrontController::CallCasevacSupport()
{
    ARiverfrontUnit* TargetSq = (Selected && Selected->GetSide() == ERiverfrontSide::Allied && Selected->IsInfantry() && Selected->HasUnrecoveredCasualties())
        ? Selected.Get() : nullptr;
    if (!TargetSq)
    {
        for (ARiverfrontUnit* U : Units)
        {
            if (U && U->GetSide() == ERiverfrontSide::Allied && U->IsInfantry() && U->HasUnrecoveredCasualties())
            {
                TargetSq = U;
                break;
            }
        }
    }
    if (!TargetSq)
    {
        Notice = TEXT("No US casualties awaiting CASEVAC");
        return;
    }
    // Prevent duplicate Dustoff spawns if a Black Hawk is already inbound/extracting this squad (or already on an active CASEVAC run)!
    for (ARiverfrontUnit* U : Units)
    {
        if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && U->IsBlackHawk() && U->GetCasevacTargetSquad() == TargetSq)
        {
            Notice = FString::Printf(TEXT("%s is already inbound for %s CASEVAC!"), *U->GetCallsign(), *TargetSq->GetCallsign());
            return;
        }
    }
    for (ARiverfrontUnit* U : Units)
    {
        if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && U->IsBlackHawk() && !U->IsOnCasevacMission() && U->OrderCasevac(*TargetSq))
        {
            Notice = FString::Printf(TEXT("DUSTOFF INBOUND: %s dispatched for %s CASEVAC!"), *U->GetCallsign(), *TargetSq->GetCallsign());
            return;
        }
    }
    for (ARiverfrontUnit* U : Units)
    {
        if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && U->IsBlackHawk() && U->IsOnCasevacMission())
        {
            Notice = FString::Printf(TEXT("%s is already on a CASEVAC mission!"), *U->GetCallsign());
            return;
        }
    }
    // If all existing birds are busy or none is on the map (e.g., Sandbox or lost bird), dispatch an off-map Dustoff UH-60!
    if (Environment)
    {
        const FBox2D Bounds = Environment->GetPlayableBounds();
        const FVector2D Perim = TargetSq->IsInCasualtyPerimeter() ? TargetSq->GetCasualtyPerimeterCenter() : TargetSq->GetGroundPosition();
        const FVector2D SpawnPos(Bounds.Min.X + 6.0, FMath::Clamp(Perim.Y, Bounds.Min.Y + 8.0, Bounds.Max.Y - 8.0));
        if (ARiverfrontUnit* Dustoff = GetWorld()->SpawnActor<ARiverfrontUnit>())
        {
            Dustoff->Initialize(Environment, TEXT("DUSTOFF 1"), SpawnPos, ERiverfrontUnitType::BlackHawk, ERiverfrontSide::Allied);
            Units.Add(Dustoff);
            if (Dustoff->OrderCasevac(*TargetSq))
            {
                Notice = FString::Printf(TEXT("OFF-MAP DUSTOFF INBOUND: DUSTOFF 1 dispatched for %s CASEVAC!"), *TargetSq->GetCallsign());
                return;
            }
        }
    }
    Notice = TEXT("No UH-60 Black Hawk available for CASEVAC");
}

void ARiverfrontController::CallQRFSupport()
{
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    if (QRFMission.bIsActive())
    {
        Notice = TEXT("AI QRF element is already deployed on-station!");
        return;
    }
    if (Now < QRFMission.CooldownUntil)
    {
        Notice = FString::Printf(TEXT("QRF rearming off-board (%.0fs remaining)"), FMath::CeilToDouble(QRFMission.CooldownUntil - Now));
        return;
    }
    if (!Environment)
    {
        return;
    }

    // Prioritize any US infantry squad with unrecovered casualties; otherwise reinforce selected/active US infantry!
    ARiverfrontUnit* TargetSq = (Selected && Selected->GetSide() == ERiverfrontSide::Allied && Selected->IsInfantry() && Selected->HasUnrecoveredCasualties())
        ? Selected.Get() : nullptr;
    if (!TargetSq)
    {
        for (ARiverfrontUnit* U : Units)
        {
            if (U && U->GetSide() == ERiverfrontSide::Allied && U->IsInfantry() && U->HasUnrecoveredCasualties())
            {
                TargetSq = U;
                break;
            }
        }
    }
    if (!TargetSq)
    {
        TargetSq = (Selected && Selected->IsAlive() && Selected->GetSide() == ERiverfrontSide::Allied && Selected->IsInfantry())
            ? Selected.Get() : nullptr;
    }
    if (!TargetSq)
    {
        for (ARiverfrontUnit* U : Units)
        {
            if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && U->IsInfantry())
            {
                TargetSq = U;
                break;
            }
        }
    }
    const FBox2D Bounds = Environment->GetPlayableBounds();
    const FVector2D Rally = TargetSq
        ? (TargetSq->IsInCasualtyPerimeter() ? TargetSq->GetCasualtyPerimeterCenter() : TargetSq->GetGroundPosition())
        : Focus;
    const FVector2D EntryBase(Bounds.Min.X + 3.0, FMath::Clamp(Rally.Y, Bounds.Min.Y + 10.0, Bounds.Max.Y - 10.0));

    QRFMission = FRiverfrontQRFMission();
    QRFMission.Phase = ERiverfrontQRFPhase::Ingress;
    QRFMission.TargetSquad = TargetSq;
    QRFMission.RallyCenter = Rally;
    QRFMission.EgressPoint = EntryBase;
    QRFMission.StartedAt = Now;
    QRFMission.OnStationUntil = Now + 45.0;

    // Spawn AI-controlled QRF 1 (Mk 19 Humvee) + QRF 2 (Armor escort on large maps) off the friendly west edge!
    const bool bLargeBoard = (Bounds.GetSize().X >= 140.0);
    const int32 VehCount = bLargeBoard ? 2 : 1;
    for (int32 i = 0; i < VehCount; ++i)
    {
        FVector2D SpawnPos = EntryBase + FVector2D(0.0, i == 0 ? -3.0 : 5.0);
        SpawnPos.Y = FMath::Clamp(SpawnPos.Y, Bounds.Min.Y + 5.0, Bounds.Max.Y - 5.0);
        if (!Environment->CanMoveTo(SpawnPos, 1.35f))
        {
            static constexpr double ProbeY[] = {0.0, 6.0, -6.0, 12.0, -12.0, 18.0, -18.0};
            static constexpr double ProbeX[] = {3.0, 8.0, 14.0};
            bool bFound = false;
            for (double dx : ProbeX)
            {
                for (double dy : ProbeY)
                {
                    const FVector2D Cand(Bounds.Min.X + dx, FMath::Clamp(EntryBase.Y + dy, Bounds.Min.Y + 5.0, Bounds.Max.Y - 5.0));
                    if (Environment->CanMoveTo(Cand, 1.35f))
                    {
                        SpawnPos = Cand;
                        bFound = true;
                        break;
                    }
                }
                if (bFound) break;
            }
        }
        const ERiverfrontUnitType VType = (i == 0) ? ERiverfrontUnitType::Humvee : ERiverfrontUnitType::Armor;
        const FString Name = (i == 0) ? TEXT("QRF 1") : TEXT("QRF 2");
        if (ARiverfrontUnit* Veh = GetWorld()->SpawnActor<ARiverfrontUnit>())
        {
            Veh->Initialize(Environment, Name, SpawnPos, VType, ERiverfrontSide::Allied);
            Veh->SetAIControlledAsset(true);
            Units.Add(Veh);
            QRFMission.Vehicles.Add(Veh);
            const FVector2D Approach = Rally + FVector2D(-9.0, i == 0 ? -4.0 : 5.0);
            Veh->OrderMove(Environment->CanMoveTo(Approach, 1.35f) ? Approach : Rally);
        }
    }
    Notice = FString::Printf(TEXT("AI QRF DISPATCHED: %s entering from off-board to relieve %s!"),
        VehCount > 1 ? TEXT("QRF 1 & QRF 2") : TEXT("QRF 1"),
        TargetSq ? *TargetSq->GetCallsign() : TEXT("sector"));
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_QRF_DISPATCHED count=%d squad=%s rally=(%.1f,%.1f)"),
        QRFMission.Vehicles.Num(), TargetSq ? *TargetSq->GetCallsign() : TEXT("SECTOR"), Rally.X, Rally.Y);
}

void ARiverfrontController::ToggleCASZoneOrderMode()
{
    if (bOperational || bEncounterEnded)
    {
        return;
    }
    if (bCASZoneOrderMode)
    {
        bCASZoneOrderMode = false;
        Notice.Reset();
        return;
    }
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    if (CASMission.bIsActive())
    {
        Notice = TEXT("VIPER 1 is already flying an active CAS sortie!");
        return;
    }
    if (Now < CASMission.CooldownUntil)
    {
        Notice = FString::Printf(TEXT("CAS rearming off-board (%.0fs remaining)"), FMath::CeilToDouble(CASMission.CooldownUntil - Now));
        return;
    }
    // Require at least one living US infantry squad on the ground to act as JTAC!
    bool bHasJTAC = false;
    for (const ARiverfrontUnit* U : Units)
    {
        if (U && U->IsAlive() && !U->IsEmbarked() && U->GetSide() == ERiverfrontSide::Allied && U->IsInfantry())
        {
            bHasJTAC = true;
            break;
        }
    }
    if (!bHasJTAC)
    {
        Notice = TEXT("No US infantry JTAC on ground to designate CAS Engagement Zone!");
        return;
    }
    bBoundOrderMode = false;
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    bSuppressOrderMode = false;
    bAT4OrderMode = false;
    bCASZoneOrderMode = true;
    Notice = TEXT("JTAC CAS: Left-click to designate 52m Engagement Zone for VIPER 1 (RMB cancel)");
}

bool ARiverfrontController::DesignateCASZone(FVector2D ZoneCenter)
{
    bCASZoneOrderMode = false;
    if (!Environment)
    {
        return false;
    }
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    if (CASMission.bIsActive() || Now < CASMission.CooldownUntil)
    {
        return false;
    }
    // Pick nearest living US infantry squad as JTAC
    ARiverfrontUnit* JTAC = nullptr;
    double BestD = 1e9;
    for (ARiverfrontUnit* U : Units)
    {
        if (U && U->IsAlive() && !U->IsEmbarked() && U->GetSide() == ERiverfrontSide::Allied && U->IsInfantry())
        {
            const double D = FVector2D::Distance(U->GetGroundPosition(), ZoneCenter);
            if (D < BestD) { BestD = D; JTAC = U; }
        }
    }
    if (!JTAC)
    {
        Notice = TEXT("No US infantry JTAC available to call CAS");
        return false;
    }

    const FBox2D Bounds = Environment->GetPlayableBounds();
    const FVector2D SpawnPos(Bounds.Min.X - 10.0, FMath::Clamp(ZoneCenter.Y + 18.0, Bounds.Min.Y + 8.0, Bounds.Max.Y - 8.0));
    ARiverfrontUnit* Apache = GetWorld()->SpawnActor<ARiverfrontUnit>();
    if (!Apache)
    {
        return false;
    }
    Apache->Initialize(Environment, TEXT("VIPER 1"), SpawnPos, ERiverfrontUnitType::Apache, ERiverfrontSide::Allied);
    Apache->SetAIControlledAsset(true);
    const FVector2D ToZone = (ZoneCenter - SpawnPos).GetSafeNormal();
    if (!ToZone.IsNearlyZero())
    {
        Apache->SetActorRotation(FVector(ToZone.X, ToZone.Y, 0.0).Rotation());
    }
    Apache->SetApacheFlightProfile(36.0, 0.0, false, true, 22.0, 22.0, false);
    Units.Add(Apache);

    const FVector2D FromZone = (SpawnPos - ZoneCenter).GetSafeNormal();
    CASMission = FRiverfrontCASMission();
    CASMission.Phase = ERiverfrontCASPhase::Ingress;
    CASMission.Apache = Apache;
    CASMission.JTACSquad = JTAC;
    CASMission.ZoneCenter = ZoneCenter;
    CASMission.ZoneRadius = 26.0;
    CASMission.OrbitAngleRad = FMath::Atan2(FromZone.Y, FromZone.X);
    CASMission.OrbitDir = FMath::RandBool() ? 1.0 : -1.0;
    CASMission.StartedAt = Now;
    CASMission.OnStationUntil = Now + 70.0;

    Apache->SetDirectFlightWaypoint(ZoneCenter + FromZone * 115.0);
    Notice = FString::Printf(TEXT("%s JTAC: VIPER 1 cleared hot on Killbox (%.0f, %.0f) — ingressing from off-board!"),
        *JTAC->GetCallsign(), ZoneCenter.X, ZoneCenter.Y);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_CAS_ZONE_DESIGNATED jtac=%s bird=VIPER 1 x=%.1f y=%.1f radius=%.1f"),
        *JTAC->GetCallsign(), ZoneCenter.X, ZoneCenter.Y, CASMission.ZoneRadius);
    return true;
}

void ARiverfrontController::CallCASSupport()
{
    // Automatic hot-spot designation helper (used by automated proofs or quick dispatch):
    // Picks the hottest enemy cluster near a casualty perimeter and designates a JTAC CAS Engagement Zone!
    FVector2D FocusArea = (Selected && Selected->IsAlive()) ? Selected->GetGroundPosition() : Focus;
    for (ARiverfrontUnit* U : Units)
    {
        if (U && U->GetSide() == ERiverfrontSide::Allied && U->IsInfantry() && U->HasUnrecoveredCasualties())
        {
            FocusArea = U->IsInCasualtyPerimeter() ? U->GetCasualtyPerimeterCenter() : U->GetGroundPosition();
            break;
        }
    }
    ARiverfrontUnit* Threat = nullptr;
    double BestD = 1e9;
    for (ARiverfrontUnit* U : Units)
    {
        if (U && U->IsAlive() && !U->IsEmbarked() && U->GetSide() == ERiverfrontSide::Opfor && IsUnitSpottedForPlayer(*U))
        {
            const double D = FVector2D::Distance(FocusArea, U->GetGroundPosition());
            if (D < BestD) { BestD = D; Threat = U; }
        }
    }
    if (Threat)
    {
        DesignateCASZone(Threat->GetGroundPosition());
    }
}

ARiverfrontUnit* ARiverfrontController::FindUnitAtCursor() const
{
    FVector2D ScreenMouse;
    if (!GetMousePosition(ScreenMouse.X, ScreenMouse.Y))
    {
        return nullptr;
    }

    ARiverfrontUnit* Closest = nullptr;
    double Best = FMath::Square(28.0);
    for (ARiverfrontUnit* Unit : Units)
    {
        FVector2D Point;
        if (!Unit->IsAlive() || Unit->IsEmbarked() || !IsUnitSpottedForPlayer(*Unit) || !ProjectWorldLocationToScreen(Unit->MarkerPosition(), Point))
        {
            continue;
        }
        const double Distance = FVector2D::DistSquared(Point + FVector2D(0.0, -9.0), ScreenMouse);
        if (Distance < Best)
        {
            Closest = Unit;
            Best = Distance;
        }
    }
    return Closest;
}

int32 ARiverfrontController::SoldierAtCursor(const ARiverfrontUnit& Unit) const
{
    if (bCaptureInfantryArt)
    {
        return ReviewSoldier;
    }
    FVector2D Mouse;
    if (!GetMousePosition(Mouse.X, Mouse.Y))
    {
        return INDEX_NONE;
    }
    int32 Closest = INDEX_NONE;
    double Best = FMath::Square(FMath::Clamp(5.0 / Zoom, 20.0, 54.0));
    for (int32 Index = 0; Index < Unit.GetSoldierCount(); ++Index)
    {
        FVector2D Point;
        if (ProjectWorldLocationToScreen(Unit.SoldierDisplayPosition(Index), Point))
        {
            const double Distance = FVector2D::DistSquared(Point, Mouse);
            if (Distance < Best)
            {
                Best = Distance;
                Closest = Index;
            }
        }
    }
    return Closest;
}

bool ARiverfrontController::IsExitButtonHovered() const
{
    FVector2D Mouse;
    int32 Width = 0;
    int32 Height = 0;
    GetViewportSize(Width, Height);
    const double S = ComputeHudScale(Width, Height);
    return Width > 105.0 * S && Height > 107.0 * S
        && GetMousePosition(Mouse.X, Mouse.Y) && ExitButtonBounds(Width, Height).IsInsideOrOn(Mouse);
}

bool ARiverfrontController::IsMapSwitchButtonHovered() const
{
    FVector2D Mouse;
    int32 Width = 0;
    int32 Height = 0;
    GetViewportSize(Width, Height);
    const double S = ComputeHudScale(Width, Height);
    return Width > 227.0 * S && Height > 107.0 * S
        && GetMousePosition(Mouse.X, Mouse.Y) && MapSwitchButtonBounds(Width, Height).IsInsideOrOn(Mouse);
}

bool ARiverfrontController::IsHudToggleButtonHovered() const
{
    FVector2D Mouse;
    int32 Width = 0;
    int32 Height = 0;
    GetViewportSize(Width, Height);
    const double S = ComputeHudScale(Width, Height);
    const double MinW = (bHudCollapsed ? 114.0 : 349.0) * S;
    const double MinH = (bHudCollapsed ? 44.0 : 107.0) * S;
    return Width > MinW && Height > MinH
        && GetMousePosition(Mouse.X, Mouse.Y) && HudToggleButtonBounds(Width, Height, bHudCollapsed).IsInsideOrOn(Mouse);
}

void ARiverfrontController::ToggleHudCollapsed()
{
    bHudCollapsed = !bHudCollapsed;
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_HUD_COLLAPSE collapsed=%d"), bHudCollapsed ? 1 : 0);
}

int32 ARiverfrontController::HoveredBoardMenuIndex() const
{
    if (!bBoardMenu)
    {
        return INDEX_NONE;
    }
    FVector2D Mouse;
    int32 Width = 0;
    int32 Height = 0;
    GetViewportSize(Width, Height);
    if (Width <= 0 || Height <= 0 || !GetMousePosition(Mouse.X, Mouse.Y))
    {
        return INDEX_NONE;
    }
    for (int32 I = 0; I < UE_ARRAY_COUNT(BoardMenuOptions); ++I)
    {
        if (BoardMenuCardBounds(Width, Height, I).IsInsideOrOn(Mouse))
        {
            return I;
        }
    }
    return INDEX_NONE;
}

bool ARiverfrontController::IsBoardMenuExitHovered() const
{
    if (!bBoardMenu)
    {
        return false;
    }
    FVector2D Mouse;
    int32 Width = 0;
    int32 Height = 0;
    GetViewportSize(Width, Height);
    return Width > 0 && Height > 0 && GetMousePosition(Mouse.X, Mouse.Y)
        && BoardMenuExitBounds(Width, Height).IsInsideOrOn(Mouse);
}

double ARiverfrontController::GetSurfaceZ(FVector2D Ground) const
{
    return Environment ? double(Environment->SurfaceZ(Ground)) : 2.25;
}

bool ARiverfrontController::GetGroundPointAtCursor(FVector2D& OutGround, TOptional<double>* HouseZ) const
{
    FVector Origin, Direction;
    if (!Environment || !DeprojectMousePositionToWorld(Origin, Direction) || Direction.Z >= -0.02)
    {
        return false;
    }
    if (IsNaturalValleyMode() && GetWorld())
    {
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(CursorLandscapeTrace), true);
        const FVector Shell = Environment->HouseImpact(Origin, Origin + Direction*150000.);
        if (Environment->HouseAt(FVector2D(Shell)/100))
        {
            OutGround = FVector2D(Shell)/100;
            if (HouseZ) *HouseZ = Shell.Z;
            return true;
        }
        if (GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * 150000.0, ECC_Visibility, Params))
        {
            OutGround = FVector2D(Hit.Location.X / Metre, Hit.Location.Y / Metre);
            return true;
        }
        double Time = (225.0 - Origin.Z) / Direction.Z;
        for (int32 I = 0; I < 4; ++I)
        {
            const FVector Spot = (Origin + Direction * Time) / Metre;
            Time = (Environment->SurfaceZ(FVector2D(Spot.X, Spot.Y)) * Metre - Origin.Z) / Direction.Z;
        }
        const FVector Point = (Origin + Direction * Time) / Metre;
        OutGround = FVector2D(Point.X, Point.Y);
        return true;
    }
    double Time = (225.0 - Origin.Z) / Direction.Z;
    for (int32 I = 0; I < 2; ++I)
    {
        const FVector Spot = (Origin + Direction * Time) / Metre;
        Time = (Environment->SurfaceZ(FVector2D(Spot.X, Spot.Y)) * Metre - Origin.Z) / Direction.Z;
    }
    const FVector Point = (Origin + Direction * Time) / Metre;
    OutGround = FVector2D(Point.X, Point.Y);
    return true;
}

bool ARiverfrontController::GetHoverCoverInfo(FVector2D& OutCoverCenter, FVector2D& OutAlongWall,
    FVector2D& OutSafeNormal, double& OutWallLength, bool& bOutIsBuildingWall,
    ERiverfrontHoverCoverKind* OutCoverKind) const
{
    bOutIsBuildingWall = false;
    if (OutCoverKind)
    {
        *OutCoverKind = ERiverfrontHoverCoverKind::None;
    }
    if (bBoardMenu || bOperational || bEncounterEnded || !Environment || !Selected || !Selected->IsAlive() || !Selected->IsInfantry())
    {
        return false;
    }
    if (bFragOrderMode || bSmokeOrderMode || bSuppressOrderMode || bAT4OrderMode || bBoundOrderMode
        || bSandboxPlacing || bSandboxPlacingWall || bSandboxPlacingConcealment)
    {
        return false;
    }
    if (IsHudToggleButtonHovered() || (!bHudCollapsed && (IsExitButtonHovered() || IsMapSwitchButtonHovered() || IsSandboxUIHovered())))
    {
        return false;
    }
    if (const ARiverfrontUnit* HoveredUnit = FindUnitAtCursor())
    {
        if (Selected->IsOpponent(*HoveredUnit))
        {
            return false;
        }
    }
    FVector2D Ground;
    if (!GetGroundPointAtCursor(Ground))
    {
        return false;
    }
    // Prefer nearest alive enemy direction within 180m as threat hint for hover cover orientation
    FVector2D PreferredThreat = FVector2D::ZeroVector;
    double BestEnemyDistSq = FMath::Square(180.0);
    for (const ARiverfrontUnit* Other : Units)
    {
        if (!Other || !Other->IsAlive() || Other->IsEmbarked() || !Selected->IsOpponent(*Other) || !IsUnitSpottedForPlayer(*Other))
        {
            continue;
        }
        const double DSq = FVector2D::DistSquared(Ground, Other->GetGroundPosition());
        if (DSq < BestEnemyDistSq && DSq > 1.0)
        {
            BestEnemyDistSq = DSq;
            PreferredThreat = (Other->GetGroundPosition() - Ground).GetSafeNormal();
        }
    }
    if (PreferredThreat.IsNearlyZero())
    {
        const FVector Fwd3 = Selected->GetActorRotation().Vector();
        PreferredThreat = FVector2D(Fwd3.X, Fwd3.Y).GetSafeNormal();
    }
    ERiverfrontHoverCoverKind Kind = ERiverfrontHoverCoverKind::None;
    if (!Environment->FindHoverCoverNear(Ground, PreferredThreat, Selected->GetGroundPosition(),
        OutCoverCenter, OutAlongWall, OutSafeNormal, OutWallLength, Kind))
    {
        return false;
    }
    bOutIsBuildingWall = (Kind == ERiverfrontHoverCoverKind::BuildingWall);
    if (OutCoverKind)
    {
        *OutCoverKind = Kind;
    }
    return true;
}

bool ARiverfrontController::IsUnitSelected(const ARiverfrontUnit* Unit) const
{
    return Unit && SelectedUnits.Contains(Unit);
}

bool ARiverfrontController::IsDragBoxActive(FVector2D& OutMin, FVector2D& OutMax) const
{
    if (!bDraggingSelection || !bDragBoxActive)
    {
        return false;
    }
    OutMin = FVector2D(FMath::Min(DragStartScreen.X, DragCurrentScreen.X),
        FMath::Min(DragStartScreen.Y, DragCurrentScreen.Y));
    OutMax = FVector2D(FMath::Max(DragStartScreen.X, DragCurrentScreen.X),
        FMath::Max(DragStartScreen.Y, DragCurrentScreen.Y));
    return true;
}

void ARiverfrontController::PruneInvalidSelections()
{
    SelectedUnits.RemoveAll([](const TObjectPtr<ARiverfrontUnit>& Unit)
    {
        return !Unit || !Unit->IsAlive() || Unit->IsEmbarked() || Unit->IsAIControlledAsset();
    });
    if (Selected && !SelectedUnits.Contains(Selected))
    {
        Selected = SelectedUnits.IsEmpty() ? nullptr : SelectedUnits[0].Get();
    }
    if (!Selected && !SelectedUnits.IsEmpty())
    {
        Selected = SelectedUnits[0].Get();
    }
}

void ARiverfrontController::SetSingleSelection(ARiverfrontUnit* Unit)
{
    SelectedUnits.Reset();
    if (Unit && Unit->IsAlive() && !Unit->IsEmbarked() && !Unit->IsAIControlledAsset())
    {
        SelectedUnits.Add(Unit);
        Selected = Unit;
    }
    else
    {
        Selected = nullptr;
    }
    SyncTunedRadioChannelFromSelection();
}

void ARiverfrontController::SetMultiSelection(const TArray<ARiverfrontUnit*>& NewUnits)
{
    SelectedUnits.Reset();
    for (ARiverfrontUnit* Unit : NewUnits)
    {
        if (Unit && Unit->IsAlive() && !Unit->IsEmbarked() && !Unit->IsAIControlledAsset())
        {
            SelectedUnits.AddUnique(Unit);
        }
    }
    Selected = SelectedUnits.IsEmpty() ? nullptr : SelectedUnits[0].Get();
    SyncTunedRadioChannelFromSelection();
}

void ARiverfrontController::BeginSelectionDrag()
{
    bDraggingSelection = false;
    bDragBoxActive = false;

    if (bBoardMenu)
    {
        const int32 HoveredCard = HoveredBoardMenuIndex();
        if (HoveredCard >= 0 && HoveredCard < UE_ARRAY_COUNT(BoardMenuOptions))
        {
            const FName TargetLevel(BoardMenuOptions[HoveredCard].LevelPath);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_BOARD_SELECT target=%s"), *TargetLevel.ToString());
            UGameplayStatics::OpenLevel(this, TargetLevel);
            return;
        }
        if (IsBoardMenuExitHovered())
        {
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EXIT_BUTTON screen=menu"));
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
        return;
    }
    if (IsHudToggleButtonHovered())
    {
        ToggleHudCollapsed();
        return;
    }
    if (!bHudCollapsed && IsExitButtonHovered())
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EXIT_BUTTON screen=%s"), bOperational ? TEXT("supply") : TEXT("tactical"));
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        return;
    }
    if (!bHudCollapsed && IsMapSwitchButtonHovered())
    {
        SwitchMap();
        return;
    }
    if (!bOperational && !bHudCollapsed && TryGetMinimapWorldPoint(Focus))
    {
        return;
    }
    if (!bOperational && bAttackMoveOrderMode && Selected)
    {
        FVector2D Ground;
        if (GetGroundPointAtCursor(Ground))
        {
            IssueAttackMoveOrWaypoint(Ground, false);
        }
        bAttackMoveOrderMode = false;
        return;
    }
    if (!bOperational && !bHudCollapsed)
    {
        int32 AcctWIA = 0, AcctEvac = 0, AcctKIA = 0, AcctCap = 0;
        bool bBodySeized = false;
        GetUSAccountabilityTotals(AcctWIA, AcctEvac, AcctKIA, AcctCap, bBodySeized);
        const bool bHasLedger = (AcctWIA > 0 || AcctEvac > 0 || AcctKIA > 0 || AcctCap > 0 || bBodySeized);
        const double SupportTopY = bHasLedger ? 36.0 : 16.0;
        FVector2D Mouse;
        int32 Width = 0, Height = 0;
        GetViewportSize(Width, Height);
        if (GetMousePosition(Mouse.X, Mouse.Y))
        {
            for (int32 b = 0; b < 4; ++b)
            {
                if (CommanderSupportButtonBounds(Width, Height, b, SupportTopY).IsInsideOrOn(Mouse))
                {
                    if (b == 0) CallCasevacSupport();
                    else if (b == 1) CallQRFSupport();
                    else if (b == 2) ToggleCASZoneOrderMode();
                    else ToggleExtractIntent();
                    return;
                }
            }
        }
    }
    if (bCASZoneOrderMode || bOperational)
    {
        SelectUnit();
        return;
    }
    if (IsSandboxMode())
    {
        FVector2D Mouse;
        int32 Width = 0, Height = 0;
        GetViewportSize(Width, Height);
        if (!bHudCollapsed && GetMousePosition(Mouse.X, Mouse.Y) && HandleSandboxClick(Mouse, Width, Height))
        {
            return;
        }
        if (bSandboxPlacing || bSandboxPlacingWall || bSandboxPlacingConcealment)
        {
            SelectUnit();
            return;
        }
    }
    if (!bOperational && !bHudCollapsed)
    {
        FVector2D TFMouse;
        int32 TFWidth = 0, TFHeight = 0;
        GetViewportSize(TFWidth, TFHeight);
        if (GetMousePosition(TFMouse.X, TFMouse.Y) && HandleTaskForceHudClick(TFMouse, TFWidth, TFHeight))
        {
            return;
        }
    }
    if (FindSelectedInfantry() != nullptr && (bAT4OrderMode || bSuppressOrderMode || bSmokeOrderMode || bFragOrderMode || bBoundOrderMode))
    {
        SelectUnit();
        return;
    }
    if (FindSelectedMortar() != nullptr && (bMortarAreaOrderMode || bMortarTargetedOrderMode))
    {
        SelectUnit();
        return;
    }
    if (SelectedUnits.Num() <= 1 && Selected && Selected->IsInfantry())
    {
        FVector2D Mouse;
        int32 Width = 0, Height = 0;
        GetViewportSize(Width, Height);
        const double PanelOffset = IsInspectingSquad() ? 114.0 : 96.0;
        if (GetMousePosition(Mouse.X, Mouse.Y))
        {
            const bool bPostureBtn = Selected->GetSide() == ERiverfrontSide::Allied
                && (PostureButtonBounds(Width, Height, PanelOffset, 0).IsInsideOrOn(Mouse)
                    || PostureButtonBounds(Width, Height, PanelOffset, 1).IsInsideOrOn(Mouse)
                    || FireAndManeuverButtonBounds(Width, Height, PanelOffset).IsInsideOrOn(Mouse)
                    || PostureSectionBounds(Width, Height, PanelOffset).IsInsideOrOn(Mouse)
                    || ActionSectionBounds(Width, Height, PanelOffset).IsInsideOrOn(Mouse));
            if (FragButtonBounds(Width, Height).IsInsideOrOn(Mouse)
                || SmokeButtonBounds(Width, Height).IsInsideOrOn(Mouse)
                || SuppressButtonBounds(Width, Height).IsInsideOrOn(Mouse)
                || (Selected->GetSide() == ERiverfrontSide::Allied && AT4ButtonBounds(Width, Height).IsInsideOrOn(Mouse))
                || BoundButtonBounds(Width, Height).IsInsideOrOn(Mouse)
                || (Selected->HasWoundedSoldiers() && AidButtonBounds(Width, Height).IsInsideOrOn(Mouse))
                || FoxholeButtonBounds(Width, Height).IsInsideOrOn(Mouse)
                || bPostureBtn)
            {
                SelectUnit();
                return;
            }
        }
        if (bAT4OrderMode || bSuppressOrderMode || bSmokeOrderMode || bFragOrderMode || bBoundOrderMode)
        {
            SelectUnit();
            return;
        }
    }
    if (SelectedUnits.Num() <= 1 && Selected && Selected->IsMortar())
    {
        FVector2D Mouse;
        int32 Width = 0, Height = 0;
        GetViewportSize(Width, Height);
        if (GetMousePosition(Mouse.X, Mouse.Y))
        {
            if (MortarActionBounds(Width, Height, 0).IsInsideOrOn(Mouse))
            {
                ToggleMortarAreaOrderMode();
                return;
            }
            if (MortarActionBounds(Width, Height, 1).IsInsideOrOn(Mouse))
            {
                ToggleMortarTargetedOrderMode();
                return;
            }
            if (MortarActionBounds(Width, Height, 2).IsInsideOrOn(Mouse))
            {
                ToggleSelectedMortarDeploy();
                return;
            }
        }
        if (bMortarAreaOrderMode || bMortarTargetedOrderMode)
        {
            SelectUnit();
            return;
        }
    }

    FVector2D Mouse;
    if (GetMousePosition(Mouse.X, Mouse.Y))
    {
        bDraggingSelection = true;
        bDragBoxActive = false;
        DragStartScreen = Mouse;
        DragCurrentScreen = Mouse;
        bHoverBoxDragArmed = (GridOverlayMode == ERiverfrontGridOverlayMode::HoverOnly && GetGroundPointAtCursor(GridDragStartGround));
        GridDragCurrentGround = GridDragStartGround;
    }
}

void ARiverfrontController::EndSelectionDrag()
{
    if (!bDraggingSelection)
    {
        return;
    }
    FVector2D Mouse;
    if (GetMousePosition(Mouse.X, Mouse.Y))
    {
        DragCurrentScreen = Mouse;
    }
    FVector2D CurGround;
    if (bHoverBoxDragArmed && GetGroundPointAtCursor(CurGround))
    {
        GridDragCurrentGround = CurGround;
    }
    const bool bWasHoverBox = bHoverBoxDragArmed;
    bHoverBoxDragArmed = false;
    const bool bWasBox = bDragBoxActive || (FVector2D::Distance(DragStartScreen, DragCurrentScreen) >= 8.0);
    bDraggingSelection = false;
    bDragBoxActive = false;

    const bool bShift = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
    if (!bWasBox)
    {
        ARiverfrontUnit* Unit = FindUnitAtCursor();
        if (Unit && Unit->IsAIControlledAsset())
        {
            Notice = FString::Printf(TEXT("%s is AI-controlled theatre support (no manual micro)"), *Unit->GetCallsign());
            return;
        }
        if (Unit && (Unit->GetSide() == ERiverfrontSide::Allied || IsSandboxMode()))
        {
            if (bShift)
            {
                PruneInvalidSelections();
                if (SelectedUnits.Contains(Unit))
                {
                    SelectedUnits.Remove(Unit);
                    Selected = SelectedUnits.IsEmpty() ? nullptr : SelectedUnits[0].Get();
                }
                else
                {
                    SelectedUnits.AddUnique(Unit);
                    if (!Selected) Selected = Unit;
                }
            }
            else
            {
                SetSingleSelection(Unit);
            }
            bFragOrderMode = false;
            bSmokeOrderMode = false;
            bBoundOrderMode = false;
            bSuppressOrderMode = false;
            bAT4OrderMode = false;
            bMortarAreaOrderMode = false;
            bMortarTargetedOrderMode = false;
            bCASZoneOrderMode = false;
            Notice.Reset();
        }
        else if (!Unit && !bShift)
        {
            SetSingleSelection(nullptr);
            bFragOrderMode = false;
            bSmokeOrderMode = false;
            bBoundOrderMode = false;
            bSuppressOrderMode = false;
            bAT4OrderMode = false;
            bMortarAreaOrderMode = false;
            bMortarTargetedOrderMode = false;
            bCASZoneOrderMode = false;
            Notice.Reset();
        }
        return;
    }

    const FVector2D BoxMin(FMath::Min(DragStartScreen.X, DragCurrentScreen.X),
        FMath::Min(DragStartScreen.Y, DragCurrentScreen.Y));
    const FVector2D BoxMax(FMath::Max(DragStartScreen.X, DragCurrentScreen.X),
        FMath::Max(DragStartScreen.Y, DragCurrentScreen.Y));
    const FBox2D ScreenBox(BoxMin, BoxMax);

    TArray<ARiverfrontUnit*> BoxAllied;
    TArray<ARiverfrontUnit*> BoxOpfor;
    for (ARiverfrontUnit* Unit : Units)
    {
        if (!Unit || !Unit->IsAlive() || Unit->IsEmbarked() || Unit->IsAIControlledAsset())
        {
            continue;
        }
        if (Unit->GetSide() != ERiverfrontSide::Allied && !IsSandboxMode())
        {
            continue;
        }
        bool bInside = false;
        FVector2D Pt;
        if (ProjectWorldLocationToScreen(Unit->MarkerPosition(), Pt) && ScreenBox.IsInsideOrOn(Pt))
        {
            bInside = true;
        }
        else if (Unit->IsInfantry())
        {
            for (int32 S = 0; S < Unit->GetSoldierCount(); ++S)
            {
                if (!Unit->IsSoldierDown(S) && ProjectWorldLocationToScreen(Unit->SoldierDisplayPosition(S), Pt)
                    && ScreenBox.IsInsideOrOn(Pt))
                {
                    bInside = true;
                    break;
                }
            }
        }
        if (bInside)
        {
            if (Unit->GetSide() == ERiverfrontSide::Allied) BoxAllied.Add(Unit);
            else BoxOpfor.Add(Unit);
        }
    }

    const TArray<ARiverfrontUnit*>& Captured = !BoxAllied.IsEmpty() ? BoxAllied : BoxOpfor;
    if (Captured.IsEmpty() && bWasHoverBox && Environment
        && FVector2D::Distance(GridDragStartGround, GridDragCurrentGround) >= 4.0)
    {
        // Purely visual squared grid area highlight for reading coordinates (no direct firing!)
        PinnedHoverGridBox = RiverfrontGrid::SnapBoxToMinorGrid(
            GridDragStartGround, GridDragCurrentGround, Environment->GetPlayableBounds());
        bHasPinnedHoverGridBox = PinnedHoverGridBox.bIsValid;
        if (bHasPinnedHoverGridBox)
        {
            const FBox2D Bounds = Environment->GetPlayableBounds();
            const FVector2D Sz = PinnedHoverGridBox.GetSize();
            const FString GMin = RiverfrontGrid::WorldToGrid6(PinnedHoverGridBox.Min + FVector2D(0.5, 0.5), Bounds);
            const FString GMax = RiverfrontGrid::WorldToGrid6(PinnedHoverGridBox.Max - FVector2D(0.5, 0.5), Bounds);
            const FString GCtr = RiverfrontGrid::WorldToGrid6(PinnedHoverGridBox.GetCenter(), Bounds);
            Notice = FString::Printf(
                TEXT("GRID AREA: AB %s - %s (%.0fx%.0fm, CTR AB %s) — Esc/RMB clears highlight"),
                *GMin, *GMax, Sz.X, Sz.Y, *GCtr);
        }
        return;
    }
    if (bShift)
    {
        PruneInvalidSelections();
        for (ARiverfrontUnit* U : Captured)
        {
            SelectedUnits.AddUnique(U);
        }
        if (!Selected && !SelectedUnits.IsEmpty())
        {
            Selected = SelectedUnits[0].Get();
        }
    }
    else
    {
        SetMultiSelection(Captured);
    }
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    bBoundOrderMode = false;
    bSuppressOrderMode = false;
    bAT4OrderMode = false;
    bMortarAreaOrderMode = false;
    bMortarTargetedOrderMode = false;
    bCASZoneOrderMode = false;
    Notice.Reset();
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MULTI_SELECT count=%d"), SelectedUnits.Num());
}

void ARiverfrontController::SelectUnit()
{
    if (bBoardMenu)
    {
        const int32 HoveredCard = HoveredBoardMenuIndex();
        if (HoveredCard >= 0 && HoveredCard < UE_ARRAY_COUNT(BoardMenuOptions))
        {
            const FName TargetLevel(BoardMenuOptions[HoveredCard].LevelPath);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_BOARD_SELECT target=%s"), *TargetLevel.ToString());
            UGameplayStatics::OpenLevel(this, TargetLevel);
            return;
        }
        if (IsBoardMenuExitHovered())
        {
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EXIT_BUTTON screen=menu"));
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
        return;
    }
    if (IsHudToggleButtonHovered())
    {
        ToggleHudCollapsed();
        return;
    }
    if (!bHudCollapsed && IsExitButtonHovered())
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EXIT_BUTTON screen=%s"), bOperational ? TEXT("supply") : TEXT("tactical"));
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        return;
    }
    if (!bHudCollapsed && IsMapSwitchButtonHovered())
    {
        SwitchMap();
        return;
    }
    // Top-center clickable Commander Support Buttons ([Z] CASEVAC, [N] QRF, [J] CAS ZONE, [P] EXTRACT) — ALWAYS available in tactical play!
    if (!bOperational && !bHudCollapsed)
    {
        int32 AcctWIA = 0, AcctEvac = 0, AcctKIA = 0, AcctCap = 0;
        bool bBodySeized = false;
        GetUSAccountabilityTotals(AcctWIA, AcctEvac, AcctKIA, AcctCap, bBodySeized);
        const bool bHasLedger = (AcctWIA > 0 || AcctEvac > 0 || AcctKIA > 0 || AcctCap > 0 || bBodySeized);
        const double SupportTopY = bHasLedger ? 36.0 : 16.0;
        FVector2D Mouse;
        int32 Width = 0, Height = 0;
        GetViewportSize(Width, Height);
        if (GetMousePosition(Mouse.X, Mouse.Y))
        {
            for (int32 b = 0; b < 4; ++b)
            {
                if (CommanderSupportButtonBounds(Width, Height, b, SupportTopY).IsInsideOrOn(Mouse))
                {
                    if (b == 0) CallCasevacSupport();
                    else if (b == 1) CallQRFSupport();
                    else if (b == 2) ToggleCASZoneOrderMode();
                    else ToggleExtractIntent();
                    return;
                }
            }
        }
    }
    if (bCASZoneOrderMode)
    {
        FVector2D Ground;
        if (GetGroundPointAtCursor(Ground) && (!Environment || Environment->GetPlayableBounds().IsInside(Ground)))
        {
            DesignateCASZone(Ground);
        }
        else
        {
            bCASZoneOrderMode = false;
            Notice.Reset();
        }
        return;
    }
    if (bOperational)
    {
        return;
    }
    if (IsSandboxMode())
    {
        FVector2D Mouse;
        int32 Width = 0, Height = 0;
        GetViewportSize(Width, Height);
        if (!bHudCollapsed && GetMousePosition(Mouse.X, Mouse.Y) && HandleSandboxClick(Mouse, Width, Height))
        {
            return;
        }
        if (bSandboxPlacingWall)
        {
            FVector2D Ground;
            if (GetGroundPointAtCursor(Ground)
                && Environment->AddSandboxCover(Ground, IsSandboxWallNorthSouth(), SandboxCoverType, GetSandboxWallFacingSign()))
            {
                Notice = FString::Printf(TEXT("Placed %s (%s) at (%.0f, %.0f)"),
                    ARiverfrontEnvironment::CoverTypeLabel(SandboxCoverType),
                    GetSandboxWallOrientationLabel(), Ground.X, Ground.Y);
                if (SandboxCoverType == ERiverfrontCoverType::AfghanHouse)
                    Notice = TEXT("Place Taliban inside, Shift + place infantry on roof");
            }
            else
            {
                Notice = SandboxCoverType == ERiverfrontCoverType::AfghanHouse
                    ? TEXT("House needs a clear, level 13 m square") : TEXT("Click inside the sandbox boundary to place cover");
            }
            return;
        }
        if (bSandboxPlacingConcealment)
        {
            FVector2D Ground;
            if (GetGroundPointAtCursor(Ground) && Environment->AddSandboxConcealment(Ground, IsSandboxWallNorthSouth(), SandboxConcealmentType))
            {
                Notice = FString::Printf(TEXT("Placed %s (%s) at (%.0f, %.0f)"),
                    ARiverfrontEnvironment::ConcealmentTypeLabel(SandboxConcealmentType),
                    GetSandboxWallOrientationLabel(), Ground.X, Ground.Y);
            }
            else
            {
                Notice = TEXT("Click inside the sandbox boundary to place concealment");
            }
            return;
        }
        if (bSandboxPlacing)
        {
            FVector2D Ground;
            if (GetGroundPointAtCursor(Ground) && (Environment->HouseAt(Ground) || Environment->CanMoveTo(Ground, 1.5f)))
            {
                if (ARiverfrontUnit* Spawned = SpawnSandboxUnit(SandboxSpawnType, SandboxSpawnSide, Ground))
                {
                    SetSingleSelection(Spawned);
                }
            }
            else
            {
                Notice = TEXT("Click inside the sandbox boundary to place unit");
            }
            return;
        }
    }
    if (ARiverfrontUnit* ActiveInf = FindSelectedInfantry())
    {
        const bool bSingleInfCard = (SelectedUnits.Num() <= 1 && Selected == ActiveInf);
        FVector2D Mouse;
        int32 Width = 0, Height = 0;
        GetViewportSize(Width, Height);
        if (bSingleInfCard)
        {
            if (GetMousePosition(Mouse.X, Mouse.Y) && FragButtonBounds(Width, Height).IsInsideOrOn(Mouse))
            {
                ToggleFragOrderMode();
                return;
            }
            if (GetMousePosition(Mouse.X, Mouse.Y) && SmokeButtonBounds(Width, Height).IsInsideOrOn(Mouse))
            {
                ToggleSmokeOrderMode();
                return;
            }
            if (GetMousePosition(Mouse.X, Mouse.Y) && SuppressButtonBounds(Width, Height).IsInsideOrOn(Mouse))
            {
                ToggleSuppressOrderMode();
                return;
            }
            if (ActiveInf->GetSide() == ERiverfrontSide::Allied && GetMousePosition(Mouse.X, Mouse.Y) && AT4ButtonBounds(Width, Height).IsInsideOrOn(Mouse))
            {
                ToggleAT4OrderMode();
                return;
            }
            if (GetMousePosition(Mouse.X, Mouse.Y) && BoundButtonBounds(Width, Height).IsInsideOrOn(Mouse))
            {
                ToggleBoundOrderMode();
                return;
            }
            if (ActiveInf->HasWoundedSoldiers() && GetMousePosition(Mouse.X, Mouse.Y) && AidButtonBounds(Width, Height).IsInsideOrOn(Mouse))
            {
                OrderSelectedBuddyAid();
                return;
            }
            if (GetMousePosition(Mouse.X, Mouse.Y) && FoxholeButtonBounds(Width, Height).IsInsideOrOn(Mouse))
            {
                OrderSelectedDigFoxhole();
                return;
            }
            if (ActiveInf->GetSide() == ERiverfrontSide::Allied && GetMousePosition(Mouse.X, Mouse.Y))
            {
                const double PanelOffset = IsInspectingSquad() ? 114.0 : 96.0;
                static const ERiverfrontAttackPosture PostureOpts[] = {
                    ERiverfrontAttackPosture::Defensive,
                    ERiverfrontAttackPosture::Tactical,
                    ERiverfrontAttackPosture::Stealth,
                    ERiverfrontAttackPosture::Aggressive
                };
                for (int32 p = 0; p < 4; ++p)
                {
                    if (PostureButtonBounds(Width, Height, PanelOffset, p).IsInsideOrOn(Mouse))
                    {
                        SetSelectedAttackPosture(PostureOpts[p]);
                        return;
                    }
                }
                if (FireAndManeuverButtonBounds(Width, Height, PanelOffset).IsInsideOrOn(Mouse))
                {
                    InvokeSelectedFireAndManeuver();
                    return;
                }
            }
        }
        if (bAT4OrderMode)
        {
            ARiverfrontUnit* TargetUnit = FindUnitAtCursor();
            FVector2D Ground;
            TOptional<double> HouseZ;
            const bool HasGround = GetGroundPointAtCursor(Ground, &HouseZ);
            if (TargetUnit && ActiveInf->IsOpponent(*TargetUnit) && !(HouseZ.IsSet() && TargetUnit->IsGarrisoned()))
            {
                IssueAT4Fire(TargetUnit->GetGroundPosition(), TargetUnit);
            }
            else if (HasGround && (!Environment || Environment->GetPlayableBounds().IsInside(Ground)))
            {
                IssueAT4Fire(Ground, nullptr, HouseZ);
            }
            else
            {
                bAT4OrderMode = false;
                Notice.Reset();
            }
            return;
        }
        if (bSuppressOrderMode)
        {
            ARiverfrontUnit* TargetUnit = FindUnitAtCursor();
            FVector2D Ground;
            TOptional<double> HouseZ;
            const bool HasGround = GetGroundPointAtCursor(Ground, &HouseZ);
            if (TargetUnit && ActiveInf->IsOpponent(*TargetUnit) && !(HouseZ.IsSet() && TargetUnit->IsGarrisoned()))
            {
                IssueSuppressiveFire(TargetUnit->GetGroundPosition(), TargetUnit);
            }
            else if (HasGround && (!Environment || Environment->GetPlayableBounds().IsInside(Ground)))
            {
                IssueSuppressiveFire(Ground, nullptr, HouseZ);
            }
            else
            {
                bSuppressOrderMode = false;
                Notice.Reset();
            }
            return;
        }
        if (bSmokeOrderMode)
        {
            FVector2D Ground;
            if (GetGroundPointAtCursor(Ground) && (!Environment || Environment->GetPlayableBounds().IsInside(Ground)))
            {
                IssueSmokeGrenade(Ground);
            }
            else
            {
                bSmokeOrderMode = false;
                Notice.Reset();
            }
            return;
        }
        if (bFragOrderMode)
        {
            FVector2D Ground;
            if (GetGroundPointAtCursor(Ground) && (!Environment || Environment->GetPlayableBounds().IsInside(Ground)))
            {
                IssueHandGrenade(Ground);
            }
            else
            {
                bFragOrderMode = false;
                Notice.Reset();
            }
            return;
        }
        if (bBoundOrderMode)
        {
            FVector2D Ground;
            if (GetGroundPointAtCursor(Ground))
            {
                IssueBoundMove(Ground);
            }
            return;
        }
    }
    if (ARiverfrontUnit* ActiveMortar = FindSelectedMortar())
    {
        if (SelectedUnits.Num() <= 1 && Selected == ActiveMortar)
        {
            FVector2D Mouse;
            int32 Width = 0, Height = 0;
            GetViewportSize(Width, Height);
            if (GetMousePosition(Mouse.X, Mouse.Y))
            {
                if (MortarActionBounds(Width, Height, 0).IsInsideOrOn(Mouse))
                {
                    ToggleMortarAreaOrderMode();
                    return;
                }
                if (MortarActionBounds(Width, Height, 1).IsInsideOrOn(Mouse))
                {
                    ToggleMortarTargetedOrderMode();
                    return;
                }
                if (MortarActionBounds(Width, Height, 2).IsInsideOrOn(Mouse))
                {
                    ToggleSelectedMortarDeploy();
                    return;
                }
            }
        }
        if (bMortarAreaOrderMode || bMortarTargetedOrderMode)
        {
            const ERiverfrontMortarFireKind FireKind = bMortarAreaOrderMode
                ? ERiverfrontMortarFireKind::AreaFire : ERiverfrontMortarFireKind::TargetedArea;
            ARiverfrontUnit* TargetUnit = FindUnitAtCursor();
            FVector2D Ground;
            ARiverfrontUnit* SpotterInf = FindSelectedInfantry();
            if (TargetUnit && ActiveMortar->IsOpponent(*TargetUnit))
            {
                RequestMortarFire(TargetUnit->GetGroundPosition(), FireKind, TargetUnit, SpotterInf);
            }
            else if (GetGroundPointAtCursor(Ground))
            {
                RequestMortarFire(Ground, FireKind, nullptr, SpotterInf);
            }
            else
            {
                bMortarAreaOrderMode = false;
                bMortarTargetedOrderMode = false;
                Notice.Reset();
            }
            return;
        }
    }
    ARiverfrontUnit* Unit = FindUnitAtCursor();
    if (Unit && Unit->IsAIControlledAsset())
    {
        Notice = FString::Printf(TEXT("%s is AI-controlled theatre support (no manual micro)"), *Unit->GetCallsign());
        return;
    }
    if (!Unit || Unit->GetSide() == ERiverfrontSide::Allied || IsSandboxMode())
    {
        SetSingleSelection(Unit);
        bFragOrderMode = false;
        bSmokeOrderMode = false;
        bBoundOrderMode = false;
        bSuppressOrderMode = false;
        bAT4OrderMode = false;
        bMortarAreaOrderMode = false;
        bMortarTargetedOrderMode = false;
        bCASZoneOrderMode = false;
        Notice.Reset();
    }
}

void ARiverfrontController::OrderAtCursor()
{
    if (bBoardMenu)
    {
        return;
    }
    if (IsSandboxMode() && (bSandboxPlacing || bSandboxPlacingWall || bSandboxPlacingConcealment))
    {
        CancelSandboxPlacement();
        return;
    }
    if (bCASZoneOrderMode)
    {
        bCASZoneOrderMode = false;
        Notice.Reset();
        return;
    }
    if (bSmokeOrderMode)
    {
        bSmokeOrderMode = false;
        Notice.Reset();
        return;
    }
    if (bSuppressOrderMode)
    {
        bSuppressOrderMode = false;
        Notice.Reset();
        return;
    }
    if (bAT4OrderMode)
    {
        bAT4OrderMode = false;
        Notice.Reset();
        return;
    }
    if (bMortarAreaOrderMode || bMortarTargetedOrderMode)
    {
        bMortarAreaOrderMode = false;
        bMortarTargetedOrderMode = false;
        Notice.Reset();
        return;
    }
    if (bHasPinnedHoverGridBox && !Selected)
    {
        bHasPinnedHoverGridBox = false;
        Notice.Reset();
        return;
    }
    if (bOperational || bEncounterEnded || !Selected || IsHudToggleButtonHovered()
        || (!bHudCollapsed && (IsExitButtonHovered() || IsMapSwitchButtonHovered() || IsSandboxUIHovered())))
    {
        return;
    }
    FVector2D MinimapWorld;
    if (!bHudCollapsed && TryGetMinimapWorldPoint(MinimapWorld))
    {
        if (bAttackMoveOrderMode)
        {
            IssueAttackMoveOrWaypoint(MinimapWorld, false);
            bAttackMoveOrderMode = false;
        }
        else if (IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift))
        {
            IssueAttackMoveOrWaypoint(MinimapWorld, true);
        }
        else
        {
            IssueMove(MinimapWorld);
        }
        return;
    }
    if (bFragOrderMode && Selected->IsInfantry())
    {
        ARiverfrontUnit* TargetUnit = FindUnitAtCursor();
        FVector2D Ground;
        if (TargetUnit && Selected->IsOpponent(*TargetUnit))
        {
            IssueHandGrenade(TargetUnit->GetGroundPosition());
        }
        else if (GetGroundPointAtCursor(Ground) && (!Environment || Environment->GetPlayableBounds().IsInside(Ground)))
        {
            IssueHandGrenade(Ground);
        }
        else
        {
            bFragOrderMode = false;
            Notice.Reset();
        }
        return;
    }
    const bool bBoundShortcut = Selected->IsInfantry() && (bBoundOrderMode || IsInputKeyDown(EKeys::LeftAlt) || IsInputKeyDown(EKeys::RightAlt));
    if (bBoundShortcut)
    {
        if (bVoiceMovementOnly)
        {
            bBoundOrderMode = false;
            Notice = TEXT("COMMANDER MODE [F8]: Issue bound/movement by voice over grid (hold ~ / Mouse4 / F6)");
            return;
        }
        FVector2D Ground;
        if (GetGroundPointAtCursor(Ground))
        {
            IssueBoundMove(Ground);
        }
        return;
    }
    ARiverfrontUnit* Unit = FindUnitAtCursor();
    const bool bFireRequest = (Selected->IsMortar() || Selected->IsInfantry()) &&
        (IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift));
    if (Unit && Selected->IsOpponent(*Unit))
    {
        if (bFireRequest && Selected->IsInfantry())
        {
            RequestMortarFire(Unit->GetGroundPosition(), ERiverfrontMortarFireKind::Unit, Unit, Selected.Get());
        }
        else
        {
            IssueAttack(*Unit);
        }
        return;
    }
    if (Selected->IsBlackHawk() && Unit && Unit->GetSide() == ERiverfrontSide::Allied && Unit->IsInfantry() && Unit->HasUnrecoveredCasualties())
    {
        if (Selected->OrderCasevac(*Unit))
        {
            Notice = FString::Printf(TEXT("DUSTOFF INBOUND: %s dispatched for %s CASEVAC!"), *Selected->GetCallsign(), *Unit->GetCallsign());
        }
        return;
    }
    if ((Selected->IsHumvee() || (Selected->IsVehicle() && !Selected->IsAircraft() && !Selected->IsTechnical()))
        && Unit && Unit->GetSide() == ERiverfrontSide::Allied && Unit->IsInfantry() && Unit->HasUnrecoveredCasualties())
    {
        if (Selected->OrderQRFRescue(*Unit))
        {
            Notice = FString::Printf(TEXT("QRF ROLLING: %s rushing to relieve %s!"), *Selected->GetCallsign(), *Unit->GetCallsign());
        }
        return;
    }
    if (Selected->IsInfantry() && Unit && Unit->CanEmbark(*Selected))
    {
        if (Unit->OrderEmbark(*Selected))
        {
            Notice = FString::Printf(TEXT("%s boarding %s"), *Selected->GetCallsign(), *Unit->GetCallsign());
        }
        return;
    }
    FVector2D Ground;
    if (!GetGroundPointAtCursor(Ground))
    {
        return;
    }
    if (bAttackMoveOrderMode)
    {
        if (bVoiceMovementOnly)
        {
            bAttackMoveOrderMode = false;
            Notice = TEXT("COMMANDER MODE [F8]: Issue movement by voice over grid (hold ~ / Mouse4 / F6)");
            return;
        }
        IssueAttackMoveOrWaypoint(Ground, false);
        bAttackMoveOrderMode = false;
        return;
    }
    if (bFireRequest)
    {
        if (Selected->IsInfantry() && (IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift)))
        {
            if (bVoiceMovementOnly)
            {
                Notice = TEXT("COMMANDER MODE [F8]: Issue movement by voice over grid (hold ~ / Mouse4 / F6)");
                return;
            }
            IssueAttackMoveOrWaypoint(Ground, true);
            return;
        }
        RequestMortarFire(Ground, ERiverfrontMortarFireKind::AreaFire, nullptr,
            Selected->IsInfantry() ? Selected.Get() : nullptr);
    }
    else
    {
        if (bVoiceMovementOnly)
        {
            Notice = TEXT("COMMANDER MODE [F8]: Click movement disabled — hold [~ / Mouse4 / F6] and speak grid reference");
            return;
        }
        PruneInvalidSelections();
        if (Selected->IsInfantry() && (IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl)))
        {
            IssueMove(Ground, true);
            return;
        }
        if (SelectedUnits.Num() == 1 && Selected && Selected->IsInfantry())
        {
            FVector2D CoverCenter, CoverAlong, CoverNormal;
            double CoverLen = 0.0;
            bool bBuildingCover = false;
            ERiverfrontHoverCoverKind CoverKind = ERiverfrontHoverCoverKind::None;
            if (GetHoverCoverInfo(CoverCenter, CoverAlong, CoverNormal, CoverLen, bBuildingCover, &CoverKind)
                && Selected->OrderMoveToCover(CoverCenter, -CoverNormal,
                    CoverKind == ERiverfrontHoverCoverKind::TreeLine || CoverKind == ERiverfrontHoverCoverKind::Rock))
            {
                Notice.Reset();
                const TCHAR* KindLabel = (CoverKind == ERiverfrontHoverCoverKind::BuildingWall) ? TEXT("building")
                    : (CoverKind == ERiverfrontHoverCoverKind::TreeLine ? TEXT("treeline")
                        : (CoverKind == ERiverfrontHoverCoverKind::Rock ? TEXT("rock") : TEXT("cover")));
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MOVE_ACCEPTED unit=%s x=%.1f y=%.1f cover=%s"),
                    *Selected->GetCallsign(), CoverCenter.X, CoverCenter.Y, KindLabel);
                return;
            }
        }
        IssueMove(Ground);
    }
}

void ARiverfrontController::ToggleBoundOrderMode()
{
    ARiverfrontUnit* Inf = FindSelectedInfantry();
    if (bOperational || !Inf)
    {
        bBoundOrderMode = false;
        return;
    }
    bSandboxPlacing = false;
    bSandboxPlacingWall = false;
    bSandboxPlacingConcealment = false;
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    bSuppressOrderMode = false;
    bAT4OrderMode = false;
    bCASZoneOrderMode = false;
    bBoundOrderMode = !bBoundOrderMode;
    Notice = bBoundOrderMode
        ? FString::Printf(TEXT("Bounding Overwatch armed for %s — click ground destination (Esc cancels)"), *Inf->GetCallsign())
        : FString();
}

void ARiverfrontController::IssueBoundMove(FVector2D Destination)
{
    PruneInvalidSelections();
    bBoundOrderMode = false;
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    TArray<ARiverfrontUnit*> InfUnits;
    for (ARiverfrontUnit* U : SelectedUnits)
    {
        if (U && U->IsAlive() && U->IsInfantry() && !U->IsEmbarked())
        {
            InfUnits.Add(U);
        }
    }
    if (InfUnits.IsEmpty())
    {
        return;
    }
    FVector2D AvgCenter = FVector2D::ZeroVector;
    for (ARiverfrontUnit* U : InfUnits) AvgCenter += U->GetGroundPosition();
    AvgCenter /= double(InfUnits.Num());
    const FVector2D Fwd = (Destination - AvgCenter).GetSafeNormal();
    const FVector2D Right = Fwd.IsNearlyZero() ? FVector2D(0.0, 1.0) : FVector2D(-Fwd.Y, Fwd.X);
    FString Refusals;
    int32 OrderedCount = 0;
    for (int32 i = 0; i < InfUnits.Num(); ++i)
    {
        const double Offset = (double(i) - 0.5 * double(InfUnits.Num() - 1)) * 11.5;
        FVector2D Target = Destination + Right * Offset;
        if (Environment && !Environment->CanMoveTo(Target, 0.45f))
        {
            Target = Destination;
        }
        if (!RefusesAdvance(*InfUnits[i], Target, Refusals) && InfUnits[i]->OrderBoundMove(Target))
        {
            InfUnits[OrderedCount++] = InfUnits[i];
        }
    }
    for (int32 i = 1; i < OrderedCount; i += 2)
        InfUnits[i-1]->PairBoundWith(*InfUnits[i]);
    if (!Refusals.IsEmpty()) return;
    if (OrderedCount == 0)
    {
        Notice = TEXT("No clear bounding route to that location");
        return;
    }
    Notice = (OrderedCount == 1)
        ? FString::Printf(TEXT("%s bounding overwatch (Alpha covers, Bravo advances)"), *InfUnits[0]->GetCallsign())
        : FString::Printf(TEXT("%d squads bounding overwatch"), OrderedCount);
}

void ARiverfrontController::ToggleFragOrderMode()
{
    ARiverfrontUnit* Inf = FindSelectedInfantry();
    if (bOperational || bEncounterEnded || !Inf)
    {
        bFragOrderMode = false;
        return;
    }
    if (bFragOrderMode)
    {
        bFragOrderMode = false;
        Notice.Reset();
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Inf->GetHandGrenadeCount() <= 0)
    {
        Notice = FString::Printf(TEXT("%s has no frag grenades remaining"), *Inf->GetCallsign());
        return;
    }
    const double Cooldown = Inf->GetHandGrenadeCooldownRemaining(Now);
    if (Cooldown > 0.0)
    {
        Notice = FString::Printf(TEXT("%s frag cooldown: %.1fs"), *Inf->GetCallsign(), Cooldown);
        return;
    }
    bSandboxPlacing = false;
    bSandboxPlacingWall = false;
    bSandboxPlacingConcealment = false;
    bBoundOrderMode = false;
    bSmokeOrderMode = false;
    bSuppressOrderMode = false;
    bAT4OrderMode = false;
    bCASZoneOrderMode = false;
    bFragOrderMode = true;
    Notice = FString::Printf(TEXT("Frag Target Mode (%d left) — click ground within %.0fm (Esc cancels)"),
        Inf->GetHandGrenadeCount(), RiverfrontHandGrenadeMaxRange);
}

void ARiverfrontController::IssueHandGrenade(FVector2D TargetGround)
{
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    ARiverfrontUnit* Inf = FindSelectedInfantry();
    if (!Inf)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    FString Reason;
    if (!Inf->OrderThrowHandGrenade(TargetGround, Now, Reason))
    {
        Notice = Reason.IsEmpty() ? TEXT("Unable to throw frag grenade") : Reason;
        return;
    }
    if (Inf->HasPendingFragGrenadeOrder())
    {
        Notice = FString::Printf(TEXT("%s closing into frag range (<= %.0fm)"), *Inf->GetCallsign(), RiverfrontHandGrenadeMaxRange);
    }
    else
    {
        const double Dist = FVector2D::Distance(Inf->GetGroundPosition(), TargetGround);
        Notice = FString::Printf(TEXT("%s frag out! (%.0fm lob)"), *Inf->GetCallsign(), Dist);
    }
}

void ARiverfrontController::ToggleSmokeOrderMode()
{
    ARiverfrontUnit* Inf = FindSelectedInfantry();
    if (bOperational || bEncounterEnded || !Inf)
    {
        bSmokeOrderMode = false;
        return;
    }
    if (bSmokeOrderMode)
    {
        bSmokeOrderMode = false;
        Notice.Reset();
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Inf->GetSmokeGrenadeCount() <= 0)
    {
        Notice = FString::Printf(TEXT("%s has no M18 smoke grenades remaining"), *Inf->GetCallsign());
        return;
    }
    const double Cooldown = Inf->GetSmokeGrenadeCooldownRemaining(Now);
    if (Cooldown > 0.0)
    {
        Notice = FString::Printf(TEXT("%s smoke cooldown: %.1fs"), *Inf->GetCallsign(), Cooldown);
        return;
    }
    bSandboxPlacing = false;
    bSandboxPlacingWall = false;
    bSandboxPlacingConcealment = false;
    bBoundOrderMode = false;
    bFragOrderMode = false;
    bSuppressOrderMode = false;
    bAT4OrderMode = false;
    bCASZoneOrderMode = false;
    bSmokeOrderMode = true;
    Notice = FString::Printf(TEXT("M18 Smoke Target Mode (%d left) — click ground within %.0fm (RMB/Esc cancels)"),
        Inf->GetSmokeGrenadeCount(), RiverfrontSmokeGrenadeMaxRange);
}

void ARiverfrontController::IssueSmokeGrenade(FVector2D TargetGround)
{
    bSmokeOrderMode = false;
    bFragOrderMode = false;
    ARiverfrontUnit* Inf = FindSelectedInfantry();
    if (!Inf)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    FString Reason;
    if (!Inf->OrderThrowSmokeGrenade(TargetGround, Now, Reason))
    {
        Notice = Reason.IsEmpty() ? TEXT("Unable to throw smoke grenade") : Reason;
        return;
    }
    if (Inf->HasPendingSmokeGrenadeOrder())
    {
        Notice = FString::Printf(TEXT("%s closing into smoke range (<= %.0fm)"), *Inf->GetCallsign(), RiverfrontSmokeGrenadeMaxRange);
    }
    else
    {
        const double Dist = FVector2D::Distance(Inf->GetGroundPosition(), TargetGround);
        Notice = FString::Printf(TEXT("%s smoke out! (%.0fm screen)"), *Inf->GetCallsign(), Dist);
    }
}

void ARiverfrontController::ToggleSuppressOrderMode()
{
    if (!bOperational && !bEncounterEnded && SelectedUnits.Num() <= 1 && Selected && Selected->IsMortar())
    {
        ToggleMortarAreaOrderMode();
        return;
    }
    ARiverfrontUnit* Inf = FindSelectedInfantry();
    if (bOperational || bEncounterEnded || !Inf)
    {
        if (!bOperational && !bEncounterEnded && FindSelectedMortar())
        {
            ToggleMortarAreaOrderMode();
            return;
        }
        bSuppressOrderMode = false;
        return;
    }
    if (bSuppressOrderMode)
    {
        bSuppressOrderMode = false;
        Notice.Reset();
        return;
    }
    if (bAT4OrderMode)
    {
        bAT4OrderMode = false;
        Notice.Reset();
        return;
    }
    bMortarAreaOrderMode = false;
    bMortarTargetedOrderMode = false;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Inf->IsSuppressingFire(Now))
    {
        Notice = FString::Printf(TEXT("%s is already laying down suppressive fire"), *Inf->GetCallsign());
        return;
    }
    if (Inf->IsSuppressReloading(Now))
    {
        Notice = FString::Printf(TEXT("%s reloading after suppressive volley"), *Inf->GetCallsign());
        return;
    }
    const double Cooldown = Inf->GetSuppressCooldownRemaining(Now);
    if (Cooldown > 0.0)
    {
        Notice = FString::Printf(TEXT("%s suppressive fire cooldown: %.1fs"), *Inf->GetCallsign(), Cooldown);
        return;
    }
    bSandboxPlacing = false;
    bSandboxPlacingWall = false;
    bSandboxPlacingConcealment = false;
    bBoundOrderMode = false;
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    bAT4OrderMode = false;
    bCASZoneOrderMode = false;
    bSuppressOrderMode = true;
    Notice = FString::Printf(TEXT("Suppressive Fire Mode (%.0fm range, %.1fm zone) — click enemy or cover sector (RMB/Esc cancels)"),
        RiverfrontSuppressMaxRange, RiverfrontSuppressRadius);
}

void ARiverfrontController::IssueSuppressiveFire(FVector2D TargetGround, ARiverfrontUnit* TargetUnit, TOptional<double> HouseZ)
{
    bSuppressOrderMode = false;
    ARiverfrontUnit* Inf = FindSelectedInfantry();
    if (!Inf)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    FString Reason;
    for (const auto& Friendly : Units)
    {
        if (Friendly && Friendly->IsAlive() && !Friendly->IsEmbarked() && !Inf->IsOpponent(*Friendly)
            && FVector2D::Distance(Friendly->GetGroundPosition(), TargetGround) <= RiverfrontSuppressRadius + 2)
        {
            Notice = TEXT("Suppressive fire withheld / friendlies in the beaten zone");
            return;
        }
    }
    const ARiverfrontUnit* Contact = TargetUnit;
    if (TargetUnit && !PersonallySpots(*Inf, *TargetUnit)) TargetUnit = nullptr;
    if (!Inf->OrderSuppressiveFire(TargetGround, TargetUnit, Now, Reason, false, HouseZ))
    {
        Notice = Reason.IsEmpty() ? TEXT("Unable to initiate suppressive fire") : Reason;
        return;
    }
    if (Contact && !TargetUnit)
    {
        Inf->SetReportFireEnd(Now + RiverfrontSuppressDuration, Contact);
        if (const auto* Shared = EnemyIntel.Find(Contact))
        {
            auto Report = *Shared;
            if (Report.State == ERiverfrontContact::Spotted) Report.State = ERiverfrontContact::Lost;
            Inf->RefreshSuppression(*Contact, Report, Now);
        }
    }
    if (TargetUnit && TargetUnit->IsAlive())
    {
        Notice = FString::Printf(TEXT("%s laying down SUPPRESSIVE FIRE on %s! (%.0fs cyclic volley)"),
            *Inf->GetCallsign(), *TargetUnit->GetCallsign(), RiverfrontSuppressDuration);
    }
    else
    {
        Notice = FString::Printf(TEXT("%s suppressing sector (%.0f, %.0f)! (%.0fs cyclic volley)"),
            *Inf->GetCallsign(), TargetGround.X, TargetGround.Y, RiverfrontSuppressDuration);
    }
}

void ARiverfrontController::ToggleAT4OrderMode()
{
    if (!bOperational && !bEncounterEnded && SelectedUnits.Num() <= 1 && Selected && Selected->IsMortar())
    {
        ToggleMortarTargetedOrderMode();
        return;
    }
    ARiverfrontUnit* Inf = FindSelectedInfantry();
    if (bOperational || bEncounterEnded || !Inf || Inf->GetSide() != ERiverfrontSide::Allied)
    {
        if (!bOperational && !bEncounterEnded && FindSelectedMortar())
        {
            ToggleMortarTargetedOrderMode();
            return;
        }
        bAT4OrderMode = false;
        return;
    }
    if (bAT4OrderMode)
    {
        bAT4OrderMode = false;
        Notice.Reset();
        return;
    }
    bMortarAreaOrderMode = false;
    bMortarTargetedOrderMode = false;
    if (Inf->GetAT4Count() <= 0)
    {
        Notice = FString::Printf(TEXT("%s has already expended its disposable AT4"), *Inf->GetCallsign());
        return;
    }
    if (Inf->IsPreparingAT4())
    {
        Notice = FString::Printf(TEXT("%s is already shouldering the AT4"), *Inf->GetCallsign());
        return;
    }
    if (Inf->GetAT4CarrierIndex() == INDEX_NONE)
    {
        Notice = FString::Printf(TEXT("%s AT4 gunner is down"), *Inf->GetCallsign());
        return;
    }
    bSandboxPlacing = false;
    bSandboxPlacingWall = false;
    bSandboxPlacingConcealment = false;
    bBoundOrderMode = false;
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    bSuppressOrderMode = false;
    bCASZoneOrderMode = false;
    bAT4OrderMode = true;
    Notice = FString::Printf(TEXT("M136 AT4 84mm HEAT (%.0f-%.0fm range, 1 shot) — click enemy armor or cover (RMB/Esc cancels)"),
        RiverfrontAT4MinRange, RiverfrontAT4MaxRange);
}

void ARiverfrontController::IssueAT4Fire(FVector2D TargetGround, ARiverfrontUnit* TargetUnit, TOptional<double> HouseZ)
{
    bAT4OrderMode = false;
    ARiverfrontUnit* Inf = FindSelectedInfantry();
    if (!Inf)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    FString Reason;
    const ARiverfrontUnit* Contact = TargetUnit;
    if (TargetUnit && !PersonallySpots(*Inf, *TargetUnit))
    {
        Notice = TEXT("AT4 requires a direct sighting");
        return;
    }
    if (!Inf->OrderFireAT4(TargetGround, TargetUnit, Now, Reason, HouseZ))
    {
        Notice = Reason.IsEmpty() ? TEXT("Unable to deploy AT4") : Reason;
        return;
    }
    if (TargetUnit && TargetUnit->IsAlive())
    {
        Notice = FString::Printf(TEXT("%s deploying M136 AT4 on %s — CLEAR BACKBLAST!"),
            *Inf->GetCallsign(), *TargetUnit->GetCallsign());
    }
    else
    {
        const double Dist = FVector2D::Distance(Inf->GetGroundPosition(), TargetGround);
        Notice = FString::Printf(TEXT("%s deploying M136 AT4 (%.0fm direct HEAT) — CLEAR BACKBLAST!"),
            *Inf->GetCallsign(), Dist);
    }
}

void ARiverfrontController::OrderSelectedBuddyAid()
{
    ARiverfrontUnit* Inf = FindSelectedInfantry();
    if (bOperational || !Inf)
    {
        return;
    }
    bBoundOrderMode = false;
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    if (Inf->OrderBuddyAid())
    {
        Notice = FString::Printf(TEXT("%s rendering Buddy Aid — squad holding position"), *Inf->GetCallsign());
    }
    else
    {
        Notice = TEXT("No wounded soldiers requiring aid");
    }
}

void ARiverfrontController::OrderSelectedDigFoxhole()
{
    PruneInvalidSelections();
    if (bOperational || SelectedUnits.IsEmpty())
    {
        return;
    }
    bBoundOrderMode = false;
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    bSuppressOrderMode = false;
    bAT4OrderMode = false;
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    int32 Dug = 0;
    ARiverfrontUnit* FirstDug = nullptr;
    for (ARiverfrontUnit* Unit : SelectedUnits)
    {
        if (Unit && Unit->IsAlive() && Unit->IsInfantry() && Unit->OrderDigFoxhole(Now))
        {
            if (!FirstDug) FirstDug = Unit;
            ++Dug;
        }
    }
    if (Dug == 1 && FirstDug)
    {
        Notice = FString::Printf(TEXT("%s digging foxhole (4.5s — holding fire)"), *FirstDug->GetCallsign());
    }
    else if (Dug > 1)
    {
        Notice = FString::Printf(TEXT("%d squads digging foxholes (4.5s — holding fire)"), Dug);
    }
    else
    {
        Notice = TEXT("Cannot dig foxhole here");
    }
}

bool ARiverfrontController::RefusesAdvance(ARiverfrontUnit& Squad, FVector2D Goal, FString& Refusals)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (!Squad.IsInfantry() || !Squad.IsSuppressed(Now)) return false;
    const float Threshold = 0.60f + (Squad.IsChangingCommand(Now) ? 0.1f : 0.0f)
        - (Squad.HasNearbySupport() ? 0.1f : 0.0f);
    const bool bCanRefuse = Squad.IsPinned(Now) && Squad.GetMorale() < Threshold;

    const FVector2D Origin = Squad.GetGroundPosition();
    const FRiverfrontIntelContact* Threat = nullptr;
    double Nearest = TNumericLimits<double>::Max();
    for (const auto& Item : EnemyIntel)
    {
        if (!Item.Value.IsFresh(Now)) continue;
        const double Dist = FVector2D::DistSquared(Origin, Item.Value.LastKnownPos);
        if (Dist < Nearest)
        {
            Threat = &Item.Value;
            Nearest = Dist;
        }
    }
    if (!Threat) return false;
    if (FVector2D::DistSquared(Goal, Threat->LastKnownPos) >= Nearest)
    {
        Squad.SetCoverThreatHint(Threat->LastKnownPos - Origin);
        return false;
    }
    if (!bCanRefuse || !Environment->HasClearShot(Goal, Threat->LastKnownPos)
        || Environment->IsInDirectionalCover(Goal, Threat->LastKnownPos)
        || Environment->IsLineBlockedBySmoke(Goal, Threat->LastKnownPos)) return false;

    if (!Refusals.IsEmpty()) Refusals += TEXT(", ");
    Refusals += Squad.GetCallsign();
    if (Now >= NextVoiceLineAt)
    {
        PlayTacticalRadio2D(LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverfront/Audio/SW_SquadRefusal.SW_SquadRefusal")));
        NextVoiceLineAt = Now + 4;
    }
    Notice = Refusals + TEXT(" / Pinned down. Need covering fire!");
    return true;
}

void ARiverfrontController::IssueAttackMoveOrWaypoint(FVector2D Destination, bool bQueue)
{
    PruneInvalidSelections();
    FString Refusals;
    int32 Accepted = 0;
    for (ARiverfrontUnit* Unit : SelectedUnits)
    {
        if (!Unit || !Unit->IsAlive() || RefusesAdvance(*Unit, Destination, Refusals)) continue;
        if (bQueue ? Unit->QueueMove(Destination) : Unit->OrderAttackMove(Destination)) ++Accepted;
    }
    if (Refusals.IsEmpty())
        Notice = !Accepted ? TEXT("No route to that location") : bQueue ? TEXT("Waypoint queued") : TEXT("Attack-move ordered");
}

void ARiverfrontController::IssueMove(FVector2D Destination, bool bDirect)
{
    PruneInvalidSelections();
    if (SelectedUnits.IsEmpty())
    {
        return;
    }
    FString Refusals;
    auto Move = [bDirect](ARiverfrontUnit& Squad, FVector2D Goal)
    {
        return bDirect ? Squad.OrderMove(Goal) : Squad.OrderPlayerMove(Goal);
    };
    if (SelectedUnits.Num() == 1)
    {
        ARiverfrontUnit* Only = SelectedUnits[0];
        if (Only && RefusesAdvance(*Only, Destination, Refusals)) return;
        if (Only && Only->IsMortar() && !Only->IsMortarPacked())
        {
            Notice = Only->GetMortarDeployState() == EMortarDeployState::Undeploying
                ? FString::Printf(TEXT("%s undeploying for transport (%.0fs left) — wait until packed to move"),
                    *Only->GetCallsign(), Only->GetMortarTransitionRemainingSec())
                : FString::Printf(TEXT("%s is deployed — click [U] Undeploy (20s) before moving"), *Only->GetCallsign());
            return;
        }
        if (!Only || !Move(*Only, Destination))
        {
            Notice = TEXT("No route to that location");
            return;
        }
        if (Only->IsMortar())
        {
            CancelMortarMission();
        }
        Notice.Reset();
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MOVE_ACCEPTED unit=%s x=%.1f y=%.1f"), *Only->GetCallsign(), Destination.X, Destination.Y);
        return;
    }

    // When an active Task Force is selected and local AI Brain is online, hand combined-arms planning to Qwen3-4B!
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    if (Environment && IsVoiceDaemonConnected(Now))
    {
        if (const FRiverfrontTaskForce* TF = FindActiveTaskForceForSelection())
        {
            const FString GridLbl = RiverfrontGrid::WorldToGrid4(Destination, Environment->GetPlayableBounds());
            SendTaskForceCommandEvent(Now, *TF, TEXT("move"), GridLbl);
            Notice = FString::Printf(TEXT("TASK FORCE %s // Commander planning route & maneuver to AB %s..."),
                *TF->Callsign, *GridLbl);
            return;
        }
    }

    FVector2D AvgCenter = FVector2D::ZeroVector;
    bool bHasVehicle = false;
    for (const ARiverfrontUnit* U : SelectedUnits)
    {
        if (U)
        {
            AvgCenter += U->GetGroundPosition();
            bHasVehicle |= U->IsVehicle();
        }
    }
    AvgCenter /= double(SelectedUnits.Num());
    const FVector2D Fwd = (Destination - AvgCenter).GetSafeNormal();
    const FVector2D Right = Fwd.IsNearlyZero() ? FVector2D(0.0, 1.0) : FVector2D(-Fwd.Y, Fwd.X);
    const double Spacing = bHasVehicle ? 14.0 : 10.5;

    int32 Accepted = 0;
    ARiverfrontUnit* WaitingSquad = nullptr;
    for (int32 i = 0; i < SelectedUnits.Num(); ++i)
    {
        ARiverfrontUnit* Unit = SelectedUnits[i];
        if (!Unit || !Unit->IsAlive())
        {
            continue;
        }
        if (Unit->IsMortar() && !Unit->IsMortarPacked())
        {
            continue; // Don't fail multi-unit move because an attached mortar pit is still deployed
        }
        const double Offset = (double(i) - 0.5 * double(SelectedUnits.Num() - 1)) * Spacing;
        FVector2D Dest = Destination + Right * Offset;
        if (Environment && !Environment->CanMoveTo(Dest, Unit->IsVehicle() ? 1.2f : 0.35f))
        {
            Dest = Destination;
        }
        if (!RefusesAdvance(*Unit, Dest, Refusals) && Move(*Unit, Dest))
        {
            if (Unit->IsBounding())
            {
                if (WaitingSquad)
                {
                    WaitingSquad->PairBoundWith(*Unit);
                    WaitingSquad = nullptr;
                }
                else WaitingSquad = Unit;
            }
            if (Unit->IsMortar())
            {
                CancelMortarMission();
            }
            ++Accepted;
        }
    }
    if (!Refusals.IsEmpty()) return;
    if (Accepted == 0)
    {
        Notice = TEXT("No route to that location");
        return;
    }
    Notice.Reset();
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MOVE_ACCEPTED count=%d x=%.1f y=%.1f"), Accepted, Destination.X, Destination.Y);
}

void ARiverfrontController::TriggerCameraShake(const FVector& WorldPosCm, float Strength)
{
    if (Strength <= 0.0f)
    {
        return;
    }
    const double DistM = FVector::Distance(CameraTarget, WorldPosCm) / Metre;
    const double Atten = FMath::Clamp(1.0 / (1.0 + FMath::Square(DistM / 38.0)), 0.14, 1.0);
    const double Impulse = static_cast<double>(Strength) * Atten;
    CameraShakeEnergy = FMath::Clamp(FMath::Max(CameraShakeEnergy, Impulse) + Impulse * 0.25, 0.0, 1.85);
}

void ARiverfrontController::NotifyMajorExplosion(const FVector& WorldPosCm, float CraterRadiusM, float ShakeStrength, bool bPlayVehicleCookoff)
{
    if (Environment && CraterRadiusM > 0.1f)
    {
        Environment->AddBlastCrater(FVector2D(WorldPosCm.X / Metre, WorldPosCm.Y / Metre), CraterRadiusM);
    }
    TriggerCameraShake(WorldPosCm, ShakeStrength);
    if (bPlayVehicleCookoff)
    {
        if (!VehicleCookoffSounds.IsEmpty())
        {
            PlaySpatialTake(VehicleCookoffSounds, LastVehicleCookoffSound, WorldPosCm, 1.25f, WeaponAttenuation);
        }
        else if (!AT4ImpactSounds.IsEmpty())
        {
            PlaySpatialTake(AT4ImpactSounds, LastAT4ImpactSound, WorldPosCm, 1.20f, WeaponAttenuation);
        }
    }
}

void ARiverfrontController::UpdateCamera(float DeltaSeconds, bool bSnap)
{
    FRotator Angle = bLowAngle ? FRotator(-14.0, -59.0, 0) : FRotator(-57.0, -70.0, 0);
    const bool bTurretDetail = bCaptureHumvee && (CaptureStage == 5 || CaptureStage == 6);
    if (bCaptureInfantryArt)
    {
        Angle = IsSandboxMode() && !FParse::Param(FCommandLine::Get(), TEXT("RiverfrontOpforArt"))
            ? FRotator(-19.0, 176.0, 0) : FRotator(-14.0, -127.0, 0);
        if (FParse::Param(FCommandLine::Get(), TEXT("RiverfrontOpforArt")) &&
            ReviewSoldier == UE_ARRAY_COUNT(RiverfrontOpforRoster) - 1)
        {
            Angle = FRotator(-15.0, 27.0, 0);
        }
    }
    else if (bTurretDetail)
    {
        Angle = FRotator(-17.0, 119.0, 0);
    }
    else if (bCaptureHumvee && CaptureStage < 5)
    {
        Angle = CaptureTime >= 1.90 ? FRotator(-13.0, -143.0, 0) : FRotator(-27.0, 151.0, 0);
    }
    else
    {
        Angle.Yaw = FRotator::NormalizeAxis(Angle.Yaw + CameraYawOffset);
    }
    const bool bHandReview = bCaptureInfantryArt && FParse::Param(FCommandLine::Get(), TEXT("RiverfrontHandReview"));
    const double Distance = bHandReview ? 176.0 : (bLowAngle ? 198.0 : 229.0) * Zoom * Metre;
    const double LowCameraHeight = bHandReview ? 1.07 : bTurretDetail ? 2.58 : 0.88 + 4.5 * Zoom;
    const double AirFocus = bLowAngle && Selected && Selected->IsAircraft() &&
        FVector2D::Distance(Focus, Selected->GetGroundPosition()) < 8.0 ?
        (Selected->IsApache() ? 15.0 : 8.0) : 0.0;
    const double Height = bLowAngle ? Environment->SurfaceZ(Focus) + LowCameraHeight + AirFocus : 2.5;
    const FVector Target = FVector(Focus.X, Focus.Y, Height) * Metre;
    CameraTarget = bSnap ? Target : FMath::VInterpTo(CameraTarget, Target, DeltaSeconds, 3.8f);
    CameraDistance = bSnap ? Distance : FMath::FInterpTo(CameraDistance, Distance, DeltaSeconds, 3.8f);
    FRotator Rotation = bSnap ? Angle : FMath::RInterpTo(TacticalCamera->GetActorRotation(), Angle, DeltaSeconds, 4.7f);
    FVector CamLoc = CameraTarget - Rotation.Vector() * CameraDistance;

    // Subtle damped explosion impact micro-shake (tactile visceral punch without obscuring aim!)
    if (!bSnap && CameraShakeEnergy > 0.002)
    {
        const double Dt = FMath::Min(static_cast<double>(DeltaSeconds), 0.05);
        CameraShakePhase += Dt * 44.0;
        CameraShakeEnergy *= FMath::Exp(-Dt * 6.8);
        const double Amp = CameraShakeEnergy * FMath::Clamp(Zoom * 1.4, 0.22, 1.25);
        const FRotationMatrix RotMat(Rotation);
        const FVector CamRight = RotMat.GetUnitAxis(EAxis::Y);
        const FVector CamUp = RotMat.GetUnitAxis(EAxis::Z);
        const double SwayX = FMath::Sin(CameraShakePhase * 1.13) * 18.0 * Amp;
        const double SwayZ = (FMath::Cos(CameraShakePhase * 1.47) + 0.45 * FMath::Sin(CameraShakePhase * 2.3)) * 22.0 * Amp;
        CamLoc += CamRight * SwayX + CamUp * SwayZ;
        Rotation.Pitch += FMath::Cos(CameraShakePhase * 1.37) * 0.42 * CameraShakeEnergy;
        Rotation.Roll += FMath::Sin(CameraShakePhase * 1.71) * 0.36 * CameraShakeEnergy;
    }
    if (Selected && Environment && Environment->IsVisibilityQA() && FParse::Param(FCommandLine::Get(), TEXT("ReloadReview")))
    {
        const double Now = GetWorld()->GetTimeSeconds();
        const FVector2D Pos = Selected->GetSoldierWorldPos2D(0);
        const FVector Aim(Pos.X * 100 + 78, Pos.Y * 100 + 16, Environment->SurfaceZ(Pos) * 100 + 35);
        CamLoc = Aim + FVector(85, -166, 104);
        Rotation = (Aim - CamLoc).Rotation();
        for (double At : {7.6, 8.65, 9.25, 9.85, 11.3})
        {
            if (Now >= At && Now - DeltaSeconds < At)
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir() / FString::Printf(TEXT("ReferenceArchive/Riverfront/US-infantry/Reload%.0f.png"), At * 100), false, false);
        }
    }
    if (Environment && Environment->IsVisibilityQA() && FParse::Param(FCommandLine::Get(), TEXT("HouseReview")))
    {
        const double Now = GetWorld()->GetTimeSeconds();
        const bool RoofView = (Now >= 3 && Now < 6) || (Now >= 14.5 && Now < 15.6);
        const FVector Aim(Focus*100, Environment->SurfaceZ(Focus)*100 + (RoofView ? 680 : Now >= 18 ? 105 : 363));
        CamLoc = Aim + (Now < 3 ? FVector(1650,2050,1050) : RoofView ? (Now > 10 ? FVector(660,-710,1850) : FVector(-1590,-640,1100)) : FVector(-2350,-1800,1240));
        Rotation = (Aim - CamLoc).Rotation();
        if (Now >= 6 && Now < 8)
        {
            const FVector Wall = Aim + FVector(-600,120,82);
            CamLoc = Wall + FVector(-680,-140,104);
            Rotation = (Wall-CamLoc).Rotation();
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("HouseMovie")))
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("HouseMovie/frame%05d.png"), FrameIndex++), false, false);
        }
        else for (double At : {6.8,7.85,9.,10.9,13.5,15.5,16.85,31.})
            if (Now >= At && Now - DeltaSeconds < At)
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir() / FString::Printf(TEXT("ReferenceArchive/Riverfront/Afghan-house/revision-04/House%04d.png"), FMath::RoundToInt(At*100)), false, false);
    }
    TacticalCamera->SetActorLocationAndRotation(CamLoc, Rotation);
}

void ARiverfrontController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    if (GetWorld())
    {
        const double SimNow = GetWorld()->GetTimeSeconds();
        TickVoiceCommands(SimNow);
        if (bTFSimTest)
        {
            TickTFSimTest(SimNow);
        }
    }
    // Sync 3D holographic grid meshes (Major, Minor, Hover spotlight, and visual Dragged Grid Area)
    if (bDraggingSelection && bHoverBoxDragArmed)
    {
        FVector2D CurG;
        if (GetGroundPointAtCursor(CurG)) GridDragCurrentGround = CurG;
    }
    if (Environment)
    {
        const bool bHideGrid = bBoardMenu || bOperational || bHudCollapsed
            || bCaptureCQCShowcase || bCaptureCASQRFProof || bCaptureTerrainProof;
        const bool bShowMajor = !bHideGrid && (GridOverlayMode == ERiverfrontGridOverlayMode::MajorOnly
            || GridOverlayMode == ERiverfrontGridOverlayMode::MajorAndMinor);
        const bool bShowMinor = !bHideGrid && GridOverlayMode == ERiverfrontGridOverlayMode::MajorAndMinor;
        Environment->SetHoloGridOverlayVisibility(bShowMajor, bShowMinor);

        FBox2D ActiveBox;
        bool bBoxDragging = false;
        const bool bShowBox = !bHideGrid && GetActiveHoverGridBox(ActiveBox, bBoxDragging);
        Environment->UpdateHoloGridAreaBox(bShowBox, ActiveBox, false);

        FVector2D CursorGround = FVector2D::ZeroVector;
        const bool bHoverActive = !bHideGrid
            && GridOverlayMode == ERiverfrontGridOverlayMode::HoverOnly
            && !bBoxDragging
            && GetGroundPointAtCursor(CursorGround);
        Environment->UpdateHoloGridHover(bHoverActive, CursorGround);
    }
    if (bBoardMenu || !TacticalCamera)
    {
        return;
    }
#if !UE_BUILD_SHIPPING
    static const bool bVisibilityProof = FParse::Param(FCommandLine::Get(), TEXT("VisibilityProof"));
    if (bVisibilityProof && GetWorld()->GetTimeSeconds() >= 6 && LastObservationAt < 6)
    {
        const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("ReferenceArchive/Riverfront/VisibilityQA"));
        IFileManager::Get().MakeDirectory(*Folder, true);
        FScreenshotRequest::RequestScreenshot(Folder / (GetWorld()->GetMapName() + TEXT(".png")), true, false);
    }
#endif
    if (Shipment.Advance(bTacticalPaused ? 0.0 : DeltaSeconds))
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SHIPMENT_DELIVERED recipient=ALPHA ammo=%d"), Shipment.AvailableAmmo);
    }
    if (!bOperational)
    {
        // Positive camera yaw turns the world counterclockwise on screen.
        const int32 Orbit = int32(IsInputKeyDown(EKeys::Q)) - int32(IsInputKeyDown(EKeys::E));
        constexpr double OrbitDegreesPerSecond = 75.0;
        CameraYawOffset = FRotator::NormalizeAxis(CameraYawOffset + Orbit * OrbitDegreesPerSecond * DeltaSeconds);
        const double Longitudinal = int32(IsInputKeyDown(EKeys::W) || IsInputKeyDown(EKeys::Up))
            - int32(IsInputKeyDown(EKeys::S) || IsInputKeyDown(EKeys::Down));
        const double Lateral = int32(IsInputKeyDown(EKeys::D) || IsInputKeyDown(EKeys::Right))
            - int32(IsInputKeyDown(EKeys::A) || IsInputKeyDown(EKeys::Left));
        const FVector Heading = FRotator(0, TacticalCamera->GetActorRotation().Yaw, 0).Vector();
        const FVector2D Forward(Heading.X, Heading.Y);
        const FVector2D Right(-Heading.Y, Heading.X);
        Focus += (Forward * Longitudinal + Right * Lateral).GetClampedToMaxSize(1.0) * (DeltaSeconds * 43.0 * Zoom);
        const FBox2D PanBounds = Environment ? Environment->GetPlayableBounds().ExpandBy(28.0) : FBox2D(FVector2D(-154.0, -132.0), FVector2D(138.0, 105.0));
        Focus.X = FMath::Clamp(Focus.X, PanBounds.Min.X, PanBounds.Max.X);
        Focus.Y = FMath::Clamp(Focus.Y, PanBounds.Min.Y, PanBounds.Max.Y);
    }
    if (!bTacticalPaused)
    {
        const double Now = GetWorld()->GetTimeSeconds();
        UpdateFogOfWar(Now);
        UpdateTaskForceCohesionSpeeds(Now);
        if (Now >= NextVoiceLineAt && Now >= MortarRadioUntil && Now >= ApacheRadioUntil)
        {
            for (const ARiverfrontUnit* Squad : Units)
            {
                if (Squad && Squad->IsAlive() && Squad->IsInfantry() && !Squad->IsOpforInfantry()
                    && Squad->IsSuppressed(Now) && Squad->GetSuppressionStartedAt() > LastDetectionCallAt
                    && Now - Squad->GetSuppressionStartedAt() < 3)
                {
                    LastDetectionCallAt = Now;
                    PlayTacticalRadio2D(LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverfront/Audio/SW_SquadDetected.SW_SquadDetected")));
                    NextVoiceLineAt = Now + 3;
                    break;
                }
            }
        }
    }
    TickCombat();
    RunCapture(DeltaSeconds);
    if (!(bCaptureCASQRFProof && bCASChaseCamInit && CASMission.Apache.IsValid() && CASMission.Apache->IsAlive())
        && !bCaptureTerrainProof && !bCaptureTacticalShowcase)
    {
        UpdateCamera(DeltaSeconds);
    }
    UpdateAtmosphericDistanceCulling(GetWorld()->GetTimeSeconds());

    if (bDraggingSelection)
    {
        if (!IsInputKeyDown(EKeys::LeftMouseButton))
        {
            EndSelectionDrag();
        }
        else
        {
            FVector2D Mouse;
            if (GetMousePosition(Mouse.X, Mouse.Y))
            {
                DragCurrentScreen = Mouse;
                if (FVector2D::Distance(DragStartScreen, DragCurrentScreen) >= 8.0)
                {
                    bDragBoxActive = true;
                }
            }
        }
    }

    FVector2D HoverCenter, HoverAlong, HoverNormal;
    double HoverLen = 0.0;
    bool bHoverBuilding = false;
    CurrentMouseCursor = GetHoverCoverInfo(HoverCenter, HoverAlong, HoverNormal, HoverLen, bHoverBuilding)
        ? EMouseCursor::None
        : EMouseCursor::Default;
}

void ARiverfrontController::UpdateAtmosphericDistanceCulling(double Now)
{
    LastDistanceCullStats = FRiverfrontDistanceCullStats();
    if (!Environment || !TacticalCamera)
    {
        return;
    }

    const FRiverfrontAtmosphericFogConfig& FogCfg = Environment->GetAtmosphericFogConfig();
    LastDistanceCullStats.bEnabled = FogCfg.bEnabled;
    LastDistanceCullStats.FalloffModel = FogCfg.FalloffModel;
    LastDistanceCullStats.FogStartMetres = FogCfg.FogStartMetres;
    LastDistanceCullStats.FogEndMetres = FogCfg.FogEndMetres;
    LastDistanceCullStats.FarClipMetres = FogCfg.GetFarClipCm() / 100.0f;
    LastDistanceCullStats.HismBatchesSynced = Environment->GetLastSyncedHismBatchCount();

    const FVector CamPos = TacticalCamera->GetActorLocation();
    const ARiverfrontUnit* ChaseBird = (bCaptureCASQRFProof && CASMission.Apache.IsValid()) ? CASMission.Apache.Get() : nullptr;

    for (ARiverfrontUnit* Unit : Units)
    {
        if (!Unit || Unit->IsEmbarked())
        {
            continue;
        }
        LastDistanceCullStats.TotalUnits++;
        const float DistCm = static_cast<float>(FVector::Distance(CamPos, Unit->CombatAimPoint()));
        const bool bForceVisible = (Unit == ChaseBird);
        Unit->ApplyDistanceCullingAndLOD(DistCm, FogCfg, Now, bForceVisible);
        if (Unit->IsAlive() && Unit->GetSide() == ERiverfrontSide::Opfor && !Unit->IsDistanceCulled())
        {
            Unit->SetActorHiddenInGame(!IsUnitSpottedForPlayer(*Unit));
        }
        if (Unit->IsDistanceCulled())
        {
            LastDistanceCullStats.DistanceCulledUnits++;
        }
        else
        {
            LastDistanceCullStats.VisibleUnits++;
            if (Unit->AreFogShadowsDisabled())
            {
                LastDistanceCullStats.ShadowsDisabledUnits++;
            }
            if (Unit->GetFogAnimLod() == 1)
            {
                LastDistanceCullStats.AnimLod1Units++;
            }
            else if (Unit->GetFogAnimLod() == 2)
            {
                LastDistanceCullStats.AnimLod2Units++;
            }
        }
    }
}

void ARiverfrontController::ToggleFogOfWar()
{
    bFogOfWarEnabled = !bFogOfWarEnabled;
    if (!bFogOfWarEnabled)
    {
        for (ARiverfrontUnit* Unit : Units)
        {
            if (Unit && Unit->GetSide() == ERiverfrontSide::Opfor)
            {
                Unit->SetActorHiddenInGame(false);
            }
        }
    }
    Notice = bFogOfWarEnabled ? TEXT("Fog of War ENABLED") : TEXT("Fog of War DISABLED");
}

bool ARiverfrontController::IsUnitSpottedForPlayer(const ARiverfrontUnit& Unit) const
{
    if (!bFogOfWarEnabled || Unit.GetSide() == ERiverfrontSide::Allied)
    {
        return true;
    }
    if (const FRiverfrontIntelContact* Contact = EnemyIntel.Find(&Unit))
    {
        return Contact->State == ERiverfrontContact::Spotted;
    }
    return false;
}

void ARiverfrontController::HandleSpaceBar()
{
    if (IsSandboxMode() && (bSandboxPlacingWall || bSandboxPlacingConcealment))
    {
        RotateSandboxPropOrientation();
        return;
    }
    if (bBoardMenu || bOperational || !CaptureDirectory.IsEmpty())
    {
        return;
    }
    bTacticalPaused = !bTacticalPaused;
    Notice = bTacticalPaused ? TEXT("Tactical Pause ON (Space to resume)") : TEXT("Resumed");
}

void ARiverfrontController::HandleNumberKey(int32 Slot)
{
    if (Slot < 1 || Slot > 9)
    {
        return;
    }
    const int32 Idx = Slot - 1;
    const bool bCtrl = IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl);
    if (bCtrl)
    {
        PruneInvalidSelections();
        TArray<ARiverfrontUnit*> AliveSel;
        for (ARiverfrontUnit* U : SelectedUnits)
        {
            if (U && U->IsAlive() && !U->IsEmbarked() && U->GetSide() == ERiverfrontSide::Allied && !U->IsAIControlledAsset())
            {
                AliveSel.AddUnique(U);
            }
        }
        if (AliveSel.IsEmpty())
        {
            if (DisbandTaskForceSlot(Slot))
            {
                Notice = FString::Printf(TEXT("Task Force slot [%d] disbanded"), Slot);
            }
            return;
        }
        if (FRiverfrontTaskForce* TF = AssignTaskForceSlot(Slot, AliveSel))
        {
            Notice = FString::Printf(TEXT("TASK FORCE %s [%d] formed (%d units) — Commander active, say \"%s...\" on radio!"),
                *TF->Callsign, Slot, AliveSel.Num(), *TF->Callsign);
        }
        else if (Notice.IsEmpty())
        {
            Notice = TEXT("Task Force requires a Task Force Commander (HQ) unit in the selection!");
        }
        return;
    }

    // Recall non-empty Task Force / Control Group (double-tap centers camera)
    const TArray<ARiverfrontUnit*> AliveGroup = GetTaskForceAliveMembers(TaskForces[Idx]);
    if (!AliveGroup.IsEmpty())
    {
        const double RealNow = FPlatformTime::Seconds();
        const bool bDoubleTap = (LastRecalledControlGroup == Slot && (RealNow - LastControlGroupRecallAt) <= 0.40);
        LastRecalledControlGroup = Slot;
        LastControlGroupRecallAt = RealNow;
        SetMultiSelection(AliveGroup);
        if (bDoubleTap)
        {
            FVector2D Avg = FVector2D::ZeroVector;
            for (const ARiverfrontUnit* U : AliveGroup) Avg += U->GetGroundPosition();
            Focus = Avg / double(AliveGroup.Num());
        }
        const FString& Name = TaskForces[Idx].Callsign.IsEmpty() ? RiverfrontGrid::DefaultTaskForceCallsign(Slot) : TaskForces[Idx].Callsign;
        Notice = FString::Printf(TEXT("TASK FORCE %s [%d] selected (%d units)"),
            *Name, Slot, AliveGroup.Num());
        return;
    }

    // Backward-compatible fallbacks when control group slot is empty
    if (Slot == 1) HighAngle();
    else if (Slot == 2) LowAngle();
}

void ARiverfrontController::ToggleAttackMoveOrderMode()
{
    if (bBoardMenu || bOperational || bEncounterEnded || !Selected)
    {
        bAttackMoveOrderMode = false;
        return;
    }
    bAttackMoveOrderMode = !bAttackMoveOrderMode;
    Notice = bAttackMoveOrderMode ? TEXT("Attack-Move: click target ground or minimap (Esc cancels)") : TEXT("");
}

bool ARiverfrontController::IsMinimapHovered() const
{
    if (bBoardMenu || bOperational || bHudCollapsed)
    {
        return false;
    }
    int32 Width = 0, Height = 0;
    GetViewportSize(Width, Height);
    FVector2D Mouse;
    return Width > 880 && Height > 360 && GetMousePosition(Mouse.X, Mouse.Y)
        && MinimapBounds(Width, Height).IsInsideOrOn(Mouse);
}

bool ARiverfrontController::TryGetMinimapWorldPoint(FVector2D& OutWorld) const
{
    if (!Environment || bBoardMenu || bOperational || bHudCollapsed)
    {
        return false;
    }
    int32 Width = 0, Height = 0;
    GetViewportSize(Width, Height);
    FVector2D Mouse;
    if (Width <= 880 || Height <= 360 || !GetMousePosition(Mouse.X, Mouse.Y))
    {
        return false;
    }
    const FBox2D MapRect = MinimapBounds(Width, Height);
    if (!MapRect.IsInsideOrOn(Mouse))
    {
        return false;
    }
    OutWorld = MinimapScreenToWorld(Mouse, Environment->GetPlayableBounds(), MapRect);
    return true;
}

