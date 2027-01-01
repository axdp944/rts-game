#include "RiverfrontWeaponEffects.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontFlare.h"
#include "RiverfrontGame.h"
#include "RiverfrontGrenadeImpact.h"
#include "RiverfrontRPGRocket.h"
#include "RiverfrontUnit.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace
{
struct FAutomaticRoll
{
    const TCHAR* Name;
    int32 Pulses;
};

constexpr FAutomaticRoll AutomaticRolls[] = {
    {TEXT("SW_AutomaticRollShort"), 4},
    {TEXT("SW_AutomaticRoll"), 6},
    {TEXT("SW_AutomaticRollLong"), 8},
};
constexpr int32 PKMBurstPulses[] = {4, 6, 7};
constexpr double SAWCadenceSec = 0.075;
constexpr double PKMCadenceSec = 0.093;
constexpr double MinimumAutomaticBurstInterval = 1.35;
// Prototype balance values in Unreal units. The same landing point drives the
// arc, impact effect, spatial audio, and check against the assigned target.
constexpr double GrenadeHitReach = 260.0;
constexpr float GrenadierHitChance = 0.65f;
constexpr float MountedHitChance = 0.55f;

void Glow(UCanvas& Canvas, FVector2D Center, double Radius, FLinearColor Color)
{
    FCanvasNGonItem Disc(Center, FVector2D(Radius, Radius), 12, Color);
    Disc.BlendMode = SE_BLEND_Translucent;
    Canvas.DrawItem(Disc);
}
}

void ARiverfrontController::LoadWeaponAudio()
{
    RifleFireSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverfront/Audio/SW_RifleShot.SW_RifleShot"));
    for (int32 Take = 1; Take <= 4; ++Take)
    {
        const FString M4Path = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_M4Shot%02d.SW_M4Shot%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *M4Path))
        {
            CarbineFireSounds.Add(Sound);
        }
        const FString AKPath = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_AKShot%02d.SW_AKShot%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *AKPath))
        {
            AKFireSounds.Add(Sound);
        }
    }
    for (int32 Take = 1; Take <= 3; ++Take)
    {
        const FString M40Path = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_M40Shot%02d.SW_M40Shot%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *M40Path))
        {
            M40FireSounds.Add(Sound);
        }
        const FString SVDPath = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_SVDShot%02d.SW_SVDShot%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *SVDPath))
        {
            SVDFireSounds.Add(Sound);
        }
    }
    ArmorFireSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverfront/Audio/SW_ArmorFire.SW_ArmorFire"));
    for (const FAutomaticRoll& Roll : AutomaticRolls)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/%s.%s"), Roll.Name, Roll.Name);
        AutomaticFireSounds.Add(LoadObject<USoundBase>(nullptr, *Path));
    }
    for (int32 Take = 1; Take <= 3; ++Take)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_PKMBurst%02d.SW_PKMBurst%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path))
        {
            PKMFireSounds.Add(Sound);
        }
    }
    for (int32 Take = 1; Take <= 2; ++Take)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_DShKBurst%02d.SW_DShKBurst%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path))
        {
            DShKFireSounds.Add(Sound);
        }
    }
    for (int32 Take = 1; Take <= 2; ++Take)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_Apache30mmBurst%02d.SW_Apache30mmBurst%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path))
        {
            ApacheGunSounds.Add(Sound);
        }
    }
    for (int32 Take = 1; Take <= 2; ++Take)
    {
        const FString LaunchPath = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_RPGLaunch%02d.SW_RPGLaunch%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *LaunchPath))
        {
            RPGLaunchSounds.Add(Sound);
        }
        const FString ImpactPath = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_RPGImpact%02d.SW_RPGImpact%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *ImpactPath))
        {
            RPGImpactSounds.Add(Sound);
        }
        const FString AT4LPath = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_AT4Launch%02d.SW_AT4Launch%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *AT4LPath))
        {
            AT4LaunchSounds.Add(Sound);
        }
        const FString AT4IPath = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_AT4Impact%02d.SW_AT4Impact%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *AT4IPath))
        {
            AT4ImpactSounds.Add(Sound);
        }
        const FString CookPath = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_VehicleCookoff%02d.SW_VehicleCookoff%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *CookPath))
        {
            VehicleCookoffSounds.Add(Sound);
        }
        const FString FlarePath = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_FlarePop%02d.SW_FlarePop%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *FlarePath))
        {
            FlarePopSounds.Add(Sound);
        }
    }
    GrenadeLaunchSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverfront/Audio/SW_GrenadeLaunch.SW_GrenadeLaunch"));
    MountedGrenadeLaunchSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverfront/Audio/SW_MK19Launch.SW_MK19Launch"));
    for (const TCHAR* Name : {TEXT("SW_GrenadeImpact"), TEXT("SW_GrenadeImpact02"), TEXT("SW_GrenadeImpact03")})
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/%s.%s"), Name, Name);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path))
        {
            GrenadeImpactSounds.Add(Sound);
        }
    }
    auto LoadMortarBank = [](const TCHAR* Type, TArray<TObjectPtr<USoundBase>>& Bank)
    {
        for (int32 Take = 1; Take <= 3; ++Take)
        {
            const FString Name = FString::Printf(TEXT("SW_Mortar%s%02d"), Type, Take);
            const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/Mortar/%s.%s"), *Name, *Name);
            if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path))
            {
                Bank.Add(Sound);
            }
        }
    };
    LoadMortarBank(TEXT("Launch"), MortarLaunchSounds);
    LoadMortarBank(TEXT("Impact"), MortarImpactSounds);
    LoadMortarBank(TEXT("Local"), MortarLocalVoices);
    FieldRandom.Initialize(Environment && Environment->IsVisibilityQA() ? 42 : FPlatformTime::Cycles());
    NextBirdAt = FieldRandom.FRandRange(8, 24);
    NextFieldAt = FieldRandom.FRandRange(12, 30);
    FieldSounds.Reset();
    for (const TCHAR* Name : {TEXT("Bird"), TEXT("Finch"), TEXT("Cough"), TEXT("Throat"), TEXT("Spitting")})
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_Field%s.SW_Field%s"), Name, Name);
        USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path);
        if (!Sound) UE_LOG(LogTemp, Error, TEXT("Missing field sound %s"), *Path);
        FieldSounds.Add(Sound);
    }
    SquadVoiceCalls.Reset();
    SquadVoiceReplies.Reset();
    SquadVoiceMoods.Reset();
    SquadVoicePairNumbers.Reset();
    RecentSquadVoicePairs.Reset();
    for (int32 Pair = 1; Pair <= 18; ++Pair)
    {
        const FString Call = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_SquadCall%02d.SW_SquadCall%02d"), Pair, Pair);
        const FString Reply = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_SquadReply%02d.SW_SquadReply%02d"), Pair, Pair);
        USoundBase* CallSound = LoadObject<USoundBase>(nullptr, *Call);
        USoundBase* ReplySound = LoadObject<USoundBase>(nullptr, *Reply);
        if (CallSound && ReplySound)
        {
            ERiverfrontSquadVoiceMood Mood = ERiverfrontSquadVoiceMood::General;
            if (Pair == 3 || Pair == 7)
            {
                Mood = ERiverfrontSquadVoiceMood::HealthyOnly;
            }
            else if (Pair >= 14 && Pair <= 18)
            {
                Mood = ERiverfrontSquadVoiceMood::UnderPressure;
            }
            SquadVoiceCalls.Add(CallSound);
            SquadVoiceReplies.Add(ReplySound);
            SquadVoiceMoods.Add(Mood);
            SquadVoicePairNumbers.Add(Pair);
        }
    }
    SniperVoiceCalls.Reset();
    SniperVoiceReplies.Reset();
    SniperVoiceMoods.Reset();
    SniperVoicePairNumbers.Reset();
    RecentSniperVoicePairs.Reset();
    for (int32 Pair = 1; Pair <= 16; ++Pair)
    {
        const FString Call = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_SniperCall%02d.SW_SniperCall%02d"), Pair, Pair);
        const FString Reply = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_SniperReply%02d.SW_SniperReply%02d"), Pair, Pair);
        USoundBase* CallSound = LoadObject<USoundBase>(nullptr, *Call);
        USoundBase* ReplySound = LoadObject<USoundBase>(nullptr, *Reply);
        if (CallSound && ReplySound)
        {
            ERiverfrontSquadVoiceMood Mood = ERiverfrontSquadVoiceMood::General;
            if (Pair == 7 || Pair == 15)
            {
                Mood = ERiverfrontSquadVoiceMood::HealthyOnly;
            }
            else if ((Pair >= 8 && Pair <= 10) || Pair == 16)
            {
                Mood = ERiverfrontSquadVoiceMood::UnderPressure;
            }
            SniperVoiceCalls.Add(CallSound);
            SniperVoiceReplies.Add(ReplySound);
            SniperVoiceMoods.Add(Mood);
            SniperVoicePairNumbers.Add(Pair);
        }
    }
    SpotterRangeCalls.Reset();
    SpotterMissCalls.Reset();
    SpotterHitCalls.Reset();
    for (int32 Idx = 1; Idx <= 12; ++Idx)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_SpotterRange%02d.SW_SpotterRange%02d"), Idx, Idx);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path)) SpotterRangeCalls.Add(Sound);
    }
    for (int32 Idx = 1; Idx <= 10; ++Idx)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_SpotterMiss%02d.SW_SpotterMiss%02d"), Idx, Idx);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path)) SpotterMissCalls.Add(Sound);
    }
    for (int32 Idx = 1; Idx <= 6; ++Idx)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_SpotterHit%02d.SW_SpotterHit%02d"), Idx, Idx);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path)) SpotterHitCalls.Add(Sound);
    }
    for (int32 Take = 1; Take <= 6; ++Take)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_USMelee%02d.SW_USMelee%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path))
        {
            USMeleeClashSounds.Add(Sound);
        }
    }
    for (int32 Take = 1; Take <= 2; ++Take)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_USMeleeRescue%02d.SW_USMeleeRescue%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path))
        {
            USMeleeRescueSounds.Add(Sound);
        }
    }
    for (int32 Take = 1; Take <= 9; ++Take)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_OpforMelee%02d.SW_OpforMelee%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path))
        {
            OpforMeleeSounds.Add(Sound);
        }
    }
    for (int32 Take = 1; Take <= 3; ++Take)
    {
        const FString GruntPath = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_MeleeGrunt%02d.SW_MeleeGrunt%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *GruntPath))
        {
            MeleeGruntSounds.Add(Sound);
        }
        const FString DeathPath = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_MeleeDeath%02d.SW_MeleeDeath%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *DeathPath))
        {
            MeleeDeathSounds.Add(Sound);
        }
    }
    auto LoadIndexedBank = [](const TCHAR* Prefix, int32 Count, TArray<TObjectPtr<USoundBase>>& OutBank)
    {
        OutBank.Reset();
        for (int32 Take = 1; Take <= Count; ++Take)
        {
            const FString Name = FString::Printf(TEXT("%s%02d"), Prefix, Take);
            const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/%s.%s"), *Name, *Name);
            if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path))
            {
                OutBank.Add(Sound);
            }
        }
    };
    LoadIndexedBank(TEXT("SW_USHitsWounded"), 6, USHitWoundedSounds);
    LoadIndexedBank(TEXT("SW_USHitsDeath"), 4, USHitDeathSounds);
    LoadIndexedBank(TEXT("SW_OpforHitsWounded"), 6, OpforHitWoundedSounds);
    LoadIndexedBank(TEXT("SW_OpforHitsDeath"), 4, OpforHitDeathSounds);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_HIT_VOCAL_BANKS us_wnd=%d us_kia=%d op_wnd=%d op_kia=%d"),
        USHitWoundedSounds.Num(), USHitDeathSounds.Num(), OpforHitWoundedSounds.Num(), OpforHitDeathSounds.Num());

    WeaponAttenuation = NewObject<USoundAttenuation>(this);
    FSoundAttenuationSettings& Settings = WeaponAttenuation->Attenuation;
    Settings.bAttenuate = true;
    Settings.bSpatialize = true;
    Settings.AttenuationShapeExtents = FVector(16500.0, 0, 0);
    Settings.FalloffDistance = 38000.0f;

    SniperWeaponAttenuation = NewObject<USoundAttenuation>(this);
    SniperWeaponAttenuation->Attenuation = Settings;
    SniperWeaponAttenuation->Attenuation.AttenuationShapeExtents = FVector(24000.0, 0, 0);
    SniperWeaponAttenuation->Attenuation.FalloffDistance = 58000.0f;

    LocalVoiceAttenuation = NewObject<USoundAttenuation>(this);
    LocalVoiceAttenuation->Attenuation = Settings;
    LocalVoiceAttenuation->Attenuation.AttenuationShapeExtents = FVector(3800.0f, 0, 0);
    LocalVoiceAttenuation->Attenuation.FalloffDistance = 12500.0f;
}

void ARiverfrontController::ScheduleInfantryVolley(ARiverfrontUnit& Attacker, ARiverfrontUnit* IdentifiedTarget, double Now)
{
    const int32 Before = PendingShots.Num();
    const bool bBounding = Attacker.IsBounding();
    const bool bPinned = Attacker.IsPinned(Now);
    const uint32 OrderRevision = Attacker.GetOrderRevision();

    const double VolleyDistM = IdentifiedTarget
        ? (FVector2D::Distance(Attacker.GetGroundPosition(), IdentifiedTarget->GetGroundPosition()) * RiverfrontTacticalMetresPerUnit)
        : 1e9;
    TArray<int32, TInlineAllocator<RiverfrontSquadSize>> Riflemen;
    TArray<int32, TInlineAllocator<RiverfrontSquadSize>> AutoGunners;
    for (int32 Index = 0; Index < Attacker.GetSoldierCount(); ++Index)
    {
        const FRiverfrontSoldierSpec& Spec = Attacker.GetSoldierSpec(Index);
        const ERiverfrontSquadWeapon ActiveWeapon = Attacker.GetSoldierActiveWeapon(Index);
        const bool bSpotterOpticsOnly = (ActiveWeapon == ERiverfrontSquadWeapon::LeupoldScope || ActiveWeapon == ERiverfrontSquadWeapon::Binoculars);
        const bool bSpotterOutOfCloseRange = (Spec.Role == ERiverfrontSquadRole::Spotter) && !Attacker.HasSpotterPickedUpSniperRifle()
            && (!IdentifiedTarget || !RiverfrontSpotterCanProvideCloseFire(VolleyDistM));
        if (Attacker.IsSoldierDown(Index) || Attacker.IsSoldierMedicBusy(Index) || Attacker.IsSoldierBusyThrowing(Index, Now)
            || Attacker.IsSoldierBusyAT4(Index, Now) || Attacker.IsSoldierReloading(Index, Now)
            || (IdentifiedTarget && !Attacker.CanSoldierFireAt(Index, *IdentifiedTarget))
            || bSpotterOpticsOnly || bSpotterOutOfCloseRange
            || ActiveWeapon == ERiverfrontSquadWeapon::RPG || (bBounding && Attacker.IsTeamMoving(Spec.Team)))
        {
            continue;
        }
        if (ActiveWeapon == ERiverfrontSquadWeapon::M249SAW || ActiveWeapon == ERiverfrontSquadWeapon::PKM)
        {
            AutoGunners.Add(Index);
        }
        else
        {
            Riflemen.Add(Index);
        }
    }

    const bool bCQC = IdentifiedTarget && VolleyDistM <= 20.0;
    const bool bOpforCQC = bCQC && (Attacker.GetSide() == ERiverfrontSide::Opfor);

    // Intermittent, sporadic natural combat fire — ramping up to rapid full-auto / fast semi-auto bursts inside 15 m CQC!
    if (!Riflemen.IsEmpty())
    {
        for (int32 i = Riflemen.Num() - 1; i > 0; --i)
        {
            const int32 j = FMath::RandRange(0, i);
            Riflemen.Swap(i, j);
        }
        const int32 MaxShooters = Attacker.IsSniperTeam()
            ? Riflemen.Num()
            : (bPinned
                ? FMath::Min(Riflemen.Num(), FMath::RandRange(1, 2))
                : (bCQC
                    ? FMath::Clamp(FMath::RoundToInt(Riflemen.Num() * FMath::FRandRange(0.75f, 0.94f)), 1, Riflemen.Num())
                    : FMath::Clamp(FMath::RoundToInt(Riflemen.Num() * FMath::FRandRange(0.50f, 0.72f)), 1, Riflemen.Num())));

        double Cursor = Now + FMath::FRandRange(0.06f, bCQC ? 0.16f : 0.30f);
        for (int32 k = 0; k < MaxShooters; ++k)
        {
            const int32 SoldierIndex = Riflemen[k];
            const ERiverfrontSquadWeapon ShotWeapon = Attacker.GetSoldierActiveWeapon(SoldierIndex);
            const double ShotAt = (k == 0) ? Now : (Cursor + FMath::FRandRange(0.0f, bCQC ? 0.08f : 0.16f));
            Attacker.RequestSoldierAim(SoldierIndex, ShotAt + 1.4);
            if (k == 0 && Attacker.IsSoldierWeaponRaisedToFire(SoldierIndex, Now))
            {
                // Fire immediately ONLY when the soldier's rifle is already raised to aimed shoulder position
                if (IdentifiedTarget) EmitShot(Attacker, *IdentifiedTarget, SoldierIndex, Now, 0);
                else EmitSuppressiveShot(Attacker, Attacker.GetSuppressTargetGround(), SoldierIndex, Now, 0);
            }
            else
            {
                PendingShots.Add({&Attacker, IdentifiedTarget, ShotAt, OrderRevision, SoldierIndex, 0, !IdentifiedTarget, FVector2D::ZeroVector});
            }
            if (ShotWeapon == ERiverfrontSquadWeapon::M40 || ShotWeapon == ERiverfrontSquadWeapon::SVD)
            {
                // Deliberate single-shot sniper cadence (bolt-action M40 or aimed SVD — no CQC sprays or rifle double-taps)
            }
            else if (Attacker.IsSniperTeam() && !bPinned)
            {
                // Spotter close-defense M4A1 / AK-47 supporting fire inside 55 m
                const bool bSpotterAK = (ShotWeapon == ERiverfrontSquadWeapon::AK47);
                const int32 ExtraRounds = bSpotterAK ? FMath::RandRange(2, 3) : FMath::RandRange(1, 2);
                const double BurstStep = bSpotterAK ? 0.11 : FMath::FRandRange(0.14f, 0.22f);
                for (int32 r = 1; r <= ExtraRounds; ++r)
                {
                    PendingShots.Add({&Attacker, IdentifiedTarget, ShotAt + r * BurstStep, OrderRevision, SoldierIndex, 0, !IdentifiedTarget, FVector2D::ZeroVector});
                }
            }
            else if (bCQC && !bPinned)
            {
                // Inside 15 m: Taliban rip 3-5 round full-auto AK bursts on the move; US counters with rapid 2-4 round full-auto / fast semi-auto bursts!
                const int32 ExtraRounds = bOpforCQC ? FMath::RandRange(2, 4) : FMath::RandRange(1, 3);
                const double BurstStep = bOpforCQC ? 0.095 : FMath::FRandRange(0.10f, 0.14f);
                for (int32 r = 1; r <= ExtraRounds; ++r)
                {
                    PendingShots.Add({&Attacker, IdentifiedTarget, ShotAt + r * BurstStep, OrderRevision, SoldierIndex, (r == 1 ? 0 : INDEX_NONE), !IdentifiedTarget, FVector2D::ZeroVector});
                }
            }
            else
            {
                // Occasional controlled 2-round double-tap (~24% on M4A1, ~18% on AK/M16)
                const float DoubleChance = bPinned ? 0.0f : (ShotWeapon == ERiverfrontSquadWeapon::M4A1 ? 0.24f : 0.18f);
                if (FMath::FRand() < DoubleChance)
                {
                    PendingShots.Add({&Attacker, IdentifiedTarget, ShotAt + FMath::FRandRange(0.20f, 0.36f), OrderRevision, SoldierIndex, 0, !IdentifiedTarget, FVector2D::ZeroVector});
                }
            }
            // Irregular breathing gaps between individual shooters so gunfire sounds natural and sporadic
            Cursor += FMath::FRandRange(bCQC ? 0.12f : 0.24f, bCQC ? 0.28f : 0.62f);
            if (Cursor > Now + 2.38)
            {
                break;
            }
        }
    }

    // SAW / PKM gunners fire occasional short bursts (~55% chance per cycle when healthy & unpinned)
    if (!bPinned)
    {
        for (const int32 GunnerIdx : AutoGunners)
        {
            const FRiverfrontSoldierSpec& Soldier = Attacker.GetSoldierSpec(GunnerIdx);
            if (!Attacker.IsSoldierLimping(GunnerIdx)
                && (bBounding || Soldier.Weapon == ERiverfrontSquadWeapon::PKM || Soldier.Team == Attacker.GetNextAutomaticTeam())
                && FMath::FRand() < 0.58f)
            {
                const double BurstTime = FMath::Max(Now + FMath::FRandRange(0.45f, 1.35f), Attacker.GetNextAutomaticBurstAt());
                const bool bIsPKM = (Soldier.Weapon == ERiverfrontSquadWeapon::PKM);
                const int32 Variation = FMath::RandHelper(UE_ARRAY_COUNT(AutomaticRolls));
                const int32 Pulses = bIsPKM ? PKMBurstPulses[Variation] : AutomaticRolls[Variation].Pulses;
                const double Beat = bIsPKM ? PKMCadenceSec : SAWCadenceSec;
                PendingShots.Add({&Attacker, IdentifiedTarget, BurstTime, OrderRevision, GunnerIdx, Variation, !IdentifiedTarget, FVector2D::ZeroVector});
                for (int32 Pulse = 1; Pulse < Pulses; ++Pulse)
                {
                    PendingShots.Add({&Attacker, IdentifiedTarget, BurstTime + Pulse * Beat, OrderRevision, GunnerIdx, INDEX_NONE, !IdentifiedTarget, FVector2D::ZeroVector});
                }
            }
        }
    }
    if (Environment->IsVisibilityQA())
    {
        UE_LOG(LogTemp, Display, TEXT("VisibilityQA cadence squad=%s t=%.3f aimed=%d queued=%d"),
            *Attacker.GetCallsign(), Now, IdentifiedTarget != nullptr, PendingShots.Num() - Before);
    }
}

