#pragma once

#include "CoreMinimal.h"

enum class ERiverfrontSide : uint8 { Allied, Opfor };
enum class ERiverfrontDamageClass : uint8 { SmallArms, Explosive40mm, HeavyAntiArmor };
enum class ERiverfrontArmorArc : uint8 { Front, Flank, Rear };

inline constexpr double RiverfrontTacticalMetresPerUnit = 2.0;        // 1 sandbox grid square (10 world units) = 20 tactical metres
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
inline constexpr float RiverfrontSuppressMaxRange = 110.0f;         // Max suppressive fire zone range (metres)
inline constexpr float RiverfrontSuppressRadius = 5.5f;             // Beaten zone suppression radius (metres)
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
inline constexpr float RiverfrontTechnicalRange = 300.0f;           // 12.7 mm DShK effective direct-fire range (600 m tactical)
inline constexpr int32 RiverfrontTechnicalDamage = 9;               // Heavy 12.7 mm burst damage per volley
inline constexpr double RiverfrontTechnicalInterval = 1.65;         // Burst cadence (seconds)
inline constexpr double RiverfrontTechnicalBurnDps = 3.0;           // Fire burn damage per second after 40 mm ignition
inline constexpr int32 RiverfrontAT4TechnicalDamage = 95;           // Guaranteed catastrophic kill on unarmored Technical

struct FRiverfrontCombatState
{
    int32 MaxHealth = 100;
    int32 Health = MaxHealth;
    int32 Damage = 7;
    float Range = 275.0f; // 550 m effective small-arms range at 2 tactical metres per world unit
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
FRiverfrontFrameTimeStats RiverfrontComputeFrameTimeStats(const TArray<double>& SamplesMs);
