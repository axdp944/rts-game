#pragma once

#include "CoreMinimal.h"

enum class ERiverfrontSide : uint8 { Allied, Opfor };
enum class ERiverfrontDamageClass : uint8 { SmallArms, Explosive40mm, HeavyAntiArmor };
enum class ERiverfrontArmorArc : uint8 { Front, Flank, Rear };

// Ground coordinates and landscape heights are metres. Unreal transforms use centimetres.
inline constexpr double RiverfrontTacticalMetresPerUnit = 1.0;
inline constexpr double Riverfront40mmMinRange = 40.0;
inline bool Riverfront40mmInRange(FVector2D From, FVector2D To)
{
    return FVector2D::DistSquared(From, To) >= FMath::Square(Riverfront40mmMinRange);
}
inline constexpr float RiverfrontGrenadeMinDelay = 20.0f;
inline constexpr float RiverfrontGrenadeMaxDelay = 30.0f;

// Tactical hand grenade (M67 / RGD-5) balance and timing constants
inline constexpr float RiverfrontHandGrenadeMinRange = 8.0f;       // Min safe throw range (metres)
inline constexpr float RiverfrontHandGrenadeMaxRange = 42.0f;      // Max throw range (metres)
inline constexpr float RiverfrontHandGrenadeBlastRadius = 5.5f;    // Lethal/shrapnel blast radius (metres)
inline constexpr double RiverfrontHandGrenadeCooldown = 8.0;       // Squad cooldown between throws (seconds)
inline constexpr double RiverfrontHandGrenadeWindup = 1.05;        // Pin-pull + overhand windup before release (seconds)
inline constexpr double RiverfrontHandGrenadeFollowThrough = 0.35; // Post-release follow-through recovery (seconds)
inline constexpr double RiverfrontHandGrenadeFlight = 1.05;        // High-arc lob flight time (seconds)
inline constexpr double RiverfrontHandGrenadeFuseOnGround = 1.10;  // Visible bouncing/rolling fuse delay on ground (seconds)
inline constexpr int32 RiverfrontHandGrenadeDamage = 22;           // Base explosive damage at blast center (ignores cover)
inline constexpr int32 RiverfrontUSFragSupply = 4;                 // Starting M67 frags per US Rifle Squad
inline constexpr int32 RiverfrontOpforFragSupply = 3;              // Starting RGD-5 frags per OPFOR Squad

// Tactical hand-thrown smoke grenade (M18 / RDG-2) balance and timing constants
inline constexpr float RiverfrontSmokeGrenadeMinRange = 6.0f;       // Min throw range (metres)
inline constexpr float RiverfrontSmokeGrenadeMaxRange = 44.0f;      // Max throw range (metres)
inline constexpr float RiverfrontSmokeCloudRadius = 15.5f;          // Effective smoke curtain radius (4x wider ~32 m billowing bank)
inline constexpr double RiverfrontSmokeGrenadeCooldown = 10.0;      // Squad cooldown between smoke throws (seconds)
inline constexpr double RiverfrontSmokeGrenadeWindup = 0.95;        // Pin-pull + overhand windup before release (seconds)
inline constexpr double RiverfrontSmokeGrenadeFollowThrough = 0.35; // Post-release follow-through recovery (seconds)
inline constexpr double RiverfrontSmokeGrenadeFlight = 0.95;        // Parabolic lob flight time (seconds)
inline constexpr double RiverfrontSmokeGrenadeBounce = 0.65;        // Ground bounce/roll + ignition pop delay (seconds)
inline constexpr double RiverfrontSmokeCloudDuration = 20.5;        // Total visual cloud duration (bloom + active + dissipate)
inline constexpr double RiverfrontSmokeActiveStart = 0.9;           // Delay after ignition before LOS block & concealment engage
inline constexpr double RiverfrontSmokeActiveEnd = 18.0;            // Time after ignition when LOS block & concealment fade
inline constexpr int32 RiverfrontUSSmokeSupply = 2;                 // Starting M18 smoke canisters per US Rifle Squad
inline constexpr int32 RiverfrontOpforSmokeSupply = 1;              // Starting RDG-2 smoke canisters per OPFOR Squad

