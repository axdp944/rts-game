#pragma once

#include "CoreMinimal.h"
#include "RiverfrontCombat.h"

enum class ERiverfrontShotKind : uint8 { Rifle, Automatic, Armor, Grenade, Mortar };

inline constexpr double RiverfrontAutomaticBeat = 0.058; // Matches the edited firing samples.
inline constexpr double RiverfrontGrenadeFlight = 0.78;
inline constexpr double RiverfrontMortarFlight = 1.70;

struct FRiverfrontShotEffect
{
    FVector Muzzle;
    FVector Impact;
    double StartsAt;
    ERiverfrontSide Side;
    ERiverfrontShotKind Kind;

    bool HasArc() const { return Kind == ERiverfrontShotKind::Grenade || Kind == ERiverfrontShotKind::Mortar; }
    double TravelTime() const
    {
        return Kind == ERiverfrontShotKind::Mortar ? RiverfrontMortarFlight :
            (Kind == ERiverfrontShotKind::Grenade ? RiverfrontGrenadeFlight : (Kind == ERiverfrontShotKind::Armor ? 0.092 : 0.062));
    }
    double ImpactDuration() const
    {
        return HasArc() ? 0.0 : (Kind == ERiverfrontShotKind::Armor ? 0.48 : 0.24);
    }
    double EndTime() const { return StartsAt + TravelTime() + ImpactDuration(); }
};
