#include "RiverfrontGame.h"

#include "Engine/Canvas.h"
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
    {TEXT("Armor"), ERiverfrontUnitType::Armor},
    {TEXT("Humvee"), ERiverfrontUnitType::Humvee},
    {TEXT("Mortar"), ERiverfrontUnitType::Mortar},
    {TEXT("Black Hawk"), ERiverfrontUnitType::BlackHawk},
    {TEXT("Apache"), ERiverfrontUnitType::Apache},
};

constexpr FSandboxUnitOption OpforSpawnOptions[] = {
    {TEXT("OPFOR Squad"), ERiverfrontUnitType::Infantry},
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
    return FBox2D(FVector2D(17.0, 68.0), FVector2D(229.0, 434.0));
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
    const double Y = 223.0 + Row * 23.0;
    return FBox2D(FVector2D(X, Y), FVector2D(X + 97.0, Y + 20.0));
}

FBox2D ConcealButtonBounds(int32 Index)
{
    const int32 Col = Index % 2;
    const int32 Row = Index / 2;
    const double X = 23.0 + Col * 103.0;
    const double Y = 331.0 + Row * 23.0;
    return FBox2D(FVector2D(X, Y), FVector2D(X + 97.0, Y + 20.0));
}

FBox2D ActionButtonBounds(int32 Index)
{
    const double X = 23.0 + Index * 68.0;
    return FBox2D(FVector2D(X, 405.0), FVector2D(X + 64.0, 426.0));
}
}