void ARiverfrontController::PlayVolleyEffects(ARiverfrontUnit& Attacker, ARiverfrontUnit& Target, double Now)
{
    if (Attacker.IsDShK() || Attacker.IsTechnical())
    {
        const uint32 OrderRevision = Attacker.GetOrderRevision();
        int32 Variation = 0;
        if (DShKFireSounds.Num() > 1)
        {
            Variation = (LastDShKSound == INDEX_NONE) ? FMath::RandHelper(DShKFireSounds.Num())
                : (LastDShKSound + 1) % DShKFireSounds.Num();
            LastDShKSound = Variation;
        }
        EmitShot(Attacker, Target, 0, Now, Variation);
        // 5-shot burst matching the real 12.7 mm DShK burst recordings (~0.105 s between rounds)
        for (int32 Pulse = 1; Pulse < 5; ++Pulse)
        {
            PendingShots.Add({&Attacker, &Target, Now + Pulse * 0.105, OrderRevision, 0, INDEX_NONE});
        }
        return;
    }
    if (Attacker.IsApache())
    {
        const uint32 OrderRevision = Attacker.GetOrderRevision();
        int32 Variation = 0;
        if (ApacheGunSounds.Num() > 1)
        {
            Variation = (LastApacheGunSound == INDEX_NONE) ? FMath::RandHelper(ApacheGunSounds.Num())
                : (LastApacheGunSound + 1) % ApacheGunSounds.Num();
            LastApacheGunSound = Variation;
        }
        EmitShot(Attacker, Target, 0, Now, Variation);
        // 6-round M230 30mm chain gun burst (~625 RPM -> 0.096 s cadence)
        for (int32 Pulse = 1; Pulse < 6; ++Pulse)
        {
            PendingShots.Add({&Attacker, &Target, Now + Pulse * 0.096, OrderRevision, 0, INDEX_NONE});
        }
        return;
    }
    if (Attacker.IsBlackHawk())
    {
        const uint32 OrderRevision = Attacker.GetOrderRevision();
        const int32 Variation = AutomaticFireSounds.IsEmpty() ? 0 : FMath::RandHelper(AutomaticFireSounds.Num());
        EmitShot(Attacker, Target, 0, Now, Variation);
        for (int32 Pulse = 1; Pulse < 5; ++Pulse)
        {
            PendingShots.Add({&Attacker, &Target, Now + Pulse * 0.065, OrderRevision, 0, INDEX_NONE});
        }
        return;
    }
    if (Attacker.IsVehicle())
    {
        EmitShot(Attacker, Target, 0, Now);
        return;
    }

    if (Attacker.IsInfantry() && Target.IsInfantry() && (!Target.HasFreeNonMeleeSoldiers() || Target.FindSafeFireTargetSoldier(Attacker.GetGroundPosition(), Attacker) == INDEX_NONE))
    {
        return; // Hold fire when all living enemies are locked in hand-to-hand melee with friendlies!
    }
    ScheduleInfantryVolley(Attacker, &Target, Now);

    const double VoiceClock = IsCQCShowcaseCapture() ? CaptureTime : FPlatformTime::Seconds();
    const bool bSniperAttacker = Attacker.IsSniperTeam();
    const bool bHasVoiceBank = bSniperAttacker ? !SniperVoiceCalls.IsEmpty() : !SquadVoiceCalls.IsEmpty();
    const bool bChatterReady = bSniperAttacker
        ? (Now >= NextSniperChatterAt && Now >= NextChatterAt && !PendingSpotterUnit.IsValid())
        : (Now >= NextChatterAt);
    if (Attacker.GetSide() == ERiverfrontSide::Allied && ActiveMeleeDuels.IsEmpty()
        && bChatterReady && VoiceClock >= MeleeVoiceBusyUntil && bHasVoiceBank)
    {
        if (bSniperAttacker && FMath::FRand() >= 0.35f)
        {
            // Keep sniper hide radio disciplined: quiet between most shots instead of chattering constantly.
            NextSniperChatterAt = Now + FMath::FRandRange(7.0f, 12.0f);
        }
        else
        {
            const int32 ChosenPair = PickSquadVoicePair(Attacker, Now);
            if (ChosenPair != INDEX_NONE)
            {
                SpeakingSquad = &Attacker;
                VoicePair = ChosenPair;
                bVoiceReply = false;
                NextVoiceLineAt = Now + FMath::FRandRange(0.55f, 0.95f);
                if (bSniperAttacker)
                {
                    NextSniperChatterAt = Now + FMath::FRandRange(22.0f, 38.0f);
                    NextSpotterImpactAt = FMath::Max(NextSpotterImpactAt, Now + 14.0);
                    NextChatterAt = Now + FMath::FRandRange(8.5f, 12.5f);
                }
                else
                {
                    NextChatterAt = Now + FMath::FRandRange(6.0f, 8.8f);
                }
            }
        }
    }
}

void ARiverfrontController::NotifyUSSniperShotResult(const ARiverfrontUnit& SniperTeam, bool bHit, double Now)
{
    if (!SniperTeam.IsSniperTeam() || SniperTeam.GetSide() != ERiverfrontSide::Allied
        || !SniperTeam.HasLivingSpotter() || Now < NextSpotterImpactAt || SpeakingSquad.IsValid())
    {
        return;
    }
    const bool bHasBank = bHit ? !SpotterHitCalls.IsEmpty() : !SpotterMissCalls.IsEmpty();
    if (!bHasBank)
    {
        return;
    }
    // Disciplined spotter calls: announce selected misses/hits rather than narrating every trigger pull.
    if (FMath::FRand() >= (bHit ? 0.35f : 0.45f))
    {
        NextSpotterImpactAt = Now + FMath::FRandRange(4.5f, 7.5f);
        return;
    }
    PendingSpotterUnit = &SniperTeam;
    bPendingSpotterHit = bHit;
    PendingSpotterAt = Now + 0.62;
    NextSpotterImpactAt = Now + FMath::FRandRange(14.0f, 22.0f);
    NextSniperChatterAt = FMath::Max(NextSniperChatterAt, Now + 14.0);
}

bool ARiverfrontController::IsSquadDoingWellForVoice(const ARiverfrontUnit& Squad, double Now)
{
    return Squad.GetKilledSoldierCount() == 0
        && Squad.GetWoundedSoldierCount() == 0
        && Squad.GetIncapacitatedSoldierCount() == 0
        && !Squad.IsSuppressed(Now)
        && (Now - Squad.GetLastDamagedAt()) >= 8.0;
}

bool ARiverfrontController::IsSquadUnderPressureForVoice(const ARiverfrontUnit& Squad, double Now)
{
    return Squad.GetKilledSoldierCount() > 0
        || Squad.GetWoundedSoldierCount() > 0
        || Squad.GetIncapacitatedSoldierCount() > 0
        || Squad.IsSuppressed(Now)
        || (Now - Squad.GetLastDamagedAt()) < 5.0;
}

int32 ARiverfrontController::FindSquadVoicePairByNumber(int32 PairNumber) const
{
    for (int32 Idx = 0; Idx < SquadVoicePairNumbers.Num(); ++Idx)
    {
        if (SquadVoicePairNumbers[Idx] == PairNumber)
        {
            return Idx;
        }
    }
    return INDEX_NONE;
}

int32 ARiverfrontController::PickSquadVoicePair(const ARiverfrontUnit& Squad, double Now)
{
    const bool bSniper = Squad.IsSniperTeam();
    const TArray<TObjectPtr<USoundBase>>& Calls = bSniper ? SniperVoiceCalls : SquadVoiceCalls;
    const TArray<ERiverfrontSquadVoiceMood>& Moods = bSniper ? SniperVoiceMoods : SquadVoiceMoods;
    const TArray<int32>& PairNums = bSniper ? SniperVoicePairNumbers : SquadVoicePairNumbers;
    TArray<int32>& Recent = bSniper ? RecentSniperVoicePairs : RecentSquadVoicePairs;

    const int32 PairCount = FMath::Min(Calls.Num(), Moods.Num());
    if (PairCount <= 0)
    {
        return INDEX_NONE;
    }

    // If a US Sniper spotter has switched to M4A1 close defense (<= 55 m), prioritize Pair 09 ("Switching to my M4!")
    if (bSniper && Squad.IsSpotterCloseSupporting())
    {
        for (int32 Idx = 0; Idx < PairNums.Num(); ++Idx)
        {
            if (PairNums[Idx] == 9 && !Recent.Contains(Idx))
            {
                Recent.Add(Idx);
                while (Recent.Num() > 4) Recent.RemoveAt(0);
                return Idx;
            }
        }
    }

    TArray<int32> HealthyCandidates;
    TArray<int32> GeneralCandidates;
    TArray<int32> PressureCandidates;
    for (int32 Idx = 0; Idx < PairCount; ++Idx)
    {
        switch (Moods[Idx])
        {
        case ERiverfrontSquadVoiceMood::HealthyOnly:
            HealthyCandidates.Add(Idx);
            break;
        case ERiverfrontSquadVoiceMood::UnderPressure:
            PressureCandidates.Add(Idx);
            break;
        default:
            GeneralCandidates.Add(Idx);
            break;
        }
    }

    const bool bDoingWell = IsSquadDoingWellForVoice(Squad, Now);
    const bool bHasCasualties = Squad.GetKilledSoldierCount() > 0
        || Squad.GetWoundedSoldierCount() > 0
        || Squad.GetIncapacitatedSoldierCount() > 0;
    const bool bUnderPressure = IsSquadUnderPressureForVoice(Squad, Now);

    TArray<int32> Pool;
    if (bUnderPressure && !PressureCandidates.IsEmpty())
    {
        const float PressureChance = bHasCasualties ? 0.68f : 0.50f;
        if (FMath::FRand() < PressureChance || GeneralCandidates.IsEmpty())
        {
            Pool = PressureCandidates;
        }
        else
        {
            Pool = GeneralCandidates;
        }
    }
    else if (bDoingWell)
    {
        Pool = GeneralCandidates;
        Pool.Append(HealthyCandidates);
    }
    else
    {
        Pool = GeneralCandidates;
    }

    if (Pool.IsEmpty())
    {
        Pool = GeneralCandidates;
    }
    if (Pool.IsEmpty())
    {
        return INDEX_NONE;
    }

    TArray<int32> Fresh;
    for (int32 Idx : Pool)
    {
        if (!Recent.Contains(Idx))
        {
            Fresh.Add(Idx);
        }
    }
    const TArray<int32>& FinalPool = Fresh.IsEmpty() ? Pool : Fresh;
    const int32 Chosen = FinalPool[FMath::RandHelper(FinalPool.Num())];
    Recent.Add(Chosen);
    while (Recent.Num() > (bSniper ? 4 : 5))
    {
        Recent.RemoveAt(0);
    }
    return Chosen;
}

int32 ARiverfrontController::PlaySuppressiveVolley(ARiverfrontUnit& Attacker, FVector2D TargetGround, ARiverfrontUnit* TargetUnit, double Now, bool bBravoOnly)
{
    if (TargetUnit && TargetUnit->IsInfantry() && TargetUnit->IsAnySoldierInMelee())
    {
        return 0;
    }
    const uint32 OrderRevision = Attacker.GetOrderRevision();
    TArray<int32, TInlineAllocator<RiverfrontSquadSize>> Riflemen;
    TArray<int32, TInlineAllocator<RiverfrontSquadSize>> AutoGunners;
    const double SuppressDistM = FVector2D::Distance(Attacker.GetGroundPosition(), TargetGround) * RiverfrontTacticalMetresPerUnit;
    for (int32 Index = 0; Index < Attacker.GetSoldierCount(); ++Index)
    {
        const FRiverfrontSoldierSpec& Spec = Attacker.GetSoldierSpec(Index);
        const ERiverfrontSquadWeapon ActiveWeapon = Attacker.GetSoldierActiveWeapon(Index);
        const bool bSpotterOpticsOnly = (ActiveWeapon == ERiverfrontSquadWeapon::LeupoldScope || ActiveWeapon == ERiverfrontSquadWeapon::Binoculars);
        const bool bSpotterOutOfCloseRange = (Spec.Role == ERiverfrontSquadRole::Spotter) && !Attacker.HasSpotterPickedUpSniperRifle()
            && !RiverfrontSpotterCanProvideCloseFire(SuppressDistM);
        if (Attacker.IsSoldierDown(Index) || Attacker.IsSoldierMedicBusy(Index) || Attacker.IsSoldierBusyThrowing(Index, Now)
            || Attacker.IsSoldierBusyAT4(Index, Now) || Attacker.IsSoldierReloading(Index, Now)
            || (bBravoOnly && Spec.Team != ERiverfrontTeam::Bravo)
            || (Attacker.IsFlankCrossing() && Spec.Team == ERiverfrontTeam::Bravo)
            || (Attacker.GetSuppressPattern().ReportAt < 0 && !Attacker.CanSoldierFireAtPoint(Index, TargetGround))
            || bSpotterOpticsOnly || bSpotterOutOfCloseRange
            || ActiveWeapon == ERiverfrontSquadWeapon::RPG)
        {
            continue;
        }
        if (Spec.Weapon == ERiverfrontSquadWeapon::M249SAW || Spec.Weapon == ERiverfrontSquadWeapon::PKM)
        {
            AutoGunners.Add(Index);
        }
        else
        {
            Riflemen.Add(Index);
        }
    }

    int32 ActiveShooters = 0;
    // Intentional Suppressive Fire: sustained high-cadence cyclic bursts from SAW/PKM + rapid 2-3 round rifle volleys!
    for (const int32 GunnerIdx : AutoGunners)
    {
        if (!Attacker.IsSoldierLimping(GunnerIdx) && FMath::FRand() < 0.88f)
        {
            ++ActiveShooters;
            const bool bIsPKM = (Attacker.GetSoldierSpec(GunnerIdx).Weapon == ERiverfrontSquadWeapon::PKM);
            const double BurstTime = Now + FMath::FRandRange(0.02f, 0.14f);
            const int32 Variation = FMath::RandRange(1, UE_ARRAY_COUNT(AutomaticRolls) - 1);
            const int32 Pulses = bIsPKM ? PKMBurstPulses[Variation] : AutomaticRolls[Variation].Pulses;
            const double Beat = bIsPKM ? PKMCadenceSec : SAWCadenceSec;
            PendingShots.Add({&Attacker, TargetUnit, BurstTime, OrderRevision, GunnerIdx, Variation, true, TargetGround});
            for (int32 Pulse = 1; Pulse < Pulses; ++Pulse)
            {
                PendingShots.Add({&Attacker, TargetUnit, BurstTime + Pulse * Beat, OrderRevision, GunnerIdx, INDEX_NONE, true, TargetGround});
            }
        }
    }

    if (!Riflemen.IsEmpty())
    {
        for (int32 i = Riflemen.Num() - 1; i > 0; --i)
        {
            Riflemen.Swap(i, FMath::RandRange(0, i));
        }
        const int32 ActiveRiflemen = FMath::Clamp(FMath::RoundToInt(Riflemen.Num() * 0.65f), 1, Riflemen.Num());
        ActiveShooters += ActiveRiflemen;
        for (int32 k = 0; k < ActiveRiflemen; ++k)
        {
            const int32 SoldierIdx = Riflemen[k];
            const double FirstAt = Now + FMath::FRandRange(0.02f, 0.34f);
            Attacker.RequestSoldierAim(SoldierIdx, FirstAt + 1.5);
            PendingShots.Add({&Attacker, TargetUnit, FirstAt, OrderRevision, SoldierIdx, 0, true, TargetGround});
            const int32 FollowUps = FMath::RandRange(1, 2);
            for (int32 f = 1; f <= FollowUps; ++f)
            {
                PendingShots.Add({&Attacker, TargetUnit, FirstAt + f * FMath::FRandRange(0.11f, 0.16f), OrderRevision, SoldierIdx, (f == 1 ? 0 : INDEX_NONE), true, TargetGround});
            }
        }
    }
    return ActiveShooters;
}

