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

#include "RiverfrontGameInternal.h"

using namespace RiverfrontUI;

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
    const double S = ComputeHudScale(Width, Height);
    const float Sf = static_cast<float>(S);
    DrawRect(FLinearColor(0.015f, 0.025f, 0.028f, 1.0f), 0.0f, 0.0f, Width, Height);

    const FBox2D FirstCard = BoardMenuCardBounds(Width, Height, 0);
    const double HeaderY = FMath::Max(44.0 * S, FirstCard.Min.Y - 92.0 * S);
    Text(TEXT("MODERN COMBAT RTS"), {Width * 0.5, HeaderY}, Pale, 2.0f * Sf, true);
    Text(TEXT("SELECT DEPLOYMENT BOARD"), {Width * 0.5, HeaderY + 38.0 * S}, Cyan, 1.05f * Sf, true);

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
        DrawRect(Accent, Card.Min.X, Card.Min.Y, 3.5f * Sf, Card.GetSize().Y);
        if (bHovered)
        {
            DrawRect(Cyan, Card.Min.X, Card.Min.Y, Card.GetSize().X, 1.0f);
            DrawRect(Cyan, Card.Min.X, Card.Max.Y - 1.0, Card.GetSize().X, 1.0f);
        }

        Text(Option.Title, {Card.Min.X + 20.0 * S, Card.Min.Y + 14.0 * S}, Pale, 1.38f * Sf, false);
        Text(Option.Tag, {Card.Max.X - 20.0 * S - FString(Option.Tag).Len() * 7.2 * S, Card.Min.Y + 16.0 * S}, Accent, 0.95f * Sf, false);
        Text(Option.Description, {Card.Min.X + 20.0 * S, Card.Min.Y + 46.0 * S}, Muted, 0.95f * Sf, false);
    }

    const FBox2D ExitBtn = BoardMenuExitBounds(Width, Height);
    const bool bExitHover = Controller.IsBoardMenuExitHovered();
    DrawRect(bExitHover ? FLinearColor(0.075f, 0.13f, 0.14f, 0.99f) : Slate,
        ExitBtn.Min.X, ExitBtn.Min.Y, ExitBtn.GetSize().X, ExitBtn.GetSize().Y);
    DrawRect(bExitHover ? Cyan : Muted, ExitBtn.Min.X, ExitBtn.Min.Y, 2.5f * Sf, ExitBtn.GetSize().Y);
    Text(TEXT("EXIT"), {ExitBtn.GetCenter().X, ExitBtn.Min.Y + 10.0 * S}, Pale, 1.12f * Sf, true);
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
    if (Controller->IsCQCShowcaseCapture() || Controller->IsCASQRFProofCapture() || Controller->IsTerrainProofCapture())
    {
        // Pure HUD-free showcase: render world tracers/arcs only, zero UI panels/bars/text!
        DrawShotEffects(*Controller);
        return;
    }
    const double S = ComputeHudScale(Canvas->ClipX, Canvas->ClipY);
    const float Sf = static_cast<float>(S);
    if (Controller->IsHudCollapsed())
    {
        DrawShotEffects(*Controller);
        if (Canvas->ClipX > 114.0 * S && Canvas->ClipY > 44.0 * S)
        {
            const FBox2D ToggleBtn = HudToggleButtonBounds(Canvas->ClipX, Canvas->ClipY, true);
            const bool bHover = Controller->IsHudToggleButtonHovered();
            DrawRect(bHover ? FLinearColor(0.075f, 0.16f, 0.17f, 0.96f) : FLinearColor(0.025f, 0.042f, 0.045f, 0.72f),
                ToggleBtn.Min.X, ToggleBtn.Min.Y, ToggleBtn.GetSize().X, ToggleBtn.GetSize().Y);
            DrawRect(bHover ? Cyan : Muted, ToggleBtn.Min.X, ToggleBtn.Min.Y, 2.0f * Sf, ToggleBtn.GetSize().Y);
            Text(TEXT("Show HUD"), {ToggleBtn.GetCenter().X, ToggleBtn.Min.Y + 6.0 * S}, Pale, 1.02f * Sf, true);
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

    if (Canvas->ClipX > 349.0 * S && Canvas->ClipY > 107.0 * S)
    {
        const FBox2D ToggleBtn = HudToggleButtonBounds(Canvas->ClipX, Canvas->ClipY, false);
        const bool bToggleHover = Controller->IsHudToggleButtonHovered();
        DrawRect(bToggleHover ? FLinearColor(0.075f, 0.16f, 0.17f, 0.99f) : Slate,
            ToggleBtn.Min.X, ToggleBtn.Min.Y, ToggleBtn.GetSize().X, ToggleBtn.GetSize().Y);
        DrawRect(bToggleHover ? Cyan : Muted, ToggleBtn.Min.X, ToggleBtn.Min.Y, 2.0f * Sf, ToggleBtn.GetSize().Y);
        Text(TEXT("Hide HUD"), {ToggleBtn.GetCenter().X, ToggleBtn.Min.Y + 7.0 * S}, Pale, 1.04f * Sf, true);
    }
    if (Canvas->ClipX > 227.0 * S && Canvas->ClipY > 107.0 * S)
    {
        const FBox2D SwitchBtn = MapSwitchButtonBounds(Canvas->ClipX, Canvas->ClipY);
        const bool bSwitchHover = Controller->IsMapSwitchButtonHovered();
        DrawRect(bSwitchHover ? FLinearColor(0.075f, 0.16f, 0.17f, 0.99f) : Slate,
            SwitchBtn.Min.X, SwitchBtn.Min.Y, SwitchBtn.GetSize().X, SwitchBtn.GetSize().Y);
        DrawRect(bSwitchHover ? Cyan : Warm, SwitchBtn.Min.X, SwitchBtn.Min.Y, 2.0f * Sf, SwitchBtn.GetSize().Y);
        Text(TEXT("Boards"),
            {SwitchBtn.GetCenter().X, SwitchBtn.Min.Y + 7.0 * S}, Pale, 1.06f * Sf, true);
    }
    if (Canvas->ClipX > 105.0 * S && Canvas->ClipY > 107.0 * S)
    {
        const FBox2D Button = ExitButtonBounds(Canvas->ClipX, Canvas->ClipY);
        const bool bHovered = Controller->IsExitButtonHovered();
        DrawRect(bHovered ? FLinearColor(0.075f, 0.13f, 0.14f, 0.99f) : Slate,
            Button.Min.X, Button.Min.Y, Button.GetSize().X, Button.GetSize().Y);
        DrawRect(bHovered ? Cyan : Muted, Button.Min.X, Button.Min.Y, 2.0f * Sf, Button.GetSize().Y);
        Text(TEXT("Exit"), {Button.GetCenter().X, Button.Min.Y + 7.0 * S}, Pale, 1.10f * Sf, true);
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
    const FLinearColor Allied(0.42f, 0.72f, 0.97f, 1.0f);
    const FLinearColor Opfor(1.0f, 0.34f, 0.28f, 1.0f);
    const ARiverfrontUnit* SelectedUnit = Controller.GetSelected();
    const ARiverfrontUnit* AttackTarget = SelectedUnit ? SelectedUnit->GetAttackTarget() : nullptr;

    DrawShotEffects(Controller);
    DrawTacticalUnitOverlays(Controller, SelectedUnit, AttackTarget, Allied, Opfor);
    DrawTacticalCommandChrome(Controller);

    const float Height = Canvas->ClipY;
    const int32 MultiCount = Controller.GetSelectedUnits().Num();
    const bool bMortarSelected = (MultiCount <= 1) && SelectedUnit && SelectedUnit->IsMortar();
    const bool bSquadSelected = (MultiCount <= 1) && SelectedUnit && SelectedUnit->IsInfantry();
    const bool bInspecting = bSquadSelected && Controller.IsInspectingSquad();
    const float PanelOffset = (MultiCount > 1) ? 23.0f
        : (bMortarSelected ? 94.0f : (bInspecting ? 114.0f : (bSquadSelected ? 96.0f : 0.0f)));

    DrawTacticalSelectionPanel(Controller, SelectedUnit, bSquadSelected, PanelOffset, Height);
    DrawTacticalStatusAndCaptions(Controller, SelectedUnit, bSquadSelected, PanelOffset, Height, Allied, Opfor);
    DrawTacticalMinimap(Controller);
}

void ARiverfrontHUD::DrawTacticalUnitOverlays(const ARiverfrontController& Controller,
    const ARiverfrontUnit* SelectedUnit, const ARiverfrontUnit* AttackTarget,
    const FLinearColor& Allied, const FLinearColor& Opfor)
{
    constexpr float BarWidth = 34.0f;
    for (const ARiverfrontUnit* Unit : Controller.GetUnits())
    {
        if (!Unit || Unit->IsDistanceCulled())
        {
            continue;
        }
        if (Unit->IsAlive() && Unit->GetSide() == ERiverfrontSide::Opfor && !Controller.IsUnitSpottedForPlayer(*Unit))
        {
            if (const FRiverfrontIntelContact* Contact = Controller.GetEnemyIntel().Find(Unit))
            {
                const double Age = GetWorld()->GetTimeSeconds() - Contact->LastSeenAt;
                if (Contact->LastSeenAt > -5.0 && Age <= 20.0)
                {
                    FVector2D GhostPt;
                    const FVector GhostWorld(Contact->LastKnownPos.X * Metre, Contact->LastKnownPos.Y * Metre,
                        Controller.GetSurfaceZ(Contact->LastKnownPos) * Metre + 180.0);
                    if (Controller.ProjectWorldLocationToScreen(GhostWorld, GhostPt))
                    {
                        const float Fade = static_cast<float>(FMath::Clamp(1.0 - Age / 20.0, 0.25, 0.85));
                        Text(TEXT("? LAST SEEN"), GhostPt, FLinearColor(0.98f, 0.72f, 0.24f, Fade), 0.90f, true);
                    }
                }
            }
            continue;
        }
        if (Controller.IsUnitSelected(Unit) && !Unit->GetQueuedWaypoints().IsEmpty())
        {
            FVector2D PrevPt;
            FVector PrevW(Unit->GetGroundPosition().X * Metre, Unit->GetGroundPosition().Y * Metre,
                Controller.GetSurfaceZ(Unit->GetGroundPosition()) * Metre + 60.0);
            if (Controller.ProjectWorldLocationToScreen(PrevW, PrevPt))
            {
                for (const FVector2D& Wp : Unit->GetQueuedWaypoints())
                {
                    FVector2D NextPt;
                    const FVector NextW(Wp.X * Metre, Wp.Y * Metre, Controller.GetSurfaceZ(Wp) * Metre + 60.0);
                    if (Controller.ProjectWorldLocationToScreen(NextW, NextPt))
                    {
                        DrawLine(PrevPt.X, PrevPt.Y, NextPt.X, NextPt.Y, Cyan, 1.5f);
                        DrawRect(Cyan, NextPt.X - 3.0f, NextPt.Y - 3.0f, 6.0f, 6.0f);
                        PrevPt = NextPt;
                    }
                }
            }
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
}

void ARiverfrontHUD::DrawTacticalCommandChrome(const ARiverfrontController& Controller)
{
    const ARiverfrontUnit* SelectedUnit = Controller.GetSelected();
    const double S = ComputeHudScale(Canvas->ClipX, Canvas->ClipY);
    const float Sf = static_cast<float>(S);
    if (Controller.IsTacticalPaused())
    {
        const float W = Canvas->ClipX;
        const float BannerW = 300.0f * Sf;
        const float BannerX = (W - BannerW) * 0.5f;
        const float BannerY = 74.0f * Sf;
        DrawRect(FLinearColor(0.03f, 0.06f, 0.07f, 0.92f), BannerX, BannerY, BannerW, 24.0f * Sf);
        DrawRect(Warm, BannerX, BannerY, 3.0f * Sf, 24.0f * Sf);
        DrawRect(Warm, BannerX + BannerW - 3.0f * Sf, BannerY, 3.0f * Sf, 24.0f * Sf);
        Text(TEXT("TACTICAL PAUSE  //  SPACE TO RESUME"), {W * 0.5, BannerY + 4.0 * S}, Warm, 0.94f * Sf, true);
    }
    if (Controller.IsAttackMoveOrderMode())
    {
        Text(TEXT("ATTACK-MOVE MODE  //  CLICK TARGET OR ESC"), {Canvas->ClipX * 0.5, 102.0 * S}, Cyan, 0.96f * Sf, true);
    }
    // Precompute Top Commander Support & Accountability Strip geometry (ALWAYS shown in tactical play so player can call CAS/QRF anytime!)
    int32 AcctWIA = 0, AcctEvac = 0, AcctKIA = 0, AcctCap = 0;
    bool bBodySeized = false;
    Controller.GetUSAccountabilityTotals(AcctWIA, AcctEvac, AcctKIA, AcctCap, bBodySeized);
    const bool bHasAcctLedger = (AcctWIA > 0 || AcctEvac > 0 || AcctKIA > 0 || AcctCap > 0 || bBodySeized);
    const bool bShowAcctStrip = true;
    const float AcctStripY = 12.0f * Sf;
    const float AcctStripH = (bHasAcctLedger ? 54.0f : 32.0f) * Sf;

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
            const float EdgeH = 26.0f * Sf * MeleeBlend;
            const float EdgeW = 16.0f * Sf * MeleeBlend;
            const FLinearColor VignetteDark(0.05f, 0.01f, 0.01f, 0.58f * MeleeBlend);
            const FLinearColor VignetteGlow(0.75f, 0.10f, 0.08f, (0.14f + 0.10f * Pulse) * MeleeBlend);
            DrawRect(VignetteDark, 0.0f, 0.0f, W, EdgeH);
            DrawRect(VignetteDark, 0.0f, H - EdgeH, W, EdgeH);
            DrawRect(VignetteDark, 0.0f, EdgeH, EdgeW, H - EdgeH * 2.0f);
            DrawRect(VignetteDark, W - EdgeW, EdgeH, EdgeW, H - EdgeH * 2.0f);
            DrawRect(VignetteGlow, 0.0f, EdgeH, W, 2.0f);
            DrawRect(VignetteGlow, 0.0f, H - EdgeH - 2.0f, W, 2.0f);

            // Top-center tactical slow-motion banner (offset below Accountability Strip when active)
            const float BannerW = 310.0f * Sf;
            const float BannerX = (W - BannerW) * 0.5f;
            const float BannerY = bShowAcctStrip ? (AcctStripY + AcctStripH + 8.0f * Sf) : (EdgeH + 10.0f * Sf);
            DrawRect(FLinearColor(0.06f, 0.02f, 0.02f, 0.84f * MeleeBlend), BannerX, BannerY, BannerW, 24.0f * Sf);
            DrawRect(FLinearColor(1.0f, 0.24f, 0.18f, 0.95f * MeleeBlend), BannerX, BannerY, 3.0f * Sf, 24.0f * Sf);
            DrawRect(FLinearColor(1.0f, 0.24f, 0.18f, 0.95f * MeleeBlend), BannerX + BannerW - 3.0f * Sf, BannerY, 3.0f * Sf, 24.0f * Sf);
            Text(TEXT("CLOSE-QUARTERS MELEE  //  0.5x SLOW-MO"), {W * 0.5, BannerY + 4.0 * S},
                FLinearColor(1.0f, 0.82f, 0.72f, MeleeBlend), 0.96f * Sf, true);
        }
    }

    // Commander Accountability Strip & Always-Visible Clickable Strategic Support Bar ([Z] CASEVAC / [N] QRF / [J] CAS ZONE / [P] EXTRACT)
    if (bShowAcctStrip)
    {
        const double HudNow = GetWorld()->GetTimeSeconds();
        const float W = Canvas->ClipX;
        const float H = Canvas->ClipY;
        const float StripW = 640.0f * Sf;
        const float StripX = (W - StripW) * 0.5f;
        const bool bCritical = bBodySeized || AcctCap > 0 || AcctKIA > 0;
        const FLinearColor Accent = bCritical ? FLinearColor(1.0f, 0.22f, 0.18f, 0.98f)
            : (AcctWIA > 0 ? Warm : Cyan);
        DrawRect(FLinearColor(0.03f, 0.05f, 0.06f, 0.92f), StripX, AcctStripY, StripW, AcctStripH);
        DrawRect(Accent, StripX, AcctStripY, 3.0f * Sf, AcctStripH);
        DrawRect(Accent, StripX + StripW - 3.0f * Sf, AcctStripY, 3.0f * Sf, AcctStripH);

        if (bHasAcctLedger)
        {
            const FString Ledger = bBodySeized
                ? FString::Printf(TEXT("! ENEMY SEIZING US SOLDIER !   WIA %d   EVAC %d   KIA %d   CAPTURED %d"), AcctWIA, AcctEvac, AcctKIA, AcctCap)
                : FString::Printf(TEXT("US ACCOUNTABILITY   |   WIA %d   EVAC %d   KIA %d   CAPTURED %d"), AcctWIA, AcctEvac, AcctKIA, AcctCap);
            Text(Ledger, {W * 0.5, AcctStripY + 5.0 * S}, bCritical ? FLinearColor(1.0f, 0.44f, 0.36f, 1.0f) : Pale, 0.94f * Sf, true);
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
            const FBox2D Box = CommanderSupportButtonBounds(W, H, b, SupportTopY);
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
                DrawRect(bHighlight ? Warm : (bHov ? Cyan : FLinearColor(0.24f, 0.78f, 0.76f, 0.75f)), BX, BY, BW, 1.5f * Sf);
            }
            Text(Labels[b], {BX + BW * 0.5, BY + 4.0 * S}, TxtCol, 0.83f * Sf, true);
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
}

void ARiverfrontHUD::DrawTacticalSelectionPanel(const ARiverfrontController& Controller,
    const ARiverfrontUnit* SelectedUnit, bool bSquadSelected, float PanelOffset, float Height)
{
    const float Width = Canvas->ClipX;
    const double S = ComputeHudScale(Width, Height);
    const float Sf = static_cast<float>(S);
    const float ScaledOff = PanelOffset * Sf;
    const FLinearColor Allied(0.42f, 0.72f, 0.97f, 1.0f);
    const FLinearColor Opfor(1.0f, 0.34f, 0.28f, 1.0f);
    const ARiverfrontUnit* AttackTarget = SelectedUnit ? SelectedUnit->GetAttackTarget() : nullptr;
    const TArray<TObjectPtr<ARiverfrontUnit>>& SelectedList = Controller.GetSelectedUnits();
    const int32 MultiCount = SelectedList.Num();
    const bool bMortarSelected = (MultiCount <= 1) && SelectedUnit && SelectedUnit->IsMortar();
    const bool bInspecting = bSquadSelected && Controller.IsInspectingSquad();
    if (MultiCount > 1)
    {
        DrawRect(Slate, 17.0f * Sf, Height - 114.0f * Sf, 326.0f * Sf, 96.0f * Sf);
        DrawRect(Cyan, 17.0f * Sf, Height - 114.0f * Sf, 2.0f * Sf, 96.0f * Sf);
        Text(FString::Printf(TEXT("%d UNITS SELECTED"), MultiCount), {29.0 * S, Height - 106.0 * S}, Pale, 1.32f * Sf);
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
        Text(RosterLine, {29.0 * S, Height - 78.0 * S}, Cyan, 0.96f * Sf);
        Text(TEXT("RMB move / attack   |   Alt+RMB bound"), {29.0 * S, Height - 56.0 * S}, Muted, 0.92f * Sf);
        Text(TEXT("X stop   |   Shift+click add/remove"), {29.0 * S, Height - 37.0 * S}, Muted, 0.90f * Sf);
    }
    else
    {
    DrawRect(Slate, 17.0f * Sf, Height - 91.0f * Sf - ScaledOff, 304.0f * Sf, 73.0f * Sf + ScaledOff);
    DrawRect(Cyan, 17.0f * Sf, Height - 91.0f * Sf - ScaledOff, 2.0f * Sf, 73.0f * Sf + ScaledOff);
    const FString SelectionLabel = bSquadSelected
        ? SelectedUnit->GetCallsign() + (SelectedUnit->GetSide() == ERiverfrontSide::Allied ? TEXT("  /  US INFANTRY") : TEXT("  /  OPFOR SQUAD"))
        : (SelectedUnit ? SelectedUnit->GetCallsign() : (Controller.IsSandboxMode() ? TEXT("No unit selected") : TEXT("No Allied unit selected")));
    if (SelectedUnit)
    {
        DrawUnitIconBadge(*SelectedUnit, {41.0 * S, Height - 73.0 * S - ScaledOff}, 28.0f * Sf, false, false,
            static_cast<float>(GetWorld()->GetTimeSeconds()));
        Text(SelectionLabel, {61.0 * S, Height - 83.0 * S - ScaledOff}, Pale, 1.32f * Sf);
    }
    else
    {
        Text(SelectionLabel, {29.0 * S, Height - 83.0 * S - ScaledOff}, Pale, 1.36f * Sf);
    }

    if (bMortarSelected)
    {
        const FRiverfrontCombatState& Combat = SelectedUnit->GetCombat();
        Text(FString::Printf(TEXT("M224 LIGHT MORTAR   /   HP %d / %d"), Combat.Health, Combat.MaxHealth),
            {29.0 * S, Height - 156.0 * S}, Muted, 1.01f * Sf);
        Text(FString::Printf(TEXT("ROUNDS %d   /   %s"), Controller.GetMortarAmmo(), *Controller.GetMortarDetail()),
            {29.0 * S, Height - 134.0 * S}, Pale, 0.91f * Sf);
        const TCHAR* Modes[] = {TEXT("3 General"), TEXT("4 Direct"), TEXT("5 Attached")};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Modes); ++Index)
        {
            const FBox2D Bounds = MortarModeBounds(Width, Height, Index);
            const bool bActive = Index == static_cast<int32>(Controller.GetMortarMode());
            DrawRect(bActive ? FLinearColor(.11f,.28f,.27f,.97f) : FLinearColor(.06f,.10f,.11f,.98f),
                Bounds.Min.X, Bounds.Min.Y, Bounds.GetSize().X, Bounds.GetSize().Y);
            Text(Modes[Index], {Bounds.GetCenter().X, Bounds.Min.Y + 4.0 * S}, bActive ? Cyan : Muted, 0.94f * Sf, true);
        }
        Text(TEXT("RMB enemy  /  Shift+RMB ground"), {29.0 * S, Height - 71.0 * S}, Muted, 0.99f * Sf);
        Text(Controller.GetMortarStatus(), {29.0 * S, Height - 41.0 * S}, Warm, 1.04f * Sf);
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
                {29.0 * S, Height - 58.0 * S - ScaledOff}, Wounded > 0 || Killed > 0 ? Warm : Muted, 1.00f * Sf);
            const FString LostSpecs = SelectedUnit->GetLostSpecialistsSummary();
            const FString PowerLine = LostSpecs.IsEmpty()
                ? FString::Printf(TEXT("FIREPOWER %d%%"), Firepower)
                : FString::Printf(TEXT("FIREPOWER %d%%   /   %s"), Firepower, *LostSpecs);
            Text(PowerLine, {29.0 * S, Height - 39.0 * S - ScaledOff}, PowerCol, 0.96f * Sf);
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
                Combat.Health, Combat.MaxHealth), {29.0 * S, Height - 58.0 * S - ScaledOff}, Muted, 1.03f * Sf);
            if (SelectedUnit->IsTechnical())
            {
                const FString TechStatus = SelectedUnit->GetTechnicalDamageStatus();
                if (!TechStatus.IsEmpty())
                {
                    Text(TechStatus, {29.0 * S, Height - 39.0 * S - ScaledOff}, Warm, 0.90f * Sf);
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
                {29.0 * S, Height - (bInspecting ? 102.0 : 84.0) * S}, Muted, 0.98f * Sf);
        }
        if (bInspecting)
        {
            const int32 Soldier = Controller.SoldierAtCursor(*SelectedUnit);
            Text(Soldier == INDEX_NONE ? TEXT("Hover soldier for weapon") : SelectedUnit->SoldierWeaponName(Soldier),
                {29.0 * S, Height - 80.0 * S}, Soldier == INDEX_NONE ? Muted : Pale, 0.94f * Sf);
        }
        if (SelectedUnit->IsAnySoldierInMelee())
        {
            Text(TEXT("HAND-TO-HAND COMBAT!"), {29.0 * S, Height - 40.0 * S}, FLinearColor(1.0f, 0.28f, 0.24f, 1.0f), 1.06f * Sf);
        }
        else if (SelectedUnit->IsRenderingAid())
        {
            Text(FString::Printf(TEXT("AID: %s %d%%"), SelectedUnit->GetAidProcedureLabel(),
                FMath::RoundToInt(SelectedUnit->GetAidProgress() * 100.0)),
                {29.0 * S, Height - 40.0 * S}, Cyan, 1.00f * Sf);
        }
        else if (SelectedUnit->IsSuppressingFire(GetWorld()->GetTimeSeconds()))
        {
            Text(TEXT("SUPPRESSIVE FIRE!"), {29.0 * S, Height - 40.0 * S}, FLinearColor(1.0f, 0.78f, 0.24f, 1.0f), 1.04f * Sf);
        }
        else if (SelectedUnit->IsSuppressReloading(GetWorld()->GetTimeSeconds()))
        {
            Text(TEXT("RELOADING MAGS"), {29.0 * S, Height - 40.0 * S}, Warm, 1.02f * Sf);
        }
        else if (SelectedUnit->IsPreparingAT4())
        {
            Text(TEXT("SHOULDERING AT4!"), {29.0 * S, Height - 40.0 * S}, FLinearColor(0.96f, 0.80f, 0.24f, 1.0f), 1.04f * Sf);
        }
        else if (SelectedUnit->HasPendingAT4Order())
        {
            Text(TEXT("CLOSING FOR AT4"), {29.0 * S, Height - 40.0 * S}, FLinearColor(0.96f, 0.80f, 0.24f, 1.0f), 1.02f * Sf);
        }
        else if (SelectedUnit->IsPreparingSmokeGrenade())
        {
            Text(TEXT("THROWING SMOKE"), {29.0 * S, Height - 40.0 * S}, FLinearColor(0.84f, 0.96f, 1.0f, 1.0f), 1.04f * Sf);
        }
        else if (SelectedUnit->HasPendingSmokeGrenadeOrder())
        {
            Text(TEXT("CLOSING FOR SMOKE"), {29.0 * S, Height - 40.0 * S}, FLinearColor(0.84f, 0.96f, 1.0f, 1.0f), 1.02f * Sf);
        }
        else if (SelectedUnit->IsPreparingFragGrenade())
        {
            Text(TEXT("THROWING FRAG"), {29.0 * S, Height - 40.0 * S}, Warm, 1.04f * Sf);
        }
        else if (SelectedUnit->HasPendingFragGrenadeOrder())
        {
            Text(TEXT("CLOSING FOR FRAG"), {29.0 * S, Height - 40.0 * S}, Warm, 1.02f * Sf);
        }
        else if (SelectedUnit->IsFireAndManeuverActive())
        {
            const double HudNowAction = GetWorld()->GetTimeSeconds();
            const ERiverfrontFlankPhase AP = SelectedUnit->GetFlankPhase();
            const FString ActionText = (AP == ERiverfrontFlankPhase::FlankBurst)
                ? FString::Printf(TEXT("FIRE & MANEUVER — FLANK BURST! (%.0fs)"), FMath::CeilToDouble(SelectedUnit->GetFlankBurstRemaining(HudNowAction)))
                : ((AP == ERiverfrontFlankPhase::Crossing) ? TEXT("FIRE & MANEUVER — FLANKING") : TEXT("FIRE & MANEUVER — SMOKE & SUPPRESS"));
            Text(ActionText, {29.0 * S, Height - 40.0 * S}, FLinearColor(1.0f, 0.72f, 0.24f, 1.0f), 0.94f * Sf);
        }
        else if (SelectedUnit->IsDiggingFoxhole())
        {
            const double Rem = SelectedUnit->GetFoxholeDigRemaining(GetWorld()->GetTimeSeconds());
            Text(FString::Printf(TEXT("DIGGING FOXHOLE (%.0fs)"), FMath::CeilToDouble(Rem)), {29.0 * S, Height - 40.0 * S}, Warm, 1.04f * Sf);
        }
        else if (SelectedUnit->IsBounding())
        {
            Text(TEXT("BOUNDING OVERWATCH"), {29.0 * S, Height - 40.0 * S}, Cyan, 1.04f * Sf);
        }
        else if (SelectedUnit->IsOpforInfantry())
        {
            const FString OpStatus = (AttackTarget && AttackTarget->IsAlive())
                ? FString::Printf(TEXT("POSTURE: %s  |  %s"), SelectedUnit->GetOpforPostureLabel(), *AttackTarget->GetCallsign())
                : FString::Printf(TEXT("POSTURE: %s"), SelectedUnit->GetOpforPostureLabel());
            Text(OpStatus, {29.0 * S, Height - 40.0 * S}, Warm, 1.00f * Sf);
        }
        else if (AttackTarget && AttackTarget->IsAlive())
        {
            const TCHAR* Order = SelectedUnit->IsAttackRouteBlocked() ? TEXT("NO CLEAR ROUTE TO") :
                (SelectedUnit->IsMoving() ? TEXT("APPROACHING") : TEXT("ENGAGING"));
            Text(FString::Printf(TEXT("%s  %s"), Order, *AttackTarget->GetCallsign()),
                {29.0 * S, Height - 40.0 * S}, Warm, 1.04f * Sf);
        }
        else
        {
            Text(SelectedUnit->IsMoving() ? TEXT("MOVING") : TEXT("AWAITING ORDERS"), {29.0 * S, Height - 40.0 * S}, Allied, 1.02f * Sf);
        }
        if (bSquadSelected)
        {
            const FBox2D BoundBtn = BoundButtonBounds(Width, Height);
            const bool bActive = Controller.IsBoundOrderMode() || SelectedUnit->IsBounding();
            DrawRect(bActive ? FLinearColor(0.11f, 0.28f, 0.27f, 0.98f) : FLinearColor(0.06f, 0.10f, 0.11f, 0.98f),
                BoundBtn.Min.X, BoundBtn.Min.Y, BoundBtn.GetSize().X, BoundBtn.GetSize().Y);
            DrawRect(bActive ? Cyan : Muted, BoundBtn.Min.X, BoundBtn.Min.Y, 2.0f * Sf, BoundBtn.GetSize().Y);
            Text(TEXT("B: Bound"), {BoundBtn.GetCenter().X, BoundBtn.Min.Y + 3.5 * S}, bActive ? Pale : Muted, 0.92f * Sf, true);

            const double HudNowCard = GetWorld()->GetTimeSeconds();
            const int32 FragLeft = SelectedUnit->GetHandGrenadeCount();
            const double FragCd = SelectedUnit->GetHandGrenadeCooldownRemaining(HudNowCard);
            const FBox2D FragBtn = FragButtonBounds(Width, Height);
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
            DrawRect(FragAccent, FragBtn.Min.X, FragBtn.Min.Y, 2.5f * Sf, FragBtn.GetSize().Y);
            Text(FragLabel, {FragBtn.GetCenter().X, FragBtn.Min.Y + 3.5 * S},
                bFragActive ? Pale : (bFragReady ? Pale : Muted), 0.90f * Sf, true);

            const int32 SmokeLeft = SelectedUnit->GetSmokeGrenadeCount();
            const double SmokeCd = SelectedUnit->GetSmokeGrenadeCooldownRemaining(HudNowCard);
            const FBox2D SmokeBtn = SmokeButtonBounds(Width, Height);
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
            DrawRect(SmokeAccent, SmokeBtn.Min.X, SmokeBtn.Min.Y, 2.5f * Sf, SmokeBtn.GetSize().Y);
            Text(SmokeLabel, {SmokeBtn.GetCenter().X, SmokeBtn.Min.Y + 3.5 * S},
                bSmokeActive ? Pale : (bSmokeReady ? Pale : Muted), 0.88f * Sf, true);

            const bool bSupActive = Controller.IsSuppressOrderMode() || SelectedUnit->IsSuppressingFire(HudNowCard);
            const bool bSupReload = SelectedUnit->IsSuppressReloading(HudNowCard);
            const double SupCd = SelectedUnit->GetSuppressCooldownRemaining(HudNowCard);
            const bool bSupReady = SelectedUnit->CanSuppressiveFireNow(HudNowCard);
            const FBox2D SupBtn = SuppressButtonBounds(Width, Height);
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
            DrawRect(SupAccent, SupBtn.Min.X, SupBtn.Min.Y, 2.5f * Sf, SupBtn.GetSize().Y);
            Text(SupLabel, {SupBtn.GetCenter().X, SupBtn.Min.Y + 3.5 * S},
                bSupActive ? Pale : (bSupReady ? Pale : Muted), 0.88f * Sf, true);

            if (SelectedUnit->GetSide() == ERiverfrontSide::Allied)
            {
                const int32 AT4Left = SelectedUnit->GetAT4Count();
                const bool bAT4Active = Controller.IsAT4OrderMode() || SelectedUnit->IsPreparingAT4() || SelectedUnit->HasPendingAT4Order();
                const bool bAT4Ready = SelectedUnit->CanFireAT4Now(HudNowCard);
                const FBox2D AT4Btn = AT4ButtonBounds(Width, Height);
                const FLinearColor AT4Gold(0.96f, 0.78f, 0.22f, 1.0f);
                const FLinearColor AT4Bg = bAT4Active
                    ? FLinearColor(0.30f, 0.24f, 0.06f, 0.98f)
                    : (bAT4Ready ? FLinearColor(0.10f, 0.13f, 0.07f, 0.98f) : FLinearColor(0.05f, 0.07f, 0.07f, 0.92f));
                const FLinearColor AT4Accent = bAT4Active ? AT4Gold : (bAT4Ready ? FLinearColor(0.84f, 0.74f, 0.28f, 1.0f) : Muted);
                const FString AT4Label = SelectedUnit->IsPreparingAT4()
                    ? TEXT("AT4 AIMING!")
                    : (AT4Left > 0 ? FString::Printf(TEXT("T: AT4 (%d)"), AT4Left) : TEXT("AT4 SPENT"));
                DrawRect(AT4Bg, AT4Btn.Min.X, AT4Btn.Min.Y, AT4Btn.GetSize().X, AT4Btn.GetSize().Y);
                DrawRect(AT4Accent, AT4Btn.Min.X, AT4Btn.Min.Y, 2.5f * Sf, AT4Btn.GetSize().Y);
                Text(AT4Label, {AT4Btn.GetCenter().X, AT4Btn.Min.Y + 3.5 * S},
                    (bAT4Active || bAT4Ready) ? Pale : Muted, 0.88f * Sf, true);
            }

            const bool bDigging = SelectedUnit->IsDiggingFoxhole();
            const double DigRem = SelectedUnit->GetFoxholeDigRemaining(HudNowCard);
            const FBox2D FoxBtn = FoxholeButtonBounds(Width, Height);
            const FLinearColor FoxBg = bDigging ? FLinearColor(0.28f, 0.21f, 0.08f, 0.98f) : FLinearColor(0.07f, 0.11f, 0.08f, 0.98f);
            const FLinearColor FoxAccent = bDigging ? Warm : FLinearColor(0.68f, 0.56f, 0.34f, 1.0f);
            const FString FoxLabel = bDigging
                ? FString::Printf(TEXT("Digging %.0fs"), FMath::CeilToDouble(DigRem))
                : TEXT("K: Foxhole");
            DrawRect(FoxBg, FoxBtn.Min.X, FoxBtn.Min.Y, FoxBtn.GetSize().X, FoxBtn.GetSize().Y);
            DrawRect(FoxAccent, FoxBtn.Min.X, FoxBtn.Min.Y, 2.5f * Sf, FoxBtn.GetSize().Y);
            Text(FoxLabel, {FoxBtn.GetCenter().X, FoxBtn.Min.Y + 3.5 * S}, Pale, 0.88f * Sf, true);

            if (SelectedUnit->HasWoundedSoldiers() || SelectedUnit->IsRenderingAid())
            {
                const FBox2D AidBtn = AidButtonBounds(Width, Height);
                const bool bAidActive = SelectedUnit->IsRenderingAid();
                DrawRect(bAidActive ? FLinearColor(0.11f, 0.28f, 0.27f, 0.98f) : FLinearColor(0.18f, 0.12f, 0.05f, 0.96f),
                    AidBtn.Min.X, AidBtn.Min.Y, AidBtn.GetSize().X, AidBtn.GetSize().Y);
                DrawRect(bAidActive ? Cyan : Warm, AidBtn.Min.X, AidBtn.Min.Y, 2.5f * Sf, AidBtn.GetSize().Y);
                Text(bAidActive ? TEXT("Aiding...") : TEXT("H: Aid"),
                    {AidBtn.GetCenter().X, AidBtn.Min.Y + 3.5 * S}, Pale, 0.92f * Sf, true);
            }

            if (SelectedUnit->GetSide() == ERiverfrontSide::Allied)
            {
                const FBox2D PSec = PostureSectionBounds(Width, Height, PanelOffset);
                const FBox2D ASec = ActionSectionBounds(Width, Height, PanelOffset);
                const FLinearColor SecBg(0.032f, 0.052f, 0.062f, 0.94f);

                // --- Dedicated POSTURE Section (persistent until changed: Defensive / Tactical) ---
                DrawRect(SecBg, PSec.Min.X, PSec.Min.Y, PSec.GetSize().X, PSec.GetSize().Y);
                DrawRect(FLinearColor(0.24f, 0.62f, 0.74f, 0.75f), PSec.Min.X, PSec.Min.Y, PSec.GetSize().X, 1.5f * Sf);
                Text(TEXT("POSTURE"), {PSec.Min.X + 7.0 * S, PSec.Min.Y + 2.5 * S}, Cyan, 0.74f * Sf, false);
                Text(TEXT("[Y]"), {PSec.Max.X - 22.0 * S, PSec.Min.Y + 2.5 * S}, Muted, 0.72f * Sf, false);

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
                    const FBox2D PBtn = PostureButtonBounds(Width, Height, PanelOffset, p);
                    const bool bOn = (ActivePosture == PVals[p]);
                    DrawRect(bOn ? PBgs[p] : FLinearColor(0.045f, 0.068f, 0.075f, 0.96f),
                        PBtn.Min.X, PBtn.Min.Y, PBtn.GetSize().X, PBtn.GetSize().Y);
                    DrawRect(bOn ? PAccents[p] : Muted, PBtn.Min.X, PBtn.Min.Y, PBtn.GetSize().X, (bOn ? 2.0f : 1.0f) * Sf);
                    Text(PLabels[p], {PBtn.GetCenter().X, PBtn.Min.Y + 3.5 * S}, bOn ? Pale : Muted, 0.86f * Sf, true);
                }

                // --- Dedicated ACTION Section (one-shot lifecycle: Fire and Maneuver) ---
                DrawRect(SecBg, ASec.Min.X, ASec.Min.Y, ASec.GetSize().X, ASec.GetSize().Y);
                DrawRect(FLinearColor(0.95f, 0.56f, 0.24f, 0.85f), ASec.Min.X, ASec.Min.Y, ASec.GetSize().X, 1.5f * Sf);
                Text(TEXT("ACTION"), {ASec.Min.X + 7.0 * S, ASec.Min.Y + 2.5 * S}, Warm, 0.74f * Sf, false);
                Text(TEXT("[M]"), {ASec.Max.X - 24.0 * S, ASec.Min.Y + 2.5 * S}, Muted, 0.72f * Sf, false);

                const FBox2D FMBtn = FireAndManeuverButtonBounds(Width, Height, PanelOffset);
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
                DrawRect(FMAccent, FMBtn.Min.X, FMBtn.Min.Y, FMBtn.GetSize().X, (bActionActive ? 2.5f : 1.0f) * Sf);
                Text(FMLabel, {FMBtn.GetCenter().X, FMBtn.Min.Y + 3.5 * S}, bActionActive ? Pale : FLinearColor(0.92f, 0.84f, 0.72f, 1.0f), 0.84f * Sf, true);

                // --- Crisp Hover Tooltips matching exact Posture & Action definitions ---
                FVector2D HoverMouse;
                if (Controller.GetMousePosition(HoverMouse.X, HoverMouse.Y))
                {
                    const TCHAR* TipTitle = nullptr;
                    const TCHAR* TipLine1 = nullptr;
                    const TCHAR* TipLine2 = nullptr;
                    FLinearColor TipAccent = Cyan;
                    if (PostureButtonBounds(Width, Height, PanelOffset, 0).IsInsideOrOn(HoverMouse))
                    {
                        TipTitle = TEXT("DEFENSIVE  (POSTURE)");
                        TipLine1 = TEXT("Individual soldiers maximize cover and concealment");
                        TipLine2 = TEXT("over finding an optimal firing solution on targets.");
                        TipAccent = PAccents[0];
                    }
                    else if (PostureButtonBounds(Width, Height, PanelOffset, 1).IsInsideOrOn(HoverMouse))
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
                        const double TipY = PSec.Min.Y - 56.0 * S;
                        DrawRect(FLinearColor(0.025f, 0.042f, 0.050f, 0.96f), 17.0 * S, TipY, 399.0 * S, 50.0 * S);
                        DrawRect(TipAccent, 17.0 * S, TipY, 399.0 * S, 2.0f * Sf);
                        Text(TipTitle, {24.0 * S, TipY + 5.0 * S}, TipAccent, 0.80f * Sf, false);
                        Text(TipLine1, {24.0 * S, TipY + 20.0 * S}, Pale, 0.78f * Sf, false);
                        Text(TipLine2, {24.0 * S, TipY + 33.5 * S}, Muted, 0.78f * Sf, false);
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
}

void ARiverfrontHUD::DrawTacticalStatusAndCaptions(const ARiverfrontController& Controller,
    const ARiverfrontUnit* SelectedUnit, bool bSquadSelected, float PanelOffset, float Height,
    const FLinearColor& Allied, const FLinearColor& Opfor)
{
    const double S = ComputeHudScale(Canvas->ClipX, Height);
    const float Sf = static_cast<float>(S);
    const float ScaledOff = PanelOffset * Sf;
    if (!Controller.GetNotice().IsEmpty())
    {
        const float NoticeLift = (bSquadSelected && SelectedUnit && SelectedUnit->GetSide() == ERiverfrontSide::Allied) ? (46.0f * Sf) : 0.0f;
        Text(Controller.GetNotice(), {20.0 * S, Height - 114.0 * S - ScaledOff - NoticeLift}, Warm, 1.06f * Sf);
    }

    DrawRect(Slate, 17.0f * Sf, 17.0f * Sf, 212.0f * Sf, 43.0f * Sf);
    if (Controller.IsNaturalValleyMode())
    {
        Text(TEXT("NATURAL VALLEY"), {28.0 * S, 22.0 * S}, Cyan, 1.35f * Sf);
        Text(FString::Printf(TEXT("1008x1008m  |  %s  |  %s"),
            Controller.IsNaturalValleyAridBiome() ? TEXT("ARID") : TEXT("TEMPERATE"),
            Controller.IsLowAngle() ? TEXT("LOW") : TEXT("TOP")), {28.0 * S, 42.0 * S}, Muted, 0.88f * Sf);
        DrawSandboxControls(Controller);
    }
    else if (Controller.IsSandboxMode())
    {
        const double TacticalSize = Controller.GetSandboxSize() * RiverfrontTacticalMetresPerUnit;
        Text(TEXT("SANDBOX"), {28.0 * S, 22.0 * S}, Cyan, 1.35f * Sf);
        Text(FString::Printf(TEXT("%.0fx%.0fm  |  20m GRID  |  %s"), TacticalSize, TacticalSize,
            Controller.IsLowAngle() ? TEXT("LOW") : TEXT("TOP")), {28.0 * S, 42.0 * S}, Muted, 0.88f * Sf);
        DrawSandboxControls(Controller);
    }
    else
    {
        Text(Controller.IsAfghanVillageMode() ? TEXT("AFGHAN VALLEY") : TEXT("RIVERFRONT"), {28.0 * S, 22.0 * S}, Pale, 1.35f * Sf);
        Text(Controller.IsLowAngle() ? TEXT("LOW CAMERA") : TEXT("TACTICAL OVERVIEW"), {28.0 * S, 42.0 * S}, Muted, 0.95f * Sf);
    }
    if (!Controller.GetMortarRadioCaption().IsEmpty())
    {
        float Width = 0.0f;
        float LineHeight = 0.0f;
        const FString& Caption = Controller.GetMortarRadioCaption();
        GetTextSize(Caption, Width, LineHeight, GEngine->GetSmallFont(), 1.0f);
        const float RadioX = (Controller.IsSandboxMode() ? 240.0f : 17.0f) * Sf;
        const float RadioY = (Controller.IsSandboxMode() ? 74.0f : 71.0f) * Sf;
        const float RadioScale = FMath::Min(1.06f * Sf, FMath::Max(0.0f, Canvas->ClipX - RadioX - 245.0f * Sf) / FMath::Max(Width, 1.0f));
        DrawRect(Slate, RadioX, RadioY, Width * RadioScale + 24.0f * Sf, 28.0f * Sf);
        DrawRect(Cyan, RadioX, RadioY, 2.0f * Sf, 28.0f * Sf);
        Text(Caption, {RadioX + 12.0 * S, RadioY + 6.0 * S}, Pale, RadioScale);
    }
    if (!Controller.GetApacheRadioCaption().IsEmpty())
    {
        float Width = 0.0f;
        float LineHeight = 0.0f;
        const FString& Caption = Controller.GetApacheRadioCaption();
        GetTextSize(Caption, Width, LineHeight, GEngine->GetSmallFont(), 1.0f);
        const float RadioX = (Controller.IsSandboxMode() ? 240.0f : 17.0f) * Sf;
        const float BaseY = (Controller.IsSandboxMode() ? 74.0f : 71.0f) * Sf;
        const float RadioY = Controller.GetMortarRadioCaption().IsEmpty() ? BaseY : (BaseY + 34.0f * Sf);
        const float RadioScale = FMath::Min(1.06f * Sf, FMath::Max(0.0f, Canvas->ClipX - RadioX - 245.0f * Sf) / FMath::Max(Width, 1.0f));
        DrawRect(Slate, RadioX, RadioY, Width * RadioScale + 24.0f * Sf, 28.0f * Sf);
        DrawRect(Warm, RadioX, RadioY, 2.0f * Sf, 28.0f * Sf);
        Text(Caption, {RadioX + 12.0 * S, RadioY + 6.0 * S}, FLinearColor(1.0f, 0.90f, 0.62f, 1.0f), RadioScale);
    }
    const int32 AlliedCount = Controller.GetActiveCount(ERiverfrontSide::Allied);
    const int32 OpforCount = Controller.GetActiveCount(ERiverfrontSide::Opfor);
    const float StatusX = Canvas->ClipX - 227.0f * Sf;
    DrawRect(Slate, StatusX, 17.0f * Sf, 210.0f * Sf, 53.0f * Sf);
    Text(FString::Printf(TEXT("ALLIES  %d"), AlliedCount), {StatusX + 12.0 * S, 23.0 * S}, Allied, 1.23f * Sf);
    Text(FString::Printf(TEXT("OPFOR  %d"), OpforCount), {StatusX + 118.0 * S, 23.0 * S}, Opfor, 1.23f * Sf);
    const TCHAR* EncounterStatus = Controller.IsSandboxMode()
        ? (Controller.IsSandboxAIEnabled() ? TEXT("SANDBOX  /  AI ENGAGING") : TEXT("SANDBOX  /  AI HOLD FIRE"))
        : (Controller.HasCombatStarted() ? TEXT("ENGAGEMENT ACTIVE") : TEXT("Right-click a red unit to attack"));
    if (!Controller.IsSandboxMode() && Controller.HasEncounterEnded())
    {
        EncounterStatus = AlliedCount == 0 && OpforCount == 0 ? TEXT("BOTH FORCES DEFEATED") :
            (OpforCount == 0 ? TEXT("ALLIED VICTORY") : TEXT("ALLIES DEFEATED"));
    }
    Text(EncounterStatus, {StatusX + 12.0 * S, 48.0 * S}, Pale, 0.96f * Sf);

    const FString Controls = Controller.IsSandboxMode()
        ? TEXT("Space Pause  O AtkMove  L FoW  1-9 Grps  G Frag  V Smoke  C Suppress  T AT4  B Bound  H Aid  F1/F2 Cam")
        : (bSquadSelected
            ? TEXT("Space Pause  O AtkMove  L FoW  1-9 Grps  Y Posture  M Maneuver  G Frag  V Smoke  B Bound  F1/F2 Cam  X Stop")
            : TEXT("Space Pause  O AtkMove  L FoW  1-9 Grps  WASD Pan  Q/E Rot  F1/F2 Cam  Shift+RMB Queue  X Stop  Tab Supply"));
    if (Canvas->ClipX > 880.0 * S)
    {
        float Width = 0.0f;
        float TextHeight = 0.0f;
        GetTextSize(Controls, Width, TextHeight, GEngine->GetSmallFont(), Sf);
        const float PadX = FMath::Min(Width, Canvas->ClipX - 460.0f * Sf);
        const float BarScale = PadX < Width ? (Sf * PadX / FMath::Max(Width, 1.0f)) : Sf;
        const float DrawW = Width * (BarScale / Sf);
        DrawRect(Slate, Canvas->ClipX - DrawW - 34.0f * Sf, Height - 44.0f * Sf, DrawW + 17.0f * Sf, 25.0f * Sf);
        Text(Controls, {Canvas->ClipX - DrawW - 25.0 * S, Height - 38.0 * S}, Pale, BarScale);
    }
}

void ARiverfrontHUD::DrawTacticalMinimap(const ARiverfrontController& Controller)
{
    const double S = ComputeHudScale(Canvas->ClipX, Canvas->ClipY);
    const float Sf = static_cast<float>(S);
    if (Canvas->ClipX <= 880.0 * S || Canvas->ClipY <= 360.0 * S || !Controller.GetEnvironment())
    {
        return;
    }
    const FBox2D MapRect = MinimapBounds(Canvas->ClipX, Canvas->ClipY);
    const FVector2D Size = MapRect.GetSize();
    const FBox2D Bounds = Controller.GetEnvironment()->GetPlayableBounds();

    DrawRect(FLinearColor(0.018f, 0.030f, 0.034f, 0.90f), MapRect.Min.X, MapRect.Min.Y, Size.X, Size.Y);
    // Subtle tactical grid crosshairs
    DrawLine(MapRect.Min.X, MapRect.GetCenter().Y, MapRect.Max.X, MapRect.GetCenter().Y, FLinearColor(0.22f, 0.36f, 0.38f, 0.35f), 1.0f);
    DrawLine(MapRect.GetCenter().X, MapRect.Min.Y, MapRect.GetCenter().X, MapRect.Max.Y, FLinearColor(0.22f, 0.36f, 0.38f, 0.35f), 1.0f);
    DrawLine(MapRect.Min.X, MapRect.Min.Y, MapRect.Max.X, MapRect.Min.Y, Cyan, 1.5f * Sf);
    DrawLine(MapRect.Min.X, MapRect.Max.Y, MapRect.Max.X, MapRect.Max.Y, Cyan, 1.0f);
    DrawLine(MapRect.Min.X, MapRect.Min.Y, MapRect.Min.X, MapRect.Max.Y, Cyan, 1.0f);
    DrawLine(MapRect.Max.X, MapRect.Min.Y, MapRect.Max.X, MapRect.Max.Y, Cyan, 1.0f);

    const double Now = GetWorld()->GetTimeSeconds();
    for (const ARiverfrontUnit* Unit : Controller.GetUnits())
    {
        if (!Unit || !Unit->IsAlive() || Unit->IsEmbarked())
        {
            continue;
        }
        const bool bAllied = Unit->GetSide() == ERiverfrontSide::Allied;
        if (!bAllied && !Controller.IsUnitSpottedForPlayer(*Unit))
        {
            if (const FRiverfrontIntelContact* Contact = Controller.GetEnemyIntel().Find(Unit))
            {
                if (Contact->LastSeenAt > -5.0 && (Now - Contact->LastSeenAt) <= 20.0)
                {
                    const FVector2D Ghost = WorldToMinimapScreen(Contact->LastKnownPos, Bounds, MapRect);
                    DrawRect(FLinearColor(0.98f, 0.72f, 0.24f, 0.55f), Ghost.X - 2.0f * Sf, Ghost.Y - 2.0f * Sf, 4.0f * Sf, 4.0f * Sf);
                }
            }
            continue;
        }
        const FVector2D Pt = WorldToMinimapScreen(Unit->GetGroundPosition(), Bounds, MapRect);
        const FLinearColor DotCol = bAllied ? FLinearColor(0.32f, 0.74f, 1.0f, 1.0f) : FLinearColor(1.0f, 0.28f, 0.24f, 1.0f);
        if (Controller.IsUnitSelected(Unit))
        {
            DrawRect(Cyan, Pt.X - 4.0f * Sf, Pt.Y - 4.0f * Sf, 8.0f * Sf, 8.0f * Sf);
        }
        DrawRect(DotCol, Pt.X - 2.5f * Sf, Pt.Y - 2.5f * Sf, 5.0f * Sf, 5.0f * Sf);
    }

    const FString Header = Controller.IsFogOfWarEnabled() ? TEXT("MINIMAP  [FOW ON · L]") : TEXT("MINIMAP  [FOW OFF · L]");
    Text(Header, {MapRect.Min.X + 6.0 * S, MapRect.Min.Y + 4.0 * S}, Muted, 0.76f * Sf);
}

void ARiverfrontHUD::DrawOperational(const ARiverfrontController& Controller)
{
    const double S = ComputeHudScale(Canvas->ClipX, Canvas->ClipY);
    const float Sf = static_cast<float>(S);
    const FRiverfrontShipment& Shipment = Controller.GetShipment();
    const float Width = FMath::Min(Canvas->ClipX - 70.0f * Sf, 720.0f * Sf);
    const float X = (Canvas->ClipX - Width) * 0.5f;
    const float Y = Canvas->ClipY * 0.23f;
    DrawRect(FLinearColor(0.016f, 0.023f, 0.024f, 0.71f), 0, 0, Canvas->ClipX, Canvas->ClipY);
    DrawRect(Slate, X, Y, Width, 247.0f * Sf);
    DrawRect(Cyan, X, Y, Width, 2.0f * Sf);
    Text(TEXT("DIVISION LOGISTICS"), {X + 24.0 * S, Y + 18.0 * S}, Pale, 2.05f * Sf);
    Text(TEXT("One allocation to the riverfront engagement"), {X + 24.0 * S, Y + 53.0 * S}, Muted, 1.15f * Sf);

    const float Begin = X + 36.0f * Sf;
    const float End = X + Width - 36.0f * Sf;
    const float TrackY = Y + 117.0f * Sf;
    DrawLine(Begin, TrackY, End, TrackY, Muted, 2.0f * Sf);
    DrawRect(Cyan, Begin - 4.0f * Sf, TrackY - 4.0f * Sf, 8.0f * Sf, 8.0f * Sf);
    DrawRect(Cyan, End - 4.0f * Sf, TrackY - 4.0f * Sf, 8.0f * Sf, 8.0f * Sf);
    const double Completion = FMath::Clamp(1.0 - Shipment.TimeRemaining / Shipment.TotalTravelTime, 0.0, 1.0);
    const float Convoy = FMath::Lerp(Begin, End, static_cast<float>(Completion));
    DrawRect(Shipment.bDelivered ? Cyan : Warm, Convoy - 5.0f * Sf, TrackY - 5.0f * Sf, 10.0f * Sf, 10.0f * Sf);
    Text(TEXT("DIVISION DEPOT"), {Begin, TrackY - 29.0 * S}, Pale, 1.05f * Sf);
    Text(TEXT("ALPHA"), {End - 44.0 * S, TrackY - 29.0 * S}, Pale, 1.05f * Sf);
    const FString Progress = Shipment.bDelivered
        ? FString::Printf(TEXT("DELIVERED  +%d AMMO"), Shipment.CargoAmmo)
        : FString::Printf(TEXT("IN TRANSIT  %d AMMO   |   ETA %s"), Shipment.CargoAmmo, *FormatTime(Shipment.TimeRemaining));
    Text(Progress, {X + 24.0 * S, Y + 147.0 * S}, Shipment.bDelivered ? Cyan : Warm, 1.28f * Sf);
    Text(FString::Printf(TEXT("ALPHA AVAILABLE AMMO  %d"), Shipment.AvailableAmmo), {X + 24.0 * S, Y + 177.0 * S}, Pale, 1.21f * Sf);
    Text(TEXT("Tab  Return to tactical view"), {X + 24.0 * S, Y + 218.0 * S}, Muted, 1.08f * Sf);
}