bool ARiverfrontController::IsSandboxMode() const
{
    return Environment && Environment->IsSandbox();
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
    return GetMousePosition(Mouse.X, Mouse.Y) && SandboxPanelBounds().IsInsideOrOn(Mouse);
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

ARiverfrontUnit* ARiverfrontController::SpawnSandboxUnit(ERiverfrontUnitType Type, ERiverfrontSide Side, FVector2D Position)
{
    if (!Environment)
    {
        return nullptr;
    }
    ++SandboxSpawnCounter;
    const TCHAR* Prefix = TEXT("UNIT");
    if (Side == ERiverfrontSide::Allied)
    {
        switch (Type)
        {
        case ERiverfrontUnitType::Infantry: Prefix = TEXT("ALPHA"); break;
        case ERiverfrontUnitType::Armor: Prefix = TEXT("ROVER"); break;
        case ERiverfrontUnitType::Humvee: Prefix = TEXT("JACKAL"); break;
        case ERiverfrontUnitType::Mortar: Prefix = TEXT("MORTAR"); break;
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
        case ERiverfrontUnitType::Armor: Prefix = TEXT("LANCER"); break;
        case ERiverfrontUnitType::DShK: Prefix = TEXT("DSHK"); break;
        case ERiverfrontUnitType::Technical: Prefix = TEXT("TECHNICAL"); break;
        default: break;
        }
    }
    const FString Callsign = FString::Printf(TEXT("%s %d"), Prefix, SandboxSpawnCounter);
    ARiverfrontUnit* Unit = GetWorld()->SpawnActor<ARiverfrontUnit>();
    Unit->Initialize(Environment, Callsign, Position, Type, Side);
    Units.Add(Unit);
    if (Unit->IsMortar() && !MortarSection)
    {
        MortarSection = Unit;
    }
    Notice = FString::Printf(TEXT("Spawned %s at (%.0f, %.0f)"), *Callsign, Position.X, Position.Y);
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
    if (Selected == Target)
    {
        Selected = nullptr;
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
    if (!IsSandboxMode() || bOperational || !Selected)
    {
        return;
    }
    const FString RemovedName = Selected->GetCallsign();
    DeleteUnit(Selected);
    Notice = FString::Printf(TEXT("Removed %s"), *RemovedName);
}

void ARiverfrontController::CancelSandboxPlacement()
{
    if (bSandboxPlacing || bSandboxPlacingWall || bSandboxPlacingConcealment || bBoundOrderMode || bFragOrderMode || bSmokeOrderMode || bSuppressOrderMode)
    {
        bSandboxPlacing = false;
        bSandboxPlacingWall = false;
        bSandboxPlacingConcealment = false;
        bBoundOrderMode = false;
        bFragOrderMode = false;
        bSmokeOrderMode = false;
        bSuppressOrderMode = false;
        Notice.Reset();
    }
}

void ARiverfrontController::ClearAllSandboxUnits()
{
    CancelMortarMission();
    PendingShots.Reset();
    PendingBulletImpacts.Reset();
    PendingGrenades.Reset();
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
    if (!IsSandboxMode() || !Environment)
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
    if (!SandboxPanelBounds().IsInsideOrOn(Mouse))
    {
        return false;
    }
    if (Size80Bounds().IsInsideOrOn(Mouse))
    {
        SetSandboxArenaSize(80.0);
        return true;
    }
    if (Size260Bounds().IsInsideOrOn(Mouse))
    {
        SetSandboxArenaSize(260.0);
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

    // 7 Cover types + N-S/E-W orientation toggle (index 7)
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
                Notice = FString::Printf(TEXT("Click ground to place %s %s (RMB/Esc cancels)"),
                    bSandboxWallNorthSouth ? TEXT("N-S") : TEXT("E-W"),
                    ARiverfrontEnvironment::CoverTypeLabel(SandboxCoverType));
            }
            return true;
        }
    }
    if (CoverButtonBounds(7).IsInsideOrOn(Mouse))
    {
        bSandboxWallNorthSouth = !bSandboxWallNorthSouth;
        Notice = FString::Printf(TEXT("Prop orientation: %s"), bSandboxWallNorthSouth ? TEXT("North-South") : TEXT("East-West"));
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
                Notice = FString::Printf(TEXT("Click ground to place %s %s (RMB/Esc cancels)"),
                    bSandboxWallNorthSouth ? TEXT("N-S") : TEXT("E-W"),
                    ARiverfrontEnvironment::ConcealmentTypeLabel(SandboxConcealmentType));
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

    const bool bIs80 = Controller.GetSandboxSize() < 150.0;
    DrawBtn(Size80Bounds(), TEXT("80x80m"), bIs80, SandboxCyan, SandboxPale);
    DrawBtn(Size260Bounds(), TEXT("260x260m"), !bIs80, SandboxCyan, SandboxPale);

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
    Text(Controller.IsSandboxPlacingWall() ? TEXT("CLICK GROUND: PLACE COVER") : TEXT("COVER (7 TYPES)"),
        {24.0, 209.0}, Controller.IsSandboxPlacingWall() ? SandboxWarm : SandboxMuted, 0.84f);
    for (int32 i = 0; i < UE_ARRAY_COUNT(CoverOptions); ++i)
    {
        const bool bArmed = Controller.IsSandboxPlacingWall() && Controller.GetSandboxCoverType() == CoverOptions[i].Type;
        DrawBtn(CoverButtonBounds(i), CoverOptions[i].Label, bArmed, SandboxCyan, SandboxPale);
    }
    DrawBtn(CoverButtonBounds(7), Controller.IsSandboxWallNorthSouth() ? TEXT("Orient: N-S") : TEXT("Orient: E-W"),
        false, SandboxCyan, SandboxPale);

    Text(Controller.IsSandboxPlacingConcealment() ? TEXT("CLICK GROUND: CONCEAL") : TEXT("CONCEALMENT (5 TYPES)"),
        {24.0, 317.0}, Controller.IsSandboxPlacingConcealment() ? ConcealGreen : SandboxMuted, 0.84f);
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
            const FVector Corners[4] = {
                FVector((Ground.X - HX) * SandboxMetre, (Ground.Y - HY) * SandboxMetre, 230.0),
                FVector((Ground.X + HX) * SandboxMetre, (Ground.Y - HY) * SandboxMetre, 230.0),
                FVector((Ground.X + HX) * SandboxMetre, (Ground.Y + HY) * SandboxMetre, 230.0),
                FVector((Ground.X - HX) * SandboxMetre, (Ground.Y + HY) * SandboxMetre, 230.0),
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
            }
            const TCHAR* PropName = bIsCover
                ? ARiverfrontEnvironment::CoverTypeLabel(Controller.GetSandboxCoverType())
                : ARiverfrontEnvironment::ConcealmentTypeLabel(Controller.GetSandboxConcealmentType());
            Text(FString::Printf(TEXT("+ %s %s  (%.0f, %.0f)"), PropName, bNS ? TEXT("N-S") : TEXT("E-W"), Ground.X, Ground.Y),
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

void ARiverfrontController::RunSandboxCapture()
{
    if (!IsSandboxMode())
    {
        // On Riverfront: capture quick proof showing the new top-right Sandbox switcher button cleanly
        if (CaptureStage == 0 && CaptureTime >= 1.8)
        {
            Capture(TEXT("riverfront-switcher-check"));
            CaptureStage = 1;
        }
        else if (CaptureStage == 1 && CaptureTime >= 2.15)
        {
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
            CaptureStage = 2;
        }
        return;
    }

    if (CaptureStage == 0 && CaptureTime >= 1.6)
    {
        Capture(TEXT("sandbox-80m-initial"));
        CaptureStage = 1;
    }
    else if (CaptureStage == 1 && CaptureTime >= 2.0)
    {
        SetSandboxArenaSize(260.0);
        SpawnSandboxUnit(ERiverfrontUnitType::BlackHawk, ERiverfrontSide::Allied, FVector2D(-72.0, -34.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Apache, ERiverfrontSide::Allied, FVector2D(-88.0, 28.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Armor, ERiverfrontSide::Allied, FVector2D(-46.0, 14.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied, FVector2D(-42.0, -18.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Mortar, ERiverfrontSide::Allied, FVector2D(-80.0, -5.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Armor, ERiverfrontSide::Opfor, FVector2D(52.0, -20.0));
        SpawnSandboxUnit(ERiverfrontUnitType::DShK, ERiverfrontSide::Opfor, FVector2D(66.0, 22.0));
        bSandboxAIEnabled = true;
        bOppositionAlerted = true;
        UpdateCamera(0.0f, true);
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 3.0)
    {
        Capture(TEXT("sandbox-260m-spawned"));
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 3.25)
    {
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 4;
    }
}

void ARiverfrontController::RunBoundCapture()
{
    if (!IsSandboxMode() || Units.Num() < 2)
    {
        return;
    }
    ARiverfrontUnit* Alpha = Units[0];
    ARiverfrontUnit* Opfor = Units[1];
    if (CaptureStage == 0)
    {
        // Place staggered cover walls along both parallel bounding lanes so Bravo bounds directly to the south wall
        // and stacks along it, then Alpha bounds directly to the north wall and stacks along it!
        Environment->AddSandboxCoverWall(FVector2D(-3.0, -7.2), true);
        Environment->AddSandboxCoverWall(FVector2D(-5.0, 7.2), true);
        Environment->AddSandboxCoverWall(FVector2D(5.0, 7.2), true);
        Environment->AddSandboxCoverWall(FVector2D(16.0, 0.0), true);
        bSandboxAIEnabled = true;
        bOppositionAlerted = true;
        Selected = Alpha;
        Alpha->OrderBoundMove(FVector2D(8.0, 0.0));
        bLowAngle = true;
        Focus = FVector2D(-2.0, 0.0);
        Zoom = 0.24;
        CameraYawOffset = 18.0;
        UpdateCamera(0.0f, true);
        CaptureStage = 1;
    }
    else if (bCaptureFrames)
    {
        // Smooth camera tracking across a 9.5-second bounding flanking firefight (showing 6-man OPFOR wall stack + live casualties on both sides!)
        const FVector2D DesiredFocus = Alpha->GetGroundPosition() * 0.50 + Opfor->GetGroundPosition() * 0.50 + FVector2D(1.5, -1.0);
        Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, 0.05f, 1.8f);
        if (CaptureTime >= 0.30 && CaptureTime < 9.80 && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("bound-frame-%04d"), FrameIndex++));
        }
        else if (CaptureTime >= 9.95 && CaptureStage == 1)
        {
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
            CaptureStage = 2;
        }
    }
    else if (CaptureStage == 1 && CaptureTime >= 1.55)
    {
        // Bravo mid-sprint while Alpha covers & fires!
        Capture(TEXT("bound-ingame-alpha-cover-bravo-rush"));
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 3.35)
    {
        // Bravo now covering near midfield wall while Alpha leapfrogs forward toward OPFOR's south flank!
        Focus = FVector2D(2.0, -7.0);
        UpdateCamera(0.0f, true);
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 3.55)
    {
        Capture(TEXT("bound-ingame-leapfrog-flank"));
        CaptureStage = 4;
    }
    else if (CaptureStage == 4 && CaptureTime >= 3.85)
    {
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 5;
    }
}

void ARiverfrontController::RunInjuryCapture()
{
    if (!IsSandboxMode() || Units.Num() < 2)
    {
        return;
    }
    ARiverfrontUnit* Alpha = Units[0];
    ARiverfrontUnit* Opfor = Units[1];
    if (CaptureStage == 0)
    {
        // Close-up cover + injury-specific TCCC Buddy Aid + calm behind-wall lull demonstration on Sandbox!
        Environment->AddSandboxCoverWall(FVector2D(-14.0, 0.0), true);
        bSandboxAIEnabled = true;
        bOppositionAlerted = true;
        Selected = Alpha;
        // Apply opening skirmish damage so we immediately see varied staggered cover stances + wounded tags
        Alpha->TakeVolleyDamage(34, Opfor, false);
        bLowAngle = true;
        Focus = Alpha->GetGroundPosition() + FVector2D(1.6, 0.2);
        Zoom = 0.085;
        CameraYawOffset = 28.0;
        UpdateCamera(0.0f, true);
        CaptureStage = 1;
    }
    else if (CaptureStage == 1 && CaptureTime >= 1.4)
    {
        // Halt enemy fire and trigger deliberate ~7s injury-specific Buddy Aid (tourniquet / chest seal / bandage)
        bSandboxAIEnabled = false;
        Opfor->StopOrders();
        Alpha->OrderBuddyAid();
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 9.8)
    {
        // Zoom slightly closer onto the concrete wall so the back-to-wall smoking, mag-loading, and rifle-cleaning are unmistakable!
        CaptureStage = 3;
    }

    if (bCaptureFrames)
    {
        const bool bWallCloseUp = CaptureTime >= 5.2;
        const FVector2D DesiredFocus = bWallCloseUp
            ? FVector2D(-14.6, 0.2)
            : (Alpha->GetGroundPosition() + FVector2D(1.5, 0.3));
        const double DesiredZoom = bWallCloseUp ? 0.064 : 0.085;
        Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, 0.05f, 1.8f);
        Zoom = FMath::FInterpTo(Zoom, DesiredZoom, 0.05f, 1.4f);
        double ClipDuration = 14.75;
        FParse::Value(FCommandLine::Get(), TEXT("RiverfrontClipSeconds="), ClipDuration);
        ClipDuration = FMath::Clamp(ClipDuration, 8.0, 90.0);
        if (CaptureTime >= 0.25 && CaptureTime < ClipDuration && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("injury-frame-%04d"), FrameIndex++));
        }
        else if (CaptureTime >= ClipDuration + 0.15)
        {
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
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

void ARiverfrontController::RunFluidMoveCapture()
{
    if (!IsSandboxMode() || !Environment)
    {
        return;
    }
    if (CaptureStage == 0)
    {
        // Close-up formation directional-change & obstacle-slalom proof:
        // 11-man US Rifle Squad weaves through sharp 90 deg, S-curve around walls, and 135 deg cutback turns!
        ClearAllSandboxUnits();
        Environment->ClearSandboxWalls();
        Environment->AddSandboxCoverWall(FVector2D(-2.0, -4.5), true);
        Environment->AddSandboxCoverWall(FVector2D(7.0, 2.5), true);
        Environment->AddSandboxCoverWall(FVector2D(15.5, -5.0), true);
        ARiverfrontUnit* Alpha = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-14.0, 4.0));
        bSandboxAIEnabled = false;
        bOppositionAlerted = false;
        Selected = Alpha;
        bLowAngle = true;
        Focus = FVector2D(-12.0, 3.5);
        Zoom = 0.145;
        CameraYawOffset = 22.0;
        NextFrameCapture = 0.05;
        UpdateCamera(0.0f, true);
        CaptureStage = 1;
        return;
    }

    ARiverfrontUnit* Alpha = Units.Num() >= 1 ? Units[0].Get() : nullptr;
    if (Alpha && Alpha->IsAlive())
    {
        if (CaptureStage == 1 && CaptureTime >= 0.45)
        {
            Alpha->OrderMove(FVector2D(-5.0, 4.0));
            Notice = TEXT("1. Advancing East -> sharp 90 deg turn ahead");
            CaptureStage = 2;
        }
        else if (CaptureStage == 2 && CaptureTime >= 2.25)
        {
            // Sharp 90 deg left turn (North) while in full stride!
            Alpha->OrderMove(FVector2D(-5.0, -9.5));
            Notice = TEXT("2. Sharp 90 deg North turn (independent soldier arcs)");
            CaptureStage = 3;
        }
        else if (CaptureStage == 3 && CaptureTime >= 4.45)
        {
            // Sweeping right cut weaving cleanly around the first Jersey barrier
            Alpha->OrderMove(FVector2D(3.5, -1.5));
            Notice = TEXT("3. S-curve weave around cover barrier");
            CaptureStage = 4;
        }
        else if (CaptureStage == 4 && CaptureTime >= 6.85)
        {
            // Sharp cutback South-East around the second barrier
            Alpha->OrderMove(FVector2D(12.2, -5.0));
            Notice = TEXT("4. Diagonal cutback into final wall cover");
            CaptureStage = 5;
        }
        else if (CaptureStage == 5 && CaptureTime >= 9.60)
        {
            // Tight 135 deg reversal back West-South-West to test hairpin individual turning!
            Alpha->OrderMove(FVector2D(5.5, -10.5));
            Notice = TEXT("5. Tight 135 deg hairpin cutback");
            CaptureStage = 6;
        }
    }

    if (bCaptureFrames)
    {
        if (Alpha && Alpha->IsAlive())
        {
            const FVector2D DesiredFocus = Alpha->GetGroundPosition() + FVector2D(0.5, -0.5);
            Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, 0.05f, 3.2f);
        }
        Zoom = 0.148;
        CameraYawOffset = 22.0;
        if (CaptureTime >= 0.05 && CaptureTime < 12.60 && CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("fluid-frame-%04d"), FrameIndex++));
            NextFrameCapture = CaptureTime + 0.049;
        }
        else if (CaptureTime >= 12.75)
        {
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
    }
}

void ARiverfrontController::RunGunfireCapture()
{
    if (!IsSandboxMode() || !Environment)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (CaptureStage == 0)
    {
        // Rifle VFX + Suppressive Fire proof:
        // Phase 1 (0..5s): Sporadic natural rifle fire, close-up concrete/Hilux/dirt dust puffs, pockmarks & restrained short tracers.
        // Phase 2 (5..11s): ALPHA 1 triggers C: Suppress (6s cyclic volley) pinning CINDER behind cover while ALPHA 2 flanks across the open side!
        // Phase 3 (11..13.8s): ALPHA 1 enters post-volley RELOADING lull & camera glides close onto the scarred pockmarked concrete wall.
        ClearAllSandboxUnits();
        Environment->ClearSandboxWalls();
        Environment->AddSandboxCover(FVector2D(-10.5, -2.5), true, ERiverfrontCoverType::JerseyWall);
        Environment->AddSandboxCover(FVector2D(10.5, -2.5), true, ERiverfrontCoverType::JerseyWall);
        Environment->AddSandboxCover(FVector2D(10.5, 4.4), true, ERiverfrontCoverType::HiluxWreck);

        ARiverfrontUnit* Alpha1 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-13.2, -2.5));
        ARiverfrontUnit* Alpha2 = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-11.5, 9.5));
        ARiverfrontUnit* Cinder = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(13.2, -2.5));
        if (Alpha1 && Cinder)
        {
            Alpha1->OrderAttack(*Cinder);
            Cinder->OrderAttack(*Alpha1);
        }
        (void)Alpha2;
        bSandboxAIEnabled = false;
        bOppositionAlerted = true;
        Selected = Alpha1;
        bLowAngle = true;
        Focus = FVector2D(9.8, -1.2);
        Zoom = 0.088;
        CameraYawOffset = 18.0;
        NextFrameCapture = 0.05;
        UpdateCamera(0.0f, true);
        Notice = TEXT("1. Sporadic aimed rifle fire — light surface dust puffs, concrete/Hilux pockmarks & short tracers");
        CaptureStage = 1;
        return;
    }

    ARiverfrontUnit* Alpha1 = Units.Num() >= 1 ? Units[0].Get() : nullptr;
    ARiverfrontUnit* Alpha2 = Units.Num() >= 2 ? Units[1].Get() : nullptr;
    ARiverfrontUnit* Cinder = Units.Num() >= 3 ? Units[2].Get() : nullptr;

    if (CaptureStage == 1 && CaptureTime >= 5.00 && Alpha1 && Cinder && Alpha1->IsAlive())
    {
        Selected = Alpha1;
        IssueSuppressiveFire(FVector2D(11.6, -1.6), Cinder);
        Notice = TEXT("2. [C: Suppress] — ALPHA 1 pins CINDER behind cover while ALPHA 2 flanks!");
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 5.65 && Alpha2 && Alpha2->IsAlive())
    {
        Alpha2->OrderMove(FVector2D(9.2, 9.8));
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 9.60 && Alpha2 && Alpha2->IsAlive())
    {
        Alpha2->OrderMove(FVector2D(14.0, 5.8));
        CaptureStage = 4;
    }
    else if (CaptureStage == 4 && CaptureTime >= 11.20)
    {
        Notice = TEXT("3. Post-volley RELOADING lull — scarred concrete/Hilux pockmarks & ALPHA 2 on the flank");
        CaptureStage = 5;
    }

    if (bCaptureFrames)
    {
        FVector2D DesiredFocus(9.8, -1.2);
        double DesiredZoom = 0.088;
        double DesiredYaw = 18.0;
        if (CaptureTime >= 4.75 && CaptureTime < 11.20)
        {
            // Wide tactical low-angle framing ALL 3 squads: ALPHA 1 suppressing, CINDER pinned, ALPHA 2 flanking!
            DesiredFocus = FVector2D(0.8, 1.4);
            DesiredZoom = 0.205;
            DesiredYaw = 26.0;
        }
        else if (CaptureTime >= 11.20)
        {
            // Glide back in close onto CINDER's pockmarked concrete wall & Hilux wreck
            DesiredFocus = FVector2D(10.4, -0.6);
            DesiredZoom = 0.080;
            DesiredYaw = 16.0;
        }
        Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, 0.05f, 2.2f);
        Zoom = FMath::FInterpTo(Zoom, DesiredZoom, 0.05f, 2.0f);
        CameraYawOffset = FMath::FInterpTo(CameraYawOffset, DesiredYaw, 0.05f, 2.0f);

        if (CaptureTime >= 0.05 && CaptureTime < 13.80 && CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("gunfire-frame-%04d"), FrameIndex++));
            NextFrameCapture = CaptureTime + 0.049;
        }
        else if (CaptureTime >= 13.95)
        {
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
    }
}