void ARiverfrontController::UpdateCombatPresentation(double Now)
{
    for (ARiverfrontUnit* Unit : Units)
    {
        if (Unit && Unit->IsInfantry())
        {
            ProcessHitVocalEvents(*Unit, Now);
        }
    }
    // Fire scheduled follow-up Hydra-70 rockets in an active Apache rippling salvo
    PendingApacheRockets.RemoveAll([this, Now](const FRiverfrontPendingApacheRocket& R)
    {
        if (Now < R.FireAt)
        {
            return false;
        }
        if (ARiverfrontUnit* Apache = R.Apache.Get())
        {
            if (Apache->IsAlive() && !bEncounterEnded)
            {
                ARiverfrontUnit* T = R.Target.Get();
                const FVector2D Aim = (T && T->IsAlive()) ? T->GetGroundPosition() : R.AimCenter;
                // Abort follow-up unguided ripple rockets if the Apache has already broken off-axis (> 10 deg off nose)!
                if (Apache->GetTargetAngleOffNoseDeg(Aim) <= 10.0)
                {
                    FireSingleApacheHydraRocket(*Apache, (T && T->IsAlive()) ? T : nullptr, Aim, Now);
                }
            }
        }
        return true;
    });

    // Dispense scheduled precautionary IR countermeasure flares from AH-64 tail-boom dispensers
    PendingApacheFlares.RemoveAll([this, Now](const FRiverfrontPendingApacheFlare& F)
    {
        if (Now < F.FireAt)
        {
            return false;
        }
        if (ARiverfrontUnit* Apache = F.Apache.Get())
        {
            if (Apache->IsAlive() && !bEncounterEnded)
            {
                SpawnSingleApacheFlare(*Apache, F.bStarboard, Now);
            }
        }
        return true;
    });

    // Resolve delayed 3D bullet impacts (fast-evaporating surface-matched dust puffs + persistent concrete/wood/metal pockmarks)
    PendingBulletImpacts.RemoveAll([this, Now](const FRiverfrontPendingBulletImpact& Hit)
    {
        if (Now < Hit.ArrivesAt)
        {
            return false;
        }
        if (Environment && Hit.Surface == ERiverfrontImpactSurface::Concrete)
            Environment->DamageHouse(Hit.ImpactPosCm, Hit.bAutomatic ? ERiverfrontShotKind::Automatic : ERiverfrontShotKind::Rifle, Now);
        if (Hit.SuppressionSource.IsValid()) ResolveSuppressionImpact(Hit, Now);
        if (BulletPuffSystem)
        {
            BulletPuffSystem->SpawnBulletImpact(Hit.ImpactPosCm, Hit.SurfaceNormal, Hit.Surface);
        }
        if (Hit.bCanPockmark && Environment)
        {
            Environment->AddBulletPockmark(Hit.ImpactPosCm, Hit.SurfaceNormal, Hit.Surface);
        }
        return true;
    });

    PendingShots.RemoveAll([this, Now](const FRiverfrontPendingShot& Shot)
    {
        ARiverfrontUnit* Attacker = Shot.Attacker.Get();
        if (!Attacker || Attacker->IsWiped() || Attacker->GetOrderRevision() != Shot.OrderRevision
            || Attacker->IsSoldierReloading(Shot.SoldierIndex, Now))
        {
            return true;
        }
        if (Shot.bSuppressive)
        {
            if (Now < Shot.At)
            {
                return false;
            }
            ARiverfrontUnit* VisibleTarget = Shot.Target.Get();
            if (VisibleTarget && !PersonallySpots(*Attacker, *VisibleTarget)) VisibleTarget = nullptr;
            const bool bTargetInMelee = VisibleTarget && VisibleTarget->IsInfantry() && VisibleTarget->IsAnySoldierInMelee();
            const bool bCanFireSup = !bTargetInMelee
                && Attacker->IsSuppressingFire(Now)
                && !Attacker->IsSoldierDown(Shot.SoldierIndex)
                && !Attacker->IsSoldierInMelee(Shot.SoldierIndex)
                && !Attacker->IsSoldierMedicBusy(Shot.SoldierIndex)
                && !Attacker->IsSoldierBusyThrowing(Shot.SoldierIndex, Now)
                && !Attacker->IsSoldierBusyAT4(Shot.SoldierIndex, Now)
                && !Attacker->IsPinned(Now) && !Attacker->IsMoving();
            if (bCanFireSup)
            {
                if (Attacker->IsInfantry() && !Attacker->IsSoldierWeaponRaisedToFire(Shot.SoldierIndex, Now))
                {
                    if (Now < Shot.At + 1.15)
                    {
                        Attacker->RequestSoldierAim(Shot.SoldierIndex, Now + 0.9);
                        return false;
                    }
                    // Strict rule: NEVER emit a shot if the soldier's weapon is still pointed down!
                    return true;
                }
                EmitSuppressiveShot(*Attacker, Attacker->GetSuppressTargetGround(), Shot.SoldierIndex, Now, Shot.AudioVariation);
            }
            return true;
        }

        ARiverfrontUnit* Target = Shot.Target.Get();
        // Cancel the rest of an aimed burst as soon as this shooter loses identification.
        if (!Target || Target->IsWiped() || !PersonallySpots(*Attacker, *Target))
        {
            return true;
        }
        if (Now < Shot.At)
        {
            return false;
        }
        const bool bAllowCQCRunFire = Attacker->IsInfantry() && Target->IsInfantry()
            && Attacker->GetSide() == ERiverfrontSide::Opfor
            && FVector2D::Distance(Attacker->GetGroundPosition(), Target->GetGroundPosition()) <= 20.0;
        const bool bCanFireNow = !Attacker->IsSoldierDown(Shot.SoldierIndex)
            && !Attacker->IsSoldierInMelee(Shot.SoldierIndex)
            && !Attacker->IsSoldierMedicBusy(Shot.SoldierIndex)
            && !Attacker->IsSoldierBusyThrowing(Shot.SoldierIndex, Now)
            && !Attacker->IsSoldierBusyAT4(Shot.SoldierIndex, Now)
            && (!Attacker->IsInfantry() || Attacker->CanSoldierFireAt(Shot.SoldierIndex, *Target))
            && (!Attacker->IsMoving()
            || bAllowCQCRunFire
            || (Attacker->IsBounding() && Attacker->IsInfantry() && !Attacker->IsTeamMoving(Attacker->GetSoldierSpec(Shot.SoldierIndex).Team)));
        if (Attacker->CanDirectFire(*Target) && bCanFireNow)
        {
            if (Attacker->IsInfantry() && !Attacker->IsSoldierWeaponRaisedToFire(Shot.SoldierIndex, Now))
            {
                if (Now < Shot.At + 1.15)
                {
                    Attacker->RequestSoldierAim(Shot.SoldierIndex, Now + 0.9);
                    return false;
                }
                // Strict rule: NEVER fire a bullet or play gunshot audio while the soldier's rifle is pointed down!
                return true;
            }
            if (Attacker->IsHumvee())
            {
                LaunchGrenade(*Attacker, *Target, 0, Now, Attacker->GetCombat().Damage);
            }
            else
            {
                EmitShot(*Attacker, *Target, Shot.SoldierIndex, Now, Shot.AudioVariation);
            }
        }
        return true;
    });

    if (BulletPuffSystem)
    {
        FVector ViewLoc = FVector::ZeroVector;
        FRotator ViewRot = FRotator::ZeroRotator;
        GetPlayerViewPoint(ViewLoc, ViewRot);
        const FRotationMatrix ViewM(ViewRot);
        BulletPuffSystem->UpdateWorldShotEffects(ShotEffects, Now, ViewLoc,
            ViewM.GetUnitAxis(EAxis::Y), ViewM.GetUnitAxis(EAxis::Z));
    }

    const ARiverfrontUnit* Speaker = SpeakingSquad.Get();
    const double VoiceClock = IsCQCShowcaseCapture() ? CaptureTime : FPlatformTime::Seconds();
    if (!ActiveMeleeDuels.IsEmpty() || VoiceClock < MeleeVoiceBusyUntil)
    {
        if (!ActiveMeleeDuels.IsEmpty())
        {
            SpeakingSquad.Reset();
            PendingSpotterUnit.Reset();
        }
        return;
    }
    // Real-time post-shot Spotter impact / mil correction callout (distinct Spotter voice!)
    if (const ARiverfrontUnit* SpotterTeam = PendingSpotterUnit.Get())
    {
        if (Now >= PendingSpotterAt && Now >= MortarRadioTail)
        {
            PendingSpotterUnit.Reset();
            if (SpotterTeam->IsAlive() && SpotterTeam->HasLivingSpotter())
            {
                const TArray<TObjectPtr<USoundBase>>& Bank = bPendingSpotterHit ? SpotterHitCalls : SpotterMissCalls;
                int32& LastIdx = bPendingSpotterHit ? LastSpotterHitIdx : LastSpotterMissIdx;
                if (!Bank.IsEmpty())
                {
                    LastIdx = (LastIdx == INDEX_NONE) ? FMath::RandHelper(Bank.Num())
                        : (LastIdx + FMath::RandRange(1, FMath::Max(1, Bank.Num() - 1))) % Bank.Num();
                    if (USoundBase* SpotVoice = Bank[LastIdx].Get())
                    {
                        const int32 SpotIdx = FMath::Min(1, FMath::Max(0, SpotterTeam->GetSoldierCount() - 1));
                        UGameplayStatics::PlaySoundAtLocation(this, SpotVoice, SpotterTeam->SpeakerPosition(SpotIdx),
                            0.94f, 1.0f, 0.0f, WeaponAttenuation);
                        const double Dur = FMath::Max(1.0, static_cast<double>(SpotVoice->GetDuration()));
                        MeleeVoiceBusyUntil = FMath::Max(MeleeVoiceBusyUntil, VoiceClock + Dur + 0.25);
                        NextVoiceLineAt = FMath::Max(NextVoiceLineAt, Now + Dur + 0.45);
                        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SPOTTER_CALLOUT squad=%s result=%s cue=%s"),
                            *SpotterTeam->GetCallsign(), bPendingSpotterHit ? TEXT("HIT") : TEXT("MISS"), *SpotVoice->GetName());
                    }
                }
            }
            return;
        }
    }
    if (Environment && Environment->IsNaturalValley() && FieldSounds.Num() == 5
        && !Speaker && Now >= MortarRadioTail && Now >= NextChatterAt && (Now >= NextBirdAt || Now >= NextFieldAt))
    {
        ARiverfrontUnit* Nearby = nullptr;
        double Nearest = 65.0;
        bool bBattle = false;
        for (ARiverfrontUnit* Unit : Units)
        {
            if (!Unit || !Unit->IsAlive() || Unit->IsEmbarked() || Unit->GetSide() != ERiverfrontSide::Allied) continue;
            const double Distance = FVector2D::Distance(Focus, Unit->GetGroundPosition());
            if (Distance < 130 && (Unit->IsRecentlyFiring(Now) || Unit->IsSuppressed(Now) || Unit->IsSuppressingFire(Now))) bBattle = true;
            if (Distance < Nearest && Unit->IsInfantry() && !Unit->IsMoving()
                && Unit->GetAttackPosture() != ERiverfrontAttackPosture::Stealth && IsSquadDoingWellForVoice(*Unit, Now))
            {
                Nearest = Distance;
                Nearby = Unit;
            }
        }
        if (Now >= NextBirdAt)
        {
            NextBirdAt = Now + FieldRandom.FRandRange(26, 62);
            if (!bBattle)
            {
                USoundBase* Bird = FieldSounds[FieldRandom.RandRange(0, 1)];
                if (Environment->IsVisibilityQA()) UE_LOG(LogTemp, Display, TEXT("VisibilityQA bird=%s"), *GetNameSafe(Bird));
                UGameplayStatics::PlaySound2D(this, Bird, 0.16f, FieldRandom.FRandRange(0.94f, 1.07f));
                NextFieldAt = FMath::Max(NextFieldAt, Now + 7);
            }
        }
        if (Now >= NextFieldAt)
        {
            NextFieldAt = Now + FieldRandom.FRandRange(19, 43);
            if (Nearby && !bBattle)
            {
                const int32 Choice = FieldRandom.RandRange(2, 5);
                if (Choice == 5)
                {
                    if (Nearby->IsSniperTeam())
                    {
                        if (Now >= NextSniperChatterAt)
                        {
                            const int32 IdlePair = FieldRandom.RandRange(0, 1) ? 15 : 7;
                            VoicePair = SniperVoicePairNumbers.IndexOfByKey(IdlePair);
                            if (VoicePair == INDEX_NONE) VoicePair = SniperVoicePairNumbers.IndexOfByKey(7);
                        }
                        else
                        {
                            VoicePair = INDEX_NONE;
                        }
                    }
                    else
                    {
                        VoicePair = FindSquadVoicePairByNumber(FieldRandom.RandRange(0, 1) ? 3 : 7);
                    }
                    if (VoicePair != INDEX_NONE)
                    {
                        SpeakingSquad = Nearby;
                        bVoiceReply = false;
                        NextVoiceLineAt = Now;
                        NextChatterAt = Now + 8;
                        if (Nearby->IsSniperTeam())
                        {
                            NextSniperChatterAt = Now + FMath::FRandRange(26.0f, 44.0f);
                        }
                    }
                }
                else
                {
                    if (Environment->IsVisibilityQA()) UE_LOG(LogTemp, Display, TEXT("VisibilityQA foley=%s"), *GetNameSafe(FieldSounds[Choice]));
                    const int32 Index = Nearby->GetTeamLeader(ERiverfrontTeam::Bravo);
                    UGameplayStatics::PlaySoundAtLocation(this, FieldSounds[Choice], Nearby->SpeakerPosition(Index),
                        0.42f, 1.0f, 0.0f, LocalVoiceAttenuation);
                }
                NextBirdAt = FMath::Max(NextBirdAt, Now + 5);
            }
        }
    }
    if (!Speaker || !Speaker->IsAlive() || Speaker->GetSide() != ERiverfrontSide::Allied || Now < NextVoiceLineAt || Now < MortarRadioTail)
    {
        return;
    }
    const bool bSniperSpeaker = Speaker->IsSniperTeam();
    const TArray<TObjectPtr<USoundBase>>& Calls = bSniperSpeaker ? SniperVoiceCalls : SquadVoiceCalls;
    const TArray<TObjectPtr<USoundBase>>& Replies = bSniperSpeaker ? SniperVoiceReplies : SquadVoiceReplies;
    const TArray<ERiverfrontSquadVoiceMood>& Moods = bSniperSpeaker ? SniperVoiceMoods : SquadVoiceMoods;

    if (!Calls.IsValidIndex(VoicePair) || !Replies.IsValidIndex(VoicePair) || !Moods.IsValidIndex(VoicePair))
    {
        SpeakingSquad.Reset();
        return;
    }

    const bool bDoingWell = IsSquadDoingWellForVoice(*Speaker, Now);
    ERiverfrontSquadVoiceMood LoggedMood = Moods[VoicePair];
    USoundBase* Voice = nullptr;

    if (!bVoiceReply)
    {
        if (Moods[VoicePair] == ERiverfrontSquadVoiceMood::HealthyOnly && !bDoingWell)
        {
            const int32 Replacement = PickSquadVoicePair(*Speaker, Now);
            if (Replacement == INDEX_NONE || !Calls.IsValidIndex(Replacement))
            {
                SpeakingSquad.Reset();
                return;
            }
            VoicePair = Replacement;
            LoggedMood = Moods[VoicePair];
        }
        if (bSniperSpeaker && Speaker->HasLivingSpotter() && !SpotterRangeCalls.IsEmpty() && FMath::FRand() < 0.60f)
        {
            // Dedicated distinct Spotter voice calls range, bearing, wind & mil hold before the deep-voiced Shooter replies!
            LastSpotterRangeIdx = (LastSpotterRangeIdx == INDEX_NONE) ? FMath::RandHelper(SpotterRangeCalls.Num())
                : (LastSpotterRangeIdx + FMath::RandRange(1, FMath::Max(1, SpotterRangeCalls.Num() - 1))) % SpotterRangeCalls.Num();
            Voice = SpotterRangeCalls[LastSpotterRangeIdx].Get();
            // Ensure the follow-up reply is always a Shooter reply (Pairs 1, 2, 4, 6, 11, 12, 14)
            static const int32 ShooterReplyPairs[] = {1, 2, 4, 6, 11, 12, 14};
            const int32 PickedReplyIdx = SniperVoicePairNumbers.IndexOfByKey(ShooterReplyPairs[FMath::RandHelper(UE_ARRAY_COUNT(ShooterReplyPairs))]);
            if (PickedReplyIdx != INDEX_NONE && Replies.IsValidIndex(PickedReplyIdx))
            {
                VoicePair = PickedReplyIdx;
            }
        }
        else
        {
            Voice = Calls[VoicePair].Get();
        }
    }
    else
    {
        if (Speaker->GetLivingSoldierCount() < 2)
        {
            SpeakingSquad.Reset();
            return;
        }
        if (Moods[VoicePair] == ERiverfrontSquadVoiceMood::HealthyOnly && !bDoingWell)
        {
            int32 UnderFireIdx = bSniperSpeaker
                ? SniperVoicePairNumbers.IndexOfByKey(8)
                : FindSquadVoicePairByNumber(14);
            if (bSniperSpeaker && UnderFireIdx == INDEX_NONE)
            {
                UnderFireIdx = SniperVoicePairNumbers.IndexOfByKey(6);
            }
            if (UnderFireIdx != INDEX_NONE && Replies.IsValidIndex(UnderFireIdx))
            {
                Voice = Replies[UnderFireIdx].Get();
                LoggedMood = Moods[UnderFireIdx];
            }
            else
            {
                SpeakingSquad.Reset();
                return;
            }
        }
        else
        {
            Voice = Replies[VoicePair].Get();
        }
    }

    if (!Voice)
    {
        SpeakingSquad.Reset();
        return;
    }

    const TCHAR* MoodName = TEXT("General");
    switch (LoggedMood)
    {
    case ERiverfrontSquadVoiceMood::HealthyOnly:
        MoodName = TEXT("HealthyOnly");
        break;
    case ERiverfrontSquadVoiceMood::UnderPressure:
        MoodName = TEXT("UnderPressure");
        break;
    default:
        break;
    }

    const int32 Leader = bSniperSpeaker
        ? FMath::Clamp(bVoiceReply ? 0 : 1, 0, FMath::Max(0, Speaker->GetSoldierCount() - 1))
        : Speaker->GetTeamLeader(bVoiceReply ? ERiverfrontTeam::Bravo : ERiverfrontTeam::Alpha);
    UGameplayStatics::PlaySoundAtLocation(this, Voice, Speaker->SpeakerPosition(Leader), bSniperSpeaker ? 0.90f : 0.95f, 1.0f, 0.0f, WeaponAttenuation);
    MeleeVoiceBusyUntil = FMath::Max(MeleeVoiceBusyUntil, VoiceClock + FMath::Max(0.85, static_cast<double>(Voice->GetDuration())) + 0.30);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SQUAD_VOICE squad=%s speaker=%s cue=%s mood=%s killed=%d wounded=%d incap=%d"),
        *Speaker->GetCallsign(), bSniperSpeaker ? (bVoiceReply ? TEXT("SNIPER") : TEXT("SPOTTER")) : (bVoiceReply ? TEXT("BRAVO") : TEXT("ALPHA")),
        *Voice->GetName(), MoodName,
        Speaker->GetKilledSoldierCount(), Speaker->GetWoundedSoldierCount(), Speaker->GetIncapacitatedSoldierCount());
    if (bVoiceReply)
    {
        SpeakingSquad.Reset();
    }
    else
    {
        bVoiceReply = true;
        NextVoiceLineAt = Now + Voice->GetDuration() + FMath::FRandRange(0.16f, 0.47f);
    }
}

