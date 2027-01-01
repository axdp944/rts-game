#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// True decimal MGRS-style tactical grid:
// - 4-digit grid ("EE NN", e.g. "14 12"): one 50m x 50m Major Grid Square [EE..EE+1) x [NN..NN+1).
//   Infantry moving to a 4-digit grid resolve spoken terrain context ("treeline", "house", "wall",
//   "high ground", etc.) or choose the optimal cover/tactical position inside that major square.
// - 6-digit grid ("EEd NNd", e.g. "143 128"): one 5m x 5m Minor Grid Square (10x10 inside EE NN),
//   targeting that exact pinpoint minor grid mark (ideal for mortars/artillery or exact positioning).

inline constexpr int32 RiverfrontGridOriginMajorEasting = 10;  // SW corner = major line 10 (6-digit 100)
inline constexpr int32 RiverfrontGridOriginMajorNorthing = 10; // SW corner = major line 10 (6-digit 100)
inline constexpr double RiverfrontGridMajorSizeM = 50.0;       // 4-digit major square = 50m x 50m
inline constexpr double RiverfrontGridMinorSizeM = 5.0;        // 6-digit minor square = 5m x 5m (10x10 per major)
inline constexpr int32 RiverfrontVoiceRxPort = 17771;          // UE5 listens for parsed voice orders on 127.0.0.1:17771
inline constexpr int32 RiverfrontVoiceTxPort = 17772;          // UE5 sends PTT_START / PTT_STOP / PING to 127.0.0.1:17772

enum class ERiverfrontGridOverlayMode : uint8
{
    MajorOnly,
    MajorAndMinor,
    HoverOnly,
    Off
};

enum class ERiverfrontGridFeature : uint8
{
    None,       // Optimal tactical position (cover, concealment, high ground) inside major square
    Treeline,   // Woods / treeline / tree trunks
    House,      // Building / house / compound
    Wall,       // Stone/Jersey wall / sandbags / hesco
    Rock,       // Boulders / rubble
    Brush,      // Brush / tall grass / cornfield concealment
    HighGround, // Ridge / hilltop / highest elevation
    Foxhole,    // Foxhole / pit
    Road,       // Paved road / compound path
    Cover       // Any hard cover / wreck
};

enum class ERiverfrontVoiceAction : uint8
{
    Unknown,
    Move,
    TakeAndHold,
    Assault,
    Bound,
    StealthMove,
    Withdraw,
    Suppress,
    Smoke,
    Halt,
    HoldPosition,
    Posture,
    MortarArea,
    MortarTargeted,
    MortarFireForEffect, // Proceed with FFE on Redleg spotting target (no adjustment)
    MortarAdjust,        // OT-line Left/Right/Add/Drop (in 100s) or grid adjustment for Redleg
    MortarDeploy,
    MortarUndeploy,
    ArtilleryFire,       // Off-map 155mm heavy artillery ("Steel Rain") — 2 spotting -> adjust/FFE -> 6 + 6 barrages
    ArtilleryFireForEffect, // Proceed with FFE on Steel Rain spotting target (no adjustment)
    ArtilleryAdjust,     // OT-line Left/Right/Add/Drop (in 100s) or grid correction for Steel Rain
    ArtilleryCancel,     // Check fire / abort off-map artillery mission
    FormTaskForce,       // Create/rename a named Task Force bound to a Ctrl+1..9 slot
    DisbandTaskForce,    // Dissolve a named Task Force
    Batch,               // Multi-unit coordinated orders (commander compound/task-force order or Squad Cortex)
    RadioCaption,        // Synchronized live AI radio speaker + caption bar
    Status               // Heartbeat / mic / error feedback from daemon
};

enum class ERiverfrontTargetPriority : uint8
{
    Any,
    Heavy,
    Infantry,
    Sniper
};