void ARiverfrontController::RunVaultCapture()
{
    if (!IsSandboxMode() || !Environment)
    {
        return;
    }
    if (CaptureStage == 0)
    {
        // Close-up athletic wall-vaulting & left/right barrier-splitting proof:
        // Two sequential low cover walls (concrete Jersey Wall -> burlap Sandbag Emplacement ~11.5 m downrange).
        // Up to 2 agile center riflemen vault athletically over each crest while outer squadmates split cleanly around both ends!
        ClearAllSandboxUnits();
        Environment->ClearSandboxWalls();
        Environment->AddSandboxCover(FVector2D(-2.0, 0.0), true, ERiverfrontCoverType::JerseyWall);
        Environment->AddSandboxCover(FVector2D(9.5, 0.0), true, ERiverfrontCoverType::SandbagEmplacement);

        ARiverfrontUnit* Alpha = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-7.2, 0.0));
        bSandboxAIEnabled = false;
        bOppositionAlerted = false;
        Selected = Alpha;
        bLowAngle = true;
        // Front-side 3/4 low angle: soldiers sprint left-to-right slightly toward camera so hand-plant, tucked legs & flankers fill frame!
        Focus = FVector2D(-1.6, -0.35);
        Zoom = 0.076;
        CameraYawOffset = -62.0;
        NextFrameCapture = 0.05;
        UpdateCamera(0.0f, true);
        Notice = TEXT("1. Jersey Wall Vault — center riflemen hurdle concrete crest while flankers split left & right");
        CaptureStage = 1;
        return;
    }

    ARiverfrontUnit* Alpha = Units.Num() >= 1 ? Units[0].Get() : nullptr;
    if (Alpha && Alpha->IsAlive())
    {
        if (CaptureStage == 1 && CaptureTime >= 0.35)
        {
            // Leg 1: Straight across the concrete Jersey wall into the corridor ahead
            Alpha->OrderMove(FVector2D(4.6, 0.0));
            CaptureStage = 2;
        }
        else if (CaptureStage == 2 && CaptureTime >= 4.85)
        {
            // Leg 2: Straight across the burlap Sandbag Emplacement 11.5 m downrange!
            Alpha->OrderMove(FVector2D(20.8, 0.0));
            Notice = TEXT("2. Sandbag Emplacement Vault — agile riflemen clear burlap crest while heavy weapons flank wings");
            CaptureStage = 3;
        }
    }

    if (bCaptureFrames)
    {
        FVector2D DesiredFocus(-1.6, -0.35);
        double DesiredZoom = 0.076;
        double DesiredYaw = -62.0;
        if (CaptureTime >= 3.85 && CaptureTime < 8.80)
        {
            // Glide smoothly forward to frame the second vault pass across the Sandbag Emplacement
            DesiredFocus = FVector2D(9.8, -0.35);
            DesiredZoom = 0.080;
            DesiredYaw = -60.0;
        }
        else if (CaptureTime >= 8.80)
        {
            // Follow slightly past the sandbags to showcase grounded landing strides & squad reformation
            DesiredFocus = FVector2D(13.2, -0.25);
            DesiredZoom = 0.088;
            DesiredYaw = -56.0;
        }
        Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, 0.05f, 2.4f);
        Zoom = FMath::FInterpTo(Zoom, DesiredZoom, 0.05f, 2.2f);
        CameraYawOffset = FMath::FInterpTo(CameraYawOffset, DesiredYaw, 0.05f, 2.0f);

        if (CaptureTime >= 0.05 && CaptureTime < 10.90 && CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("vault-frame-%04d"), FrameIndex++));
            NextFrameCapture = CaptureTime + 0.049;
        }
        else if (CaptureTime >= 11.05)
        {
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
    }
}