// Tactical Suppressive Fire ('F') balance and timing constants
inline constexpr float RiverfrontSuppressMaxRange = 275.0f / RiverfrontTacticalMetresPerUnit;
inline constexpr float RiverfrontAlliedRifleRange = 275.0f / RiverfrontTacticalMetresPerUnit;
inline constexpr float RiverfrontOpforRifleRange = 200.0f / RiverfrontTacticalMetresPerUnit;
inline constexpr float RiverfrontSuppressRadius = 5.5f;             // Beaten zone suppression radius (metres)
// The last report stays fixed. Only the footprint and distribution of shots change.
struct FRiverfrontSuppressionPattern
{
    double ReportAt = -1;
    FVector2D Axis = FVector2D(1, 0);
    double Depth = 1;
    bool bMoving = false;

    double Radius(double Now) const
    {
        if (ReportAt < 0) return RiverfrontSuppressRadius;
        const double Age = (Now - ReportAt) * (bMoving ? 1.25 : 1.0);
        constexpr double Radii[] = {RiverfrontSuppressRadius, 8, 11, 14, 18};
        return Radii[FMath::Clamp(FMath::FloorToInt(Age / 2), 0, 4)];
    }

    FVector2D Edge(double Angle, double Now) const
    {
        return Radius(Now) * (Axis * FMath::Cos(Angle) + FVector2D(-Axis.Y, Axis.X) * (Depth * FMath::Sin(Angle)));
    }

    FVector2D Sample(double Now, bool bAutomatic, FRandomStream& Random) const
    {
        const double Angle = Random.FRand() * 2 * UE_PI;
        const double Reach = Random.FRand() * (bAutomatic ? 1.0 : 0.75);
        const FVector2D Offset = Edge(Angle, Now) * Reach;
        return bMoving && Random.FRand() < 0.55 && FVector2D::DotProduct(Offset, Axis) < 0 ? -Offset : Offset;
    }
};

inline constexpr double RiverfrontSuppressDuration = 6.0;           // Cyclic sustained suppressive fire duration (seconds)
inline constexpr double RiverfrontSuppressReloadPause = 2.6;        // Post-volley magazine/belt reload lull (seconds)
inline constexpr double RiverfrontSuppressCooldown = 10.5;          // Squad cooldown after suppressive volley starts (seconds)
inline constexpr double RiverfrontSuppressTickInterval = 0.62;      // Cyclic suppressive burst cadence (seconds)
inline constexpr float RiverfrontSuppressDamageMult = 0.55f;        // Reduced lethal damage per round (volume over precision)
inline constexpr float RiverfrontPinnedFireRateMult = 0.30f;        // Pinned enemy return-fire rate (-70% fire rate)
inline constexpr float RiverfrontPinnedMoveSpeedMult = 0.55f;       // Pinned enemy movement speed (-45% move speed)
inline constexpr double RiverfrontPinnedHoldDuration = 2.4;         // How long heavy suppression keeps enemies pinned after last burst (seconds)
inline constexpr double RiverfrontSuppressionProneDelay = 0.85;     // Brief drop-to-prone delay before prone accuracy reduction applies (seconds)

// M136 AT4 (84 mm disposable recoilless anti-tank launcher) balance and timing constants
inline constexpr float RiverfrontAT4MinRange = 10.0f;               // Min arming / safe firing range (metres)
inline constexpr float RiverfrontAT4MaxRange = 115.0f;              // Direct-fire anti-armor / anti-cover range (metres)
inline constexpr float RiverfrontAT4BlastRadius = 4.6f;             // HEAT overpressure / blast radius (metres)
inline constexpr double RiverfrontAT4Windup = 1.35;                 // Unsling from back -> shoulder -> sight target (seconds)
inline constexpr double RiverfrontAT4FollowThrough = 0.85;          // Recoil kick -> drop empty tube -> return to M4A1 (seconds)
inline constexpr float RiverfrontAT4ProjectileSpeed = 48.0f;        // Readable high-speed spinning 84 mm HEAT projectile (m/s)
inline constexpr int32 RiverfrontAT4ArmorDamage = 46;               // Direct anti-armor / heavy-weapon HEAT damage
inline constexpr int32 RiverfrontAT4BlastDamage = 34;               // Anti-cover / anti-infantry HEAT blast damage
inline constexpr int32 RiverfrontUSAT4Supply = 1;                   // Disposable single-shot AT4 tube per US Infantry squad
inline constexpr int32 RiverfrontUSAT4CarrierIndex = 3;             // Alpha fireteam Rifleman carries the squad's AT4 on his back

