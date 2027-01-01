#pragma once

#include "CoreMinimal.h"
#include "RiverfrontCombat.h"

enum class ERiverfrontShotKind : uint8 { Rifle, Automatic, Sniper, Armor, Grenade, Mortar, HeavyArtillery, RPG, HandGrenade, SmokeGrenade, AT4, Hellfire, HydraRocket };

inline constexpr double RiverfrontAutomaticBeat = 0.058; // Matches the edited firing samples.
inline constexpr double RiverfrontGrenadeFlight = 0.78;
inline constexpr double RiverfrontMortarFlight = 1.70;
inline constexpr double RiverfrontHeavyArtyFlight = 3.20;
inline constexpr double RiverfrontRPGFlight = 0.48;

struct FRiverfrontShotEffect
{
    FVector Muzzle;
    FVector Impact;
    double StartsAt;
    ERiverfrontSide Side;
    ERiverfrontShotKind Kind;
    double CustomTravel = 0.0;
    bool bIsTracer = false;
    bool bSuppressive = false;

    bool HasArc() const
    {
        return Kind == ERiverfrontShotKind::Grenade
            || Kind == ERiverfrontShotKind::Mortar
            || Kind == ERiverfrontShotKind::HeavyArtillery
            || Kind == ERiverfrontShotKind::RPG
            || Kind == ERiverfrontShotKind::HandGrenade
            || Kind == ERiverfrontShotKind::SmokeGrenade
            || Kind == ERiverfrontShotKind::AT4
            || Kind == ERiverfrontShotKind::Hellfire
            || Kind == ERiverfrontShotKind::HydraRocket;
    }
    double TravelTime() const
    {
        if (CustomTravel > 0.0) return CustomTravel;
        if (Kind == ERiverfrontShotKind::HeavyArtillery) return RiverfrontHeavyArtyFlight;
        if (Kind == ERiverfrontShotKind::Mortar) return RiverfrontMortarFlight;
        if (Kind == ERiverfrontShotKind::Grenade) return RiverfrontGrenadeFlight;
        if (Kind == ERiverfrontShotKind::HandGrenade) return RiverfrontHandGrenadeFlight;
        if (Kind == ERiverfrontShotKind::SmokeGrenade) return RiverfrontSmokeGrenadeFlight;
        if (Kind == ERiverfrontShotKind::RPG) return RiverfrontRPGFlight;
        if (Kind == ERiverfrontShotKind::Hellfire) return 0.58;
        if (Kind == ERiverfrontShotKind::HydraRocket) return 0.64;
        if (Kind == ERiverfrontShotKind::Sniper) return 0.22;
        return Kind == ERiverfrontShotKind::Armor ? 0.088 : 0.056;
    }
    double ImpactDuration() const
    {
        if (Kind == ERiverfrontShotKind::Sniper) return 0.45;
        return HasArc() ? 0.0 : (Kind == ERiverfrontShotKind::Armor ? 0.44 : 0.06);
    }
    double EndTime() const { return StartsAt + TravelTime() + ImpactDuration(); }
};
