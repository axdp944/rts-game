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

inline FBox2D ExitButtonBounds(double ViewWidth)
{
    return FBox2D(FVector2D(ViewWidth - 105.0, 77.0), FVector2D(ViewWidth - 17.0, 107.0));
}

inline FBox2D MapSwitchButtonBounds(double ViewWidth)
{
    return FBox2D(FVector2D(ViewWidth - 227.0, 77.0), FVector2D(ViewWidth - 113.0, 107.0));
}

inline FBox2D HudToggleButtonBounds(double ViewWidth, bool bCollapsed)
{
    if (bCollapsed)
    {
        return FBox2D(FVector2D(ViewWidth - 114.0, 16.0), FVector2D(ViewWidth - 17.0, 44.0));
    }
    return FBox2D(FVector2D(ViewWidth - 349.0, 77.0), FVector2D(ViewWidth - 235.0, 107.0));
}

inline FBox2D BoardMenuCardBounds(double ViewWidth, double ViewHeight, int32 Index)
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

inline FBox2D BoardMenuExitBounds(double ViewWidth, double ViewHeight)
{
    const FBox2D LastCard = BoardMenuCardBounds(ViewWidth, ViewHeight, UE_ARRAY_COUNT(BoardMenuOptions) - 1);
    constexpr double ExitW = 160.0;
    constexpr double ExitH = 38.0;
    const double X = (ViewWidth - ExitW) * 0.5;
    const double Y = LastCard.Max.Y + 26.0;
    return FBox2D(FVector2D(X, Y), FVector2D(X + ExitW, Y + ExitH));
}

inline FBox2D MortarModeBounds(double ViewHeight, int32 Index)
{
    const double X = 29.0 + 88.0 * Index;
    return FBox2D(FVector2D(X, ViewHeight - 104.0), FVector2D(X + 82.0, ViewHeight - 82.0));
}

inline FBox2D BoundButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(214.0, ViewHeight - 45.0), FVector2D(314.0, ViewHeight - 24.0));
}

inline FBox2D FragButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(214.0, ViewHeight - 69.0), FVector2D(314.0, ViewHeight - 48.0));
}

inline FBox2D SmokeButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(214.0, ViewHeight - 93.0), FVector2D(314.0, ViewHeight - 72.0));
}

inline FBox2D SuppressButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(214.0, ViewHeight - 117.0), FVector2D(314.0, ViewHeight - 96.0));
}

inline FBox2D AidButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(214.0, ViewHeight - 141.0), FVector2D(314.0, ViewHeight - 120.0));
}

inline FBox2D AT4ButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(320.0, ViewHeight - 45.0), FVector2D(416.0, ViewHeight - 24.0));
}

inline FBox2D FoxholeButtonBounds(double ViewHeight)
{
    return FBox2D(FVector2D(320.0, ViewHeight - 70.0), FVector2D(416.0, ViewHeight - 49.0));
}

inline FBox2D PostureSectionBounds(double ViewHeight, double PanelOffset)
{
    const double Y = ViewHeight - 135.0 - PanelOffset;
    return FBox2D(FVector2D(17.0, Y), FVector2D(212.0, Y + 40.0));
}

inline FBox2D PostureButtonBounds(double ViewHeight, double PanelOffset, int32 Index)
{
    const double X = 22.0 + Index * 94.0;
    const double Y = ViewHeight - 135.0 - PanelOffset + 15.0;
    return FBox2D(FVector2D(X, Y), FVector2D(X + 90.0, Y + 21.0));
}

inline FBox2D ActionSectionBounds(double ViewHeight, double PanelOffset)
{
    const double Y = ViewHeight - 135.0 - PanelOffset;
    return FBox2D(FVector2D(218.0, Y), FVector2D(416.0, Y + 40.0));
}

inline FBox2D FireAndManeuverButtonBounds(double ViewHeight, double PanelOffset)
{
    const double Y = ViewHeight - 135.0 - PanelOffset + 15.0;
    return FBox2D(FVector2D(223.0, Y), FVector2D(411.0, Y + 21.0));
}

inline FBox2D CommanderSupportButtonBounds(double ViewWidth, int32 Index, double TopY = 36.0)
{
    constexpr double StripW = 640.0;
    constexpr double Pad = 10.0;
    constexpr double Gap = 6.0;
    const double StripX = (ViewWidth - StripW) * 0.5;
    const double BtnW = (StripW - Pad * 2.0 - Gap * 3.0) / 4.0;
    const double X0 = StripX + Pad + Index * (BtnW + Gap);
    return FBox2D(FVector2D(X0, TopY), FVector2D(X0 + BtnW, TopY + 23.0));
}

inline FString FormatTime(double Seconds)
{
    const int32 Rounded = FMath::CeilToInt(FMath::Max(0.0, Seconds));
    return FString::Printf(TEXT("%02d:%02d"), Rounded / 60, Rounded % 60);
}
}
