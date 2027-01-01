#pragma once

#include "CoreMinimal.h"
#include "RiverfrontCombat.h"
#include "RiverfrontUnit.h"

struct FRiverfrontUnitSpec
{
    ERiverfrontUnitType Type;
    ERiverfrontSide Side;
    int32 MaxHealth;
    int32 Damage;
    float Range;
    double Interval;
    double InitialYawDeg;
    int32 FragSupply;
    int32 SmokeSupply;
    int32 AT4Supply;
    bool bIsVehicle;
    bool bIsAir;
    const TCHAR* RoleLabel;
};

inline constexpr FRiverfrontUnitSpec RiverfrontUnitSpecs[] = {
    { ERiverfrontUnitType::Infantry,  ERiverfrontSide::Allied, 125, 10,  RiverfrontAlliedRifleRange, 1.75, -12.0, RiverfrontUSFragSupply,    RiverfrontUSSmokeSupply,    RiverfrontUSAT4Supply, false, false, TEXT("US Rifle Squad") },
    { ERiverfrontUnitType::Infantry,  ERiverfrontSide::Opfor,   68,  7,  RiverfrontOpforRifleRange, 1.85, -12.0, RiverfrontOpforFragSupply, RiverfrontOpforSmokeSupply, 0,                     false, false, TEXT("OPFOR Infantry Cell") },
    { ERiverfrontUnitType::Armor,     ERiverfrontSide::Allied, 160, 20,  340.0f, 2.15,  12.0, 0, 0, 0, true,  false, TEXT("Armored Fighting Vehicle") },
    { ERiverfrontUnitType::Humvee,    ERiverfrontSide::Allied,  88,  6, 1000.0f, 4.20,  12.0, 0, 0, 0, true,  false, TEXT("Mk 19 Humvee") },
    { ERiverfrontUnitType::Mortar,    ERiverfrontSide::Allied,  76,  0, 1000.0f, 1.85, -12.0, 0, 0, 0, false, false, TEXT("M224 Light Mortar Section") },
    { ERiverfrontUnitType::BlackHawk, ERiverfrontSide::Allied, 105,  8,  225.0f, 1.45,  12.0, 0, 0, 0, true,  true,  TEXT("UH-60 Black Hawk") },
    { ERiverfrontUnitType::Apache,    ERiverfrontSide::Allied, 210, 12,  300.0f, 2.00,  12.0, 0, 0, 0, true,  true,  TEXT("AH-64 Apache") },
    { ERiverfrontUnitType::DShK,      ERiverfrontSide::Opfor,   60,  8,  300.0f, 1.60, 180.0, 0, 0, 0, false, false, TEXT("DShK HMG Position") },
    { ERiverfrontUnitType::Technical,  ERiverfrontSide::Allied, RiverfrontTechnicalMaxHealth, RiverfrontTechnicalDamage, RiverfrontTechnicalRange, RiverfrontTechnicalInterval,   0.0, 0, 0, 0, true, false, TEXT("Armed Technical") },
    { ERiverfrontUnitType::Technical,  ERiverfrontSide::Opfor,  RiverfrontTechnicalMaxHealth, RiverfrontTechnicalDamage, RiverfrontTechnicalRange, RiverfrontTechnicalInterval, 180.0, 0, 0, 0, true, false, TEXT("Taliban Technical") },
    { ERiverfrontUnitType::SniperTeam, ERiverfrontSide::Allied, RiverfrontUSSniperMaxHealth,    RiverfrontUSSniperDamage,    RiverfrontUSSniperRange,    RiverfrontUSSniperInterval,    -12.0, 0, 1, 0, false, false, TEXT("US Sniper Team") },
    { ERiverfrontUnitType::SniperTeam, ERiverfrontSide::Opfor,  RiverfrontOpforSniperMaxHealth, RiverfrontOpforSniperDamage, RiverfrontOpforSniperRange, RiverfrontOpforSniperInterval, 180.0, 0, 1, 0, false, false, TEXT("Taliban Sniper Team") },
    { ERiverfrontUnitType::TaskForceCommander, ERiverfrontSide::Allied, 84, 6, RiverfrontAlliedRifleRange, 1.95, -12.0, 2, 2, 0, false, false, TEXT("Task Force Commander (HQ + JTAC)") },
};

inline const FRiverfrontUnitSpec& GetRiverfrontUnitSpec(ERiverfrontUnitType Type, ERiverfrontSide Side)
{
    for (const FRiverfrontUnitSpec& Spec : RiverfrontUnitSpecs)
    {
        if (Spec.Type == Type && Spec.Side == Side)
        {
            return Spec;
        }
    }
    for (const FRiverfrontUnitSpec& Spec : RiverfrontUnitSpecs)
    {
        if (Spec.Type == Type)
        {
            return Spec;
        }
    }
    checkf(false, TEXT("Missing FRiverfrontUnitSpec for type=%d side=%d"), static_cast<int32>(Type), static_cast<int32>(Side));
    return RiverfrontUnitSpecs[0];
}
