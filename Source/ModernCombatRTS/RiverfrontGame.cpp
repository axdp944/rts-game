#include "RiverfrontGame.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Components/InputComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RiverfrontEnvironment.h"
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

FBox2D MortarModeBounds(double ViewHeight, int32 Index)
{
    const double X = 29.0 + 88.0 * Index;
    return FBox2D(FVector2D(X, ViewHeight - 104.0), FVector2D(X + 82.0, ViewHeight - 82.0));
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
    ARiverfrontEnvironment* Environment = GetWorld()->SpawnActor<ARiverfrontEnvironment>();
    Environment->Build();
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

void ARiverfrontController::SetUpRiverfront(ARiverfrontEnvironment* InEnvironment)
{
    Environment = InEnvironment;
    TacticalCamera = GetWorld()->SpawnActor<ACameraActor>();
    TacticalCamera->GetCameraComponent()->SetFieldOfView(52.0f);
    TacticalCamera->GetCameraComponent()->bConstrainAspectRatio = false;
    SetViewTarget(TacticalCamera);
    SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));

    const struct FPlacements
    {
        const TCHAR* Name;
        FVector2D Position;
        ERiverfrontUnitType Type;
        ERiverfrontSide Side = ERiverfrontSide::Allied;
    } Placements[] = {
        {TEXT("ALPHA"), {-57, -16}, ERiverfrontUnitType::Infantry},
        {TEXT("BRAVO"), {-29, -2}, ERiverfrontUnitType::Infantry},
        {TEXT("CHARLIE"), {-5, -28}, ERiverfrontUnitType::Infantry},
        {TEXT("ROVER 1"), {11, -12}, ERiverfrontUnitType::Armor},
        {TEXT("ROVER 2"), {-80, 0}, ERiverfrontUnitType::Armor},
        {TEXT("CINDER"), {-2, 7.8}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor},
        {TEXT("FLINT"), {24, -34}, ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor},
        {TEXT("LANCER"), {60, -12}, ERiverfrontUnitType::Armor, ERiverfrontSide::Opfor},
        {TEXT("JACKAL 1"), {-13, -11}, ERiverfrontUnitType::Humvee},
        {TEXT("MORTAR 1"), {-25, -33}, ERiverfrontUnitType::Mortar},
    };
    int32 SoldierCount = 0;
    for (const FPlacements& Placement : Placements)
    {
        ARiverfrontUnit* Unit = GetWorld()->SpawnActor<ARiverfrontUnit>();
        Unit->Initialize(Environment, Placement.Name, Placement.Position, Placement.Type, Placement.Side);
        Units.Add(Unit);
        if (Unit->IsMortar())
        {
            MortarSection = Unit;
        }
        SoldierCount += Unit->GetSoldierCount();
    }
    Selected = Units[0];
    LoadWeaponAudio();
    LoadMortarRadio();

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
        bCaptureMortar = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontMortarProof"));
        bCaptureMortarRadio = FParse::Param(FCommandLine::Get(), TEXT("RiverfrontMortarRadioProof"));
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
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ARiverfrontController::SelectUnit);
    InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ARiverfrontController::OrderAtCursor);
    InputComponent->BindKey(EKeys::X, IE_Pressed, this, &ARiverfrontController::StopSelected);
    InputComponent->BindKey(EKeys::R, IE_Pressed, this, &ARiverfrontController::RestartEncounter);
    InputComponent->BindKey(EKeys::F, IE_Pressed, this, &ARiverfrontController::FocusSelected);
    InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &ARiverfrontController::ToggleOperationalMap);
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
    Zoom = FMath::Min(1.48, Zoom / 0.87);
}

void ARiverfrontController::FocusSelected()
{
    if (Selected && !bOperational)
    {
        bLowAngle = true;
        Focus = Selected->GetGroundPosition();
        Zoom = 0.145;
    }
}

void ARiverfrontController::ToggleOperationalMap()
{
    bOperational = !bOperational;
}

