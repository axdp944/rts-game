#pragma once

#include "CoreMinimal.h"

enum class ERiverfrontContact : uint8 { Hidden, Suspected, Located, Spotted, Lost };

struct FRiverfrontIntelContact
{
    FVector2D LastKnownPos = FVector2D::ZeroVector;
    double LastSeenAt = -100.0;
    ERiverfrontContact State = ERiverfrontContact::Hidden;
    bool bThermal = false;
    bool bMoving = false;
    FVector2D ObservedDirection = FVector2D::ZeroVector;

    enum class EPressure : uint8 { Unknown, UnderFire, LikelyPinned };
    EPressure Pressure = EPressure::Unknown;

    bool HasThermalMemory(double Now) const
    {
        return bThermal && State == ERiverfrontContact::Lost && Now - LastSeenAt <= 5;
    }

    bool IsFresh(double Now) const { return State != ERiverfrontContact::Hidden && Now - LastSeenAt < 60.0; }
    bool CanSuppress(double Now) const { return IsFresh(Now) && State != ERiverfrontContact::Suspected && Now - LastSeenAt < 10.0; }
    double Uncertainty(double Now) const
    {
        const double Initial = State == ERiverfrontContact::Suspected ? 14.0 : State == ERiverfrontContact::Located ? 4.0 : 1.0;
        return Initial + FMath::Max(0.0, Now - LastSeenAt) * (bMoving ? 0.8 : 0.25);
    }
};

struct FRiverfrontObservation
{
    FRiverfrontIntelContact Contact;
    double Progress = 0;
    double HeardAt = -100;
    double LastReportAt = -100;

    bool Observe(double Dt, double Metres, double Range, bool bClear, bool bSmoke, bool bFiring)
    {
        const double Close = bSmoke ? 8.0 : 30.0;
        if (!bClear || Metres > (bSmoke ? Close : FMath::Max(Close, Range)))
        {
            Progress = 0;
            return false;
        }
        const double Seconds = (0.35 + 3.0 * FMath::Square(Metres / FMath::Max(1.0, Range))) * (bFiring ? 0.45 : 1.0);
        Progress = Metres <= Close ? 1.0 : FMath::Min(1.0, Progress + Dt / Seconds);
        return Progress >= 1;
    }
};