void ARiverfrontController::EmitShot(ARiverfrontUnit& Attacker, const ARiverfrontUnit& Target, int32 SoldierIndex,
    double Now, int32 AudioVariation)
{
    const bool bBlackHawk = Attacker.IsBlackHawk();
    const bool bDShK = Attacker.IsDShK() || Attacker.IsTechnical();
    const bool bApache = Attacker.IsApache();
    const bool bSupport = bApache || bDShK;
    const bool bArmor = Attacker.IsVehicle() && !Attacker.IsAircraft() && !Attacker.IsTechnical();
    const ERiverfrontSquadWeapon Weapon = (bArmor || bBlackHawk || bSupport) ? ERiverfrontSquadWeapon::M4A1 : Attacker.GetSoldierActiveWeapon(SoldierIndex);
    const bool bAutomatic = bBlackHawk || bSupport || Weapon == ERiverfrontSquadWeapon::M249SAW || Weapon == ERiverfrontSquadWeapon::PKM;
    const bool bM40 = !bArmor && !bBlackHawk && !bSupport && Weapon == ERiverfrontSquadWeapon::M40;
    const bool bSVD = !bArmor && !bBlackHawk && !bSupport && Weapon == ERiverfrontSquadWeapon::SVD;
    const bool bCarbine = !bArmor && !bBlackHawk && !bSupport && Weapon == ERiverfrontSquadWeapon::M4A1;

    // For infantry shooting infantry: NEVER fire at an enemy locked in melee or danger-close to friendlies!
    int32 SafeEnemyIdx = INDEX_NONE;
    if (Attacker.IsInfantry() && Target.IsInfantry())
    {
        if (Attacker.IsSoldierDown(SoldierIndex) || Attacker.IsSoldierInMelee(SoldierIndex))
        {
            return;
        }
        SafeEnemyIdx = Attacker.SelectBestTargetSoldier(SoldierIndex, Target);
        if (SafeEnemyIdx == INDEX_NONE)
        {
            return; // Hold rifle fire — do not shoot blindly into friendly hand-to-hand combat!
        }
    }

    const FVector Muzzle = (SafeEnemyIdx != INDEX_NONE)
        ? Attacker.FireVisualAtPoint(SoldierIndex, Target.GetSoldierWorldPos2D(SafeEnemyIdx), Now)
        : Attacker.FireVisual(SoldierIndex, Target, Now);

    // Aim directly at the safe unengaged enemy soldier when available, scaling spread down proportionally at point-blank range!
    FVector RawAim = (SafeEnemyIdx != INDEX_NONE)
        ? Target.SoldierDisplayPosition(SafeEnemyIdx)
        : Target.CombatAimPoint();
    if (!bArmor)
    {
        const FVector2D TargetPt2D = (SafeEnemyIdx != INDEX_NONE) ? Target.GetSoldierWorldPos2D(SafeEnemyIdx) : Target.GetGroundPosition();
        const FVector2D ShooterPt2D = Attacker.IsInfantry() ? Attacker.GetSoldierWorldPos2D(SoldierIndex) : Attacker.GetGroundPosition();
        const FVector2D ShotDir2D = (TargetPt2D - ShooterPt2D).GetSafeNormal();
        const FVector2D Lateral2D(-ShotDir2D.Y, ShotDir2D.X);
        const bool bTargetCovered = Environment && Environment->IsInDirectionalCover(TargetPt2D, ShooterPt2D);
        double StanceSpread = 1.0;
        if (Attacker.IsOpforInfantry())
        {
            const ERiverfrontFireStance FireStance = Attacker.GetSoldierFireStance(SoldierIndex);
            if (FireStance == ERiverfrontFireStance::OverheadBlindFire) StanceSpread = 1.75;
            else if (FireStance == ERiverfrontFireStance::HipFire) StanceSpread = 1.35;
        }
        // Tighten dispersion cleanly at close/point-blank range so rounds actually strike the target instead of spraying +/-2.4m wide!
        const double SniperSpreadMult = bM40 ? 0.18 : (bSVD ? 0.78 : 1.0);
        const double DistScale = FMath::Clamp(FVector2D::Distance(ShooterPt2D, TargetPt2D) / 14.0, 0.14, 1.0) * SniperSpreadMult;
        const double LatSpread = FMath::FRandRange(-210.0, 210.0) * StanceSpread * DistScale;
        const double DepthSpread = (bTargetCovered ? FMath::FRandRange(-100.0, 120.0) : FMath::FRandRange(-130.0, 160.0)) * StanceSpread * DistScale;
        const double HeightOffset = (SafeEnemyIdx != INDEX_NONE && DistScale < 0.45)
            ? FMath::FRandRange(-24.0, 14.0)
            : ((FMath::FRand() < 0.42f) ? FMath::FRandRange(-96.0, -45.0) : FMath::FRandRange(-36.0, 16.0));
        RawAim += FVector(ShotDir2D.X * DepthSpread + Lateral2D.X * LatSpread,
            ShotDir2D.Y * DepthSpread + Lateral2D.Y * LatSpread,
            HeightOffset);
    }

    FVector Impact = RawAim;
    FRiverfrontBulletHit SurfaceHit;
    bool bResolvedSurface = false;
    if (!bArmor && Target.IsTechnical())
    {
        // Rifle bullets striking the Hilux sheet metal spark & puff right on the truck's facing flank!
        const FVector ToShooter = (Muzzle - Target.GetActorLocation()).GetSafeNormal2D();
        const FVector RightDir = FVector::CrossProduct(FVector::UpVector, ToShooter).GetSafeNormal();
        Impact = Target.GetActorLocation()
            + ToShooter * FMath::FRandRange(65.0f, 105.0f)
            + RightDir * FMath::FRandRange(-190.0f, 190.0f)
            + FVector(0.0, 0.0, FMath::FRandRange(55.0f, 155.0f));
        SurfaceHit.WorldPos = Impact;
        SurfaceHit.Normal = ToShooter;
        SurfaceHit.Surface = ERiverfrontImpactSurface::Metal;
        SurfaceHit.bCanPockmark = false; // Local-space bullet holes are stamped onto TechnicalChassis directly!
        bResolvedSurface = true;
    }
    else if (!bArmor && Environment)
    {
        SurfaceHit = Environment->TraceBulletImpact(Muzzle, RawAim);
        Impact = SurfaceHit.WorldPos;
        bResolvedSurface = true;
    }

    const bool bSniperRound = bM40 || bSVD;
    const ERiverfrontShotKind Kind = bArmor ? ERiverfrontShotKind::Armor
        : (bSniperRound ? ERiverfrontShotKind::Sniper
        : (bAutomatic ? ERiverfrontShotKind::Automatic : ERiverfrontShotKind::Rifle));

    // Authentic military tracer cadence (sniper rounds always render their visible ballistic flight + supersonic vapor trace):
    const float TracerChance = (bArmor || bSniperRound) ? 1.0f : ((bSupport || bBlackHawk) ? 0.55f : (bAutomatic ? 0.28f : 0.20f));
    const bool bIsTracer = (FMath::FRand() < TracerChance);
    const double DistCm = FVector::Distance(Muzzle, Impact);
    const double TravelSec = bArmor ? 0.088
        : (bSniperRound ? FMath::Clamp(DistCm / 120000.0, 0.13, 0.34)
        : FMath::Clamp(DistCm / 52000.0, 0.036, 0.082));

    FRiverfrontShotEffect Fx;
    Fx.Muzzle = Muzzle;
    Fx.Impact = Impact;
    Fx.StartsAt = Now;
    Fx.Side = Attacker.GetSide();
    Fx.Kind = Kind;
    Fx.CustomTravel = TravelSec;
    Fx.bIsTracer = bIsTracer;
    Fx.bSuppressive = false;
    ShotEffects.Add(Fx);
    if (Environment && Environment->IsVisibilityQA() && Attacker.IsInfantry())
    {
        UE_LOG(LogTemp, Display, TEXT("VisibilityQA round squad=%s t=%.3f area=%d auto=%d"),
            *Attacker.GetCallsign(), Now, Fx.bSuppressive, bAutomatic);
    }

    if (bAutomatic && AudioVariation != INDEX_NONE && !bBlackHawk && !bSupport)
        Attacker.AdvanceAutomaticBurst(Now + MinimumAutomaticBurstInterval);

    // Wispy barrel gas on every sniper shot and ~58% of standard infantry shots
    if (!bArmor && !bApache && BulletPuffSystem && (bSniperRound || FMath::FRand() < 0.58f))
    {
        BulletPuffSystem->SpawnMuzzleWisp(Muzzle, (Impact - Muzzle).GetSafeNormal());
    }
    if (bResolvedSurface)
    {
        PendingBulletImpacts.Add({SurfaceHit.WorldPos, SurfaceHit.Normal, SurfaceHit.Surface, Now + TravelSec, SurfaceHit.bCanPockmark,
            bDShK ? &Attacker : nullptr, FVector2D(Muzzle) / 100, bAutomatic});
    }

    if (AudioVariation == INDEX_NONE)
    {
        return;
    }
    const bool bPKM = !bArmor && !bBlackHawk && !bSupport && Weapon == ERiverfrontSquadWeapon::PKM;
    const bool bOpforRifle = !bArmor && !bBlackHawk && !bSupport && !bAutomatic && Attacker.IsOpforInfantry();
    USoundBase* Sound = bArmor ? ArmorFireSound.Get() : RifleFireSound.Get();
    if (bDShK && DShKFireSounds.IsValidIndex(AudioVariation))
    {
        Sound = DShKFireSounds[AudioVariation];
    }
    else if (bApache && ApacheGunSounds.IsValidIndex(AudioVariation))
    {
        Sound = ApacheGunSounds[AudioVariation];
    }
    else if (bPKM && !PKMFireSounds.IsEmpty())
    {
        Sound = PKMFireSounds[AudioVariation % PKMFireSounds.Num()];
    }
    else if (bAutomatic && AutomaticFireSounds.IsValidIndex(AudioVariation))
    {
        Sound = AutomaticFireSounds[AudioVariation];
    }
    else if (bM40 && !M40FireSounds.IsEmpty())
    {
        LastM40Sound = (LastM40Sound == INDEX_NONE) ? FMath::RandHelper(M40FireSounds.Num())
            : (LastM40Sound + FMath::RandRange(1, FMath::Max(1, M40FireSounds.Num() - 1))) % M40FireSounds.Num();
        Sound = M40FireSounds[LastM40Sound];
    }
    else if (bSVD && !SVDFireSounds.IsEmpty())
    {
        LastSVDSound = (LastSVDSound == INDEX_NONE) ? FMath::RandHelper(SVDFireSounds.Num())
            : (LastSVDSound + FMath::RandRange(1, FMath::Max(1, SVDFireSounds.Num() - 1))) % SVDFireSounds.Num();
        Sound = SVDFireSounds[LastSVDSound];
    }
    else if (bOpforRifle && !AKFireSounds.IsEmpty())
    {
        LastAKSound = (LastAKSound == INDEX_NONE) ? FMath::RandHelper(AKFireSounds.Num())
            : (LastAKSound + FMath::RandRange(1, FMath::Max(1, AKFireSounds.Num() - 1))) % AKFireSounds.Num();
        Sound = AKFireSounds[LastAKSound];
    }
    else if (!bArmor && !bBlackHawk && !bSupport && !CarbineFireSounds.IsEmpty())
    {
        LastM4Sound = (LastM4Sound == INDEX_NONE) ? FMath::RandHelper(CarbineFireSounds.Num())
            : (LastM4Sound + FMath::RandRange(1, FMath::Max(1, CarbineFireSounds.Num() - 1))) % CarbineFireSounds.Num();
        Sound = CarbineFireSounds[LastM4Sound];
    }
    if (Sound)
    {
        const bool bDedicatedSniperSfx = (bM40 && !M40FireSounds.IsEmpty()) || (bSVD && !SVDFireSounds.IsEmpty());
        const float Pitch = (bDShK || bApache) ? FMath::FRandRange(0.97f, 1.03f)
            : (bBlackHawk ? 1.38f : (bArmor ? FMath::FRandRange(0.96f, 1.04f)
            : (bDedicatedSniperSfx ? FMath::FRandRange(0.97f, 1.03f)
            : (bM40 ? FMath::FRandRange(0.78f, 0.82f)
            : (bSVD ? FMath::FRandRange(0.84f, 0.88f)
            : (bPKM ? FMath::FRandRange(0.97f, 1.03f)
            : (bAutomatic ? FMath::FRandRange(0.98f, 1.03f)
            : (bOpforRifle ? FMath::FRandRange(0.96f, 1.04f) : FMath::FRandRange(0.97f, 1.03f)))))))));
        // Balanced against the user-approved DShK (0.64f); sniper rifles boom with deep canyon echo across long standoff!
        const float Volume = bArmor ? 0.74f
            : (bApache ? 0.68f
            : (bDShK ? 0.64f
            : (bBlackHawk ? 0.44f
            : ((bM40 || bSVD) ? 0.88f
            : (bPKM ? 0.58f
            : (bAutomatic ? 0.55f
            : (bOpforRifle ? 0.58f : 0.56f)))))));
        USoundAttenuation* Atten = ((bM40 || bSVD) && SniperWeaponAttenuation) ? SniperWeaponAttenuation.Get() : WeaponAttenuation.Get();
        UGameplayStatics::PlaySoundAtLocation(this, Sound, Muzzle, Volume, Pitch, 0.0f, Atten);
        if (IsAudioSyncCapture())
        {
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=%.2f pitch=%.2f"),
                FrameIndex, CaptureTime, *Sound->GetName(), Volume, Pitch);
        }
        if (bAutomatic && !bBlackHawk && !bSupport)
        {
            if (bCaptureSquad)
            {
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUTOMATIC_BURST squad=%s team=%s cue=%s start=%.3f duration=%.3f"),
                    *Attacker.GetCallsign(), Attacker.GetSoldierSpec(SoldierIndex).Team == ERiverfrontTeam::Alpha ? TEXT("ALPHA") : TEXT("BRAVO"),
                    *Sound->GetName(), Now, Sound->GetDuration());
            }
        }
        if (bAutomatic && SpeakingSquad.Get() == &Attacker)
        {
            const double BurstTail = Now + Sound->GetDuration() + 0.09;
            if (bCaptureSquad && NextVoiceLineAt < BurstTail)
            {
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_CHATTER_WAIT squad=%s cue=%s"),
                    *Attacker.GetCallsign(), *Sound->GetName());
            }
            NextVoiceLineAt = FMath::Max(NextVoiceLineAt, BurstTail);
        }
    }
}

void ARiverfrontController::ResolveSuppressionImpact(const FRiverfrontPendingBulletImpact& Hit, double Now)
{
    ARiverfrontUnit* Source = Hit.SuppressionSource.Get();
    if (!Source || !Environment) return;
    const FVector2D Impact = FVector2D(Hit.ImpactPosCm) / 100;
    const bool bHeavy = Source->IsDShK() || Source->IsTechnical();
    const bool bOpforSniper = Source->IsSniperTeam() && Source->GetSide() == ERiverfrontSide::Opfor;
    const double Reach = bHeavy ? 6.0 : (bOpforSniper ? 5.5 : (Hit.bAutomatic ? 4.0 : 3.0));
    for (ARiverfrontUnit* Unit : Units)
    {
        if (!Unit || !Unit->IsInfantry() || !Source->IsOpponent(*Unit) || Unit->IsWiped() || Unit->IsEmbarked()
            || Unit->NearestLivingSoldierDistanceM(Impact) > Reach) continue;
        double Closest = Reach;
        FVector2D NearPoint = Impact;
        for (int32 i = 0; i < Unit->GetSoldierCount(); ++i)
        {
            if (Unit->IsSoldierDown(i) || Unit->IsSoldierEvacuated(i) || Unit->IsSoldierCaptured(i)) continue;
            const FVector2D Pos = Unit->GetSoldierWorldPos2D(i);
            const double Distance = FVector2D::Distance(Pos, Impact);
            if (Distance >= Closest || !Environment->HasClearShot(Hit.Origin, Pos)) continue;
            Closest = Distance;
            NearPoint = Pos;
        }
        if (Closest >= Reach) continue;
        const bool bProtected = Environment->IsInDirectionalCover(NearPoint, Hit.Origin) || Unit->IsStackedOnBuildingWall();
        const float Strength = bHeavy ? 0.14f : (bOpforSniper ? 0.16f : (Hit.bAutomatic ? 0.052f : 0.035f));
        const float Pressure = Strength * (1.0f - float(Closest / Reach)) * (bProtected ? 0.38f : 1.0f);
        // Let staggered rounds in the same infantry volley accumulate before pressure decays.
        Unit->AddSuppressionPressure(Now, Pressure, RiverfrontPinnedHoldDuration, bHeavy ? 0.0 : 1.5);

        // Mounted guns already resolve direct damage in the normal volley path.
        if (bHeavy || Closest > 1.6 || Unit->IsAnySoldierInMelee()) continue;
        const float HitChance = (bProtected ? 0.04f : 0.09f) * (PersonallySpots(*Source, *Unit) ? 1.0f : 0.2f);
        if (FMath::FRand() < HitChance)
        {
            const int32 Damage = FMath::Max(1, FMath::RoundToInt(Source->GetCombat().Damage * RiverfrontSuppressDamageMult));
            ApplyCombatDamage(*Unit, Source, Damage, false);
        }
    }
}

void ARiverfrontController::EmitSuppressiveShot(ARiverfrontUnit& Attacker, FVector2D TargetGround,
    int32 SoldierIndex, double Now, int32 AudioVariation)
{
    const ERiverfrontSquadWeapon Weapon = Attacker.GetSoldierActiveWeapon(SoldierIndex);
    const bool bAutomatic = Weapon == ERiverfrontSquadWeapon::M249SAW || Weapon == ERiverfrontSquadWeapon::PKM;
    const bool bCarbine = Weapon == ERiverfrontSquadWeapon::M4A1;
    const auto& Pattern = Attacker.GetSuppressPattern();
    const FVector2D Center = TargetGround;
    // Try exposed edges if the center is obstructed. Never fire through the obstruction.
    const int32 Attempts = Pattern.ReportAt >= 0 ? 4 : 1;
    for (int32 i = 0; i < Attempts; ++i)
    {
        TargetGround = Center + Pattern.Sample(Now, bAutomatic, SuppressionRandom);
        if (FVector2D::Distance(Attacker.GetGroundPosition(), TargetGround) <= RiverfrontSuppressMaxRange
            && Attacker.CanSoldierFireAtPoint(SoldierIndex, TargetGround)) break;
        if (i + 1 == Attempts) return;
    }
    for (const ARiverfrontUnit* Friendly : Units)
    {
        if (!Friendly || Friendly == &Attacker || Friendly->IsWiped() || Friendly->IsEmbarked()
            || Attacker.IsOpponent(*Friendly)) continue;
        if (Friendly->NearestLivingSoldierDistanceM(TargetGround) <= RiverfrontSuppressRadius) return;
    }
    Attacker.RecordShot(Now);
    if (bAutomatic && AudioVariation != INDEX_NONE && Attacker.IsAutomaticReportFire())
        Attacker.AdvanceAutomaticBurst(Now + MinimumAutomaticBurstInterval);
    const FVector Muzzle = Attacker.FireVisualAtPoint(SoldierIndex, TargetGround, Now);
    const double GroundZ = Environment ? Environment->SurfaceZ(TargetGround) * 100.0 : Muzzle.Z - 110.0;
    // Bias suppressive impacts across wall height (35..112 cm) and surrounding ground (0..22 cm) so cover takes heavy spall & dust!
    const auto HouseZ = Attacker.GetSuppressHouseZ();
    const double TargetZCm = HouseZ.IsSet() ? HouseZ.GetValue() + FMath::FRandRange(-86.,86.) : (FMath::FRand() < 0.62f)
        ? (GroundZ + FMath::FRandRange(35.0, 114.0))
        : (GroundZ + FMath::FRandRange(-6.0, 18.0));
    const FVector RawAim(
        TargetGround.X * 100.0,
        TargetGround.Y * 100.0,
        TargetZCm);

    FVector Impact = RawAim;
    FRiverfrontBulletHit SurfaceHit;
    bool bResolvedSurface = false;
    if (Environment)
    {
        SurfaceHit = Environment->TraceBulletImpact(Muzzle, RawAim);
        Impact = SurfaceHit.WorldPos;
        bResolvedSurface = true;
    }

    const bool bM40 = (Weapon == ERiverfrontSquadWeapon::M40);
    const bool bSVD = (Weapon == ERiverfrontSquadWeapon::SVD);
    const bool bSniperRound = bM40 || bSVD;
    const ERiverfrontShotKind Kind = bSniperRound ? ERiverfrontShotKind::Sniper
        : (bAutomatic ? ERiverfrontShotKind::Automatic : ERiverfrontShotKind::Rifle);
    // Slightly higher tracer ratio (~34% auto, ~24% rifle); sniper rounds always render visible flight trace
    const float TracerChance = bSniperRound ? 1.0f : (bAutomatic ? 0.36f : 0.24f);
    const bool bIsTracer = (FMath::FRand() < TracerChance);
    const double DistCm = FVector::Distance(Muzzle, Impact);
    const double TravelSec = bSniperRound
        ? FMath::Clamp(DistCm / 120000.0, 0.13, 0.34)
        : FMath::Clamp(DistCm / 52000.0, 0.036, 0.082);

    FRiverfrontShotEffect Fx;
    Fx.Muzzle = Muzzle;
    Fx.Impact = Impact;
    Fx.StartsAt = Now;
    Fx.Side = Attacker.GetSide();
    Fx.Kind = Kind;
    Fx.CustomTravel = TravelSec;
    Fx.bIsTracer = bIsTracer;
    Fx.bSuppressive = true;
    ShotEffects.Add(Fx);
    if (Environment && Environment->IsVisibilityQA() && Attacker.IsInfantry())
    {
        UE_LOG(LogTemp, Display, TEXT("VisibilityQA round squad=%s t=%.3f area=%d auto=%d"),
            *Attacker.GetCallsign(), Now, Fx.bSuppressive, bAutomatic);
    }

    if (BulletPuffSystem && (bSniperRound || FMath::FRand() < 0.65f))
    {
        BulletPuffSystem->SpawnMuzzleWisp(Muzzle, (Impact - Muzzle).GetSafeNormal());
    }
    if (bResolvedSurface)
    {
        PendingBulletImpacts.Add({SurfaceHit.WorldPos, SurfaceHit.Normal, SurfaceHit.Surface, Now + TravelSec, SurfaceHit.bCanPockmark,
            Attacker.IsFlankBurstActive(Now) ? nullptr : &Attacker, FVector2D(Muzzle) / 100, bAutomatic});
    }

    if (AudioVariation == INDEX_NONE)
    {
        return;
    }
    const bool bPKM = (Weapon == ERiverfrontSquadWeapon::PKM);
    const bool bOpforRifle = !bAutomatic && Attacker.IsOpforInfantry();
    USoundBase* Sound = RifleFireSound.Get();
    if (bPKM && !PKMFireSounds.IsEmpty())
    {
        Sound = PKMFireSounds[AudioVariation % PKMFireSounds.Num()];
    }
    else if (bAutomatic && AutomaticFireSounds.IsValidIndex(AudioVariation))
    {
        Sound = AutomaticFireSounds[AudioVariation];
    }
    else if (bM40 && !M40FireSounds.IsEmpty())
    {
        LastM40Sound = (LastM40Sound == INDEX_NONE) ? FMath::RandHelper(M40FireSounds.Num())
            : (LastM40Sound + FMath::RandRange(1, FMath::Max(1, M40FireSounds.Num() - 1))) % M40FireSounds.Num();
        Sound = M40FireSounds[LastM40Sound];
    }
    else if (bSVD && !SVDFireSounds.IsEmpty())
    {
        LastSVDSound = (LastSVDSound == INDEX_NONE) ? FMath::RandHelper(SVDFireSounds.Num())
            : (LastSVDSound + FMath::RandRange(1, FMath::Max(1, SVDFireSounds.Num() - 1))) % SVDFireSounds.Num();
        Sound = SVDFireSounds[LastSVDSound];
    }
    else if (bOpforRifle && !AKFireSounds.IsEmpty())
    {
        LastAKSound = (LastAKSound == INDEX_NONE) ? FMath::RandHelper(AKFireSounds.Num())
            : (LastAKSound + FMath::RandRange(1, FMath::Max(1, AKFireSounds.Num() - 1))) % AKFireSounds.Num();
        Sound = AKFireSounds[LastAKSound];
    }
    else if (!CarbineFireSounds.IsEmpty())
    {
        LastM4Sound = (LastM4Sound == INDEX_NONE) ? FMath::RandHelper(CarbineFireSounds.Num())
            : (LastM4Sound + FMath::RandRange(1, FMath::Max(1, CarbineFireSounds.Num() - 1))) % CarbineFireSounds.Num();
        Sound = CarbineFireSounds[LastM4Sound];
    }
    if (Sound)
    {
        const bool bDedicatedSniperSfx = (bM40 && !M40FireSounds.IsEmpty()) || (bSVD && !SVDFireSounds.IsEmpty());
        const float Pitch = bDedicatedSniperSfx ? FMath::FRandRange(0.97f, 1.03f)
            : (bM40 ? FMath::FRandRange(0.78f, 0.82f)
            : (bSVD ? FMath::FRandRange(0.84f, 0.88f) : FMath::FRandRange(0.97f, 1.03f)));
        const float Volume = (bM40 || bSVD) ? 0.86f : (bPKM ? 0.58f : (bAutomatic ? 0.55f : (bOpforRifle ? 0.56f : 0.54f)));
        USoundAttenuation* Atten = ((bM40 || bSVD) && SniperWeaponAttenuation) ? SniperWeaponAttenuation.Get() : WeaponAttenuation.Get();
        UGameplayStatics::PlaySoundAtLocation(this, Sound, Muzzle, Volume, Pitch, 0.0f, Atten);
        if (IsAudioSyncCapture())
        {
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=%.2f pitch=%.2f"),
                FrameIndex, CaptureTime, *Sound->GetName(), Volume, Pitch);
        }
    }
}