ARiverfrontUnit* ARiverfrontController::FindUnitAtCursor() const
{
    FVector2D ScreenMouse;
    if (!GetMousePosition(ScreenMouse.X, ScreenMouse.Y))
    {
        return nullptr;
    }

    ARiverfrontUnit* Closest = nullptr;
    double Best = FMath::Square(24.0);
    for (ARiverfrontUnit* Unit : Units)
    {
        FVector2D Point;
        if (!Unit->IsAlive() || !ProjectWorldLocationToScreen(Unit->MarkerPosition(), Point))
        {
            continue;
        }
        const double Distance = FVector2D::DistSquared(Point, ScreenMouse);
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

void ARiverfrontController::SelectUnit()
{
    if (IsExitButtonHovered())
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_EXIT_BUTTON screen=%s"), bOperational ? TEXT("supply") : TEXT("tactical"));
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        return;
    }
    if (bOperational)
    {
        return;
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
    if (!Unit || Unit->GetSide() == ERiverfrontSide::Allied)
    {
        Selected = Unit;
        Notice.Reset();
    }
}

void ARiverfrontController::OrderAtCursor()
{
    if (bOperational || bEncounterEnded || !Selected || IsExitButtonHovered())
    {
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
    if (Selected->IsMortar() && Unit && AssignMortarSupport(*Unit))
    {
        return;
    }
    FVector Origin, Direction;
    if (!DeprojectMousePositionToWorld(Origin, Direction) || Direction.Z >= -0.02)
    {
        return;
    }
    // Start at the yard grade, then refine against the riverbank height.
    double Time = (236.0 - Origin.Z) / Direction.Z;
    for (int32 I = 0; I < 2; ++I)
    {
        const FVector Spot = (Origin + Direction * Time) / Metre;
        Time = (Environment->SurfaceZ(FVector2D(Spot.X, Spot.Y)) * Metre - Origin.Z) / Direction.Z;
    }
    const FVector Point = (Origin + Direction * Time) / Metre;
    const FVector2D Ground(Point.X, Point.Y);
    if (bFireRequest)
    {
        RequestMortarFire(Ground, Selected->IsInfantry() ? Selected.Get() : nullptr);
    }
    else
    {
        IssueMove(Ground);
    }
}

void ARiverfrontController::IssueMove(FVector2D Destination)
{
    if (!Selected)
    {
        return;
    }
    if (!Selected->OrderMove(Destination))
    {
        Notice = TEXT("No route to that location");
        return;
    }
    if (Selected->IsMortar())
    {
        CancelMortarMission();
        if (MortarMode == ERiverfrontMortarMode::Attached)
        {
            MortarSupportSquad.Reset();
        }
    }
    Notice.Reset();
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MOVE_ACCEPTED unit=%s x=%.1f y=%.1f"), *Selected->GetCallsign(), Destination.X, Destination.Y);
}

void ARiverfrontController::UpdateCamera(float DeltaSeconds, bool bSnap)
{
    FRotator Angle = bLowAngle ? FRotator(-14.0, -59.0, 0) : FRotator(-57.0, -70.0, 0);
    const bool bTurretDetail = bCaptureHumvee && (CaptureStage == 5 || CaptureStage == 6);
    if (bCaptureInfantryArt)
    {
        Angle = FRotator(-14.0, -127.0, 0);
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
    const double Distance = (bLowAngle ? 198.0 : 229.0) * Zoom * Metre;
    const double LowCameraHeight = bTurretDetail ? 2.58 : 0.88 + 4.5 * Zoom;
    const double Height = bLowAngle ? Environment->SurfaceZ(Focus) + LowCameraHeight : 2.5;
    const FVector Target = FVector(Focus.X, Focus.Y, Height) * Metre;
    CameraTarget = bSnap ? Target : FMath::VInterpTo(CameraTarget, Target, DeltaSeconds, 3.8f);
    CameraDistance = bSnap ? Distance : FMath::FInterpTo(CameraDistance, Distance, DeltaSeconds, 3.8f);
    const FRotator Rotation = bSnap ? Angle : FMath::RInterpTo(TacticalCamera->GetActorRotation(), Angle, DeltaSeconds, 4.7f);
    TacticalCamera->SetActorLocationAndRotation(CameraTarget - Rotation.Vector() * CameraDistance, Rotation);
}

void ARiverfrontController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    if (!TacticalCamera)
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
        Focus.X = FMath::Clamp(Focus.X, -154.0, 138.0);
        Focus.Y = FMath::Clamp(Focus.Y, -132.0, 105.0);
    }
    TickCombat();
    RunCapture(DeltaSeconds);
    UpdateCamera(DeltaSeconds);
}

void ARiverfrontController::Capture(const FString& Name)
{
    FScreenshotRequest::RequestScreenshot(FPaths::Combine(CaptureDirectory, Name + TEXT(".png")), false, false);
}

void ARiverfrontController::RunCapture(float DeltaSeconds)
{
    if (CaptureDirectory.IsEmpty())
    {
        return;
    }

    CaptureTime += DeltaSeconds;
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

void ARiverfrontHUD::DrawHUD()
{
    Super::DrawHUD();
    const ARiverfrontController* Controller = Cast<ARiverfrontController>(GetOwningPlayerController());
    if (!Canvas || !Controller || Controller->GetUnits().IsEmpty())
    {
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

void ARiverfrontHUD::DrawTactical(const ARiverfrontController& Controller)
{
    constexpr float BarWidth = 26.0f;
    const FLinearColor Allied(0.42f, 0.72f, 0.97f, 1.0f);
    const FLinearColor Opfor(1.0f, 0.34f, 0.28f, 1.0f);
    const ARiverfrontUnit* SelectedUnit = Controller.GetSelected();
    const ARiverfrontUnit* AttackTarget = SelectedUnit ? SelectedUnit->GetAttackTarget() : nullptr;

    DrawShotEffects(Controller);

    for (const ARiverfrontUnit* Unit : Controller.GetUnits())
    {
        FVector2D Reserve;
        if (Unit->IsAlive() && Unit->IsMortarSplit() &&
            Controller.ProjectWorldLocationToScreen(Unit->MortarReserveMarker(), Reserve) &&
            Reserve.X >= 45 && Reserve.Y >= 22 && Reserve.X <= Canvas->ClipX - 45 && Reserve.Y <= Canvas->ClipY - 22)
        {
            Text(TEXT("RESERVE TEAM"), Reserve, Allied, .9f, true);
        }
        FVector2D Point;
        if (!Unit->IsAlive() || !Controller.ProjectWorldLocationToScreen(Unit->MarkerPosition(), Point) ||
            Point.X < 14 || Point.Y < 14 || Point.X > Canvas->ClipX - 14 || Point.Y > Canvas->ClipY - 14)
        {
            continue;
        }

        const bool bSelected = Unit == SelectedUnit;
        const bool bEnemy = Unit->GetSide() == ERiverfrontSide::Opfor;
        const FLinearColor Mark = bEnemy ? Opfor : (bSelected ? Cyan : Allied);
        const float Size = bSelected || Unit == AttackTarget ? 7.0f : 5.0f;
        DrawLine(Point.X - Size, Point.Y, Point.X, Point.Y + Size, Mark, 1.8f);
        DrawLine(Point.X, Point.Y + Size, Point.X + Size, Point.Y, Mark, 1.8f);
        DrawLine(Point.X + Size, Point.Y, Point.X, Point.Y - Size, Mark, 1.8f);
        DrawLine(Point.X, Point.Y - Size, Point.X - Size, Point.Y, Mark, 1.8f);

        const FRiverfrontCombatState& Combat = Unit->GetCombat();
        DrawRect(Slate, Point.X - BarWidth * 0.5f, Point.Y + 10, BarWidth, 4);
        DrawRect(Mark, Point.X - BarWidth * 0.5f + 1, Point.Y + 11,
            (BarWidth - 2.0f) * (float(Combat.Health) / Combat.MaxHealth), 2);
        if (bSelected || bEnemy || Unit->IsHumvee() || Unit->IsMortar())
        {
            Text(Unit->GetCallsign(), Point + FVector2D(0, -24), Mark, 1.0f, true);
        }
    }

    const float Height = Canvas->ClipY;
    const bool bMortarSelected = SelectedUnit && SelectedUnit->IsMortar();
    const bool bSquadSelected = SelectedUnit && SelectedUnit->IsInfantry();
    const bool bInspecting = bSquadSelected && Controller.IsInspectingSquad();
    const float PanelOffset = bMortarSelected ? 94.0f : (bInspecting ? 36.0f : (bSquadSelected ? 18.0f : 0.0f));
    DrawRect(Slate, 17, Height - 91 - PanelOffset, 284, 73 + PanelOffset);
    DrawRect(Cyan, 17, Height - 91 - PanelOffset, 2, 73 + PanelOffset);
    const FString SelectionLabel = bSquadSelected && SelectedUnit->GetSide() == ERiverfrontSide::Allied
        ? SelectedUnit->GetCallsign() + TEXT("  /  US INFANTRY")
        : (SelectedUnit ? SelectedUnit->GetCallsign() : TEXT("No Allied unit selected"));
    Text(SelectionLabel, {29, Height - 83 - PanelOffset}, Pale, 1.36f);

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
        const FString UnitType = bSquadSelected ? FString::Printf(TEXT("%d SOLDIERS"), SelectedUnit->GetSoldierCount())
            : (SelectedUnit->IsHumvee() ? TEXT("HUMVEE / MK 19") : TEXT("ARMORED VEHICLE"));
        Text(FString::Printf(TEXT("%s   /   HP %d / %d"), *UnitType,
            Combat.Health, Combat.MaxHealth), {29, Height - 58 - PanelOffset}, Muted, 1.03f);
        if (bSquadSelected)
        {
            int32 Alpha = 0;
            for (int32 Index = 0; Index < SelectedUnit->GetSoldierCount(); ++Index)
            {
                Alpha += SelectedUnit->GetSoldierSpec(Index).Team == ERiverfrontTeam::Alpha;
            }
            Text(FString::Printf(TEXT("ALPHA %d        BRAVO %d"), Alpha, SelectedUnit->GetSoldierCount() - Alpha),
                {29, Height - (bInspecting ? 76.0f : 58.0f)}, Muted, 1.0f);
        }
        if (bInspecting)
        {
            const int32 Soldier = Controller.SoldierAtCursor(*SelectedUnit);
            Text(Soldier == INDEX_NONE ? TEXT("Hover a soldier to see their weapon") : SelectedUnit->SoldierWeaponName(Soldier),
                {29, Height - 58}, Soldier == INDEX_NONE ? Muted : Pale, 1.03f);
        }
        if (AttackTarget && AttackTarget->IsAlive())
        {
            const TCHAR* Order = SelectedUnit->IsAttackRouteBlocked() ? TEXT("NO CLEAR ROUTE TO") :
                (SelectedUnit->IsMoving() ? TEXT("APPROACHING") : TEXT("ENGAGING"));
            Text(FString::Printf(TEXT("%s  %s"), Order, *AttackTarget->GetCallsign()),
                {29, Height - 39}, Warm, 1.04f);
        }
        else
        {
            Text(SelectedUnit->IsMoving() ? TEXT("MOVING") : TEXT("AWAITING ORDERS"), {29, Height - 39}, Allied, 1.02f);
        }
    }
    else
    {
        Text(TEXT("Left-click a blue marker"), {29, Height - 56}, Muted, 1.03f);
    }

    if (!Controller.GetNotice().IsEmpty())
    {
        Text(Controller.GetNotice(), {20, Height - 114 - PanelOffset}, Warm, 1.06f);
    }

    DrawRect(Slate, 17, 17, 197, 43);
    Text(TEXT("RIVERFRONT"), {28, 22}, Pale, 1.35f);
    Text(Controller.IsLowAngle() ? TEXT("LOW CAMERA") : TEXT("TACTICAL OVERVIEW"), {28, 42}, Muted, 0.95f);
    if (!Controller.GetMortarRadioCaption().IsEmpty())
    {
        float Width = 0.0f;
        float LineHeight = 0.0f;
        const FString& Caption = Controller.GetMortarRadioCaption();
        GetTextSize(Caption, Width, LineHeight, GEngine->GetSmallFont(), 1.0f);
        const float RadioScale = FMath::Min(1.06f, FMath::Max(0.0f, Canvas->ClipX - 155.0f) / FMath::Max(Width, 1.0f));
        DrawRect(Slate, 17, 71, Width * RadioScale + 24, 28);
        DrawRect(Cyan, 17, 71, 2, 28);
        Text(Caption, {29, 77}, Pale, RadioScale);
    }
    const int32 AlliedCount = Controller.GetActiveCount(ERiverfrontSide::Allied);
    const int32 OpforCount = Controller.GetActiveCount(ERiverfrontSide::Opfor);
    const float StatusX = Canvas->ClipX - 227.0f;
    DrawRect(Slate, StatusX, 17, 210, 53);
    Text(FString::Printf(TEXT("ALLIES  %d"), AlliedCount), {StatusX + 12, 23}, Allied, 1.23f);
    Text(FString::Printf(TEXT("OPFOR  %d"), OpforCount), {StatusX + 118, 23}, Opfor, 1.23f);
    const TCHAR* EncounterStatus = Controller.HasCombatStarted() ? TEXT("ENGAGEMENT ACTIVE") : TEXT("Right-click a red unit to attack");
    if (Controller.HasEncounterEnded())
    {
        EncounterStatus = AlliedCount == 0 && OpforCount == 0 ? TEXT("BOTH FORCES DEFEATED") :
            (OpforCount == 0 ? TEXT("ALLIED VICTORY") : TEXT("ALLIES DEFEATED"));
    }
    Text(EncounterStatus, {StatusX + 12, 48}, Pale, 0.96f);

    const FString Controls = bSquadSelected
        ? TEXT("WASD Pan    Q / E Rotate    1 / 2 Camera    F Focus    Shift+RMB Request mortar    X Stop    R Restart    Tab Supply")
        : TEXT("WASD Pan    Q / E Rotate    1 / 2 Camera    F Focus    RMB Move / attack    X Stop    R Restart    Tab Supply");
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
