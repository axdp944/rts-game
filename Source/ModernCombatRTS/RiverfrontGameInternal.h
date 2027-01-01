#pragma once

#include "CoreMinimal.h"

namespace RiverfrontUI
{
inline constexpr double Metre = 100.0;
inline const FLinearColor Pale(0.86f, 0.92f, 0.90f, 1.0f);
inline const FLinearColor Muted(0.59f, 0.71f, 0.72f, 1.0f);
inline const FLinearColor Cyan(0.18f, 0.90f, 0.84f, 1.0f);
inline const FLinearColor Slate(0.025f, 0.042f, 0.045f, 0.88f);
inline const FLinearColor Warm(0.98f, 0.76f, 0.41f, 1.0f);

struct FRiverfrontBoardOption
{
    const TCHAR* Title;
    const TCHAR* Tag;
    const TCHAR* Description;
    const TCHAR* LevelPath;
};

inline constexpr FRiverfrontBoardOption BoardMenuOptions[] = {
    {
        TEXT("NATURAL VALLEY"),
        TEXT("UE5 TERRAIN"),
        TEXT("1 km eroded mountain valley — Nanite landscape, SLW river, biome swap, craters & unit spawner."),
        TEXT("/Game/Maps/NaturalValley")
    },
};

inline double ComputeHudScale(double ViewWidth, double ViewHeight)
{
    return FMath::Clamp(FMath::Min(ViewWidth / 1600.0, ViewHeight / 900.0), 0.75, 2.0);
}

inline FBox2D ExitButtonBounds(double ViewWidth, double ViewHeight)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    return FBox2D(FVector2D(ViewWidth - 105.0 * S, 77.0 * S), FVector2D(ViewWidth - 17.0 * S, 107.0 * S));
}

inline FBox2D MapSwitchButtonBounds(double ViewWidth, double ViewHeight)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    return FBox2D(FVector2D(ViewWidth - 227.0 * S, 77.0 * S), FVector2D(ViewWidth - 113.0 * S, 107.0 * S));
}

inline FBox2D HudToggleButtonBounds(double ViewWidth, double ViewHeight, bool bCollapsed)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    if (bCollapsed)
    {
        return FBox2D(FVector2D(ViewWidth - 114.0 * S, 16.0 * S), FVector2D(ViewWidth - 17.0 * S, 44.0 * S));
    }
    return FBox2D(FVector2D(ViewWidth - 349.0 * S, 77.0 * S), FVector2D(ViewWidth - 235.0 * S, 107.0 * S));
}

inline FBox2D BoardMenuCardBounds(double ViewWidth, double ViewHeight, int32 Index)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    const double CardW = FMath::Clamp(ViewWidth * 0.52, 420.0 * S, 620.0 * S);
    const double CardH = 84.0 * S;
    const double Gap = 16.0 * S;
    const double TotalH = UE_ARRAY_COUNT(BoardMenuOptions) * CardH + (UE_ARRAY_COUNT(BoardMenuOptions) - 1) * Gap;
    const double StartY = FMath::Max(160.0 * S, (ViewHeight - TotalH) * 0.5 - 10.0 * S);
    const double X = (ViewWidth - CardW) * 0.5;
    const double Y = StartY + Index * (CardH + Gap);
    return FBox2D(FVector2D(X, Y), FVector2D(X + CardW, Y + CardH));
}

inline FBox2D BoardMenuExitBounds(double ViewWidth, double ViewHeight)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    const FBox2D LastCard = BoardMenuCardBounds(ViewWidth, ViewHeight, UE_ARRAY_COUNT(BoardMenuOptions) - 1);
    const double ExitW = 160.0 * S;
    const double ExitH = 38.0 * S;
    const double X = (ViewWidth - ExitW) * 0.5;
    const double Y = LastCard.Max.Y + 26.0 * S;
    return FBox2D(FVector2D(X, Y), FVector2D(X + ExitW, Y + ExitH));
}