// Taliban Technical (unarmored Toyota Hilux + bed-mounted DShK 12.7 mm HMG) constants
inline constexpr int32 RiverfrontTechnicalMaxHealth = 70;           // Unarmored commercial pickup hull
inline constexpr double RiverfrontTechnicalBaseSpeed = 13.5;        // Fast road/off-road mobility (m/s)
inline constexpr float RiverfrontTechnicalRange = 300.0f;           // 12.7 mm DShK effective direct-fire range (300 m)
inline constexpr int32 RiverfrontTechnicalDamage = 9;               // Heavy 12.7 mm burst damage per volley
inline constexpr double RiverfrontTechnicalInterval = 1.65;         // Burst cadence (seconds)
inline constexpr double RiverfrontTechnicalBurnDps = 3.0;           // Fire burn damage per second after 40 mm ignition
inline constexpr int32 RiverfrontAT4TechnicalDamage = 95;           // Guaranteed catastrophic kill on unarmored Technical

// Dedicated 2-man Sniper Team constants (US M40A5 + Leupold Scope vs. Taliban SVD Dragunov + Binoculars)
inline constexpr int32 RiverfrontUSSniperMaxHealth = 42;
inline constexpr int32 RiverfrontOpforSniperMaxHealth = 30;
inline constexpr int32 RiverfrontUSSniperDamage = 18;
inline constexpr int32 RiverfrontOpforSniperDamage = 10;
inline constexpr float RiverfrontUSSniperRange = 450.0f / RiverfrontTacticalMetresPerUnit;
inline constexpr float RiverfrontOpforSniperRange = 400.0f / RiverfrontTacticalMetresPerUnit;
inline constexpr double RiverfrontUSSniperInterval = 4.80;          // Deliberate low-RoF bolt-action cycle
inline constexpr double RiverfrontOpforSniperInterval = 2.45;       // Faster semi-auto SVD harassment cadence
inline constexpr float RiverfrontSpotterSupportRange = 55.0f / RiverfrontTacticalMetresPerUnit; // Spotter M4A1/AK-47 close-defense envelope (55 m)
inline constexpr double RiverfrontSniperRiflePickupSec = 1.25;      // Brief rifle recovery time when marksman falls

inline bool RiverfrontSpotterCanProvideCloseFire(double TacticalDistM)
{
    return TacticalDistM >= 0.0 && TacticalDistM <= static_cast<double>(RiverfrontSpotterSupportRange) * RiverfrontTacticalMetresPerUnit;
}

struct FRiverfrontCombatState
{
    int32 MaxHealth = 100;
    int32 Health = MaxHealth;
    int32 Damage = 7;
    float Range = 275.0f;
    double Interval = 1.85;
    double NextVolley = 0.0;

    bool IsAlive() const { return Health > 0; }
    bool TryVolley(double Now);
    bool ApplyDamage(int32 Amount);
};

struct FRiverfrontFrameTimeStats
{
    int32 SampleCount = 0;
    double MedianMs = 0.0;
    double P95Ms = 0.0;
    double MaxMs = 0.0;
    double MeanMs = 0.0;
};

bool RiverfrontSegmentHitsBox(FVector2D Start, FVector2D End, const FBox2D& Box);
bool RiverfrontIsTerrainLineClear(double OriginZ, double TargetZ, TConstArrayView<double> SampledGroundZ, double ClearanceMargin = 0.25);
ERiverfrontArmorArc RiverfrontComputeArmorArc(double TargetForwardYawDeg, FVector2D TargetPos, FVector2D SourcePos);
float RiverfrontArmorDamageMultiplier(bool bIsHeavyArmor, bool bIsLightArmor, ERiverfrontDamageClass DamageClass, ERiverfrontArmorArc Arc);
float RiverfrontSniperRangeHitChance(bool bIsAlliedSniper, bool bHasLivingSpotter, double TacticalDistM);
float RiverfrontSniperSuppressionAmount(bool bIsAlliedSniper, bool bHit);
FRiverfrontFrameTimeStats RiverfrontComputeFrameTimeStats(const TArray<double>& SamplesMs);