void ARiverfrontController::LaunchGrenade(ARiverfrontUnit& Attacker, ARiverfrontUnit& Target, int32 SoldierIndex, double Now, int32 Damage)
{
    const bool bMounted = Attacker.IsHumvee();
    const bool bRPG = !bMounted && Attacker.IsInfantry() && Attacker.GetSoldierSpec(SoldierIndex).Weapon == ERiverfrontSquadWeapon::RPG;
    const FVector2D LaunchPoint = bMounted ? Attacker.GetGroundPosition() : Attacker.GetSoldierWorldPos2D(SoldierIndex);
    if (Target.IsWiped() || (!bRPG && !Riverfront40mmInRange(LaunchPoint, Target.GetGroundPosition()))) return;
    const FVector Muzzle = Attacker.FireVisual(SoldierIndex, Target, Now, true);
    const double TacticalDistM = FVector2D::Distance(Attacker.GetGroundPosition(), Target.GetGroundPosition()) * RiverfrontTacticalMetresPerUnit;
    const double Angle = FMath::FRandRange(0.0f, 2.0f * UE_PI);
    double Offset = 120.0;
    bool bAimNearTarget = true;
    if (bRPG)
    {
        // Soviet-era Taliban RPG-7 (PG-7V) graduated range-dependent inaccuracy profile:
        // Old stockpiled warheads, worn iron sights, steep slow-rocket drop, and fin weathercocking into crosswinds
        // make RPG-7s inherently inaccurate overall and severely erratic at medium-to-long distances:
        //   <= 60 m:    dangerous close-in ambush range (1.05..2.65 m base, ~28% erratic misses 3.0..5.6 m)
        //   60..140 m:  steep quadratic degradation (2.4..8.8 m base, ~35% wind/sight misses up to 11.5 m)
        //   140..280 m: notoriously poor long-range accuracy (5.5..19.5 m base, frequent flyers up to 24 m)
        //   > 280 m:    wide unguided area scatter (11.0..28.0 m)
        if (bCaptureRPG)
        {
            bAimNearTarget = true;
            Offset = FMath::FRandRange(35.0f, 140.0f);
        }
        else if (TacticalDistM <= 60.0)
        {
            bAimNearTarget = (FMath::FRand() < 0.72f);
            Offset = bAimNearTarget ? FMath::FRandRange(105.0f, 265.0f) : FMath::FRandRange(300.0f, 560.0f);
        }
        else if (TacticalDistM <= 140.0)
        {
            const float T = static_cast<float>((TacticalDistM - 60.0) / 80.0);
            const float Grad = T * 0.35f + T * T * 0.65f;
            bAimNearTarget = (FMath::FRand() < FMath::Lerp(0.65f, 0.38f, Grad));
            Offset = bAimNearTarget
                ? FMath::FRandRange(FMath::Lerp(120.0f, 380.0f, Grad), FMath::Lerp(280.0f, 880.0f, Grad))
                : FMath::FRandRange(FMath::Lerp(340.0f, 680.0f, Grad), FMath::Lerp(620.0f, 1180.0f, Grad));
        }
        else if (TacticalDistM <= 280.0)
        {
            const float T = static_cast<float>((TacticalDistM - 140.0) / 140.0);
            const float Grad = T * 0.28f + T * T * 0.72f;
            bAimNearTarget = (FMath::FRand() < FMath::Lerp(0.32f, 0.12f, Grad));
            Offset = bAimNearTarget
                ? FMath::FRandRange(FMath::Lerp(380.0f, 920.0f, Grad), FMath::Lerp(880.0f, 1920.0f, Grad))
                : FMath::FRandRange(FMath::Lerp(720.0f, 1380.0f, Grad), FMath::Lerp(1220.0f, 2450.0f, Grad));
        }
        else
        {
            bAimNearTarget = false;
            const float T = FMath::Clamp(static_cast<float>((TacticalDistM - 280.0) / 220.0), 0.0f, 1.0f);
            Offset = FMath::FRandRange(FMath::Lerp(1100.0f, 1650.0f, T), FMath::Lerp(2300.0f, 2950.0f, T));
        }
    }
    else if (bMounted)
    {
        // Mk 19 40 mm AGL graduated dispersion profile (map metres):
        //   <= 80 m:  crisp direct-fire accuracy (0.40..1.75 m)
        //   80..220 m: quadratic growth into a tactical 40 mm beaten zone (2.1..5.8 m by 220 m)
        //   220..420 m: steep long-range scatter on the 520x520 m board (4.8..13.5 m by 420 m)
        //   > 420 m:  wide area-suppression scatter (8.0..20.0 m)
        if (TacticalDistM <= 80.0)
        {
            Offset = FMath::FRandRange(40.0f, 175.0f);
        }
        else if (TacticalDistM <= 220.0)
        {
            const float T = static_cast<float>((TacticalDistM - 80.0) / 140.0);
            const float Grad = T * 0.42f + T * T * 0.58f;
            Offset = FMath::FRandRange(FMath::Lerp(55.0f, 210.0f, Grad), FMath::Lerp(190.0f, 580.0f, Grad));
        }
        else if (TacticalDistM <= 420.0)
        {
            const float T = static_cast<float>((TacticalDistM - 220.0) / 200.0);
            const float Grad = T * 0.35f + T * T * 0.65f;
            Offset = FMath::FRandRange(FMath::Lerp(220.0f, 480.0f, Grad), FMath::Lerp(580.0f, 1350.0f, Grad));
        }
        else
        {
            const float T = FMath::Clamp(static_cast<float>((TacticalDistM - 420.0) / 280.0), 0.0f, 1.0f);
            Offset = FMath::FRandRange(FMath::Lerp(500.0f, 820.0f, T), FMath::Lerp(1350.0f, 2000.0f, T));
        }
    }
    else
    {
        // M203 40 mm underbarrel grenade launcher dispersion profile (max effective range 350 m):
        //   <= 150 m: crisp point-target accuracy
        //   150..350 m: gradually widening dispersion until dispersion is a major factor at 350 m
        if (TacticalDistM <= 150.0)
        {
            Offset = FMath::FRandRange(45.0f, 185.0f);
        }
        else
        {
            const float T = FMath::Clamp(static_cast<float>((TacticalDistM - 150.0) / 200.0), 0.0f, 1.0f);
            const float Spread = T * T * 0.45f + T * 0.55f;
            Offset = FMath::FRandRange(FMath::Lerp(80.0f, 340.0f, Spread), FMath::Lerp(210.0f, 1020.0f, Spread));
        }
    }
    FVector2D Scatter2D = (Offset / 100.0) * FVector2D(FMath::Cos(Angle), FMath::Sin(Angle));
    if (bMounted || bRPG)
    {
        // High-angle 40 mm AGL (1.28x along, 0.84x cross) & Soviet RPG-7 range-drop/crosswind scatter (1.38x along, 1.08x cross)
        const FVector2D FireDir = (Target.GetGroundPosition() - Attacker.GetGroundPosition()).GetSafeNormal();
        if (!FireDir.IsNearlyZero())
        {
            const FVector2D FireRight(-FireDir.Y, FireDir.X);
            const double AlongMult = bRPG ? 1.38 : 1.28;
            const double CrossMult = bRPG ? 1.08 : 0.84;
            const double Along = FVector2D::DotProduct(Scatter2D, FireDir) * AlongMult;
            const double Cross = FVector2D::DotProduct(Scatter2D, FireRight) * CrossMult;
            Scatter2D = FireDir * Along + FireRight * Cross;
        }
    }
    const FVector2D Ground = Target.GetGroundPosition() + Scatter2D;
    const double AimZ = Target.IsGarrisoned() && Environment->HouseAt(Ground) ? Target.CombatAimPoint().Z + FMath::FRandRange(-50.,60.)
        : Environment->SurfaceZ(Ground)*100. + (bRPG ? 52. : 4.);
    const FVector Impact = Environment->HouseImpact(Muzzle, FVector(Ground*100., AimZ));

    if (bRPG)
    {
        // Flat, fast direct-fire RPG-7 trajectory: ray-trace against intact cover so rockets impact & damage walls instead of piercing through!
        FVector LaunchMuzzle = Muzzle;
        const double MinWallClearZ = Environment->SurfaceZ(FVector2D(Muzzle.X / 100.0, Muzzle.Y / 100.0)) * 100.0 + 138.0;
        LaunchMuzzle.Z = FMath::Max(LaunchMuzzle.Z, MinWallClearZ);
        FVector DirectImpact = Impact;
        bool bBlockedByCover = false;
        if (Environment)
        {
            const FRiverfrontBulletHit CoverHit = Environment->TraceBulletImpact(LaunchMuzzle, DirectImpact);
            if (CoverHit.bHitVerticalCover && FVector::DistSquaredXY(LaunchMuzzle, CoverHit.WorldPos) >= FMath::Square(300.0))
            {
                DirectImpact = CoverHit.WorldPos;
                bBlockedByCover = true;
            }
        }
        const double DistanceCm = FVector::Distance(LaunchMuzzle, DirectImpact);
        const double FlightTime = FMath::Clamp(DistanceCm / 4400.0, 0.22, 0.95);

        ShotEffects.Add({LaunchMuzzle, DirectImpact, Now, Attacker.GetSide(), ERiverfrontShotKind::RPG});
        FRiverfrontPendingGrenade PendingRPG;
        PendingRPG.Attacker = &Attacker;
        PendingRPG.Target = &Target;
        PendingRPG.Impact = DirectImpact;
        PendingRPG.ArrivesAt = Now + FlightTime;
        PendingRPG.Damage = 12;
        PendingRPG.Kind = ERiverfrontShotKind::RPG;
        PendingRPG.bBlockedByCover = bBlockedByCover;
        PendingGrenades.Add(PendingRPG);

        // Spawn actual 3D spinning PG-7V rocket mesh with glowing exhaust flame & light fading smoke wisp
        if (ARiverfrontRPGRocket* Rocket = GetWorld()->SpawnActor<ARiverfrontRPGRocket>(LaunchMuzzle, (DirectImpact - LaunchMuzzle).Rotation()))
        {
            Rocket->Launch(LaunchMuzzle, DirectImpact, FlightTime);
        }

        // Spawn rear venturi backblast flash, sparks, and crisp grey smoke behind the RPG launcher tube
        const FVector AimDir = (DirectImpact - LaunchMuzzle).GetSafeNormal2D();
        const FVector BackblastPos = LaunchMuzzle - AimDir * 135.0;
        if (ARiverfrontGrenadeImpact* Backblast = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
                ARiverfrontGrenadeImpact::StaticClass(), FTransform(BackblastPos)))
        {
            Backblast->SetStyle(ERiverfrontImpactStyle::RPGBackblast);
            UGameplayStatics::FinishSpawningActor(Backblast, FTransform(BackblastPos));
        }
        PlaySpatialTake(RPGLaunchSounds, LastRPGLaunchSound, LaunchMuzzle, 0.88f, WeaponAttenuation);
        TriggerCameraShake(LaunchMuzzle, 0.20f);
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_RPG_LAUNCH squad=%s target=%s dist=%.0fm scatter=%.2fm time=%.3f flight=%.3f near=%d x=%.2f y=%.2f"),
            *Attacker.GetCallsign(), *Target.GetCallsign(), TacticalDistM, Scatter2D.Size(), Now, FlightTime, bAimNearTarget, Ground.X, Ground.Y);
        return;
    }

    const double GrenadeFlightTime = bMounted
        ? FMath::Clamp(0.55 + TacticalDistM / 220.0, 0.55, 2.30)
        : RiverfrontGrenadeFlight;
    constexpr double GrenadeArcHeightCm = 2160.0;
    ShotEffects.Add({Muzzle, Impact, Now, Attacker.GetSide(), ERiverfrontShotKind::Grenade, GrenadeFlightTime});
    PendingGrenades.Add({&Attacker, &Target, Impact, Now + GrenadeFlightTime, Damage});
    RecordSide40mmLaunch(Attacker.GetSide(), Target, Now, bMounted);

    // Spawn dedicated authored 3D spinning 40 mm grenade (SM_M430_40mm_Grenade for Mk 19 / SM_M406_40mm_Grenade for M203)
    // with realistic muzzle smoke puff and subtle ballistic vapor trail (replaces fake 2D HUD tracer arc!)
    if (ARiverfrontRPGRocket* Grenade3D = GetWorld()->SpawnActor<ARiverfrontRPGRocket>(Muzzle, (Impact - Muzzle).Rotation()))
    {
        Grenade3D->Launch40mmGrenade(Muzzle, Impact, GrenadeFlightTime, GrenadeArcHeightCm, bMounted);
    }

    USoundBase* LaunchSound = bMounted ? MountedGrenadeLaunchSound.Get() : GrenadeLaunchSound.Get();
    if (LaunchSound)
    {
        const float Pitch = bMounted ? FMath::FRandRange(0.97f, 1.03f) : 1.0f;
        const float LaunchVol = bMounted ? 0.62f : 0.66f;
        UGameplayStatics::PlaySoundAtLocation(this, LaunchSound, Muzzle, LaunchVol, Pitch, 0.0f, WeaponAttenuation);
        if (IsAudioSyncCapture())
        {
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=%.2f pitch=%.2f"),
                FrameIndex, CaptureTime, *LaunchSound->GetName(), LaunchVol, Pitch);
        }
    }
    const TCHAR* Team = bMounted ? TEXT("MOUNT") :
        (Attacker.GetSoldierSpec(SoldierIndex).Team == ERiverfrontTeam::Alpha ? TEXT("ALPHA") : TEXT("BRAVO"));
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_GRENADE_LAUNCH squad=%s team=%s target=%s dist=%.0fm scatter=%.2fm time=%.3f near=%d x=%.2f y=%.2f"),
        *Attacker.GetCallsign(), Team, *Target.GetCallsign(), TacticalDistM, Scatter2D.Size(), Now, bAimNearTarget, Ground.X, Ground.Y);
}

