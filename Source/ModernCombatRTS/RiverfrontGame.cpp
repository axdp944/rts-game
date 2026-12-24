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
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontGrenadeImpact.h"
#include "RiverfrontUnit.h"
#include "UnrealClient.h"

namespace
{
constexpr double Metre = 100.0;
const FLinearColor Pale(0.86f, 0.92f, 0.90f, 1.0f);
const FLinearColor Muted(0.59f, 0.71f, 0.72f, 1.0f);
const FLinearColor Cyan(0.18f, 0.90f, 0.84f, 1.0f);
const FLinearColor Slate(0.025f, 0.042f, 0.045f, 0.88f);
const FLinearColor Warm(0.98f, 0.76f, 0.41f, 1.0f);

FBox2D ExitButtonBounds(double ViewWidth)
{
    return FBox2D(FVector2D(ViewWidth - 105.0, 77.0), FVector2D(ViewWidth - 17.0, 107.0));
}

FBox2D MapSwitchButtonBounds(double ViewWidth)
{
    return FBox2D(FVector2D(ViewWidth - 227.0, 77.0), FVector2D(ViewWidth - 113.0, 107.0));
}

FBox2D HudToggleButtonBounds(double ViewWidth, bool bCollapsed)
{
    if (bCollapsed)
    {
        return FBox2D(FVector2D(ViewWidth - 114.0, 16.0), FVector2D(ViewWidth - 17.0, 44.0));
    }
    return FBox2D(FVector2D(ViewWidth - 349.0, 77.0), FVector2D(ViewWidth - 235.0, 107.0));
}

struct FRiverfrontBoardOption
{
    const TCHAR* Title;
    const TCHAR* Tag;
    const TCHAR* Description;
    const TCHAR* LevelPath;
};

constexpr FRiverfrontBoardOption BoardMenuOptions[] = {
    {
        TEXT("RIVERFRONT"),
        TEXT("ASSAULT"),
        TEXT("Combined-arms river crossing — infantry squads, armor, mortar section, and air support."),
        TEXT("/Game/Maps/Riverfront")
    },
    {
        TEXT("AFGHAN VALLEY"),
        TEXT("VILLAGE"),
        TEXT("Mud-brick compound & valley road — close-quarters cover, technicals, and flanking lanes."),
        TEXT("/Game/Maps/AfghanVillage")
    },
    {
        TEXT("SANDBOX"),
        TEXT("PROVING GROUND"),
        TEXT("Open tactical grid — spawn any unit, place cover or concealment, and toggle AI."),
        TEXT("/Game/Maps/Sandbox")
    },
    {
        TEXT("NATURAL VALLEY"),
        TEXT("UE5 TERRAIN"),
        TEXT("1 km eroded mountain valley — Nanite landscape, SLW river, biome swap, craters & unit spawner."),
        TEXT("/Game/Maps/NaturalValley")
    },
};

FBox2D BoardMenuCardBounds(double ViewWidth, double ViewHeight, int32 Index)
{
    const double CardW = FMath::Clamp(ViewWidth * 0.52, 420.0, 620.0);
    constexpr double CardH = 84.0;
    constexpr double Gap = 16.0;
    const double TotalH = UE_ARRAY_COUNT(BoardMenuOptions) * CardH + (UE_ARRAY_COUNT(BoardMenuOptions) - 1) * Gap;
    const double StartY = FMath::Max(160.0, (ViewHeight - TotalH) * 0.5 - 10.0);
    const double X = (ViewWidth - CardW) * 0.5;
    const double Y = StartY + Index * (CardH + Gap);
    return FBox2D(FVector2D(X, Y), FVector2D(X + CardW, Y + CardH));
}

FBox2D BoardMenuExitBounds(double ViewWidth, double ViewHeight)
{
    const FBox2D LastCard = BoardMenuCardBounds(ViewWidth, ViewHeight, UE_ARRAY_COUNT(BoardMenuOptions) - 1);
    constexpr double ExitW = 160.0;
    constexpr double ExitH = 38.0;
    const double X = (ViewWidth - ExitW) * 0.5;
    const double Y = LastCard.Max.Y + 26.0;
    return FBox2D(FVector2D(X, Y), FVector2D(X + ExitW, Y + ExitH));
}

FBox2D MortarModeBounds(double ViewHeight, int32 Index)
{
    const double X = 29.0 + 88.0 * Index;
    return FBox2D(FVector2D(X, ViewHeight - 104.0), FVector2D(X + 82.0, ViewHeight - 82.0));
}

FBox2D BoundButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(214.0, ViewHeight - 45.0), FVector2D(314.0, ViewHeight - 24.0));
}

FBox2D FragButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(214.0, ViewHeight - 69.0), FVector2D(314.0, ViewHeight - 48.0));
}

FBox2D SmokeButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(214.0, ViewHeight - 93.0), FVector2D(314.0, ViewHeight - 72.0));
}

FBox2D SuppressButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(214.0, ViewHeight - 117.0), FVector2D(314.0, ViewHeight - 96.0));
}

FBox2D AidButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(214.0, ViewHeight - 141.0), FVector2D(314.0, ViewHeight - 120.0));
}

FBox2D AT4ButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(320.0, ViewHeight - 45.0), FVector2D(416.0, ViewHeight - 24.0));
}

FBox2D FoxholeButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(320.0, ViewHeight - 70.0), FVector2D(416.0, ViewHeight - 49.0));
}

FBox2D PostureSectionBounds(double ViewHeight, double PanelOffset)
{
    const double Y = ViewHeight - 135.0 - PanelOffset;
    return FBox2D(FVector2D(17.0, Y), FVector2D(212.0, Y + 40.0));
}

FBox2D PostureButtonBounds(double ViewHeight, double PanelOffset, int32 Index)
{
    const double X = 22.0 + Index * 94.0;
    const double Y = ViewHeight - 135.0 - PanelOffset + 15.0;
    return FBox2D(FVector2D(X, Y), FVector2D(X + 90.0, Y + 21.0));
}

FBox2D ActionSectionBounds(double ViewHeight, double PanelOffset)
{
    const double Y = ViewHeight - 135.0 - PanelOffset;
    return FBox2D(FVector2D(218.0, Y), FVector2D(416.0, Y + 40.0));
}

FBox2D FireAndManeuverButtonBounds(double ViewHeight, double PanelOffset)
{
    const double Y = ViewHeight - 135.0 - PanelOffset + 15.0;
    return FBox2D(FVector2D(223.0, Y), FVector2D(411.0, Y + 21.0));
}

FBox2D CommanderSupportButtonBounds(double ViewWidth, int32 Index, double TopY = 36.0)
{
    constexpr double StripW = 640.0;
    constexpr double Pad = 10.0;
    constexpr double Gap = 6.0;
    const double StripX = (ViewWidth - StripW) * 0.5;
    const double BtnW = (StripW - Pad * 2.0 - Gap * 3.0) / 4.0;
    const double X0 = StripX + Pad + Index * (BtnW + Gap);
    return FBox2D(FVector2D(X0, TopY), FVector2D(X0 + BtnW, TopY + 23.0));
}

FString FormatTime(double Seconds)
{
    const int32 Rounded = FMath::CeilToInt(FMath::Max(0.0, Seconds));
    return FString::Printf(TEXT("%02d:%02d"), Rounded / 60, Rounded % 60);
}
}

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
    const bool bNaturalValley = MapName.Contains(TEXT("NaturalValley")) || FParse::Param(FCommandLine::Get(), TEXT("RiverfrontNaturalValley"));
    const bool bSandbox = !bNaturalValley && (MapName.Contains(TEXT("Sandbox")) || FParse::Param(FCommandLine::Get(), TEXT("RiverfrontSandbox")));
    const bool bVillage = !bNaturalValley && !bSandbox && (MapName.Contains(TEXT("AfghanVillage")) || FParse::Param(FCommandLine::Get(), TEXT("RiverfrontVillage")));
    FString CaptureDirArg;
    const bool bHasCapture = FParse::Value(FCommandLine::Get(), TEXT("RiverfrontCaptureDir="), CaptureDirArg);
    const bool bBoardMenu = MapName.Contains(TEXT("Bootstrap")) && !bNaturalValley && !bSandbox && !bVillage && !bHasCapture;
    if (bBoardMenu)
    {
        if (ARiverfrontController* Controller = Cast<ARiverfrontController>(GetWorld()->GetFirstPlayerController()))
        {
            Controller->SetUpBoardMenu();
        }
        return;
    }
    double SandboxSize = 80.0;
    FParse::Value(FCommandLine::Get(), TEXT("SandboxSize="), SandboxSize);
    ARiverfrontEnvironment* Environment = GetWorld()->SpawnActor<ARiverfrontEnvironment>();
    const ERiverfrontMapKind MapKind = bNaturalValley
        ? ERiverfrontMapKind::NaturalValley
        : (bSandbox ? ERiverfrontMapKind::Sandbox
        : (bVillage ? ERiverfrontMapKind::AfghanVillage : ERiverfrontMapKind::Riverfront));
    Environment->Build(MapKind, SandboxSize);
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
            {TEXT("ALPHA"), {-86.0, 2.0}, ERiverfrontUnitType::Infantry},
            {TEXT("BRAVO"), {-56.5, -4.5}, ERiverfrontUnitType::Infantry},
            {TEXT("CHARLIE"), {-94.0, -14.0}, ERiverfrontUnitType::Infantry},
            {TEXT("JACKAL 1"), {-108.0, 0.0}, ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied, true},
            {TEXT("ROVER 1"), {-114.0, -8.0}, ERiverfrontUnitType::Armor},
            {TEXT("MORTAR 1"), {-118.0, 14.0}, ERiverfrontUnitType::Mortar},
            {TEXT("CHALK 1"), {-124.0, -24.0}, ERiverfrontUnitType::BlackHawk},
            {TEXT("VIPER 1"), {-126.0, 24.0}, ERiverfrontUnitType::Apache, ERiverfrontSide::Allied, true},
            {TEXT("CINDER"), {40.0, 2.0}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor},
            {TEXT("FLINT"), {48.0, 14.0}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor},
            {TEXT("EMBER"), {34.0, -44.0}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor},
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
            {TEXT("ALPHA"), {-57, -16}, ERiverfrontUnitType::Infantry},
            {TEXT("BRAVO"), {-29, -2}, ERiverfrontUnitType::Infantry},
            {TEXT("CHARLIE"), {-5, -28}, ERiverfrontUnitType::Infantry},
            {TEXT("ROVER 1"), {11, -12}, ERiverfrontUnitType::Armor},
            {TEXT("ROVER 2"), {-80, 0}, ERiverfrontUnitType::Armor},
            {TEXT("CINDER"), {-2, 7.8}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor},
            {TEXT("FLINT"), {24, -34}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor},
            {TEXT("LANCER"), {60, -12}, ERiverfrontUnitType::Armor, ERiverfrontSide::Opfor},
            {TEXT("JACKAL 1"), {-13, -11}, ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied, true},
            {TEXT("MORTAR 1"), {-25, -33}, ERiverfrontUnitType::Mortar},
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
        bCaptureFrames = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontFrames"));
        bCaptureGrenadeFrames = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontGrenadeFrames"));
        bCaptureCombat = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontCombatProof"));
        bCaptureSquad = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontSquadProof"));
        bCaptureInfantryArt = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontInfantryArtProof"));
        bCaptureHumvee = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontHumveeProof"));
        bCaptureBlackHawk = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontBlackHawkProof"));
        bCaptureRPG = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontRPGProof"));
        bCaptureSupportUnits = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontSupportUnitsProof"));
        bCaptureMortar = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontMortarProof"));
        bCaptureMortarRadio = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontMortarRadioProof"));
        bCaptureSandbox = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontSandboxProof"));
        bCaptureBound = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontBoundProof"));
        bCaptureInjury = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontInjuryProof"));
        bCaptureFrag = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontFragProof"));
        bCaptureSmoke = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontSmokeProof"));
        bCaptureCoverShowcase = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontCoverShowcaseProof"));
        bCaptureFluidMove = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontFluidMoveProof"));
        bCaptureGunfire = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontGunfireProof"));
        bCaptureWeaponStance = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontWeaponStanceProof"));
        bCaptureVault = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontVaultProof"));
        bCaptureAT4 = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontAT4Proof"));
        bCaptureTechnical = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontTechnicalProof"));
        bCaptureOrdnance = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontOrdnanceProof"));
        bCaptureVillage = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontVillageProof"));
        bCapturePostureProof = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontPostureProof"));
        bCaptureEdgeCaseProof = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontEdgeCaseProof"));
        bCaptureCoverDemo = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontCoverDemo"));
        bCaptureProgressDemo = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontProgressDemo"));
        bCaptureCQCShowcase = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontCQCShowcase"));
        bCaptureRescueProof = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontRescueProof"));
        bCaptureAccountabilityProof = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontAccountabilityProof"));
        bCaptureCASQRFProof = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontCASQRFProof"));
        bCaptureGrenadeRPGProof = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontGrenadeRPGProof"));
        bCapture40mmTimingProof = FParse::Param(FCommandLine::Get(), TEXT("Riverfront40mmTimingProof"));
        bCaptureTerrainProof = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontTerrainProof"));
        if (FParse::Param(FCommandLine::Get(), TEXT("RiverfrontMultiSelectProof")) && Environment && TacticalCamera)
    {
        static int32 MSStage = 0;
        static double MSStart = -1.0;
        if (MSStage == 0)
        {
            MSStart = CaptureTime;
            bSandboxAIEnabled = false;
            bOppositionAlerted = false;
            TArray<ARiverfrontUnit*> AlliedUnits;
            for (ARiverfrontUnit* U : Units)
            {
                if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && !U->IsAIControlledAsset() && !U->IsEmbarked())
                {
                    AlliedUnits.Add(U);
                }
            }
            if (AlliedUnits.Num() < 2)
            {
                if (ARiverfrontUnit* SqA = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-34.0, 14.0)))
                {
                    AlliedUnits.AddUnique(SqA);
                }
                if (ARiverfrontUnit* SqB = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-22.0, 22.0)))
                {
                    AlliedUnits.AddUnique(SqB);
                }
            }
            CaptureDirectory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Captures/MultiSelect"));
            IFileManager::Get().MakeDirectory(*CaptureDirectory, true);
            MSStage = 1;
            return;
        }
        const double Elapsed = CaptureTime - MSStart;
        if (Elapsed < 4.0)
        {
            return;
        }
        if (MSStage == 1)
        {
            FVector2D MinP(1e9, 1e9), MaxP(-1e9, -1e9);
            int32 FoundPts = 0;
            for (ARiverfrontUnit* U : Units)
            {
                if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && !U->IsAIControlledAsset() && !U->IsEmbarked())
                {
                    FVector2D SP;
                    if (ProjectWorldLocationToScreen(U->MarkerPosition(), SP))
                    {
                        MinP.X = FMath::Min(MinP.X, SP.X - 65.0);
                        MinP.Y = FMath::Min(MinP.Y, SP.Y - 65.0);
                        MaxP.X = FMath::Max(MaxP.X, SP.X + 65.0);
                        MaxP.Y = FMath::Max(MaxP.Y, SP.Y + 65.0);
                        ++FoundPts;
                    }
                }
            }
            if (FoundPts > 0)
            {
                bDraggingSelection = true;
                bDragBoxActive = true;
                DragStartScreen = MinP;
                DragCurrentScreen = MaxP;
            }
            MSStage = 2;
            return;
        }
        if (Elapsed < 4.3)
        {
            return;
        }
        if (MSStage == 2)
        {
            Capture(TEXT("multiselect-box"));
            // Execute the real EndSelectionDrag box-capture path using DragStartScreen/DragCurrentScreen
            TArray<ARiverfrontUnit*> BoxCaptured;
            const FBox2D Box(DragStartScreen, DragCurrentScreen);
            for (ARiverfrontUnit* U : Units)
            {
                if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && !U->IsAIControlledAsset() && !U->IsEmbarked())
                {
                    FVector2D Pt;
                    if (ProjectWorldLocationToScreen(U->MarkerPosition(), Pt) && Box.IsInsideOrOn(Pt))
                    {
                        BoxCaptured.Add(U);
                    }
                }
            }
            bDraggingSelection = false;
            bDragBoxActive = false;
            SetMultiSelection(BoxCaptured);
            IssueMove(FVector2D(-14.0, 16.0));
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MULTI_SELECT_PROOF selected=%d"), SelectedUnits.Num());
            MSStage = 3;
            return;
        }
        if (Elapsed < 6.0)
        {
            return;
        }
        Capture(TEXT("multiselect-hud"));
        FGenericPlatformMisc::RequestExit(false);
        return;
    }
    if (bCaptureTerrainProof)
        {
            bEncounterEnded = true;
            bOppositionAlerted = false;
            bSandboxAIEnabled = false;
        }
        bCaptureFogProof = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontFogProof"));
        Shipment.TotalTravelTime = 6.5;
        Shipment.TimeRemaining = Shipment.TotalTravelTime;
    }
    UpdateCamera(0.0f, true);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_INTERACTIVE units=%d soldiers=%d ammo=%d"), Units.Num(), SoldierCount, Shipment.AvailableAmmo);
}

void ARiverfrontController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::One, IE_Pressed, this, &ARiverfrontController::HighAngle);
    InputComponent->BindKey(EKeys::Two, IE_Pressed, this, &ARiverfrontController::LowAngle);
    InputComponent->BindKey(EKeys::Three, IE_Pressed, this, &ARiverfrontController::MortarGeneral);
    InputComponent->BindKey(EKeys::Four, IE_Pressed, this, &ARiverfrontController::MortarDirect);
    InputComponent->BindKey(EKeys::Five, IE_Pressed, this, &ARiverfrontController::MortarAttached);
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
    InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ARiverfrontController::RotateSandboxPropOrientation);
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
    if (!Selected || !Selected->IsAlive() || !Selected->IsInfantry() || Selected->GetSide() != ERiverfrontSide::Allied)
    {
        return;
    }
    const ERiverfrontAttackPosture Next = (Selected->GetAttackPosture() == ERiverfrontAttackPosture::Defensive)
        ? ERiverfrontAttackPosture::Tactical
        : ERiverfrontAttackPosture::Defensive;
    SetSelectedAttackPosture(Next);
}

void ARiverfrontController::SetSelectedAttackPosture(ERiverfrontAttackPosture Posture)
{
    if (!Selected || !Selected->IsAlive() || !Selected->IsInfantry() || Selected->GetSide() != ERiverfrontSide::Allied)
    {
        return;
    }
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    Selected->SetAttackPosture(Posture, Now);
    Notice = FString::Printf(TEXT("%s posture: %s"), *Selected->GetCallsign(), ARiverfrontUnit::AttackPostureLabel(Posture));
}

