#include "RiverfrontCombat.h"

bool FRiverfrontCombatState::TryVolley(double Now)
{
    if (!IsAlive() || Now < NextVolley)
    {
        return false;
    }

    NextVolley = Now + Interval;
    return true;
}

bool FRiverfrontCombatState::ApplyDamage(int32 Amount)
{
    if (!IsAlive() || Amount <= 0)
    {
        return false;
    }

    Health -= FMath::Min(Health, Amount);
    return Health == 0;
}

bool RiverfrontSegmentHitsBox(FVector2D Start, FVector2D End, const FBox2D& Box)
{
    const FVector2D Offset = End - Start;
    double Enter = 0.0;
    double Leave = 1.0;
    for (int32 Axis = 0; Axis < 2; ++Axis)
    {
        if (FMath::IsNearlyZero(Offset[Axis]))
        {
            if (Start[Axis] < Box.Min[Axis] || Start[Axis] > Box.Max[Axis])
            {
                return false;
            }
            continue;
        }

        const double A = (Box.Min[Axis] - Start[Axis]) / Offset[Axis];
        const double B = (Box.Max[Axis] - Start[Axis]) / Offset[Axis];
        Enter = FMath::Max(Enter, FMath::Min(A, B));
        Leave = FMath::Min(Leave, FMath::Max(A, B));
        if (Enter > Leave)
        {
            return false;
        }
    }
    return true;
}

bool RiverfrontIsTerrainLineClear(double OriginZ, double TargetZ, TConstArrayView<double> SampledGroundZ, double ClearanceMargin)
{
    const int32 Count = SampledGroundZ.Num();
    if (Count <= 0)
    {
        return true;
    }
    const double Denom = static_cast<double>(Count + 1);
    for (int32 i = 0; i < Count; ++i)
    {
        const double Alpha = static_cast<double>(i + 1) / Denom;
        const double RayZ = FMath::Lerp(OriginZ, TargetZ, Alpha);
        if (SampledGroundZ[i] > RayZ + ClearanceMargin)
        {
            return false;
        }
    }
    return true;
}

ERiverfrontArmorArc RiverfrontComputeArmorArc(double TargetForwardYawDeg, FVector2D TargetPos, FVector2D SourcePos)
{
    const FVector2D ToSource = SourcePos - TargetPos;
    if (ToSource.IsNearlyZero())
    {
        return ERiverfrontArmorArc::Front;
    }
    const double SourceYaw = FMath::RadiansToDegrees(FMath::Atan2(ToSource.Y, ToSource.X));
    const double Delta = FMath::Abs(FRotator::NormalizeAxis(SourceYaw - TargetForwardYawDeg));
    if (Delta <= 55.0)
    {
        return ERiverfrontArmorArc::Front;
    }
    if (Delta >= 130.0)
    {
        return ERiverfrontArmorArc::Rear;
    }
    return ERiverfrontArmorArc::Flank;
}

float RiverfrontArmorDamageMultiplier(bool bIsHeavyArmor, bool bIsLightArmor, ERiverfrontDamageClass DamageClass, ERiverfrontArmorArc Arc)
{
    if (!bIsHeavyArmor && !bIsLightArmor)
    {
        return 1.0f;
    }
    const int32 ArcIdx = static_cast<int32>(Arc); // 0=Front, 1=Flank, 2=Rear
    const int32 ClassIdx = static_cast<int32>(DamageClass); // 0=SmallArms, 1=Explosive40mm, 2=HeavyAntiArmor
    if (ArcIdx < 0 || ArcIdx > 2 || ClassIdx < 0 || ClassIdx > 2)
    {
        return 1.0f;
    }
    static constexpr float HeavyTable[3][3] = {
        { 0.15f, 0.35f, 0.55f }, // SmallArms
        { 0.45f, 0.85f, 1.25f }, // Explosive40mm
        { 1.00f, 1.50f, 2.00f }, // HeavyAntiArmor
    };
    static constexpr float LightTable[3][3] = {
        { 0.65f, 0.95f, 1.20f }, // SmallArms
        { 0.85f, 1.15f, 1.45f }, // Explosive40mm
        { 1.00f, 1.35f, 1.70f }, // HeavyAntiArmor
    };
    return bIsHeavyArmor ? HeavyTable[ClassIdx][ArcIdx] : LightTable[ClassIdx][ArcIdx];
}

float RiverfrontSniperRangeHitChance(bool bIsAlliedSniper, bool bHasLivingSpotter, double TacticalDistM)
{
    const float SpotterMult = bHasLivingSpotter ? 1.0f : 0.78f;
    if (bIsAlliedSniper)
    {
        // US M40A5 + Leupold spotting scope: very high precision across long standoff ranges
        const float T = FMath::Clamp(static_cast<float>((TacticalDistM - 150.0) / 300.0), 0.0f, 1.0f);
        return FMath::Lerp(0.94f, 0.80f, T) * SpotterMult;
    }
    // Taliban SVD Dragunov + binoculars: significantly reduced precision vs. US sniper team
    const float T = FMath::Clamp(static_cast<float>((TacticalDistM - 150.0) / 250.0), 0.0f, 1.0f);
    return FMath::Lerp(0.38f, 0.18f, T) * SpotterMult;
}

float RiverfrontSniperSuppressionAmount(bool bIsAlliedSniper, bool bHit)
{
    if (bIsAlliedSniper)
    {
        return bHit ? 0.12f : 0.07f;
    }
    // Taliban SVD harassment delivers high suppression pressure on US squads (even on near-misses)
    return bHit ? 0.38f : 0.30f;
}

FRiverfrontFrameTimeStats RiverfrontComputeFrameTimeStats(const TArray<double>& SamplesMs)
{
    FRiverfrontFrameTimeStats Out;
    TArray<double> Valid;
    Valid.Reserve(SamplesMs.Num());
    double Sum = 0.0;
    for (double S : SamplesMs)
    {
        if (FMath::IsFinite(S) && S > 0.0)
        {
            Valid.Add(S);
            Sum += S;
        }
    }
    if (Valid.IsEmpty())
    {
        return Out;
    }
    Valid.Sort();
    const int32 N = Valid.Num();
    Out.SampleCount = N;
    Out.MeanMs = Sum / double(N);
    Out.MaxMs = Valid[N - 1];
    Out.MedianMs = (N % 2 == 1)
        ? Valid[N / 2]
        : 0.5 * (Valid[N / 2 - 1] + Valid[N / 2]);
    const int32 P95Idx = FMath::Clamp(FMath::CeilToInt(0.95 * double(N)) - 1, 0, N - 1);
    Out.P95Ms = Valid[P95Idx];
    return Out;
}
