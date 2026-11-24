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
