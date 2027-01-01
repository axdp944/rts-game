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
        const FLinearColor Accent = bHovered ? Cyan : Warm;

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
    if (FParse::Param(FCommandLine::Get(), TEXT("HouseReview"))) return;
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
        TEXT("US_SniperTeam"),
        TEXT("US_Armor"),
        TEXT("US_Humvee"),
        TEXT("US_Mortar"),
        TEXT("US_BlackHawk"),
        TEXT("US_Casevac"),
        TEXT("US_Apache"),
        TEXT("OPFOR_Infantry"),
        TEXT("OPFOR_SniperTeam"),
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

void ARiverfrontHUD::EnsureHudThemeLoaded()
{
    if (bHudThemeLoaded)
    {
        return;
    }
    bHudThemeLoaded = true;
    static const TCHAR* ThemeKeys[] = {
        TEXT("T_HUD_PanelPlate"),
        TEXT("T_HUD_ButtonNormal"),
        TEXT("T_HUD_ButtonHover"),
        TEXT("T_HUD_ButtonActive"),
        TEXT("T_HUD_ButtonDisabled"),
        TEXT("T_Cmd_Bound"),
        TEXT("T_Cmd_Frag"),
        TEXT("T_Cmd_Smoke"),
        TEXT("T_Cmd_Suppress"),
        TEXT("T_Cmd_AT4"),
        TEXT("T_Cmd_Foxhole"),
        TEXT("T_Cmd_Aid"),
        TEXT("T_Cmd_FireManeuver"),
        TEXT("T_Cmd_Def"),
        TEXT("T_Cmd_Tac"),
        TEXT("T_Cmd_Stealth"),
        TEXT("T_Cmd_Agg"),
        TEXT("T_Cmd_MortarArea"),
        TEXT("T_Cmd_MortarTarget"),
        TEXT("T_Cmd_MortarDeploy"),
        TEXT("T_Cmd_FormAuto"),
        TEXT("T_Cmd_FormWedge"),
        TEXT("T_Cmd_FormLine"),
        TEXT("T_Cmd_FormColumn"),
        TEXT("T_Cmd_FormEchelon"),
        TEXT("T_Cmd_FormOverwatch"),
    };
    for (const TCHAR* Key : ThemeKeys)
    {
        const FString AssetPath = FString::Printf(TEXT("/Game/Riverfront/UI/Theme/%s.%s"), Key, Key);
        if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *AssetPath))
        {
            Tex->WaitForStreaming();
            HudThemeTextures.Add(FName(Key), Tex);
        }
    }
}

UTexture2D* ARiverfrontHUD::ResolveHudTexture(FName Key) const
{
    if (const TObjectPtr<UTexture2D>* Found = HudThemeTextures.Find(Key))
    {
        UTexture2D* Tex = Found->Get();
        if (Tex && Tex->GetResource() && !Tex->IsCompiling())
        {
            return Tex;
        }
    }
    return nullptr;
}

void ARiverfrontHUD::DrawMilitaryPanel(float X, float Y, float W, float H, const FLinearColor& AccentColor, float Sf)
{
    if (UTexture2D* Plate = ResolveHudTexture(FName(TEXT("T_HUD_PanelPlate"))); Plate && Plate->GetResource())
    {
        DrawTexture(Plate, X, Y, W, H, 0.0f, 0.0f, 1.0f, 1.0f, FLinearColor::White, BLEND_Translucent);
        // Subtle armored tactical accent rail along top bevel
        DrawRect(FLinearColor(AccentColor.R, AccentColor.G, AccentColor.B, 0.88f), X + 10.0f * Sf, Y + 1.0f * Sf, FMath::Max(16.0f * Sf, W - 20.0f * Sf), 2.0f * Sf);
    }
    else
    {
        DrawRect(Slate, X, Y, W, H);
        DrawRect(AccentColor, X, Y, 3.0f * Sf, H);
    }
}

void ARiverfrontHUD::DrawMilitaryButton(const FBox2D& Bounds, FName IconKey, const FString& Label, const FString& Hotkey,
    bool bActive, bool bEnabled, bool bHovered, const FLinearColor& ActiveTint, float Sf, float ProgressFill)
{
    const float X = static_cast<float>(Bounds.Min.X);
    const float Y = static_cast<float>(Bounds.Min.Y);
    const float W = static_cast<float>(Bounds.GetSize().X);
    const float H = static_cast<float>(Bounds.GetSize().Y);

    const FName PlateKey = !bEnabled ? FName(TEXT("T_HUD_ButtonDisabled"))
        : (bActive ? FName(TEXT("T_HUD_ButtonActive"))
            : (bHovered ? FName(TEXT("T_HUD_ButtonHover")) : FName(TEXT("T_HUD_ButtonNormal"))));
    const FLinearColor PlateTint = (bActive && bEnabled)
        ? FLinearColor(
            FMath::Clamp(ActiveTint.R * 0.88f + 0.14f, 0.18f, 1.0f),
            FMath::Clamp(ActiveTint.G * 0.88f + 0.14f, 0.18f, 1.0f),
            FMath::Clamp(ActiveTint.B * 0.88f + 0.14f, 0.18f, 1.0f),
            1.0f)
        : FLinearColor::White;

    if (UTexture2D* Plate = ResolveHudTexture(PlateKey); Plate && Plate->GetResource())
    {
        DrawTexture(Plate, X, Y, W, H, 0.0f, 0.0f, 1.0f, 1.0f, PlateTint, BLEND_Translucent);
    }
    else
    {
        const FLinearColor FallbackBg = !bEnabled ? FLinearColor(0.05f, 0.07f, 0.07f, 0.90f)
            : (bActive ? FLinearColor(ActiveTint.R * 0.35f, ActiveTint.G * 0.35f, ActiveTint.B * 0.35f, 0.98f)
                : (bHovered ? FLinearColor(0.11f, 0.18f, 0.18f, 0.98f) : FLinearColor(0.06f, 0.10f, 0.11f, 0.96f)));
        DrawRect(FallbackBg, X, Y, W, H);
    }

    // Active / hover military LED bar along top bevel
    if (bActive && bEnabled)
    {
        DrawRect(FLinearColor(ActiveTint.R, ActiveTint.G, ActiveTint.B, 0.96f), X + 5.0f * Sf, Y + 1.0f * Sf, FMath::Max(6.0f * Sf, W - 10.0f * Sf), 2.0f * Sf);
    }
    else if (bHovered && bEnabled)
    {
        DrawRect(FLinearColor(Cyan.R, Cyan.G, Cyan.B, 0.85f), X + 5.0f * Sf, Y + 1.0f * Sf, FMath::Max(6.0f * Sf, W - 10.0f * Sf), 1.5f * Sf);
    }

    // Optional live progress fill strip (e.g. Mortar 20s Deploy/Pack or Foxhole dig)
    if (ProgressFill >= 0.0f)
    {
        const float Clamped = FMath::Clamp(ProgressFill, 0.0f, 1.0f);
        const float BarW = FMath::Max(4.0f * Sf, W - 10.0f * Sf);
        DrawRect(FLinearColor(0.02f, 0.04f, 0.04f, 0.85f), X + 5.0f * Sf, Y + H - 4.0f * Sf, BarW, 2.5f * Sf);
        DrawRect(ActiveTint, X + 5.0f * Sf, Y + H - 4.0f * Sf, BarW * Clamped, 2.5f * Sf);
    }

    // Crisp left-aligned tactical icon silhouette
    float TextLeft = X + 6.0f * Sf;
    if (IconKey != NAME_None)
    {
        if (UTexture2D* IconTex = ResolveHudTexture(IconKey); IconTex && IconTex->GetResource())
        {
            const float IconSz = FMath::Clamp(H - 6.0f * Sf, 13.0f * Sf, 20.0f * Sf);
            const float IconX = X + 5.0f * Sf;
            const float IconY = Y + (H - IconSz) * 0.5f;
            const FLinearColor IconCol = !bEnabled ? FLinearColor(0.45f, 0.52f, 0.50f, 0.72f)
                : (bActive ? FLinearColor::White
                    : (bHovered ? FLinearColor(0.92f, 1.0f, 0.98f, 1.0f) : FLinearColor(0.86f, 0.92f, 0.89f, 0.96f)));
            DrawTexture(IconTex, IconX, IconY, IconSz, IconSz, 0.0f, 0.0f, 1.0f, 1.0f, IconCol, BLEND_Translucent);
            TextLeft = IconX + IconSz + 4.0f * Sf;
        }
    }

    // Compact right-corner military hotkey keycap pill (when button has horizontal room)
    float TextRight = X + W - 4.0f * Sf;
    if (!Hotkey.IsEmpty() && W >= 84.0f * Sf)
    {
        const float CapW = FMath::Max(14.0f * Sf, (Hotkey.Len() * 6.5f + 6.0f) * Sf);
        const float CapH = 12.5f * Sf;
        const float CapX = X + W - CapW - 4.0f * Sf;
        const float CapY = Y + 3.0f * Sf;
        DrawRect(FLinearColor(0.03f, 0.05f, 0.05f, 0.88f), CapX, CapY, CapW, CapH);
        const FLinearColor CapRim = bActive ? ActiveTint : (bHovered ? Cyan : FLinearColor(0.42f, 0.52f, 0.49f, 0.85f));
        DrawLine(CapX, CapY, CapX + CapW, CapY, CapRim, 1.0f);
        DrawLine(CapX, CapY + CapH, CapX + CapW, CapY + CapH, CapRim, 1.0f);
        DrawLine(CapX, CapY, CapX, CapY + CapH, CapRim, 1.0f);
        DrawLine(CapX + CapW, CapY, CapX + CapW, CapY + CapH, CapRim, 1.0f);
        Text(Hotkey, {CapX + CapW * 0.5, CapY + 1.0 * Sf}, bEnabled ? Cyan : Muted, 0.68f * Sf, true);
        TextRight = CapX - 3.0f * Sf;
    }

    // Auto-fitted button label text (never overflows button or collides with icon/keycap)
    const float AvailW = FMath::Max(12.0f * Sf, TextRight - TextLeft);
    float RawW = 0.0f, RawH = 0.0f;
    GetTextSize(Label, RawW, RawH, GEngine->GetSmallFont(), 1.0f);
    const float BaseScale = (W < 76.0f * Sf ? 0.78f : 0.86f) * Sf;
    const float FitScale = (RawW > 1.0f) ? FMath::Min(BaseScale, AvailW / RawW) : BaseScale;
    const float TextH = RawH * FitScale;
    const FLinearColor TxtCol = !bEnabled ? Muted : (bActive ? FLinearColor::White : (bHovered ? FLinearColor(0.95f, 1.0f, 0.98f, 1.0f) : Pale));
    Text(Label, {(TextLeft + TextRight) * 0.5, Y + (H - TextH) * 0.5f - 0.5f * Sf}, TxtCol, FitScale, true);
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
    case ERiverfrontUnitType::SniperTeam:
        Key = bOpfor ? FName(TEXT("OPFOR_SniperTeam")) : FName(TEXT("US_SniperTeam"));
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
    EnsureHudThemeLoaded();
    const FLinearColor Allied(0.42f, 0.72f, 0.97f, 1.0f);
    const FLinearColor Opfor(1.0f, 0.34f, 0.28f, 1.0f);
    const ARiverfrontUnit* SelectedUnit = Controller.GetSelected();
    const ARiverfrontUnit* AttackTarget = SelectedUnit ? SelectedUnit->GetAttackTarget() : nullptr;

    DrawTacticalGridOverlay(Controller);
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
    DrawVoiceCommandHUD(Controller);
}