void ARiverfrontController::InvokeSelectedFireAndManeuver()
{
    if (!Selected || !Selected->IsAlive() || !Selected->IsInfantry() || Selected->GetSide() != ERiverfrontSide::Allied)
    {
        return;
    }
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    ARiverfrontUnit* Threat = Selected->GetEffectiveEngagementTarget();
    if (!Threat || !Threat->IsAlive() || Threat->IsEmbarked())
    {
        Threat = nullptr;
        double BestDistSq = FMath::Square(48.0);
        const FVector2D MyPos = Selected->GetGroundPosition();
        for (ARiverfrontUnit* Cand : Units)
        {
            if (!Cand || !Cand->IsAlive() || Cand->IsEmbarked() || !Selected->IsOpponent(*Cand) || Cand->IsAircraft())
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
    Selected->OrderFireAndManeuver(Now, Threat, Reason);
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
        if (U && U->IsAlive() && !U->IsEmbarked() && U->GetSide() == ERiverfrontSide::Opfor)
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
        if (!Unit->IsAlive() || Unit->IsEmbarked() || !ProjectWorldLocationToScreen(Unit->MarkerPosition(), Point))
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
    return Width > 105 && Height > 107
        && GetMousePosition(Mouse.X, Mouse.Y) && ExitButtonBounds(Width).IsInsideOrOn(Mouse);
}

bool ARiverfrontController::IsMapSwitchButtonHovered() const
{
    FVector2D Mouse;
    int32 Width = 0;
    int32 Height = 0;
    GetViewportSize(Width, Height);
    return Width > 227 && Height > 107
        && GetMousePosition(Mouse.X, Mouse.Y) && MapSwitchButtonBounds(Width).IsInsideOrOn(Mouse);
}

bool ARiverfrontController::IsHudToggleButtonHovered() const
{
    FVector2D Mouse;
    int32 Width = 0;
    int32 Height = 0;
    GetViewportSize(Width, Height);
    const int32 MinW = bHudCollapsed ? 114 : 349;
    const int32 MinH = bHudCollapsed ? 44 : 107;
    return Width > MinW && Height > MinH
        && GetMousePosition(Mouse.X, Mouse.Y) && HudToggleButtonBounds(Width, bHudCollapsed).IsInsideOrOn(Mouse);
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

bool ARiverfrontController::GetGroundPointAtCursor(FVector2D& OutGround) const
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
        if (!Other || !Other->IsAlive() || Other->IsEmbarked() || !Selected->IsOpponent(*Other))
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
                if (CommanderSupportButtonBounds(Width, b, SupportTopY).IsInsideOrOn(Mouse))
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
    if (Selected && Selected->IsInfantry())
    {
        FVector2D Mouse;
        int32 Width = 0, Height = 0;
        GetViewportSize(Width, Height);
        const double PanelOffset = IsInspectingSquad() ? 114.0 : 96.0;
        const bool bPostureBtn = Selected->GetSide() == ERiverfrontSide::Allied
            && (PostureButtonBounds(Height, PanelOffset, 0).IsInsideOrOn(Mouse)
                || PostureButtonBounds(Height, PanelOffset, 1).IsInsideOrOn(Mouse)
                || FireAndManeuverButtonBounds(Height, PanelOffset).IsInsideOrOn(Mouse)
                || PostureSectionBounds(Height, PanelOffset).IsInsideOrOn(Mouse)
                || ActionSectionBounds(Height, PanelOffset).IsInsideOrOn(Mouse));
        if (GetMousePosition(Mouse.X, Mouse.Y) && (FragButtonBounds(Height).IsInsideOrOn(Mouse)
            || SmokeButtonBounds(Height).IsInsideOrOn(Mouse)
            || SuppressButtonBounds(Height).IsInsideOrOn(Mouse)
            || (Selected->GetSide() == ERiverfrontSide::Allied && AT4ButtonBounds(Height).IsInsideOrOn(Mouse))
            || BoundButtonBounds(Height).IsInsideOrOn(Mouse)
            || (Selected->HasWoundedSoldiers() && AidButtonBounds(Height).IsInsideOrOn(Mouse))
            || FoxholeButtonBounds(Height).IsInsideOrOn(Mouse)
            || bPostureBtn))
        {
            SelectUnit();
            return;
        }
        if (bAT4OrderMode || bSuppressOrderMode || bSmokeOrderMode || bFragOrderMode || bBoundOrderMode)
        {
            SelectUnit();
            return;
        }
    }
    if (Selected && Selected->IsMortar())
    {
        FVector2D Mouse;
        int32 Width = 0, Height = 0;
        GetViewportSize(Width, Height);
        if (GetMousePosition(Mouse.X, Mouse.Y))
        {
            for (int32 Mode = 0; Mode < 3; ++Mode)
            {
                if (MortarModeBounds(Height, Mode).IsInsideOrOn(Mouse))
                {
                    SelectMortarMode(static_cast<ERiverfrontMortarMode>(Mode));
                    return;
                }
            }
        }
    }

    FVector2D Mouse;
    if (GetMousePosition(Mouse.X, Mouse.Y))
    {
        bDraggingSelection = true;
        bDragBoxActive = false;
        DragStartScreen = Mouse;
        DragCurrentScreen = Mouse;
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
                if (CommanderSupportButtonBounds(Width, b, SupportTopY).IsInsideOrOn(Mouse))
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
            }
            else
            {
                Notice = TEXT("Click inside the sandbox boundary to place cover");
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
            if (GetGroundPointAtCursor(Ground) && Environment->CanMoveTo(Ground, 1.5f))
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
    if (Selected && Selected->IsInfantry())
    {
        FVector2D Mouse;
        int32 Width = 0, Height = 0;
        GetViewportSize(Width, Height);
        if (GetMousePosition(Mouse.X, Mouse.Y) && FragButtonBounds(Height).IsInsideOrOn(Mouse))
        {
            ToggleFragOrderMode();
            return;
        }
        if (GetMousePosition(Mouse.X, Mouse.Y) && SmokeButtonBounds(Height).IsInsideOrOn(Mouse))
        {
            ToggleSmokeOrderMode();
            return;
        }
        if (GetMousePosition(Mouse.X, Mouse.Y) && SuppressButtonBounds(Height).IsInsideOrOn(Mouse))
        {
            ToggleSuppressOrderMode();
            return;
        }
        if (Selected->GetSide() == ERiverfrontSide::Allied && GetMousePosition(Mouse.X, Mouse.Y) && AT4ButtonBounds(Height).IsInsideOrOn(Mouse))
        {
            ToggleAT4OrderMode();
            return;
        }
        if (GetMousePosition(Mouse.X, Mouse.Y) && BoundButtonBounds(Height).IsInsideOrOn(Mouse))
        {
            ToggleBoundOrderMode();
            return;
        }
        if (Selected->HasWoundedSoldiers() && GetMousePosition(Mouse.X, Mouse.Y) && AidButtonBounds(Height).IsInsideOrOn(Mouse))
        {
            OrderSelectedBuddyAid();
            return;
        }
        if (GetMousePosition(Mouse.X, Mouse.Y) && FoxholeButtonBounds(Height).IsInsideOrOn(Mouse))
        {
            OrderSelectedDigFoxhole();
            return;
        }
        if (Selected->GetSide() == ERiverfrontSide::Allied && GetMousePosition(Mouse.X, Mouse.Y))
        {
            const double PanelOffset = IsInspectingSquad() ? 114.0 : 96.0;
            static const ERiverfrontAttackPosture PostureOpts[] = {
                ERiverfrontAttackPosture::Defensive,
                ERiverfrontAttackPosture::Tactical
            };
            for (int32 p = 0; p < 2; ++p)
            {
                if (PostureButtonBounds(Height, PanelOffset, p).IsInsideOrOn(Mouse))
                {
                    SetSelectedAttackPosture(PostureOpts[p]);
                    return;
                }
            }
            if (FireAndManeuverButtonBounds(Height, PanelOffset).IsInsideOrOn(Mouse))
            {
                InvokeSelectedFireAndManeuver();
                return;
            }
        }
        if (bAT4OrderMode)
        {
            ARiverfrontUnit* TargetUnit = FindUnitAtCursor();
            FVector2D Ground;
            if (TargetUnit && Selected->IsOpponent(*TargetUnit))
            {
                IssueAT4Fire(TargetUnit->GetGroundPosition(), TargetUnit);
            }
            else if (GetGroundPointAtCursor(Ground) && (!Environment || Environment->GetPlayableBounds().IsInside(Ground)))
            {
                IssueAT4Fire(Ground, nullptr);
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
            if (TargetUnit && Selected->IsOpponent(*TargetUnit))
            {
                IssueSuppressiveFire(TargetUnit->GetGroundPosition(), TargetUnit);
            }
            else if (GetGroundPointAtCursor(Ground) && (!Environment || Environment->GetPlayableBounds().IsInside(Ground)))
            {
                IssueSuppressiveFire(Ground, nullptr);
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
    if (Selected && Selected->IsMortar())
    {
        FVector2D Mouse;
        int32 Width = 0, Height = 0;
        GetViewportSize(Width, Height);
        if (GetMousePosition(Mouse.X, Mouse.Y))
        {
            for (int32 Mode = 0; Mode < 3; ++Mode)
            {
                if (MortarModeBounds(Height, Mode).IsInsideOrOn(Mouse))
                {
                    SelectMortarMode(static_cast<ERiverfrontMortarMode>(Mode));
                    return;
                }
            }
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
    if (bOperational || bEncounterEnded || !Selected || IsHudToggleButtonHovered()
        || (!bHudCollapsed && (IsExitButtonHovered() || IsMapSwitchButtonHovered() || IsSandboxUIHovered())))
    {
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
            RequestMortarFire(Unit->GetGroundPosition(), Selected.Get());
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
    if (Selected->IsMortar() && Unit && AssignMortarSupport(*Unit))
    {
        return;
    }
    FVector2D Ground;
    if (!GetGroundPointAtCursor(Ground))
    {
        return;
    }
    if (bFireRequest)
    {
        RequestMortarFire(Ground, Selected->IsInfantry() ? Selected.Get() : nullptr);
    }
    else
    {
        PruneInvalidSelections();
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
    if (bOperational || !Selected || !Selected->IsInfantry())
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
        ? FString::Printf(TEXT("Bounding Overwatch armed for %s — click ground destination (Esc cancels)"), *Selected->GetCallsign())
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
    int32 OrderedCount = 0;
    for (int32 i = 0; i < InfUnits.Num(); ++i)
    {
        const double Offset = (double(i) - 0.5 * double(InfUnits.Num() - 1)) * 11.5;
        FVector2D Target = Destination + Right * Offset;
        if (Environment && !Environment->CanMoveTo(Target, 0.45f))
        {
            Target = Destination;
        }
        if (InfUnits[i]->OrderBoundMove(Target))
        {
            ++OrderedCount;
        }
    }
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
    if (bOperational || bEncounterEnded || !Selected || !Selected->IsInfantry())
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
    if (Selected->GetHandGrenadeCount() <= 0)
    {
        Notice = FString::Printf(TEXT("%s has no frag grenades remaining"), *Selected->GetCallsign());
        return;
    }
    const double Cooldown = Selected->GetHandGrenadeCooldownRemaining(Now);
    if (Cooldown > 0.0)
    {
        Notice = FString::Printf(TEXT("%s frag cooldown: %.1fs"), *Selected->GetCallsign(), Cooldown);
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
        Selected->GetHandGrenadeCount(), RiverfrontHandGrenadeMaxRange);
}

void ARiverfrontController::IssueHandGrenade(FVector2D TargetGround)
{
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    if (!Selected || !Selected->IsInfantry())
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    FString Reason;
    if (!Selected->OrderThrowHandGrenade(TargetGround, Now, Reason))
    {
        Notice = Reason.IsEmpty() ? TEXT("Unable to throw frag grenade") : Reason;
        return;
    }
    if (Selected->HasPendingFragGrenadeOrder())
    {
        Notice = FString::Printf(TEXT("%s closing into frag range (<= %.0fm)"), *Selected->GetCallsign(), RiverfrontHandGrenadeMaxRange);
    }
    else
    {
        const double Dist = FVector2D::Distance(Selected->GetGroundPosition(), TargetGround);
        Notice = FString::Printf(TEXT("%s frag out! (%.0fm lob)"), *Selected->GetCallsign(), Dist);
    }
}

void ARiverfrontController::ToggleSmokeOrderMode()
{
    if (bOperational || bEncounterEnded || !Selected || !Selected->IsInfantry())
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
    if (Selected->GetSmokeGrenadeCount() <= 0)
    {
        Notice = FString::Printf(TEXT("%s has no M18 smoke grenades remaining"), *Selected->GetCallsign());
        return;
    }
    const double Cooldown = Selected->GetSmokeGrenadeCooldownRemaining(Now);
    if (Cooldown > 0.0)
    {
        Notice = FString::Printf(TEXT("%s smoke cooldown: %.1fs"), *Selected->GetCallsign(), Cooldown);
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
        Selected->GetSmokeGrenadeCount(), RiverfrontSmokeGrenadeMaxRange);
}

void ARiverfrontController::IssueSmokeGrenade(FVector2D TargetGround)
{
    bSmokeOrderMode = false;
    bFragOrderMode = false;
    if (!Selected || !Selected->IsInfantry())
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    FString Reason;
    if (!Selected->OrderThrowSmokeGrenade(TargetGround, Now, Reason))
    {
        Notice = Reason.IsEmpty() ? TEXT("Unable to throw smoke grenade") : Reason;
        return;
    }
    if (Selected->HasPendingSmokeGrenadeOrder())
    {
        Notice = FString::Printf(TEXT("%s closing into smoke range (<= %.0fm)"), *Selected->GetCallsign(), RiverfrontSmokeGrenadeMaxRange);
    }
    else
    {
        const double Dist = FVector2D::Distance(Selected->GetGroundPosition(), TargetGround);
        Notice = FString::Printf(TEXT("%s smoke out! (%.0fm screen)"), *Selected->GetCallsign(), Dist);
    }
}

void ARiverfrontController::ToggleSuppressOrderMode()
{
    if (bOperational || bEncounterEnded || !Selected || !Selected->IsInfantry())
    {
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
    const double Now = GetWorld()->GetTimeSeconds();
    if (Selected->IsSuppressingFire(Now))
    {
        Notice = FString::Printf(TEXT("%s is already laying down suppressive fire"), *Selected->GetCallsign());
        return;
    }
    if (Selected->IsSuppressReloading(Now))
    {
        Notice = FString::Printf(TEXT("%s reloading after suppressive volley"), *Selected->GetCallsign());
        return;
    }
    const double Cooldown = Selected->GetSuppressCooldownRemaining(Now);
    if (Cooldown > 0.0)
    {
        Notice = FString::Printf(TEXT("%s suppressive fire cooldown: %.1fs"), *Selected->GetCallsign(), Cooldown);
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

void ARiverfrontController::IssueSuppressiveFire(FVector2D TargetGround, ARiverfrontUnit* TargetUnit)
{
    bSuppressOrderMode = false;
    if (!Selected || !Selected->IsInfantry())
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    FString Reason;
    if (!Selected->OrderSuppressiveFire(TargetGround, TargetUnit, Now, Reason))
    {
        Notice = Reason.IsEmpty() ? TEXT("Unable to initiate suppressive fire") : Reason;
        return;
    }
    if (TargetUnit && TargetUnit->IsAlive())
    {
        Notice = FString::Printf(TEXT("%s laying down SUPPRESSIVE FIRE on %s! (%.0fs cyclic volley)"),
            *Selected->GetCallsign(), *TargetUnit->GetCallsign(), RiverfrontSuppressDuration);
    }
    else
    {
        Notice = FString::Printf(TEXT("%s suppressing sector (%.0f, %.0f)! (%.0fs cyclic volley)"),
            *Selected->GetCallsign(), TargetGround.X, TargetGround.Y, RiverfrontSuppressDuration);
    }
}

void ARiverfrontController::ToggleAT4OrderMode()
{
    if (bOperational || bEncounterEnded || !Selected || !Selected->IsInfantry() || Selected->GetSide() != ERiverfrontSide::Allied)
    {
        bAT4OrderMode = false;
        return;
    }
    if (bAT4OrderMode)
    {
        bAT4OrderMode = false;
        Notice.Reset();
        return;
    }
    if (Selected->GetAT4Count() <= 0)
    {
        Notice = FString::Printf(TEXT("%s has already expended its disposable AT4"), *Selected->GetCallsign());
        return;
    }
    if (Selected->IsPreparingAT4())
    {
        Notice = FString::Printf(TEXT("%s is already shouldering the AT4"), *Selected->GetCallsign());
        return;
    }
    if (Selected->GetAT4CarrierIndex() == INDEX_NONE)
    {
        Notice = FString::Printf(TEXT("%s AT4 gunner is down"), *Selected->GetCallsign());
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

void ARiverfrontController::IssueAT4Fire(FVector2D TargetGround, ARiverfrontUnit* TargetUnit)
{
    bAT4OrderMode = false;
    if (!Selected || !Selected->IsInfantry())
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    FString Reason;
    if (!Selected->OrderFireAT4(TargetGround, TargetUnit, Now, Reason))
    {
        Notice = Reason.IsEmpty() ? TEXT("Unable to deploy AT4") : Reason;
        return;
    }
    if (TargetUnit && TargetUnit->IsAlive())
    {
        Notice = FString::Printf(TEXT("%s deploying M136 AT4 on %s — CLEAR BACKBLAST!"),
            *Selected->GetCallsign(), *TargetUnit->GetCallsign());
    }
    else
    {
        const double Dist = FVector2D::Distance(Selected->GetGroundPosition(), TargetGround);
        Notice = FString::Printf(TEXT("%s deploying M136 AT4 (%.0fm direct HEAT) — CLEAR BACKBLAST!"),
            *Selected->GetCallsign(), Dist);
    }
}

void ARiverfrontController::OrderSelectedBuddyAid()
{
    if (bOperational || !Selected || !Selected->IsInfantry())
    {
        return;
    }
    bBoundOrderMode = false;
    bFragOrderMode = false;
    bSmokeOrderMode = false;
    if (Selected->OrderBuddyAid())
    {
        Notice = FString::Printf(TEXT("%s rendering Buddy Aid — squad holding position"), *Selected->GetCallsign());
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

void ARiverfrontController::IssueMove(FVector2D Destination)
{
    PruneInvalidSelections();
    if (SelectedUnits.IsEmpty())
    {
        return;
    }
    if (SelectedUnits.Num() == 1)
    {
        ARiverfrontUnit* Only = SelectedUnits[0];
        if (!Only || !Only->OrderMove(Destination))
        {
            Notice = TEXT("No route to that location");
            return;
        }
        if (Only->IsMortar())
        {
            CancelMortarMission();
            if (MortarMode == ERiverfrontMortarMode::Attached)
            {
                MortarSupportSquad.Reset();
            }
        }
        Notice.Reset();
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MOVE_ACCEPTED unit=%s x=%.1f y=%.1f"), *Only->GetCallsign(), Destination.X, Destination.Y);
        return;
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
    for (int32 i = 0; i < SelectedUnits.Num(); ++i)
    {
        ARiverfrontUnit* Unit = SelectedUnits[i];
        if (!Unit || !Unit->IsAlive())
        {
            continue;
        }
        const double Offset = (double(i) - 0.5 * double(SelectedUnits.Num() - 1)) * Spacing;
        FVector2D Dest = Destination + Right * Offset;
        if (Environment && !Environment->CanMoveTo(Dest, Unit->IsVehicle() ? 1.2f : 0.35f))
        {
            Dest = Destination;
        }
        if (Unit->OrderMove(Dest))
        {
            if (Unit->IsMortar())
            {
                CancelMortarMission();
                if (MortarMode == ERiverfrontMortarMode::Attached)
                {
                    MortarSupportSquad.Reset();
                }
            }
            ++Accepted;
        }
    }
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
    TacticalCamera->SetActorLocationAndRotation(CamLoc, Rotation);
}

void ARiverfrontController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    if (bBoardMenu || !TacticalCamera)
    {
        return;
    }
    if (Shipment.Advance(DeltaSeconds))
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
    TickCombat();
    RunCapture(DeltaSeconds);
    if (!(bCaptureCASQRFProof && bCASChaseCamInit && CASMission.Apache.IsValid() && CASMission.Apache->IsAlive())
        && !bCaptureFogProof && !bCaptureGrenadeRPGProof && !bCapture40mmTimingProof && !bCaptureTerrainProof
        && !FParse::Param(FCommandLine::Get(), TEXT("RiverfrontFourFaceCoverProof")))
    {
        UpdateCamera(DeltaSeconds);
    }
    UpdateAtmosphericDistanceCulling(GetWorld()->GetTimeSeconds());

    if (bDraggingSelection && !FParse::Param(FCommandLine::Get(), TEXT("RiverfrontMultiSelectProof")))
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

void ARiverfrontController::Capture(const FString& Name)
{
    FScreenshotRequest::RequestScreenshot(FPaths::Combine(CaptureDirectory, Name + TEXT(".png")), false, false);
}

void ARiverfrontController::RunCoverDemoCapture()
{
    if (!IsAfghanVillageMode())
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    auto FindByCallsign = [&](const TCHAR* Name) -> ARiverfrontUnit*
    {
        for (ARiverfrontUnit* U : Units)
        {
            if (U && U->GetCallsign() == Name)
            {
                return U;
            }
        }
        return nullptr;
    };
    ARiverfrontUnit* Alpha = FindByCallsign(TEXT("ALPHA"));
    ARiverfrontUnit* Charlie = FindByCallsign(TEXT("CHARLIE"));
    ARiverfrontUnit* Cinder = FindByCallsign(TEXT("CINDER"));

    // Pre-position ALPHA stacked on the west wall of the adobe building (shielded from eastern fire) & hold Opfor east until Act 3B
    if (CaptureStage == 0 && CaptureTime >= 0.1)
    {
        if (Alpha && Alpha->IsAlive())
        {
            Alpha->SnapPositionForDemo(FVector2D(-40.9, -11.0));
        }
        for (const TCHAR* OpName : {TEXT("CINDER"), TEXT("FLINT"), TEXT("EMBER"), TEXT("DSHK 1"), TEXT("TECH 1"), TEXT("LANCER")})
        {
            if (ARiverfrontUnit* Op = FindByCallsign(OpName))
            {
                Op->SnapPositionForDemo(FVector2D(102.0, 24.0));
            }
        }
        CaptureStage = 1;
    }
    // Act 2 (5.5s): Order CHARLIE to dig a foxhole (finishes at 10.0s, held until 11.5s)
    else if (CaptureStage == 1 && CaptureTime >= 5.5)
    {
        if (Charlie && Charlie->IsAlive())
        {
            Selected = Charlie;
            Charlie->OrderDigFoxhole(Now);
        }
        CaptureStage = 2;
    }
    // Act 3 (11.5s): Cut to ALPHA stacked on the adobe building wall (corners + rear guard) & CINDER flanking to engage with rifle fire
    else if (CaptureStage == 2 && CaptureTime >= 11.5)
    {
        if (Alpha && Alpha->IsAlive())
        {
            Selected = Alpha;
        }
        if (Cinder && Cinder->IsAlive())
        {
            Cinder->SnapPositionForDemo(FVector2D(-12.0, -32.0));
            Cinder->OrderMove(FVector2D(-20.0, -22.0));
        }
        CaptureStage = 3;
    }
    // Act 4 (16.5s): Order ALPHA to Bound from the building wall into the deep roadside ditch -> Smoke + Suppression + Ditch Cover!
    else if (CaptureStage == 3 && CaptureTime >= 16.5)
    {
        if (Alpha && Alpha->IsAlive())
        {
            Selected = Alpha;
            Alpha->OrderBoundMove(FVector2D(-22.0, -6.7));
        }
        CaptureStage = 4;
    }

    // Smooth cinematic camera framing all 4 acts
    bLowAngle = true;
    FVector2D DesiredFocus = Focus;
    double DesiredZoom = Zoom;
    double DesiredYaw = CameraYawOffset;
    bool bSnapCut = false;

    if (CaptureTime < 5.5)
    {
        // Act 1: Low-angle flyover along the winding dirt road & deep roadside ditches/gulleys
        const double T = FMath::Clamp((CaptureTime - 1.0) / 4.5, 0.0, 1.0);
        DesiredFocus = FMath::Lerp(FVector2D(-42.0, -4.0), FVector2D(16.0, -6.0), T);
        DesiredZoom = FMath::Lerp(0.24, 0.19, T);
        DesiredYaw = FMath::Lerp(-48.0, -24.0, T);
    }
    else if (CaptureTime < 11.5)
    {
        // Act 2: Close on CHARLIE digging the excavated foxhole pit + timber + sandbags
        bSnapCut = (CaptureTime < 5.65);
        const double T = FMath::Clamp((CaptureTime - 5.5) / 6.0, 0.0, 1.0);
        DesiredFocus = Charlie ? Charlie->GetGroundPosition() : FVector2D(-94.0, -14.0);
        DesiredZoom = 0.082;
        DesiredYaw = FMath::Lerp(-32.0, -68.0, T);
    }
    else if (CaptureTime < 16.5)
    {
        // Act 3: Frame ALPHA stacked along the west wall of the adobe building (-40.9, -11) (corners + rear guard + defensive fire)
        bSnapCut = (CaptureTime < 11.65);
        const double T = FMath::Clamp((CaptureTime - 11.5) / 5.0, 0.0, 1.0);
        DesiredFocus = FVector2D(-40.9, -11.0);
        DesiredZoom = FMath::Lerp(0.115, 0.105, T);
        DesiredYaw = FMath::Lerp(-145.0, -105.0, T);
    }
    else
    {
        // Act 4: Frame ALPHA bounding from the building wall under M18 Smoke + Suppressive Fire into the deep roadside ditch!
        const double T = FMath::Clamp((CaptureTime - 16.5) / 6.5, 0.0, 1.0);
        DesiredFocus = FMath::Lerp(FVector2D(-36.0, -9.5), FVector2D(-24.0, -6.7), T);
        DesiredZoom = FMath::Lerp(0.135, 0.175, T);
        DesiredYaw = FMath::Lerp(-105.0, -65.0, T);
    }

    if (bSnapCut)
    {
        Focus = DesiredFocus;
        Zoom = DesiredZoom;
        CameraYawOffset = DesiredYaw;
        UpdateCamera(0.0f, true);
    }
    else
    {
        Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, 0.033f, 5.5f);
        Zoom = FMath::FInterpTo(Zoom, DesiredZoom, 0.033f, 5.5f);
        CameraYawOffset = FMath::FInterpTo(CameraYawOffset, DesiredYaw, 0.033f, 5.5f);
    }

    if (CaptureTime >= 1.0 && CaptureTime < 23.0 && !FScreenshotRequest::IsScreenshotRequested())
    {
        Capture(FString::Printf(TEXT("cover-frame-%04d"), FrameIndex++));
    }
    else if (CaptureTime >= 23.2)
    {
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
    }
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

void ARiverfrontController::RunEdgeCaseProofCapture()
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

    auto SetCam = [&](FVector2D LookAt, double InZoom, double InYawOffset, bool bInLowAngle = true)
    {
        bLowAngle = bInLowAngle;
        Focus = LookAt;
        Zoom = InZoom;
        CameraYawOffset = InYawOffset;
        UpdateCamera(0.0f, true);
    };

    const double Now = GetWorld()->GetTimeSeconds();
    const FVector2D T72Pos(-6.0, 29.4);
    const FVector2D HiluxPos(11.0, 19.6);
    const FVector2D USStart(-11.3, 30.8);
    const FVector2D OpStart(14.2, 18.0);
    const FVector2D ToThreat = (HiluxPos - T72Pos).GetSafeNormal();
    const FVector2D BMPPos(11.0, 28.0);
    const FVector2D OpBMPStart(11.0, 17.8);
    const FVector2D USBMPStart(11.0, 31.2);

    static double StageBase = 0.0;
    static int32 PassA1 = 0, PassA2 = 0, PassA3 = 0;
    static int32 PassB1 = 0, PassB2 = 0, PassB3 = 0;
    static int32 PassC = 0;
    static int32 B1ObscuredCasualties = 0;
    static int32 B1ExposedSawFire = 0;
    static bool bB1SuppressedSeen = false;
    static TArray<bool> B1EverExposed;
    static TArray<bool> B1BaselineDown;
    static bool bTestBAddedBMP = false;
    static bool bTestBAddedJersey = false;

    if (CaptureStage == 0)
    {
        PassA1 = PassA2 = PassA3 = PassB1 = PassB2 = PassB3 = PassC = 0;
        B1ObscuredCasualties = 0;
        B1ExposedSawFire = 0;
        bB1SuppressedSeen = false;
        bTestBAddedBMP = false;
        bTestBAddedJersey = false;
        ClearAllSandboxUnits();
        bSandboxAIEnabled = true;
        bOppositionAlerted = true;

        ARiverfrontUnit* US = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, USStart);
        ARiverfrontUnit* Op = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, OpStart);
        Selected = US;
        SelectedUnits.Reset();
        if (US) SelectedUnits.Add(US);
        if (US && Op)
        {
            US->SetCoverThreatHint(ToThreat);
            Op->SetCoverThreatHint(-ToThreat);
            US->DeferM203Launch(Now, 180.0);
            Op->DeferM203Launch(Now, 180.0);
            US->SetNextAIFragCheckAt(Now + 180.0);
            Op->SetNextAIFragCheckAt(Now + 180.0);
            US->OrderAttack(*Op);
            Op->SetOpforPosture(ERiverfrontOpforPosture::Defend, Now);
            Op->SetNextAITickAt(Now + 180.0);
            Op->OrderAttack(*US);
        }
        SetCam(T72Pos + FVector2D(-1.8, 0.3), 0.135, 120.0, true);
        StageBase = CaptureTime;
        CaptureStage = 1;
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE start=TestA"));
        return;
    }

    if (CaptureStage == 1 && CaptureTime - StageBase >= 2.0)
    {
        ARiverfrontUnit* US = FindSquad(ERiverfrontSide::Allied);
        if (US)
        {
            // Inflict 1 KIA so MAN DOWN // PERIMETER activates exactly like Screenshot 1
            US->DebugInflictProofKIA(FMath::Min(8, US->GetSoldierCount() - 1));
            US->SetAttackPosture(ERiverfrontAttackPosture::Tactical, Now);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE stage=A_kia_set perim=%d kia=%d posture=%s"),
                US->IsInCasualtyPerimeter() ? 1 : 0, US->GetKilledSoldierCount(),
                ARiverfrontUnit::AttackPostureLabel(US->GetAttackPosture()));
        }
        StageBase = CaptureTime;
        CaptureStage = 2;
    }
    else if (CaptureStage == 2)
    {
        ARiverfrontUnit* US = FindSquad(ERiverfrontSide::Allied);
        ARiverfrontUnit* Op = FindSquad(ERiverfrontSide::Opfor);
        const int32 AngleSlots = US ? US->CountAngleSeekingSoldiers() : 0;
        const bool bElev = US && US->HasElevatedShooter();
        if (US && ((AngleSlots >= 2 && bElev) || CaptureTime - StageBase >= 8.0))
        {
            PassA1 = (US->IsInCasualtyPerimeter() && AngleSlots >= 2 && bElev) ? 1 : 0;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE test=A1_casualty_tactical pass=%d perim=%d angle_slots=%d elevated=%d"),
                PassA1, US->IsInCasualtyPerimeter() ? 1 : 0, AngleSlots, bElev ? 1 : 0);
            SetCam(T72Pos + FVector2D(-1.6, 0.2), 0.145, 122.0, true);
            Capture(TEXT("edge-01-casualty-tactical"));

            FString Reason;
            const bool bOrderOk = Op && US->OrderFireAndManeuver(Now, Op, Reason);
            Notice = Reason;
            PassA2 = (bOrderOk && US->IsFireAndManeuverActive()) ? 1 : 0;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE test=A2_casualty_order_fm pass=%d ok=%d active=%d reason='%s'"),
                PassA2, bOrderOk ? 1 : 0, US->IsFireAndManeuverActive() ? 1 : 0, *Reason);
            StageBase = CaptureTime;
            CaptureStage = 3;
        }
    }
    else if (CaptureStage == 3)
    {
        ARiverfrontUnit* US = FindSquad(ERiverfrontSide::Allied);
        const FVector2D BPos = US ? US->GetEffectiveTeamAnchor(ERiverfrontTeam::Bravo) : T72Pos;
        if (US && (BPos.Y <= 21.5 || CaptureTime - StageBase >= 6.0))
        {
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE stage=A_crossing phase=%d smoke=%d split=%d bravo=(%.1f,%.1f)"),
                static_cast<int32>(US->GetFlankPhase()), US->HasFlankSmokeCover() ? 1 : 0, US->IsFlankSplitActive() ? 1 : 0, BPos.X, BPos.Y);
            SetCam((T72Pos + HiluxPos) * 0.5 + FVector2D(-4.5, -4.5), 0.245, 115.0, true);
            Capture(TEXT("edge-02-casualty-flank-crossing"));
            StageBase = CaptureTime;
            CaptureStage = 4;
        }
    }
    else if (CaptureStage == 4)
    {
        ARiverfrontUnit* US = FindSquad(ERiverfrontSide::Allied);
        const FVector2D BPos = US ? US->GetEffectiveTeamAnchor(ERiverfrontTeam::Bravo) : T72Pos;
        const double DistFromT72 = FVector2D::Distance(BPos, T72Pos);
        if (US && (US->GetFlankPhase() == ERiverfrontFlankPhase::FlankBurst || CaptureTime - StageBase >= 7.0))
        {
            PassA3 = (US->IsFlankSplitActive() && DistFromT72 >= 8.0) ? 1 : 0;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE test=A3_casualty_flank_burst pass=%d phase=%d burst_active=%d split=%d dist_from_t72=%.2f bravo=(%.1f,%.1f)"),
                PassA3, static_cast<int32>(US->GetFlankPhase()), US->IsFlankBurstActive(Now) ? 1 : 0,
                US->IsFlankSplitActive() ? 1 : 0, DistFromT72, BPos.X, BPos.Y);
            SetCam((T72Pos + HiluxPos) * 0.5 + FVector2D(-5.0, -4.8), 0.255, 115.0, true);
            Capture(TEXT("edge-03-casualty-flank-burst"));
            StageBase = CaptureTime;
            CaptureStage = 5;
        }
    }
    else if (CaptureStage == 5 && CaptureTime - StageBase >= 0.8)
    {
        // Setup Test B: Solid BMP-2 Hard-Cover Small-Arms Occlusion (Screenshot 2 exact setup!)
        ClearAllSandboxUnits();
        if (!bTestBAddedBMP)
        {
            Environment->AddSandboxCover(BMPPos, false, ERiverfrontCoverType::BMP2Wreck, 1);
            bTestBAddedBMP = true;
        }
        ARiverfrontUnit* US = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, USBMPStart);
        ARiverfrontUnit* Op = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, OpBMPStart);
        Selected = US;
        SelectedUnits.Reset();
        if (US) SelectedUnits.Add(US);
        if (US && Op)
        {
            US->SetCoverThreatHint(FVector2D(0.0, -1.0));
            Op->SetCoverThreatHint(FVector2D(0.0, 1.0));
            US->DeferM203Launch(Now, 180.0);
            Op->DeferM203Launch(Now, 180.0);
            US->SetNextAIFragCheckAt(Now + 180.0);
            Op->SetNextAIFragCheckAt(Now + 180.0);
            US->SetAttackPosture(ERiverfrontAttackPosture::Defensive, Now);
            Op->SetOpforPosture(ERiverfrontOpforPosture::Defend, Now);
            Op->SetNextAITickAt(Now + 180.0);

            // Exact Screenshot 2 arrangement: soldier 0 clearly clear of the BMP-2 bow edge (X=5.6), soldiers 1..10 strictly behind BMP-2 hull (X=7.6..14.4)
            US->DebugSnapSoldierWorldPosForProof(0, FVector2D(5.6, 28.6), 0.0f);
            for (int32 i = 0; i < Op->GetSoldierCount(); ++i)
            {
                const double XOff = 9.0 + (i % 5) * 0.9;
                const double YOff = 17.6 + (i / 5) * 0.9;
                Op->DebugSnapSoldierWorldPosForProof(i, FVector2D(XOff, YOff), 0.0f);
            }
            B1EverExposed.Init(false, US->GetSoldierCount());
            B1BaselineDown.Init(false, US->GetSoldierCount());
            for (int32 i = 1; i < US->GetSoldierCount(); ++i)
            {
                const double XOff = 8.6 + ((i - 1) % 5) * 1.15;
                const double YOff = (i <= 5) ? 30.8 : 32.2;
                const float Prone = (i <= 5) ? 0.0f : 1.0f;
                US->DebugSnapSoldierWorldPosForProof(i, FVector2D(XOff, YOff), Prone);
            }
            for (int32 i = 0; i < US->GetSoldierCount(); ++i)
            {
                B1BaselineDown[i] = US->IsSoldierDown(i);
                B1EverExposed[i] = US->IsSoldierExposedToSmallArmsFrom(i, *Op);
                if (B1EverExposed[i])
                {
                    ++B1ExposedSawFire;
                }
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE stage=B1_setup sol0_exposed=%d total_exposed_init=%d"),
                B1EverExposed[0] ? 1 : 0, [&]() { int32 C = 0; for (bool B : B1EverExposed) if (B) ++C; return C; }());

            Op->OrderAttack(*US);
            // Fire 40 live OPFOR small-arms volleys during B1 (~8-9% hit chance on 1/11 corner-peeker behind BMP-2):
            // guarantees suppression + connecting hits on ONLY exposed sol0 while keeping 0 obscured casualties!
            for (int32 v = 0; v < 90; ++v)
            {
                ApplyCombatDamage(*US, Op, 18, false, ERiverfrontDamageClass::SmallArms);
            }
            bB1SuppressedSeen |= US->IsSuppressed(Now);
        }
        SetCam(BMPPos + FVector2D(-0.8, 0.5), 0.145, 110.0, true);
        StageBase = CaptureTime;
        CaptureStage = 6;
    }
    else if (CaptureStage == 6)
    {
        ARiverfrontUnit* US = FindSquad(ERiverfrontSide::Allied);
        ARiverfrontUnit* Op = FindSquad(ERiverfrontSide::Opfor);
        if (US && Op)
        {
            for (int32 i = 0; i < US->GetSoldierCount(); ++i)
            {
                if (US->IsSoldierExposedToSmallArmsFrom(i, *Op))
                {
                    B1EverExposed[i] = true;
                    ++B1ExposedSawFire;
                }
            }
            // Check every newly downed soldier: must NEVER be an obscured soldier behind BMP-2!
            if (CaptureTime - StageBase >= 6.0)
            {
                B1ObscuredCasualties = 0;
                int32 ExposedDown = 0;
                for (int32 i = 0; i < US->GetSoldierCount(); ++i)
                {
                    if (!B1BaselineDown[i] && (US->IsSoldierDown(i) || US->IsSoldierLimping(i)))
                    {
                        if (B1EverExposed[i]) ++ExposedDown;
                        else ++B1ObscuredCasualties;
                    }
                }
                bB1SuppressedSeen |= US->IsSuppressed(Now);
                PassB1 = (B1ObscuredCasualties == 0 && B1EverExposed[0] && ExposedDown >= 1 && bB1SuppressedSeen) ? 1 : 0;
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE test=B1_bmp2_partial_occlusion pass=%d obscured_casualties=%d exposed_down=%d suppressed=%d exposed_samples=%d hp=%d"),
                    PassB1, B1ObscuredCasualties, ExposedDown, bB1SuppressedSeen ? 1 : 0, B1ExposedSawFire, US->GetCombat().Health);
                SetCam(BMPPos + FVector2D(-0.8, 0.5), 0.145, 110.0, true);
                Capture(TEXT("edge-04-bmp2-occlusion"));
                StageBase = CaptureTime;
                CaptureStage = 7;
            }
        }
    }
    else if (CaptureStage == 7 && CaptureTime - StageBase >= 0.6)
    {
        // Subtest B2 (100% obscured behind BMP-2 -> 0 small-arms HP loss) + Subtest B3 (Controls!)
        ClearAllSandboxUnits();
        ARiverfrontUnit* US = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, USBMPStart);
        ARiverfrontUnit* Op = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, OpBMPStart);
        bool bB2Ok = false;
        bool bB3ExplOk = false;
        bool bB3JerseyOk = false;
        bool bB3OpenOk = false;
        if (US && Op)
        {
            US->DeferM203Launch(Now, 180.0);
            Op->DeferM203Launch(Now, 180.0);
            US->SetNextAIFragCheckAt(Now + 180.0);
            Op->SetNextAIFragCheckAt(Now + 180.0);
            // Snap ALL soldiers strictly behind BMP-2 hull (standing ProneBlend=0 proves 2.15 m armor stops bullets!)
            for (int32 i = 0; i < US->GetSoldierCount(); ++i)
            {
                const double XOff = 8.9 + (i % 6) * 0.82;
                const double YOff = 30.8 + (i / 6) * 1.1;
                US->DebugSnapSoldierWorldPosForProof(i, FVector2D(XOff, YOff), 0.0f);
            }
            for (int32 i = 0; i < Op->GetSoldierCount(); ++i)
            {
                const double XOff = 9.0 + (i % 6) * 0.75;
                const double YOff = 17.5 + (i / 6) * 0.9;
                Op->DebugSnapSoldierWorldPosForProof(i, FVector2D(XOff, YOff), 0.0f);
            }
            TArray<int32> ExposedB2;
            US->GetSoldiersExposedToSmallArmsFrom(*Op, ExposedB2);
            const int32 HPBefore = US->GetCombat().Health;
            const int32 DownBefore = US->GetKilledSoldierCount() + US->GetIncapacitatedSoldierCount() + US->GetWoundedSoldierCount();
            for (int32 v = 0; v < 10; ++v)
            {
                ApplyCombatDamage(*US, Op, 15, false, ERiverfrontDamageClass::SmallArms);
            }
            const int32 HPAfter = US->GetCombat().Health;
            const int32 DownAfter = US->GetKilledSoldierCount() + US->GetIncapacitatedSoldierCount() + US->GetWoundedSoldierCount();
            bB2Ok = (ExposedB2.Num() == 0 && HPAfter == HPBefore && DownAfter == DownBefore);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE test=B2_bmp2_full_occlusion pass=%d exposed=%d hp_before=%d hp_after=%d down_before=%d down_after=%d"),
                bB2Ok ? 1 : 0, ExposedB2.Num(), HPBefore, HPAfter, DownBefore, DownAfter);

            // B3a: Explosive control STILL damages squad behind BMP-2
            ApplyCombatDamage(*US, Op, 20, true, ERiverfrontDamageClass::Explosive40mm);
            const int32 HPAfterExpl = US->GetCombat().Health;
            bB3ExplOk = (HPAfterExpl < HPAfter);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE test=B3a_explosive_control pass=%d hp_before=%d hp_after=%d"),
                bB3ExplOk ? 1 : 0, HPAfter, HPAfterExpl);
        }

        // B3b: Low JerseyWall (1.20 m) standing=exposed vs prone=occluded control
        if (!bTestBAddedJersey)
        {
            Environment->AddSandboxCover(FVector2D(11.0, 48.0), false, ERiverfrontCoverType::JerseyWall, 1);
            bTestBAddedJersey = true;
        }
        ARiverfrontUnit* USJ = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(11.0, 50.0));
        ARiverfrontUnit* OpJ = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(11.0, 40.0));
        if (USJ && OpJ)
        {
            USJ->DebugSnapSoldierWorldPosForProof(0, FVector2D(11.0, 49.4), 0.0f); // standing behind 1.20 m Jersey
            USJ->DebugSnapSoldierWorldPosForProof(1, FVector2D(11.8, 49.4), 1.0f); // prone behind 1.20 m Jersey
            for (int32 i = 0; i < OpJ->GetSoldierCount(); ++i)
            {
                OpJ->DebugSnapSoldierWorldPosForProof(i, FVector2D(10.0 + (i % 4) * 0.6, 40.0 + (i / 4) * 0.6), 0.0f);
            }
            const bool bStandExp = USJ->IsSoldierExposedToSmallArmsFrom(0, *OpJ);
            const bool bProneExp = USJ->IsSoldierExposedToSmallArmsFrom(1, *OpJ);
            bB3JerseyOk = (bStandExp && !bProneExp);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE test=B3b_jersey_stance_control pass=%d standing_exposed=%d prone_exposed=%d"),
                bB3JerseyOk ? 1 : 0, bStandExp ? 1 : 0, bProneExp ? 1 : 0);

            // B3c: Open-ground control (move squad anchors out from behind JerseyWall into open ground!)
            USJ->SnapPositionForDemo(FVector2D(29.0, 45.0));
            OpJ->SnapPositionForDemo(FVector2D(29.0, 37.0));
            for (int32 i = 0; i < USJ->GetSoldierCount(); ++i)
            {
                USJ->DebugSnapSoldierWorldPosForProof(i, FVector2D(28.0 + (i % 4) * 0.9, 44.0 + (i / 4) * 0.9), 0.0f);
            }
            for (int32 i = 0; i < OpJ->GetSoldierCount(); ++i)
            {
                OpJ->DebugSnapSoldierWorldPosForProof(i, FVector2D(28.0 + (i % 4) * 0.9, 36.0 + (i / 4) * 0.9), 0.0f);
            }
            TArray<int32> OpenExp;
            USJ->GetSoldiersExposedToSmallArmsFrom(*OpJ, OpenExp);
            const int32 OpenHPBefore = USJ->GetCombat().Health;
            for (int32 v = 0; v < 10; ++v)
            {
                ApplyCombatDamage(*USJ, OpJ, 18, false, ERiverfrontDamageClass::SmallArms);
            }
            const int32 OpenHPAfter = USJ->GetCombat().Health;
            bB3OpenOk = (!OpenExp.IsEmpty() && OpenHPAfter < OpenHPBefore);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE test=B3c_open_ground_control pass=%d exposed=%d hp_before=%d hp_after=%d"),
                bB3OpenOk ? 1 : 0, OpenExp.Num(), OpenHPBefore, OpenHPAfter);
        }

        PassB2 = bB2Ok ? 1 : 0;
        PassB3 = (bB3ExplOk && bB3JerseyOk && bB3OpenOk) ? 1 : 0;

        // Setup Test C: Defensive + Fire & Maneuver + Mid-Crossing Cancel (with casualty still present!)
        ClearAllSandboxUnits();
        ARiverfrontUnit* USC = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, USStart);
        ARiverfrontUnit* OpC = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, OpStart);
        if (USC && OpC)
        {
            USC->SetCoverThreatHint(ToThreat);
            OpC->SetCoverThreatHint(-ToThreat);
            USC->DeferM203Launch(Now, 180.0);
            OpC->DeferM203Launch(Now, 180.0);
            USC->SetNextAIFragCheckAt(Now + 180.0);
            OpC->SetNextAIFragCheckAt(Now + 180.0);
            USC->DebugInflictProofKIA(FMath::Min(8, USC->GetSoldierCount() - 1));
            USC->SetAttackPosture(ERiverfrontAttackPosture::Defensive, Now);
            FString Reason;
            const bool bStarted = USC->OrderFireAndManeuver(Now, OpC, Reason);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE stage=C_start ok=%d active=%d posture=%s reason='%s'"),
                bStarted ? 1 : 0, USC->IsFireAndManeuverActive() ? 1 : 0,
                ARiverfrontUnit::AttackPostureLabel(USC->GetAttackPosture()), *Reason);
            PassC = bStarted ? 1 : 0;
        }
        StageBase = CaptureTime;
        CaptureStage = 8;
    }
    else if (CaptureStage == 8 && CaptureTime - StageBase >= 2.2)
    {
        ARiverfrontUnit* US = FindSquad(ERiverfrontSide::Allied);
        ARiverfrontUnit* Op = FindSquad(ERiverfrontSide::Opfor);
        bool bWasActive = US && US->IsFireAndManeuverActive();
        FString CancelReason;
        if (US)
        {
            US->OrderFireAndManeuver(Now, Op, CancelReason); // Toggle off cancels cleanly
        }
        const bool bCleanCancel = US && bWasActive && !US->IsFireAndManeuverActive() && !US->IsFlankSplitActive()
            && US->GetAttackPosture() == ERiverfrontAttackPosture::Defensive;
        PassC = (PassC && bCleanCancel) ? 1 : 0;
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE test=C_defensive_fm_cancel pass=%d was_active=%d clean_cancel=%d reason='%s'"),
            PassC, bWasActive ? 1 : 0, bCleanCancel ? 1 : 0, *CancelReason);

        // Test D: Deterministic GWOT-inspired ballistic hit-probability model verification
        int32 PassD = 0;
        {
            ARiverfrontUnit* USD = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(36.0, 44.0));
            ARiverfrontUnit* OpD = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(36.0, 36.0));
            if (USD && OpD)
            {
                const float P_zero = ComputeSmallArmsHitChance(*USD, *OpD, Now, true, 0.40f, false, 1.0f, false, 0, 11, false, 40.0, 1.0f);
                const float P_bmp1 = ComputeSmallArmsHitChance(*USD, *OpD, Now, true, 0.40f, false, 1.0f, false, 1, 11, false, 40.0, 1.0f);
                const float P_elev1 = ComputeSmallArmsHitChance(*USD, *OpD, Now, true, 0.35f, false, 1.0f, false, 1, 11, true, 40.0, 1.0f);
                const float P_jersey5 = ComputeSmallArmsHitChance(*USD, *OpD, Now, true, 0.50f, false, 1.0f, false, 5, 11, false, 40.0, 1.0f);
                const float P_brush_low = ComputeSmallArmsHitChance(*USD, *OpD, Now, false, 1.0f, true, 0.78f, false, 11, 11, false, 40.0, 0.30f);
                const float P_brush_high = ComputeSmallArmsHitChance(*USD, *OpD, Now, false, 1.0f, true, 0.78f, false, 11, 11, false, 40.0, 1.0f);
                USD->DebugMarkRecentlyFiringForProof(Now);
                const float P_brush_firing = ComputeSmallArmsHitChance(*USD, *OpD, Now, false, 1.0f, true, 0.78f, false, 11, 11, false, 40.0, 1.0f);
                const float P_smoke = ComputeSmallArmsHitChance(*USD, *OpD, Now, false, 1.0f, false, 1.0f, true, 11, 11, false, 40.0, 1.0f);
                const float P_open_40 = ComputeSmallArmsHitChance(*USD, *OpD, Now, false, 1.0f, false, 1.0f, false, 11, 11, false, 40.0, 1.0f);
                const float P_open_200 = ComputeSmallArmsHitChance(*USD, *OpD, Now, false, 1.0f, false, 1.0f, false, 11, 11, false, 200.0, 1.0f);
                const float P_open_400 = ComputeSmallArmsHitChance(*USD, *OpD, Now, false, 1.0f, false, 1.0f, false, 11, 11, false, 400.0, 1.0f);
                USD->OrderMove(FVector2D(46.0, 44.0));
                const float P_open_moving_200 = ComputeSmallArmsHitChance(*USD, *OpD, Now, false, 1.0f, false, 1.0f, false, 11, 11, false, 200.0, 1.0f);
                USD->StopOrders();
                OpD->DebugSetFlankBurstForProof(Now + 4.0);
                const float P_flank_turkey_200 = ComputeSmallArmsHitChance(*USD, *OpD, Now, false, 1.0f, false, 1.0f, false, 11, 11, false, 200.0, 1.0f);

                const bool bD1 = (P_zero == 0.0f);
                const bool bD2 = (P_bmp1 >= 0.06f && P_bmp1 <= 0.14f);
                const bool bD3 = (P_elev1 > P_bmp1 * 2.0f);
                const bool bD4 = (P_jersey5 > P_elev1);
                const bool bD5 = (P_brush_low < P_brush_high && P_brush_high < P_brush_firing && P_brush_firing < P_open_40);
                const bool bD6 = (P_smoke < P_open_40 * 0.60f);
                const bool bD7 = (P_open_40 > P_open_200 && P_open_200 > P_open_400 && P_open_moving_200 > P_open_200);
                const bool bD8 = (P_flank_turkey_200 > P_open_200);
                PassD = (bD1 && bD2 && bD3 && bD4 && bD5 && bD6 && bD7 && bD8) ? 1 : 0;
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE test=D_ballistic_hit_chance_model pass=%d zero=%.3f bmp1=%.3f elev1=%.3f jersey5=%.3f brush_low=%.3f brush_high=%.3f brush_fire=%.3f smoke=%.3f open40=%.3f open200=%.3f open400=%.3f mov200=%.3f flank200=%.3f"),
                    PassD, P_zero, P_bmp1, P_elev1, P_jersey5, P_brush_low, P_brush_high, P_brush_firing, P_smoke, P_open_40, P_open_200, P_open_400, P_open_moving_200, P_flank_turkey_200);
            }
        }

        // Test E: Combat hit vocal banks loaded + live US & OPFOR vocal triggers verified!
        int32 PassE = 0;
        {
            const bool bBanksLoaded = (USHitWoundedSounds.Num() == 6 && USHitDeathSounds.Num() == 4
                && OpforHitWoundedSounds.Num() == 6 && OpforHitDeathSounds.Num() == 4);
            // Trigger one OPFOR open-ground casualty to guarantee HitVocalCountOpfor >= 1 during headless proof
            if (Op && Op->IsAlive())
            {
                LastOpforHitVocalAt = -10.0;
                LastAnyHitVocalAt = -10.0;
                ApplyCombatDamage(*Op, US, 40, true, ERiverfrontDamageClass::Explosive40mm);
            }
            PassE = (bBanksLoaded && HitVocalCountUS >= 1 && HitVocalCountOpfor >= 1) ? 1 : 0;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE test=E_hit_vocals pass=%d banks_ok=%d us_wnd=%d us_kia=%d op_wnd=%d op_kia=%d count_us=%d count_op=%d"),
                PassE, bBanksLoaded ? 1 : 0,
                USHitWoundedSounds.Num(), USHitDeathSounds.Num(),
                OpforHitWoundedSounds.Num(), OpforHitDeathSounds.Num(),
                HitVocalCountUS, HitVocalCountOpfor);
        }

        const int32 OverallPass = (PassA1 && PassA2 && PassA3 && PassB1 && PassB2 && PassB3 && PassC && PassD && PassE) ? 1 : 0;
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EDGE_CASE_SUMMARY overall_pass=%d A1=%d A2=%d A3=%d B1=%d B2=%d B3=%d C=%d D=%d E=%d"),
            OverallPass, PassA1, PassA2, PassA3, PassB1, PassB2, PassB3, PassC, PassD, PassE);
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 9;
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

