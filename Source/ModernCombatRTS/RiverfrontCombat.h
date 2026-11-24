#pragma once

#include "CoreMinimal.h"

enum class ERiverfrontSide : uint8 { Allied, Opfor };

inline constexpr float RiverfrontGrenadeMinDelay = 10.0f;
inline constexpr float RiverfrontGrenadeMaxDelay = 15.0f;

struct FRiverfrontCombatState
{
    int32 MaxHealth = 100;
    int32 Health = MaxHealth;
    int32 Damage = 9;
    float Range = 32.0f;
    double Interval = 2.55;
    double NextVolley = 0.0;

    bool IsAlive() const { return Health > 0; }
    bool TryVolley(double Now);
    bool ApplyDamage(int32 Amount);
};

bool RiverfrontSegmentHitsBox(FVector2D Start, FVector2D End, const FBox2D& Box);