struct FRiverfrontTacticalConstraints
{
    double LeashRadiusM = 28.0;     // Max local LOS/flank micro-shift radius around OrderedHoldAnchor (0 = strict hold)
    double PullbackThreatM = 0.0;   // If >0 and known hostile closes inside this radius, auto-peel back at 0ms GPU cost
    bool bAllowLocalFlank = true;   // Authorizes local angle-seeking / flanking micro-shifts within LeashRadiusM
    bool bAllowAutoOrdnance = true; // Authorizes autonomous M18 smoke, M67 frag, and M136 AT4 use
    ERiverfrontTargetPriority TargetPriority = ERiverfrontTargetPriority::Any;
    FString DoctrineName;           // Compact doctrine tag (e.g. "overwatch", "flank_free", "fix_suppress", "hold_strict")
};

struct FRiverfrontVoiceOrder
{
    ERiverfrontVoiceAction Action = ERiverfrontVoiceAction::Unknown;
    ERiverfrontGridFeature Feature = ERiverfrontGridFeature::None;
    FString Callsign;          // Empty = currently selected unit(s); "ALL" = all allied ground squads; or Task Force callsign
    FString GridRaw;           // Normalized 4-digit ("1412") or 6-digit ("143128") string
    FString PostureName;       // Optional posture ("defensive", "tactical", "aggressive", "stealth")
    FString MissionSummary;    // Optional concise mission label for Task Force HUD & follow-up triggers
    FString TaskForceCallsign; // Optional Task Force owning this batch/order (e.g. "DELTA 4")
    int32 TaskForceSlot = 0;   // Optional 1..9 slot for FormTaskForce / DisbandTaskForce
    TArray<FString> MemberCallsigns; // Optional explicit member callsigns for FormTaskForce ("ALPHA 1", "MORTAR 1")
    FString Transcript;        // Raw STT transcript for HUD banner
    FString ErrorMessage;      // Non-empty if daemon reported mic/STT error or unrecognized order
    FString RadioCaption;      // Spoken radio caption for live AI radio subtitle bar
    FString RadioChannel;      // Optional Task Force radio channel owning this transmission (e.g. "DELTA 1", empty = CMD NET)
    FString RadioNetTag;       // Optional net badge ("CMD" or "TF")
    FString AmmoType = TEXT("HE"); // Artillery shell type (default HE)
    int32 ShiftRight100 = 0;   // Signed OT lateral adjustment in 100-unit steps (+Right, -Left); 100 = 1 minor grid (5m)
    int32 ShiftAdd100 = 0;     // Signed OT range adjustment in 100-unit steps (+Add, -Drop); 100 = 1 minor grid (5m)
    bool bHasOTShift = false;
    double RadioDuration = 5.5;
    int32 PrecisionM = 0;      // 50 for 4-digit major square, 5 for 6-digit minor square
    bool bHasGrid = false;
    bool bRadioUrgent = false;
    bool bSkipReadback = false;
    bool bFromAutonomy = false;
    bool bHasDynamicDialogue = false;
    bool bDynamicDialogue = false;
    bool bHasConstraints = false;
    FRiverfrontTacticalConstraints Constraints;
    TArray<FRiverfrontVoiceOrder> BatchOrders;
};