void ARiverfrontController::RunAccountabilityProofCapture()
{
    // End-to-end strategic proof of Self-Sufficient US Squads, Asymmetric Accountability, Taliban Body-Capture, & Hot-LZ CASEVAC/CAS!
    const double Now = GetWorld()->GetTimeSeconds();
    if (CaptureStage == 0)
    {
        if (IsSandboxMode() && Environment)
        {
            Environment->SetSandboxGridVisible(false);
            Environment->ClearSandboxWalls();
            ClearAllSandboxUnits();

            // Natural battlefield with sandbag cover + trees/grass
            Environment->AddSandboxCover(FVector2D(-5.0, 0.0), true, ERiverfrontCoverType::SandbagEmplacement, 1);
            Environment->AddSandboxConcealment(FVector2D(-22.0, -16.0), true, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(18.0, -14.0), false, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(16.0, 14.0), true, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(4.0, -6.5), true, ERiverfrontConcealmentType::TallGrass);

            ARiverfrontUnit* US1 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-7.0, 0.0));
            ARiverfrontUnit* USForward = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(4.5, 5.5));
            ARiverfrontUnit* Op1 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(13.5, -2.5));
            ARiverfrontUnit* Op2 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(10.5, 6.5));
            bSandboxAIEnabled = true;
            bOppositionAlerted = true;
            Selected = US1;

            if (US1 && Op1)
            {
                // Intentionally NO manual OrderAttack on US1 — proves self-sufficient US auto-engagement & firing right through smoke!
                // Stage 1A: Wound US1 behind cover -> ZERO-MICRO autonomous "MAN DOWN!" drill
                // (auto-smoke curtain + auto-aid -> 90s Golden Hour stabilized + 360° perimeter + lethal rifle/SAW defense)!
                US1->TakeVolleyDamage(32, Op1, false);
            }
            if (USForward && Op2)
            {
                // Stage 1B: Overrun forward US recon element -> leaves unguarded fallen US soldiers so Op2 enters
                // ruthless SEIZE CASUALTY posture and physically drags a fallen US soldier toward OPFOR rear!
                USForward->TakeVolleyDamage(140, Op2, true);
            }
            if (Op1 && US1)
            {
                Op1->OrderAttack(*US1);
            }

            Focus = FVector2D(-1.0, 2.0);
            bLowAngle = true;
            Zoom = 0.145;
            CameraYawOffset = -20.0;
            UpdateCamera(0.0f, true);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_ACCOUNTABILITY_PROOF_START"));
        }
        NextFrameCapture = 0.0;
        CaptureStage = 1;
        return;
    }

    // Stage 2 (~5.8 s): Commander calls off-map CASEVAC + AI CAS Zone (no pre-spawned Apache/Black Hawk!)
    if (CaptureStage == 1 && CaptureTime >= 5.8)
    {
        CallCASSupport();
        CallCasevacSupport();
        CaptureStage = 2;
    }

    // Smooth tactical camera framing Stage 1 (smoke + aid + Taliban body-drag) -> Stage 2 (Apache CAS + Black Hawk Hot-LZ Dustoff)!
    const float RealDt = FMath::Clamp(GetWorld()->GetDeltaSeconds(), 0.001f, 0.1f);
    const FVector2D TargetFocus = (CaptureStage >= 2) ? FVector2D(-6.0, -0.5) : FVector2D(-0.5, 2.2);
    Focus = FMath::Vector2DInterpTo(Focus, TargetFocus, RealDt, 1.3f);
    Zoom = FMath::FInterpTo(Zoom, (CaptureStage >= 2) ? 0.168 : 0.135, RealDt, 1.2);
    CameraYawOffset += RealDt * 2.0;
    UpdateCamera(RealDt, false);

    if (CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
    {
        Capture(FString::Printf(TEXT("acct-%04d"), FrameIndex++));
        NextFrameCapture = CaptureTime + 0.08;
    }
    if (CaptureTime >= 18.5)
    {
        int32 WIA = 0, Evac = 0, KIA = 0, Cap = 0;
        bool bSeizing = false;
        GetUSAccountabilityTotals(WIA, Evac, KIA, Cap, bSeizing);
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_ACCOUNTABILITY_PROOF_DONE frames=%d t=%.2f wia=%d evac=%d kia=%d captured=%d"),
            FrameIndex, CaptureTime, WIA, Evac, KIA, Cap);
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

            // Also spawn a test Mk 19 Humvee at (-175, -62) firing long-range (~400 m tactical) at a far OPFOR target at (+25, -62)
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

void ARiverfrontController::RunGrenadeRPGProofCapture()
{
    // HUD-free cinematic showcase + quantitative proof of:
    //  Act 1 (0..8.5s):  Mk 19 40x53 mm Humvee burst -> spinning 3D SM_M430_40mm_Grenade + muzzle smoke + subtle vapor trail (NO fake 2D tracer!)
    //  Act 2 (8.5..16s): M203 40x46 mm US Infantry grenadiers -> spinning 3D SM_M406_40mm_Grenade + gold dome + subtle vapor trail
    //  Act 3 (16..26s):  Soviet-era Taliban RPG-7 graduated range inaccuracy across Short (~50m), Mid (~130m), and Long (~240m)!
    if (!Environment || !TacticalCamera)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (CaptureStage == 0)
    {
        if (IsSandboxMode())
        {
            Environment->SetSandboxGridVisible(false);
            Environment->ClearSandboxWalls();
            ClearAllSandboxUnits();

            // Natural scenic valley props
            Environment->AddSandboxCover(FVector2D(-54.0, 2.0), true, ERiverfrontCoverType::SandbagEmplacement, 1);
            Environment->AddSandboxCover(FVector2D(42.0, -4.0), true, ERiverfrontCoverType::SandbagEmplacement, -1);
            Environment->AddSandboxConcealment(FVector2D(-35.0, -20.0), true, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(15.0, 22.0), false, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(62.0, -22.0), true, ERiverfrontConcealmentType::WoodlandCopse);
            Environment->AddSandboxConcealment(FVector2D(-10.0, 14.0), true, ERiverfrontConcealmentType::TallGrass);
            Environment->AddSandboxConcealment(FVector2D(28.0, -14.0), false, ERiverfrontConcealmentType::DenseBrush);

            // Units:
            // [0] Mk19 Humvee at (-70, -8) facing East
            // [1] US Infantry M203 squad at (-60, 4) facing East
            // [2] OPFOR Target A (Short RPG ~52 m from OPFOR_RPG, ~110 m from US) at (5, -4)
            // [3] OPFOR RPG Team at (30, -4) firing West at:
            //       - US Short Target [4] at (4, -18)  -> ~56 m tactical
            //       - US Mid Target   [5] at (-36, -18) -> ~134 m tactical
            //       - US Long Target  [6] at (-90, -18) -> ~242 m tactical
            ARiverfrontUnit* Mk19 = SpawnSandboxUnit(ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied, FVector2D(-70.0, -6.0));
            ARiverfrontUnit* USInf = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-58.0, 4.0));
            ARiverfrontUnit* OpTarget = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(0.0, -2.0));
            ARiverfrontUnit* OpRPG = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(40.0, -18.0));
            ARiverfrontUnit* UsShort = SpawnSandboxUnit(ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied, FVector2D(14.0, -18.0));
            ARiverfrontUnit* UsMid = SpawnSandboxUnit(ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied, FVector2D(-26.0, -18.0));
            ARiverfrontUnit* UsLong = SpawnSandboxUnit(ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied, FVector2D(-82.0, -18.0));
            if (Mk19 && OpTarget) Mk19->OrderAttack(*OpTarget);
            if (USInf && OpTarget) USInf->OrderAttack(*OpTarget);
            (void)OpRPG;
            (void)UsShort;
            (void)UsMid;
            (void)UsLong;

            bSandboxAIEnabled = false;
            bOppositionAlerted = false;
            Selected = Mk19;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_GRENADE_RPG_PROOF_START"));
        }
        NextFrameCapture = 0.0;
        CaptureStage = 1;
        return;
    }

    auto GetUnitByIdx = [&](int32 Idx) -> ARiverfrontUnit*
    {
        return Units.IsValidIndex(Idx) ? Units[Idx] : nullptr;
    };
    ARiverfrontUnit* Mk19 = GetUnitByIdx(0);
    ARiverfrontUnit* USInf = GetUnitByIdx(1);
    ARiverfrontUnit* OpTarget = GetUnitByIdx(2);
    ARiverfrontUnit* OpRPG = GetUnitByIdx(3);
    ARiverfrontUnit* UsShort = GetUnitByIdx(4);
    ARiverfrontUnit* UsMid = GetUnitByIdx(5);
    ARiverfrontUnit* UsLong = GetUnitByIdx(6);

    // Smooth cinematic camera staging across all 3 acts
    FVector CamPos = FVector::ZeroVector;
    FVector CamLook = FVector::ZeroVector;
    if (CaptureTime < 8.5)
    {
        // Act 1: Close-3/4 behind Mk 19 Humvee (clearly visible in lower-left foreground!) following the 3D M430 arc + vapor ribbon!
        const double T = FMath::Clamp((CaptureTime - 1.8) / 5.5, 0.0, 1.0);
        CamPos = FMath::Lerp(FVector(-8150.0, -1450.0, 440.0), FVector(-5400.0, -1750.0, 820.0), T);
        CamLook = FMath::Lerp(FVector(-5600.0, -520.0, 420.0), FVector(-1400.0, -250.0, 420.0), T);
    }
    else if (CaptureTime < 16.0)
    {
        // Act 2: Close-3/4 over US M203 grenadiers -> watch spinning gold-dome 3D M406 grenades arc with pale vapor trails!
        const double T = FMath::Clamp((CaptureTime - 9.5) / 5.2, 0.0, 1.0);
        CamPos = FMath::Lerp(FVector(-6650.0, 1080.0, 480.0), FVector(-3900.0, 1450.0, 820.0), T);
        CamLook = FMath::Lerp(FVector(-4600.0, 220.0, 480.0), FVector(-800.0, -150.0, 380.0), T);
    }
    else
    {
        // Act 3: Elevated tactical side-angle showing Taliban RPG-7 firing at Short (52m), Mid (132m), and Long (244m) targets!
        const double T = FMath::Clamp((CaptureTime - 16.2) / 8.5, 0.0, 1.0);
        CamPos = FMath::Lerp(FVector(2800.0, -4600.0, 1750.0), FVector(-3600.0, -6800.0, 2950.0), T);
        CamLook = FMath::Lerp(FVector(1800.0, -1800.0, 240.0), FVector(-5400.0, -1800.0, 220.0), T);
    }
    TacticalCamera->SetActorLocationAndRotation(CamPos, (CamLook - CamPos).Rotation());

    // Scripted launches synchronized with camera beats (and statistical RPG sweep at short/mid/long ranges!)
    if (CaptureStage == 1 && CaptureTime >= 1.1 && Mk19 && OpTarget)
    {
        LaunchGrenade(*Mk19, *OpTarget, 0, Now, 4);
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 1.55 && Mk19 && OpTarget)
    {
        LaunchGrenade(*Mk19, *OpTarget, 0, Now, 4);
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 2.00 && Mk19 && OpTarget)
    {
        LaunchGrenade(*Mk19, *OpTarget, 0, Now, 4);
        CaptureStage = 4;
    }
    else if (CaptureStage == 4 && CaptureTime >= 2.45 && Mk19 && OpTarget)
    {
        LaunchGrenade(*Mk19, *OpTarget, 0, Now, 4);
        CaptureStage = 5;
    }
    else if (CaptureStage == 5 && CaptureTime >= 4.2 && Mk19 && OpTarget)
    {
        // Second tight Mk 19 burst mid-pan so both close muzzle departure and mid-flight 3D arc are super clear
        LaunchGrenade(*Mk19, *OpTarget, 0, Now, 4);
        CaptureStage = 6;
    }
    else if (CaptureStage == 6 && CaptureTime >= 4.65 && Mk19 && OpTarget)
    {
        LaunchGrenade(*Mk19, *OpTarget, 0, Now, 4);
        CaptureStage = 7;
    }
    else if (CaptureStage == 7 && CaptureTime >= 9.4 && USInf && OpTarget)
    {
        // Act 2: Alpha & Bravo M203 grenadiers fire spinning 3D M406 grenades!
        LaunchGrenade(*USInf, *OpTarget, 5, Now, 4);
        CaptureStage = 8;
    }
    else if (CaptureStage == 8 && CaptureTime >= 10.1 && USInf && OpTarget)
    {
        LaunchGrenade(*USInf, *OpTarget, 10, Now, 4);
        CaptureStage = 9;
    }
    else if (CaptureStage == 9 && CaptureTime >= 12.2 && USInf && OpTarget)
    {
        LaunchGrenade(*USInf, *OpTarget, 5, Now, 4);
        CaptureStage = 10;
    }
    else if (CaptureStage == 10 && CaptureTime >= 16.8 && OpRPG && UsShort)
    {
        // Act 3a: Short-range (~52 m) RPG-7 salvo (4 rounds for dispersion proof)
        LaunchGrenade(*OpRPG, *UsShort, 5, Now, 6);
        CaptureStage = 11;
    }
    else if (CaptureStage == 11 && CaptureTime >= 17.6 && OpRPG && UsShort)
    {
        LaunchGrenade(*OpRPG, *UsShort, 5, Now, 6);
        LaunchGrenade(*OpRPG, *UsShort, 5, Now, 6);
        CaptureStage = 12;
    }
    else if (CaptureStage == 12 && CaptureTime >= 19.6 && OpRPG && UsMid)
    {
        // Act 3b: Medium-range (~132 m) RPG-7 salvo (3 rounds)
        LaunchGrenade(*OpRPG, *UsMid, 5, Now, 6);
        CaptureStage = 13;
    }
    else if (CaptureStage == 13 && CaptureTime >= 20.4 && OpRPG && UsMid)
    {
        LaunchGrenade(*OpRPG, *UsMid, 5, Now, 6);
        LaunchGrenade(*OpRPG, *UsMid, 5, Now, 6);
        CaptureStage = 14;
    }
    else if (CaptureStage == 14 && CaptureTime >= 22.4 && OpRPG && UsLong)
    {
        // Act 3c: Long-range (~244 m) RPG-7 salvo (4 rounds — visually scattering wide/short/long!)
        LaunchGrenade(*OpRPG, *UsLong, 5, Now, 6);
        CaptureStage = 15;
    }
    else if (CaptureStage == 15 && CaptureTime >= 23.1 && OpRPG && UsLong)
    {
        LaunchGrenade(*OpRPG, *UsLong, 5, Now, 6);
        CaptureStage = 16;
    }
    else if (CaptureStage == 16 && CaptureTime >= 23.8 && OpRPG && UsLong)
    {
        LaunchGrenade(*OpRPG, *UsLong, 5, Now, 6);
        LaunchGrenade(*OpRPG, *UsLong, 5, Now, 6);
        CaptureStage = 17;
    }

    if (CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
    {
        Capture(FString::Printf(TEXT("grenrpg-%04d"), FrameIndex++));
        NextFrameCapture = CaptureTime + 0.099; // 10 fps synced 1:1 with mixed audio!
    }
    if (CaptureTime >= 26.2)
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_GRENADE_RPG_PROOF_DONE frames=%d t=%.2f"), FrameIndex, CaptureTime);
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 99;
    }
}