void ARiverfrontHUD::DrawTacticalUnitOverlays(const ARiverfrontController& Controller,
    const ARiverfrontUnit* SelectedUnit, const ARiverfrontUnit* AttackTarget,
    const FLinearColor& Allied, const FLinearColor& Opfor)
{
    constexpr float BarWidth = 34.0f;
    const double HudNow = GetWorld()->GetTimeSeconds();

    // Selected-unit laser LOS indicator to active engagement or ordered attack target:
    // - Solid GREEN: clear LOS to exposed target
    // - GREEN -> YELLOW: clear/shootable LOS, target partially protected by cover or concealment
    // - GREEN -> RED: LOS or fire blocked at exact 3D point (building, terrain, wall, smoke, range, ROE)
    // - Sniper Teams: dedicated Marksman firing laser + special dashed CYAN Spotter optics line (switches to firing laser when Spotter draws M4/AK <= 55 m or recovers rifle)
    // - Infantry Squads: individual thin per-soldier laser lines from every living shooter (with single summary label on lead shooter)
    if (const ARiverfrontEnvironment* Env = Controller.GetEnvironment())
    {
        auto DrawLaserSegment3D = [&](const FVector& FromCm, const FVector& ToCm,
            const FLinearColor& CoreCol, const FLinearColor& GlowCol, float CoreWidth, bool bDashed)
        {
            const int32 Segs = bDashed ? 28 : 20;
            FVector2D Prev = FVector2D::ZeroVector;
            bool bPrev = false;
            for (int32 s = 0; s <= Segs; ++s)
            {
                const FVector Pt = FMath::Lerp(FromCm, ToCm, static_cast<double>(s) / static_cast<double>(Segs));
                FVector2D Sc;
                const bool bVis = Controller.ProjectWorldLocationToScreen(Pt, Sc);
                if (bVis && bPrev && (!bDashed || (s % 2 == 1)))
                {
                    if (GlowCol.A > 0.01f)
                    {
                        DrawLine(Prev.X, Prev.Y, Sc.X, Sc.Y, GlowCol, CoreWidth + 1.0f);
                    }
                    DrawLine(Prev.X, Prev.Y, Sc.X, Sc.Y, CoreCol, CoreWidth);
                }
                bPrev = bVis;
                if (bVis) Prev = Sc;
            }
        };

        const FLinearColor LaserGreen(0.18f, 0.96f, 0.40f, 0.90f);
        const FLinearColor LaserGreenGlow(0.18f, 0.96f, 0.40f, 0.20f);
        const FLinearColor LaserYellow(1.00f, 0.84f, 0.16f, 0.92f);
        const FLinearColor LaserYellowGlow(1.00f, 0.84f, 0.16f, 0.22f);
        const FLinearColor LaserRed(1.00f, 0.22f, 0.18f, 0.92f);
        const FLinearColor LaserRedGlow(1.00f, 0.22f, 0.18f, 0.24f);
        const FLinearColor LaserSpotter(0.24f, 0.88f, 1.00f, 0.82f);
        const FLinearColor LaserSpotterGlow(0.24f, 0.88f, 1.00f, 0.18f);

        auto DrawTracedLaser = [&](const FVector& StartCm, const FVector& EndCm, const FRiverfrontLOSTraceResult& Trace,
            const FLinearColor& ClearCore, const FLinearColor& ClearGlow, float CoreWidth, bool bDashed,
            bool bShowLabel, const FString& ClearText, const FString& PartialPrefix, const FString& BlockSuffix, double LabelFrac)
        {
            if (Trace.bClear)
            {
                if (Trace.bPartialCover)
                {
                    if (Trace.PartialFrac > 0.02)
                    {
                        DrawLaserSegment3D(StartCm, Trace.PartialWorldCm, ClearCore, ClearGlow, CoreWidth, bDashed);
                    }
                    DrawLaserSegment3D(Trace.PartialWorldCm, EndCm, LaserYellow, LaserYellowGlow, CoreWidth, bDashed);
                    FVector2D EndSc;
                    if (Controller.ProjectWorldLocationToScreen(EndCm, EndSc))
                    {
                        DrawLine(EndSc.X - 4.0f, EndSc.Y, EndSc.X + 4.0f, EndSc.Y, LaserYellow, 1.4f);
                        DrawLine(EndSc.X, EndSc.Y - 4.0f, EndSc.X, EndSc.Y + 4.0f, LaserYellow, 1.4f);
                    }
                    if (bShowLabel)
                    {
                        FVector2D MidSc;
                        if (Controller.ProjectWorldLocationToScreen(FMath::Lerp(StartCm, EndCm, LabelFrac), MidSc))
                        {
                            const FString Tag = (Trace.PartialReason && Trace.PartialReason[0] != TEXT('\0'))
                                ? FString::Printf(TEXT("%s%s"), *PartialPrefix, Trace.PartialReason)
                                : FString::Printf(TEXT("%sCOVER"), *PartialPrefix);
                            Text(Tag, MidSc + FVector2D(0.0, -14.0), LaserYellow, 0.76f, true);
                        }
                    }
                }
                else
                {
                    DrawLaserSegment3D(StartCm, EndCm, ClearCore, ClearGlow, CoreWidth, bDashed);
                    FVector2D EndSc;
                    if (Controller.ProjectWorldLocationToScreen(EndCm, EndSc))
                    {
                        DrawLine(EndSc.X - 4.0f, EndSc.Y, EndSc.X + 4.0f, EndSc.Y, ClearCore, 1.4f);
                        DrawLine(EndSc.X, EndSc.Y - 4.0f, EndSc.X, EndSc.Y + 4.0f, ClearCore, 1.4f);
                    }
                    if (bShowLabel && !ClearText.IsEmpty())
                    {
                        FVector2D MidSc;
                        if (Controller.ProjectWorldLocationToScreen(FMath::Lerp(StartCm, EndCm, LabelFrac), MidSc))
                        {
                            Text(ClearText, MidSc + FVector2D(0.0, -14.0), ClearCore, 0.76f, true);
                        }
                    }
                }
            }
            else
            {
                if (Trace.BlockFrac > 0.01)
                {
                    DrawLaserSegment3D(StartCm, Trace.BlockWorldCm, ClearCore, ClearGlow, CoreWidth, bDashed);
                }
                DrawLaserSegment3D(Trace.BlockWorldCm, EndCm, LaserRed, LaserRedGlow, CoreWidth, bDashed);
                FVector2D BlockSc;
                if (Controller.ProjectWorldLocationToScreen(Trace.BlockWorldCm, BlockSc))
                {
                    DrawLine(BlockSc.X - 4.0f, BlockSc.Y - 4.0f, BlockSc.X + 4.0f, BlockSc.Y + 4.0f, LaserRed, 1.6f);
                    DrawLine(BlockSc.X - 4.0f, BlockSc.Y + 4.0f, BlockSc.X + 4.0f, BlockSc.Y - 4.0f, LaserRed, 1.6f);
                    if (bShowLabel && Trace.BlockReason && Trace.BlockReason[0] != TEXT('\0'))
                    {
                        Text(FString::Printf(TEXT("%s%s"), Trace.BlockReason, *BlockSuffix),
                            BlockSc + FVector2D(0.0, -16.0), LaserRed, 0.76f, true);
                    }
                }
            }
        };

        const bool bSingleSelection = Controller.GetSelectedUnits().Num() == 1;

        for (const ARiverfrontUnit* Unit : Controller.GetSelectedUnits())
        {
            if (!Unit || !Unit->IsAlive() || Unit->IsEmbarked() || Unit->IsMortar())
            {
                continue;
            }
            const ARiverfrontUnit* EngTarget = Unit->GetAttackTarget()
                ? Unit->GetAttackTarget()
                : Unit->GetEffectiveEngagementTarget();
            if (!EngTarget || !EngTarget->IsAlive() || EngTarget->IsWiped() || !Unit->IsOpponent(*EngTarget))
            {
                continue;
            }
            if (EngTarget->GetSide() == ERiverfrontSide::Opfor && !Controller.IsUnitSpottedForPlayer(*EngTarget))
            {
                continue;
            }

            const FVector2D DefaultDst2D = EngTarget->GetGroundPosition();
            double DefaultDstEyeM = EngTarget->IsVehicle() ? 2.2 : 1.55;
            if (EngTarget->IsAircraft())
            {
                DefaultDstEyeM = FMath::Max(12.0, EngTarget->GetActorLocation().Z / Metre - Env->SurfaceZ(DefaultDst2D));
            }
            else if (EngTarget->IsGarrisoned())
            {
                DefaultDstEyeM = EngTarget->GetHouseFloor() * 3.1 + 1.55;
            }
            const double MaxRangeUnits = static_cast<double>(Unit->GetCombat().Range);
            const bool bUnitSpots = Controller.PersonallySpots(*Unit, *EngTarget);
            const bool bMeleeHold = Unit->IsInfantry() && EngTarget->IsInfantry() && !EngTarget->HasFreeNonMeleeSoldiers();

            auto ResolveTargetPointFor = [&](int32 SoldierIdx, FVector2D& OutDst2D, double& OutDstEyeM, FVector& OutEndCm)
            {
                OutDst2D = DefaultDst2D;
                OutDstEyeM = DefaultDstEyeM;
                if (SoldierIdx != INDEX_NONE && Unit->IsInfantry() && EngTarget->IsInfantry())
                {
                    const int32 TargetSol = Unit->SelectBestTargetSoldier(SoldierIdx, *EngTarget);
                    if (TargetSol != INDEX_NONE)
                    {
                        OutDst2D = EngTarget->GetSoldierWorldPos2D(TargetSol);
                        OutDstEyeM = FMath::Max(0.45, EngTarget->GetSoldierEyeOffsetM(TargetSol));
                    }
                }
                OutEndCm = FVector(OutDst2D.X * Metre, OutDst2D.Y * Metre, (Env->SurfaceZ(OutDst2D) + OutDstEyeM) * Metre);
            };

            auto EvalShooterLaser = [&](FVector2D Src2D, double SrcEyeM, bool bProne, double RangeCapUnits, int32 SoldierIdx,
                FVector2D TargetPt2D, double TargetEyeM, const FVector& TargetEndCm) -> FRiverfrontLOSTraceResult
            {
                const FVector StartCm(Src2D.X * Metre, Src2D.Y * Metre, (Env->SurfaceZ(Src2D) + SrcEyeM) * Metre);
                const double DistU = FVector2D::Distance(Src2D, TargetPt2D);
                const double DistM = DistU * RiverfrontTacticalMetresPerUnit;
                FRiverfrontLOSTraceResult Tr = Env->TraceLineOfSight(
                    Src2D, TargetPt2D, SrcEyeM, TargetEyeM, !bUnitSpots, Unit->IsInfantry(), bProne);
                if (RangeCapUnits > 0.1 && DistU > RangeCapUnits)
                {
                    const double RFrac = FMath::Clamp(RangeCapUnits / DistU, 0.0, 1.0);
                    if (Tr.bClear || RFrac < Tr.BlockFrac)
                    {
                        Tr.bClear = false;
                        Tr.BlockFrac = RFrac;
                        Tr.BlockWorldCm = FMath::Lerp(StartCm, TargetEndCm, RFrac);
                        Tr.BlockReason = TEXT("OUT OF RANGE");
                    }
                }
                if (Tr.bClear)
                {
                    if (!Unit->AllowsFire(HudNow, DistM))
                    {
                        Tr.bClear = false;
                        Tr.BlockFrac = 0.08;
                        Tr.BlockWorldCm = FMath::Lerp(StartCm, TargetEndCm, 0.08);
                        Tr.BlockReason = TEXT("HOLDING FIRE (ROE)");
                    }
                    else if (bMeleeHold)
                    {
                        Tr.bClear = false;
                        Tr.BlockFrac = 0.85;
                        Tr.BlockWorldCm = FMath::Lerp(StartCm, TargetEndCm, 0.85);
                        Tr.BlockReason = TEXT("MELEE HOLD");
                    }
                    else if (SoldierIdx != INDEX_NONE && !Unit->CanSoldierFireAt(SoldierIdx, *EngTarget))
                    {
                        Tr.bClear = false;
                        Tr.BlockFrac = 0.25;
                        Tr.BlockWorldCm = FMath::Lerp(StartCm, TargetEndCm, 0.25);
                        Tr.BlockReason = TEXT("BLOCKED");
                    }
                }
                return Tr;
            };

            if (Unit->IsSniperTeam())
            {
                // Dedicated Sniper Team visualization (targeting actual individual enemy soldier!):
                // 1) Marksman (or Spotter if Marksman down & rifle recovered): solid Green/Yellow/Red firing laser
                // 2) Living Spotter on optics: special dashed Cyan/Yellow/Red spotting line (switches to firing laser when drawing M4/AK <= 55 m)
                for (int32 s = 0; s < Unit->GetSoldierCount(); ++s)
                {
                    if (Unit->IsSoldierDown(s)) continue;
                    const FRiverfrontSoldierSpec& Spec = Unit->GetSoldierSpec(s);
                    const ERiverfrontSquadWeapon ActiveW = Unit->GetSoldierActiveWeapon(s);
                    const FVector2D SolPos = Unit->GetSoldierWorldPos2D(s);
                    const double SolEye = Unit->GetSoldierEyeOffsetM(s);
                    const FVector SolStartCm(SolPos.X * Metre, SolPos.Y * Metre, (Env->SurfaceZ(SolPos) + SolEye) * Metre);
                    FVector2D SolDst2D;
                    double SolDstEyeM = 1.55;
                    FVector SolEndCm;
                    ResolveTargetPointFor(s, SolDst2D, SolDstEyeM, SolEndCm);
                    const double DistM = FVector2D::Distance(SolPos, SolDst2D) * RiverfrontTacticalMetresPerUnit;

                    const bool bSpotterOptics = (Spec.Role == ERiverfrontSquadRole::Spotter)
                        && (ActiveW == ERiverfrontSquadWeapon::LeupoldScope || ActiveW == ERiverfrontSquadWeapon::Binoculars);
                    if (bSpotterOptics)
                    {
                        const FRiverfrontLOSTraceResult SpotTr = Env->TraceLineOfSight(
                            SolPos, SolDst2D, FMath::Max(0.85, SolEye), SolDstEyeM, /*bCheckSmoke=*/true, /*bCheckBarriers=*/false, false);
                        DrawTracedLaser(SolStartCm, SolEndCm, SpotTr, LaserSpotter, LaserSpotterGlow, 0.75f, true,
                            bSingleSelection, TEXT("SPOTTER"), TEXT("SPOTTER: "), TEXT(" (SPOTTER)"), 0.34);
                    }
                    else
                    {
                        const bool bCloseDefense = (Spec.Role == ERiverfrontSquadRole::Spotter) && !Unit->HasSpotterPickedUpSniperRifle();
                        const double RangeCap = bCloseDefense ? static_cast<double>(RiverfrontSpotterSupportRange) : MaxRangeUnits;
                        const FRiverfrontLOSTraceResult FireTr = EvalShooterLaser(
                            SolPos, SolEye, Unit->IsSoldierProne(s), RangeCap, s, SolDst2D, SolDstEyeM, SolEndCm);
                        const FString ClearLbl = bCloseDefense
                            ? FString::Printf(TEXT("SPOTTER M4 %.0fm"), DistM)
                            : FString::Printf(TEXT("SNIPER %.0fm"), DistM);
                        const FString PartialPre = bCloseDefense
                            ? FString::Printf(TEXT("SPOTTER M4 %.0fm "), DistM)
                            : FString::Printf(TEXT("SNIPER %.0fm "), DistM);
                        const FString BlockSuf = FString::Printf(TEXT(" (%.0fm)"), DistM);
                        DrawTracedLaser(SolStartCm, SolEndCm, FireTr, LaserGreen, LaserGreenGlow, 0.95f, false,
                            bSingleSelection, ClearLbl, PartialPre, BlockSuf, 0.56);
                    }
                }
            }
            else if (Unit->IsInfantry())
            {
                struct FSolLaser
                {
                    int32 Index = INDEX_NONE;
                    FVector StartCm = FVector::ZeroVector;
                    FVector EndCm = FVector::ZeroVector;
                    double DistM = 0.0;
                    FRiverfrontLOSTraceResult Trace;
                };
                TArray<FSolLaser, TInlineAllocator<RiverfrontSquadSize>> EvalList;
                int32 ClearCount = 0;
                int32 BestClearIdx = INDEX_NONE;
                double BestClearDist = 1e9;
                int32 BestBlockedIdx = INDEX_NONE;
                double BestBlockedDist = 1e9;

                for (int32 s = 0; s < Unit->GetSoldierCount(); ++s)
                {
                    if (Unit->IsSoldierDown(s)) continue;
                    const ERiverfrontSquadWeapon W = Unit->GetSoldierActiveWeapon(s);
                    if (W == ERiverfrontSquadWeapon::RPG) continue;
                    const FVector2D SolPos = Unit->GetSoldierWorldPos2D(s);
                    const double SolEye = Unit->GetSoldierEyeOffsetM(s);
                    const FVector SolStartCm(SolPos.X * Metre, SolPos.Y * Metre, (Env->SurfaceZ(SolPos) + SolEye) * Metre);
                    FVector2D SolDst2D;
                    double SolDstEyeM = 1.55;
                    FVector SolEndCm;
                    ResolveTargetPointFor(s, SolDst2D, SolDstEyeM, SolEndCm);
                    const double DistM = FVector2D::Distance(SolPos, SolDst2D) * RiverfrontTacticalMetresPerUnit;
                    const FRiverfrontLOSTraceResult Tr = EvalShooterLaser(
                        SolPos, SolEye, Unit->IsSoldierProne(s), MaxRangeUnits, s, SolDst2D, SolDstEyeM, SolEndCm);
                    const int32 ArrIdx = EvalList.Add({s, SolStartCm, SolEndCm, DistM, Tr});
                    if (Tr.bClear)
                    {
                        ++ClearCount;
                        if (DistM < BestClearDist)
                        {
                            BestClearDist = DistM;
                            BestClearIdx = ArrIdx;
                        }
                    }
                    else if (DistM < BestBlockedDist)
                    {
                        BestBlockedDist = DistM;
                        BestBlockedIdx = ArrIdx;
                    }
                }

                const int32 TotalShooters = EvalList.Num();
                const int32 PrimaryIdx = (BestClearIdx != INDEX_NONE) ? BestClearIdx : BestBlockedIdx;
                if (PrimaryIdx != INDEX_NONE)
                {
                    const FString CountStr = FString::Printf(TEXT(" (%d/%d)"), ClearCount, TotalShooters);
                    // Draw each living infantry soldier's own thin laser LOS line to their individual enemy target soldier
                    for (int32 k = 0; k < EvalList.Num(); ++k)
                    {
                        const auto& Item = EvalList[k];
                        const bool bLead = (k == PrimaryIdx);
                        DrawTracedLaser(Item.StartCm, Item.EndCm, Item.Trace,
                            LaserGreen, bLead ? LaserGreenGlow : FLinearColor::Transparent,
                            bLead ? 0.90f : 0.70f, false, bSingleSelection && bLead,
                            FString::Printf(TEXT("LOS %.0fm%s"), Item.DistM, *CountStr),
                            FString::Printf(TEXT("%.0fm%s "), Item.DistM, *CountStr),
                            FString::Printf(TEXT(" (%.0fm)%s"), Item.DistM, *CountStr), 0.50);
                    }
                }
            }
            else
            {
                const FVector2D Src2D = Unit->GetGroundPosition();
                double SrcEyeM = Unit->IsVehicle() ? 2.2 : 1.65;
                if (Unit->IsAircraft())
                {
                    SrcEyeM = FMath::Max(12.0, Unit->GetActorLocation().Z / Metre - Env->SurfaceZ(Src2D));
                }
                const FVector StartCm(Src2D.X * Metre, Src2D.Y * Metre, (Env->SurfaceZ(Src2D) + SrcEyeM) * Metre);
                const FVector DefaultEndCm(DefaultDst2D.X * Metre, DefaultDst2D.Y * Metre, (Env->SurfaceZ(DefaultDst2D) + DefaultDstEyeM) * Metre);
                const double DistM = FVector2D::Distance(Src2D, DefaultDst2D) * RiverfrontTacticalMetresPerUnit;
                const FRiverfrontLOSTraceResult Tr = EvalShooterLaser(
                    Src2D, SrcEyeM, false, MaxRangeUnits, INDEX_NONE, DefaultDst2D, DefaultDstEyeM, DefaultEndCm);
                DrawTracedLaser(StartCm, DefaultEndCm, Tr, LaserGreen, LaserGreenGlow, 0.95f, false,
                    bSingleSelection,
                    FString::Printf(TEXT("LOS %.0fm"), DistM),
                    FString::Printf(TEXT("%.0fm "), DistM),
                    FString::Printf(TEXT(" (%.0fm)"), DistM), 0.50);
            }
        }
    }
    for (const ARiverfrontUnit* Unit : Controller.GetUnits())
    {
        if (!Unit)
        {
            continue;
        }
        if (Unit->IsAlive() && Unit->GetSide() == ERiverfrontSide::Opfor && !Controller.IsUnitSpottedForPlayer(*Unit))
        {
            if (const FRiverfrontIntelContact* Contact = Controller.GetEnemyIntel().Find(Unit))
            {
                const double Age = HudNow - Contact->LastSeenAt;
                if (Contact->IsFresh(HudNow))
                {
                    FVector2D GhostPt;
                    const FVector GhostWorld(Contact->LastKnownPos.X * Metre, Contact->LastKnownPos.Y * Metre,
                        Controller.GetSurfaceZ(Contact->LastKnownPos) * Metre + 180.0);
                    if (Controller.ProjectWorldLocationToScreen(GhostWorld, GhostPt))
                    {
                        const float Fade = static_cast<float>(FMath::Clamp(1.0 - Age / 60.0, 0.25, 0.85));
                        const TCHAR* Label = Contact->State == ERiverfrontContact::Located ? TEXT("FIRE") :
                            Contact->State == ERiverfrontContact::Suspected ? TEXT("SOUND") :
                            Contact->HasThermalMemory(HudNow) ? TEXT("THERMAL HOLD") : TEXT("LAST SEEN");
                        const double Radius = Contact->Uncertainty(HudNow);
                        const FLinearColor Tint(0.98f, 0.72f, 0.24f, Fade);
                        Text(FString::Printf(TEXT("%s  %.0fs  +/- %.0fm"), Label, Age, Radius * RiverfrontTacticalMetresPerUnit),
                            GhostPt, Tint, 0.84f, true);
                        FVector2D Start = FVector2D::ZeroVector;
                        bool bStart = false;
                        for (int32 i = 0; i < 32; ++i)
                        {
                            const FVector2D P = Contact->LastKnownPos + FVector2D(Radius, 0).GetRotated(i * 11.25);
                            FVector2D End;
                            const bool bVisible = Controller.ProjectWorldLocationToScreen(
                                FVector(P.X, P.Y, Controller.GetSurfaceZ(P) + 0.1) * Metre, End);
                            if (i % 2 == 0)
                            {
                                bStart = bVisible;
                                if (bVisible) Start = End;
                            }
                            else if (bStart && bVisible) DrawLine(Start.X, Start.Y, End.X, End.Y, Tint, 1.25f);
                        }
                    }
                }
            }
            continue;
        }
        if (Unit->IsDistanceCulled()) continue;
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
        FVector2D Point;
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
                    ? FString::Printf(TEXT("CONCEALED: %s (FIRING)"), ARiverfrontEnvironment::ConcealmentTypeLabel(ConcType))
                    : FString::Printf(TEXT("CONCEALED: %s"), ARiverfrontEnvironment::ConcealmentTypeLabel(ConcType));
                Text(ConcTag, Point + FVector2D(0, StatusY), ConcealColor, 0.82f, true);
                StatusY += 14.0;
            }
        }
        if (Unit->GetSide() == ERiverfrontSide::Allied && Unit->IsInfantry())
        {
            const float Pressure = Unit->GetSuppressionPressure();
            if (Pressure > 0 || Unit->GetMorale() < 0.6f || bSelectedUnit)
            {
                DrawRect(Slate, Point.X - 32, Point.Y + StatusY, 64, 4);
                DrawRect(Pressure >= 0.8f ? Opfor : Warm, Point.X - 32, Point.Y + StatusY, 64 * Pressure, 4);
                StatusY += 7;
                if (Controller.IsUnitSelected(Unit))
                {
                    const TCHAR* Status = Unit->IsChangingCommand(HudNow) ? TEXT("  /  NEW LEADER") :
                        Unit->HasNearbySupport() ? TEXT("  /  SUPPORTED") : TEXT("");
                    Text(FString::Printf(TEXT("Pressure %.0f%%  Morale %.0f%%%s"), Pressure * 100, Unit->GetMorale() * 100, Status),
                        Point + FVector2D(0, StatusY), Pale, 0.8f, true);
                    StatusY += 14;
                }
            }
        }
        else if (const auto* Contact = Controller.GetEnemyIntel().Find(Unit); Contact && Contact->State == ERiverfrontContact::Spotted && Contact->bThermal)
        {
            Text(TEXT("THERMAL"), Point + FVector2D(0, StatusY), Warm, 0.86f, true);
            for (int32 Index = 0; Index < Unit->GetSoldierCount(); ++Index)
            {
                FVector2D Heat;
                if (!Unit->IsSoldierDown(Index) && Controller.ProjectWorldLocationToScreen(Unit->SoldierWorldMarker(Index), Heat))
                {
                    DrawRect(FLinearColor(1, 0.47f, 0.06f, 0.36f), Heat.X - 4, Heat.Y - 4, 8, 8);
                    DrawRect(FLinearColor(1, 0.94f, 0.78f), Heat.X - 1.5, Heat.Y - 1.5, 3, 3);
                }
            }
            StatusY += 14;
        }
        const bool bFriendlyInfantry = Unit->IsInfantry() && Unit->GetSide() == ERiverfrontSide::Allied;
        if (bFriendlyInfantry && Unit->IsSuppressed(HudNow) && HudNow - Unit->GetSuppressionStartedAt() < 3)
        {
            Text(TEXT("POSSIBLY SPOTTED"), Point + FVector2D(0, StatusY), Warm, 0.82f, true);
            StatusY += 14;
        }
        if (bFriendlyInfantry && Unit->IsPinned(HudNow))
        {
            Text(TEXT("PINNED!"), Point + FVector2D(0, StatusY), FLinearColor(1.0f, 0.28f, 0.18f, 1.0f), 0.94f, true);
            StatusY += 14.0;
        }
        else if (bFriendlyInfantry && Unit->IsSuppressed(HudNow))
        {
            Text(TEXT("SUPPRESSED"), Point + FVector2D(0, StatusY), Opfor, 0.86f, true);
            StatusY += 14.0;
        }
        else if (const auto* Report = Controller.GetEnemyIntel().Find(Unit);
            Report && Report->Pressure != FRiverfrontIntelContact::EPressure::Unknown)
        {
            Text(Report->Pressure == FRiverfrontIntelContact::EPressure::LikelyPinned ? TEXT("LIKELY PINNED") : TEXT("UNDER FIRE"),
                Point + FVector2D(0, StatusY), Warm, 0.86f, true);
            StatusY += 14;
        }
        if (bFriendlyInfantry && Unit->IsSuppressingFire(HudNow) && !Unit->IsFlankSplitActive())
        {
            Text(TEXT("SUPPRESSING!"), Point + FVector2D(0, -78), FLinearColor(1.0f, 0.78f, 0.24f, 1.0f), 0.94f, true);
            const auto& Pattern = Unit->GetSuppressPattern();
            const FVector2D ZoneCenter = Unit->GetSuppressTargetGround();
            constexpr int32 ZoneSegs = 28;
            const float Pulse = 0.45f + 0.25f * static_cast<float>(FMath::Sin(HudNow * 8.0));
            const FLinearColor ZoneCol(1.0f, 0.68f, 0.20f, Pulse);
            FVector2D PrevZ = FVector2D::ZeroVector;
            bool bPrevZ = false;
            for (int32 zs = 0; zs <= ZoneSegs; ++zs)
            {
                const double Ang = 2.0 * UE_PI * zs / ZoneSegs;
                const FVector2D Pt2D = ZoneCenter + Pattern.Edge(Ang, HudNow);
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
            FVector2D ZoneTagPt;
            if (Controller.ProjectWorldLocationToScreen(FVector(ZoneCenter.X * Metre, ZoneCenter.Y * Metre, Controller.GetSurfaceZ(ZoneCenter) * Metre + 12.0), ZoneTagPt))
            {
                Text(TEXT("SUPPRESS FIRE"), ZoneTagPt + FVector2D(0.0, 14.0), FLinearColor(1.0f, 0.78f, 0.28f, 0.85f), 0.74f, true);
            }
        }
        else if (bFriendlyInfantry && Unit->IsSuppressReloading(HudNow))
        {
            Text(TEXT("RELOADING"), Point + FVector2D(0, -60), FLinearColor(0.86f, 0.72f, 0.42f, 1.0f), 0.88f, true);
        }
        else if (bFriendlyInfantry && Unit->IsFireAndManeuverActive())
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
            if (bSelectedUnit && Unit->IsPairedBound())
            {
                Text(Unit->BoundRole(BoundTeam, HudNow), Point + FVector2D(0, -78), Cyan, 0.86f, true);
            }
            else if (bSelectedUnit)
            {
                for (ERiverfrontTeam Team : {CoverTeam, BoundTeam})
                {
                    FVector2D& Label = Team == BoundTeam ? BoundPt : CoverPt;
                    if (!Controller.ProjectWorldLocationToScreen(Unit->TeamMarkerPosition(Team), Label)) continue;
                    Label.Y += Team == BoundTeam ? 14 : -14;
                    Text(FString::Printf(TEXT("%s / %s"), Team == ERiverfrontTeam::Alpha ? TEXT("ALPHA") : TEXT("BRAVO"),
                        Unit->BoundRole(Team, HudNow)), Label, Team == BoundTeam ? Cyan : Warm, 0.82f, true);
                }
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
        if (!bEnemy)
        {
            if (const FRiverfrontTaskForce* UnitTF = Controller.FindTaskForceForUnit(*Unit))
            {
                const float TagY = (bSelected || Unit->IsHumvee() || Unit->IsMortar() || Unit->IsAircraft())
                    ? (Unit->IsBounding() ? -72.0f : (bLargeBadge ? -62.0f : -55.0f))
                    : -42.0f;
                const FLinearColor TFCol = bSelected ? FLinearColor(0.32f, 0.98f, 0.86f, 1.0f) : FLinearColor(0.95f, 0.78f, 0.36f, 0.95f);
                Text(FString::Printf(TEXT("[%d] %s"), UnitTF->Slot, *UnitTF->Callsign), Point + FVector2D(0, TagY), TFCol, 0.84f, true);

                // Subtle dashed cohesion tether to Task Force lead unit when selected
                if (bSelected)
                {
                    if (const ARiverfrontUnit* Lead = Controller.GetTaskForceLeadUnit(*UnitTF); Lead && Lead != Unit)
                    {
                        FVector2D LeadPt;
                        if (Controller.ProjectWorldLocationToScreen(Lead->MarkerPosition(), LeadPt))
                        {
                            const FLinearColor LinkCol(0.22f, 0.92f, 0.82f, 0.42f);
                            constexpr int32 DashN = 12;
                            for (int32 d = 0; d < DashN; d += 2)
                            {
                                const FVector2D A = FMath::Lerp(Point, LeadPt, static_cast<double>(d) / DashN);
                                const FVector2D B = FMath::Lerp(Point, LeadPt, static_cast<double>(d + 1) / DashN);
                                DrawLine(A.X, A.Y, B.X, B.Y, LinkCol, 1.35f);
                            }
                        }
                    }
                }
            }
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

        // Draw live world-space Observer-Target (OT) sightline + L/R/ADD/DROP compass ticks for active Redleg & Steel Rain missions
        auto DrawOTAdjustmentCompass = [&](FVector2D ObsPos, FVector2D RefPos, FLinearColor LineCol, const TCHAR* CallTag)
        {
            FVector2D Forward = (RefPos - ObsPos).GetSafeNormal();
            if (Forward.IsNearlyZero()) Forward = FVector2D(1.0, 0.0);
            const FVector2D Right(-Forward.Y, Forward.X);
            const FVector ObsW(ObsPos.X * Metre, ObsPos.Y * Metre, Controller.GetSurfaceZ(ObsPos) * Metre + 120.0);
            const FVector RefW(RefPos.X * Metre, RefPos.Y * Metre, Controller.GetSurfaceZ(RefPos) * Metre + 45.0);
            FVector2D ObsSc, RefSc;
            if (Controller.ProjectWorldLocationToScreen(ObsW, ObsSc) && Controller.ProjectWorldLocationToScreen(RefW, RefSc))
            {
                DrawLine(ObsSc.X, ObsSc.Y, RefSc.X, RefSc.Y, LineCol, 1.4f);
            }
            const double ArmM = 15.0; // 300 increment arm = 3 minor grids = 15 m
            const struct FAxisTick { FVector2D Dir; const TCHAR* Label; } Ticks[4] = {
                {Forward,  TEXT("ADD 100+")},
                {-Forward, TEXT("DROP 100+")},
                {Right,    TEXT("RIGHT 100+")},
                {-Right,   TEXT("LEFT 100+")},
            };
            for (const FAxisTick& T : Ticks)
            {
                const FVector2D Tip2D = RefPos + T.Dir * ArmM;
                const FVector TipW(Tip2D.X * Metre, Tip2D.Y * Metre, Controller.GetSurfaceZ(Tip2D) * Metre + 35.0);
                FVector2D TipSc;
                if (Controller.ProjectWorldLocationToScreen(RefW, RefSc) && Controller.ProjectWorldLocationToScreen(TipW, TipSc))
                {
                    DrawLine(RefSc.X, RefSc.Y, TipSc.X, TipSc.Y, LineCol, 1.6f);
                    Text(T.Label, TipSc, LineCol, 0.78f, true);
                }
            }
            if (Controller.ProjectWorldLocationToScreen(RefW + FVector(0, 0, 260.0), RefSc))
            {
                Text(FString::Printf(TEXT("%s // SAY 'FIRE FOR EFFECT' OR 'LEFT/RIGHT/ADD/DROP 100'"), CallTag),
                    RefSc, FLinearColor(0.32f, 0.98f, 0.90f, 1.0f), 0.86f, true);
            }
        };

        const FRiverfrontMortarMission& MortarM = Controller.GetMortarMission();
        if (MortarM.Phase == EMortarMissionPhase::Spotting || MortarM.Phase == EMortarMissionPhase::AwaitingAdjustment)
        {
            const FLinearColor RLCol = MortarM.IsAwaitingAdjustment()
                ? FLinearColor(0.28f, 0.98f, 0.88f, 0.92f) : FLinearColor(0.98f, 0.78f, 0.36f, 0.72f);
            DrawKillboxRing(MortarM.ReferencePoint, MortarM.DispersionRadius, RLCol, 2.0f, 36);
            DrawOTAdjustmentCompass(Controller.GetMortarObserverPos(), MortarM.ReferencePoint, RLCol, TEXT("REDLEG"));
        }

        // Draw live world-space Off-Map 155mm Artillery ("STEEL RAIN") impact zone & pending barrage shift preview
        const FRiverfrontOffMapArtyMission& Arty = Controller.GetOffMapArtyMission();
        if (Arty.bIsActive())
        {
            const float Pulse = 0.58f + 0.32f * FMath::Sin(static_cast<float>(GetWorld()->GetTimeSeconds() * 6.0));
            const FLinearColor OuterCol(1.0f, 0.34f, 0.16f, Pulse);
            const FLinearColor BlastCol(1.0f, 0.66f, 0.20f, 0.78f);
            DrawKillboxRing(Arty.ActivePoint, RiverfrontOffMapArtyDispersion + RiverfrontOffMapArtyEffectRadius * 0.5, OuterCol, 2.4f, 48);
            DrawKillboxRing(Arty.ActivePoint, RiverfrontOffMapArtyEffectRadius, BlastCol, 1.5f, 32);
            if (Arty.Phase == EOffMapArtyPhase::Spotting || Arty.Phase == EOffMapArtyPhase::AwaitingAdjustment || Arty.Phase == EOffMapArtyPhase::InterBarragePause)
            {
                const FLinearColor OTCol = Arty.IsAwaitingAdjustment()
                    ? FLinearColor(0.32f, 0.98f, 0.90f, 0.92f) : FLinearColor(1.0f, 0.76f, 0.36f, 0.76f);
                DrawOTAdjustmentCompass(Controller.GetOffMapArtyObserverPos(), Arty.ReferencePoint, OTCol, TEXT("STEEL RAIN"));
            }
            FVector2D CenterSc;
            const FVector CenterW(Arty.ActivePoint.X * Metre, Arty.ActivePoint.Y * Metre, Controller.GetSurfaceZ(Arty.ActivePoint) * Metre + 190.0);
            if (Controller.ProjectWorldLocationToScreen(CenterW, CenterSc))
            {
                const FString ArtyTag = FString::Printf(TEXT("STEEL RAIN 155MM // %s"), *Controller.GetOffMapArtyStatus());
                Text(ArtyTag, CenterSc, FLinearColor(1.0f, 0.72f, 0.36f, 1.0f), 0.92f, true);
            }
            if (Arty.bHasPendingCorrection)
            {
                const FLinearColor ShiftCol(0.24f, 0.96f, 0.88f, 0.92f);
                DrawKillboxRing(Arty.PendingCorrectionPoint, RiverfrontOffMapArtyDispersion, ShiftCol, 2.0f, 40);
                DrawKillboxRing(Arty.PendingCorrectionPoint, 3.0, ShiftCol, 1.5f, 16);
                FVector2D ShiftSc;
                const FVector ShiftW(Arty.PendingCorrectionPoint.X * Metre, Arty.PendingCorrectionPoint.Y * Metre,
                    Controller.GetSurfaceZ(Arty.PendingCorrectionPoint) * Metre + 180.0);
                if (Controller.ProjectWorldLocationToScreen(ShiftW, ShiftSc))
                {
                    if (Controller.ProjectWorldLocationToScreen(CenterW, CenterSc))
                    {
                        DrawLine(CenterSc.X, CenterSc.Y, ShiftSc.X, ShiftSc.Y, ShiftCol, 1.8f);
                    }
                    const FString ShiftGrid = Controller.GetEnvironment()
                        ? RiverfrontGrid::WorldToGrid4(Arty.PendingCorrectionPoint, Controller.GetEnvironment()->GetPlayableBounds())
                        : FString();
                    Text(FString::Printf(TEXT("NEXT BARRAGE SHIFT -> AB %s"), *ShiftGrid), ShiftSc, ShiftCol, 0.90f, true);
                }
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
    FVector2D CursorPos(-9999.0, -9999.0);
    const bool bHasCursor = Controller.GetMousePosition(CursorPos.X, CursorPos.Y);
    auto IsHover = [&](const FBox2D& Box) { return bHasCursor && Box.IsInsideOrOn(CursorPos); };

    if (MultiCount > 1)
    {
        const FRiverfrontTaskForce* ActiveTF = Controller.FindActiveTaskForceForSelection();
        const ARiverfrontUnit* SelInf = Controller.FindSelectedInfantry();
        const ARiverfrontUnit* SelMortar = Controller.FindSelectedMortar();
        const float CardH = (ActiveTF || SelInf || SelMortar) ? (180.0f * Sf) : (114.0f * Sf);
        const float CardY = Height - CardH - 17.0f * Sf;
        const float CardW = 434.0f * Sf;
        DrawMilitaryPanel(17.0f * Sf, CardY, CardW, CardH, ActiveTF ? FLinearColor(0.26f, 0.98f, 0.86f, 1.0f) : Cyan, Sf);

        if (ActiveTF)
        {
            Text(FString::Printf(TEXT("TASK FORCE %s  [%d]"), *ActiveTF->Callsign, ActiveTF->Slot),
                {28.0 * S, CardY + 8.0 * S}, FLinearColor(0.36f, 1.0f, 0.88f, 1.0f), 1.20f * Sf);
            const FString MissionTag = ActiveTF->MissionSummary.IsEmpty()
                ? TEXT("TASK FORCE COMMANDER ACTIVE")
                : FString::Printf(TEXT("MISSION: %s"), *ActiveTF->MissionSummary.Left(38));
            Text(MissionTag, {28.0 * S, CardY + 29.0 * S}, Warm, 0.82f * Sf);
        }
        else
        {
            bool bHasHQInSel = false;
            for (const ARiverfrontUnit* U : SelectedList)
            {
                if (U && U->IsTaskForceCommander()) { bHasHQInSel = true; break; }
            }
            Text(FString::Printf(TEXT("%d UNITS SELECTED"), MultiCount), {28.0 * S, CardY + 8.0 * S}, Pale, 1.20f * Sf);
            Text(bHasHQInSel
                ? TEXT("HQ READY — Press Ctrl+1..9 to form named AI Task Force")
                : TEXT("Select a Task Force Commander (HQ) unit + Ctrl+1..9 to form Task Force"),
                {28.0 * S, CardY + 29.0 * S}, bHasHQInSel ? Cyan : Warm, 0.82f * Sf);
        }

        FString RosterLine;
        for (int32 i = 0; i < FMath::Min(MultiCount, 5); ++i)
        {
            if (SelectedList[i])
            {
                if (!RosterLine.IsEmpty()) RosterLine += TEXT(" · ");
                const TCHAR* RoleTag = SelectedList[i]->IsTaskForceCommander() ? TEXT("[HQ]")
                    : (SelectedList[i]->IsMortar() ? TEXT("[SUP]")
                    : (SelectedList[i]->IsSniperTeam() ? TEXT("[REC]")
                    : (SelectedList[i]->IsVehicle() ? TEXT("[ESC]") : TEXT("[FRT]"))));
                RosterLine += FString::Printf(TEXT("%s %s"), *SelectedList[i]->GetCallsign(), RoleTag);
            }
        }
        if (MultiCount > 5) RosterLine += FString::Printf(TEXT(" +%d"), MultiCount - 5);
        Text(RosterLine, {28.0 * S, CardY + 47.0 * S}, Cyan, 0.84f * Sf);

        // Row 1: Combined Infantry Capabilities Bar with bespoke military icons
        if (SelInf)
        {
            const FName PostIcon = SelInf->GetAttackPosture() == ERiverfrontAttackPosture::Defensive ? FName(TEXT("T_Cmd_Def"))
                : (SelInf->GetAttackPosture() == ERiverfrontAttackPosture::Aggressive ? FName(TEXT("T_Cmd_Agg"))
                : (SelInf->GetAttackPosture() == ERiverfrontAttackPosture::Stealth ? FName(TEXT("T_Cmd_Stealth")) : FName(TEXT("T_Cmd_Tac"))));
            const FString PostLbl = SelInf->GetAttackPosture() == ERiverfrontAttackPosture::Defensive ? TEXT("Def")
                : (SelInf->GetAttackPosture() == ERiverfrontAttackPosture::Aggressive ? TEXT("Agg")
                : (SelInf->GetAttackPosture() == ERiverfrontAttackPosture::Stealth ? TEXT("Stl") : TEXT("Tac")));
            const FName InfIcons[6] = {
                FName(TEXT("T_Cmd_Bound")), FName(TEXT("T_Cmd_Frag")), FName(TEXT("T_Cmd_Smoke")),
                FName(TEXT("T_Cmd_Suppress")), FName(TEXT("T_Cmd_AT4")), PostIcon
            };
            const FString InfLbls[6] = {
                TEXT("Bnd"),
                FString::Printf(TEXT("Fr%d"), SelInf->GetHandGrenadeCount()),
                FString::Printf(TEXT("Sm%d"), SelInf->GetSmokeGrenadeCount()),
                TEXT("Sup"),
                FString::Printf(TEXT("AT%d"), SelInf->GetAT4Count()),
                PostLbl
            };
            const bool InfAct[6] = {
                Controller.IsBoundOrderMode(), Controller.IsFragOrderMode(), Controller.IsSmokeOrderMode(),
                Controller.IsSuppressOrderMode(), Controller.IsAT4OrderMode(), false
            };
            const bool InfEn[6] = {
                true, SelInf->GetHandGrenadeCount() > 0, SelInf->GetSmokeGrenadeCount() > 0,
                true, SelInf->GetAT4Count() > 0, true
            };
            const FLinearColor InfTint[6] = {Cyan, Warm, Cyan, Warm, Warm, Cyan};
            for (int32 idx = 0; idx < 6; ++idx)
            {
                const FBox2D B = TaskForceInfantryActionBounds(Width, Height, idx);
                DrawMilitaryButton(B, InfIcons[idx], InfLbls[idx], TEXT(""), InfAct[idx], InfEn[idx], IsHover(B), InfTint[idx], Sf);
            }
        }

        // Row 3: Combined Mortar Capabilities Bar with bespoke military icons
        if (SelMortar)
        {
            const EMortarDeployState DState = SelMortar->GetMortarDeployState();
            const bool bDep = (DState == EMortarDeployState::Deployed);
            const bool bTrans = (DState == EMortarDeployState::Deploying || DState == EMortarDeployState::Undeploying);
            FString DepLbl = TEXT("Undeploy");
            if (DState == EMortarDeployState::Packed) DepLbl = TEXT("Deploy");
            else if (DState == EMortarDeployState::Deploying) DepLbl = FString::Printf(TEXT("Dep %.0fs"), SelMortar->GetMortarTransitionRemainingSec());
            else if (DState == EMortarDeployState::Undeploying) DepLbl = FString::Printf(TEXT("Pack %.0fs"), SelMortar->GetMortarTransitionRemainingSec());
            const FName MIcons[3] = {FName(TEXT("T_Cmd_MortarArea")), FName(TEXT("T_Cmd_MortarTarget")), FName(TEXT("T_Cmd_MortarDeploy"))};
            const FString MLbls[3] = {
                FString::Printf(TEXT("Area (%d)"), Controller.GetMortarAmmo()),
                TEXT("Targeted"),
                DepLbl
            };
            const FString MKeys[3] = {TEXT(""), TEXT(""), TEXT("U")};
            const bool MAct[3] = {Controller.IsMortarAreaOrderMode(), Controller.IsMortarTargetedOrderMode(), !bDep};
            const bool MEn[3] = {bDep && Controller.GetMortarAmmo() > 0, bDep && Controller.GetMortarAmmo() > 0, true};
            const FLinearColor MTint[3] = {Cyan, Cyan, Warm};
            for (int32 m = 0; m < 3; ++m)
            {
                const FBox2D B = TaskForceMortarActionBounds(Width, Height, m);
                const float Prog = (m == 2 && bTrans) ? static_cast<float>(SelMortar->GetMortarDeployProgress()) : -1.0f;
                DrawMilitaryButton(B, MIcons[m], MLbls[m], MKeys[m], MAct[m], MEn[m], IsHover(B), MTint[m], Sf, Prog);
            }
        }

        const FString HintLine = ActiveTF
            ? FString::Printf(TEXT("Voice: \"%s, move/attack/sitrep\"  |  RMB AI plan  |  X stop"), *ActiveTF->Callsign)
            : TEXT("RMB move / attack  |  Alt+RMB bound  |  X stop  |  Shift+click edit");
        Text(HintLine, {28.0 * S, Height - 42.0 * S}, Muted, 0.80f * Sf);
    }
    else
    {
    const float SingleCardW = (bSquadSelected || bMortarSelected) ? (434.0f * Sf) : (312.0f * Sf);
    DrawMilitaryPanel(17.0f * Sf, Height - 91.0f * Sf - ScaledOff, SingleCardW, 73.0f * Sf + ScaledOff, Cyan, Sf);
    const FString SelectionLabel = bSquadSelected
        ? SelectedUnit->GetCallsign() + (SelectedUnit->IsTaskForceCommander()
            ? TEXT("  /  TF COMMAND (HQ + JTAC)")
            : (SelectedUnit->IsSniperTeam()
                ? (SelectedUnit->GetSide() == ERiverfrontSide::Allied ? TEXT("  /  US SNIPER TEAM") : TEXT("  /  TALIBAN SNIPER"))
                : (SelectedUnit->GetSide() == ERiverfrontSide::Allied ? TEXT("  /  US INFANTRY") : TEXT("  /  OPFOR SQUAD"))))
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
        const EMortarDeployState DeployState = SelectedUnit->GetMortarDeployState();
        const bool bDeployed = (DeployState == EMortarDeployState::Deployed);
        const bool bTransitioning = (DeployState == EMortarDeployState::Deploying || DeployState == EMortarDeployState::Undeploying);
        Text(FString::Printf(TEXT("M224 LIGHT MORTAR   /   HP %d / %d"), Combat.Health, Combat.MaxHealth),
            {29.0 * S, Height - 156.0 * S}, Muted, 1.01f * Sf);
        Text(FString::Printf(TEXT("ROUNDS %d   /   %s"), Controller.GetMortarAmmo(), *Controller.GetMortarDetail()),
            {29.0 * S, Height - 134.0 * S}, Pale, 0.88f * Sf);

        FString DeployLabel = TEXT("Undeploy");
        if (DeployState == EMortarDeployState::Packed) DeployLabel = TEXT("Deploy");
        else if (DeployState == EMortarDeployState::Deploying) DeployLabel = FString::Printf(TEXT("Deploy %.0fs"), SelectedUnit->GetMortarTransitionRemainingSec());
        else if (DeployState == EMortarDeployState::Undeploying) DeployLabel = FString::Printf(TEXT("Pack %.0fs"), SelectedUnit->GetMortarTransitionRemainingSec());

        const FName MortarIcons[3] = {FName(TEXT("T_Cmd_MortarArea")), FName(TEXT("T_Cmd_MortarTarget")), FName(TEXT("T_Cmd_MortarDeploy"))};
        const FString Actions[3] = {TEXT("Area Fire"), TEXT("Targeted"), DeployLabel};
        const FString Hotkeys[3] = {TEXT("C"), TEXT("T"), TEXT("U")};
        const bool ActiveFlags[3] = {
            Controller.IsMortarAreaOrderMode(),
            Controller.IsMortarTargetedOrderMode(),
            bTransitioning || DeployState == EMortarDeployState::Packed
        };
        const bool EnabledFlags[3] = {bDeployed && Controller.GetMortarAmmo() > 0, bDeployed && Controller.GetMortarAmmo() > 0, true};
        const FLinearColor Tints[3] = {Cyan, Cyan, Warm};
        for (int32 Index = 0; Index < 3; ++Index)
        {
            const FBox2D Bounds = MortarActionBounds(Width, Height, Index);
            const float Prog = (Index == 2 && bTransitioning) ? static_cast<float>(SelectedUnit->GetMortarDeployProgress()) : -1.0f;
            DrawMilitaryButton(Bounds, MortarIcons[Index], Actions[Index], Hotkeys[Index],
                ActiveFlags[Index], EnabledFlags[Index], IsHover(Bounds), Tints[Index], Sf, Prog);
        }
        if (bTransitioning)
        {
            const float BarX = 29.0f * Sf;
            const float BarY = Height - 77.0f * Sf;
            const float BarW = 384.0f * Sf;
            const float BarH = 5.0f * Sf;
            const float FillFrac = static_cast<float>(SelectedUnit->GetMortarDeployProgress());
            DrawRect(FLinearColor(0.06f, 0.09f, 0.10f, 0.95f), BarX, BarY, BarW, BarH);
            DrawRect(DeployState == EMortarDeployState::Deploying ? Cyan : Warm, BarX, BarY, BarW * FillFrac, BarH);
        }
        Text(bDeployed
            ? TEXT("RMB enemy: Unit Barrage  /  [C] Area  /  [T] Targeted  /  [U] Undeploy")
            : TEXT("Packed: RMB ground to move  /  [U] Deploy (20s) to fire"),
            {29.0 * S, Height - 68.0 * S}, Muted, 0.84f * Sf);
        Text(Controller.GetMortarStatus(), {29.0 * S, Height - 41.0 * S}, Warm, 1.02f * Sf);
        FVector AimPoint;
        double AimRadiusM = RiverfrontMortarTargetedDispersion;
        if (Controller.GetMortarAimPoint(AimPoint, &AimRadiusM))
        {
            constexpr int32 Segments = 28;
            FVector2D Prior = FVector2D::ZeroVector;
            bool bPrior = false;
            const double Radius = AimRadiusM * Metre;
            for (int32 Index = 0; Index <= Segments; ++Index)
            {
                const double Angle = 2.0 * UE_PI * Index / Segments;
                FVector2D Screen;
                const bool bVisible = Controller.ProjectWorldLocationToScreen(
                    AimPoint + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0), Screen);
                if (bVisible && bPrior)
                {
                    DrawLine(Prior.X, Prior.Y, Screen.X, Screen.Y, Warm, 1.8f);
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
            if (SelectedUnit->IsSniperTeam())
            {
                const double HudNow = GetWorld()->GetTimeSeconds();
                const bool bShooterOk = SelectedUnit->HasLivingSniperShooter();
                const bool bSpotterOk = SelectedUnit->HasLivingSpotter();
                const bool bRecovered = SelectedUnit->HasSpotterPickedUpSniperRifle();
                const bool bRecovering = SelectedUnit->IsSpotterRecoveringSniperRifle(HudNow);
                const bool bCloseSup = SelectedUnit->IsSpotterCloseSupporting();
                const TCHAR* RifleTag = SelectedUnit->GetSide() == ERiverfrontSide::Opfor ? TEXT("SVD") : TEXT("M40");
                const TCHAR* CarbineTag = SelectedUnit->GetSide() == ERiverfrontSide::Opfor ? TEXT("AK") : TEXT("M4");
                FString TeamStatus;
                if (bRecovered)
                {
                    TeamStatus = FString::Printf(TEXT("SNIPER DOWN   |   SPOTTER ON %s"), RifleTag);
                }
                else if (bRecovering)
                {
                    TeamStatus = TEXT("SNIPER DOWN   |   RECOVERING RIFLE");
                }
                else if (bCloseSup)
                {
                    TeamStatus = FString::Printf(TEXT("SNIPER %s   |   SPOTTER [%s SUPPORT]"),
                        bShooterOk ? TEXT("OK") : TEXT("DOWN"), CarbineTag);
                }
                else
                {
                    TeamStatus = FString::Printf(TEXT("SNIPER %s   |   SPOTTER %s%s"),
                        bShooterOk ? TEXT("OK") : TEXT("DOWN"),
                        bSpotterOk ? TEXT("OK") : TEXT("DOWN"),
                        bSpotterOk ? TEXT("  [OPTICS +]") : TEXT(""));
                }
                Text(TeamStatus, {29.0 * S, Height - (bInspecting ? 102.0 : 84.0) * S},
                    (bShooterOk && bSpotterOk) ? Cyan : Warm, 0.96f * Sf);
            }
            else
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
            DrawMilitaryButton(BoundBtn, FName(TEXT("T_Cmd_Bound")), TEXT("Bound"), TEXT("B"),
                bActive, true, IsHover(BoundBtn), Cyan, Sf);

            const double HudNowCard = GetWorld()->GetTimeSeconds();
            const int32 FragLeft = SelectedUnit->GetHandGrenadeCount();
            const double FragCd = SelectedUnit->GetHandGrenadeCooldownRemaining(HudNowCard);
            const FBox2D FragBtn = FragButtonBounds(Width, Height);
            const bool bFragActive = Controller.IsFragOrderMode() || SelectedUnit->IsPreparingFragGrenade() || SelectedUnit->HasPendingFragGrenadeOrder();
            const bool bFragReady = FragLeft > 0 && FragCd <= 0.0;
            const FString FragLabel = FragCd > 0.0
                ? FString::Printf(TEXT("Frag %.0fs"), FMath::CeilToDouble(FragCd))
                : FString::Printf(TEXT("Frag (%d)"), FragLeft);
            DrawMilitaryButton(FragBtn, FName(TEXT("T_Cmd_Frag")), FragLabel, TEXT("G"),
                bFragActive, bFragReady || bFragActive, IsHover(FragBtn), Warm, Sf);

            const int32 SmokeLeft = SelectedUnit->GetSmokeGrenadeCount();
            const double SmokeCd = SelectedUnit->GetSmokeGrenadeCooldownRemaining(HudNowCard);
            const FBox2D SmokeBtn = SmokeButtonBounds(Width, Height);
            const bool bSmokeActive = Controller.IsSmokeOrderMode() || SelectedUnit->IsPreparingSmokeGrenade() || SelectedUnit->HasPendingSmokeGrenadeOrder();
            const bool bSmokeReady = SmokeLeft > 0 && SmokeCd <= 0.0;
            const FString SmokeLabel = SmokeCd > 0.0
                ? FString::Printf(TEXT("Smk %.0fs"), FMath::CeilToDouble(SmokeCd))
                : FString::Printf(TEXT("Smoke (%d)"), SmokeLeft);
            DrawMilitaryButton(SmokeBtn, FName(TEXT("T_Cmd_Smoke")), SmokeLabel, TEXT("V"),
                bSmokeActive, bSmokeReady || bSmokeActive, IsHover(SmokeBtn), FLinearColor(0.56f, 0.88f, 0.96f, 1.0f), Sf);

            const bool bSupActive = Controller.IsSuppressOrderMode() || SelectedUnit->IsSuppressingFire(HudNowCard);
            const bool bSupReload = SelectedUnit->IsSuppressReloading(HudNowCard);
            const double SupCd = SelectedUnit->GetSuppressCooldownRemaining(HudNowCard);
            const bool bSupReady = SelectedUnit->CanSuppressiveFireNow(HudNowCard);
            const FBox2D SupBtn = SuppressButtonBounds(Width, Height);
            const FString SupLabel = SelectedUnit->IsSuppressingFire(HudNowCard)
                ? TEXT("FIRING!")
                : (bSupReload ? TEXT("RELOAD")
                : (SupCd > 0.0 ? FString::Printf(TEXT("Sup %.0fs"), FMath::CeilToDouble(SupCd)) : TEXT("Suppress")));
            DrawMilitaryButton(SupBtn, FName(TEXT("T_Cmd_Suppress")), SupLabel, TEXT("C"),
                bSupActive, bSupReady || bSupActive, IsHover(SupBtn), FLinearColor(1.0f, 0.74f, 0.22f, 1.0f), Sf);

            if (SelectedUnit->GetSide() == ERiverfrontSide::Allied)
            {
                const int32 AT4Left = SelectedUnit->GetAT4Count();
                const bool bAT4Active = Controller.IsAT4OrderMode() || SelectedUnit->IsPreparingAT4() || SelectedUnit->HasPendingAT4Order();
                const bool bAT4Ready = SelectedUnit->CanFireAT4Now(HudNowCard);
                const FBox2D AT4Btn = AT4ButtonBounds(Width, Height);
                const FString AT4Label = SelectedUnit->IsPreparingAT4()
                    ? TEXT("AIMING!")
                    : (AT4Left > 0 ? FString::Printf(TEXT("AT4 (%d)"), AT4Left) : TEXT("SPENT"));
                DrawMilitaryButton(AT4Btn, FName(TEXT("T_Cmd_AT4")), AT4Label, TEXT("T"),
                    bAT4Active, bAT4Ready || bAT4Active, IsHover(AT4Btn), FLinearColor(0.96f, 0.78f, 0.22f, 1.0f), Sf);
            }

            const bool bDigging = SelectedUnit->IsDiggingFoxhole();
            const double DigRem = SelectedUnit->GetFoxholeDigRemaining(HudNowCard);
            const FBox2D FoxBtn = FoxholeButtonBounds(Width, Height);
            const FString FoxLabel = bDigging
                ? FString::Printf(TEXT("Dig %.0fs"), FMath::CeilToDouble(DigRem))
                : TEXT("Foxhole");
            const float FoxProg = bDigging ? FMath::Clamp(static_cast<float>(1.0 - DigRem / 4.5), 0.0f, 1.0f) : -1.0f;
            DrawMilitaryButton(FoxBtn, FName(TEXT("T_Cmd_Foxhole")), FoxLabel, TEXT("K"),
                bDigging, true, IsHover(FoxBtn), Warm, Sf, FoxProg);

            if (SelectedUnit->HasWoundedSoldiers() || SelectedUnit->IsRenderingAid())
            {
                const FBox2D AidBtn = AidButtonBounds(Width, Height);
                const bool bAidActive = SelectedUnit->IsRenderingAid();
                const float AidProg = bAidActive ? static_cast<float>(SelectedUnit->GetAidProgress()) : -1.0f;
                DrawMilitaryButton(AidBtn, FName(TEXT("T_Cmd_Aid")), bAidActive ? TEXT("Aiding...") : TEXT("Buddy Aid"), TEXT("H"),
                    true, true, IsHover(AidBtn), bAidActive ? Cyan : Warm, Sf, AidProg);
            }

            if (SelectedUnit->GetSide() == ERiverfrontSide::Allied)
            {
                const FBox2D PSec = PostureSectionBounds(Width, Height, PanelOffset);
                const FBox2D ASec = ActionSectionBounds(Width, Height, PanelOffset);

                // --- Military POSTURE Deck (Defensive / Tactical / Stealth / Aggressive) ---
                DrawMilitaryPanel(static_cast<float>(PSec.Min.X), static_cast<float>(PSec.Min.Y),
                    static_cast<float>(PSec.GetSize().X), static_cast<float>(PSec.GetSize().Y), Cyan, Sf);
                Text(FString::Printf(TEXT("%s  Shift+Y %s"), SelectedUnit->IsAmbushing(HudNowCard) ? TEXT("AMBUSH") : TEXT("POSTURE"), SelectedUnit->DisciplineLabel()),
                    {PSec.Min.X + 8.0 * S, PSec.Min.Y + 3.5 * S}, Cyan, 0.74f * Sf, false);
                Text(TEXT("[Y]"), {PSec.Max.X - 24.0 * S, PSec.Min.Y + 3.5 * S}, Muted, 0.72f * Sf, false);

                const ERiverfrontAttackPosture ActivePosture = SelectedUnit->GetAttackPosture();
                static const TCHAR* PLabels[] = {TEXT("Def"), TEXT("Tac"), TEXT("Stl"), TEXT("Agg")};
                static const TCHAR* PIcons[] = {TEXT("T_Cmd_Def"), TEXT("T_Cmd_Tac"), TEXT("T_Cmd_Stealth"), TEXT("T_Cmd_Agg")};
                static const FLinearColor PAccents[] = {FLinearColor(0.42f, 0.72f, 0.97f), Cyan, FLinearColor(0.40f, 0.90f, 0.45f), Warm};
                for (int32 p = 0; p < 4; ++p)
                {
                    const FBox2D PBtn = PostureButtonBounds(Width, Height, PanelOffset, p);
                    const bool bOn = (ActivePosture == static_cast<ERiverfrontAttackPosture>(p));
                    DrawMilitaryButton(PBtn, FName(PIcons[p]), PLabels[p], TEXT(""), bOn, true, IsHover(PBtn), PAccents[p], Sf);
                }

                // --- Military ACTION Deck (Fire & Maneuver) ---
                DrawMilitaryPanel(static_cast<float>(ASec.Min.X), static_cast<float>(ASec.Min.Y),
                    static_cast<float>(ASec.GetSize().X), static_cast<float>(ASec.GetSize().Y), FLinearColor(0.95f, 0.56f, 0.24f, 1.0f), Sf);
                Text(TEXT("TACTICAL ACTION"), {ASec.Min.X + 8.0 * S, ASec.Min.Y + 3.5 * S}, Warm, 0.74f * Sf, false);
                Text(TEXT("[M]"), {ASec.Max.X - 24.0 * S, ASec.Min.Y + 3.5 * S}, Muted, 0.72f * Sf, false);

                const FBox2D FMBtn = FireAndManeuverButtonBounds(Width, Height, PanelOffset);
                const ERiverfrontFlankPhase FPhase = SelectedUnit->GetFlankPhase();
                const bool bActionActive = SelectedUnit->IsFireAndManeuverActive();
                const bool bBurst = SelectedUnit->IsFlankBurstActive(HudNowCard);
                const FString FMLabel = !bActionActive
                    ? TEXT("Fire & Maneuver")
                    : (bBurst
                        ? FString::Printf(TEXT("FLANK BURST! %.0fs"), FMath::CeilToDouble(SelectedUnit->GetFlankBurstRemaining(HudNowCard)))
                        : ((FPhase == ERiverfrontFlankPhase::Crossing) ? TEXT("FLANKING (Cancel)") : TEXT("SMOKE... (Cancel)")));
                const FLinearColor FMAccent = bBurst
                    ? FLinearColor(1.0f, 0.82f, 0.22f, 1.0f)
                    : FLinearColor(1.0f, 0.54f, 0.22f, 1.0f);
                DrawMilitaryButton(FMBtn, FName(TEXT("T_Cmd_FireManeuver")), FMLabel, TEXT("M"),
                    bActionActive, true, IsHover(FMBtn), FMAccent, Sf);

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
                    else if (PostureButtonBounds(Width, Height, PanelOffset, 2).IsInsideOrOn(HoverMouse))
                    {
                        TipTitle = TEXT("STEALTH");
                        TipLine1 = TEXT("Move slowly and hold fire. Stay concealed for six");
                        TipLine2 = TEXT("seconds to prepare an ambush. Shift+Y sets range.");
                        TipAccent = PAccents[2];
                    }
                    else if (PostureButtonBounds(Width, Height, PanelOffset, 3).IsInsideOrOn(HoverMouse))
                    {
                        TipTitle = TEXT("AGGRESSIVE");
                        TipLine1 = TEXT("Advance faster with weapons free. Increased");
                        TipLine2 = TEXT("exposure makes the squad easier to spot.");
                        TipAccent = PAccents[3];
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
                        const double TipY = PSec.Min.Y - 58.0 * S;
                        DrawMilitaryPanel(17.0f * Sf, static_cast<float>(TipY), 434.0f * Sf, 52.0f * Sf, TipAccent, Sf);
                        Text(TipTitle, {26.0 * S, TipY + 6.0 * S}, TipAccent, 0.80f * Sf, false);
                        Text(TipLine1, {26.0 * S, TipY + 21.0 * S}, Pale, 0.78f * Sf, false);
                        Text(TipLine2, {26.0 * S, TipY + 34.5 * S}, Muted, 0.78f * Sf, false);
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
        if (bSquadSelected && Controller.IsInputKeyDown(EKeys::LeftControl) && Controller.GetEnvironment())
        {
            FVector2D Mouse, Destination;
            if (Controller.GetMousePosition(Mouse.X, Mouse.Y) && Controller.GetGroundPointAtCursor(Destination))
            {
                const auto& Terrain = *Controller.GetEnvironment();
                ERiverfrontConcealmentType Type;
                float Detect = 1, Aim = 1;
                const bool bInConcealment = Terrain.EvaluateConcealment(Destination, Type, Detect, Aim);
                int32 Exposed = 0, Covered = 0;
                for (const auto& Report : Controller.GetEnemyIntel())
                {
                    const auto& Contact = Report.Value;
                    if (!Contact.IsFresh(GetWorld()->GetTimeSeconds())) continue;
                    const FVector2D Threat = Contact.LastKnownPos;
                    if (Terrain.IsInDirectionalCover(Destination, Threat)) ++Covered;
                    else if (Terrain.HasClearShot(Threat, Destination) && !Terrain.IsLineBlockedBySmoke(Threat, Destination)) ++Exposed;
                }
                Text(FString::Printf(TEXT("%s / %d open sightlines / %d covered"),
                    bInConcealment ? ARiverfrontEnvironment::ConcealmentTypeLabel(Type) : TEXT("Open"), Exposed, Covered),
                    Mouse + FVector2D(0, -44), Exposed ? Warm : Cyan, 0.88f, true);
                for (int i = 0; i < 24; ++i)
                {
                    const FVector2D Dir = FVector2D(1, 0).GetRotated(i * 15.0);
                    FVector2D End = Destination;
                    for (double D = 7; D <= 350; D += 7)
                    {
                        const FVector2D P = Destination + Dir * D;
                        if (!Terrain.GetPlayableBounds().IsInside(P) || !Terrain.HasClearShot(Destination, P)
                            || Terrain.IsLineBlockedBySmoke(Destination, P)
                            || D > 350 * Terrain.VegetationTransmission(Destination, P, 1.65, 1.65, false)) break;
                        End = P;
                    }
                    FVector2D Screen;
                    if (Controller.ProjectWorldLocationToScreen(FVector(End, Terrain.SurfaceZ(End) + 0.1) * Metre, Screen))
                        DrawLine(Mouse.X, Mouse.Y, Screen.X, Screen.Y, FLinearColor(0.2f, 0.9f, 0.8f, 0.18f), 1.0f);
                }
            }
        }
        auto DrawAreaCursorIcon = [&](FVector2D Pos, FLinearColor Col, bool bWide, bool bInvalid)
        {
            constexpr int32 Segs = 16;
            const double OuterR = 16.0;
            const double InnerR = 6.5;
            const FLinearColor Halo(0.02f, 0.03f, 0.04f, 0.85f);
            for (int32 i = 0; i < Segs; ++i)
            {
                if (bWide && (i % 2 == 1)) continue;
                const double A0 = 2.0 * UE_PI * i / Segs;
                const double A1 = 2.0 * UE_PI * (i + 1) / Segs;
                const FVector2D P0 = Pos + FVector2D(FMath::Cos(A0), FMath::Sin(A0)) * OuterR;
                const FVector2D P1 = Pos + FVector2D(FMath::Cos(A1), FMath::Sin(A1)) * OuterR;
                DrawLine(P0.X, P0.Y, P1.X, P1.Y, Halo, 3.6f);
                DrawLine(P0.X, P0.Y, P1.X, P1.Y, Col, 1.9f);
            }
            const FVector2D Dirs[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const FVector2D& D : Dirs)
            {
                const FVector2D A = Pos + D * (InnerR + 2.0);
                const FVector2D B = Pos + D * (OuterR + 6.0);
                DrawLine(A.X, A.Y, B.X, B.Y, Halo, 3.4f);
                DrawLine(A.X, A.Y, B.X, B.Y, Col, 1.8f);
            }
            if (bInvalid)
            {
                DrawLine(Pos.X - 8.0, Pos.Y - 8.0, Pos.X + 8.0, Pos.Y + 8.0, Col, 2.2f);
                DrawLine(Pos.X + 8.0, Pos.Y - 8.0, Pos.X - 8.0, Pos.Y + 8.0, Col, 2.2f);
            }
            else if (bWide)
            {
                const FVector2D Pips[3] = {Pos + FVector2D(-5.0, -3.5), Pos + FVector2D(5.5, -2.0), Pos + FVector2D(-0.5, 5.5)};
                for (const FVector2D& Pip : Pips)
                {
                    DrawRect(Halo, Pip.X - 2.5f, Pip.Y - 2.5f, 5.0f, 5.0f);
                    DrawRect(Col, Pip.X - 1.5f, Pip.Y - 1.5f, 3.0f, 3.0f);
                }
            }
            else
            {
                DrawLine(Pos.X, Pos.Y - 5.0, Pos.X + 5.0, Pos.Y, Col, 1.8f);
                DrawLine(Pos.X + 5.0, Pos.Y, Pos.X, Pos.Y + 5.0, Col, 1.8f);
                DrawLine(Pos.X, Pos.Y + 5.0, Pos.X - 5.0, Pos.Y, Col, 1.8f);
                DrawLine(Pos.X - 5.0, Pos.Y, Pos.X, Pos.Y - 5.0, Col, 1.8f);
            }
        };
        if ((Controller.IsMortarAreaOrderMode() || Controller.IsMortarTargetedOrderMode()) && SelectedUnit && SelectedUnit->IsMortar())
        {
            auto DrawMortarRing = [&](FVector2D Center2D, double RadiusM, FLinearColor Color, float Thickness, int32 Segments)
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

            const bool bWideArea = Controller.IsMortarAreaOrderMode();
            const double DispR = bWideArea ? RiverfrontMortarAreaDispersion : RiverfrontMortarTargetedDispersion;
            const int32 SalvoCount = bWideArea ? RiverfrontMortarAreaRounds : RiverfrontMortarTargetedRounds;
            const FVector2D MortarPos = SelectedUnit->GetGroundPosition();
            FVector2D Mouse, Ground;
            if (Controller.GetMousePosition(Mouse.X, Mouse.Y))
            {
                if (Controller.GetGroundPointAtCursor(Ground))
                {
                    const double DistM = FVector2D::Distance(MortarPos, Ground) * RiverfrontTacticalMetresPerUnit;
                    const bool bTooClose = DistM < RiverfrontMortarMinRange;
                    const bool bOutOfRange = DistM > RiverfrontMortarMaxRange;
                    const bool bDangerClose = !bTooClose && !bOutOfRange && Controller.HasFriendlyInMortarZone(Ground, DispR + 2.0);
                    const FLinearColor ZoneCol = (bTooClose || bOutOfRange)
                        ? FLinearColor(1.0f, 0.28f, 0.22f, 0.92f)
                        : (bDangerClose
                            ? FLinearColor(1.0f, 0.48f, 0.16f, 0.94f)
                            : (bWideArea ? FLinearColor(1.0f, 0.78f, 0.26f, 0.94f) : FLinearColor(0.24f, 0.94f, 0.90f, 0.94f)));
                    DrawMortarRing(Ground, DispR, ZoneCol, 2.1f, 32);
                    DrawMortarRing(Ground, RiverfrontMortarEffectRadius, FLinearColor(ZoneCol.R, ZoneCol.G, ZoneCol.B, 0.52f), 1.3f, 20);
                    DrawAreaCursorIcon(Mouse, ZoneCol, bWideArea, bTooClose || bOutOfRange);
                    const FString Tag = bTooClose
                        ? FString::Printf(TEXT("TOO CLOSE (%.0fm < %.0fm MIN)"), DistM, RiverfrontMortarMinRange)
                        : (bOutOfRange
                            ? FString::Printf(TEXT("OUT OF RANGE (%.0fm / %.0fm)"), DistM, RiverfrontMortarMaxRange)
                            : (bDangerClose
                                ? FString::Printf(TEXT("DANGER CLOSE! %s (%.0fm, %d rds)"), bWideArea ? TEXT("AREA") : TEXT("TARGETED"), DistM, SalvoCount)
                                : FString::Printf(TEXT("%s (%.0fm / %.0fm, %.0fm spread, %d rds)"),
                                    bWideArea ? TEXT("MORTAR AREA FIRE") : TEXT("MORTAR TARGETED"), DistM, RiverfrontMortarMaxRange, DispR, SalvoCount)));
                    Text(Tag, Mouse + FVector2D(0.0, -32.0), ZoneCol, 0.92f, true);
                }
                else
                {
                    DrawAreaCursorIcon(Mouse, bWideArea ? Warm : Cyan, bWideArea, false);
                }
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
            if (Controller.GetMousePosition(Mouse.X, Mouse.Y))
            {
                if (Controller.GetGroundPointAtCursor(Ground))
                {
                    const double Dist = FVector2D::Distance(SquadPos, Ground);
                    const bool bOutOfRange = Dist > RiverfrontSuppressMaxRange;
                    const FLinearColor ZoneCol = bOutOfRange
                        ? FLinearColor(1.0f, 0.32f, 0.24f, 0.85f)
                        : FLinearColor(1.0f, 0.76f, 0.24f, 0.90f);
                    DrawSupRing(Ground, RiverfrontSuppressRadius, ZoneCol, 2.0f, 28);
                    DrawSupRing(Ground, 1.2, FLinearColor(ZoneCol.R, ZoneCol.G, ZoneCol.B, 0.55f), 1.3f, 16);
                    DrawAreaCursorIcon(Mouse, ZoneCol, true, bOutOfRange);
                    const FString Tag = bOutOfRange
                        ? FString::Printf(TEXT("OUT OF RANGE (%.0fm / %.0fm)"), Dist * RiverfrontTacticalMetresPerUnit, RiverfrontSuppressMaxRange * RiverfrontTacticalMetresPerUnit)
                        : FString::Printf(TEXT("SUPPRESSIVE ZONE (%.0fm)"), Dist * RiverfrontTacticalMetresPerUnit);
                    Text(Tag, Mouse + FVector2D(0.0, -32.0), ZoneCol, 0.92f, true);
                }
                else
                {
                    DrawAreaCursorIcon(Mouse, Warm, true, false);
                }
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
        const bool bMultiSel = Controller.GetSelectedUnits().Num() > 1;
        const float NoticeLift = bMultiSel ? (108.0f * Sf)
            : ((bSquadSelected && SelectedUnit && SelectedUnit->GetSide() == ERiverfrontSide::Allied) ? (46.0f * Sf) : 0.0f);
        Text(Controller.GetNotice(), {20.0 * S, Height - 114.0 * S - ScaledOff - NoticeLift}, Warm, 1.06f * Sf);
    }

    DrawRect(Slate, 17.0f * Sf, 17.0f * Sf, 212.0f * Sf, 43.0f * Sf);
    if (Controller.IsNaturalValleyMode())
    {
        Text(Controller.GetEnvironment()->IsVisibilityQA() ? TEXT("VISIBILITY QA") : TEXT("NATURAL VALLEY"), {28.0 * S, 22.0 * S}, Cyan, 1.35f * Sf);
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
    // Multi-line Tactical Radio Chatter Feed (CMD NET + Tuned Task Force Channel, up to 3 recent transmissions)
    const TArray<FRiverfrontRadioLogEntry>& RadioEntries = Controller.GetRadioLog();
    if (!RadioEntries.IsEmpty())
    {
        const float RadioX = (Controller.IsSandboxMode() ? 240.0f : 17.0f) * Sf;
        const int32 ActiveBars = (!Controller.GetMortarRadioCaption().IsEmpty() ? 1 : 0)
            + (!Controller.GetApacheRadioCaption().IsEmpty() ? 1 : 0);
        const float BaseRadioY = ((Controller.IsSandboxMode() ? 74.0f : 71.0f) + ActiveBars * 34.0f) * Sf;
        const int32 StartIdx = FMath::Max(0, RadioEntries.Num() - 3);
        const double NowSec = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
        for (int32 idx = StartIdx; idx < RadioEntries.Num(); ++idx)
        {
            const FRiverfrontRadioLogEntry& E = RadioEntries[idx];
            const int32 Row = idx - StartIdx;
            const bool bIsLatest = (idx == RadioEntries.Num() - 1);
            const float Alpha = bIsLatest ? 1.0f : FMath::Clamp(static_cast<float>((E.ExpiresAt - NowSec) / 5.0), 0.42f, 0.80f);
            const FString NetBadge = E.Channel.IsEmpty()
                ? FString::Printf(TEXT("[%s] "), *E.NetTag)
                : FString::Printf(TEXT("[%s NET] "), *E.Channel);
            const FString Line = FString::Printf(TEXT("%s%s: \"%s\""), *NetBadge, *E.Speaker, *E.Caption);
            float Width = 0.0f;
            float LineHeight = 0.0f;
            GetTextSize(Line, Width, LineHeight, GEngine->GetSmallFont(), 1.0f);
            const float RadioY = BaseRadioY + Row * 29.0f * Sf;
            const float RadioScale = FMath::Min(0.98f * Sf, FMath::Max(0.0f, Canvas->ClipX - RadioX - 245.0f * Sf) / FMath::Max(Width, 1.0f));
            const bool bTFNet = !E.Channel.IsEmpty();
            FLinearColor BarCol = E.bUrgent
                ? Warm
                : (bTFNet ? FLinearColor(0.32f, 0.96f, 0.56f, 1.0f) : FLinearColor(0.28f, 0.98f, 0.86f, 1.0f));
            FLinearColor TxtCol = E.bUrgent
                ? FLinearColor(1.0f, 0.88f, 0.64f, 1.0f)
                : (bTFNet ? FLinearColor(0.84f, 1.00f, 0.88f, 1.0f) : FLinearColor(0.84f, 1.00f, 0.96f, 1.0f));
            BarCol.A *= Alpha;
            TxtCol.A *= Alpha;
            FLinearColor BgCol = Slate;
            BgCol.A *= (bIsLatest ? 1.0f : 0.78f * Alpha);
            DrawRect(BgCol, RadioX, RadioY, Width * RadioScale + 24.0f * Sf, 26.0f * Sf);
            DrawRect(BarCol, RadioX, RadioY, 3.0f * Sf, 26.0f * Sf);
            Text(Line, {RadioX + 12.0 * S, RadioY + 5.0 * S}, TxtCol, RadioScale);
        }
    }
    else if (!Controller.GetLiveRadioCaption().IsEmpty())
    {
        float Width = 0.0f;
        float LineHeight = 0.0f;
        const FString& Caption = Controller.GetLiveRadioCaption();
        GetTextSize(Caption, Width, LineHeight, GEngine->GetSmallFont(), 1.0f);
        const float RadioX = (Controller.IsSandboxMode() ? 240.0f : 17.0f) * Sf;
        const int32 ActiveBars = (!Controller.GetMortarRadioCaption().IsEmpty() ? 1 : 0)
            + (!Controller.GetApacheRadioCaption().IsEmpty() ? 1 : 0);
        const float RadioY = ((Controller.IsSandboxMode() ? 74.0f : 71.0f) + ActiveBars * 34.0f) * Sf;
        const float RadioScale = FMath::Min(1.02f * Sf, FMath::Max(0.0f, Canvas->ClipX - RadioX - 245.0f * Sf) / FMath::Max(Width, 1.0f));
        const FLinearColor BarCol = Controller.IsLiveRadioUrgent() ? Warm : FLinearColor(0.28f, 0.98f, 0.86f, 1.0f);
        const FLinearColor TxtCol = Controller.IsLiveRadioUrgent() ? FLinearColor(1.0f, 0.88f, 0.64f, 1.0f) : FLinearColor(0.84f, 1.00f, 0.96f, 1.0f);
        DrawRect(Slate, RadioX, RadioY, Width * RadioScale + 24.0f * Sf, 28.0f * Sf);
        DrawRect(BarCol, RadioX, RadioY, 3.0f * Sf, 28.0f * Sf);
        Text(Caption, {RadioX + 12.0 * S, RadioY + 6.0 * S}, TxtCol, RadioScale);
    }
    const int32 AlliedCount = Controller.GetActiveCount(ERiverfrontSide::Allied);
    int32 OpforCount = 0;
    for (const ARiverfrontUnit* Enemy : Controller.GetUnits())
    {
        if (Enemy && Enemy->GetSide() == ERiverfrontSide::Opfor && Enemy->IsAlive() && !Enemy->IsEmbarked()
            && Controller.IsUnitSpottedForPlayer(*Enemy)) ++OpforCount;
    }
    const float StatusX = Canvas->ClipX - 227.0f * Sf;
    DrawRect(Slate, StatusX, 17.0f * Sf, 210.0f * Sf, 53.0f * Sf);
    Text(FString::Printf(TEXT("ALLIES  %d"), AlliedCount), {StatusX + 12.0 * S, 23.0 * S}, Allied, 1.23f * Sf);
    Text(FString::Printf(TEXT("SEEN  %d"), OpforCount), {StatusX + 118.0 * S, 23.0 * S}, Opfor, 1.23f * Sf);
    const TCHAR* EncounterStatus = Controller.IsSandboxMode()
        ? (Controller.IsSandboxAIEnabled() ? TEXT("AI ENGAGING") : TEXT("AI HOLD FIRE"))
        : (Controller.HasCombatStarted() ? TEXT("ENGAGEMENT ACTIVE") : TEXT("Right-click a red unit to attack"));
    if (!Controller.IsSandboxMode() && Controller.HasEncounterEnded())
    {
        EncounterStatus = AlliedCount == 0 && OpforCount == 0 ? TEXT("BOTH FORCES DEFEATED") :
            (OpforCount == 0 ? TEXT("ALLIED VICTORY") : TEXT("ALLIES DEFEATED"));
    }
    Text(EncounterStatus, {StatusX + 12.0 * S, 48.0 * S}, Pale, 0.96f * Sf);

    // Read-only Off-Map 155mm Artillery ("Steel Rain") status indicator (voice / AI activated — no activation button!)
    {
        const FRiverfrontOffMapArtyMission& Arty = Controller.GetOffMapArtyMission();
        const bool bArtyActive = Arty.bIsActive();
        const bool bArtyReady = Controller.HasAvailableOffMapArty();
        const float ArtyY = 114.0f * Sf;
        const FLinearColor Accent = bArtyActive
            ? FLinearColor(1.0f, 0.44f, 0.18f, 0.96f)
            : (bArtyReady ? FLinearColor(0.98f, 0.76f, 0.41f, 0.90f) : Muted);
        DrawRect(Slate, StatusX, ArtyY, 210.0f * Sf, 34.0f * Sf);
        DrawRect(Accent, StatusX, ArtyY, 2.5f * Sf, 34.0f * Sf);
        Text(TEXT("STEEL RAIN 155MM (OFF-MAP)"), {StatusX + 10.0 * S, ArtyY + 3.0 * S}, Accent, 0.78f * Sf);
        Text(Controller.GetOffMapArtyStatus(), {StatusX + 10.0 * S, ArtyY + 17.0 * S}, bArtyActive ? Warm : Pale, 0.82f * Sf);
    }

    const FString Controls = Controller.IsSandboxMode()
        ? TEXT("Ctrl Sight  Y Posture  Shift+Y Fire  C Suppress  L FoW  F1/F2 Cam")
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
    // Numeric MGRS 50m Major Grid lines (true translucent blending so minimap stays crisp)
    auto DrawAlphaLine = [this](FVector2D A, FVector2D B, const FLinearColor& Col, float Thick)
    {
        FCanvasLineItem Line(A, B);
        Line.SetColor(Col);
        Line.LineThickness = Thick;
        Line.BlendMode = SE_BLEND_Translucent;
        Canvas->DrawItem(Line);
    };
    const FLinearColor GridLineCol(0.24f, 0.72f, 0.70f, 0.28f);
    const FLinearColor GridLabelCol(0.58f, 0.86f, 0.84f, 0.78f);
    const double SpanX = FMath::Max(1.0, Bounds.Max.X - Bounds.Min.X);
    const double SpanY = FMath::Max(1.0, Bounds.Max.Y - Bounds.Min.Y);
    const int32 MajorStepCount = (SpanX > 520.0 || SpanY > 520.0) ? 2 : 1;
    const double StepM = RiverfrontGridMajorSizeM * MajorStepCount;
    for (double Dx = StepM; Dx < SpanX - 1.0; Dx += StepM)
    {
        const FVector2D Top = WorldToMinimapScreen(FVector2D(Bounds.Min.X + Dx, Bounds.Max.Y), Bounds, MapRect);
        const FVector2D Bot = WorldToMinimapScreen(FVector2D(Bounds.Min.X + Dx, Bounds.Min.Y), Bounds, MapRect);
        DrawAlphaLine({Top.X, MapRect.Min.Y + 14.0f * Sf}, {Bot.X, MapRect.Max.Y}, GridLineCol, 1.0f);
        const int32 E2 = RiverfrontGridOriginMajorEasting + FMath::RoundToInt(Dx / RiverfrontGridMajorSizeM);
        Text(FString::Printf(TEXT("%02d"), E2), {Bot.X + 2.0 * S, MapRect.Max.Y - 12.0 * S}, GridLabelCol, 0.68f * Sf);
    }
    for (double Dy = StepM; Dy < SpanY - 1.0; Dy += StepM)
    {
        const FVector2D Left = WorldToMinimapScreen(FVector2D(Bounds.Min.X, Bounds.Min.Y + Dy), Bounds, MapRect);
        if (Left.Y <= MapRect.Min.Y + 16.0 * S) continue;
        DrawAlphaLine({MapRect.Min.X, Left.Y}, {MapRect.Max.X, Left.Y}, GridLineCol, 1.0f);
        const int32 N2 = RiverfrontGridOriginMajorNorthing + FMath::RoundToInt(Dy / RiverfrontGridMajorSizeM);
        Text(FString::Printf(TEXT("%02d"), N2), {MapRect.Min.X + 3.0 * S, Left.Y - 11.0 * S}, GridLabelCol, 0.68f * Sf);
    }
    DrawRect(FLinearColor(0.012f, 0.022f, 0.026f, 0.92f), MapRect.Min.X + 1.0f, MapRect.Min.Y + 1.0f, Size.X - 2.0f, 15.0f * Sf);
    DrawLine(MapRect.Min.X, MapRect.Min.Y, MapRect.Max.X, MapRect.Min.Y, Cyan, 1.5f * Sf);
    DrawLine(MapRect.Min.X, MapRect.Max.Y, MapRect.Max.X, MapRect.Max.Y, Cyan, 1.0f);
    DrawLine(MapRect.Min.X, MapRect.Min.Y, MapRect.Min.X, MapRect.Max.Y, Cyan, 1.0f);
    DrawLine(MapRect.Max.X, MapRect.Min.Y, MapRect.Max.X, MapRect.Max.Y, Cyan, 1.0f);

    const double Now = GetWorld()->GetTimeSeconds();
    for (const FRiverfrontVoiceMarker& Marker : Controller.GetVoiceMarkers())
    {
        const FVector2D MPt = WorldToMinimapScreen(Marker.WorldPos, Bounds, MapRect);
        const float Pulse = 5.5f + 2.0f * FMath::Sin(static_cast<float>(Now * 7.0));
        const float Half = Pulse * Sf;
        const FLinearColor MarkCol(0.32f, 0.96f, 0.88f, 0.92f);
        DrawLine(MPt.X - Half, MPt.Y - Half, MPt.X + Half, MPt.Y - Half, MarkCol, 1.5f);
        DrawLine(MPt.X - Half, MPt.Y + Half, MPt.X + Half, MPt.Y + Half, MarkCol, 1.5f);
        DrawLine(MPt.X - Half, MPt.Y - Half, MPt.X - Half, MPt.Y + Half, MarkCol, 1.5f);
        DrawLine(MPt.X + Half, MPt.Y - Half, MPt.X + Half, MPt.Y + Half, MarkCol, 1.5f);
    }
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
                if (Contact->IsFresh(Now))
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

    FVector2D CursorGround;
    FString GridSuffix;
    if (Controller.GetCursorGroundPoint(CursorGround) && Bounds.IsInsideOrOn(CursorGround))
    {
        GridSuffix = FString::Printf(TEXT("  |  %s (%s)"),
            *RiverfrontGrid::WorldToGrid4(CursorGround, Bounds),
            *RiverfrontGrid::WorldToGrid6(CursorGround, Bounds));
    }
    const FString Header = FString::Printf(TEXT("AB%s"), *GridSuffix);
    Text(Header, {MapRect.Min.X + 6.0 * S, MapRect.Min.Y + 3.0 * S}, Cyan, 0.72f * Sf);
}

void ARiverfrontHUD::DrawTacticalGridOverlay(const ARiverfrontController& Controller)
{
    const ARiverfrontEnvironment* Env = Controller.GetEnvironment();
    if (!Env)
    {
        return;
    }
    const FBox2D Bounds = Env->GetPlayableBounds();
    const double S = ComputeHudScale(Canvas->ClipX, Canvas->ClipY);
    const float Sf = static_cast<float>(S);
    const double Now = GetWorld()->GetTimeSeconds();

    auto ProjectGround = [&](FVector2D Pos, FVector2D& OutScreen) -> bool
    {
        const FVector WorldCm(Pos.X * Metre, Pos.Y * Metre, (Env->SurfaceZ(Pos) + 0.14) * Metre);
        return Controller.ProjectWorldLocationToScreen(WorldCm, OutScreen);
    };

    // 3D holographic textured grid lines are rendered directly in world space via ARiverfrontEnvironment's
    // M_HoloGrid translucent ribbon + vertical scanline fin meshes; Canvas draws only translucent coordinate labels & order reticles!
    auto DrawAlphaLine = [this](FVector2D A, FVector2D B, const FLinearColor& Col, float Thick)
    {
        FCanvasLineItem Line(A, B);
        Line.SetColor(Col);
        Line.LineThickness = Thick;
        Line.BlendMode = SE_BLEND_Translucent;
        Canvas->DrawItem(Line);
    };

    const ERiverfrontGridOverlayMode GridMode = Controller.GetGridOverlayMode();
    FBox2D ActiveHoverBox;
    bool bHoverBoxDragging = false;
    const bool bHasHoverBox = Controller.GetActiveHoverGridBox(ActiveHoverBox, bHoverBoxDragging);

    if (GridMode == ERiverfrontGridOverlayMode::HoverOnly)
    {
        // Hover-only mode: clean valley floor with NO persistent grid labels; on mouse hover,
        // highlight BOTH the hovered 50m Major square label and 5m Minor square label clearly!
        FVector2D CursorGround;
        if (!bHoverBoxDragging && Controller.GetCursorGroundPoint(CursorGround) && Bounds.IsInsideOrOn(CursorGround))
        {
            const int32 MaxMinorX = FMath::Max(0, FMath::CeilToInt((Bounds.Max.X - Bounds.Min.X) / RiverfrontGridMinorSizeM) - 1);
            const int32 MaxMinorY = FMath::Max(0, FMath::CeilToInt((Bounds.Max.Y - Bounds.Min.Y) / RiverfrontGridMinorSizeM) - 1);
            const int32 MinorX = FMath::Clamp(FMath::FloorToInt((CursorGround.X - Bounds.Min.X) / RiverfrontGridMinorSizeM), 0, MaxMinorX);
            const int32 MinorY = FMath::Clamp(FMath::FloorToInt((CursorGround.Y - Bounds.Min.Y) / RiverfrontGridMinorSizeM), 0, MaxMinorY);
            const int32 MajorX = MinorX / 10;
            const int32 MajorY = MinorY / 10;

            const double MajX0 = FMath::Clamp(Bounds.Min.X + MajorX * RiverfrontGridMajorSizeM, Bounds.Min.X, Bounds.Max.X);
            const double MajX1 = FMath::Clamp(MajX0 + RiverfrontGridMajorSizeM, Bounds.Min.X, Bounds.Max.X);
            const double MajY0 = FMath::Clamp(Bounds.Min.Y + MajorY * RiverfrontGridMajorSizeM, Bounds.Min.Y, Bounds.Max.Y);
            const double MajY1 = FMath::Clamp(MajY0 + RiverfrontGridMajorSizeM, Bounds.Min.Y, Bounds.Max.Y);
            const FVector2D MajCenter((MajX0 + MajX1) * 0.5, (MajY0 + MajY1) * 0.5);

            const FVector2D MinCenter(
                FMath::Clamp(Bounds.Min.X + (MinorX + 0.5) * RiverfrontGridMinorSizeM, Bounds.Min.X, Bounds.Max.X),
                FMath::Clamp(Bounds.Min.Y + (MinorY + 0.5) * RiverfrontGridMinorSizeM, Bounds.Min.Y, Bounds.Max.Y));

            const FString MajCode = FString::Printf(TEXT("AB %02d %02d"),
                RiverfrontGridOriginMajorEasting + MajorX, RiverfrontGridOriginMajorNorthing + MajorY);
            const FString MinCode = FString::Printf(TEXT("%03d %03d"),
                RiverfrontGridOriginMajorEasting * 10 + MinorX, RiverfrontGridOriginMajorNorthing * 10 + MinorY);

            // 1. Highlighted Major Square label (large, crisp, high-visibility glow + pill at square center)
            FVector2D MajPt;
            bool bDrewMajorCenter = false;
            if (ProjectGround(MajCenter, MajPt)
                && MajPt.X > 28.0 && MajPt.X < Canvas->ClipX - 28.0 && MajPt.Y > 46.0 && MajPt.Y < Canvas->ClipY - 36.0)
            {
                const float MajScale = 1.65f * Sf;
                float MW = 0.0f, MH = 0.0f;
                GetTextSize(MajCode, MW, MH, GEngine->GetSmallFont(), MajScale);
                DrawRect(FLinearColor(0.012f, 0.036f, 0.042f, 0.66f), MajPt.X - MW * 0.5f - 9.0f * Sf, MajPt.Y - MH * 0.5f - 4.0f * Sf,
                    MW + 18.0f * Sf, MH + 8.0f * Sf);
                Text(MajCode, MajPt + FVector2D(1.5 * S, -MH * 0.5 + 1.0 * S), FLinearColor(0.12f, 0.86f, 0.86f, 0.52f), MajScale, true);
                Text(MajCode, MajPt + FVector2D(0.0, -MH * 0.5), FLinearColor(0.76f, 1.00f, 0.96f, 0.94f), MajScale, true);
                bDrewMajorCenter = true;
            }

            // 2. Highlighted Minor Square label (crisp glowing tag right above the hovered 5m minor cell;
            //    automatically includes Major code whenever zoomed in so MajCenter is off-screen!)
            FVector2D MinPt;
            if (ProjectGround(MinCenter, MinPt)
                && MinPt.X > 16.0 && MinPt.X < Canvas->ClipX - 16.0 && MinPt.Y > 36.0 && MinPt.Y < Canvas->ClipY - 22.0)
            {
                const FString TagText = bDrewMajorCenter
                    ? MinCode
                    : FString::Printf(TEXT("%s  |  %s"), *MajCode, *MinCode);
                const float MinScale = 0.94f * Sf;
                float NW = 0.0f, NH = 0.0f;
                GetTextSize(TagText, NW, NH, GEngine->GetSmallFont(), MinScale);
                const float TagY = FMath::Max(44.0f * Sf, static_cast<float>(MinPt.Y) - NH - 12.0f * Sf);
                const float TagX = FMath::Clamp(static_cast<float>(MinPt.X) - NW * 0.5f - 7.0f * Sf,
                    8.0f * Sf, FMath::Max(8.0f * Sf, Canvas->ClipX - NW - 22.0f * Sf));
                DrawRect(FLinearColor(0.014f, 0.044f, 0.042f, 0.84f), TagX, TagY - 2.0f * Sf, NW + 14.0f * Sf, NH + 4.0f * Sf);
                DrawRect(FLinearColor(0.42f, 1.00f, 0.84f, 0.94f), TagX, TagY - 2.0f * Sf, 2.5f * Sf, NH + 4.0f * Sf);
                Text(TagText, {TagX + 7.0 * S + NW * 0.5, TagY}, FLinearColor(0.76f, 1.00f, 0.92f, 0.98f), MinScale, true);
            }
        }
    }
    else if (GridMode != ERiverfrontGridOverlayMode::Off)
    {
        const double SpanX = FMath::Max(1.0, Bounds.Max.X - Bounds.Min.X);
        const double SpanY = FMath::Max(1.0, Bounds.Max.Y - Bounds.Min.Y);

        // Centered semi-transparent Minor Grid labels (~0.76f, matching old major label size) when Minor overlay is enabled
        if (GridMode == ERiverfrontGridOverlayMode::MajorAndMinor)
        {
            const FVector2D FocusPos = Controller.GetCameraFocus2D();
            FVector2D ProbeA, ProbeB;
            double MinorPixSize = 0.0;
            if (ProjectGround(FocusPos, ProbeA) && ProjectGround(FocusPos + FVector2D(RiverfrontGridMinorSizeM, 0.0), ProbeB))
            {
                MinorPixSize = FVector2D::Distance(ProbeA, ProbeB);
            }
            const int32 MinorLabelStride = (MinorPixSize >= 46.0 * S) ? 1 : ((MinorPixSize >= 24.0 * S) ? 2 : 5);
            const FLinearColor MinorTextCol(0.62f, 0.96f, 0.92f, 0.34f);
            constexpr double MinorLabelRadiusM = 85.0;
            const int32 LStartX = FMath::Max(0, FMath::FloorToInt((FMath::Max(Bounds.Min.X, FocusPos.X - MinorLabelRadiusM) - Bounds.Min.X) / RiverfrontGridMinorSizeM));
            const int32 LEndX = FMath::Min(FMath::FloorToInt(SpanX / RiverfrontGridMinorSizeM) - 1,
                FMath::CeilToInt((FMath::Min(Bounds.Max.X, FocusPos.X + MinorLabelRadiusM) - Bounds.Min.X) / RiverfrontGridMinorSizeM));
            const int32 LStartY = FMath::Max(0, FMath::FloorToInt((FMath::Max(Bounds.Min.Y, FocusPos.Y - MinorLabelRadiusM) - Bounds.Min.Y) / RiverfrontGridMinorSizeM));
            const int32 LEndY = FMath::Min(FMath::FloorToInt(SpanY / RiverfrontGridMinorSizeM) - 1,
                FMath::CeilToInt((FMath::Min(Bounds.Max.Y, FocusPos.Y + MinorLabelRadiusM) - Bounds.Min.Y) / RiverfrontGridMinorSizeM));
            for (int32 ix = LStartX; ix <= LEndX; ++ix)
            {
                if ((ix % MinorLabelStride) != 0) continue;
                const int32 E3 = RiverfrontGridOriginMajorEasting * 10 + ix;
                for (int32 iy = LStartY; iy <= LEndY; ++iy)
                {
                    if ((iy % MinorLabelStride) != 0) continue;
                    if ((ix % 10 == 4 || ix % 10 == 5) && (iy % 10 == 4 || iy % 10 == 5)) continue;
                    const FVector2D CellCenter(
                        Bounds.Min.X + (ix + 0.5) * RiverfrontGridMinorSizeM,
                        Bounds.Min.Y + (iy + 0.5) * RiverfrontGridMinorSizeM);
                    if (!Bounds.IsInsideOrOn(CellCenter)) continue;
                    FVector2D Pt;
                    if (ProjectGround(CellCenter, Pt)
                        && Pt.X > 40.0 && Pt.X < Canvas->ClipX - 40.0 && Pt.Y > 74.0 && Pt.Y < Canvas->ClipY - 120.0)
                    {
                        const int32 N3 = RiverfrontGridOriginMajorNorthing * 10 + iy;
                        Text(FString::Printf(TEXT("%03d %03d"), E3, N3), Pt + FVector2D(0.0, -5.0 * S), MinorTextCol, 0.76f * Sf, true);
                    }
                }
            }
        }

        // Large semi-transparent holographic Major Square coordinates centered directly inside each 50m square
        const FLinearColor MajorLabelGlow(0.10f, 0.58f, 0.56f, 0.16f);
        const FLinearColor MajorLabelCol(0.66f, 0.98f, 0.94f, 0.36f);
        for (double Dx = 0.0; Dx < SpanX - 1.0; Dx += RiverfrontGridMajorSizeM)
        {
            const int32 E2 = RiverfrontGridOriginMajorEasting + FMath::RoundToInt(Dx / RiverfrontGridMajorSizeM);
            const double CellX0 = Bounds.Min.X + Dx;
            const double CellX1 = FMath::Min(Bounds.Max.X, CellX0 + RiverfrontGridMajorSizeM);
            for (double Dy = 0.0; Dy < SpanY - 1.0; Dy += RiverfrontGridMajorSizeM)
            {
                const double CellY0 = Bounds.Min.Y + Dy;
                const double CellY1 = FMath::Min(Bounds.Max.Y, CellY0 + RiverfrontGridMajorSizeM);
                const FVector2D SquareCenter((CellX0 + CellX1) * 0.5, (CellY0 + CellY1) * 0.5);
                FVector2D Pt;
                if (ProjectGround(SquareCenter, Pt)
                    && Pt.X > 44.0 && Pt.X < Canvas->ClipX - 44.0 && Pt.Y > 74.0 && Pt.Y < Canvas->ClipY - 120.0)
                {
                    const int32 N2 = RiverfrontGridOriginMajorNorthing + FMath::RoundToInt(Dy / RiverfrontGridMajorSizeM);
                    const FString Code = FString::Printf(TEXT("%02d %02d"), E2, N2);
                    const float MajorScale = 1.62f * Sf;
                    Text(Code, Pt + FVector2D(1.5 * S, -9.0 * S), MajorLabelGlow, MajorScale, true);
                    Text(Code, Pt + FVector2D(0.0, -10.5 * S), MajorLabelCol, MajorScale, true);
                }
            }
        }
    }

    // Draw glowing coordinate banner & corner grid chips for visual Dragged/Pinned Squared Grid Area (Hover Mode)
    if (bHasHoverBox && ActiveHoverBox.bIsValid)
    {
        const FVector2D BoxSize = ActiveHoverBox.GetSize();
        const int32 CellsX = FMath::Max(1, FMath::RoundToInt(BoxSize.X / RiverfrontGridMinorSizeM));
        const int32 CellsY = FMath::Max(1, FMath::RoundToInt(BoxSize.Y / RiverfrontGridMinorSizeM));
        const FString GMin = RiverfrontGrid::WorldToGrid6(ActiveHoverBox.Min + FVector2D(0.5, 0.5), Bounds);
        const FString GMax = RiverfrontGrid::WorldToGrid6(ActiveHoverBox.Max - FVector2D(0.5, 0.5), Bounds);
        const FString GCtr = RiverfrontGrid::WorldToGrid6(ActiveHoverBox.GetCenter(), Bounds);
        const FLinearColor Accent(0.42f, 1.00f, 0.92f, 0.96f);

        FVector2D CtrPt;
        if (ProjectGround(ActiveHoverBox.GetCenter(), CtrPt)
            && CtrPt.X > 40.0 && CtrPt.X < Canvas->ClipX - 40.0 && CtrPt.Y > 74.0 && CtrPt.Y < Canvas->ClipY - 120.0)
        {
            const FString Label = FString::Printf(TEXT("GRID AREA: AB %s - %s  |  %.0fx%.0fm (%dx%d)  |  CTR AB %s"),
                *GMin, *GMax, BoxSize.X, BoxSize.Y, CellsX, CellsY, *GCtr);
            const float LScale = 0.88f * Sf;
            float LW = 0.0f, LH = 0.0f;
            GetTextSize(Label, LW, LH, GEngine->GetSmallFont(), LScale);
            const float LX = static_cast<float>(CtrPt.X) - LW * 0.5f - 8.0f * Sf;
            const float LY = static_cast<float>(CtrPt.Y) - LH - 14.0f * Sf;
            DrawRect(FLinearColor(0.016f, 0.036f, 0.040f, 0.86f), LX, LY - 3.0f * Sf, LW + 16.0f * Sf, LH + 6.0f * Sf);
            DrawRect(Accent, LX, LY - 3.0f * Sf, 3.0f * Sf, LH + 6.0f * Sf);
            Text(Label, {CtrPt.X, LY}, Accent, LScale, true);
        }
        FVector2D SWPt, NEPt;
        if (ProjectGround(ActiveHoverBox.Min, SWPt) && SWPt.X > 30.0 && SWPt.X < Canvas->ClipX - 30.0)
        {
            Text(GMin, SWPt + FVector2D(0.0, 6.0 * S), Accent, 0.78f * Sf, true);
        }
        if (ProjectGround(ActiveHoverBox.Max, NEPt) && NEPt.X > 30.0 && NEPt.X < Canvas->ClipX - 30.0)
        {
            Text(GMax, NEPt + FVector2D(0.0, -14.0 * S), Accent, 0.78f * Sf, true);
        }
    }

    // Draw true-translucent glowing order highlight & tactical target reticle for active voice orders
    for (const FRiverfrontVoiceMarker& Marker : Controller.GetVoiceMarkers())
    {
        const float Alpha = static_cast<float>(FMath::Clamp((Marker.ExpiresAt - Now) / 2.5, 0.25, 1.0));
        const FLinearColor BoxCol(0.26f, 0.98f, 0.90f, Alpha * 0.72f);
        const FLinearColor CellCol(0.22f, 0.94f, 0.86f, Alpha * 0.34f);

        if (Marker.CellBounds.bIsValid)
        {
            const FVector2D CellCorners[4] = {
                {Marker.CellBounds.Min.X, Marker.CellBounds.Min.Y},
                {Marker.CellBounds.Max.X, Marker.CellBounds.Min.Y},
                {Marker.CellBounds.Max.X, Marker.CellBounds.Max.Y},
                {Marker.CellBounds.Min.X, Marker.CellBounds.Max.Y},
            };
            FVector2D ScreenC[4];
            bool bAllOk = true;
            for (int32 i = 0; i < 4; ++i) bAllOk &= ProjectGround(CellCorners[i], ScreenC[i]);
            if (bAllOk)
            {
                for (int32 i = 0; i < 4; ++i)
                {
                    DrawAlphaLine(ScreenC[i], ScreenC[(i + 1) % 4],
                        Marker.PrecisionM >= 50 ? CellCol : BoxCol, (Marker.PrecisionM >= 50 ? 1.5f : 2.2f) * Sf);
                }
            }
        }

        FVector2D CenterPt;
        if (ProjectGround(Marker.WorldPos, CenterPt)
            && CenterPt.X > 20.0 && CenterPt.X < Canvas->ClipX - 20.0 && CenterPt.Y > 20.0 && CenterPt.Y < Canvas->ClipY - 20.0)
        {
            const float R = 7.0f * Sf;
            DrawAlphaLine({CenterPt.X - R, CenterPt.Y}, {CenterPt.X + R, CenterPt.Y}, BoxCol, 2.0f * Sf);
            DrawAlphaLine({CenterPt.X, CenterPt.Y - R}, {CenterPt.X, CenterPt.Y + R}, BoxCol, 2.0f * Sf);
            const FString Tag = FString::Printf(TEXT("%s -> %s [%s]"), *Marker.Callsign, *Marker.GridLabel, *Marker.IntentLabel);
            Text(Tag, CenterPt + FVector2D(0.0, -18.0 * S), BoxCol, 0.84f * Sf, true);
        }
    }
}

void ARiverfrontHUD::DrawVoiceCommandHUD(const ARiverfrontController& Controller)
{
    const double S = ComputeHudScale(Canvas->ClipX, Canvas->ClipY);
    const float Sf = static_cast<float>(S);
    if (Canvas->ClipX <= 640.0 * S || Canvas->ClipY <= 360.0 * S)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bOnline = Controller.IsVoiceDaemonConnected(Now);
    const bool bPTT = Controller.IsVoicePTTActive();
    const bool bCmdOnly = Controller.IsVoiceMovementOnly();

    // Compact Voice Command status bar positioned cleanly below Commander Support strip (no overlap!)
    const FString ModeLabel = bCmdOnly ? TEXT("COMMANDER [VOICE ONLY · F8]") : TEXT("HYBRID [VOICE + CLICK · F8]");
    const FString NetLabel = bPTT ? TEXT("PTT TX LIVE")
        : (bOnline ? TEXT("VOICE NET ONLINE [~ / M4]") : TEXT("VOICE NET OFFLINE [~ / M4]"));
    const TCHAR* GridTag = TEXT("GRID: OFF [F7]");
    switch (Controller.GetGridOverlayMode())
    {
    case ERiverfrontGridOverlayMode::MajorOnly:     GridTag = TEXT("GRID: MAJOR [F7]"); break;
    case ERiverfrontGridOverlayMode::MajorAndMinor: GridTag = TEXT("GRID: MINOR [F7]"); break;
    case ERiverfrontGridOverlayMode::HoverOnly:     GridTag = TEXT("GRID: HOVER [F7]"); break;
    default:                                        GridTag = TEXT("GRID: OFF [F7]"); break;
    }
    const TCHAR* AiTag = Controller.IsMissionCommandInitiative() ? TEXT("AI: INIT [F9]") : TEXT("AI: STRICT [F9]");
    const TCHAR* DlgTag = Controller.IsDynamicVocalDialogueEnabled() ? TEXT("DLG: DYN [F10]") : TEXT("DLG: FAST [F10]");
    const FString ChanTag = Controller.GetTunedRadioChannelLabel();
    const FString Pill = FString::Printf(TEXT("%s   |   %s   |   %s   |   %s   |   %s   |   %s"), *NetLabel, *ModeLabel, GridTag, AiTag, DlgTag, *ChanTag);

    float PillW = 0.0f, PillH = 0.0f;
    GetTextSize(Pill, PillW, PillH, GEngine->GetSmallFont(), 0.84f * Sf);
    const float BoxW = PillW + 22.0f * Sf;
    const float BoxH = 22.0f * Sf;
    const float BoxX = FMath::Max(242.0f * Sf, (Canvas->ClipX - BoxW) * 0.5f);
    const float BoxY = 50.0f * Sf;
    const FLinearColor Accent = bPTT
        ? FLinearColor(0.24f, 0.98f, 0.62f, 1.0f)
        : (bOnline ? Cyan : FLinearColor(0.86f, 0.62f, 0.24f, 0.95f));
    DrawRect(FLinearColor(0.018f, 0.028f, 0.032f, 0.86f), BoxX, BoxY, BoxW, BoxH);
    DrawRect(Accent, BoxX, BoxY, 3.0f * Sf, BoxH);
    Text(Pill, {BoxX + 11.0 * S, BoxY + 4.0 * S}, bPTT ? Accent : Pale, 0.84f * Sf);

    // Live PTT / Transcript / Readback banner just below the status pill
    if (!Controller.GetVoiceBannerText().IsEmpty())
    {
        const FString& Banner = Controller.GetVoiceBannerText();
        float BW = 0.0f, BH = 0.0f;
        GetTextSize(Banner, BW, BH, GEngine->GetSmallFont(), 0.94f * Sf);
        const float MaxW = Canvas->ClipX - 480.0f * Sf;
        const float Scale = FMath::Min(0.94f * Sf, FMath::Max(0.55f * Sf, MaxW / FMath::Max(BW / (0.94f * Sf), 1.0f)));
        const float FinalW = (BW / (0.94f * Sf)) * Scale + 24.0f * Sf;
        const float BX = (Canvas->ClipX - FinalW) * 0.5f;
        const float BY = BoxY + BoxH + 5.0f * Sf;
        const FLinearColor BAccent = Controller.IsVoiceBannerError()
            ? FLinearColor(1.0f, 0.36f, 0.28f, 1.0f)
            : (bPTT ? FLinearColor(0.24f, 0.98f, 0.62f, 1.0f) : Cyan);
        DrawRect(Slate, BX, BY, FinalW, 25.0f * Sf);
        DrawRect(BAccent, BX, BY, 3.0f * Sf, 25.0f * Sf);
        Text(Banner, {BX + 12.0 * S, BY + 5.0 * S}, Controller.IsVoiceBannerError() ? BAccent : Pale, Scale);
    }

    // Bottom-center military radio-tab Task Force Roster Pills ([1] DELTA 4 (2)) — zero overlap with console or minimap!
    const TArray<const FRiverfrontTaskForce*> ActiveTFs = Controller.GetActiveTaskForces();
    if (!ActiveTFs.IsEmpty() && Canvas->ClipX > 920.0 * S)
    {
        const FRiverfrontTaskForce* SelectedTF = Controller.FindActiveTaskForceForSelection();
        const FRiverfrontTaskForce* TunedTF = Controller.GetTunedRadioTaskForce();
        FVector2D PillCursor(-9999.0, -9999.0);
        const bool bHasPillCursor = Controller.GetMousePosition(PillCursor.X, PillCursor.Y);
        for (int32 i = 0; i < ActiveTFs.Num(); ++i)
        {
            const FRiverfrontTaskForce* TF = ActiveTFs[i];
            const FBox2D PillBox = TaskForceRosterPillBounds(Canvas->ClipX, Canvas->ClipY, i, ActiveTFs.Num());
            if (PillBox.Max.X > Canvas->ClipX - 224.0 * S) break;
            const bool bActive = (SelectedTF == TF);
            const bool bTuned = (TunedTF == TF);
            const bool bHov = bHasPillCursor && PillBox.IsInsideOrOn(PillCursor);
            const int32 Count = Controller.GetTaskForceAliveMembers(*TF).Num();
            const FString Label = bTuned
                ? FString::Printf(TEXT("RX %s (%d)"), *TF->Callsign.Left(9), Count)
                : FString::Printf(TEXT("%s (%d)"), *TF->Callsign.Left(10), Count);
            const FString SlotKey = FString::Printf(TEXT("CH%d"), TF->Slot);
            const FLinearColor PillAccent = bTuned ? FLinearColor(0.32f, 0.96f, 0.56f, 1.0f) : FLinearColor(0.24f, 0.94f, 0.84f, 1.0f);
            DrawMilitaryButton(PillBox, FName(TEXT("T_Cmd_Tac")), Label, SlotKey, bActive || bTuned, true, bHov, PillAccent, Sf);
        }
    }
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