namespace RiverfrontGrid
{
inline FString WorldToGrid6(FVector2D WorldPos, const FBox2D& Bounds)
{
    const double Dx = FMath::Max(0.0, WorldPos.X - Bounds.Min.X);
    const double Dy = FMath::Max(0.0, WorldPos.Y - Bounds.Min.Y);
    const int32 EastMinor = FMath::Clamp(
        RiverfrontGridOriginMajorEasting * 10 + FMath::FloorToInt(Dx / RiverfrontGridMinorSizeM), 0, 999);
    const int32 NorthMinor = FMath::Clamp(
        RiverfrontGridOriginMajorNorthing * 10 + FMath::FloorToInt(Dy / RiverfrontGridMinorSizeM), 0, 999);
    return FString::Printf(TEXT("%03d %03d"), EastMinor, NorthMinor);
}

inline FString WorldToGrid4(FVector2D WorldPos, const FBox2D& Bounds)
{
    const double Dx = FMath::Max(0.0, WorldPos.X - Bounds.Min.X);
    const double Dy = FMath::Max(0.0, WorldPos.Y - Bounds.Min.Y);
    const int32 EastMajor = FMath::Clamp(
        RiverfrontGridOriginMajorEasting + FMath::FloorToInt(Dx / RiverfrontGridMajorSizeM), 0, 99);
    const int32 NorthMajor = FMath::Clamp(
        RiverfrontGridOriginMajorNorthing + FMath::FloorToInt(Dy / RiverfrontGridMajorSizeM), 0, 99);
    return FString::Printf(TEXT("%02d %02d"), EastMajor, NorthMajor);
}

inline FString FormatGridDisplay(const FString& RawDigits)
{
    FString Digits;
    for (TCHAR Ch : RawDigits)
    {
        if (FChar::IsDigit(Ch)) Digits.AppendChar(Ch);
    }
    if (Digits.Len() == 4)
    {
        return FString::Printf(TEXT("AB %s %s"), *Digits.Left(2), *Digits.Right(2));
    }
    if (Digits.Len() == 6)
    {
        return FString::Printf(TEXT("AB %s %s"), *Digits.Left(3), *Digits.Right(3));
    }
    return RawDigits;
}

inline const TCHAR* FeatureLabel(ERiverfrontGridFeature Feature)
{
    switch (Feature)
    {
    case ERiverfrontGridFeature::Treeline:   return TEXT("TREELINE");
    case ERiverfrontGridFeature::House:      return TEXT("HOUSE");
    case ERiverfrontGridFeature::Wall:       return TEXT("WALL");
    case ERiverfrontGridFeature::Rock:       return TEXT("ROCKS");
    case ERiverfrontGridFeature::Brush:      return TEXT("BRUSH");
    case ERiverfrontGridFeature::HighGround: return TEXT("HIGH GROUND");
    case ERiverfrontGridFeature::Foxhole:    return TEXT("FOXHOLE");
    case ERiverfrontGridFeature::Road:       return TEXT("ROAD");
    case ERiverfrontGridFeature::Cover:      return TEXT("COVER");
    default:                                 return TEXT("OPTIMAL COVER");
    }
}

inline ERiverfrontTargetPriority ParseTargetPriorityName(const FString& Name)
{
    const FString Lower = Name.TrimStartAndEnd().ToLower();
    if (Lower == TEXT("heavy") || Lower == TEXT("armor") || Lower == TEXT("hvt")) return ERiverfrontTargetPriority::Heavy;
    if (Lower == TEXT("infantry") || Lower == TEXT("troops")) return ERiverfrontTargetPriority::Infantry;
    if (Lower == TEXT("sniper")) return ERiverfrontTargetPriority::Sniper;
    return ERiverfrontTargetPriority::Any;
}

inline ERiverfrontGridFeature ParseGridFeatureName(const FString& Name)
{
    const FString Lower = Name.TrimStartAndEnd().ToLower();
    if (Lower == TEXT("treeline") || Lower == TEXT("trees") || Lower == TEXT("woods")) return ERiverfrontGridFeature::Treeline;
    if (Lower == TEXT("house") || Lower == TEXT("building") || Lower == TEXT("compound")) return ERiverfrontGridFeature::House;
    if (Lower == TEXT("wall") || Lower == TEXT("sandbags")) return ERiverfrontGridFeature::Wall;
    if (Lower == TEXT("rock") || Lower == TEXT("rocks") || Lower == TEXT("boulder")) return ERiverfrontGridFeature::Rock;
    if (Lower == TEXT("brush") || Lower == TEXT("grass") || Lower == TEXT("concealment")) return ERiverfrontGridFeature::Brush;
    if (Lower == TEXT("high_ground") || Lower == TEXT("hill") || Lower == TEXT("ridge")) return ERiverfrontGridFeature::HighGround;
    if (Lower == TEXT("foxhole") || Lower == TEXT("trench")) return ERiverfrontGridFeature::Foxhole;
    if (Lower == TEXT("road") || Lower == TEXT("street")) return ERiverfrontGridFeature::Road;
    if (Lower == TEXT("cover")) return ERiverfrontGridFeature::Cover;
    return ERiverfrontGridFeature::None;
}

inline bool GridToBoundsAndCenter(const FString& RawGrid, const FBox2D& PlayableBounds,
    FBox2D& OutCellBounds, FVector2D& OutCenter, int32& OutPrecisionM)
{
    FString Cleaned = RawGrid.TrimStartAndEnd().ToUpper();
    if (Cleaned.StartsWith(TEXT("GRID")))
    {
        Cleaned.RightChopInline(4);
        Cleaned.TrimStartAndEndInline();
    }
    // Strip optional 2-letter MGRS 100 km square designator (e.g. "AB 14 12" or "AB143128")
    if (Cleaned.Len() >= 2 && FChar::IsAlpha(Cleaned[0]) && FChar::IsAlpha(Cleaned[1]))
    {
        Cleaned.RightChopInline(2);
    }
    FString Digits;
    for (TCHAR Ch : Cleaned)
    {
        if (FChar::IsDigit(Ch))
        {
            Digits.AppendChar(Ch);
        }
        else if (Ch != TEXT(' ') && Ch != TEXT('-') && Ch != TEXT(',') && Ch != TEXT('.'))
        {
            return false;
        }
    }

    FVector2D CellMin = FVector2D::ZeroVector;
    double CellSizeM = 0.0;
    if (Digits.Len() == 4)
    {
        const int32 E2 = FCString::Atoi(*Digits.Left(2));
        const int32 N2 = FCString::Atoi(*Digits.Right(2));
        CellMin.X = PlayableBounds.Min.X + static_cast<double>(E2 - RiverfrontGridOriginMajorEasting) * RiverfrontGridMajorSizeM;
        CellMin.Y = PlayableBounds.Min.Y + static_cast<double>(N2 - RiverfrontGridOriginMajorNorthing) * RiverfrontGridMajorSizeM;
        CellSizeM = RiverfrontGridMajorSizeM;
        OutPrecisionM = static_cast<int32>(RiverfrontGridMajorSizeM);
    }
    else if (Digits.Len() == 6)
    {
        const int32 E3 = FCString::Atoi(*Digits.Left(3));
        const int32 N3 = FCString::Atoi(*Digits.Right(3));
        CellMin.X = PlayableBounds.Min.X + static_cast<double>(E3 - RiverfrontGridOriginMajorEasting * 10) * RiverfrontGridMinorSizeM;
        CellMin.Y = PlayableBounds.Min.Y + static_cast<double>(N3 - RiverfrontGridOriginMajorNorthing * 10) * RiverfrontGridMinorSizeM;
        CellSizeM = RiverfrontGridMinorSizeM;
        OutPrecisionM = static_cast<int32>(RiverfrontGridMinorSizeM);
    }
    else
    {
        return false;
    }

    const FBox2D RawCell(CellMin, CellMin + FVector2D(CellSizeM, CellSizeM));
    if (!PlayableBounds.Intersect(RawCell))
    {
        return false;
    }
    // Clip partial edge cells cleanly inside PlayableBounds (with 1.5m inset margin)
    const FBox2D Clipped(
        FVector2D(FMath::Max(RawCell.Min.X, PlayableBounds.Min.X + 1.0), FMath::Max(RawCell.Min.Y, PlayableBounds.Min.Y + 1.0)),
        FVector2D(FMath::Min(RawCell.Max.X, PlayableBounds.Max.X - 1.0), FMath::Min(RawCell.Max.Y, PlayableBounds.Max.Y - 1.0)));
    if (Clipped.Min.X > Clipped.Max.X || Clipped.Min.Y > Clipped.Max.Y)
    {
        return false;
    }
    OutCellBounds = Clipped;
    OutCenter = Clipped.GetCenter();
    return true;
}

inline bool GridToWorld(const FString& RawGrid, const FBox2D& Bounds, FVector2D& OutWorldPos, int32& OutPrecisionM)
{
    FBox2D UnusedCell;
    return GridToBoundsAndCenter(RawGrid, Bounds, UnusedCell, OutWorldPos, OutPrecisionM);
}

inline FVector2D ApplyObserverTargetCorrection(
    FVector2D ObserverPos, FVector2D ReferenceTargetPos,
    int32 RightDelta100, int32 AddDelta100, const FBox2D& PlayableBounds)
{
    FVector2D Forward = (ReferenceTargetPos - ObserverPos).GetSafeNormal();
    if (Forward.IsNearlyZero())
    {
        Forward = FVector2D(1.0, 0.0);
    }
    // Unreal Engine Z-up left-handed coordinates: +90 deg CW around +Z is the observer's Right = (-Forward.Y, Forward.X)
    const FVector2D Right(-Forward.Y, Forward.X);
    const double LateralM = (static_cast<double>(RightDelta100) / 100.0) * RiverfrontGridMinorSizeM;
    const double RangeM = (static_cast<double>(AddDelta100) / 100.0) * RiverfrontGridMinorSizeM;
    FVector2D Adjusted = ReferenceTargetPos + Right * LateralM + Forward * RangeM;
    Adjusted.X = FMath::Clamp(Adjusted.X, PlayableBounds.Min.X + 1.0, PlayableBounds.Max.X - 1.0);
    Adjusted.Y = FMath::Clamp(Adjusted.Y, PlayableBounds.Min.Y + 1.0, PlayableBounds.Max.Y - 1.0);
    return Adjusted;
}

inline FBox2D SnapBoxToMinorGrid(FVector2D PointA, FVector2D PointB, const FBox2D& PlayableBounds)
{
    const FVector2D RawMin(FMath::Min(PointA.X, PointB.X), FMath::Min(PointA.Y, PointB.Y));
    const FVector2D RawMax(FMath::Max(PointA.X, PointB.X), FMath::Max(PointA.Y, PointB.Y));
    const int32 MinIx = FMath::Max(0, FMath::FloorToInt((RawMin.X - PlayableBounds.Min.X) / RiverfrontGridMinorSizeM));
    const int32 MinIy = FMath::Max(0, FMath::FloorToInt((RawMin.Y - PlayableBounds.Min.Y) / RiverfrontGridMinorSizeM));
    const int32 MaxIx = FMath::Max(MinIx + 1, FMath::FloorToInt((RawMax.X - PlayableBounds.Min.X) / RiverfrontGridMinorSizeM) + 1);
    const int32 MaxIy = FMath::Max(MinIy + 1, FMath::FloorToInt((RawMax.Y - PlayableBounds.Min.Y) / RiverfrontGridMinorSizeM) + 1);
    const FVector2D SnappedMin(
        FMath::Clamp(PlayableBounds.Min.X + MinIx * RiverfrontGridMinorSizeM, PlayableBounds.Min.X, PlayableBounds.Max.X - RiverfrontGridMinorSizeM),
        FMath::Clamp(PlayableBounds.Min.Y + MinIy * RiverfrontGridMinorSizeM, PlayableBounds.Min.Y, PlayableBounds.Max.Y - RiverfrontGridMinorSizeM));
    const FVector2D SnappedMax(
        FMath::Clamp(PlayableBounds.Min.X + MaxIx * RiverfrontGridMinorSizeM, SnappedMin.X + RiverfrontGridMinorSizeM, PlayableBounds.Max.X),
        FMath::Clamp(PlayableBounds.Min.Y + MaxIy * RiverfrontGridMinorSizeM, SnappedMin.Y + RiverfrontGridMinorSizeM, PlayableBounds.Max.Y));
    return FBox2D(SnappedMin, SnappedMax);
}

inline FString DefaultTaskForceCallsign(int32 Slot)
{
    static const TCHAR* Defaults[9] = {
        TEXT("DELTA 1"), TEXT("ECHO 2"), TEXT("FOXTROT 3"),
        TEXT("DELTA 4"), TEXT("GOLF 5"), TEXT("HOTEL 6"),
        TEXT("KILO 7"), TEXT("LIMA 8"), TEXT("SIERRA 9")
    };
    const int32 Idx = FMath::Clamp(Slot - 1, 0, 8);
    return FString(Defaults[Idx]);
}

inline ERiverfrontVoiceAction ParseVoiceActionName(const FString& Name)
{
    const FString Lower = Name.TrimStartAndEnd().ToLower();
    if (Lower == TEXT("move")) return ERiverfrontVoiceAction::Move;
    if (Lower == TEXT("take_and_hold")) return ERiverfrontVoiceAction::TakeAndHold;
    if (Lower == TEXT("assault")) return ERiverfrontVoiceAction::Assault;
    if (Lower == TEXT("bound")) return ERiverfrontVoiceAction::Bound;
    if (Lower == TEXT("stealth_move")) return ERiverfrontVoiceAction::StealthMove;
    if (Lower == TEXT("withdraw")) return ERiverfrontVoiceAction::Withdraw;
    if (Lower == TEXT("suppress")) return ERiverfrontVoiceAction::Suppress;
    if (Lower == TEXT("smoke")) return ERiverfrontVoiceAction::Smoke;
    if (Lower == TEXT("halt")) return ERiverfrontVoiceAction::Halt;
    if (Lower == TEXT("hold_position")) return ERiverfrontVoiceAction::HoldPosition;
    if (Lower == TEXT("posture")) return ERiverfrontVoiceAction::Posture;
    if (Lower == TEXT("mortar_area")) return ERiverfrontVoiceAction::MortarArea;
    if (Lower == TEXT("mortar_targeted")) return ERiverfrontVoiceAction::MortarTargeted;
    if (Lower == TEXT("mortar_ffe") || Lower == TEXT("mortar_fire_for_effect")) return ERiverfrontVoiceAction::MortarFireForEffect;
    if (Lower == TEXT("mortar_adjust")) return ERiverfrontVoiceAction::MortarAdjust;
    if (Lower == TEXT("mortar_deploy")) return ERiverfrontVoiceAction::MortarDeploy;
    if (Lower == TEXT("mortar_undeploy")) return ERiverfrontVoiceAction::MortarUndeploy;
    if (Lower == TEXT("artillery_fire")) return ERiverfrontVoiceAction::ArtilleryFire;
    if (Lower == TEXT("artillery_ffe") || Lower == TEXT("artillery_fire_for_effect")) return ERiverfrontVoiceAction::ArtilleryFireForEffect;
    if (Lower == TEXT("artillery_adjust")) return ERiverfrontVoiceAction::ArtilleryAdjust;
    if (Lower == TEXT("artillery_cancel")) return ERiverfrontVoiceAction::ArtilleryCancel;
    if (Lower == TEXT("form_task_force")) return ERiverfrontVoiceAction::FormTaskForce;
    if (Lower == TEXT("disband_task_force")) return ERiverfrontVoiceAction::DisbandTaskForce;
    if (Lower == TEXT("batch")) return ERiverfrontVoiceAction::Batch;
    if (Lower == TEXT("radio_caption")) return ERiverfrontVoiceAction::RadioCaption;
    if (Lower == TEXT("status")) return ERiverfrontVoiceAction::Status;
    return ERiverfrontVoiceAction::Unknown;
}

inline void ParseVoiceOrderObject(const TSharedPtr<FJsonObject>& Obj, FRiverfrontVoiceOrder& OutOrder)
{
    OutOrder = {};
    if (!Obj.IsValid())
    {
        return;
    }
    FString ActionStr;
    Obj->TryGetStringField(TEXT("action"), ActionStr);
    OutOrder.Action = ParseVoiceActionName(ActionStr);
    Obj->TryGetStringField(TEXT("callsign"), OutOrder.Callsign);
    OutOrder.Callsign.TrimStartAndEndInline();
    if (Obj->TryGetStringField(TEXT("grid"), OutOrder.GridRaw))
    {
        OutOrder.GridRaw.TrimStartAndEndInline();
        OutOrder.bHasGrid = !OutOrder.GridRaw.IsEmpty();
    }
    FString FeatureStr;
    if (Obj->TryGetStringField(TEXT("feature"), FeatureStr))
    {
        OutOrder.Feature = ParseGridFeatureName(FeatureStr);
    }
    Obj->TryGetStringField(TEXT("posture"), OutOrder.PostureName);
    Obj->TryGetStringField(TEXT("mission"), OutOrder.MissionSummary);
    Obj->TryGetStringField(TEXT("task_force"), OutOrder.TaskForceCallsign);
    OutOrder.TaskForceCallsign.TrimStartAndEndInline();
    int32 SlotNum = 0;
    if (Obj->TryGetNumberField(TEXT("slot"), SlotNum))
    {
        OutOrder.TaskForceSlot = FMath::Clamp(SlotNum, 0, 9);
    }
    const TArray<TSharedPtr<FJsonValue>>* MembersArr = nullptr;
    if (Obj->TryGetArrayField(TEXT("members"), MembersArr) && MembersArr)
    {
        for (const TSharedPtr<FJsonValue>& Val : *MembersArr)
        {
            FString MStr;
            if (Val.IsValid() && Val->TryGetString(MStr) && !MStr.TrimStartAndEnd().IsEmpty())
            {
                OutOrder.MemberCallsigns.Add(MStr.TrimStartAndEnd());
            }
        }
    }
    Obj->TryGetStringField(TEXT("transcript"), OutOrder.Transcript);
    Obj->TryGetStringField(TEXT("error"), OutOrder.ErrorMessage);
    Obj->TryGetStringField(TEXT("caption"), OutOrder.RadioCaption);
    Obj->TryGetStringField(TEXT("channel"), OutOrder.RadioChannel);
    OutOrder.RadioChannel.TrimStartAndEndInline();
    Obj->TryGetStringField(TEXT("net"), OutOrder.RadioNetTag);
    OutOrder.RadioNetTag.TrimStartAndEndInline();
    FString DoctrineStr;
    if (Obj->TryGetStringField(TEXT("doctrine"), DoctrineStr) && !DoctrineStr.TrimStartAndEnd().IsEmpty())
    {
        OutOrder.Constraints.DoctrineName = DoctrineStr.TrimStartAndEnd().ToLower();
        OutOrder.bHasConstraints = true;
    }
    double LeashM = 0.0;
    if (Obj->TryGetNumberField(TEXT("leash_m"), LeashM) && FMath::IsFinite(LeashM))
    {
        OutOrder.Constraints.LeashRadiusM = FMath::Clamp(LeashM, 0.0, 65.0);
        OutOrder.bHasConstraints = true;
    }
    double PullbackM = 0.0;
    if (Obj->TryGetNumberField(TEXT("pullback_m"), PullbackM) && FMath::IsFinite(PullbackM))
    {
        OutOrder.Constraints.PullbackThreatM = FMath::Clamp(PullbackM, 0.0, 180.0);
        OutOrder.bHasConstraints = true;
    }
    bool bAllowFlank = true;
    if (Obj->TryGetBoolField(TEXT("allow_flank"), bAllowFlank))
    {
        OutOrder.Constraints.bAllowLocalFlank = bAllowFlank;
        OutOrder.bHasConstraints = true;
    }
    bool bAllowOrd = true;
    if (Obj->TryGetBoolField(TEXT("allow_ordnance"), bAllowOrd))
    {
        OutOrder.Constraints.bAllowAutoOrdnance = bAllowOrd;
        OutOrder.bHasConstraints = true;
    }
    FString PrioStr;
    if (Obj->TryGetStringField(TEXT("priority"), PrioStr) && !PrioStr.TrimStartAndEnd().IsEmpty())
    {
        OutOrder.Constraints.TargetPriority = ParseTargetPriorityName(PrioStr);
        OutOrder.bHasConstraints = true;
    }
    FString AmmoStr;
    if (Obj->TryGetStringField(TEXT("ammo"), AmmoStr) && !AmmoStr.TrimStartAndEnd().IsEmpty())
    {
        OutOrder.AmmoType = AmmoStr.TrimStartAndEnd().ToUpper();
    }
    int32 ShiftR = 0;
    int32 ShiftA = 0;
    const bool bGotR = Obj->TryGetNumberField(TEXT("shift_right"), ShiftR);
    const bool bGotA = Obj->TryGetNumberField(TEXT("shift_add"), ShiftA);
    if (bGotR || bGotA)
    {
        OutOrder.ShiftRight100 = ShiftR;
        OutOrder.ShiftAdd100 = ShiftA;
        OutOrder.bHasOTShift = (ShiftR != 0 || ShiftA != 0);
    }
    double Dur = 5.5;
    if (Obj->TryGetNumberField(TEXT("duration"), Dur))
    {
        OutOrder.RadioDuration = FMath::Clamp(Dur, 2.0, 14.0);
    }
    Obj->TryGetBoolField(TEXT("urgent"), OutOrder.bRadioUrgent);
    Obj->TryGetBoolField(TEXT("skip_readback"), OutOrder.bSkipReadback);
    bool bDynDlg = false;
    if (Obj->TryGetBoolField(TEXT("dynamic_dialogue"), bDynDlg))
    {
        OutOrder.bHasDynamicDialogue = true;
        OutOrder.bDynamicDialogue = bDynDlg;
    }
    FString SourceStr;
    if (Obj->TryGetStringField(TEXT("source"), SourceStr))
    {
        OutOrder.bFromAutonomy = SourceStr.Equals(TEXT("autonomy"), ESearchCase::IgnoreCase);
    }
    int32 Prec = 0;
    if (Obj->TryGetNumberField(TEXT("precision_m"), Prec))
    {
        OutOrder.PrecisionM = Prec;
    }
}

inline bool ParseVoiceCommandJson(const FString& JsonText, FRiverfrontVoiceOrder& OutOrder)
{
    OutOrder = {};
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
    {
        return false;
    }
    ParseVoiceOrderObject(Root, OutOrder);
    if (OutOrder.Action == ERiverfrontVoiceAction::Batch)
    {
        const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
        if (Root->TryGetArrayField(TEXT("orders"), Arr) && Arr)
        {
            for (const TSharedPtr<FJsonValue>& Val : *Arr)
            {
                const TSharedPtr<FJsonObject> ChildObj = Val.IsValid() ? Val->AsObject() : nullptr;
                if (!ChildObj.IsValid()) continue;
                FRiverfrontVoiceOrder Child;
                ParseVoiceOrderObject(ChildObj, Child);
                Child.bFromAutonomy = OutOrder.bFromAutonomy;
                Child.bSkipReadback = OutOrder.bSkipReadback;
                if (Child.TaskForceCallsign.IsEmpty()) Child.TaskForceCallsign = OutOrder.TaskForceCallsign;
                if (Child.Transcript.IsEmpty()) Child.Transcript = OutOrder.Transcript;
                if (Child.Action != ERiverfrontVoiceAction::Unknown && Child.Action != ERiverfrontVoiceAction::Batch)
                {
                    OutOrder.BatchOrders.Add(MoveTemp(Child));
                }
            }
        }
    }
    return OutOrder.Action != ERiverfrontVoiceAction::Unknown || !OutOrder.ErrorMessage.IsEmpty();
}
}