void ARiverfrontController::LaunchHandGrenade(ARiverfrontUnit& Attacker, const FVector& ReleasePos, FVector2D TargetGround,
    int32 SoldierIndex, double Now, bool bIsSmoke)
{
    if (!Environment)
    {
        return;
    }
    const FVector2D ReleaseGround(ReleasePos.X / 100.0, ReleasePos.Y / 100.0);
    const FVector2D ThrowDelta = TargetGround - ReleaseGround;
    const double HorizDistM = ThrowDelta.Size();
    const FVector2D ThrowDir = ThrowDelta.IsNearlyZero() ? FVector2D(1.0, 0.0) : ThrowDelta / HorizDistM;

    // Choose a landing bounce point on the target's side of any intervening cover wall so the grenade
    // arcs cleanly over the barrier, bounces twice on grass, and rolls into TargetGround before detonating/igniting.
    FVector2D LandGround = TargetGround;
    bool bFoundBounce = false;
    for (const double BackStep : {1.65, 1.15, 0.70})
    {
        const FVector2D Candidate = TargetGround - ThrowDir * BackStep;
        if (Environment->CanMoveTo(Candidate, 0.35f) && !Environment->IsInDirectionalCover(TargetGround, Candidate))
        {
            LandGround = Candidate;
            bFoundBounce = true;
            break;
        }
    }
    if (!bFoundBounce)
    {
        const FVector2D Lateral(-ThrowDir.Y, ThrowDir.X);
        for (const double Sign : {1.0, -1.0})
        {
            const FVector2D Candidate = TargetGround + Lateral * (Sign * 0.95);
            if (Environment->CanMoveTo(Candidate, 0.35f) && !Environment->IsInDirectionalCover(TargetGround, Candidate))
            {
                LandGround = Candidate;
                break;
            }
        }
    }

    FVector LandPos(LandGround.X * 100.0, LandGround.Y * 100.0, Environment->SurfaceZ(LandGround) * 100.0 + 7.0);
    FVector RestPos(TargetGround.X * 100.0, TargetGround.Y * 100.0, Environment->SurfaceZ(TargetGround) * 100.0 + 7.0);
    if (!bIsSmoke && Environment->FragWindow(ReleaseGround, TargetGround, LandPos, RestPos))
        UE_LOG(LogTemp,Display,TEXT("HOUSE_FRAG windowZ=%.2f insideZ=%.2f"),LandPos.Z,RestPos.Z);
    const double FlightTime = bIsSmoke
        ? FMath::Clamp(0.68 + HorizDistM * 0.0145, 0.76, 1.32)
        : FMath::Clamp(0.72 + HorizDistM * 0.0155, 0.80, 1.38);
    const double FuseTime = bIsSmoke ? RiverfrontSmokeGrenadeBounce : RiverfrontHandGrenadeFuseOnGround;

    if (ARiverfrontHandGrenade* CanisterActor = GetWorld()->SpawnActor<ARiverfrontHandGrenade>(ReleasePos, FRotator::ZeroRotator))
    {
        CanisterActor->Launch(ReleasePos, LandPos, RestPos, FlightTime, FuseTime,
            Attacker.GetSide() == ERiverfrontSide::Opfor,
            Environment->GetSurface("Olive"), Environment->GetSurface("Steel"),
            bIsSmoke, bIsSmoke ? Environment->GetSurface("SmokeYellow") : nullptr);
    }

    const ERiverfrontShotKind ThrowShotKind = bIsSmoke ? ERiverfrontShotKind::SmokeGrenade : ERiverfrontShotKind::HandGrenade;
    ShotEffects.Add({ReleasePos, LandPos, Now, Attacker.GetSide(), ThrowShotKind, FlightTime});

    FRiverfrontPendingGrenade Pending;
    Pending.Attacker = &Attacker;
    Pending.Target = nullptr;
    Pending.Impact = RestPos;
    Pending.LandedAt = Now + FlightTime;
    Pending.ArrivesAt = Now + FlightTime + FuseTime;
    Pending.Damage = bIsSmoke ? 0 : RiverfrontHandGrenadeDamage;
    Pending.Kind = ThrowShotKind;
    Pending.ThrowDir = ThrowDir;
    PendingGrenades.Add(Pending);

    // Subtle vocal callout for Allied throws when squad voice & melee voice channels are quiet
    const double VoiceClock = IsCQCShowcaseCapture() ? CaptureTime : FPlatformTime::Seconds();
    if (Attacker.GetSide() == ERiverfrontSide::Allied && ActiveMeleeDuels.IsEmpty()
        && VoiceClock >= MeleeVoiceBusyUntil && !SquadVoiceCalls.IsEmpty() && !SpeakingSquad.IsValid() && Now >= MortarRadioTail)
    {
        int32 CalloutIdx = FindSquadVoicePairByNumber(bIsSmoke ? 13 : 9);
        if (CalloutIdx == INDEX_NONE || !SquadVoiceCalls.IsValidIndex(CalloutIdx))
        {
            TArray<int32> FallbackCandidates;
            const bool bPressure = IsSquadUnderPressureForVoice(Attacker, Now);
            for (int32 Idx = 0; Idx < FMath::Min(SquadVoiceCalls.Num(), SquadVoiceMoods.Num()); ++Idx)
            {
                if (SquadVoiceMoods[Idx] == ERiverfrontSquadVoiceMood::HealthyOnly)
                {
                    continue;
                }
                if (bPressure && SquadVoiceMoods[Idx] == ERiverfrontSquadVoiceMood::UnderPressure)
                {
                    FallbackCandidates.Add(Idx);
                }
                else if (SquadVoiceMoods[Idx] == ERiverfrontSquadVoiceMood::General)
                {
                    FallbackCandidates.Add(Idx);
                }
            }
            if (!FallbackCandidates.IsEmpty())
            {
                CalloutIdx = FallbackCandidates[FMath::RandHelper(FallbackCandidates.Num())];
            }
        }
        USoundBase* Callout = SquadVoiceCalls.IsValidIndex(CalloutIdx) ? SquadVoiceCalls[CalloutIdx].Get() : nullptr;
        if (Callout)
        {
            const TCHAR* CalloutMood = (SquadVoiceMoods.IsValidIndex(CalloutIdx) && SquadVoiceMoods[CalloutIdx] == ERiverfrontSquadVoiceMood::UnderPressure)
                ? TEXT("UnderPressure") : TEXT("General");
            UGameplayStatics::PlaySoundAtLocation(this, Callout, ReleasePos, 0.85f, 1.04f, 0.0f, WeaponAttenuation);
            MeleeVoiceBusyUntil = FMath::Max(MeleeVoiceBusyUntil, VoiceClock + FMath::Max(0.85, static_cast<double>(Callout->GetDuration())) + 0.30);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SQUAD_VOICE squad=%s speaker=GRENADIER cue=%s mood=%s killed=%d wounded=%d incap=%d"),
                *Attacker.GetCallsign(), *Callout->GetName(), CalloutMood,
                Attacker.GetKilledSoldierCount(), Attacker.GetWoundedSoldierCount(), Attacker.GetIncapacitatedSoldierCount());
        }
    }

    if (bIsSmoke)
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SMOKE_GRENADE_THROW squad=%s soldier=%d side=%s dist=%.1fm flight=%.2fs bounce=%.2fs remaining=%d target=(%.1f,%.1f)"),
            *Attacker.GetCallsign(), SoldierIndex, Attacker.GetSide() == ERiverfrontSide::Allied ? TEXT("ALLIED") : TEXT("OPFOR"),
            HorizDistM, FlightTime, FuseTime, Attacker.GetSmokeGrenadeCount(), TargetGround.X, TargetGround.Y);
    }
    else
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_HAND_GRENADE_THROW squad=%s soldier=%d side=%s dist=%.1fm flight=%.2fs fuse=%.2fs remaining=%d target=(%.1f,%.1f)"),
            *Attacker.GetCallsign(), SoldierIndex, Attacker.GetSide() == ERiverfrontSide::Allied ? TEXT("ALLIED") : TEXT("OPFOR"),
            HorizDistM, FlightTime, FuseTime, Attacker.GetHandGrenadeCount(), TargetGround.X, TargetGround.Y);
    }
}

void ARiverfrontController::LaunchAT4(ARiverfrontUnit& Attacker, const FVector& MuzzlePos, const FVector& VenturiPos,
    const FVector& AimPos, int32 SoldierIndex, ARiverfrontUnit* TargetUnit, double Now)
{
    if (!GetWorld())
    {
        return;
    }
    const FVector TargetPos = Environment->HouseImpact(MuzzlePos, AimPos);
    const FVector Delta = TargetPos - MuzzlePos;
    const double DistM = FMath::Max(1.0, Delta.Size() / 100.0);
    const FVector ShotDir = Delta.IsNearlyZero() ? Attacker.GetActorForwardVector() : Delta.GetSafeNormal();
    const double FlightTime = FMath::Clamp(DistM / double(RiverfrontAT4ProjectileSpeed), 0.34, 1.55);

    // 1. High-speed spinning 84 mm HEAT projectile with light vapor & air-distortion shimmer wake
    const FVector RocketStart = MuzzlePos + ShotDir * 16.0;
    if (ARiverfrontRPGRocket* Projectile = GetWorld()->SpawnActor<ARiverfrontRPGRocket>(RocketStart, ShotDir.Rotation()))
    {
        Projectile->LaunchAT4(RocketStart, TargetPos, FlightTime);
    }

    // 2. Fiery orange-yellow + white rear venturi backblast erupting STRICTLY behind venturi cone (shooter 100% clear!)
    const FVector BackblastOrigin = VenturiPos - ShotDir * 14.0;
    if (ARiverfrontGrenadeImpact* Backblast = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
            ARiverfrontGrenadeImpact::StaticClass(), FTransform(BackblastOrigin)))
    {
        Backblast->SetStyle(ERiverfrontImpactStyle::AT4Backblast);
        Backblast->SetDirection(-ShotDir);
        UGameplayStatics::FinishSpawningActor(Backblast, FTransform(BackblastOrigin));
    }

    // 3. Compact cool-white horizontal forward muzzle mushroom cloud strictly IN FRONT of muzzle bumper!
    const FVector MuzzlePuffOrigin = MuzzlePos + ShotDir * 32.0;
    if (ARiverfrontGrenadeImpact* MuzzlePuff = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
            ARiverfrontGrenadeImpact::StaticClass(), FTransform(MuzzlePuffOrigin)))
    {
        MuzzlePuff->SetStyle(ERiverfrontImpactStyle::AT4MuzzlePuff);
        MuzzlePuff->SetDirection(ShotDir);
        UGameplayStatics::FinishSpawningActor(MuzzlePuff, FTransform(MuzzlePuffOrigin));
    }

    // 4. Thunderous real US Army M136 AT-4 84 mm recoilless launch audio + subtle backblast camera thump
    if (!AT4LaunchSounds.IsEmpty())
    {
        PlaySpatialTake(AT4LaunchSounds, LastAT4LaunchSound, MuzzlePos, 1.08f, WeaponAttenuation);
    }
    else
    {
        PlaySpatialTake(RPGLaunchSounds, LastRPGLaunchSound, MuzzlePos, 1.0f, WeaponAttenuation);
    }
    TriggerCameraShake(MuzzlePos, 0.36f);

    ShotEffects.Add({MuzzlePos, TargetPos, Now, Attacker.GetSide(), ERiverfrontShotKind::AT4, FlightTime});

    FRiverfrontPendingGrenade Pending;
    Pending.Attacker = &Attacker;
    Pending.Target = TargetUnit;
    Pending.Impact = TargetPos;
    Pending.ArrivesAt = Now + FlightTime;
    Pending.Damage = RiverfrontAT4ArmorDamage;
    Pending.Kind = ERiverfrontShotKind::AT4;
    PendingGrenades.Add(Pending);

    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AT4_LAUNCH squad=%s carrier=%d dist=%.1fm flight=%.2fs target=%s remaining=%d"),
        *Attacker.GetCallsign(), SoldierIndex, DistM, FlightTime,
        TargetUnit ? *TargetUnit->GetCallsign() : TEXT("GROUND"), Attacker.GetAT4Count());
}

void ARiverfrontController::LaunchApacheHellfire(ARiverfrontUnit& Apache, ARiverfrontUnit& Target, double Now)
{
    if (!Environment || !Apache.CanFireApacheHellfire(Now))
    {
        return;
    }
    Apache.ConsumeApacheHellfire(Now);
    const bool bStarboard = Apache.NextApachePylonStarboard();
    const FVector LaunchPos = Apache.GetApacheWeaponLaunchPos(true, bStarboard);
    // Laser-guided AGM-114 Hellfire: surgical accuracy (~0.25..0.75 m)
    const double Ang = FMath::FRandRange(0.0f, 2.0f * UE_PI);
    const double ErrM = FMath::FRandRange(0.20f, 0.70f);
    const FVector2D Impact2D = Target.GetGroundPosition() + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * ErrM;
    const FVector ImpactPos = Environment->HouseImpact(LaunchPos, FVector(Impact2D*100.,
        Target.IsGarrisoned() ? Target.CombatAimPoint().Z : (Environment->SurfaceZ(Impact2D) + .45) * 100.));

    const FVector ShotDir = (ImpactPos - LaunchPos).IsNearlyZero() ? Apache.GetActorForwardVector() : (ImpactPos - LaunchPos).GetSafeNormal();
    const double DistCm = FVector::Distance(LaunchPos, ImpactPos);
    const double FlightTime = FMath::Clamp(DistCm / 6600.0, 0.30, 1.25);

    // Real authored 3D AGM-114 Hellfire missile with sustained propulsion flame, dense smoke plume,
    // AND fiery front-and-rear pylon launch blast!
    if (ARiverfrontRPGRocket* Missile = GetWorld()->SpawnActor<ARiverfrontRPGRocket>(LaunchPos + ShotDir * 30.0, ShotDir.Rotation()))
    {
        Missile->LaunchHellfire(LaunchPos + ShotDir * 30.0, ImpactPos, FlightTime);
    }
    if (ARiverfrontGrenadeImpact* Backblast = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
            ARiverfrontGrenadeImpact::StaticClass(), FTransform(LaunchPos - ShotDir * 95.0)))
    {
        Backblast->SetStyle(ERiverfrontImpactStyle::AT4Backblast);
        Backblast->SetDirection(-ShotDir);
        UGameplayStatics::FinishSpawningActor(Backblast, FTransform(LaunchPos - ShotDir * 95.0));
        Backblast->SetActorScale3D(FVector(1.35f));
    }
    if (ARiverfrontGrenadeImpact* MuzzlePuff = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
            ARiverfrontGrenadeImpact::StaticClass(), FTransform(LaunchPos + ShotDir * 55.0)))
    {
        MuzzlePuff->SetStyle(ERiverfrontImpactStyle::AT4MuzzlePuff);
        MuzzlePuff->SetDirection(ShotDir);
        UGameplayStatics::FinishSpawningActor(MuzzlePuff, FTransform(LaunchPos + ShotDir * 55.0));
        MuzzlePuff->SetActorScale3D(FVector(1.25f));
    }
    if (!AT4LaunchSounds.IsEmpty())
    {
        LastAT4LaunchSound = (LastAT4LaunchSound + 1) % AT4LaunchSounds.Num();
        if (USoundBase* Snd = AT4LaunchSounds[LastAT4LaunchSound])
        {
            UGameplayStatics::PlaySoundAtLocation(this, Snd, LaunchPos, 1.24f, 0.88f, 0.0f, WeaponAttenuation);
            if (bCaptureCASQRFProof)
            {
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=1.24 pitch=0.88"),
                    FrameIndex, CaptureTime, *Snd->GetName());
            }
        }
    }
    else
    {
        PlaySpatialTake(RPGLaunchSounds, LastRPGLaunchSound, LaunchPos, 1.05f, WeaponAttenuation);
    }
    TriggerCameraShake(LaunchPos, 0.34f);

    ShotEffects.Add({LaunchPos, ImpactPos, Now, Apache.GetSide(), ERiverfrontShotKind::Hellfire, FlightTime});
    FRiverfrontPendingGrenade Pending;
    Pending.Attacker = &Apache;
    Pending.Target = &Target;
    Pending.Impact = ImpactPos;
    Pending.ArrivesAt = Now + FlightTime;
    Pending.Damage = 95;
    Pending.Kind = ERiverfrontShotKind::Hellfire;
    PendingGrenades.Add(Pending);

    const double NoseDeg = Apache.GetTargetAngleOffNoseDeg(Target.GetGroundPosition());
    const double Range2D = FVector2D::Distance(Apache.GetGroundPosition(), Target.GetGroundPosition());
    Notice = FString::Printf(TEXT("%s: RIFLE! AGM-114 Hellfire away on %s! (%d left)"),
        *Apache.GetCallsign(), *Target.GetCallsign(), Apache.GetApacheHellfireAmmo());
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_APACHE_HELLFIRE bird=%s target=%s nose_deg=%.1f dist=%.1f alt=%.1fm remaining=%d flight=%.2fs"),
        *Apache.GetCallsign(), *Target.GetCallsign(), NoseDeg, Range2D, Apache.GetApacheAltitude(), Apache.GetApacheHellfireAmmo(), FlightTime);
}

void ARiverfrontController::LaunchApacheHydraSalvo(ARiverfrontUnit& Apache, ARiverfrontUnit& Target, FVector2D AimCenter, double Now)
{
    if (!Environment || !Apache.CanFireApacheHydra(Now))
    {
        return;
    }
    constexpr int32 SalvoCount = 4;
    Apache.ConsumeApacheHydra(SalvoCount, Now);
    FireSingleApacheHydraRocket(Apache, &Target, AimCenter, Now);
    for (int32 i = 1; i < SalvoCount; ++i)
    {
        PendingApacheRockets.Add({&Apache, &Target, AimCenter, Now + i * 0.14});
    }
    const double NoseDeg = Apache.GetTargetAngleOffNoseDeg(AimCenter);
    const double Range2D = FVector2D::Distance(Apache.GetGroundPosition(), AimCenter);
    Notice = FString::Printf(TEXT("%s: ROCKETS AWAY! Hydra-70 salvo on %s! (%d left)"),
        *Apache.GetCallsign(), *Target.GetCallsign(), Apache.GetApacheHydraAmmo());
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_APACHE_HYDRA_SALVO bird=%s target=%s nose_deg=%.1f dist=%.1f alt=%.1fm count=%d remaining=%d"),
        *Apache.GetCallsign(), *Target.GetCallsign(), NoseDeg, Range2D, Apache.GetApacheAltitude(), SalvoCount, Apache.GetApacheHydraAmmo());
}

void ARiverfrontController::FireSingleApacheHydraRocket(ARiverfrontUnit& Apache, ARiverfrontUnit* Target, FVector2D AimCenter, double Now)
{
    if (!Environment)
    {
        return;
    }
    const bool bStarboard = Apache.NextApachePylonStarboard();
    const FVector LaunchPos = Apache.GetApacheWeaponLaunchPos(false, bStarboard);
    // Unguided 2.75" Hydra-70 rocket pod area saturation spread (2.2..6.2 m)
    const double Ang = FMath::FRandRange(0.0f, 2.0f * UE_PI);
    const double SpreadM = FMath::FRandRange(2.0f, 6.0f);
    const FVector2D Impact2D = AimCenter + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * SpreadM;
    const FVector ImpactPos = Environment->HouseImpact(LaunchPos, FVector(Impact2D*100.,
        Target && Target->IsGarrisoned() && Environment->HouseAt(Impact2D) ? Target->CombatAimPoint().Z : (Environment->SurfaceZ(Impact2D) + .18) * 100.));

    const FVector ShotDir = (ImpactPos - LaunchPos).IsNearlyZero() ? Apache.GetActorForwardVector() : (ImpactPos - LaunchPos).GetSafeNormal();
    const double DistCm = FVector::Distance(LaunchPos, ImpactPos);
    const double FlightTime = FMath::Clamp(DistCm / 5400.0, 0.30, 1.15);

    // Real authored 3D Hydra-70 2.75" rocket with sustained propulsion flame, continuous smoke plume,
    // AND scaled front-and-rear M261 rocket-pod fire & smoke blast!
    if (ARiverfrontRPGRocket* Rocket = GetWorld()->SpawnActor<ARiverfrontRPGRocket>(LaunchPos + ShotDir * 22.0, ShotDir.Rotation()))
    {
        Rocket->LaunchHydra(LaunchPos + ShotDir * 22.0, ImpactPos, FlightTime);
    }
    if (ARiverfrontGrenadeImpact* PodBackblast = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
            ARiverfrontGrenadeImpact::StaticClass(), FTransform(LaunchPos - ShotDir * 85.0)))
    {
        PodBackblast->SetStyle(ERiverfrontImpactStyle::AT4Backblast);
        PodBackblast->SetDirection(-ShotDir);
        UGameplayStatics::FinishSpawningActor(PodBackblast, FTransform(LaunchPos - ShotDir * 85.0));
        PodBackblast->SetActorScale3D(FVector(0.78f));
    }
    if (ARiverfrontGrenadeImpact* PodPuff = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
            ARiverfrontGrenadeImpact::StaticClass(), FTransform(LaunchPos + ShotDir * 42.0)))
    {
        PodPuff->SetStyle(ERiverfrontImpactStyle::AT4MuzzlePuff);
        PodPuff->SetDirection(ShotDir);
        UGameplayStatics::FinishSpawningActor(PodPuff, FTransform(LaunchPos + ShotDir * 42.0));
        PodPuff->SetActorScale3D(FVector(0.80f));
    }
    if (!AT4LaunchSounds.IsEmpty())
    {
        LastAT4LaunchSound = (LastAT4LaunchSound + 1) % AT4LaunchSounds.Num();
        if (USoundBase* Snd = AT4LaunchSounds[LastAT4LaunchSound])
        {
            const float HydraPitch = FMath::FRandRange(1.18f, 1.28f);
            UGameplayStatics::PlaySoundAtLocation(this, Snd, LaunchPos, 0.80f, HydraPitch, 0.0f, WeaponAttenuation);
            if (bCaptureCASQRFProof)
            {
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=0.80 pitch=%.2f"),
                    FrameIndex, CaptureTime, *Snd->GetName(), HydraPitch);
            }
        }
    }
    else
    {
        PlaySpatialTake(RPGLaunchSounds, LastRPGLaunchSound, LaunchPos, 0.85f, WeaponAttenuation);
    }

    ShotEffects.Add({LaunchPos, ImpactPos, Now, Apache.GetSide(), ERiverfrontShotKind::HydraRocket, FlightTime});
    FRiverfrontPendingGrenade Pending;
    Pending.Attacker = &Apache;
    Pending.Target = Target;
    Pending.Impact = ImpactPos;
    Pending.ArrivesAt = Now + FlightTime;
    Pending.Damage = 26;
    Pending.Kind = ERiverfrontShotKind::HydraRocket;
    PendingGrenades.Add(Pending);
}

void ARiverfrontController::DispenseApacheFlareSalvo(ARiverfrontUnit& Apache, int32 Count, double Now)
{
    if (!Apache.IsAlive() || Count <= 0)
    {
        return;
    }
    const int32 Clamped = FMath::Clamp(Count, 1, 8);
    SpawnSingleApacheFlare(Apache, false, Now);
    for (int32 i = 1; i < Clamped; ++i)
    {
        PendingApacheFlares.Add({&Apache, (i % 2) == 1, Now + i * 0.20});
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_APACHE_FLARES bird=%s count=%d alt=%.1fm"),
        *Apache.GetCallsign(), Clamped, Apache.GetApacheAltitude());
}