void ARiverfrontController::Run40mmTimingProofCapture()
{
    if (CaptureStage == 0)
    {
        if (IsSandboxMode() && Environment)
        {
            SetSandboxArenaSize(260.0);
            Environment->SetSandboxGridVisible(false);
            Environment->ClearSandboxWalls();
            ClearAllSandboxUnits();

            // 2 US infantry squads (4x M203) + 2 MK19 Humvees vs 4 spread-out OPFOR squads (~110-145 m tactical range)
            SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-26.0, -16.0));
            SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-26.0, 16.0));
            SpawnSandboxUnit(ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied, FVector2D(-34.0, -24.0));
            SpawnSandboxUnit(ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied, FVector2D(-34.0, 24.0));

            SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(28.0, -30.0));
            SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(34.0, -10.0));
            SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(34.0, 10.0));
            SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(28.0, 30.0));

            bSandboxAIEnabled = true;
            bOppositionAlerted = true;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_40MM_TIMING_PROOF_START units=%d"), Units.Num());
        }
        CaptureStage = 1;
        return;
    }

    if (CaptureTime >= 38.0)
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_40MM_TIMING_PROOF_DONE t=%.2f"), CaptureTime);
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

void ARiverfrontController::RunFogProofCapture()
{
    if (!Environment || !TacticalCamera)
    {
        return;
    }

    // Place a crisp horizon-level vista looking east across the populated Afghan valley so objects span
    // 35 m (clear foreground) -> 90..185 m (mid-fog LOD & shadow cull) -> 200..280 m (CPU culled & far-clipped)!
    auto SetVistaCamera = [&](double CamXMetres, double CamYMetres)
    {
        const double GroundZ = Environment->SurfaceZ(FVector2D(CamXMetres, CamYMetres));
        const FVector CamLoc(CamXMetres * Metre, CamYMetres * Metre, (GroundZ + 11.0) * Metre);
        const FRotator CamRot(-3.6, 4.5, 0.0);
        TacticalCamera->SetActorLocationAndRotation(CamLoc, CamRot);
        Focus = FVector2D(CamXMetres + 55.0, CamYMetres + 4.0);
    };

    if (CaptureStage == 0)
    {
        // Distribute additional units from near foreground (35 m) to deep far horizon (265 m)
        struct FFogSampleUnit { const TCHAR* Name; FVector2D Pos; ERiverfrontUnitType Type; ERiverfrontSide Side; };
        static const FFogSampleUnit Samples[] = {
            {TEXT("FOG_NEAR_1"), {-82.0, -8.0}, ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied},
            {TEXT("FOG_NEAR_2"), {-64.0, -1.0}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied},
            {TEXT("FOG_MID_1"), {-20.0, -7.0}, ERiverfrontUnitType::Armor, ERiverfrontSide::Allied},
            {TEXT("FOG_MID_2"), {20.0, -3.0}, ERiverfrontUnitType::Technical, ERiverfrontSide::Opfor},
            {TEXT("FOG_DEEP_1"), {54.0, -5.0}, ERiverfrontUnitType::Armor, ERiverfrontSide::Opfor},
            {TEXT("FOG_FAR_1"), {94.0, 0.0}, ERiverfrontUnitType::Armor, ERiverfrontSide::Opfor},
            {TEXT("FOG_FAR_2"), {118.0, -6.0}, ERiverfrontUnitType::Technical, ERiverfrontSide::Opfor},
            {TEXT("FOG_FAR_3"), {134.0, 4.0}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor},
        };
        for (const FFogSampleUnit& S : Samples)
        {
            if (ARiverfrontUnit* U = GetWorld()->SpawnActor<ARiverfrontUnit>())
            {
                U->Initialize(Environment, S.Name, S.Pos, S.Type, S.Side);
                Units.Add(U);
            }
        }
        bOppositionAlerted = false;
        bSandboxAIEnabled = false;

        // Warmup with baseline OFF so all shaders/PSOs & textures stream cleanly before frame 0
        FRiverfrontAtmosphericFogConfig OffCfg = Environment->GetAtmosphericFogConfig();
        OffCfg.bEnabled = false;
        Environment->ConfigureAtmosphericFog(OffCfg);
        bFogProofHideHUD = true;
        SetVistaCamera(-122.0, -9.0);
        UpdateAtmosphericDistanceCulling(GetWorld()->GetTimeSeconds());
        NextFrameCapture = CaptureTime + 2.20;
        CaptureStage = 1;
        return;
    }

    if (CaptureTime < NextFrameCapture || FScreenshotRequest::IsScreenshotRequested())
    {
        return;
    }

    auto LogStageStats = [&](const TCHAR* StageName)
    {
        UpdateAtmosphericDistanceCulling(GetWorld()->GetTimeSeconds());
        const FRiverfrontDistanceCullStats& St = LastDistanceCullStats;
        UE_LOG(LogTemp, Display,
            TEXT("RIVERFRONT_FOG_PROOF stage=%s enabled=%d mode=%d start=%.1fm end=%.1fm far_clip=%.1fm total=%d visible=%d culled=%d shadows_off=%d lod1=%d lod2=%d hism=%d"),
            StageName, St.bEnabled ? 1 : 0, static_cast<int32>(St.FalloffModel),
            St.FogStartMetres, St.FogEndMetres, St.FarClipMetres,
            St.TotalUnits, St.VisibleUnits, St.DistanceCulledUnits,
            St.ShadowsDisabledUnits, St.AnimLod1Units, St.AnimLod2Units, St.HismBatchesSynced);
    };

    // Odd stages capture the already-settled frame; even stages configure the next mode/camera & let TSR/motion vectors settle!
    if (CaptureStage == 1)
    {
        LogStageStats(TEXT("baseline_off"));
        Capture(TEXT("fog-0000-baseline-off"));
        NextFrameCapture = CaptureTime + 0.15;
        CaptureStage = 2;
    }
    else if (CaptureStage == 2)
    {
        FRiverfrontAtmosphericFogConfig Cfg = FRiverfrontAtmosphericFogConfig::ForBiome(ERiverfrontMapKind::AfghanVillage);
        Cfg.bEnabled = true;
        Cfg.FalloffModel = ERiverfrontFogFalloff::ExponentialSquared;
        Cfg.FogStartMetres = 75.0f;
        Cfg.FogEndMetres = 190.0f;
        Cfg.FarClipMarginMetres = 6.0f;
        Environment->ConfigureAtmosphericFog(Cfg);
        NextFrameCapture = CaptureTime + 0.45;
        CaptureStage = 3;
    }
    else if (CaptureStage == 3)
    {
        LogStageStats(TEXT("exp2"));
        Capture(TEXT("fog-0001-exp2"));
        NextFrameCapture = CaptureTime + 0.15;
        CaptureStage = 4;
    }
    else if (CaptureStage == 4)
    {
        FRiverfrontAtmosphericFogConfig Cfg = Environment->GetAtmosphericFogConfig();
        Cfg.FalloffModel = ERiverfrontFogFalloff::Linear;
        Environment->ConfigureAtmosphericFog(Cfg);
        NextFrameCapture = CaptureTime + 0.45;
        CaptureStage = 5;
    }
    else if (CaptureStage == 5)
    {
        LogStageStats(TEXT("linear"));
        Capture(TEXT("fog-0002-linear"));
        NextFrameCapture = CaptureTime + 0.15;
        CaptureStage = 6;
    }
    else if (CaptureStage == 6)
    {
        FRiverfrontAtmosphericFogConfig Cfg = Environment->GetAtmosphericFogConfig();
        Cfg.FalloffModel = ERiverfrontFogFalloff::Exponential;
        Environment->ConfigureAtmosphericFog(Cfg);
        NextFrameCapture = CaptureTime + 0.45;
        CaptureStage = 7;
    }
    else if (CaptureStage == 7)
    {
        LogStageStats(TEXT("exp"));
        Capture(TEXT("fog-0003-exp"));
        NextFrameCapture = CaptureTime + 0.15;
        CaptureStage = 8;
    }
    else if (CaptureStage == 8)
    {
        // Advance camera +55 m forward under Exp2 to prove zero pop-in as culled units enter from behind fog
        FRiverfrontAtmosphericFogConfig Cfg = Environment->GetAtmosphericFogConfig();
        Cfg.FalloffModel = ERiverfrontFogFalloff::ExponentialSquared;
        Environment->ConfigureAtmosphericFog(Cfg);
        SetVistaCamera(-67.0, -7.0);
        NextFrameCapture = CaptureTime + 0.55;
        CaptureStage = 9;
    }
    else if (CaptureStage == 9)
    {
        LogStageStats(TEXT("exp2_advance"));
        Capture(TEXT("fog-0004-exp2-advance"));
        NextFrameCapture = CaptureTime + 0.15;
        CaptureStage = 10;
    }
    else if (CaptureStage == 10)
    {
        // Translucent M18 smoke cloud + full tactical HUD UI composited cleanly over fogged horizon!
        SetVistaCamera(-122.0, -9.0);
        bFogProofHideHUD = false;
        const FVector2D SmokePos(-76.0, -7.0);
        const FVector SmokeWorld(SmokePos.X * Metre, SmokePos.Y * Metre, Environment->SurfaceZ(SmokePos) * Metre + 25.0);
        if (ARiverfrontSmokeCloud* Smoke = GetWorld()->SpawnActor<ARiverfrontSmokeCloud>(SmokeWorld, FRotator::ZeroRotator))
        {
            Smoke->Initialize(Environment, SmokeWorld, FVector2D(1.0, 0.0));
        }
        Notice = TEXT("Atmospheric Fog Active: Exp2 | Start 75m | End 190m | FarClip 196m | CPU & Frustum Culling ON");
        NextFrameCapture = CaptureTime + 1.80;
        CaptureStage = 11;
    }
    else if (CaptureStage == 11)
    {
        LogStageStats(TEXT("translucent_and_ui"));
        Capture(TEXT("fog-0005-translucent-ui"));
        NextFrameCapture = CaptureTime + 0.30;
        CaptureStage = 12;
    }
    else if (CaptureStage == 12)
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FOG_PROOF_DONE"));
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
    if (bCaptureFogProof)
    {
        RunFogProofCapture();
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("RiverfrontMultiSelectProof")) && Environment && TacticalCamera)
    {
        static int32 MSStage = 0;
        static double MSStart = -1.0;
        if (MSStage == 0)
        {
            MSStart = CaptureTime;
            bSandboxAIEnabled = false;
            bOppositionAlerted = false;
            TArray<ARiverfrontUnit*> AlliedUnits;
            for (ARiverfrontUnit* U : Units)
            {
                if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && !U->IsAIControlledAsset() && !U->IsEmbarked())
                {
                    AlliedUnits.Add(U);
                }
            }
            if (AlliedUnits.Num() < 2)
            {
                if (ARiverfrontUnit* SqA = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-34.0, 14.0)))
                {
                    AlliedUnits.AddUnique(SqA);
                }
                if (ARiverfrontUnit* SqB = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-22.0, 22.0)))
                {
                    AlliedUnits.AddUnique(SqB);
                }
            }
            CaptureDirectory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Captures/MultiSelect"));
            IFileManager::Get().MakeDirectory(*CaptureDirectory, true);
            MSStage = 1;
            return;
        }
        const double Elapsed = CaptureTime - MSStart;
        if (Elapsed < 4.0)
        {
            return;
        }
        if (MSStage == 1)
        {
            FVector2D MinP(1e9, 1e9), MaxP(-1e9, -1e9);
            int32 FoundPts = 0;
            for (ARiverfrontUnit* U : Units)
            {
                if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && !U->IsAIControlledAsset() && !U->IsEmbarked())
                {
                    FVector2D SP;
                    if (ProjectWorldLocationToScreen(U->MarkerPosition(), SP))
                    {
                        MinP.X = FMath::Min(MinP.X, SP.X - 65.0);
                        MinP.Y = FMath::Min(MinP.Y, SP.Y - 65.0);
                        MaxP.X = FMath::Max(MaxP.X, SP.X + 65.0);
                        MaxP.Y = FMath::Max(MaxP.Y, SP.Y + 65.0);
                        ++FoundPts;
                    }
                }
            }
            if (FoundPts > 0)
            {
                bDraggingSelection = true;
                bDragBoxActive = true;
                DragStartScreen = MinP;
                DragCurrentScreen = MaxP;
            }
            MSStage = 2;
            return;
        }
        if (Elapsed < 4.3)
        {
            return;
        }
        if (MSStage == 2)
        {
            Capture(TEXT("multiselect-box"));
            // Execute the real EndSelectionDrag box-capture path using DragStartScreen/DragCurrentScreen
            TArray<ARiverfrontUnit*> BoxCaptured;
            const FBox2D Box(DragStartScreen, DragCurrentScreen);
            for (ARiverfrontUnit* U : Units)
            {
                if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && !U->IsAIControlledAsset() && !U->IsEmbarked())
                {
                    FVector2D Pt;
                    if (ProjectWorldLocationToScreen(U->MarkerPosition(), Pt) && Box.IsInsideOrOn(Pt))
                    {
                        BoxCaptured.Add(U);
                    }
                }
            }
            bDraggingSelection = false;
            bDragBoxActive = false;
            SetMultiSelection(BoxCaptured);
            IssueMove(FVector2D(-14.0, 16.0));
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MULTI_SELECT_PROOF selected=%d"), SelectedUnits.Num());
            MSStage = 3;
            return;
        }
        if (Elapsed < 6.0)
        {
            return;
        }
        Capture(TEXT("multiselect-hud"));
        FGenericPlatformMisc::RequestExit(false);
        return;
    }
    if (bCaptureTerrainProof)
    {
        RunTerrainProofCapture();
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("RiverfrontFourFaceCoverProof")) && Environment && TacticalCamera)
    {
        static int32 FFStage = 0;
        static double FFStart = -1.0;
        static FVector2D FFTreeSpot(-12.0, 36.0);
        static FVector2D FFT72Spot(-10.1, 29.4);
        static TWeakObjectPtr<ARiverfrontUnit> FFSquadT72;
        static TWeakObjectPtr<ARiverfrontUnit> FFSquadTrees;
        static TWeakObjectPtr<ARiverfrontUnit> FFOpfor;
        if (FFStage == 0)
        {
            FFStart = CaptureTime;
            bHudCollapsed = true;
            bSandboxAIEnabled = false;
            bOppositionAlerted = false;
            bEncounterEnded = false;
            const FVector2D ThreatUpRoad(1.0, 0.0);

            struct FProbe { const TCHAR* Name; FVector2D Query; };
            const FProbe Probes[] = {
                {TEXT("Rubble_MinusX"), FVector2D(-18.0, 16.0)},
                {TEXT("Hilux_MinusX"),  FVector2D(7.2, 19.6)},
                {TEXT("T72_MinusX"),    FVector2D(-10.6, 29.4)},
                {TEXT("BMP2_MinusX"),   FVector2D(-76.5, 15.6)},
            };
            int32 WallPass = 0, HoverPass = 0;
            for (const FProbe& P : Probes)
            {
                FBox2D Bar;
                FVector2D SC, SN, AL;
                double WL = 0.0;
                const bool bWallOk = Environment->FindCoverWallNear(P.Query, ThreatUpRoad, Bar, SC, SN, AL, WL);
                if (bWallOk) ++WallPass;
                FVector2D HC, HA, HN;
                double HL = 0.0;
                ERiverfrontHoverCoverKind HK = ERiverfrontHoverCoverKind::None;
                const bool bHoverOk = Environment->FindHoverCoverNear(P.Query, ThreatUpRoad, P.Query - FVector2D(4.0, 0.0), HC, HA, HN, HL, HK);
                if (bHoverOk && HK == ERiverfrontHoverCoverKind::LowCover && HN.X < -0.5) ++HoverPass;
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FOURFACE_COVER_PROOF probe=%s wall_ok=%d wall_len=%.2f wall_n=(%.2f,%.2f) wall_pos=(%.1f,%.1f) hover_ok=%d hover_kind=%d hover_n=(%.2f,%.2f) hover_pos=(%.1f,%.1f)"),
                    P.Name, bWallOk ? 1 : 0, WL, SN.X, SN.Y, SC.X, SC.Y, bHoverOk ? 1 : 0, static_cast<int32>(HK), HN.X, HN.Y, HC.X, HC.Y);
                if (FCString::Strcmp(P.Name, TEXT("T72_MinusX")) == 0 && bWallOk)
                {
                    FFT72Spot = SC;
                }
            }

            // Probe a harvested tree grove cleanly separated from ALPHA-T72 (X in [-28, -14], Y in [33, 46])
            bool bFoundTreeHover = false;
            FVector2D TreeHoverCenter(-26.5, 35.3);
            double BestTreeDist = 1e9;
            for (double X = -28.0; X <= -14.0; X += 2.0)
            {
                for (double Y = 33.0; Y <= 46.0; Y += 2.0)
                {
                    FVector2D HC, HA, HN;
                    double HL = 0.0;
                    ERiverfrontHoverCoverKind HK = ERiverfrontHoverCoverKind::None;
                    const FVector2D Q(X, Y);
                    if (Environment->FindHoverCoverNear(Q, ThreatUpRoad, FVector2D(-32.0, 35.0), HC, HA, HN, HL, HK)
                        && HK == ERiverfrontHoverCoverKind::TreeLine)
                    {
                        const double D = FVector2D::Distance(Q, FVector2D(-26.0, 35.0));
                        if (D < BestTreeDist)
                        {
                            BestTreeDist = D;
                            TreeHoverCenter = HC;
                            bFoundTreeHover = true;
                            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FOURFACE_COVER_PROOF tree_cand=(%.1f,%.1f) len=%.2f n=(%.2f,%.2f) center=(%.1f,%.1f)"),
                                Q.X, Q.Y, HL, HN.X, HN.Y, HC.X, HC.Y);
                        }
                    }
                }
            }
            FFTreeSpot = TreeHoverCenter;
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FOURFACE_COVER_PROOF summary wall_pass=%d/4 hover_pass=%d/4 tree_hover_ok=%d tree_center=(%.1f,%.1f)"),
                WallPass, HoverPass, bFoundTreeHover ? 1 : 0, FFTreeSpot.X, FFTreeSpot.Y);

            // Spawn clean test units: Taliban up the road along +X, US squad behind T-72 -X rear, US squad behind tree grove!
            for (ARiverfrontUnit* U : Units)
            {
                if (U)
                {
                    U->SetActorHiddenInGame(true);
                    U->SetActorEnableCollision(false);
                    U->SetActorTickEnabled(false);
                }
            }
            if (ARiverfrontUnit* Op = GetWorld()->SpawnActor<ARiverfrontUnit>(FVector::ZeroVector, FRotator::ZeroRotator))
            {
                Op->Initialize(Environment, TEXT("OPFOR-ROAD"), FVector2D(26.0, 24.0), ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor);
                FFOpfor = Op;
                Units.Add(Op);
            }
            if (ARiverfrontUnit* Sq1 = GetWorld()->SpawnActor<ARiverfrontUnit>(FVector::ZeroVector, FRotator::ZeroRotator))
            {
                Sq1->Initialize(Environment, TEXT("ALPHA-T72"), FFT72Spot, ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied);
                Sq1->OrderMoveToCover(FFT72Spot, ThreatUpRoad, false);
                FFSquadT72 = Sq1;
                Units.Add(Sq1);
            }
            if (ARiverfrontUnit* Sq2 = GetWorld()->SpawnActor<ARiverfrontUnit>(FVector::ZeroVector, FRotator::ZeroRotator))
            {
                Sq2->Initialize(Environment, TEXT("BRAVO-TREES"), FFTreeSpot, ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied);
                Sq2->OrderMoveToCover(FFTreeSpot, ThreatUpRoad, true);
                FFSquadTrees = Sq2;
                Units.Add(Sq2);
            }
            CaptureDirectory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Captures/FourFaceCover"));
            IFileManager::Get().MakeDirectory(*CaptureDirectory, true);
            FFStage = 1;
            return;
        }
        const double Elapsed = CaptureTime - FFStart;
        if (Elapsed < 6.0)
        {
            const FVector CamPos(FFT72Spot.X * 100.0 - 1100.0, FFT72Spot.Y * 100.0 + 450.0, Environment->SurfaceZ(FFT72Spot) * 100.0 + 520.0);
            const FVector LookAt(FFT72Spot.X * 100.0 + 250.0, FFT72Spot.Y * 100.0, Environment->SurfaceZ(FFT72Spot) * 100.0 + 90.0);
            TacticalCamera->SetActorLocationAndRotation(CamPos, (LookAt - CamPos).Rotation());
            return;
        }
        if (FFStage == 1)
        {
            Capture(TEXT("fourface-t72"));
            if (FFSquadTrees.IsValid() && FFOpfor.IsValid())
            {
                FFSquadTrees->OrderAttack(*FFOpfor);
            }
            FFStage = 2;
            return;
        }
        if (Elapsed < 10.2)
        {
            // Wide angle of all 4 trees in the grove during active engagement against OPFOR-ROAD
            const FVector CamPos(FFTreeSpot.X * 100.0 - 1080.0, FFTreeSpot.Y * 100.0 + 680.0, Environment->SurfaceZ(FFTreeSpot) * 100.0 + 460.0);
            const FVector LookAt(FFTreeSpot.X * 100.0 + 260.0, FFTreeSpot.Y * 100.0 - 60.0, Environment->SurfaceZ(FFTreeSpot) * 100.0 + 110.0);
            TacticalCamera->SetActorLocationAndRotation(CamPos, (LookAt - CamPos).Rotation());
            return;
        }
        if (FFStage == 2)
        {
            Capture(TEXT("fourface-trees"));
            FFStage = 3;
            return;
        }
        if (Elapsed < 12.2)
        {
            // Tight close-up on the nearest living BRAVO-TREES soldier tucked right up against a broadleaf trunk!
            FVector CloseLook(FFTreeSpot.X * 100.0, FFTreeSpot.Y * 100.0, Environment->SurfaceZ(FFTreeSpot) * 100.0 + 115.0);
            if (FFSquadTrees.IsValid())
            {
                const FVector2D SPos = FFSquadTrees->GetSoldierWorldPos2D(0);
                CloseLook = FVector(SPos.X * 100.0 + 35.0, SPos.Y * 100.0, Environment->SurfaceZ(SPos) * 100.0 + 108.0);
            }
            const FVector CamPos = CloseLook + FVector(-340.0, 290.0, 125.0);
            TacticalCamera->SetActorLocationAndRotation(CamPos, (CloseLook - CamPos).Rotation());
            return;
        }
        if (FFStage == 3)
        {
            Capture(TEXT("fourface-trees-closeup"));
            FFStage = 4;
            return;
        }
        if (Elapsed < 13.5)
        {
            return;
        }
        if (FFSquadT72.IsValid() && FFSquadTrees.IsValid())
        {
            const FIntVector P1 = FFSquadT72->CountCombatPoses();
            const FIntVector P2 = FFSquadTrees->CountCombatPoses();
            int32 TreeSoldiers = 0;
            const FVector2D EnemyPos = FFOpfor.IsValid() ? FFOpfor->GetGroundPosition() : FVector2D(26.0, 24.0);
            for (int32 S = 0; S < FFSquadTrees->GetSoldierCount(); ++S)
            {
                if (FFSquadTrees->IsSoldierDown(S)) continue;
                const FVector2D SP = FFSquadTrees->GetSoldierWorldPos2D(S);
                ERiverfrontCoverType CovType = ERiverfrontCoverType::TreeTrunk;
                float SmallMult = 1.0f, BlastMult = 1.0f;
                if (Environment->EvaluateCover(SP, EnemyPos, CovType, SmallMult, BlastMult))
                {
                    ++TreeSoldiers;
                }
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_FOURFACE_COVER_PROOF tree_cover_soldiers=%d/%d poses_t72=(cover=%d,conceal=%d,prone=%d) poses_trees=(cover=%d,conceal=%d,prone=%d)"),
                TreeSoldiers, FFSquadTrees->GetSoldierCount(), P1.X, P1.Y, P1.Z, P2.X, P2.Y, P2.Z);
        }
        FGenericPlatformMisc::RequestExit(false);
        return;
    }
    if (bCapture40mmTimingProof)
    {
        Run40mmTimingProofCapture();
        return;
    }
    if (bCaptureGrenadeRPGProof)
    {
        RunGrenadeRPGProofCapture();
        return;
    }
    if (bCaptureCASQRFProof)
    {
        RunCASQRFProofCapture();
        return;
    }
    if (bCaptureAccountabilityProof)
    {
        RunAccountabilityProofCapture();
        return;
    }
    if (bCaptureProgressDemo)
    {
        RunProgressDemoCapture();
        return;
    }
    if (bCaptureCoverDemo)
    {
        RunCoverDemoCapture();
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
    if (bCaptureEdgeCaseProof)
    {
        RunEdgeCaseProofCapture();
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
    if (bCaptureVault)
    {
        RunVaultCapture();
        return;
    }
    if (bCaptureWeaponStance)
    {
        RunWeaponStanceCapture();
        return;
    }
    if (bCaptureGunfire)
    {
        RunGunfireCapture();
        return;
    }
    if (bCaptureFluidMove)
    {
        RunFluidMoveCapture();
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
    if (bCaptureInjury)
    {
        RunInjuryCapture();
        return;
    }
    if (bCaptureBound)
    {
        RunBoundCapture();
        return;
    }
    if (bCaptureSandbox)
    {
        RunSandboxCapture();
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
    if (bCaptureBlackHawk)
    {
        RunBlackHawkCapture();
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

void ARiverfrontHUD::Text(const FString& Value, FVector2D Point, FLinearColor Color, float Scale, bool bCentered)
{
    FCanvasTextItem Item(Point, FText::FromString(Value), GEngine->GetSmallFont(), Color);
    Item.Scale = FVector2D(Scale, Scale);
    Item.bCentreX = bCentered;
    Item.EnableShadow(FLinearColor(0.01f, 0.018f, 0.018f, 0.92f));
    Canvas->DrawItem(Item);
}

void ARiverfrontHUD::DrawBoardMenu(const ARiverfrontController& Controller)
{
    const double Width = Canvas->ClipX;
    const double Height = Canvas->ClipY;
    DrawRect(FLinearColor(0.015f, 0.025f, 0.028f, 1.0f), 0.0f, 0.0f, Width, Height);

    const FBox2D FirstCard = BoardMenuCardBounds(Width, Height, 0);
    const double HeaderY = FMath::Max(44.0, FirstCard.Min.Y - 92.0);
    Text(TEXT("MODERN COMBAT RTS"), {Width * 0.5, HeaderY}, Pale, 2.0f, true);
    Text(TEXT("SELECT DEPLOYMENT BOARD"), {Width * 0.5, HeaderY + 38.0}, Cyan, 1.05f, true);

    const int32 HoveredIndex = Controller.HoveredBoardMenuIndex();
    for (int32 I = 0; I < UE_ARRAY_COUNT(BoardMenuOptions); ++I)
    {
        const FRiverfrontBoardOption& Option = BoardMenuOptions[I];
        const FBox2D Card = BoardMenuCardBounds(Width, Height, I);
        const bool bHovered = (I == HoveredIndex);
        const FLinearColor Bg = bHovered
            ? FLinearColor(0.075f, 0.16f, 0.17f, 0.99f)
            : Slate;
        const FLinearColor Accent = bHovered
            ? Cyan
            : (I >= 2 ? Warm : Muted);

        DrawRect(Bg, Card.Min.X, Card.Min.Y, Card.GetSize().X, Card.GetSize().Y);
        DrawRect(Accent, Card.Min.X, Card.Min.Y, 3.5f, Card.GetSize().Y);
        if (bHovered)
        {
            DrawRect(Cyan, Card.Min.X, Card.Min.Y, Card.GetSize().X, 1.0f);
            DrawRect(Cyan, Card.Min.X, Card.Max.Y - 1.0, Card.GetSize().X, 1.0f);
        }

        Text(Option.Title, {Card.Min.X + 20.0, Card.Min.Y + 14.0}, Pale, 1.38f, false);
        Text(Option.Tag, {Card.Max.X - 20.0 - FString(Option.Tag).Len() * 7.2, Card.Min.Y + 16.0}, Accent, 0.95f, false);
        Text(Option.Description, {Card.Min.X + 20.0, Card.Min.Y + 46.0}, Muted, 0.95f, false);
    }

    const FBox2D ExitBtn = BoardMenuExitBounds(Width, Height);
    const bool bExitHover = Controller.IsBoardMenuExitHovered();
    DrawRect(bExitHover ? FLinearColor(0.075f, 0.13f, 0.14f, 0.99f) : Slate,
        ExitBtn.Min.X, ExitBtn.Min.Y, ExitBtn.GetSize().X, ExitBtn.GetSize().Y);
    DrawRect(bExitHover ? Cyan : Muted, ExitBtn.Min.X, ExitBtn.Min.Y, 2.5f, ExitBtn.GetSize().Y);
    Text(TEXT("EXIT"), {ExitBtn.GetCenter().X, ExitBtn.Min.Y + 10.0}, Pale, 1.12f, true);
}

void ARiverfrontHUD::DrawHUD()
{
    Super::DrawHUD();
    const ARiverfrontController* Controller = Cast<ARiverfrontController>(GetOwningPlayerController());
    if (!Canvas || !Controller)
    {
        return;
    }
    if (Controller->IsBoardMenuOpen())
    {
        DrawBoardMenu(*Controller);
        return;
    }
    if (!Controller->IsSandboxMode() && Controller->GetUnits().IsEmpty())
    {
        return;
    }
    if (Controller->IsProgressDemoCapture() || Controller->IsCQCShowcaseCapture()
        || Controller->IsCASQRFProofCapture() || Controller->IsGrenadeRPGProofCapture()
        || Controller->IsTerrainProofCapture() || Controller->IsFogProofHUDHidden())
    {
        // Pure HUD-free showcase: render world tracers/arcs only, zero UI panels/bars/text!
        DrawShotEffects(*Controller);
        return;
    }
    if (Controller->IsHudCollapsed())
    {
        DrawShotEffects(*Controller);
        if (Canvas->ClipX > 114 && Canvas->ClipY > 44)
        {
            const FBox2D ToggleBtn = HudToggleButtonBounds(Canvas->ClipX, true);
            const bool bHover = Controller->IsHudToggleButtonHovered();
            DrawRect(bHover ? FLinearColor(0.075f, 0.16f, 0.17f, 0.96f) : FLinearColor(0.025f, 0.042f, 0.045f, 0.72f),
                ToggleBtn.Min.X, ToggleBtn.Min.Y, ToggleBtn.GetSize().X, ToggleBtn.GetSize().Y);
            DrawRect(bHover ? Cyan : Muted, ToggleBtn.Min.X, ToggleBtn.Min.Y, 2.0f, ToggleBtn.GetSize().Y);
            Text(TEXT("Show HUD"), {ToggleBtn.GetCenter().X, ToggleBtn.Min.Y + 6.0}, Pale, 1.02f, true);
        }
        return;
    }
    if (Controller->IsOperationalMapOpen())
    {
        DrawOperational(*Controller);
    }
    else
    {
        DrawTactical(*Controller);
    }

    if (Canvas->ClipX > 349 && Canvas->ClipY > 107)
    {
        const FBox2D ToggleBtn = HudToggleButtonBounds(Canvas->ClipX, false);
        const bool bToggleHover = Controller->IsHudToggleButtonHovered();
        DrawRect(bToggleHover ? FLinearColor(0.075f, 0.16f, 0.17f, 0.99f) : Slate,
            ToggleBtn.Min.X, ToggleBtn.Min.Y, ToggleBtn.GetSize().X, ToggleBtn.GetSize().Y);
        DrawRect(bToggleHover ? Cyan : Muted, ToggleBtn.Min.X, ToggleBtn.Min.Y, 2.0f, ToggleBtn.GetSize().Y);
        Text(TEXT("Hide HUD"), {ToggleBtn.GetCenter().X, ToggleBtn.Min.Y + 7.0}, Pale, 1.04f, true);
    }
    if (Canvas->ClipX > 227 && Canvas->ClipY > 107)
    {
        const FBox2D SwitchBtn = MapSwitchButtonBounds(Canvas->ClipX);
        const bool bSwitchHover = Controller->IsMapSwitchButtonHovered();
        DrawRect(bSwitchHover ? FLinearColor(0.075f, 0.16f, 0.17f, 0.99f) : Slate,
            SwitchBtn.Min.X, SwitchBtn.Min.Y, SwitchBtn.GetSize().X, SwitchBtn.GetSize().Y);
        DrawRect(bSwitchHover ? Cyan : Warm, SwitchBtn.Min.X, SwitchBtn.Min.Y, 2.0f, SwitchBtn.GetSize().Y);
        Text(TEXT("Boards"),
            {SwitchBtn.GetCenter().X, SwitchBtn.Min.Y + 7.0}, Pale, 1.06f, true);
    }
    if (Canvas->ClipX > 105 && Canvas->ClipY > 107)
    {
        const FBox2D Button = ExitButtonBounds(Canvas->ClipX);
        const bool bHovered = Controller->IsExitButtonHovered();
        DrawRect(bHovered ? FLinearColor(0.075f, 0.13f, 0.14f, 0.99f) : Slate,
            Button.Min.X, Button.Min.Y, Button.GetSize().X, Button.GetSize().Y);
        DrawRect(bHovered ? Cyan : Muted, Button.Min.X, Button.Min.Y, 2.0f, Button.GetSize().Y);
        Text(TEXT("Exit"), {Button.GetCenter().X, Button.Min.Y + 7.0}, Pale, 1.10f, true);
    }
}

void ARiverfrontHUD::EnsureUnitIconsLoaded()
{
    if (bUnitIconsLoaded)
    {
        return;
    }
    bUnitIconsLoaded = true;
    static const TCHAR* IconKeys[] = {
        TEXT("US_Infantry"),
        TEXT("US_Armor"),
        TEXT("US_Humvee"),
        TEXT("US_Mortar"),
        TEXT("US_BlackHawk"),
        TEXT("US_Casevac"),
        TEXT("US_Apache"),
        TEXT("OPFOR_Infantry"),
        TEXT("OPFOR_Armor"),
        TEXT("OPFOR_DShK"),
        TEXT("OPFOR_Technical"),
    };
    for (const TCHAR* Key : IconKeys)
    {
        const FString AssetPath = FString::Printf(TEXT("/Game/Riverfront/UI/Icons/T_Icon_%s.T_Icon_%s"), Key, Key);
        if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *AssetPath))
        {
            UnitIconTextures.Add(FName(Key), Tex);
        }
    }
}

UTexture2D* ARiverfrontHUD::ResolveUnitIcon(const ARiverfrontUnit& Unit) const
{
    const bool bOpfor = Unit.GetSide() == ERiverfrontSide::Opfor;
    FName Key = NAME_None;
    switch (Unit.GetUnitType())
    {
    case ERiverfrontUnitType::Infantry:
        Key = bOpfor ? FName(TEXT("OPFOR_Infantry")) : FName(TEXT("US_Infantry"));
        break;
    case ERiverfrontUnitType::Armor:
        Key = bOpfor ? FName(TEXT("OPFOR_Armor")) : FName(TEXT("US_Armor"));
        break;
    case ERiverfrontUnitType::Humvee:
        Key = FName(TEXT("US_Humvee"));
        break;
    case ERiverfrontUnitType::Mortar:
        Key = FName(TEXT("US_Mortar"));
        break;
    case ERiverfrontUnitType::BlackHawk:
        Key = Unit.IsOnCasevacMission() ? FName(TEXT("US_Casevac")) : FName(TEXT("US_BlackHawk"));
        break;
    case ERiverfrontUnitType::Apache:
        Key = FName(TEXT("US_Apache"));
        break;
    case ERiverfrontUnitType::DShK:
        Key = FName(TEXT("OPFOR_DShK"));
        break;
    case ERiverfrontUnitType::Technical:
        Key = FName(TEXT("OPFOR_Technical"));
        break;
    default:
        Key = bOpfor ? FName(TEXT("OPFOR_Infantry")) : FName(TEXT("US_Infantry"));
        break;
    }
    if (const TObjectPtr<UTexture2D>* Found = UnitIconTextures.Find(Key))
    {
        return Found->Get();
    }
    return nullptr;
}

void ARiverfrontHUD::DrawUnitIconBadge(const ARiverfrontUnit& Unit, FVector2D Center, float Size,
    bool bSelected, bool bAttackTarget, float PulseTime)
{
    UTexture2D* Icon = ResolveUnitIcon(Unit);
    const float Half = Size * 0.5f;
    if (Icon && Icon->GetResource())
    {
        DrawTexture(Icon, Center.X - Half, Center.Y - Half, Size, Size, 0.0f, 0.0f, 1.0f, 1.0f,
            FLinearColor::White, BLEND_Translucent);
    }
    else
    {
        const bool bEnemy = Unit.GetSide() == ERiverfrontSide::Opfor;
        const FLinearColor FallbackCol = bEnemy ? FLinearColor(1.0f, 0.34f, 0.28f, 1.0f)
            : (bSelected ? Cyan : FLinearColor(0.42f, 0.72f, 0.97f, 1.0f));
        const float D = FMath::Max(5.0f, Size * 0.22f);
        DrawLine(Center.X - D, Center.Y, Center.X, Center.Y + D, FallbackCol, 1.8f);
        DrawLine(Center.X, Center.Y + D, Center.X + D, Center.Y, FallbackCol, 1.8f);
        DrawLine(Center.X + D, Center.Y, Center.X, Center.Y - D, FallbackCol, 1.8f);
        DrawLine(Center.X, Center.Y - D, Center.X - D, Center.Y, FallbackCol, 1.8f);
    }

    if (bSelected)
    {
        const float R = Half + 2.0f;
        const float L = FMath::Max(6.0f, Size * 0.22f);
        const float T = 2.0f;
        const FLinearColor Col(0.24f, 0.96f, 0.92f, 0.98f);
        // Top-left
        DrawLine(Center.X - R, Center.Y - R, Center.X - R + L, Center.Y - R, Col, T);
        DrawLine(Center.X - R, Center.Y - R, Center.X - R, Center.Y - R + L, Col, T);
        // Top-right
        DrawLine(Center.X + R, Center.Y - R, Center.X + R - L, Center.Y - R, Col, T);
        DrawLine(Center.X + R, Center.Y - R, Center.X + R, Center.Y - R + L, Col, T);
        // Bottom-left
        DrawLine(Center.X - R, Center.Y + R, Center.X - R + L, Center.Y + R, Col, T);
        DrawLine(Center.X - R, Center.Y + R, Center.X - R, Center.Y + R - L, Col, T);
        // Bottom-right
        DrawLine(Center.X + R, Center.Y + R, Center.X + R - L, Center.Y + R, Col, T);
        DrawLine(Center.X + R, Center.Y + R, Center.X + R, Center.Y + R - L, Col, T);
    }
    else if (bAttackTarget)
    {
        const float Pulse = 0.5f + 0.5f * FMath::Sin(PulseTime * 8.0f);
        const float R = Half + 2.0f + Pulse * 2.5f;
        const float L = FMath::Max(6.0f, Size * 0.22f);
        const float T = 2.0f;
        const FLinearColor Col = FMath::Lerp(FLinearColor(1.0f, 0.26f, 0.20f, 0.95f),
            FLinearColor(1.0f, 0.72f, 0.22f, 1.0f), Pulse);
        DrawLine(Center.X - R, Center.Y - R, Center.X - R + L, Center.Y - R, Col, T);
        DrawLine(Center.X - R, Center.Y - R, Center.X - R, Center.Y - R + L, Col, T);
        DrawLine(Center.X + R, Center.Y - R, Center.X + R - L, Center.Y - R, Col, T);
        DrawLine(Center.X + R, Center.Y - R, Center.X + R, Center.Y - R + L, Col, T);
        DrawLine(Center.X - R, Center.Y + R, Center.X - R + L, Center.Y + R, Col, T);
        DrawLine(Center.X - R, Center.Y + R, Center.X - R, Center.Y + R - L, Col, T);
        DrawLine(Center.X + R, Center.Y + R, Center.X + R - L, Center.Y + R, Col, T);
        DrawLine(Center.X + R, Center.Y + R, Center.X + R, Center.Y + R - L, Col, T);
        // Subtle reticle midpoint ticks
        const float Tick = 4.0f;
        DrawLine(Center.X - R - Tick * 0.4f, Center.Y, Center.X - R + Tick, Center.Y, Col, 1.6f);
        DrawLine(Center.X + R + Tick * 0.4f, Center.Y, Center.X + R - Tick, Center.Y, Col, 1.6f);
        DrawLine(Center.X, Center.Y - R - Tick * 0.4f, Center.X, Center.Y - R + Tick, Col, 1.6f);
        DrawLine(Center.X, Center.Y + R + Tick * 0.4f, Center.X, Center.Y + R - Tick, Col, 1.6f);
    }
}

void ARiverfrontHUD::DrawTactical(const ARiverfrontController& Controller)
{
    EnsureUnitIconsLoaded();
    constexpr float BarWidth = 34.0f;
    const FLinearColor Allied(0.42f, 0.72f, 0.97f, 1.0f);
    const FLinearColor Opfor(1.0f, 0.34f, 0.28f, 1.0f);
    const ARiverfrontUnit* SelectedUnit = Controller.GetSelected();
    const ARiverfrontUnit* AttackTarget = SelectedUnit ? SelectedUnit->GetAttackTarget() : nullptr;

    DrawShotEffects(Controller);

    for (const ARiverfrontUnit* Unit : Controller.GetUnits())
    {
        if (!Unit || Unit->IsDistanceCulled())
        {
            continue;
        }
        FVector2D Reserve;
        if (Unit->IsAlive() && Unit->IsMortarSplit() &&
            Controller.ProjectWorldLocationToScreen(Unit->MortarReserveMarker(), Reserve) &&
            Reserve.X >= 45 && Reserve.Y >= 22 && Reserve.X <= Canvas->ClipX - 45 && Reserve.Y <= Canvas->ClipY - 22)
        {
            Text(TEXT("RESERVE TEAM"), Reserve, Allied, .9f, true);
        }
        FVector2D Point;
        const double HudNow = GetWorld()->GetTimeSeconds();
        if (!Unit->IsAlive())
        {
            if (Unit->IsInfantry() && Unit->GetSide() == ERiverfrontSide::Allied)
            {
                // Even for wiped-out US squads, always draw critical world-space enemy body-seizure alerts!
                for (int32 S = 0; S < Unit->GetSoldierCount(); ++S)
                {
                    if (Unit->IsSoldierBeingDragged(S) && !Unit->IsSoldierEvacuated(S) && !Unit->IsSoldierCaptured(S))
                    {
                        FVector2D DragPt;
                        if (Controller.ProjectWorldLocationToScreen(Unit->SoldierWorldMarker(S), DragPt)
                            && DragPt.X >= 14 && DragPt.Y >= 14 && DragPt.X <= Canvas->ClipX - 14 && DragPt.Y <= Canvas->ClipY - 14)
                        {
                            Text(TEXT("! ENEMY SEIZING US SOLDIER !"), DragPt, FLinearColor(1.0f, 0.16f, 0.14f, 1.0f), 1.05f, true);
                        }
                    }
                }
            }
            if (Unit->IsTechnical() && Unit->GetTechnicalDamage().bCatastrophicKill
                && (HudNow - Unit->GetTechnicalDamage().CatastrophicAt) < 4.0
                && Controller.ProjectWorldLocationToScreen(Unit->MarkerPosition(), Point)
                && Point.X >= 14 && Point.Y >= 14 && Point.X <= Canvas->ClipX - 14 && Point.Y <= Canvas->ClipY - 14)
            {
                Text(TEXT("CATASTROPHIC KILL!"), Point, FLinearColor(1.0f, 0.36f, 0.12f, 1.0f), 1.02f, true);
            }
            continue;
        }
        if (Unit->IsEmbarked() || !Controller.ProjectWorldLocationToScreen(Unit->MarkerPosition(), Point) ||
            Point.X < 14 || Point.Y < 14 || Point.X > Canvas->ClipX - 14 || Point.Y > Canvas->ClipY - 14)
        {
            continue;
        }
        const bool bShowCoverCue = Unit->IsInfantry() && Unit->IsInCoverCue(HudNow);
        const bool bSelectedUnit = Controller.IsUnitSelected(Unit);
        const bool bIsAttackTarget = (Unit == AttackTarget);
        const bool bLargeBadge = bSelectedUnit || bIsAttackTarget;
        double StatusY = bLargeBadge ? 24.0 : 21.0;
        if (bShowCoverCue)
        {
            const FString CoverTag = FString::Printf(TEXT("IN COVER: %s (-%d%%)"),
                ARiverfrontEnvironment::CoverTypeLabel(Unit->GetLastCoverType()), Unit->GetLastCoverMitigationPct());
            Text(CoverTag, Point + FVector2D(0, StatusY), Cyan, 0.84f, true);
            StatusY += 14.0;
        }
        else if (Unit->IsInfantry() && Controller.GetEnvironment())
        {
            ERiverfrontConcealmentType ConcType = ERiverfrontConcealmentType::TallGrass;
            float DetectMult = 1.0f;
            float AimMult = 1.0f;
            if (Controller.GetEnvironment()->EvaluateConcealment(Unit->GetGroundPosition(), ConcType, DetectMult, AimMult))
            {
                const bool bRevealed = Unit->IsRecentlyFiring(HudNow);
                const FLinearColor ConcealColor = bRevealed
                    ? Warm
                    : (ConcType == ERiverfrontConcealmentType::SmokeScreen
                        ? FLinearColor(0.84f, 0.96f, 1.0f, 1.0f)
                        : FLinearColor(0.56f, 0.88f, 0.54f, 1.0f));
                const FString ConcTag = bRevealed
                    ? FString::Printf(TEXT("CONCEALED: %s (SPOTTED)"), ARiverfrontEnvironment::ConcealmentTypeLabel(ConcType))
                    : FString::Printf(TEXT("CONCEALED: %s"), ARiverfrontEnvironment::ConcealmentTypeLabel(ConcType));
                Text(ConcTag, Point + FVector2D(0, StatusY), ConcealColor, 0.82f, true);
                StatusY += 14.0;
            }
        }
        if (Unit->IsInfantry() && Unit->IsPinned(HudNow))
        {
            Text(TEXT("PINNED!"), Point + FVector2D(0, StatusY), FLinearColor(1.0f, 0.28f, 0.18f, 1.0f), 0.94f, true);
            StatusY += 14.0;
        }
        else if (Unit->IsInfantry() && Unit->IsSuppressed(HudNow))
        {
            Text(TEXT("SUPPRESSED"), Point + FVector2D(0, StatusY), Opfor, 0.86f, true);
            StatusY += 14.0;
        }
        if (Unit->IsInfantry() && Unit->IsSuppressingFire(HudNow) && !Unit->IsFlankSplitActive())
        {
            Text(TEXT("SUPPRESSING!"), Point + FVector2D(0, -60), FLinearColor(1.0f, 0.78f, 0.24f, 1.0f), 0.94f, true);
            // Draw active 5.5 m beaten-zone ground ring so players see the exact sector being saturated
            const FVector2D ZoneCenter = Unit->GetSuppressTargetGround();
            constexpr int32 ZoneSegs = 28;
            const float Pulse = 0.45f + 0.25f * static_cast<float>(FMath::Sin(HudNow * 8.0));
            const FLinearColor ZoneCol(1.0f, 0.68f, 0.20f, Pulse);
            FVector2D PrevZ = FVector2D::ZeroVector;
            bool bPrevZ = false;
            for (int32 zs = 0; zs <= ZoneSegs; ++zs)
            {
                const double Ang = 2.0 * UE_PI * zs / ZoneSegs;
                const FVector2D Pt2D = ZoneCenter + FVector2D(FMath::Cos(Ang) * RiverfrontSuppressRadius, FMath::Sin(Ang) * RiverfrontSuppressRadius);
                const FVector WorldPt(Pt2D.X * Metre, Pt2D.Y * Metre, Controller.GetSurfaceZ(Pt2D) * Metre + 6.0);
                FVector2D Sc;
                const bool bVis = Controller.ProjectWorldLocationToScreen(WorldPt, Sc);
                if (bVis && bPrevZ)
                {
                    DrawLine(PrevZ.X, PrevZ.Y, Sc.X, Sc.Y, ZoneCol, 1.45f);
                }
                bPrevZ = bVis;
                if (bVis) PrevZ = Sc;
            }
        }
        else if (Unit->IsInfantry() && Unit->IsSuppressReloading(HudNow))
        {
            Text(TEXT("RELOADING"), Point + FVector2D(0, -60), FLinearColor(0.86f, 0.72f, 0.42f, 1.0f), 0.88f, true);
        }
        else if (Unit->IsInfantry() && Unit->IsFireAndManeuverActive())
        {
            const ERiverfrontFlankPhase FPhase = Unit->GetFlankPhase();
            const TCHAR* Tag = (FPhase == ERiverfrontFlankPhase::FlankBurst) ? TEXT("FLANK BURST!")
                : ((FPhase == ERiverfrontFlankPhase::Crossing) ? TEXT("FIRE & MANEUVER") : TEXT("SMOKE / SUPPRESS"));
            Text(Tag, Point + FVector2D(0, -88), FLinearColor(0.35f, 0.92f, 0.62f, 1.0f), 0.96f, true);
        }
        else if (Unit->IsInfantry() && Unit->IsInCasualtyPerimeter())
        {
            Text(TEXT("MAN DOWN // PERIMETER"), Point + FVector2D(0, -60), FLinearColor(0.32f, 0.88f, 1.0f, 1.0f), 0.96f, true);
        }
        else if (Unit->IsInfantry() && Unit->IsAnySoldierInMelee())
        {
            Text(TEXT("HAND-TO-HAND!"), Point + FVector2D(0, -60), FLinearColor(1.0f, 0.24f, 0.22f, 1.0f), 0.98f, true);
        }
        else if (Unit->IsInfantry() && Unit->IsRecentlyBackblasted(HudNow))
        {
            Text(TEXT("BACKBLAST!"), Point + FVector2D(0, -60), FLinearColor(1.0f, 0.94f, 0.62f, 1.0f), 0.96f, true);
        }
        else if (Unit->IsInfantry() && Unit->IsPreparingAT4())
        {
            Text(TEXT("AT4 READY!"), Point + FVector2D(0, -60), FLinearColor(0.96f, 0.80f, 0.24f, 1.0f), 0.94f, true);
        }
        else if (Unit->IsInfantry() && Unit->IsPreparingSmokeGrenade())
        {
            Text(TEXT("SMOKE OUT!"), Point + FVector2D(0, -60), FLinearColor(0.84f, 0.96f, 1.0f, 1.0f), 0.92f, true);
        }
        else if (Unit->IsInfantry() && Unit->IsPreparingFragGrenade())
        {
            Text(TEXT("FRAG OUT!"), Point + FVector2D(0, -60), Warm, 0.90f, true);
        }
        if (Unit->IsInfantry())
        {
            // Draw crisp in-world medical, CASEVAC Golden Hour, & enemy body-capture alerts right above downed soldiers!
            for (int32 S = 0; S < Unit->GetSoldierCount(); ++S)
            {
                if (Unit->IsSoldierEvacuated(S) || Unit->IsSoldierCaptured(S))
                {
                    continue;
                }
                if (!Unit->IsSoldierIncapacitated(S) && !Unit->IsSoldierBeingDragged(S))
                {
                    continue;
                }
                FVector2D WndPt;
                if (Controller.ProjectWorldLocationToScreen(Unit->SoldierWorldMarker(S), WndPt)
                    && WndPt.X >= 14 && WndPt.Y >= 14 && WndPt.X <= Canvas->ClipX - 14 && WndPt.Y <= Canvas->ClipY - 14)
                {
                    if (Unit->IsSoldierBeingDragged(S))
                    {
                        Text(TEXT("! ENEMY SEIZING US SOLDIER !"), WndPt, FLinearColor(1.0f, 0.16f, 0.14f, 1.0f), 1.05f, true);
                    }
                    else if (Unit->IsSoldierAwaitingEvac(S))
                    {
                        const double Rem = Unit->GetSoldierCasualtyTimeRemaining(S, HudNow);
                        const FString Tag = (Rem >= 0.0)
                            ? FString::Printf(TEXT("+ STABILIZED // CALL CASEVAC (%.0fs)"), FMath::CeilToDouble(Rem))
                            : FString(TEXT("+ STABILIZED // AWAITING CASEVAC"));
                        Text(Tag, WndPt, Cyan, 0.90f, true);
                    }
                    else
                    {
                        const bool bBeingAided = Unit->IsRenderingAid() && Unit->GetAidPatientIndex() == S;
                        const ERiverfrontInjuryType Inj = Unit->GetSoldierInjuryType(S);
                        const TCHAR* InjTag = Inj == ERiverfrontInjuryType::LimbTourniquet ? TEXT("+ WND [LEG]")
                            : (Inj == ERiverfrontInjuryType::ChestSeal ? TEXT("+ WND [CHEST]") : TEXT("+ WND [ARM]"));
                        const FString Tag = bBeingAided
                            ? FString::Printf(TEXT("+ %s %d%%"), Unit->GetAidProcedureLabel(), FMath::RoundToInt(Unit->GetAidProgress() * 100.0))
                            : FString(InjTag);
                        Text(Tag, WndPt, bBeingAided ? Cyan : Warm, 0.86f, true);
                    }
                }
            }
        }
        if (Unit->IsBounding())
        {
            const ERiverfrontTeam BoundTeam = Unit->GetBoundingTeam();
            const ERiverfrontTeam CoverTeam = Unit->GetCoveringTeam();
            FVector2D BoundPt, CoverPt, DestPt;
            const FVector DestWorld(Unit->GetBoundDestination().X * Metre, Unit->GetBoundDestination().Y * Metre, 235.0);
            if (Controller.ProjectWorldLocationToScreen(DestWorld, DestPt))
            {
                DrawLine(Point.X, Point.Y, DestPt.X, DestPt.Y, FLinearColor(0.18f, 0.90f, 0.84f, 0.55f), 1.4f);
                DrawLine(DestPt.X - 5, DestPt.Y, DestPt.X, DestPt.Y + 5, Cyan, 1.6f);
                DrawLine(DestPt.X, DestPt.Y + 5, DestPt.X + 5, DestPt.Y, Cyan, 1.6f);
                DrawLine(DestPt.X + 5, DestPt.Y, DestPt.X, DestPt.Y - 5, Cyan, 1.6f);
                DrawLine(DestPt.X, DestPt.Y - 5, DestPt.X - 5, DestPt.Y, Cyan, 1.6f);
            }
            if (Controller.ProjectWorldLocationToScreen(Unit->TeamMarkerPosition(CoverTeam), CoverPt))
            {
                const TCHAR* Name = CoverTeam == ERiverfrontTeam::Alpha ? TEXT("ALPHA [COVERING]") : TEXT("BRAVO [COVERING]");
                Text(Name, CoverPt, Warm, 0.88f, true);
            }
            if (Controller.ProjectWorldLocationToScreen(Unit->TeamMarkerPosition(BoundTeam), BoundPt))
            {
                const TCHAR* Name = BoundTeam == ERiverfrontTeam::Alpha ? TEXT("ALPHA [BOUNDING]") : TEXT("BRAVO [BOUNDING]");
                Text(Name, BoundPt, Cyan, 0.88f, true);
            }
        }
        else if (Unit->IsInfantry() && Unit->GetSide() == ERiverfrontSide::Allied)
        {
            if (Unit->IsFlankSplitActive())
            {
                const ERiverfrontFlankPhase FPhase = Unit->GetFlankPhase();
                FVector2D AlphaPt, BravoPt, GoalPt;
                if (Controller.ProjectWorldLocationToScreen(Unit->TeamMarkerPosition(ERiverfrontTeam::Alpha), AlphaPt))
                {
                    const TCHAR* ATag = Unit->IsSuppressingFire(HudNow) ? TEXT("ALPHA [SUPPRESSING]") : TEXT("ALPHA [BASE OF FIRE]");
                    Text(ATag, AlphaPt + FVector2D(0, -68), Warm, 0.88f, true);
                }
                if (Controller.ProjectWorldLocationToScreen(Unit->TeamMarkerPosition(ERiverfrontTeam::Bravo), BravoPt))
                {
                    const TCHAR* BTag = (FPhase == ERiverfrontFlankPhase::SmokeWait)
                        ? (Unit->HasFlankSmokeCover() ? TEXT("BRAVO [WAIT SMOKE]") : TEXT("BRAVO [NO SMOKE — FLANK!]"))
                        : ((FPhase == ERiverfrontFlankPhase::Crossing) ? TEXT("BRAVO [FLANKING]")
                        : ((FPhase == ERiverfrontFlankPhase::FlankBurst) ? TEXT("BRAVO [FLANK BURST!]") : TEXT("BRAVO [FLANK HOLD]")));
                    const FLinearColor BCol = (FPhase == ERiverfrontFlankPhase::FlankBurst)
                        ? FLinearColor(1.0f, 0.84f, 0.24f, 1.0f)
                        : ((FPhase == ERiverfrontFlankPhase::SmokeWait && !Unit->HasFlankSmokeCover())
                            ? FLinearColor(1.0f, 0.44f, 0.24f, 1.0f)
                            : FLinearColor(1.0f, 0.62f, 0.22f, 1.0f));
                    Text(BTag, BravoPt + FVector2D(0, 22), BCol, 0.88f, true);
                    if (FPhase == ERiverfrontFlankPhase::SmokeWait || FPhase == ERiverfrontFlankPhase::Crossing)
                    {
                        const FVector2D Goal2D = Unit->GetFlankGoalPos();
                        const FVector GoalW(Goal2D.X * Metre, Goal2D.Y * Metre, Controller.GetSurfaceZ(Goal2D) * Metre + 45.0);
                        if (Controller.ProjectWorldLocationToScreen(GoalW, GoalPt))
                        {
                            const FLinearColor LineCol(1.0f, 0.36f, 0.20f, 0.82f);
                            DrawLine(BravoPt.X, BravoPt.Y + 12.0, GoalPt.X, GoalPt.Y, LineCol, 2.0f);
                            DrawLine(GoalPt.X - 6, GoalPt.Y, GoalPt.X, GoalPt.Y + 6, LineCol, 1.8f);
                            DrawLine(GoalPt.X, GoalPt.Y + 6, GoalPt.X + 6, GoalPt.Y, LineCol, 1.8f);
                            DrawLine(GoalPt.X + 6, GoalPt.Y, GoalPt.X, GoalPt.Y - 6, LineCol, 1.8f);
                            DrawLine(GoalPt.X, GoalPt.Y - 6, GoalPt.X - 6, GoalPt.Y, LineCol, 1.8f);
                        }
                    }
                }
            }
            else if (Unit->GetAttackPosture() == ERiverfrontAttackPosture::Tactical && Unit->CountAngleSeekingSoldiers() > 0)
            {
                const bool bElev = Unit->HasElevatedShooter();
                Text(bElev ? TEXT("ELEVATED PERCH") : TEXT("TACTICAL ANGLES"),
                    Point + FVector2D(0, bLargeBadge ? -62.0 : -56.0),
                    bElev ? FLinearColor(0.54f, 0.96f, 1.0f, 1.0f) : Cyan, 0.86f, true);
            }
        }
        if (Unit->IsBlackHawk())
        {
            const ARiverfrontUnit* Carried = Unit->GetEmbarkedSquad();
            if (Carried)
            {
                Text(FString::Printf(TEXT("CARRYING %s [U: UNLOAD]"), *Carried->GetCallsign()), Point + FVector2D(0, -58), Cyan, 0.85f, true);
            }
            else if (Unit->AreDoorsOpen())
            {
                Text(TEXT("DOORS OPEN"), Point + FVector2D(0, -58), Warm, 0.85f, true);
            }
        }
        if (Unit->IsTechnical())
        {
            const FString TechStatus = Unit->GetTechnicalDamageStatus();
            if (!TechStatus.IsEmpty())
            {
                const bool bCritical = Unit->GetTechnicalDamage().bOnFire || Unit->GetTechnicalDamage().bCatastrophicKill;
                Text(TechStatus, Point + FVector2D(0, StatusY), bCritical ? FLinearColor(1.0f, 0.32f, 0.14f, 1.0f) : Warm, 0.90f, true);
                StatusY += 14.0;
            }
        }

        const bool bSelected = bSelectedUnit;
        const bool bEnemy = Unit->GetSide() == ERiverfrontSide::Opfor;
        const FLinearColor Mark = bEnemy ? Opfor : (bSelected ? Cyan : Allied);
        const float BadgeSize = bLargeBadge ? 42.0f : 34.0f;
        const FVector2D BadgeCenter = Point + FVector2D(0.0, -9.0);
        DrawUnitIconBadge(*Unit, BadgeCenter, BadgeSize, bSelected, bIsAttackTarget, static_cast<float>(HudNow));

        const FRiverfrontCombatState& Combat = Unit->GetCombat();
        const float HealthFrac = FMath::Clamp(float(Combat.Health) / FMath::Max(1.0f, float(Combat.MaxHealth)), 0.0f, 1.0f);
        const FLinearColor HealthFill = (HealthFrac < 0.25f)
            ? FLinearColor(1.0f, 0.24f, 0.16f, 1.0f)
            : (HealthFrac < 0.55f ? Warm : Mark);
        const float BarY = static_cast<float>(Point.Y) + (bLargeBadge ? 15.0f : 12.0f);
        const float BarLeft = static_cast<float>(Point.X) - BarWidth * 0.5f;
        DrawRect(FLinearColor(0.01f, 0.015f, 0.02f, 0.92f), BarLeft - 1.0f, BarY - 1.0f, BarWidth + 2.0f, 7.0f);
        DrawRect(Slate, BarLeft, BarY, BarWidth, 5.0f);
        DrawRect(HealthFill, BarLeft + 1.0f, BarY + 1.0f, (BarWidth - 2.0f) * HealthFrac, 3.0f);
        if (bSelected || bEnemy || Unit->IsHumvee() || Unit->IsMortar() || Unit->IsAircraft())
        {
            const float CallsignOffsetY = Unit->IsBounding() ? -58.0f : (bLargeBadge ? -48.0f : -42.0f);
            Text(Unit->GetCallsign(), Point + FVector2D(0, CallsignOffsetY), Mark, 1.0f, true);
        }
    }

    // Precompute Top Commander Support & Accountability Strip geometry (ALWAYS shown in tactical play so player can call CAS/QRF anytime!)
    int32 AcctWIA = 0, AcctEvac = 0, AcctKIA = 0, AcctCap = 0;
    bool bBodySeized = false;
    Controller.GetUSAccountabilityTotals(AcctWIA, AcctEvac, AcctKIA, AcctCap, bBodySeized);
    const bool bHasAcctLedger = (AcctWIA > 0 || AcctEvac > 0 || AcctKIA > 0 || AcctCap > 0 || bBodySeized);
    const bool bShowAcctStrip = true;
    const float AcctStripY = 12.0f;
    const float AcctStripH = bHasAcctLedger ? 54.0f : 32.0f;

    // Cinematic slow-motion vignette, banner & 3D ground spotlight rings highlighting active hand-to-hand fights
    {
        const float MeleeBlend = Controller.GetMeleeCinematicBlend();
        if (MeleeBlend > 0.01f)
        {
            const float W = Canvas->ClipX;
            const float H = Canvas->ClipY;
            const double RealTime = FPlatformTime::Seconds();
            const float Pulse = 0.5f + 0.5f * FMath::Sin(static_cast<float>(RealTime * 7.0));

            // Subtle dark-crimson cinematic vignette bars around viewport edges
            const float EdgeH = 26.0f * MeleeBlend;
            const float EdgeW = 16.0f * MeleeBlend;
            const FLinearColor VignetteDark(0.05f, 0.01f, 0.01f, 0.58f * MeleeBlend);
            const FLinearColor VignetteGlow(0.75f, 0.10f, 0.08f, (0.14f + 0.10f * Pulse) * MeleeBlend);
            DrawRect(VignetteDark, 0.0f, 0.0f, W, EdgeH);
            DrawRect(VignetteDark, 0.0f, H - EdgeH, W, EdgeH);
            DrawRect(VignetteDark, 0.0f, EdgeH, EdgeW, H - EdgeH * 2.0f);
            DrawRect(VignetteDark, W - EdgeW, EdgeH, EdgeW, H - EdgeH * 2.0f);
            DrawRect(VignetteGlow, 0.0f, EdgeH, W, 2.0f);
            DrawRect(VignetteGlow, 0.0f, H - EdgeH - 2.0f, W, 2.0f);

            // Top-center tactical slow-motion banner (offset below Accountability Strip when active)
            const float BannerW = 310.0f;
            const float BannerX = (W - BannerW) * 0.5f;
            const float BannerY = bShowAcctStrip ? (AcctStripY + AcctStripH + 8.0f) : (EdgeH + 10.0f);
            DrawRect(FLinearColor(0.06f, 0.02f, 0.02f, 0.84f * MeleeBlend), BannerX, BannerY, BannerW, 24.0f);
            DrawRect(FLinearColor(1.0f, 0.24f, 0.18f, 0.95f * MeleeBlend), BannerX, BannerY, 3.0f, 24.0f);
            DrawRect(FLinearColor(1.0f, 0.24f, 0.18f, 0.95f * MeleeBlend), BannerX + BannerW - 3.0f, BannerY, 3.0f, 24.0f);
            Text(TEXT("CLOSE-QUARTERS MELEE  //  0.5x SLOW-MO"), {W * 0.5, BannerY + 4.0},
                FLinearColor(1.0f, 0.82f, 0.72f, MeleeBlend), 0.96f, true);
        }
    }

    // Commander Accountability Strip & Always-Visible Clickable Strategic Support Bar ([Z] CASEVAC / [N] QRF / [J] CAS ZONE / [P] EXTRACT)
    if (bShowAcctStrip)
    {
        const double HudNow = GetWorld()->GetTimeSeconds();
        const float W = Canvas->ClipX;
        const float StripW = 640.0f;
        const float StripX = (W - StripW) * 0.5f;
        const bool bCritical = bBodySeized || AcctCap > 0 || AcctKIA > 0;
        const FLinearColor Accent = bCritical ? FLinearColor(1.0f, 0.22f, 0.18f, 0.98f)
            : (AcctWIA > 0 ? Warm : Cyan);
        DrawRect(FLinearColor(0.03f, 0.05f, 0.06f, 0.92f), StripX, AcctStripY, StripW, AcctStripH);
        DrawRect(Accent, StripX, AcctStripY, 3.0f, AcctStripH);
        DrawRect(Accent, StripX + StripW - 3.0f, AcctStripY, 3.0f, AcctStripH);

        if (bHasAcctLedger)
        {
            const FString Ledger = bBodySeized
                ? FString::Printf(TEXT("! ENEMY SEIZING US SOLDIER !   WIA %d   EVAC %d   KIA %d   CAPTURED %d"), AcctWIA, AcctEvac, AcctKIA, AcctCap)
                : FString::Printf(TEXT("US ACCOUNTABILITY   |   WIA %d   EVAC %d   KIA %d   CAPTURED %d"), AcctWIA, AcctEvac, AcctKIA, AcctCap);
            Text(Ledger, {W * 0.5, AcctStripY + 5.0}, bCritical ? FLinearColor(1.0f, 0.44f, 0.36f, 1.0f) : Pale, 0.94f, true);
        }

        const double SupportTopY = bHasAcctLedger ? 36.0 : 16.0;
        bool bDustoffInbound = false;
        for (const ARiverfrontUnit* U : Controller.GetUnits())
        {
            if (U && U->IsAlive() && U->GetSide() == ERiverfrontSide::Allied && U->IsBlackHawk() && U->IsOnCasevacMission())
            {
                bDustoffInbound = true;
                break;
            }
        }
        const FRiverfrontCASMission& CAS = Controller.GetCASMission();
        const FRiverfrontQRFMission& QRF = Controller.GetQRFMission();
        const bool bHasCas = (AcctWIA > 0 || AcctKIA > 0 || bBodySeized);
        const bool bExtracting = SelectedUnit && SelectedUnit->IsInfantry()
            && SelectedUnit->GetCommanderIntent() == ERiverfrontCommanderIntent::Extract;

        const FString CasevacLabel = bDustoffInbound ? TEXT("[Z] DUSTOFF INBOUND")
            : (bHasCas ? (Controller.HasAvailableCasevac() ? TEXT("[Z] CASEVAC (UH-60)") : TEXT("[Z] CALL DUSTOFF")) : TEXT("[Z] CASEVAC (STBY)"));
        const FString QRFLabel = QRF.bIsActive()
            ? (QRF.Phase == ERiverfrontQRFPhase::Egress ? TEXT("[N] QRF EGRESS") : TEXT("[N] QRF ACTIVE"))
            : (HudNow < QRF.CooldownUntil ? FString::Printf(TEXT("[N] QRF (%.0fs)"), FMath::CeilToDouble(QRF.CooldownUntil - HudNow)) : TEXT("[N] CALL AI QRF"));
        const FString CASLabel = Controller.IsCASZoneOrderMode() ? TEXT("[J] CLICK KILLBOX...")
            : (CAS.bIsActive()
                ? (CAS.Phase == ERiverfrontCASPhase::Ingress ? TEXT("[J] CAS INGRESS")
                    : (CAS.Phase == ERiverfrontCASPhase::Egress ? TEXT("[J] CAS EGRESS") : TEXT("[J] CAS ON STATION")))
                : (HudNow < CAS.CooldownUntil ? FString::Printf(TEXT("[J] CAS (%.0fs)"), FMath::CeilToDouble(CAS.CooldownUntil - HudNow)) : TEXT("[J] CAS ZONE")));
        const FString Labels[4] = {
            CasevacLabel, QRFLabel, CASLabel,
            bExtracting ? TEXT("[P] EXTRACT: ON") : TEXT("[P] EXTRACT")
        };
        const bool bAvail[4] = {!bDustoffInbound && bHasCas, Controller.HasAvailableQRF(), Controller.HasAvailableCAS() || Controller.IsCASZoneOrderMode(), true};
        FVector2D MousePos(-1000.0, -1000.0);
        Controller.GetMousePosition(MousePos.X, MousePos.Y);
        for (int32 b = 0; b < 4; ++b)
        {
            const FBox2D Box = CommanderSupportButtonBounds(W, b, SupportTopY);
            const bool bHov = Box.IsInsideOrOn(MousePos);
            const bool bHighlight = (b == 3 && bExtracting) || (b == 2 && Controller.IsCASZoneOrderMode());
            const FLinearColor Bg = bHighlight
                ? FLinearColor(0.14f, 0.42f, 0.44f, 0.96f)
                : (bHov && bAvail[b] ? FLinearColor(0.12f, 0.30f, 0.34f, 0.96f)
                    : (bAvail[b] ? FLinearColor(0.06f, 0.14f, 0.17f, 0.92f) : FLinearColor(0.05f, 0.06f, 0.07f, 0.78f)));
            const FLinearColor TxtCol = (b == 0 && bHasCas && !bDustoffInbound) ? FLinearColor(0.38f, 0.96f, 0.92f, 1.0f)
                : (bHighlight ? FLinearColor(1.0f, 0.88f, 0.42f, 1.0f) : (bAvail[b] ? Pale : Muted));
            const float BX = static_cast<float>(Box.Min.X);
            const float BY = static_cast<float>(Box.Min.Y);
            const float BW = static_cast<float>(Box.Max.X - Box.Min.X);
            const float BH = static_cast<float>(Box.Max.Y - Box.Min.Y);
            DrawRect(Bg, BX, BY, BW, BH);
            if (bHov || (b == 0 && AcctWIA > 0) || bHighlight)
            {
                DrawRect(bHighlight ? Warm : (bHov ? Cyan : FLinearColor(0.24f, 0.78f, 0.76f, 0.75f)), BX, BY, BW, 1.5f);
            }
            Text(Labels[b], {BX + BW * 0.5, BY + 4.0}, TxtCol, 0.83f, true);
        }
    }

    // Draw live world-space CAS Engagement Zone Killbox ring (when active OR while designating with [J])
    {
        auto DrawKillboxRing = [&](FVector2D Center2D, double RadiusM, FLinearColor Color, float Thickness, int32 Segments)
        {
            FVector2D Prev = FVector2D::ZeroVector;
            bool bPrev = false;
            for (int32 i = 0; i <= Segments; ++i)
            {
                const double Ang = 2.0 * UE_PI * i / Segments;
                const FVector2D Pt2D = Center2D + FVector2D(FMath::Cos(Ang) * RadiusM, FMath::Sin(Ang) * RadiusM);
                const FVector WorldPt(Pt2D.X * Metre, Pt2D.Y * Metre, Controller.GetSurfaceZ(Pt2D) * Metre + 10.0);
                FVector2D Screen;
                const bool bVis = Controller.ProjectWorldLocationToScreen(WorldPt, Screen);
                if (bVis && bPrev)
                {
                    DrawLine(Prev.X, Prev.Y, Screen.X, Screen.Y, Color, Thickness);
                }
                bPrev = bVis;
                if (bVis) Prev = Screen;
            }
        };

        const FRiverfrontCASMission& CAS = Controller.GetCASMission();
        if (CAS.bIsActive() && CAS.Phase != ERiverfrontCASPhase::Egress)
        {
            const float Pulse = 0.55f + 0.30f * FMath::Sin(static_cast<float>(GetWorld()->GetTimeSeconds() * 5.0));
            const FLinearColor BoxCol(1.0f, 0.68f, 0.18f, Pulse);
            DrawKillboxRing(CAS.ZoneCenter, CAS.ZoneRadius, BoxCol, 2.2f, 44);
            DrawKillboxRing(CAS.ZoneCenter, 3.0, FLinearColor(1.0f, 0.84f, 0.36f, 0.80f), 1.6f, 16);
            FVector2D CenterSc;
            const FVector CenterW(CAS.ZoneCenter.X * Metre, CAS.ZoneCenter.Y * Metre, Controller.GetSurfaceZ(CAS.ZoneCenter) * Metre + 180.0);
            if (Controller.ProjectWorldLocationToScreen(CenterW, CenterSc))
            {
                const ARiverfrontUnit* Bird = CAS.Apache.Get();
                const FString Tag = (CAS.Phase == ERiverfrontCASPhase::Ingress)
                    ? TEXT("CAS KILLBOX // VIPER 1 INGRESS")
                    : (Bird ? FString::Printf(TEXT("CAS KILLBOX // VIPER 1 ON STATION (HF:%d HYD:%d)"),
                        Bird->GetApacheHellfireAmmo(), Bird->GetApacheHydraAmmo())
                        : TEXT("CAS KILLBOX // ACTIVE"));
                Text(Tag, CenterSc, FLinearColor(1.0f, 0.86f, 0.36f, 1.0f), 0.92f, true);
            }
        }
        if (Controller.IsCASZoneOrderMode())
        {
            FVector2D Mouse, Ground;
            if (Controller.GetMousePosition(Mouse.X, Mouse.Y) && Controller.GetGroundPointAtCursor(Ground))
            {
                const FLinearColor AimCol(1.0f, 0.74f, 0.22f, 0.92f);
                DrawKillboxRing(Ground, 26.0, AimCol, 2.2f, 44);
                DrawKillboxRing(Ground, 3.0, FLinearColor(0.32f, 0.94f, 0.90f, 0.85f), 1.5f, 16);
                Text(TEXT("JTAC CAS ENGAGEMENT ZONE (52m) — LMB DESIGNATE"), Mouse + FVector2D(0.0, -24.0), AimCol, 0.94f, true);
            }
        }
    }

    // Draw marquee selection box while click-dragging
    {
        FVector2D BoxMin, BoxMax;
        if (Controller.IsDragBoxActive(BoxMin, BoxMax))
        {
            const float BW = static_cast<float>(BoxMax.X - BoxMin.X);
            const float BH = static_cast<float>(BoxMax.Y - BoxMin.Y);
            DrawRect(FLinearColor(0.18f, 0.85f, 0.82f, 0.14f), static_cast<float>(BoxMin.X), static_cast<float>(BoxMin.Y), BW, BH);
            DrawLine(BoxMin.X, BoxMin.Y, BoxMax.X, BoxMin.Y, Cyan, 1.8f);
            DrawLine(BoxMax.X, BoxMin.Y, BoxMax.X, BoxMax.Y, Cyan, 1.8f);
            DrawLine(BoxMax.X, BoxMax.Y, BoxMin.X, BoxMax.Y, Cyan, 1.8f);
            DrawLine(BoxMin.X, BoxMax.Y, BoxMin.X, BoxMin.Y, Cyan, 1.8f);
        }
    }

    const float Height = Canvas->ClipY;
    const TArray<TObjectPtr<ARiverfrontUnit>>& SelectedList = Controller.GetSelectedUnits();
    const int32 MultiCount = SelectedList.Num();
    const bool bMortarSelected = (MultiCount <= 1) && SelectedUnit && SelectedUnit->IsMortar();
    const bool bSquadSelected = (MultiCount <= 1) && SelectedUnit && SelectedUnit->IsInfantry();
    const bool bInspecting = bSquadSelected && Controller.IsInspectingSquad();
    const float PanelOffset = (MultiCount > 1) ? 23.0f
        : (bMortarSelected ? 94.0f : (bInspecting ? 114.0f : (bSquadSelected ? 96.0f : 0.0f)));
    if (MultiCount > 1)
    {
        DrawRect(Slate, 17, Height - 114, 326, 96);
        DrawRect(Cyan, 17, Height - 114, 2, 96);
        Text(FString::Printf(TEXT("%d UNITS SELECTED"), MultiCount), {29, Height - 106}, Pale, 1.32f);
        FString RosterLine;
        for (int32 i = 0; i < FMath::Min(MultiCount, 5); ++i)
        {
            if (SelectedList[i])
            {
                if (!RosterLine.IsEmpty()) RosterLine += TEXT(", ");
                RosterLine += SelectedList[i]->GetCallsign();
            }
        }
        if (MultiCount > 5)
        {
            RosterLine += FString::Printf(TEXT(" +%d more"), MultiCount - 5);
        }
        Text(RosterLine, {29, Height - 78}, Cyan, 0.96f);
        Text(TEXT("RMB move / attack   |   Alt+RMB bound"), {29, Height - 56}, Muted, 0.92f);
        Text(TEXT("X stop   |   Shift+click add/remove"), {29, Height - 37}, Muted, 0.90f);
    }
    else
    {
    DrawRect(Slate, 17, Height - 91 - PanelOffset, 304, 73 + PanelOffset);
    DrawRect(Cyan, 17, Height - 91 - PanelOffset, 2, 73 + PanelOffset);
    const FString SelectionLabel = bSquadSelected
        ? SelectedUnit->GetCallsign() + (SelectedUnit->GetSide() == ERiverfrontSide::Allied ? TEXT("  /  US INFANTRY") : TEXT("  /  OPFOR SQUAD"))
        : (SelectedUnit ? SelectedUnit->GetCallsign() : (Controller.IsSandboxMode() ? TEXT("No unit selected") : TEXT("No Allied unit selected")));
    if (SelectedUnit)
    {
        DrawUnitIconBadge(*SelectedUnit, {41.0, Height - 73.0 - PanelOffset}, 28.0f, false, false,
            static_cast<float>(GetWorld()->GetTimeSeconds()));
        Text(SelectionLabel, {61, Height - 83 - PanelOffset}, Pale, 1.32f);
    }
    else
    {
        Text(SelectionLabel, {29, Height - 83 - PanelOffset}, Pale, 1.36f);
    }

    if (bMortarSelected)
    {
        const FRiverfrontCombatState& Combat = SelectedUnit->GetCombat();
        Text(FString::Printf(TEXT("M224 LIGHT MORTAR   /   HP %d / %d"), Combat.Health, Combat.MaxHealth),
            {29, Height - 156}, Muted, 1.01f);
        Text(FString::Printf(TEXT("ROUNDS %d   /   %s"), Controller.GetMortarAmmo(), *Controller.GetMortarDetail()),
            {29, Height - 134}, Pale, .91f);
        const TCHAR* Modes[] = {TEXT("3 General"), TEXT("4 Direct"), TEXT("5 Attached")};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Modes); ++Index)
        {
            const FBox2D Bounds = MortarModeBounds(Height, Index);
            const bool bActive = Index == static_cast<int32>(Controller.GetMortarMode());
            DrawRect(bActive ? FLinearColor(.11f,.28f,.27f,.97f) : FLinearColor(.06f,.10f,.11f,.98f),
                Bounds.Min.X, Bounds.Min.Y, Bounds.GetSize().X, Bounds.GetSize().Y);
            Text(Modes[Index], {Bounds.GetCenter().X, Bounds.Min.Y + 4}, bActive ? Cyan : Muted, .94f, true);
        }
        Text(TEXT("RMB enemy  /  Shift+RMB ground"), {29, Height - 71}, Muted, .99f);
        Text(Controller.GetMortarStatus(), {29, Height - 41}, Warm, 1.04f);
        FVector AimPoint;
        if (Controller.GetMortarAimPoint(AimPoint))
        {
            constexpr int32 Segments = 24;
            FVector2D Prior = FVector2D::ZeroVector;
            bool bPrior = false;
            for (int32 Index = 0; Index <= Segments; ++Index)
            {
                const double Angle = 2.0 * UE_PI * Index / Segments;
                const double Radius = RiverfrontMortarMarkedRadius * Metre;
                FVector2D Screen;
                const bool bVisible = Controller.ProjectWorldLocationToScreen(
                    AimPoint + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0), Screen);
                if (bVisible && bPrior)
                {
                    DrawLine(Prior.X, Prior.Y, Screen.X, Screen.Y, Warm, 1.7f);
                }
                bPrior = bVisible;
                if (bVisible)
                {
                    Prior = Screen;
                }
            }
        }
    }
    else if (SelectedUnit)
    {
        const FRiverfrontCombatState& Combat = SelectedUnit->GetCombat();
        if (bSquadSelected)
        {
            const int32 Healthy = SelectedUnit->GetHealthySoldierCount();
            const int32 Wounded = SelectedUnit->GetWoundedSoldierCount();
            const int32 Killed = SelectedUnit->GetKilledSoldierCount();
            const int32 Firepower = SelectedUnit->GetEffectiveFirepowerPercent();
            const FLinearColor PowerCol = Firepower < 50 ? Opfor : (Firepower < 85 ? Warm : Muted);
            Text(FString::Printf(TEXT("%d OK   %d WND   %d KIA   /   HP %d"), Healthy, Wounded, Killed, Combat.Health),
                {29, Height - 58 - PanelOffset}, Wounded > 0 || Killed > 0 ? Warm : Muted, 1.00f);
            const FString LostSpecs = SelectedUnit->GetLostSpecialistsSummary();
            const FString PowerLine = LostSpecs.IsEmpty()
                ? FString::Printf(TEXT("FIREPOWER %d%%"), Firepower)
                : FString::Printf(TEXT("FIREPOWER %d%%   /   %s"), Firepower, *LostSpecs);
            Text(PowerLine, {29, Height - 39 - PanelOffset}, PowerCol, 0.96f);
        }
        else
        {
            const FString UnitType = SelectedUnit->IsBlackHawk() ? TEXT("UH-60 BLACK HAWK / M134")
                : (SelectedUnit->IsApache()
                    ? FString::Printf(TEXT("AH-64 APACHE  |  HF:%d HYD:%d 30MM"), SelectedUnit->GetApacheHellfireAmmo(), SelectedUnit->GetApacheHydraAmmo())
                : (SelectedUnit->IsTechnical() ? TEXT("TECHNICAL / DSHK 12.7MM")
                : (SelectedUnit->IsDShK() ? TEXT("DSHK / GUNNER + LOADER")
                : (SelectedUnit->IsHumvee() ? TEXT("HUMVEE / MK 19") : TEXT("ARMORED VEHICLE")))));
            Text(FString::Printf(TEXT("%s   /   HP %d / %d"), *UnitType,
                Combat.Health, Combat.MaxHealth), {29, Height - 58 - PanelOffset}, Muted, 1.03f);
            if (SelectedUnit->IsTechnical())
            {
                const FString TechStatus = SelectedUnit->GetTechnicalDamageStatus();
                if (!TechStatus.IsEmpty())
                {
                    Text(TechStatus, {29, Height - 39 - PanelOffset}, Warm, 0.90f);
                }
            }
        }
        if (bSquadSelected)
        {
            int32 Alpha = 0;
            for (int32 Index = 0; Index < SelectedUnit->GetSoldierCount(); ++Index)
            {
                if (!SelectedUnit->IsSoldierDown(Index))
                {
                    Alpha += SelectedUnit->GetSoldierSpec(Index).Team == ERiverfrontTeam::Alpha;
                }
            }
            int32 Bravo = 0;
            for (int32 Index = 0; Index < SelectedUnit->GetSoldierCount(); ++Index)
            {
                if (!SelectedUnit->IsSoldierDown(Index))
                {
                    Bravo += SelectedUnit->GetSoldierSpec(Index).Team == ERiverfrontTeam::Bravo;
                }
            }
            Text(FString::Printf(TEXT("ALPHA %d        BRAVO %d"), Alpha, Bravo),
                {29, Height - (bInspecting ? 102.0f : 84.0f)}, Muted, 0.98f);
        }
        if (bInspecting)
        {
            const int32 Soldier = Controller.SoldierAtCursor(*SelectedUnit);
            Text(Soldier == INDEX_NONE ? TEXT("Hover soldier for weapon") : SelectedUnit->SoldierWeaponName(Soldier),
                {29, Height - 80}, Soldier == INDEX_NONE ? Muted : Pale, 0.94f);
        }
        if (SelectedUnit->IsAnySoldierInMelee())
        {
            Text(TEXT("HAND-TO-HAND COMBAT!"), {29, Height - 40}, FLinearColor(1.0f, 0.28f, 0.24f, 1.0f), 1.06f);
        }
        else if (SelectedUnit->IsRenderingAid())
        {
            Text(FString::Printf(TEXT("AID: %s %d%%"), SelectedUnit->GetAidProcedureLabel(),
                FMath::RoundToInt(SelectedUnit->GetAidProgress() * 100.0)),
                {29, Height - 40}, Cyan, 1.00f);
        }
        else if (SelectedUnit->IsSuppressingFire(GetWorld()->GetTimeSeconds()))
        {
            Text(TEXT("SUPPRESSIVE FIRE!"), {29, Height - 40}, FLinearColor(1.0f, 0.78f, 0.24f, 1.0f), 1.04f);
        }
        else if (SelectedUnit->IsSuppressReloading(GetWorld()->GetTimeSeconds()))
        {
            Text(TEXT("RELOADING MAGS"), {29, Height - 40}, Warm, 1.02f);
        }
        else if (SelectedUnit->IsPreparingAT4())
        {
            Text(TEXT("SHOULDERING AT4!"), {29, Height - 40}, FLinearColor(0.96f, 0.80f, 0.24f, 1.0f), 1.04f);
        }
        else if (SelectedUnit->HasPendingAT4Order())
        {
            Text(TEXT("CLOSING FOR AT4"), {29, Height - 40}, FLinearColor(0.96f, 0.80f, 0.24f, 1.0f), 1.02f);
        }
        else if (SelectedUnit->IsPreparingSmokeGrenade())
        {
            Text(TEXT("THROWING SMOKE"), {29, Height - 40}, FLinearColor(0.84f, 0.96f, 1.0f, 1.0f), 1.04f);
        }
        else if (SelectedUnit->HasPendingSmokeGrenadeOrder())
        {
            Text(TEXT("CLOSING FOR SMOKE"), {29, Height - 40}, FLinearColor(0.84f, 0.96f, 1.0f, 1.0f), 1.02f);
        }
        else if (SelectedUnit->IsPreparingFragGrenade())
        {
            Text(TEXT("THROWING FRAG"), {29, Height - 40}, Warm, 1.04f);
        }
        else if (SelectedUnit->HasPendingFragGrenadeOrder())
        {
            Text(TEXT("CLOSING FOR FRAG"), {29, Height - 40}, Warm, 1.02f);
        }
        else if (SelectedUnit->IsFireAndManeuverActive())
        {
            const double HudNowAction = GetWorld()->GetTimeSeconds();
            const ERiverfrontFlankPhase AP = SelectedUnit->GetFlankPhase();
            const FString ActionText = (AP == ERiverfrontFlankPhase::FlankBurst)
                ? FString::Printf(TEXT("FIRE & MANEUVER — FLANK BURST! (%.0fs)"), FMath::CeilToDouble(SelectedUnit->GetFlankBurstRemaining(HudNowAction)))
                : ((AP == ERiverfrontFlankPhase::Crossing) ? TEXT("FIRE & MANEUVER — FLANKING") : TEXT("FIRE & MANEUVER — SMOKE & SUPPRESS"));
            Text(ActionText, {29, Height - 40}, FLinearColor(1.0f, 0.72f, 0.24f, 1.0f), 0.94f);
        }
        else if (SelectedUnit->IsDiggingFoxhole())
        {
            const double Rem = SelectedUnit->GetFoxholeDigRemaining(GetWorld()->GetTimeSeconds());
            Text(FString::Printf(TEXT("DIGGING FOXHOLE (%.0fs)"), FMath::CeilToDouble(Rem)), {29, Height - 40}, Warm, 1.04f);
        }
        else if (SelectedUnit->IsBounding())
        {
            Text(TEXT("BOUNDING OVERWATCH"), {29, Height - 40}, Cyan, 1.04f);
        }
        else if (SelectedUnit->IsOpforInfantry())
        {
            const FString OpStatus = (AttackTarget && AttackTarget->IsAlive())
                ? FString::Printf(TEXT("POSTURE: %s  |  %s"), SelectedUnit->GetOpforPostureLabel(), *AttackTarget->GetCallsign())
                : FString::Printf(TEXT("POSTURE: %s"), SelectedUnit->GetOpforPostureLabel());
            Text(OpStatus, {29, Height - 40}, Warm, 1.00f);
        }
        else if (AttackTarget && AttackTarget->IsAlive())
        {
            const TCHAR* Order = SelectedUnit->IsAttackRouteBlocked() ? TEXT("NO CLEAR ROUTE TO") :
                (SelectedUnit->IsMoving() ? TEXT("APPROACHING") : TEXT("ENGAGING"));
            Text(FString::Printf(TEXT("%s  %s"), Order, *AttackTarget->GetCallsign()),
                {29, Height - 40}, Warm, 1.04f);
        }
        else
        {
            Text(SelectedUnit->IsMoving() ? TEXT("MOVING") : TEXT("AWAITING ORDERS"), {29, Height - 40}, Allied, 1.02f);
        }
        if (bSquadSelected)
        {
            const FBox2D BoundBtn = BoundButtonBounds(Height);
            const bool bActive = Controller.IsBoundOrderMode() || SelectedUnit->IsBounding();
            DrawRect(bActive ? FLinearColor(0.11f, 0.28f, 0.27f, 0.98f) : FLinearColor(0.06f, 0.10f, 0.11f, 0.98f),
                BoundBtn.Min.X, BoundBtn.Min.Y, BoundBtn.GetSize().X, BoundBtn.GetSize().Y);
            DrawRect(bActive ? Cyan : Muted, BoundBtn.Min.X, BoundBtn.Min.Y, 2.0f, BoundBtn.GetSize().Y);
            Text(TEXT("B: Bound"), {BoundBtn.GetCenter().X, BoundBtn.Min.Y + 3.5}, bActive ? Pale : Muted, 0.92f, true);

            const double HudNowCard = GetWorld()->GetTimeSeconds();
            const int32 FragLeft = SelectedUnit->GetHandGrenadeCount();
            const double FragCd = SelectedUnit->GetHandGrenadeCooldownRemaining(HudNowCard);
            const FBox2D FragBtn = FragButtonBounds(Height);
            const bool bFragActive = Controller.IsFragOrderMode() || SelectedUnit->IsPreparingFragGrenade() || SelectedUnit->HasPendingFragGrenadeOrder();
            const bool bFragReady = FragLeft > 0 && FragCd <= 0.0;
            const FLinearColor FragBg = bFragActive
                ? FLinearColor(0.28f, 0.19f, 0.07f, 0.98f)
                : (bFragReady ? FLinearColor(0.08f, 0.12f, 0.09f, 0.98f) : FLinearColor(0.05f, 0.07f, 0.07f, 0.92f));
            const FLinearColor FragAccent = bFragActive ? Warm : (bFragReady ? FLinearColor(0.72f, 0.85f, 0.52f, 1.0f) : Muted);
            const FString FragLabel = FragCd > 0.0
                ? FString::Printf(TEXT("Frag %.0fs (%d)"), FMath::CeilToDouble(FragCd), FragLeft)
                : FString::Printf(TEXT("G: Frag (%d)"), FragLeft);
            DrawRect(FragBg, FragBtn.Min.X, FragBtn.Min.Y, FragBtn.GetSize().X, FragBtn.GetSize().Y);
            DrawRect(FragAccent, FragBtn.Min.X, FragBtn.Min.Y, 2.5f, FragBtn.GetSize().Y);
            Text(FragLabel, {FragBtn.GetCenter().X, FragBtn.Min.Y + 3.5},
                bFragActive ? Pale : (bFragReady ? Pale : Muted), 0.90f, true);

            const int32 SmokeLeft = SelectedUnit->GetSmokeGrenadeCount();
            const double SmokeCd = SelectedUnit->GetSmokeGrenadeCooldownRemaining(HudNowCard);
            const FBox2D SmokeBtn = SmokeButtonBounds(Height);
            const bool bSmokeActive = Controller.IsSmokeOrderMode() || SelectedUnit->IsPreparingSmokeGrenade() || SelectedUnit->HasPendingSmokeGrenadeOrder();
            const bool bSmokeReady = SmokeLeft > 0 && SmokeCd <= 0.0;
            const FLinearColor SmokeSilver(0.82f, 0.94f, 0.98f, 1.0f);
            const FLinearColor SmokeBg = bSmokeActive
                ? FLinearColor(0.14f, 0.25f, 0.29f, 0.98f)
                : (bSmokeReady ? FLinearColor(0.07f, 0.11f, 0.13f, 0.98f) : FLinearColor(0.05f, 0.07f, 0.07f, 0.92f));
            const FLinearColor SmokeAccent = bSmokeActive ? SmokeSilver : (bSmokeReady ? FLinearColor(0.66f, 0.84f, 0.90f, 1.0f) : Muted);
            const FString SmokeLabel = SmokeCd > 0.0
                ? FString::Printf(TEXT("Smoke %.0fs (%d)"), FMath::CeilToDouble(SmokeCd), SmokeLeft)
                : FString::Printf(TEXT("V: Smoke (%d)"), SmokeLeft);
            DrawRect(SmokeBg, SmokeBtn.Min.X, SmokeBtn.Min.Y, SmokeBtn.GetSize().X, SmokeBtn.GetSize().Y);
            DrawRect(SmokeAccent, SmokeBtn.Min.X, SmokeBtn.Min.Y, 2.5f, SmokeBtn.GetSize().Y);
            Text(SmokeLabel, {SmokeBtn.GetCenter().X, SmokeBtn.Min.Y + 3.5},
                bSmokeActive ? Pale : (bSmokeReady ? Pale : Muted), 0.88f, true);

            const bool bSupActive = Controller.IsSuppressOrderMode() || SelectedUnit->IsSuppressingFire(HudNowCard);
            const bool bSupReload = SelectedUnit->IsSuppressReloading(HudNowCard);
            const double SupCd = SelectedUnit->GetSuppressCooldownRemaining(HudNowCard);
            const bool bSupReady = SelectedUnit->CanSuppressiveFireNow(HudNowCard);
            const FBox2D SupBtn = SuppressButtonBounds(Height);
            const FLinearColor SupAmber(1.0f, 0.74f, 0.22f, 1.0f);
            const FLinearColor SupBg = bSupActive
                ? FLinearColor(0.32f, 0.20f, 0.05f, 0.98f)
                : (bSupReady ? FLinearColor(0.11f, 0.09f, 0.06f, 0.98f) : FLinearColor(0.05f, 0.07f, 0.07f, 0.92f));
            const FLinearColor SupAccent = bSupActive ? SupAmber : (bSupReady ? FLinearColor(0.92f, 0.68f, 0.26f, 1.0f) : Muted);
            const FString SupLabel = SelectedUnit->IsSuppressingFire(HudNowCard)
                ? TEXT("SUPPRESSING!")
                : (bSupReload ? TEXT("RELOADING...")
                : (SupCd > 0.0 ? FString::Printf(TEXT("Suppress %.0fs"), FMath::CeilToDouble(SupCd)) : TEXT("C: Suppress")));
            DrawRect(SupBg, SupBtn.Min.X, SupBtn.Min.Y, SupBtn.GetSize().X, SupBtn.GetSize().Y);
            DrawRect(SupAccent, SupBtn.Min.X, SupBtn.Min.Y, 2.5f, SupBtn.GetSize().Y);
            Text(SupLabel, {SupBtn.GetCenter().X, SupBtn.Min.Y + 3.5},
                bSupActive ? Pale : (bSupReady ? Pale : Muted), 0.88f, true);

            if (SelectedUnit->GetSide() == ERiverfrontSide::Allied)
            {
                const int32 AT4Left = SelectedUnit->GetAT4Count();
                const bool bAT4Active = Controller.IsAT4OrderMode() || SelectedUnit->IsPreparingAT4() || SelectedUnit->HasPendingAT4Order();
                const bool bAT4Ready = SelectedUnit->CanFireAT4Now(HudNowCard);
                const FBox2D AT4Btn = AT4ButtonBounds(Height);
                const FLinearColor AT4Gold(0.96f, 0.78f, 0.22f, 1.0f);
                const FLinearColor AT4Bg = bAT4Active
                    ? FLinearColor(0.30f, 0.24f, 0.06f, 0.98f)
                    : (bAT4Ready ? FLinearColor(0.10f, 0.13f, 0.07f, 0.98f) : FLinearColor(0.05f, 0.07f, 0.07f, 0.92f));
                const FLinearColor AT4Accent = bAT4Active ? AT4Gold : (bAT4Ready ? FLinearColor(0.84f, 0.74f, 0.28f, 1.0f) : Muted);
                const FString AT4Label = SelectedUnit->IsPreparingAT4()
                    ? TEXT("AT4 AIMING!")
                    : (AT4Left > 0 ? FString::Printf(TEXT("T: AT4 (%d)"), AT4Left) : TEXT("AT4 SPENT"));
                DrawRect(AT4Bg, AT4Btn.Min.X, AT4Btn.Min.Y, AT4Btn.GetSize().X, AT4Btn.GetSize().Y);
                DrawRect(AT4Accent, AT4Btn.Min.X, AT4Btn.Min.Y, 2.5f, AT4Btn.GetSize().Y);
                Text(AT4Label, {AT4Btn.GetCenter().X, AT4Btn.Min.Y + 3.5},
                    (bAT4Active || bAT4Ready) ? Pale : Muted, 0.88f, true);
            }

            const bool bDigging = SelectedUnit->IsDiggingFoxhole();
            const double DigRem = SelectedUnit->GetFoxholeDigRemaining(HudNowCard);
            const FBox2D FoxBtn = FoxholeButtonBounds(Height);
            const FLinearColor FoxBg = bDigging ? FLinearColor(0.28f, 0.21f, 0.08f, 0.98f) : FLinearColor(0.07f, 0.11f, 0.08f, 0.98f);
            const FLinearColor FoxAccent = bDigging ? Warm : FLinearColor(0.68f, 0.56f, 0.34f, 1.0f);
            const FString FoxLabel = bDigging
                ? FString::Printf(TEXT("Digging %.0fs"), FMath::CeilToDouble(DigRem))
                : TEXT("K: Foxhole");
            DrawRect(FoxBg, FoxBtn.Min.X, FoxBtn.Min.Y, FoxBtn.GetSize().X, FoxBtn.GetSize().Y);
            DrawRect(FoxAccent, FoxBtn.Min.X, FoxBtn.Min.Y, 2.5f, FoxBtn.GetSize().Y);
            Text(FoxLabel, {FoxBtn.GetCenter().X, FoxBtn.Min.Y + 3.5}, Pale, 0.88f, true);

            if (SelectedUnit->HasWoundedSoldiers() || SelectedUnit->IsRenderingAid())
            {
                const FBox2D AidBtn = AidButtonBounds(Height);
                const bool bAidActive = SelectedUnit->IsRenderingAid();
                DrawRect(bAidActive ? FLinearColor(0.11f, 0.28f, 0.27f, 0.98f) : FLinearColor(0.18f, 0.12f, 0.05f, 0.96f),
                    AidBtn.Min.X, AidBtn.Min.Y, AidBtn.GetSize().X, AidBtn.GetSize().Y);
                DrawRect(bAidActive ? Cyan : Warm, AidBtn.Min.X, AidBtn.Min.Y, 2.5f, AidBtn.GetSize().Y);
                Text(bAidActive ? TEXT("Aiding...") : TEXT("H: Aid"),
                    {AidBtn.GetCenter().X, AidBtn.Min.Y + 3.5}, Pale, 0.92f, true);
            }

            if (SelectedUnit->GetSide() == ERiverfrontSide::Allied)
            {
                const FBox2D PSec = PostureSectionBounds(Height, PanelOffset);
                const FBox2D ASec = ActionSectionBounds(Height, PanelOffset);
                const FLinearColor SecBg(0.032f, 0.052f, 0.062f, 0.94f);

                // --- Dedicated POSTURE Section (persistent until changed: Defensive / Tactical) ---
                DrawRect(SecBg, PSec.Min.X, PSec.Min.Y, PSec.GetSize().X, PSec.GetSize().Y);
                DrawRect(FLinearColor(0.24f, 0.62f, 0.74f, 0.75f), PSec.Min.X, PSec.Min.Y, PSec.GetSize().X, 1.5f);
                Text(TEXT("POSTURE"), {PSec.Min.X + 7.0, PSec.Min.Y + 2.5}, Cyan, 0.74f, false);
                Text(TEXT("[Y]"), {PSec.Max.X - 22.0, PSec.Min.Y + 2.5}, Muted, 0.72f, false);

                const ERiverfrontAttackPosture ActivePosture = SelectedUnit->GetAttackPosture();
                static const TCHAR* PLabels[2] = {TEXT("Defensive"), TEXT("Tactical")};
                static const ERiverfrontAttackPosture PVals[2] = {
                    ERiverfrontAttackPosture::Defensive,
                    ERiverfrontAttackPosture::Tactical
                };
                static const FLinearColor PAccents[2] = {
                    FLinearColor(0.42f, 0.72f, 0.97f, 1.0f),
                    FLinearColor(0.18f, 0.90f, 0.84f, 1.0f)
                };
                static const FLinearColor PBgs[2] = {
                    FLinearColor(0.08f, 0.18f, 0.28f, 0.98f),
                    FLinearColor(0.07f, 0.26f, 0.28f, 0.98f)
                };
                for (int32 p = 0; p < 2; ++p)
                {
                    const FBox2D PBtn = PostureButtonBounds(Height, PanelOffset, p);
                    const bool bOn = (ActivePosture == PVals[p]);
                    DrawRect(bOn ? PBgs[p] : FLinearColor(0.045f, 0.068f, 0.075f, 0.96f),
                        PBtn.Min.X, PBtn.Min.Y, PBtn.GetSize().X, PBtn.GetSize().Y);
                    DrawRect(bOn ? PAccents[p] : Muted, PBtn.Min.X, PBtn.Min.Y, PBtn.GetSize().X, bOn ? 2.0f : 1.0f);
                    Text(PLabels[p], {PBtn.GetCenter().X, PBtn.Min.Y + 3.5}, bOn ? Pale : Muted, 0.86f, true);
                }

                // --- Dedicated ACTION Section (one-shot lifecycle: Fire and Maneuver) ---
                DrawRect(SecBg, ASec.Min.X, ASec.Min.Y, ASec.GetSize().X, ASec.GetSize().Y);
                DrawRect(FLinearColor(0.95f, 0.56f, 0.24f, 0.85f), ASec.Min.X, ASec.Min.Y, ASec.GetSize().X, 1.5f);
                Text(TEXT("ACTION"), {ASec.Min.X + 7.0, ASec.Min.Y + 2.5}, Warm, 0.74f, false);
                Text(TEXT("[M]"), {ASec.Max.X - 24.0, ASec.Min.Y + 2.5}, Muted, 0.72f, false);

                const FBox2D FMBtn = FireAndManeuverButtonBounds(Height, PanelOffset);
                const ERiverfrontFlankPhase FPhase = SelectedUnit->GetFlankPhase();
                const bool bActionActive = SelectedUnit->IsFireAndManeuverActive();
                const bool bBurst = SelectedUnit->IsFlankBurstActive(HudNowCard);
                const FString FMLabel = !bActionActive
                    ? TEXT("Fire & Maneuver")
                    : (bBurst
                        ? FString::Printf(TEXT("FLANK BURST! (%.0fs)"), FMath::CeilToDouble(SelectedUnit->GetFlankBurstRemaining(HudNowCard)))
                        : ((FPhase == ERiverfrontFlankPhase::Crossing) ? TEXT("M&F: FLANKING (Cancel)") : TEXT("M&F: SMOKE... (Cancel)")));
                const FLinearColor FMBg = bBurst
                    ? FLinearColor(0.38f, 0.22f, 0.05f, 0.98f)
                    : (bActionActive ? FLinearColor(0.30f, 0.13f, 0.06f, 0.98f) : FLinearColor(0.08f, 0.09f, 0.08f, 0.96f));
                const FLinearColor FMAccent = bBurst
                    ? FLinearColor(1.0f, 0.82f, 0.22f, 1.0f)
                    : (bActionActive ? FLinearColor(1.0f, 0.48f, 0.22f, 1.0f) : FLinearColor(0.84f, 0.56f, 0.30f, 0.92f));
                DrawRect(FMBg, FMBtn.Min.X, FMBtn.Min.Y, FMBtn.GetSize().X, FMBtn.GetSize().Y);
                DrawRect(FMAccent, FMBtn.Min.X, FMBtn.Min.Y, FMBtn.GetSize().X, bActionActive ? 2.5f : 1.0f);
                Text(FMLabel, {FMBtn.GetCenter().X, FMBtn.Min.Y + 3.5}, bActionActive ? Pale : FLinearColor(0.92f, 0.84f, 0.72f, 1.0f), 0.84f, true);

                // --- Crisp Hover Tooltips matching exact Posture & Action definitions ---
                FVector2D HoverMouse;
                if (Controller.GetMousePosition(HoverMouse.X, HoverMouse.Y))
                {
                    const TCHAR* TipTitle = nullptr;
                    const TCHAR* TipLine1 = nullptr;
                    const TCHAR* TipLine2 = nullptr;
                    FLinearColor TipAccent = Cyan;
                    if (PostureButtonBounds(Height, PanelOffset, 0).IsInsideOrOn(HoverMouse))
                    {
                        TipTitle = TEXT("DEFENSIVE  (POSTURE)");
                        TipLine1 = TEXT("Individual soldiers maximize cover and concealment");
                        TipLine2 = TEXT("over finding an optimal firing solution on targets.");
                        TipAccent = PAccents[0];
                    }
                    else if (PostureButtonBounds(Height, PanelOffset, 1).IsInsideOrOn(HoverMouse))
                    {
                        TipTitle = TEXT("TACTICAL  (POSTURE)");
                        TipLine1 = TEXT("Soldiers actively seek optimal firing solutions while");
                        TipLine2 = TEXT("minimizing exposure by staying in cover/concealment.");
                        TipAccent = PAccents[1];
                    }
                    else if (FMBtn.IsInsideOrOn(HoverMouse))
                    {
                        TipTitle = TEXT("FIRE & MANEUVER  (ACTION — CLICK TO START / CANCEL)");
                        TipLine1 = TEXT("Alpha suppresses while Bravo flanks to optimal cover, then");
                        TipLine2 = TEXT("fires a short bonus-damage burst before resuming normal fire.");
                        TipAccent = FMAccent;
                    }
                    if (TipTitle)
                    {
                        const double TipY = PSec.Min.Y - 56.0;
                        DrawRect(FLinearColor(0.025f, 0.042f, 0.050f, 0.96f), 17.0, TipY, 399.0, 50.0);
                        DrawRect(TipAccent, 17.0, TipY, 399.0, 2.0f);
                        Text(TipTitle, {24.0, TipY + 5.0}, TipAccent, 0.80f, false);
                        Text(TipLine1, {24.0, TipY + 20.0}, Pale, 0.78f, false);
                        Text(TipLine2, {24.0, TipY + 33.5}, Muted, 0.78f, false);
                    }
                }
            }
        }
        if (Controller.IsAT4OrderMode() && bSquadSelected)
        {
            auto DrawAT4Ring = [&](FVector2D Center2D, double RadiusM, FLinearColor Color, float Thickness, int32 Segments)
            {
                FVector2D Prev = FVector2D::ZeroVector;
                bool bPrev = false;
                for (int32 i = 0; i <= Segments; ++i)
                {
                    const double Ang = 2.0 * UE_PI * i / Segments;
                    const FVector2D Pt2D = Center2D + FVector2D(FMath::Cos(Ang) * RadiusM, FMath::Sin(Ang) * RadiusM);
                    const FVector WorldPt(Pt2D.X * Metre, Pt2D.Y * Metre, Controller.GetSurfaceZ(Pt2D) * Metre + 8.0);
                    FVector2D Screen;
                    const bool bVis = Controller.ProjectWorldLocationToScreen(WorldPt, Screen);
                    if (bVis && bPrev)
                    {
                        DrawLine(Prev.X, Prev.Y, Screen.X, Screen.Y, Color, Thickness);
                    }
                    bPrev = bVis;
                    if (bVis) Prev = Screen;
                }
            };
            const FVector2D Origin2D = SelectedUnit->GetGroundPosition();
            DrawAT4Ring(Origin2D, RiverfrontAT4MaxRange, FLinearColor(0.95f, 0.78f, 0.24f, 0.56f), 1.6f, 44);
            DrawAT4Ring(Origin2D, RiverfrontAT4MinRange, FLinearColor(0.95f, 0.34f, 0.24f, 0.52f), 1.3f, 24);
            FVector2D CursorGround;
            if (Controller.GetGroundPointAtCursor(CursorGround))
            {
                const double DistM = FVector2D::Distance(Origin2D, CursorGround);
                const bool bInRange = DistM >= RiverfrontAT4MinRange && DistM <= RiverfrontAT4MaxRange;
                const FLinearColor LineCol = bInRange
                    ? FLinearColor(0.98f, 0.82f, 0.26f, 0.92f)
                    : FLinearColor(0.95f, 0.32f, 0.24f, 0.82f);
                FVector2D StartSc, EndSc;
                const FVector StartW(Origin2D.X * Metre, Origin2D.Y * Metre, Controller.GetSurfaceZ(Origin2D) * Metre + 140.0);
                const FVector EndW(CursorGround.X * Metre, CursorGround.Y * Metre, Controller.GetSurfaceZ(CursorGround) * Metre + 80.0);
                if (Controller.ProjectWorldLocationToScreen(StartW, StartSc)
                    && Controller.ProjectWorldLocationToScreen(EndW, EndSc))
                {
                    DrawLine(StartSc.X, StartSc.Y, EndSc.X, EndSc.Y, LineCol, 2.0f);
                    const FString Tag = DistM < RiverfrontAT4MinRange
                        ? FString::Printf(TEXT("TOO CLOSE (%.0fm < %.0fm)"), DistM, RiverfrontAT4MinRange)
                        : (DistM > RiverfrontAT4MaxRange
                            ? FString::Printf(TEXT("OUT OF RANGE (%.0fm > %.0fm)"), DistM, RiverfrontAT4MaxRange)
                            : FString::Printf(TEXT("AT4 HEAT (%.0fm)"), DistM));
                    Text(Tag, EndSc + FVector2D(0.0, -24.0), LineCol, 0.92f, true);
                }
                DrawAT4Ring(CursorGround, RiverfrontAT4BlastRadius, LineCol, 1.5f, 24);
            }
        }
        if (Controller.IsSuppressOrderMode() && bSquadSelected)
        {
            auto DrawSupRing = [&](FVector2D Center2D, double RadiusM, FLinearColor Color, float Thickness, int32 Segments)
            {
                FVector2D Prev = FVector2D::ZeroVector;
                bool bPrev = false;
                for (int32 i = 0; i <= Segments; ++i)
                {
                    const double Ang = 2.0 * UE_PI * i / Segments;
                    const FVector2D Pt2D = Center2D + FVector2D(FMath::Cos(Ang) * RadiusM, FMath::Sin(Ang) * RadiusM);
                    const FVector WorldPt(Pt2D.X * Metre, Pt2D.Y * Metre, Controller.GetSurfaceZ(Pt2D) * Metre + 7.0);
                    FVector2D Screen;
                    const bool bVis = Controller.ProjectWorldLocationToScreen(WorldPt, Screen);
                    if (bVis && bPrev)
                    {
                        DrawLine(Prev.X, Prev.Y, Screen.X, Screen.Y, Color, Thickness);
                    }
                    bPrev = bVis;
                    if (bVis) Prev = Screen;
                }
            };

            const FVector2D SquadPos = SelectedUnit->GetGroundPosition();
            DrawSupRing(SquadPos, RiverfrontSuppressMaxRange, FLinearColor(1.0f, 0.72f, 0.22f, 0.65f), 1.6f, 44);
            FVector2D Mouse, Ground;
            if (Controller.GetMousePosition(Mouse.X, Mouse.Y) && Controller.GetGroundPointAtCursor(Ground))
            {
                const double Dist = FVector2D::Distance(SquadPos, Ground);
                const bool bOutOfRange = Dist > RiverfrontSuppressMaxRange;
                const FLinearColor ZoneCol = bOutOfRange
                    ? FLinearColor(1.0f, 0.32f, 0.24f, 0.85f)
                    : FLinearColor(1.0f, 0.76f, 0.24f, 0.90f);
                DrawSupRing(Ground, RiverfrontSuppressRadius, ZoneCol, 2.0f, 28);
                DrawSupRing(Ground, 1.2, FLinearColor(ZoneCol.R, ZoneCol.G, ZoneCol.B, 0.55f), 1.3f, 16);
                const FString Tag = bOutOfRange
                    ? FString::Printf(TEXT("OUT OF RANGE (%.0fm / %.0fm)"), Dist, RiverfrontSuppressMaxRange)
                    : FString::Printf(TEXT("SUPPRESSIVE ZONE (%.0fm)"), Dist);
                Text(Tag, Mouse + FVector2D(0.0, -24.0), ZoneCol, 0.92f, true);
            }
        }
        if (Controller.IsSmokeOrderMode() && bSquadSelected)
        {
            auto DrawGroundRing = [&](FVector2D Center2D, double RadiusM, FLinearColor Color, float Thickness, int32 Segments)
            {
                FVector2D Prev = FVector2D::ZeroVector;
                bool bPrev = false;
                for (int32 i = 0; i <= Segments; ++i)
                {
                    const double Ang = 2.0 * UE_PI * i / Segments;
                    const FVector2D Pt2D = Center2D + FVector2D(FMath::Cos(Ang) * RadiusM, FMath::Sin(Ang) * RadiusM);
                    const FVector WorldPt(Pt2D.X * Metre, Pt2D.Y * Metre, Controller.GetSurfaceZ(Pt2D) * Metre + 7.0);
                    FVector2D Screen;
                    const bool bVis = Controller.ProjectWorldLocationToScreen(WorldPt, Screen);
                    if (bVis && bPrev)
                    {
                        DrawLine(Prev.X, Prev.Y, Screen.X, Screen.Y, Color, Thickness);
                    }
                    bPrev = bVis;
                    if (bVis) Prev = Screen;
                }
            };

            const FVector2D SquadPos = SelectedUnit->GetGroundPosition();
            const FLinearColor SmokeCyan(0.78f, 0.94f, 1.0f, 0.68f);
            // Max smoke throw range ring (30 m) + Min throw range ring (6 m)
            DrawGroundRing(SquadPos, RiverfrontSmokeGrenadeMaxRange, SmokeCyan, 1.6f, 40);
            DrawGroundRing(SquadPos, RiverfrontSmokeGrenadeMinRange, FLinearColor(0.95f, 0.62f, 0.42f, 0.48f), 1.3f, 24);

            FVector2D Mouse, Ground;
            if (Controller.GetMousePosition(Mouse.X, Mouse.Y) && Controller.GetGroundPointAtCursor(Ground))
            {
                const FVector2D Delta = Ground - SquadPos;
                const double Dist = Delta.Size();
                const FVector2D FwdDir = Delta.IsNearlyZero() ? FVector2D(1.0, 0.0) : Delta / Dist;
                const FVector2D RightDir(-FwdDir.Y, FwdDir.X);
                const bool bTooClose = Dist < RiverfrontSmokeGrenadeMinRange;
                const bool bOutOfRange = Dist > RiverfrontSmokeGrenadeMaxRange;
                const FLinearColor PreviewCol = bTooClose ? Opfor : (bOutOfRange ? Warm : FLinearColor(0.84f, 0.96f, 1.0f, 0.92f));

                // Oriented billowing smoke cloud preview oval (~7.7 m wide x ~4.3 m deep across the throw axis)
                constexpr int32 OvalSegs = 32;
                FVector2D PrevOval = FVector2D::ZeroVector;
                bool bPrevOval = false;
                for (int32 i = 0; i <= OvalSegs; ++i)
                {
                    const double Ang = 2.0 * UE_PI * i / OvalSegs;
                    const FVector2D Pt2D = Ground + RightDir * (FMath::Cos(Ang) * 3.85) + FwdDir * (FMath::Sin(Ang) * 2.15);
                    const FVector WorldPt(Pt2D.X * Metre, Pt2D.Y * Metre, Controller.GetSurfaceZ(Pt2D) * Metre + 8.0);
                    FVector2D Screen;
                    const bool bVis = Controller.ProjectWorldLocationToScreen(WorldPt, Screen);
                    if (bVis && bPrevOval)
                    {
                        DrawLine(PrevOval.X, PrevOval.Y, Screen.X, Screen.Y, PreviewCol, 2.0f);
                    }
                    bPrevOval = bVis;
                    if (bVis) PrevOval = Screen;
                }
                DrawGroundRing(Ground, 1.35, FLinearColor(PreviewCol.R, PreviewCol.G, PreviewCol.B, 0.45f), 1.2f, 16);

                // Parabolic lob arc preview when within throw range
                if (!bTooClose && !bOutOfRange)
                {
                    const FVector StartW(SquadPos.X * Metre, SquadPos.Y * Metre, Controller.GetSurfaceZ(SquadPos) * Metre + 152.0);
                    const FVector EndW(Ground.X * Metre, Ground.Y * Metre, Controller.GetSurfaceZ(Ground) * Metre + 8.0);
                    const double ArcPeak = FMath::Clamp(Dist * Metre * 0.21, 300.0, 820.0);
                    constexpr int32 ArcSegs = 18;
                    FVector2D Prev = FVector2D::ZeroVector;
                    bool bPrev = false;
                    for (int32 s = 0; s <= ArcSegs; ++s)
                    {
                        const double T = double(s) / double(ArcSegs);
                        const FVector Pt = FMath::Lerp(StartW, EndW, T) + FVector(0.0, 0.0, 4.0 * ArcPeak * T * (1.0 - T));
                        FVector2D Screen;
                        const bool bVis = Controller.ProjectWorldLocationToScreen(Pt, Screen);
                        if (bVis && bPrev)
                        {
                            DrawLine(Prev.X, Prev.Y, Screen.X, Screen.Y, FLinearColor(0.84f, 0.95f, 1.0f, 0.78f), 1.6f);
                        }
                        bPrev = bVis;
                        if (bVis) Prev = Screen;
                    }
                }

                DrawLine(Mouse.X - 11.0f, Mouse.Y, Mouse.X - 4.0f, Mouse.Y, PreviewCol, 1.9f);
                DrawLine(Mouse.X + 4.0f, Mouse.Y, Mouse.X + 11.0f, Mouse.Y, PreviewCol, 1.9f);
                DrawLine(Mouse.X, Mouse.Y - 11.0f, Mouse.X, Mouse.Y - 4.0f, PreviewCol, 1.9f);
                DrawLine(Mouse.X, Mouse.Y + 4.0f, Mouse.X, Mouse.Y + 11.0f, PreviewCol, 1.9f);

                const bool bCovered = SelectedUnit->IsInCoverPosition(Ground);
                const FString Cue = bTooClose
                    ? FString::Printf(TEXT("TOO CLOSE (%.0fm < %.0fm MIN)"), Dist, RiverfrontSmokeGrenadeMinRange)
                    : (bOutOfRange
                        ? (bCovered
                            ? FString::Printf(TEXT("OUT OF RANGE — HOLDING COVER (%.0fm / %.0fm)"), Dist, RiverfrontSmokeGrenadeMaxRange)
                            : FString::Printf(TEXT("MOVE & THROW SMOKE (%.0fm / %.0fm)"), Dist, RiverfrontSmokeGrenadeMaxRange))
                        : FString::Printf(TEXT("M18 SMOKE  %.0fm  [BLOCKS LOS >14m]"), Dist));
                Text(Cue, {Mouse.X + 15.0, Mouse.Y - 18.0}, PreviewCol, 0.96f);
            }
        }
        else if (Controller.IsFragOrderMode() && bSquadSelected)
        {
            auto DrawGroundRing = [&](FVector2D Center2D, double RadiusM, FLinearColor Color, float Thickness, int32 Segments)
            {
                FVector2D Prev = FVector2D::ZeroVector;
                bool bPrev = false;
                for (int32 i = 0; i <= Segments; ++i)
                {
                    const double Ang = 2.0 * UE_PI * i / Segments;
                    const FVector2D Pt2D = Center2D + FVector2D(FMath::Cos(Ang) * RadiusM, FMath::Sin(Ang) * RadiusM);
                    const FVector WorldPt(Pt2D.X * Metre, Pt2D.Y * Metre, Controller.GetSurfaceZ(Pt2D) * Metre + 7.0);
                    FVector2D Screen;
                    const bool bVis = Controller.ProjectWorldLocationToScreen(WorldPt, Screen);
                    if (bVis && bPrev)
                    {
                        DrawLine(Prev.X, Prev.Y, Screen.X, Screen.Y, Color, Thickness);
                    }
                    bPrev = bVis;
                    if (bVis) Prev = Screen;
                }
            };

            const FVector2D SquadPos = SelectedUnit->GetGroundPosition();
            // Max throw range ring (32 m) + Min safe throw range ring (8 m)
            DrawGroundRing(SquadPos, RiverfrontHandGrenadeMaxRange, FLinearColor(0.62f, 0.88f, 0.56f, 0.62f), 1.6f, 40);
            DrawGroundRing(SquadPos, RiverfrontHandGrenadeMinRange, FLinearColor(1.0f, 0.42f, 0.28f, 0.48f), 1.3f, 24);

            FVector2D Mouse, Ground;
            if (Controller.GetMousePosition(Mouse.X, Mouse.Y) && Controller.GetGroundPointAtCursor(Ground))
            {
                const double Dist = FVector2D::Distance(SquadPos, Ground);
                const bool bTooClose = Dist < RiverfrontHandGrenadeMinRange;
                const bool bOutOfRange = Dist > RiverfrontHandGrenadeMaxRange;
                bool bFriendlyInBlast = false;
                for (const ARiverfrontUnit* Other : Controller.GetUnits())
                {
                    if (Other && Other->IsAlive() && !Other->IsEmbarked() && !Other->IsAircraft()
                        && Other->GetSide() == SelectedUnit->GetSide())
                    {
                        const double D = FMath::Min(FVector2D::Distance(Other->GetGroundPosition(), Ground),
                            Other->NearestLivingSoldierDistanceM(Ground) + 0.75);
                        if (D <= RiverfrontHandGrenadeBlastRadius)
                        {
                            bFriendlyInBlast = true;
                            break;
                        }
                    }
                }
                const FLinearColor BlastCol = (bTooClose || bFriendlyInBlast) ? Opfor : (bOutOfRange ? Warm : FLinearColor(1.0f, 0.68f, 0.26f, 0.92f));
                // Blast radius preview ring (5.5 m)
                DrawGroundRing(Ground, RiverfrontHandGrenadeBlastRadius, BlastCol, 2.0f, 28);

                // Parabolic lob preview arc over intervening cover walls when within throw range
                if (!bTooClose && !bOutOfRange)
                {
                    const FVector StartW(SquadPos.X * Metre, SquadPos.Y * Metre, Controller.GetSurfaceZ(SquadPos) * Metre + 152.0);
                    const FVector EndW(Ground.X * Metre, Ground.Y * Metre, Controller.GetSurfaceZ(Ground) * Metre + 8.0);
                    const double ArcPeak = FMath::Clamp(Dist * Metre * 0.24, 340.0, 880.0);
                    constexpr int32 ArcSegs = 18;
                    FVector2D Prev = FVector2D::ZeroVector;
                    bool bPrev = false;
                    for (int32 s = 0; s <= ArcSegs; ++s)
                    {
                        const double T = double(s) / double(ArcSegs);
                        const FVector Pt = FMath::Lerp(StartW, EndW, T) + FVector(0.0, 0.0, 4.0 * ArcPeak * T * (1.0 - T));
                        FVector2D Screen;
                        const bool bVis = Controller.ProjectWorldLocationToScreen(Pt, Screen);
                        if (bVis && bPrev)
                        {
                            DrawLine(Prev.X, Prev.Y, Screen.X, Screen.Y, FLinearColor(0.98f, 0.80f, 0.42f, 0.72f), 1.6f);
                        }
                        bPrev = bVis;
                        if (bVis) Prev = Screen;
                    }
                }

                // Aiming reticle + crisp status readout
                DrawLine(Mouse.X - 11.0f, Mouse.Y, Mouse.X - 4.0f, Mouse.Y, BlastCol, 1.9f);
                DrawLine(Mouse.X + 4.0f, Mouse.Y, Mouse.X + 11.0f, Mouse.Y, BlastCol, 1.9f);
                DrawLine(Mouse.X, Mouse.Y - 11.0f, Mouse.X, Mouse.Y - 4.0f, BlastCol, 1.9f);
                DrawLine(Mouse.X, Mouse.Y + 4.0f, Mouse.X, Mouse.Y + 11.0f, BlastCol, 1.9f);

                const bool bCovered = SelectedUnit->IsInCoverPosition(Ground);
                const FString Cue = bTooClose
                    ? FString::Printf(TEXT("TOO CLOSE (%.0fm < %.0fm MIN)"), Dist, RiverfrontHandGrenadeMinRange)
                    : (bOutOfRange
                        ? (bCovered
                            ? FString::Printf(TEXT("OUT OF RANGE — HOLDING COVER (%.0fm / %.0fm)"), Dist, RiverfrontHandGrenadeMaxRange)
                            : FString::Printf(TEXT("MOVE & THROW FRAG (%.0fm / %.0fm)"), Dist, RiverfrontHandGrenadeMaxRange))
                        : FString::Printf(TEXT("M67 FRAG  %.0fm  [5.5m BLAST]"), Dist));
                Text(Cue, {Mouse.X + 15.0, Mouse.Y - 18.0}, BlastCol, 0.96f);
                if (bFriendlyInBlast)
                {
                    Text(TEXT("! DANGER CLOSE: FRIENDLY IN BLAST !"), {Mouse.X + 15.0, Mouse.Y - 3.0}, Opfor, 0.92f);
                }
            }
        }
        else if (Controller.IsBoundOrderMode())
        {
            FVector2D Mouse, Ground;
            if (Controller.GetMousePosition(Mouse.X, Mouse.Y) && Controller.GetGroundPointAtCursor(Ground))
            {
                DrawLine(Mouse.X - 10.0f, Mouse.Y, Mouse.X + 10.0f, Mouse.Y, Cyan, 1.8f);
                DrawLine(Mouse.X, Mouse.Y - 10.0f, Mouse.X, Mouse.Y + 10.0f, Cyan, 1.8f);
                Text(FString::Printf(TEXT("BOUND OVERWATCH  (%.0f, %.0f)"), Ground.X, Ground.Y), {Mouse.X + 14.0, Mouse.Y - 16.0}, Cyan, 0.95f);
            }
        }
        else
        {
            FVector2D CoverCenter, CoverAlong, CoverNormal;
            double CoverLen = 0.0;
            bool bBuildingCover = false;
            ERiverfrontHoverCoverKind CoverKind = ERiverfrontHoverCoverKind::None;
            FVector2D Mouse;
            if (Controller.GetHoverCoverInfo(CoverCenter, CoverAlong, CoverNormal, CoverLen, bBuildingCover, &CoverKind)
                && Controller.GetMousePosition(Mouse.X, Mouse.Y))
            {
                const FLinearColor CoverIconCol(0.24f, 0.94f, 0.68f, 1.0f);
                const FLinearColor CoverFillCol(0.03f, 0.14f, 0.11f, 0.90f);
                // Highlight the cover edge on the ground so the player sees the snap line
                const double HalfSpan = FMath::Max(0.8, CoverLen * 0.46);
                const FVector2D P0 = CoverCenter - CoverAlong * HalfSpan;
                const FVector2D P1 = CoverCenter + CoverAlong * HalfSpan;
                const double Z0 = (Controller.GetSurfaceZ(P0) + 0.12) * Metre;
                const double Z1 = (Controller.GetSurfaceZ(P1) + 0.12) * Metre;
                FVector2D S0, S1;
                if (Controller.ProjectWorldLocationToScreen(FVector(P0.X * Metre, P0.Y * Metre, Z0), S0)
                    && Controller.ProjectWorldLocationToScreen(FVector(P1.X * Metre, P1.Y * Metre, Z1), S1))
                {
                    DrawLine(S0.X, S0.Y, S1.X, S1.Y, CoverIconCol, 2.8f);
                }

                // Draw tactical shield + cover-entry chevron cursor icon centered at mouse pointer
                const float CX = static_cast<float>(Mouse.X);
                const float CY = static_cast<float>(Mouse.Y);
                DrawRect(CoverFillCol, CX - 9.0f, CY - 10.0f, 18.0f, 13.0f);
                // Shield perimeter (top edge, vertical sides, tapered bottom point)
                DrawLine(CX - 9.5f, CY - 10.5f, CX + 9.5f, CY - 10.5f, CoverIconCol, 2.2f);
                DrawLine(CX - 9.5f, CY - 10.5f, CX - 9.5f, CY + 2.5f, CoverIconCol, 2.2f);
                DrawLine(CX + 9.5f, CY - 10.5f, CX + 9.5f, CY + 2.5f, CoverIconCol, 2.2f);
                DrawLine(CX - 9.5f, CY + 2.5f, CX, CY + 12.0f, CoverIconCol, 2.2f);
                DrawLine(CX + 9.5f, CY + 2.5f, CX, CY + 12.0f, CoverIconCol, 2.2f);
                // Inner downward cover-entry chevron + parapet bar
                DrawLine(CX - 4.5f, CY - 5.5f, CX, CY - 0.5f, Pale, 1.8f);
                DrawLine(CX + 4.5f, CY - 5.5f, CX, CY - 0.5f, Pale, 1.8f);
                DrawLine(CX - 5.0f, CY + 2.8f, CX + 5.0f, CY + 2.8f, CoverIconCol, 1.8f);
                const TCHAR* CoverLabel = (CoverKind == ERiverfrontHoverCoverKind::BuildingWall) ? TEXT("STACK")
                    : (CoverKind == ERiverfrontHoverCoverKind::TreeLine ? TEXT("TREE COVER")
                        : (CoverKind == ERiverfrontHoverCoverKind::Rock ? TEXT("ROCK COVER") : TEXT("COVER")));
                Text(CoverLabel, {CX, CY + 15.0}, CoverIconCol, 0.85f, true);
            }
        }
    }
    else
    {
        Text(Controller.IsSandboxMode() ? TEXT("Click a unit or use Sandbox panel") : TEXT("Left-click a blue marker"), {29, Height - 56}, Muted, 1.03f);
    }
    }

    if (!Controller.GetNotice().IsEmpty())
    {
        const float NoticeLift = (bSquadSelected && SelectedUnit && SelectedUnit->GetSide() == ERiverfrontSide::Allied) ? 46.0f : 0.0f;
        Text(Controller.GetNotice(), {20, Height - 114 - PanelOffset - NoticeLift}, Warm, 1.06f);
    }

    DrawRect(Slate, 17, 17, 212, 43);
    if (Controller.IsNaturalValleyMode())
    {
        Text(TEXT("NATURAL VALLEY"), {28, 22}, Cyan, 1.35f);
        Text(FString::Printf(TEXT("1008x1008m  |  %s  |  %s"),
            Controller.IsNaturalValleyAridBiome() ? TEXT("ARID") : TEXT("TEMPERATE"),
            Controller.IsLowAngle() ? TEXT("LOW") : TEXT("TOP")), {28, 42}, Muted, 0.88f);
        DrawSandboxControls(Controller);
    }
    else if (Controller.IsSandboxMode())
    {
        const double TacticalSize = Controller.GetSandboxSize() * RiverfrontTacticalMetresPerUnit;
        Text(TEXT("SANDBOX"), {28, 22}, Cyan, 1.35f);
        Text(FString::Printf(TEXT("%.0fx%.0fm  |  20m GRID  |  %s"), TacticalSize, TacticalSize,
            Controller.IsLowAngle() ? TEXT("LOW") : TEXT("TOP")), {28, 42}, Muted, 0.88f);
        DrawSandboxControls(Controller);
    }
    else
    {
        Text(Controller.IsAfghanVillageMode() ? TEXT("AFGHAN VALLEY") : TEXT("RIVERFRONT"), {28, 22}, Pale, 1.35f);
        Text(Controller.IsLowAngle() ? TEXT("LOW CAMERA") : TEXT("TACTICAL OVERVIEW"), {28, 42}, Muted, 0.95f);
    }
    if (!Controller.GetMortarRadioCaption().IsEmpty())
    {
        float Width = 0.0f;
        float LineHeight = 0.0f;
        const FString& Caption = Controller.GetMortarRadioCaption();
        GetTextSize(Caption, Width, LineHeight, GEngine->GetSmallFont(), 1.0f);
        const float RadioX = Controller.IsSandboxMode() ? 240.0f : 17.0f;
        const float RadioY = Controller.IsSandboxMode() ? 74.0f : 71.0f;
        const float RadioScale = FMath::Min(1.06f, FMath::Max(0.0f, Canvas->ClipX - RadioX - 245.0f) / FMath::Max(Width, 1.0f));
        DrawRect(Slate, RadioX, RadioY, Width * RadioScale + 24, 28);
        DrawRect(Cyan, RadioX, RadioY, 2, 28);
        Text(Caption, {RadioX + 12, RadioY + 6}, Pale, RadioScale);
    }
    if (!Controller.GetApacheRadioCaption().IsEmpty())
    {
        float Width = 0.0f;
        float LineHeight = 0.0f;
        const FString& Caption = Controller.GetApacheRadioCaption();
        GetTextSize(Caption, Width, LineHeight, GEngine->GetSmallFont(), 1.0f);
        const float RadioX = Controller.IsSandboxMode() ? 240.0f : 17.0f;
        const float BaseY = Controller.IsSandboxMode() ? 74.0f : 71.0f;
        const float RadioY = Controller.GetMortarRadioCaption().IsEmpty() ? BaseY : (BaseY + 34.0f);
        const float RadioScale = FMath::Min(1.06f, FMath::Max(0.0f, Canvas->ClipX - RadioX - 245.0f) / FMath::Max(Width, 1.0f));
        DrawRect(Slate, RadioX, RadioY, Width * RadioScale + 24, 28);
        DrawRect(Warm, RadioX, RadioY, 2, 28);
        Text(Caption, {RadioX + 12, RadioY + 6}, FLinearColor(1.0f, 0.90f, 0.62f, 1.0f), RadioScale);
    }
    const int32 AlliedCount = Controller.GetActiveCount(ERiverfrontSide::Allied);
    const int32 OpforCount = Controller.GetActiveCount(ERiverfrontSide::Opfor);
    const float StatusX = Canvas->ClipX - 227.0f;
    DrawRect(Slate, StatusX, 17, 210, 53);
    Text(FString::Printf(TEXT("ALLIES  %d"), AlliedCount), {StatusX + 12, 23}, Allied, 1.23f);
    Text(FString::Printf(TEXT("OPFOR  %d"), OpforCount), {StatusX + 118, 23}, Opfor, 1.23f);
    const TCHAR* EncounterStatus = Controller.IsSandboxMode()
        ? (Controller.IsSandboxAIEnabled() ? TEXT("SANDBOX  /  AI ENGAGING") : TEXT("SANDBOX  /  AI HOLD FIRE"))
        : (Controller.HasCombatStarted() ? TEXT("ENGAGEMENT ACTIVE") : TEXT("Right-click a red unit to attack"));
    if (!Controller.IsSandboxMode() && Controller.HasEncounterEnded())
    {
        EncounterStatus = AlliedCount == 0 && OpforCount == 0 ? TEXT("BOTH FORCES DEFEATED") :
            (OpforCount == 0 ? TEXT("ALLIED VICTORY") : TEXT("ALLIES DEFEATED"));
    }
    Text(EncounterStatus, {StatusX + 12, 48}, Pale, 0.96f);

    const FString Controls = Controller.IsSandboxMode()
        ? TEXT("Y Posture   M Maneuver   K Foxhole   T AT4   C Suppress   G Frag   V Smoke   B Bound   H Aid   LMB Select   RMB Move/Attack   1/2 Cam   WASD")
        : (bSquadSelected
            ? TEXT("Y Posture   M Maneuver   K Foxhole   T AT4   C Suppress   G Frag   V Smoke   B Bound   H Aid   WASD Pan   Q/E Rotate   1/2 Cam   F Focus   X Stop")
            : TEXT("WASD Pan    Q / E Rotate    1 / 2 Camera    F Focus    RMB Move / attack    X Stop    R Restart    Tab Supply"));
    if (Canvas->ClipX > 880)
    {
        float Width = 0.0f;
        float TextHeight = 0.0f;
        GetTextSize(Controls, Width, TextHeight, GEngine->GetSmallFont(), 1.0f);
        DrawRect(Slate, Canvas->ClipX - Width - 34, Height - 44, Width + 17, 25);
        Text(Controls, {Canvas->ClipX - Width - 25, Height - 38}, Pale, 1.0f);
    }
}