inline FBox2D MortarActionBounds(double ViewWidth, double ViewHeight, int32 Index)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    const double X = (26.0 + 141.0 * Index) * S;
    return FBox2D(FVector2D(X, ViewHeight - 112.0 * S), FVector2D(X + 136.0 * S, ViewHeight - 82.0 * S));
}

inline FBox2D BoundButtonBounds(double ViewWidth, double ViewHeight)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    return FBox2D(FVector2D(214.0 * S, ViewHeight - 47.0 * S), FVector2D(326.0 * S, ViewHeight - 23.0 * S));
}

inline FBox2D FragButtonBounds(double ViewWidth, double ViewHeight)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    return FBox2D(FVector2D(214.0 * S, ViewHeight - 74.0 * S), FVector2D(326.0 * S, ViewHeight - 50.0 * S));
}

inline FBox2D SmokeButtonBounds(double ViewWidth, double ViewHeight)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    return FBox2D(FVector2D(214.0 * S, ViewHeight - 101.0 * S), FVector2D(326.0 * S, ViewHeight - 77.0 * S));
}

inline FBox2D SuppressButtonBounds(double ViewWidth, double ViewHeight)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    return FBox2D(FVector2D(214.0 * S, ViewHeight - 128.0 * S), FVector2D(326.0 * S, ViewHeight - 104.0 * S));
}

inline FBox2D AidButtonBounds(double ViewWidth, double ViewHeight)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    return FBox2D(FVector2D(330.0 * S, ViewHeight - 101.0 * S), FVector2D(442.0 * S, ViewHeight - 77.0 * S));
}

inline FBox2D AT4ButtonBounds(double ViewWidth, double ViewHeight)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    return FBox2D(FVector2D(330.0 * S, ViewHeight - 47.0 * S), FVector2D(442.0 * S, ViewHeight - 23.0 * S));
}

inline FBox2D FoxholeButtonBounds(double ViewWidth, double ViewHeight)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    return FBox2D(FVector2D(330.0 * S, ViewHeight - 74.0 * S), FVector2D(442.0 * S, ViewHeight - 50.0 * S));
}

// LogicalPanelOffset is in 900p logical units and scaled internally by ComputeHudScale.
inline FBox2D PostureSectionBounds(double ViewWidth, double ViewHeight, double LogicalPanelOffset)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    const double Y = ViewHeight - (142.0 + LogicalPanelOffset) * S;
    return FBox2D(FVector2D(17.0 * S, Y), FVector2D(243.0 * S, Y + 46.0 * S));
}

inline FBox2D PostureButtonBounds(double ViewWidth, double ViewHeight, double LogicalPanelOffset, int32 Index)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    const double X = (22.0 + Index * 54.0) * S;
    const double Y = ViewHeight - (142.0 + LogicalPanelOffset) * S + 17.0 * S;
    return FBox2D(FVector2D(X, Y), FVector2D(X + 51.0 * S, Y + 24.0 * S));
}

inline FBox2D ActionSectionBounds(double ViewWidth, double ViewHeight, double LogicalPanelOffset)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    const double Y = ViewHeight - (142.0 + LogicalPanelOffset) * S;
    return FBox2D(FVector2D(248.0 * S, Y), FVector2D(450.0 * S, Y + 46.0 * S));
}

inline FBox2D FireAndManeuverButtonBounds(double ViewWidth, double ViewHeight, double LogicalPanelOffset)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    const double Y = ViewHeight - (142.0 + LogicalPanelOffset) * S + 17.0 * S;
    return FBox2D(FVector2D(254.0 * S, Y), FVector2D(444.0 * S, Y + 24.0 * S));
}

inline FBox2D TaskForceInfantryActionBounds(double ViewWidth, double ViewHeight, int32 Index)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    const double X = (26.0 + Index * 70.0) * S;
    const double Y = ViewHeight - 116.0 * S;
    return FBox2D(FVector2D(X, Y), FVector2D(X + 66.0 * S, Y + 26.0 * S));
}