void ARiverfrontController::SpawnSingleApacheFlare(ARiverfrontUnit& Apache, bool bStarboard, double Now)
{
    (void)Now;
    const FVector LaunchPos = Apache.GetApacheFlareDispenserPos(bStarboard);
    const FVector Fwd = Apache.GetActorForwardVector();
    const FVector Right = Apache.GetActorRightVector();
    const double SideSign = bStarboard ? 1.0 : -1.0;
    // Inherit partial Apache forward momentum + crisp outward/rearward/downward M130 squib ejection impulse!
    const FVector Vel = Fwd * (Apache.GetApacheSpeed() * 52.0 - FMath::FRandRange(280.0f, 440.0f))
        + Right * (SideSign * FMath::FRandRange(520.0f, 780.0f))
        + FVector(0.0, 0.0, FMath::FRandRange(-260.0f, -90.0f));
    if (ARiverfrontCountermeasureFlare* Flare = GetWorld()->SpawnActor<ARiverfrontCountermeasureFlare>(LaunchPos, FRotator::ZeroRotator))
    {
        Flare->Launch(LaunchPos, Vel, FMath::FRandRange(3.2f, 4.1f));
    }
    if (!FlarePopSounds.IsEmpty())
    {
        LastFlarePopSound = (LastFlarePopSound + 1) % FlarePopSounds.Num();
        if (USoundBase* Snd = FlarePopSounds[LastFlarePopSound])
        {
            const float Pitch = FMath::FRandRange(0.94f, 1.08f);
            UGameplayStatics::PlaySoundAtLocation(this, Snd, LaunchPos, 0.72f, Pitch, 0.0f, WeaponAttenuation);
            if (bCaptureCASQRFProof)
            {
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=0.72 pitch=%.2f"),
                    FrameIndex, CaptureTime, *Snd->GetName(), Pitch);
            }
        }
    }
}

void ARiverfrontController::ProcessHitVocalEvents(ARiverfrontUnit& Target, double Now)
{
    TArray<FRiverfrontHitVocalEvent> Events;
    Target.ConsumePendingHitVocalEvents(Events);
    if (Events.IsEmpty())
    {
        return;
    }

    const double VoiceClock = IsCQCShowcaseCapture() ? CaptureTime : FPlatformTime::Seconds();
    const bool bAllied = (Target.GetSide() == ERiverfrontSide::Allied);
    double& LastSideAt = bAllied ? LastUSHitVocalAt : LastOpforHitVocalAt;
    if ((VoiceClock - LastSideAt) < 1.65 || (VoiceClock - LastAnyHitVocalAt) < 0.55)
    {
        return;
    }

    // Highest priority event from this volley: Incapacitated > Killed > Limping
    const FRiverfrontHitVocalEvent* Best = &Events[0];
    auto EventRank = [](const FRiverfrontHitVocalEvent& Ev) -> int32
    {
        if (Ev.bIncapacitated) return 3;
        if (Ev.bKilled) return 2;
        return 1;
    };
    for (int32 i = 1; i < Events.Num(); ++i)
    {
        if (EventRank(Events[i]) > EventRank(*Best))
        {
            Best = &Events[i];
        }
    }

    USoundBase* Played = nullptr;
    const TCHAR* Kind = Best->bKilled ? TEXT("KIA") : (Best->bIncapacitated ? TEXT("INCAP") : TEXT("WND"));
    if (bAllied)
    {
        const bool bCallMedicForKIA = Best->bKilled && Target.GetLivingSoldierCount() >= 2
            && !USHitWoundedSounds.IsEmpty() && FMath::FRand() < 0.30f;
        if (bCallMedicForKIA)
        {
            Played = USHitWoundedSounds.Last().Get();
            if (Played)
            {
                UGameplayStatics::PlaySoundAtLocation(this, Played, Best->WorldPosCm, 1.18f, 1.0f, 0.0f, LocalVoiceAttenuation);
            }
            Kind = TEXT("MAN_DOWN_CALL");
        }
        else if (Best->bKilled)
        {
            Played = PlaySpatialTake(USHitDeathSounds, LastUSHitDeathSound, Best->WorldPosCm, 1.18f, LocalVoiceAttenuation);
        }
        else if (Best->bIncapacitated)
        {
            Played = PlaySpatialTake(USHitWoundedSounds, LastUSHitWoundedSound, Best->WorldPosCm, 1.18f, LocalVoiceAttenuation);
        }
        else
        {
            // Self-limping hit: exclude index 5 ("MEDIC! Man down!") which belongs to downed/incap calls
            const int32 SelfCount = FMath::Max(1, USHitWoundedSounds.Num() - 1);
            TArray<TObjectPtr<USoundBase>> SelfBank;
            for (int32 i = 0; i < SelfCount && i < USHitWoundedSounds.Num(); ++i)
            {
                SelfBank.Add(USHitWoundedSounds[i]);
            }
            Played = PlaySpatialTake(SelfBank, LastUSHitWoundedSound, Best->WorldPosCm, 1.14f, LocalVoiceAttenuation);
        }
    }
    else
    {
        if (Best->bKilled)
        {
            Played = PlaySpatialTake(OpforHitDeathSounds, LastOpforHitDeathSound, Best->WorldPosCm, 1.12f, LocalVoiceAttenuation);
        }
        else
        {
            Played = PlaySpatialTake(OpforHitWoundedSounds, LastOpforHitWoundedSound, Best->WorldPosCm, 1.12f, LocalVoiceAttenuation);
        }
    }

    if (!Played)
    {
        return;
    }
    LastSideAt = VoiceClock;
    LastAnyHitVocalAt = VoiceClock;
    HitVocalBusyUntil = VoiceClock + FMath::Max(0.8, static_cast<double>(Played->GetDuration())) + 0.25;
    NextVoiceLineAt = FMath::Max(NextVoiceLineAt, Now + 2.0);
    if (bAllied)
    {
        ++HitVocalCountUS;
    }
    else
    {
        ++HitVocalCountOpfor;
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_HIT_VOCAL side=%s unit=%s kind=%s cue=%s dur=%.2f"),
        bAllied ? TEXT("ALLIED") : TEXT("OPFOR"), *Target.GetCallsign(), Kind, *Played->GetName(), Played->GetDuration());
}

USoundBase* ARiverfrontController::PlaySpatialTake(const TArray<TObjectPtr<USoundBase>>& Bank, int32& Last,
    const FVector& Position, float Volume, USoundAttenuation* Attenuation)
{
    if (Bank.IsEmpty())
    {
        return nullptr;
    }
    Last = Bank.Num() > 1 && Last != INDEX_NONE ? (Last + FMath::RandRange(1, Bank.Num() - 1)) % Bank.Num()
                                                : FMath::RandHelper(Bank.Num());
    USoundBase* Sound = Bank[Last];
    UGameplayStatics::PlaySoundAtLocation(this, Sound, Position, Volume, 1.0f, 0.0f, Attenuation);
    if (IsAudioSyncCapture() && Sound)
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=%.2f pitch=1.00"),
            FrameIndex, CaptureTime, *Sound->GetName(), Volume);
    }
    return Sound;
}

