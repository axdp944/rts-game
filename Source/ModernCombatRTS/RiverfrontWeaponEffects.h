#pragma once

#include "CoreMinimal.h"
#include "RiverfrontCombat.h"

enum class ERiverfrontShotKind : uint8 { Rifle, Automatic, Armor, Grenade };

inline constexpr double RiverfrontAutomaticBeat = 0.058; // Matches the edited firing samples.
inline constexpr double RiverfrontGrenadeFlight = 0.78;

struct FRiverfrontShotEffect
{
    FVector Muzzle;
    FVector Impact;
    double StartsAt;
    ERiverfrontSide Side;
    ERiverfrontShotKind Kind;

    double TravelTime() const
    {
        return Kind == ERiverfrontShotKind::Grenade ? RiverfrontGrenadeFlight : (Kind == ERiverfrontShotKind::Armor ? 0.092 : 0.062);
    }
    double ImpactDuration() const
    {
        return Kind == ERiverfrontShotKind::Grenade ? 0.74 : (Kind == ERiverfrontShotKind::Armor ? 0.48 : 0.24);
    }
    double EndTime() const { return StartsAt + TravelTime() + ImpactDuration(); }
};