inline FBox2D TaskForceMortarActionBounds(double ViewWidth, double ViewHeight, int32 Index)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    const double X = (26.0 + Index * 141.0) * S;
    const double Y = ViewHeight - 84.0 * S;
    return FBox2D(FVector2D(X, Y), FVector2D(X + 136.0 * S, Y + 25.0 * S));
}

inline FBox2D TaskForceRosterPillBounds(double ViewWidth, double ViewHeight, int32 PillIndex, int32 TotalPills)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    const double PillW = 158.0 * S;
    const double Gap = 6.0 * S;
    const double TotalW = TotalPills * PillW + FMath::Max(0, TotalPills - 1) * Gap;
    const double MinX = 462.0 * S;
    const double MaxX = ViewWidth - 228.0 * S;
    const double StartX = FMath::Max(MinX, (MinX + MaxX - TotalW) * 0.5);
    const double X = StartX + PillIndex * (PillW + Gap);
    const double Y = ViewHeight - 78.0 * S;
    return FBox2D(FVector2D(X, Y), FVector2D(X + PillW, Y + 26.0 * S));
}

inline FBox2D CommanderSupportButtonBounds(double ViewWidth, double ViewHeight, int32 Index, double LogicalTopY = 36.0)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    const double StripW = 640.0 * S;
    const double Pad = 10.0 * S;
    const double Gap = 6.0 * S;
    const double StripX = (ViewWidth - StripW) * 0.5;
    const double BtnW = (StripW - Pad * 2.0 - Gap * 3.0) / 4.0;
    const double X0 = StripX + Pad + Index * (BtnW + Gap);
    const double TopY = LogicalTopY * S;
    return FBox2D(FVector2D(X0, TopY), FVector2D(X0 + BtnW, TopY + 23.0 * S));
}

inline FString FormatTime(double Seconds)
{
    const int32 Rounded = FMath::CeilToInt(FMath::Max(0.0, Seconds));
    return FString::Printf(TEXT("%02d:%02d"), Rounded / 60, Rounded % 60);
}

inline FBox2D MinimapBounds(double ViewWidth, double ViewHeight)
{
    const double S = ComputeHudScale(ViewWidth, ViewHeight);
    const double MapSize = 196.0 * S;
    const double BottomY = ViewHeight - 54.0 * S;
    const double RightX = ViewWidth - 17.0 * S;
    return FBox2D(FVector2D(RightX - MapSize, BottomY - MapSize), FVector2D(RightX, BottomY));
}

inline FVector2D WorldToMinimapScreen(FVector2D WorldPos, const FBox2D& PlayableBounds, const FBox2D& MapRect)
{
    const FVector2D Span = PlayableBounds.GetSize();
    const double U = Span.X > 1e-3 ? FMath::Clamp((WorldPos.X - PlayableBounds.Min.X) / Span.X, 0.0, 1.0) : 0.5;
    const double V = Span.Y > 1e-3 ? FMath::Clamp((WorldPos.Y - PlayableBounds.Min.Y) / Span.Y, 0.0, 1.0) : 0.5;
    const FVector2D RectSize = MapRect.GetSize();
    return FVector2D(MapRect.Min.X + U * RectSize.X, MapRect.Max.Y - V * RectSize.Y);
}

inline FVector2D MinimapScreenToWorld(FVector2D ScreenPos, const FBox2D& PlayableBounds, const FBox2D& MapRect)
{
    const FVector2D RectSize = MapRect.GetSize();
    const double U = RectSize.X > 1e-3 ? FMath::Clamp((ScreenPos.X - MapRect.Min.X) / RectSize.X, 0.0, 1.0) : 0.5;
    const double V = RectSize.Y > 1e-3 ? FMath::Clamp((MapRect.Max.Y - ScreenPos.Y) / RectSize.Y, 0.0, 1.0) : 0.5;
    const FVector2D Span = PlayableBounds.GetSize();
    return FVector2D(PlayableBounds.Min.X + U * Span.X, PlayableBounds.Min.Y + V * Span.Y);
}
}