void ARiverfrontController::ResolveGrenadeImpacts(double Now)
{
    for (FRiverfrontPendingGrenade& Grenade : PendingGrenades)
    {
        const bool bHandThrown = Grenade.Kind == ERiverfrontShotKind::HandGrenade || Grenade.Kind == ERiverfrontShotKind::SmokeGrenade;
        if (bHandThrown && !Grenade.bBounceCuePlayed && Now >= Grenade.LandedAt)
        {
            Grenade.bBounceCuePlayed = true;
            if (GrenadeLaunchSound)
            {
                // Subtle soft ground-landing thud cue as the canister bounces/rolls before detonation or ignition
                UGameplayStatics::PlaySoundAtLocation(this, GrenadeLaunchSound, Grenade.Impact, 0.14f, 1.55f, 0.0f, WeaponAttenuation);
            }
        }
    }

    TArray<TPair<uint32, FVector>, TInlineAllocator<4>> MortarImpacts;
    TArray<TPair<uint32, FVector>, TInlineAllocator<4>> HeavyArtyImpacts;
    PendingGrenades.RemoveAll([this, Now, &MortarImpacts, &HeavyArtyImpacts](const FRiverfrontPendingGrenade& Grenade)
    {
        if (Now < Grenade.ArrivesAt)
        {
            return false;
        }
        const ARiverfrontUnit* Attacker = Grenade.Attacker.Get();
        if (Environment && !bEncounterEnded) Environment->DamageHouse(Grenade.Impact, Grenade.Kind, Now);
        if (Grenade.Kind == ERiverfrontShotKind::SmokeGrenade)
        {
            if (ARiverfrontGrenadeImpact* IgnitionPuff = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
                    ARiverfrontGrenadeImpact::StaticClass(), FTransform(Grenade.Impact)))
            {
                IgnitionPuff->SetStyle(ERiverfrontImpactStyle::SmokeIgnition);
                UGameplayStatics::FinishSpawningActor(IgnitionPuff, FTransform(Grenade.Impact));
            }
            if (ARiverfrontSmokeCloud* Cloud = GetWorld()->SpawnActor<ARiverfrontSmokeCloud>(Grenade.Impact, FRotator::ZeroRotator))
            {
                Cloud->Initialize(Environment, Grenade.Impact, Grenade.ThrowDir);
            }
            if (GrenadeLaunchSound)
            {
                // Crisp muffled M18 smoke fuze ignition pop
                UGameplayStatics::PlaySoundAtLocation(this, GrenadeLaunchSound, Grenade.Impact, 0.24f, 1.45f, 0.0f, WeaponAttenuation);
            }
            const FVector2D Impact2D(Grenade.Impact.X / 100.0, Grenade.Impact.Y / 100.0);
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SMOKE_IGNITE time=%.3f x=%.1f y=%.1f"), Now, Impact2D.X, Impact2D.Y);
            return true;
        }
        if (Grenade.Kind == ERiverfrontShotKind::HandGrenade)
        {
            if (ARiverfrontGrenadeImpact* Blast = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
                    ARiverfrontGrenadeImpact::StaticClass(), FTransform(Grenade.Impact)))
            {
                Blast->SetStyle(ERiverfrontImpactStyle::HandGrenade);
                UGameplayStatics::FinishSpawningActor(Blast, FTransform(Grenade.Impact));
            }
            USoundBase* FragCue = PlaySpatialTake(GrenadeImpactSounds, LastGrenadeImpactSound, Grenade.Impact, 1.00f, WeaponAttenuation);
            int32 Affected = 0;
            bool bHitFriendlyAllied = false;
            const FVector2D Impact2D(Grenade.Impact.X / 100.0, Grenade.Impact.Y / 100.0);
            if (Environment)
            {
                if (!Environment->HouseAt(Impact2D)) Environment->AddBlastCrater(Impact2D, 1.85f);
            }
            TriggerCameraShake(Grenade.Impact, 0.46f);
            if (!bEncounterEnded)
            {
                for (ARiverfrontUnit* Unit : Units)
                {
                    if (!Unit->IsAlive() || Unit->IsEmbarked() || Unit->IsAircraft())
                    {
                        continue;
                    }
                    const double CenterDist = FVector2D::Distance(Unit->GetGroundPosition(), Impact2D);
                    const auto* House = Environment->HouseAt(Impact2D);
                    if (House)
                    {
                        const int32 Floor = Grenade.Impact.Z / 100 - House->Base > 3 ? 1 : 0;
                        if (House->Occupants[Floor].Get() != Unit) continue;
                        Unit->TakeVolleyDamage(Grenade.Damage, Attacker, true, ERiverfrontDamageClass::Explosive40mm);
                        Unit->ApplyHeavySuppression(Now, 4);
                        ++Affected;
                        continue;
                    }
                    const double SoldierDist = Unit->NearestLivingSoldierDistanceM(Impact2D);
                    const double EffectiveDist = FMath::Min(CenterDist, SoldierDist + 0.75);
                    if (EffectiveDist <= RiverfrontHandGrenadeBlastRadius)
                    {
                        const double Falloff = FMath::Clamp(1.0 - EffectiveDist / (RiverfrontHandGrenadeBlastRadius * 1.25), 0.38, 1.0);
                        int32 BlastDamage = FMath::Max(6, FMath::RoundToInt(Grenade.Damage * Falloff));
                        if (Unit->IsVehicle() && !Unit->IsHumvee() && !Unit->IsTechnical())
                        {
                            // Frag shrapnel barely scratches heavy armored hulls
                            BlastDamage = FMath::Max(1, FMath::RoundToInt(BlastDamage * 0.12));
                        }
                        const bool bFriendlyFire = Attacker && Unit->GetSide() == Attacker->GetSide();
                        if (bFriendlyFire && Unit->GetSide() == ERiverfrontSide::Allied)
                        {
                            bHitFriendlyAllied = true;
                        }
                        ApplyCombatDamage(*Unit, Attacker, BlastDamage, true, ERiverfrontDamageClass::Explosive40mm);
                        Unit->ApplySuppression(Now, 4.5);
                        ++Affected;
                        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_HAND_GRENADE_HIT target=%s dmg=%d dist=%.1fm friendly_fire=%d hp=%d"),
                            *Unit->GetCallsign(), BlastDamage, EffectiveDist, bFriendlyFire ? 1 : 0, Unit->GetCombat().Health);
                    }
                }
            }
            if (bHitFriendlyAllied)
            {
                Notice = TEXT("DANGER CLOSE! Friendly squad caught in frag blast!");
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_HAND_GRENADE_DETONATE affected=%d time=%.3f x=%.1f y=%.1f cue=%s"),
                Affected, Now, Impact2D.X, Impact2D.Y, *GetNameSafe(FragCue));
            return true;
        }
        if (Grenade.Kind == ERiverfrontShotKind::RPG)
        {
            if (ARiverfrontGrenadeImpact* Blast = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
                    ARiverfrontGrenadeImpact::StaticClass(), FTransform(Grenade.Impact)))
            {
                Blast->SetStyle(ERiverfrontImpactStyle::RPGShrapnel);
                UGameplayStatics::FinishSpawningActor(Blast, FTransform(Grenade.Impact));
            }
            USoundBase* RPGCue = PlaySpatialTake(RPGImpactSounds, LastRPGImpactSound, Grenade.Impact, 1.08f, WeaponAttenuation);
            if (Environment)
            {
                const FVector2D RPGImpact2D(Grenade.Impact.X / 100.0, Grenade.Impact.Y / 100.0);
                Environment->AddBlastCrater(RPGImpact2D, 2.45f);
                Environment->ApplyCoverExplosionDamage(RPGImpact2D, 2.15f, 2);
            }
            TriggerCameraShake(Grenade.Impact, 0.78f);
            int32 Affected = 0;
            if (!bEncounterEnded)
            {
                const FVector2D AttackerPos = Attacker ? Attacker->GetGroundPosition() : FVector2D(Grenade.Impact.X / 100.0, Grenade.Impact.Y / 100.0);
                for (ARiverfrontUnit* Unit : Units)
                {
                    if (Unit->IsAlive() && !Unit->IsEmbarked() &&
                        FVector::DistSquaredXY(Unit->GetActorLocation(), Grenade.Impact) <= FMath::Square(320.0))
                    {
                        // If the RPG impacted intact cover and the wall is still standing, it absorbs the rocket instead of piercing through!
                        if (Grenade.bBlockedByCover && Unit->IsInfantry() && Environment
                            && Environment->IsInDirectionalCover(Unit->GetGroundPosition(), AttackerPos))
                        {
                            Unit->ApplySuppression(Now, 2.2);
                            continue;
                        }
                        ApplyCombatDamage(*Unit, Attacker, Grenade.Damage, true, ERiverfrontDamageClass::HeavyAntiArmor);
                        ++Affected;
                    }
                }
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_RPG_IMPACT affected=%d time=%.3f cue=%s"), Affected, Now, *GetNameSafe(RPGCue));
            return true;
        }
        if (Grenade.Kind == ERiverfrontShotKind::AT4)
        {
            if (ARiverfrontGrenadeImpact* Blast = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
                    ARiverfrontGrenadeImpact::StaticClass(), FTransform(Grenade.Impact)))
            {
                Blast->SetStyle(ERiverfrontImpactStyle::AT4Impact);
                UGameplayStatics::FinishSpawningActor(Blast, FTransform(Grenade.Impact));
            }
            USoundBase* AT4Cue = !AT4ImpactSounds.IsEmpty()
                ? PlaySpatialTake(AT4ImpactSounds, LastAT4ImpactSound, Grenade.Impact, 1.18f, WeaponAttenuation)
                : PlaySpatialTake(RPGImpactSounds, LastRPGImpactSound, Grenade.Impact, 1.10f, WeaponAttenuation);
            int32 Affected = 0;
            const FVector2D Impact2D(Grenade.Impact.X / 100.0, Grenade.Impact.Y / 100.0);
            if (Environment)
            {
                Environment->AddBlastCrater(Impact2D, 3.10f);
                Environment->ApplyCoverExplosionDamage(Impact2D, 2.20f, 2);
            }
            TriggerCameraShake(Grenade.Impact, 1.15f);
            if (!bEncounterEnded)
            {
                ARiverfrontUnit* DirectTarget = Grenade.Target.Get();
                for (ARiverfrontUnit* Unit : Units)
                {
                    if (!Unit->IsAlive() || Unit->IsEmbarked() || Unit->IsAircraft())
                    {
                        continue;
                    }
                    const double CenterDist = FVector2D::Distance(Unit->GetGroundPosition(), Impact2D);
                    const double SoldierDist = Unit->IsInfantry() ? Unit->NearestLivingSoldierDistanceM(Impact2D) : CenterDist;
                    const double EffectiveDist = FMath::Min(CenterDist, SoldierDist + 0.75);
                    const bool bDirectHit = (Unit == DirectTarget && EffectiveDist <= RiverfrontAT4BlastRadius + 2.0);
                    if (bDirectHit || EffectiveDist <= RiverfrontAT4BlastRadius)
                    {
                        int32 HitDamage = RiverfrontAT4BlastDamage;
                        if (Unit->IsTechnical())
                        {
                            HitDamage = RiverfrontAT4TechnicalDamage;
                        }
                        else if (Unit->IsVehicle() || Unit->IsDShK())
                        {
                            // Shaped-charge 84 mm HEAT penetrates armored hulls & heavy weapon emplacements
                            HitDamage = bDirectHit ? RiverfrontAT4ArmorDamage
                                : FMath::Max(20, FMath::RoundToInt(RiverfrontAT4ArmorDamage * 0.72));
                        }
                        else
                        {
                            const double Falloff = FMath::Clamp(1.0 - EffectiveDist / (RiverfrontAT4BlastRadius * 1.25), 0.42, 1.0);
                            HitDamage = FMath::Max(12, FMath::RoundToInt(RiverfrontAT4BlastDamage * Falloff));
                        }
                        ApplyCombatDamage(*Unit, Attacker, HitDamage, true, ERiverfrontDamageClass::HeavyAntiArmor);
                        if (Unit->IsInfantry())
                        {
                            Unit->ApplySuppression(Now, 4.5);
                        }
                        ++Affected;
                        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AT4_HIT target=%s dmg=%d dist=%.1fm hp=%d"),
                            *Unit->GetCallsign(), HitDamage, EffectiveDist, Unit->GetCombat().Health);
                    }
                }
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AT4_IMPACT affected=%d time=%.3f cue=%s"), Affected, Now, *GetNameSafe(AT4Cue));
            return true;
        }
        if (Grenade.Kind == ERiverfrontShotKind::Hellfire || Grenade.Kind == ERiverfrontShotKind::HydraRocket)
        {
            const bool bHellfire = (Grenade.Kind == ERiverfrontShotKind::Hellfire);
            if (ARiverfrontGrenadeImpact* Blast = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
                    ARiverfrontGrenadeImpact::StaticClass(), FTransform(Grenade.Impact)))
            {
                Blast->SetStyle(bHellfire ? ERiverfrontImpactStyle::AT4Impact : ERiverfrontImpactStyle::HydraImpact);
                UGameplayStatics::FinishSpawningActor(Blast, FTransform(Grenade.Impact));
            }
            if (!AT4ImpactSounds.IsEmpty())
            {
                LastAT4ImpactSound = (LastAT4ImpactSound + 1) % AT4ImpactSounds.Num();
                if (USoundBase* Snd = AT4ImpactSounds[LastAT4ImpactSound])
                {
                    const float ImpVol = bHellfire ? 1.32f : 0.94f;
                    const float ImpPitch = bHellfire ? 0.90f : FMath::FRandRange(1.12f, 1.22f);
                    UGameplayStatics::PlaySoundAtLocation(this, Snd, Grenade.Impact, ImpVol, ImpPitch, 0.0f, WeaponAttenuation);
                    if (bCaptureCASQRFProof)
                    {
                        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=%.2f pitch=%.2f"),
                            FrameIndex, CaptureTime, *Snd->GetName(), ImpVol, ImpPitch);
                    }
                }
            }
            else
            {
                PlaySpatialTake(RPGImpactSounds, LastRPGImpactSound, Grenade.Impact, bHellfire ? 1.22f : 0.96f, WeaponAttenuation);
            }
            const FVector2D Impact2D(Grenade.Impact.X / 100.0, Grenade.Impact.Y / 100.0);
            if (Environment)
            {
                if (bHellfire && Environment->IsNaturalValley())
                {
                    Environment->AddHeavyCoverCrater(Impact2D, 3.25f);
                }
                else
                {
                    Environment->AddBlastCrater(Impact2D, bHellfire ? 3.80f : 2.35f);
                }
                Environment->ApplyCoverExplosionDamage(Impact2D, bHellfire ? 2.80f : 1.85f, bHellfire ? 3 : 2);
            }
            TriggerCameraShake(Grenade.Impact, bHellfire ? 1.35f : 0.65f);
            int32 Affected = 0;
            if (!bEncounterEnded)
            {
                const double BlastRadM = bHellfire ? 5.8 : 5.2;
                ARiverfrontUnit* DirectTarget = Grenade.Target.Get();
                for (ARiverfrontUnit* Unit : Units)
                {
                    if (!Unit->IsAlive() || Unit->IsEmbarked() || Unit->IsAircraft())
                    {
                        continue;
                    }
                    const double CenterDist = FVector2D::Distance(Unit->GetGroundPosition(), Impact2D);
                    const double SoldierDist = Unit->IsInfantry() ? Unit->NearestLivingSoldierDistanceM(Impact2D) : CenterDist;
                    const double EffectiveDist = FMath::Min(CenterDist, SoldierDist + 0.75);
                    const bool bDirectHit = bHellfire && (Unit == DirectTarget && EffectiveDist <= BlastRadM + 2.5);
                    if (bDirectHit || EffectiveDist <= BlastRadM)
                    {
                        int32 HitDmg = Grenade.Damage;
                        if (bHellfire)
                        {
                            if (Unit->IsVehicle() || Unit->IsTechnical() || Unit->IsDShK())
                            {
                                HitDmg = bDirectHit ? 105 : 68;
                            }
                            else
                            {
                                const double Falloff = FMath::Clamp(1.0 - EffectiveDist / (BlastRadM * 1.2), 0.45, 1.0);
                                HitDmg = FMath::Max(16, FMath::RoundToInt(46.0 * Falloff));
                            }
                        }
                        else
                        {
                            const double Falloff = FMath::Clamp(1.0 - EffectiveDist / (BlastRadM * 1.25), 0.40, 1.0);
                            HitDmg = Unit->IsVehicle() && !Unit->IsTechnical() && !Unit->IsHumvee()
                                ? FMath::Max(6, FMath::RoundToInt(14.0 * Falloff))
                                : FMath::Max(10, FMath::RoundToInt(Grenade.Damage * Falloff));
                        }
                        ApplyCombatDamage(*Unit, Attacker, HitDmg, true,
                            bHellfire ? ERiverfrontDamageClass::HeavyAntiArmor : ERiverfrontDamageClass::Explosive40mm);
                        if (Unit->IsInfantry())
                        {
                            Unit->ApplyHeavySuppression(Now, bHellfire ? 5.0 : 4.5);
                        }
                        ++Affected;
                    }
                }
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_APACHE_%s_IMPACT affected=%d x=%.1f y=%.1f"),
                bHellfire ? TEXT("HELLFIRE") : TEXT("HYDRA"), Affected, Impact2D.X, Impact2D.Y);
            return true;
        }
        if (ARiverfrontGrenadeImpact* ImpactActor = GetWorld()->SpawnActorDeferred<ARiverfrontGrenadeImpact>(
                ARiverfrontGrenadeImpact::StaticClass(), FTransform(Grenade.Impact)))
        {
            const ERiverfrontImpactStyle Style = (Grenade.Kind == ERiverfrontShotKind::HeavyArtillery)
                ? ERiverfrontImpactStyle::Artillery155mm
                : (Grenade.Kind == ERiverfrontShotKind::Mortar
                    ? ERiverfrontImpactStyle::Mortar81mm : ERiverfrontImpactStyle::Grenade40mm);
            ImpactActor->SetStyle(Style);
            UGameplayStatics::FinishSpawningActor(ImpactActor, FTransform(Grenade.Impact));
        }
        ARiverfrontUnit* Target = Grenade.Target.Get();
        const FVector2D GroundImpact2D(Grenade.Impact.X / 100.0, Grenade.Impact.Y / 100.0);
        if (Grenade.Kind == ERiverfrontShotKind::HeavyArtillery)
        {
            // Colossal 155 mm off-map artillery impact ("Steel Rain"): layered deep sub-bass boom, huge crater, earth-shaking blast!
            USoundBase* DeepCue = nullptr;
            if (!MortarImpactSounds.IsEmpty())
            {
                LastMortarImpact = (LastMortarImpact + 1) % MortarImpactSounds.Num();
                DeepCue = MortarImpactSounds[LastMortarImpact];
                if (DeepCue)
                {
                    UGameplayStatics::PlaySoundAtLocation(this, DeepCue, Grenade.Impact, 1.48f, FMath::FRandRange(0.64f, 0.72f), 0.0f, WeaponAttenuation);
                }
            }
            const TArray<TObjectPtr<USoundBase>>& SecondaryBank = !VehicleCookoffSounds.IsEmpty() ? VehicleCookoffSounds : AT4ImpactSounds;
            if (!SecondaryBank.IsEmpty())
            {
                const int32 SecIdx = FMath::RandHelper(SecondaryBank.Num());
                if (USoundBase* SecCue = SecondaryBank[SecIdx])
                {
                    UGameplayStatics::PlaySoundAtLocation(this, SecCue, Grenade.Impact, 1.15f, FMath::FRandRange(0.70f, 0.80f), 0.0f, WeaponAttenuation);
                }
            }
            if (Environment)
            {
                Environment->AddBlastCrater(GroundImpact2D, 6.80f);
                Environment->ApplyCoverExplosionDamage(GroundImpact2D, 6.50f, 4);
            }
            TriggerCameraShake(Grenade.Impact, 2.35f);
            int32 Affected = 0;
            bool bHitFriendlyAllied = false;
            if (!bEncounterEnded)
            {
                for (ARiverfrontUnit* Unit : Units)
                {
                    if (!Unit->IsAlive() || Unit->IsEmbarked() || Unit->IsAircraft())
                    {
                        continue;
                    }
                    const double CenterDist = FVector2D::Distance(Unit->GetGroundPosition(), GroundImpact2D);
                    const double SoldierDist = Unit->IsInfantry() ? Unit->NearestLivingSoldierDistanceM(GroundImpact2D) : CenterDist;
                    const double EffectiveDist = FMath::Min(CenterDist, SoldierDist + 0.75);
                    if (Unit->IsInfantry() && EffectiveDist <= RiverfrontOffMapArtyAreaSuppressRadius)
                    {
                        if (EffectiveDist <= RiverfrontOffMapArtyHeavySuppressRadius)
                        {
                            Unit->ApplyHeavySuppression(Now, 8.5);
                        }
                        else
                        {
                            Unit->ApplySuppression(Now, 7.2);
                        }
                    }
                    if (EffectiveDist <= RiverfrontOffMapArtyEffectRadius)
                    {
                        const double Falloff = FMath::Clamp(1.0 - EffectiveDist / (RiverfrontOffMapArtyEffectRadius * 1.25), 0.45, 1.0);
                        int32 BlastDmg = FMath::Max(28, FMath::RoundToInt(Grenade.Damage * Falloff));
                        if (Unit->IsVehicle() && !Unit->IsHumvee() && !Unit->IsTechnical())
                        {
                            BlastDmg = FMath::Max(22, FMath::RoundToInt(BlastDmg * 0.72));
                        }
                        if (Unit->GetSide() == ERiverfrontSide::Allied)
                        {
                            bHitFriendlyAllied = true;
                        }
                        ApplyCombatDamage(*Unit, Attacker, BlastDmg, true, ERiverfrontDamageClass::HeavyAntiArmor);
                        ++Affected;
                    }
                }
            }
            if (bHitFriendlyAllied)
            {
                Notice = TEXT("DANGER CLOSE! Friendly unit caught in 155mm Steel Rain blast!");
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_OFFMAP_ARTY_IMPACT mission=%u affected=%d time=%.3f x=%.1f y=%.1f cue=%s"),
                Grenade.MortarMissionId, Affected, Now, GroundImpact2D.X, GroundImpact2D.Y, *GetNameSafe(DeepCue));
            HeavyArtyImpacts.Emplace(Grenade.MortarMissionId, Grenade.Impact);
            return true;
        }
        if (Grenade.Kind == ERiverfrontShotKind::Mortar)
        {
            USoundBase* Cue = PlaySpatialTake(MortarImpactSounds, LastMortarImpact, Grenade.Impact, 1.15f, WeaponAttenuation);
            if (Environment)
            {
                Environment->AddBlastCrater(GroundImpact2D, 3.40f);
                Environment->ApplyCoverExplosionDamage(GroundImpact2D, 2.50f, 2);
            }
            TriggerCameraShake(Grenade.Impact, 1.05f);
            int32 Affected = 0;
            bool bHitFriendlyAllied = false;
            if (!bEncounterEnded)
            {
                constexpr double HeavySuppressRadiusM = 11.0;
                constexpr double AreaSuppressRadiusM = 16.0;
                for (ARiverfrontUnit* Unit : Units)
                {
                    if (!Unit->IsAlive() || Unit->IsEmbarked() || Unit->IsAircraft())
                    {
                        continue;
                    }
                    const double CenterDist = FVector2D::Distance(Unit->GetGroundPosition(), GroundImpact2D);
                    const double SoldierDist = Unit->IsInfantry() ? Unit->NearestLivingSoldierDistanceM(GroundImpact2D) : CenterDist;
                    const double EffectiveDist = FMath::Min(CenterDist, SoldierDist + 0.75);
                    if (Unit->IsInfantry() && EffectiveDist <= AreaSuppressRadiusM)
                    {
                        if (EffectiveDist <= HeavySuppressRadiusM)
                        {
                            Unit->ApplyHeavySuppression(Now, 5.2);
                        }
                        else
                        {
                            Unit->ApplySuppression(Now, 4.8);
                        }
                    }
                    if (EffectiveDist <= RiverfrontMortarEffectRadius)
                    {
                        const double Falloff = FMath::Clamp(1.0 - EffectiveDist / (RiverfrontMortarEffectRadius * 1.25), 0.42, 1.0);
                        int32 BlastDmg = FMath::Max(12, FMath::RoundToInt(Grenade.Damage * Falloff));
                        if (Unit->IsVehicle() && !Unit->IsHumvee() && !Unit->IsTechnical())
                        {
                            BlastDmg = FMath::Max(6, FMath::RoundToInt(BlastDmg * 0.45));
                        }
                        if (Attacker && Unit->GetSide() == Attacker->GetSide() && Unit->GetSide() == ERiverfrontSide::Allied)
                        {
                            bHitFriendlyAllied = true;
                        }
                        ApplyCombatDamage(*Unit, Attacker, BlastDmg, true, ERiverfrontDamageClass::Explosive40mm);
                        ++Affected;
                    }
                }
            }
            if (bHitFriendlyAllied)
            {
                Notice = TEXT("DANGER CLOSE! Friendly unit caught in mortar blast!");
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_IMPACT affected=%d time=%.3f cue=%s"), Affected, Now, *GetNameSafe(Cue));
            // Defer OnMortarImpact until after RemoveAll compacts PendingGrenades so final-round check is exact.
            MortarImpacts.Emplace(Grenade.MortarMissionId, Grenade.Impact);
            return true;
        }
        const float Volume = Attacker && Attacker->IsHumvee() ? 0.88f : 0.96f;
        USoundBase* ImpactCue = PlaySpatialTake(GrenadeImpactSounds, LastGrenadeImpactSound, Grenade.Impact, Volume, WeaponAttenuation);
        if (Environment)
        {
            Environment->AddBlastCrater(GroundImpact2D, 1.65f);
            Environment->ApplyCoverExplosionDamage(GroundImpact2D, 1.55f, 1);
        }
        TriggerCameraShake(Grenade.Impact, 0.44f);
        bool bHit = false;
        if (!bEncounterEnded)
        {
            constexpr double BlastRadius40mmM = 4.2;
            constexpr double HeavySuppressRadius40mmM = 5.8;
            constexpr double AreaSuppressRadius40mmM = 9.5;
            for (ARiverfrontUnit* Unit : Units)
            {
                if (!Unit->IsAlive() || Unit->IsEmbarked() || Unit->IsAircraft())
                {
                    continue;
                }
                const double CenterDist = FVector2D::Distance(Unit->GetGroundPosition(), GroundImpact2D);
                const double SoldierDist = Unit->IsInfantry() ? Unit->NearestLivingSoldierDistanceM(GroundImpact2D) : CenterDist;
                const double Horizontal = FMath::Min(CenterDist, SoldierDist + 0.75);
                const double Height = Unit->IsGarrisoned() ? (Unit->CombatAimPoint().Z - Grenade.Impact.Z) / 100. : 0.;
                const double EffectiveDist = FMath::Sqrt(Horizontal*Horizontal + Height*Height);
                // ALL 40 mm grenades (M203 & Mk 19) inflict heavy suppression on opposing infantry (and only true danger-close <= 3 m on friendlies)!
                const bool bIsEnemyOfGrenade = !Attacker || Attacker->IsOpponent(*Unit);
                if (Unit->IsInfantry() && (bIsEnemyOfGrenade || EffectiveDist <= 3.0) && EffectiveDist <= AreaSuppressRadius40mmM)
                {
                    if (EffectiveDist <= HeavySuppressRadius40mmM)
                    {
                        Unit->ApplyHeavySuppression(Now, 3.8);
                    }
                    else
                    {
                        Unit->ApplySuppression(Now, 4.4);
                    }
                }
                const double ReachM = Unit->IsVehicle() ? 3.4 : BlastRadius40mmM;
                if (EffectiveDist > ReachM)
                {
                    continue;
                }
                if (Unit->IsInfantry() && Environment)
                {
                    ERiverfrontCoverType BlockCoverType = ERiverfrontCoverType::JerseyWall;
                    if (Environment->IsBlastBlockedByHardCover(Unit->GetGroundPosition(), GroundImpact2D, BlockCoverType))
                    {
                        // 40 mm shrapnel is blocked by intact stone/concrete/hard cover when detonating in front of the wall
                        Unit->MarkCoverCue(Now, BlockCoverType, 100);
                        continue;
                    }
                }
                bHit = true;
                int32 Final40mmDamage = Grenade.Damage;
                if (Unit->IsInfantry())
                {
                    // Devastating to infantry in the open or when lobbed over hard cover onto their side!
                    const double Falloff = FMath::Clamp(1.0 - EffectiveDist / (BlastRadius40mmM * 1.25), 0.45, 1.0);
                    Final40mmDamage = FMath::Max(10, FMath::RoundToInt(22.0 * Falloff));
                    Unit->ApplySuppression(Now, 3.8);
                }
                else if (Unit->IsTechnical())
                {
                    Final40mmDamage = FMath::Max(Grenade.Damage, 24);
                }
                ApplyCombatDamage(*Unit, Attacker, Final40mmDamage, true, ERiverfrontDamageClass::Explosive40mm);
            }
        }
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_GRENADE_IMPACT hit=%d time=%.3f attacker=%s target_hp=%d cue=%s"),
            bHit, Now, Attacker ? *Attacker->GetCallsign() : TEXT("UNKNOWN"), Target ? Target->GetCombat().Health : 0,
            ImpactCue ? *ImpactCue->GetName() : TEXT("NONE"));
        return true;
    });
    for (const TPair<uint32, FVector>& ImpactPair : MortarImpacts)
    {
        OnMortarImpact(ImpactPair.Key, ImpactPair.Value, Now);
    }
    for (const TPair<uint32, FVector>& ImpactPair : HeavyArtyImpacts)
    {
        OnOffMapArtilleryImpact(ImpactPair.Key, ImpactPair.Value, Now);
    }
}

void ARiverfrontHUD::DrawShotEffects(const ARiverfrontController& Controller)
{
    const double Now = GetWorld()->GetTimeSeconds();
    // World-space tracers, muzzle flashes, RPG venturi blasts, ballistic arcs, and armor impacts
    // render in depth-tested 3D via ARiverfrontBulletPuffSystem::UpdateWorldShotEffects.
    // Keep only intentional tactical UI fuse rings + tags for live bouncing/rolling grenades below
    // (suppressed during HUD-free cinematic showcase capture so zero UI rings or labels appear!).
    if (!Controller.IsCQCShowcaseCapture() && !Controller.IsCASQRFProofCapture())
    for (const FRiverfrontPendingGrenade& Grenade : Controller.GetPendingGrenades())
    {
        const bool bIsFrag = Grenade.Kind == ERiverfrontShotKind::HandGrenade;
        const bool bIsSmoke = Grenade.Kind == ERiverfrontShotKind::SmokeGrenade;
        if ((!bIsFrag && !bIsSmoke) || Now < Grenade.LandedAt || Now >= Grenade.ArrivesAt)
        {
            continue;
        }
        const double FuseDuration = FMath::Max(0.05, Grenade.ArrivesAt - Grenade.LandedAt);
        const double FuseProgress = FMath::Clamp((Now - Grenade.LandedAt) / FuseDuration, 0.0, 1.0);
        const float Pulse = 0.55f + 0.45f * static_cast<float>(FMath::Sin(Now * (14.0 + 18.0 * FuseProgress)));
        const FLinearColor OuterCol = bIsSmoke
            ? FLinearColor(0.78f, 0.92f, 0.98f, 0.34f + 0.30f * Pulse)
            : FLinearColor(1.0f, 0.38f, 0.20f, 0.35f + 0.35f * Pulse);
        const FLinearColor InnerCol = bIsSmoke
            ? FLinearColor(0.90f, 0.97f, 1.0f, 0.45f + 0.35f * Pulse)
            : FLinearColor(1.0f, 0.78f, 0.34f, 0.50f + 0.40f * Pulse);
        constexpr int32 Segments = 24;
        const double OuterR = (bIsSmoke ? double(RiverfrontSmokeCloudRadius) : double(RiverfrontHandGrenadeBlastRadius)) * 100.0;
        const double InnerR = OuterR * (0.28 + 0.62 * FuseProgress);

        auto DrawWorldRing = [&](double RadiusCm, const FLinearColor& Col, float Thickness)
        {
            FVector2D Prev = FVector2D::ZeroVector;
            bool bPrev = false;
            for (int32 s = 0; s <= Segments; ++s)
            {
                const double Ang = 2.0 * UE_PI * s / Segments;
                const FVector WorldPt = Grenade.Impact + FVector(FMath::Cos(Ang) * RadiusCm, FMath::Sin(Ang) * RadiusCm, 4.0);
                FVector2D Screen;
                const bool bVis = Controller.ProjectWorldLocationToScreen(WorldPt, Screen);
                if (bVis && bPrev)
                {
                    DrawLine(Prev.X, Prev.Y, Screen.X, Screen.Y, Col, Thickness);
                }
                bPrev = bVis;
                if (bVis) Prev = Screen;
            }
        };
        DrawWorldRing(OuterR, OuterCol, 1.35f);
        DrawWorldRing(InnerR, InnerCol, 1.75f);

        FVector2D CenterScreen;
        if (Controller.ProjectWorldLocationToScreen(Grenade.Impact + FVector(0.0, 0.0, 75.0), CenterScreen))
        {
            if (bIsSmoke)
            {
                Glow(*Canvas, CenterScreen, 4.0 + 3.0 * Pulse, FLinearColor(0.84f, 0.95f, 1.0f, 0.50f * Pulse));
                Text(TEXT("M18 SMOKE"), CenterScreen + FVector2D(0.0, -18.0), FLinearColor(0.88f, 0.97f, 1.0f, 1.0f), 0.88f, true);
            }
            else
            {
                Glow(*Canvas, CenterScreen, 4.0 + 3.0 * Pulse, FLinearColor(1.0f, 0.44f, 0.22f, 0.55f * Pulse));
                Text(TEXT("! FRAG !"), CenterScreen + FVector2D(0.0, -18.0), FLinearColor(1.0f, 0.74f, 0.32f, 1.0f), 0.90f, true);
            }
        }
    }
}