void ARiverfrontHUD::DrawOperational(const ARiverfrontController& Controller)
{
    const FRiverfrontShipment& Shipment = Controller.GetShipment();
    const float Width = FMath::Min(Canvas->ClipX - 70.0f, 720.0f);
    const float X = (Canvas->ClipX - Width) * 0.5f;
    const float Y = Canvas->ClipY * 0.23f;
    DrawRect(FLinearColor(0.016f, 0.023f, 0.024f, 0.71f), 0, 0, Canvas->ClipX, Canvas->ClipY);
    DrawRect(Slate, X, Y, Width, 247);
    DrawRect(Cyan, X, Y, Width, 2);
    Text(TEXT("DIVISION LOGISTICS"), {X + 24, Y + 18}, Pale, 2.05f);
    Text(TEXT("One allocation to the riverfront engagement"), {X + 24, Y + 53}, Muted, 1.15f);

    const float Begin = X + 36;
    const float End = X + Width - 36;
    const float TrackY = Y + 117;
    DrawLine(Begin, TrackY, End, TrackY, Muted, 2.0f);
    DrawRect(Cyan, Begin - 4, TrackY - 4, 8, 8);
    DrawRect(Cyan, End - 4, TrackY - 4, 8, 8);
    const double Completion = FMath::Clamp(1.0 - Shipment.TimeRemaining / Shipment.TotalTravelTime, 0.0, 1.0);
    const float Convoy = FMath::Lerp(Begin, End, static_cast<float>(Completion));
    DrawRect(Shipment.bDelivered ? Cyan : Warm, Convoy - 5, TrackY - 5, 10, 10);
    Text(TEXT("DIVISION DEPOT"), {Begin, TrackY - 29}, Pale, 1.05f);
    Text(TEXT("ALPHA"), {End - 44, TrackY - 29}, Pale, 1.05f);
    const FString Progress = Shipment.bDelivered
        ? FString::Printf(TEXT("DELIVERED  +%d AMMO"), Shipment.CargoAmmo)
        : FString::Printf(TEXT("IN TRANSIT  %d AMMO   |   ETA %s"), Shipment.CargoAmmo, *FormatTime(Shipment.TimeRemaining));
    Text(Progress, {X + 24, Y + 147}, Shipment.bDelivered ? Cyan : Warm, 1.28f);
    Text(FString::Printf(TEXT("ALPHA AVAILABLE AMMO  %d"), Shipment.AvailableAmmo), {X + 24, Y + 177}, Pale, 1.21f);
    Text(TEXT("Tab  Return to tactical view"), {X + 24, Y + 218}, Muted, 1.08f);
}