void ARiverfrontController::RunWeaponStanceCapture()
{
    if (!IsSandboxMode() || !Environment)
    {
        return;
    }
    if (CaptureStage == 0)
    {
        // Close-up weapon-handling & asymmetric firing stances proof:
        // Phase 1 (0..4.8s): Calm US overwatch behind cover — smoothly raising & shouldering rifles to scan through optics like binos!
        // Phase 2 (4.8..9.2s): US combat fire — ALWAYS smoothly shouldering & cheek-welding on every aimed shot!
        // Phase 3 (9.2..13.4s): OPFOR / Taliban behind cover — overhead blind-fire (head tucked below wall, AK/PKM hoisted high above crest!) + shouldered aim!
        // Phase 4 (13.4..16.2s): OPFOR / Taliban in open — waist-level hip-fire bursts alongside aimed fire!
        ClearAllSandboxUnits();
        Environment->ClearSandboxWalls();
        Environment->AddSandboxCover(FVector2D(-10.5, 0.0), true, ERiverfrontCoverType::JerseyWall);
        Environment->AddSandboxCover(FVector2D(10.5, 0.0), true, ERiverfrontCoverType::JerseyWall);

        ARiverfrontUnit* Alpha = SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied, FVector2D(-11.4, 0.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(11.9, 0.0));
        SpawnSandboxUnit(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor, FVector2D(9.8, 11.2));
        bSandboxAIEnabled = false;
        bOppositionAlerted = false;
        Selected = Alpha;
        bLowAngle = true;
        // Front-side 3/4 close-up looking across the concrete wall so soldiers' shouldered optics-spotting is front & center!
        Focus = FVector2D(-10.9, -0.2);
        Zoom = 0.056;
        CameraYawOffset = -46.0;
        NextFrameCapture = 0.05;
        UpdateCamera(0.0f, true);
        Notice = TEXT("1. Behind-Cover Watch — soldiers smoothly shoulder rifles to scan through optics like binoculars");
        CaptureStage = 1;
        return;
    }

    ARiverfrontUnit* Alpha = Units.Num() >= 1 ? Units[0].Get() : nullptr;
    ARiverfrontUnit* CinderCover = Units.Num() >= 2 ? Units[1].Get() : nullptr;
    ARiverfrontUnit* CinderOpen = Units.Num() >= 3 ? Units[2].Get() : nullptr;

    if (CaptureStage == 1 && CaptureTime >= 5.20 && Alpha && CinderCover)
    {
        bOppositionAlerted = true;
        Alpha->OrderAttack(*CinderCover);
        CinderCover->OrderAttack(*Alpha);
        Notice = TEXT("2. US Infantry — ALWAYS shoulder and cheek-weld aim every rifle & SAW burst");
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 9.20)
    {
        Notice = TEXT("3. OPFOR Behind Cover — heads tucked low while hoisting AK/PKM overhead to blind-fire above wall!");
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 13.00 && Alpha && CinderOpen)
    {
        if (CinderCover) CinderCover->StopOrders();
        CinderOpen->OrderAttack(*Alpha);
        Alpha->OrderAttack(*CinderOpen);
        Notice = TEXT("4. OPFOR In Open — unorthodox waist-level hip-fire bursts mixed with aimed fire");
        CaptureStage = 4;
    }

    if (bCaptureFrames)
    {
        FVector2D DesiredFocus(-10.9, -0.2);
        double DesiredZoom = 0.056;
        double DesiredYaw = -46.0;
        if (CaptureTime >= 5.20 && CaptureTime < 9.20)
        {
            // Front-3/4 close-up of US soldiers shoulder-aiming over cover!
            DesiredFocus = FVector2D(-10.9, -0.2);
            DesiredZoom = 0.058;
            DesiredYaw = -44.0;
        }
        else if (CaptureTime >= 9.20 && CaptureTime < 13.00)
        {
            // Close front-3/4 view of OPFOR wall showing heads ducked below concrete + arms/AKs raised overhead firing blindly!
            DesiredFocus = FVector2D(11.1, -0.2);
            DesiredZoom = 0.060;
            DesiredYaw = 24.0;
        }
        else if (CaptureTime >= 13.00)
        {
            // Frame entire open OPFOR squad clearly in center so hip-firing AK/PKM fighters and aimed fighters read side-by-side!
            DesiredFocus = FVector2D(10.2, 10.2);
            DesiredZoom = 0.088;
            DesiredYaw = 24.0;
        }
        Focus = FMath::Vector2DInterpTo(Focus, DesiredFocus, 0.05f, 3.0f);
        Zoom = FMath::FInterpTo(Zoom, DesiredZoom, 0.05f, 2.5f);
        CameraYawOffset = FMath::FInterpTo(CameraYawOffset, DesiredYaw, 0.05f, 2.8f);

        if (CaptureTime >= 0.05 && CaptureTime < 16.40 && CaptureTime >= NextFrameCapture && !FScreenshotRequest::IsScreenshotRequested())
        {
            Capture(FString::Printf(TEXT("stance-frame-%04d"), FrameIndex++));
            NextFrameCapture = CaptureTime + 0.049;
        }
        else if (CaptureTime >= 16.55)
        {
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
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
