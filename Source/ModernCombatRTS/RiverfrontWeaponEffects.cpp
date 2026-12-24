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

    LocalVoiceAttenuation = NewObject<USoundAttenuation>(this);
    LocalVoiceAttenuation->Attenuation = Settings;
    LocalVoiceAttenuation->Attenuation.AttenuationShapeExtents = FVector(3800.0f, 0, 0);
    LocalVoiceAttenuation->Attenuation.FalloffDistance = 12500.0f;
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
    const bool bBounding = Attacker.IsBounding();
    const bool bPinned = Attacker.IsPinned(Now);
    const ERiverfrontTeam CoveringTeam = Attacker.GetCoveringTeam();
    const uint32 OrderRevision = Attacker.GetOrderRevision();

    TArray<int32, TInlineAllocator<RiverfrontSquadSize>> Riflemen;
    TArray<int32, TInlineAllocator<RiverfrontSquadSize>> AutoGunners;
    for (int32 Index = 0; Index < Attacker.GetSoldierCount(); ++Index)
    {
        const FRiverfrontSoldierSpec& Spec = Attacker.GetSoldierSpec(Index);
        if (Attacker.IsSoldierDown(Index) || Attacker.IsSoldierMedicBusy(Index) || Attacker.IsSoldierBusyThrowing(Index, Now)
            || Attacker.IsSoldierBusyAT4(Index, Now)
            || !Attacker.CanSoldierFireAt(Index, Target)
            || Spec.Weapon == ERiverfrontSquadWeapon::RPG || (bBounding && Spec.Team != CoveringTeam))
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

    const bool bCQC = (FVector2D::Distance(Attacker.GetGroundPosition(), Target.GetGroundPosition()) * RiverfrontTacticalMetresPerUnit) <= 20.0;
    const bool bOpforCQC = bCQC && (Attacker.GetSide() == ERiverfrontSide::Opfor);

    // Intermittent, sporadic natural combat fire — ramping up to rapid full-auto / fast semi-auto bursts inside 15 m CQC!
    if (!Riflemen.IsEmpty())
    {
        for (int32 i = Riflemen.Num() - 1; i > 0; --i)
        {
            const int32 j = FMath::RandRange(0, i);
            Riflemen.Swap(i, j);
        }
        const int32 MaxShooters = bPinned
            ? FMath::Min(Riflemen.Num(), FMath::RandRange(1, 2))
            : (bCQC
                ? FMath::Clamp(FMath::RoundToInt(Riflemen.Num() * FMath::FRandRange(0.75f, 0.94f)), 1, Riflemen.Num())
                : FMath::Clamp(FMath::RoundToInt(Riflemen.Num() * FMath::FRandRange(0.50f, 0.72f)), 1, Riflemen.Num()));

        double Cursor = Now + FMath::FRandRange(0.06f, bCQC ? 0.16f : 0.30f);
        for (int32 k = 0; k < MaxShooters; ++k)
        {
            const int32 SoldierIndex = Riflemen[k];
            const FRiverfrontSoldierSpec& Soldier = Attacker.GetSoldierSpec(SoldierIndex);
            const double ShotAt = (k == 0) ? Now : (Cursor + FMath::FRandRange(0.0f, bCQC ? 0.08f : 0.16f));
            if (k == 0)
            {
                // Fire the lead rifleman's shot immediately so every damaging volley produces instant visible muzzle flash, tracer, and recoil animation
                EmitShot(Attacker, Target, SoldierIndex, Now, 0);
            }
            else
            {
                PendingShots.Add({&Attacker, &Target, ShotAt, OrderRevision, SoldierIndex, 0, false, FVector2D::ZeroVector});
            }
            if (bCQC && !bPinned)
            {
                // Inside 15 m: Taliban rip 3-5 round full-auto AK bursts on the move; US counters with rapid 2-4 round full-auto / fast semi-auto bursts!
                const int32 ExtraRounds = bOpforCQC ? FMath::RandRange(2, 4) : FMath::RandRange(1, 3);
                const double BurstStep = bOpforCQC ? 0.095 : FMath::FRandRange(0.10f, 0.14f);
                for (int32 r = 1; r <= ExtraRounds; ++r)
                {
                    PendingShots.Add({&Attacker, &Target, ShotAt + r * BurstStep, OrderRevision, SoldierIndex, (r == 1 ? 0 : INDEX_NONE), false, FVector2D::ZeroVector});
                }
            }
            else
            {
                // Occasional controlled 2-round double-tap (~24% on M4A1, ~18% on AK/M16)
                const float DoubleChance = bPinned ? 0.0f : (Soldier.Weapon == ERiverfrontSquadWeapon::M4A1 ? 0.24f : 0.18f);
                if (FMath::FRand() < DoubleChance)
                {
                    PendingShots.Add({&Attacker, &Target, ShotAt + FMath::FRandRange(0.20f, 0.36f), OrderRevision, SoldierIndex, 0, false, FVector2D::ZeroVector});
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
                PendingShots.Add({&Attacker, &Target, BurstTime, OrderRevision, GunnerIdx, Variation, false, FVector2D::ZeroVector});
                for (int32 Pulse = 1; Pulse < Pulses; ++Pulse)
                {
                    PendingShots.Add({&Attacker, &Target, BurstTime + Pulse * Beat, OrderRevision, GunnerIdx, INDEX_NONE, false, FVector2D::ZeroVector});
                }
            }
        }
    }

    const double VoiceClock = IsCQCShowcaseCapture() ? CaptureTime : FPlatformTime::Seconds();
    if (Attacker.GetSide() == ERiverfrontSide::Allied && ActiveMeleeDuels.IsEmpty()
        && Now >= NextChatterAt && VoiceClock >= MeleeVoiceBusyUntil && !SquadVoiceCalls.IsEmpty())
    {
        const int32 ChosenPair = PickSquadVoicePair(Attacker, Now);
        if (ChosenPair != INDEX_NONE)
        {
            SpeakingSquad = &Attacker;
            VoicePair = ChosenPair;
            bVoiceReply = false;
            NextVoiceLineAt = Now + FMath::FRandRange(0.55f, 0.95f);
            NextChatterAt = Now + FMath::FRandRange(6.0f, 8.8f);
        }
    }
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
    const int32 PairCount = FMath::Min(SquadVoiceCalls.Num(), SquadVoiceMoods.Num());
    if (PairCount <= 0)
    {
        return INDEX_NONE;
    }

    TArray<int32> HealthyCandidates;
    TArray<int32> GeneralCandidates;
    TArray<int32> PressureCandidates;
    for (int32 Idx = 0; Idx < PairCount; ++Idx)
    {
        switch (SquadVoiceMoods[Idx])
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
        if (!RecentSquadVoicePairs.Contains(Idx))
        {
            Fresh.Add(Idx);
        }
    }
    const TArray<int32>& FinalPool = Fresh.IsEmpty() ? Pool : Fresh;
    const int32 Chosen = FinalPool[FMath::RandHelper(FinalPool.Num())];
    RecentSquadVoicePairs.Add(Chosen);
    while (RecentSquadVoicePairs.Num() > 5)
    {
        RecentSquadVoicePairs.RemoveAt(0);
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
    for (int32 Index = 0; Index < Attacker.GetSoldierCount(); ++Index)
    {
        const FRiverfrontSoldierSpec& Spec = Attacker.GetSoldierSpec(Index);
        if (Attacker.IsSoldierDown(Index) || Attacker.IsSoldierMedicBusy(Index) || Attacker.IsSoldierBusyThrowing(Index, Now)
            || Attacker.IsSoldierBusyAT4(Index, Now)
            || (bBravoOnly && Spec.Team != ERiverfrontTeam::Bravo)
            || (Attacker.IsFlankCrossing() && Spec.Team == ERiverfrontTeam::Bravo)
            || !Attacker.CanSoldierFireAtPoint(Index, TargetGround)
            || Spec.Weapon == ERiverfrontSquadWeapon::RPG)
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
        if (!Attacker || !Attacker->IsAlive() || Attacker->GetOrderRevision() != Shot.OrderRevision)
        {
            return true;
        }
        if (Shot.bSuppressive)
        {
            if (Now < Shot.At)
            {
                return false;
            }
            const bool bTargetInMelee = Shot.Target.IsValid() && Shot.Target->IsInfantry() && Shot.Target->IsAnySoldierInMelee();
            const bool bCanFireSup = !bTargetInMelee
                && Attacker->IsSuppressingFire(Now)
                && !Attacker->IsSoldierDown(Shot.SoldierIndex)
                && !Attacker->IsSoldierInMelee(Shot.SoldierIndex)
                && !Attacker->IsSoldierMedicBusy(Shot.SoldierIndex)
                && !Attacker->IsSoldierBusyThrowing(Shot.SoldierIndex, Now)
                && !Attacker->IsSoldierBusyAT4(Shot.SoldierIndex, Now)
                && Attacker->CanSoldierFireAtPoint(Shot.SoldierIndex, Shot.SuppressGround)
                && !Attacker->IsMoving();
            if (bCanFireSup)
            {
                EmitSuppressiveShot(*Attacker, Shot.SuppressGround, Shot.Target.Get(), Shot.SoldierIndex, Now, Shot.AudioVariation);
            }
            return true;
        }

        ARiverfrontUnit* Target = Shot.Target.Get();
        if (!Target || !Target->IsAlive())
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

    const ARiverfrontUnit* Speaker = SpeakingSquad.Get();
    const double VoiceClock = IsCQCShowcaseCapture() ? CaptureTime : FPlatformTime::Seconds();
    if (!ActiveMeleeDuels.IsEmpty() || VoiceClock < MeleeVoiceBusyUntil)
    {
        if (!ActiveMeleeDuels.IsEmpty())
        {
            SpeakingSquad.Reset();
        }
        return;
    }
    if (!Speaker || !Speaker->IsAlive() || Speaker->GetSide() != ERiverfrontSide::Allied || Now < NextVoiceLineAt || Now < MortarRadioTail)
    {
        return;
    }
    if (!SquadVoiceCalls.IsValidIndex(VoicePair) || !SquadVoiceReplies.IsValidIndex(VoicePair) || !SquadVoiceMoods.IsValidIndex(VoicePair))
    {
        SpeakingSquad.Reset();
        return;
    }

    const bool bDoingWell = IsSquadDoingWellForVoice(*Speaker, Now);
    ERiverfrontSquadVoiceMood LoggedMood = SquadVoiceMoods[VoicePair];
    USoundBase* Voice = nullptr;

    if (!bVoiceReply)
    {
        if (SquadVoiceMoods[VoicePair] == ERiverfrontSquadVoiceMood::HealthyOnly && !bDoingWell)
        {
            const int32 Replacement = PickSquadVoicePair(*Speaker, Now);
            if (Replacement == INDEX_NONE || !SquadVoiceCalls.IsValidIndex(Replacement))
            {
                SpeakingSquad.Reset();
                return;
            }
            VoicePair = Replacement;
            LoggedMood = SquadVoiceMoods[VoicePair];
        }
        Voice = SquadVoiceCalls[VoicePair].Get();
    }
    else
    {
        if (Speaker->GetLivingSoldierCount() < 2)
        {
            SpeakingSquad.Reset();
            return;
        }
        if (SquadVoiceMoods[VoicePair] == ERiverfrontSquadVoiceMood::HealthyOnly && !bDoingWell)
        {
            const int32 UnderFireIdx = FindSquadVoicePairByNumber(14);
            if (UnderFireIdx != INDEX_NONE && SquadVoiceReplies.IsValidIndex(UnderFireIdx))
            {
                Voice = SquadVoiceReplies[UnderFireIdx].Get();
                LoggedMood = SquadVoiceMoods[UnderFireIdx];
            }
            else
            {
                SpeakingSquad.Reset();
                return;
            }
        }
        else
        {
            Voice = SquadVoiceReplies[VoicePair].Get();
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

    const int32 Leader = Speaker->GetTeamLeader(bVoiceReply ? ERiverfrontTeam::Bravo : ERiverfrontTeam::Alpha);
    UGameplayStatics::PlaySoundAtLocation(this, Voice, Speaker->SpeakerPosition(Leader), 0.95f, 1.0f, 0.0f, WeaponAttenuation);
    MeleeVoiceBusyUntil = FMath::Max(MeleeVoiceBusyUntil, VoiceClock + FMath::Max(0.85, static_cast<double>(Voice->GetDuration())) + 0.30);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SQUAD_VOICE squad=%s speaker=%s cue=%s mood=%s killed=%d wounded=%d incap=%d"),
        *Speaker->GetCallsign(), bVoiceReply ? TEXT("BRAVO") : TEXT("ALPHA"), *Voice->GetName(), MoodName,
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
    const ERiverfrontSquadWeapon Weapon = (bArmor || bBlackHawk || bSupport) ? ERiverfrontSquadWeapon::M4A1 : Attacker.GetSoldierSpec(SoldierIndex).Weapon;
    const bool bAutomatic = bBlackHawk || bSupport || Weapon == ERiverfrontSquadWeapon::M249SAW || Weapon == ERiverfrontSquadWeapon::PKM;
    const bool bCarbine = !bArmor && !bBlackHawk && !bSupport && Weapon == ERiverfrontSquadWeapon::M4A1;

    // For infantry shooting infantry: NEVER fire at an enemy locked in melee or danger-close to friendlies!
    int32 SafeEnemyIdx = INDEX_NONE;
    if (Attacker.IsInfantry() && Target.IsInfantry())
    {
        if (Attacker.IsSoldierDown(SoldierIndex) || Attacker.IsSoldierInMelee(SoldierIndex))
        {
            return;
        }
        SafeEnemyIdx = Target.FindSafeFireTargetSoldier(Attacker.GetSoldierWorldPos2D(SoldierIndex), Attacker);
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
        const double DistScale = FMath::Clamp(FVector2D::Distance(ShooterPt2D, TargetPt2D) / 14.0, 0.14, 1.0);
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

    const ERiverfrontShotKind Kind = bArmor ? ERiverfrontShotKind::Armor
        : (bAutomatic ? ERiverfrontShotKind::Automatic : ERiverfrontShotKind::Rifle);

    // Authentic military tracer cadence:
    //  - Standard rifles: ~1 in 5 rounds (20%)
    //  - SAW / PKM light MGs: ~1 in 3.5 rounds (28%)
    //  - Mounted / aircraft autocannons: 55%
    //  - Armored vehicle main cannon: 100%
    const float TracerChance = bArmor ? 1.0f : ((bSupport || bBlackHawk) ? 0.55f : (bAutomatic ? 0.28f : 0.20f));
    const bool bIsTracer = (FMath::FRand() < TracerChance);
    const double DistCm = FVector::Distance(Muzzle, Impact);
    const double TravelSec = bArmor ? 0.088 : FMath::Clamp(DistCm / 52000.0, 0.036, 0.082);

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

    // Wispy cigarette-like barrel smoke on ~58% of infantry shots
    if (!bArmor && !bApache && BulletPuffSystem && FMath::FRand() < 0.58f)
    {
        BulletPuffSystem->SpawnMuzzleWisp(Muzzle, (Impact - Muzzle).GetSafeNormal());
    }
    if (bResolvedSurface)
    {
        PendingBulletImpacts.Add({SurfaceHit.WorldPos, SurfaceHit.Normal, SurfaceHit.Surface, Now + TravelSec, SurfaceHit.bCanPockmark});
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
        const float Pitch = (bDShK || bApache) ? FMath::FRandRange(0.97f, 1.03f)
            : (bBlackHawk ? 1.38f : (bArmor ? FMath::FRandRange(0.96f, 1.04f)
            : (bPKM ? FMath::FRandRange(0.97f, 1.03f)
            : (bAutomatic ? FMath::FRandRange(0.98f, 1.03f)
            : (bOpforRifle ? FMath::FRandRange(0.96f, 1.04f) : FMath::FRandRange(0.97f, 1.03f))))));
        // Balanced against the user-approved DShK (0.64f) so M4A1, AK-47, M249 SAW & PKM all punch clearly!
        const float Volume = bArmor ? 0.74f
            : (bApache ? 0.68f
            : (bDShK ? 0.64f
            : (bBlackHawk ? 0.44f
            : (bPKM ? 0.58f
            : (bAutomatic ? 0.55f
            : (bOpforRifle ? 0.58f : 0.56f))))));
        UGameplayStatics::PlaySoundAtLocation(this, Sound, Muzzle, Volume, Pitch, 0.0f, WeaponAttenuation);
        if (bCaptureOrdnance || bCaptureProgressDemo || bCaptureCASQRFProof || IsCQCShowcaseCapture())
        {
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=%.2f pitch=%.2f"),
                FrameIndex, CaptureTime, *Sound->GetName(), Volume, Pitch);
        }
        if (bAutomatic && !bBlackHawk && !bSupport)
        {
            Attacker.AdvanceAutomaticBurst(Now + MinimumAutomaticBurstInterval);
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

void ARiverfrontController::EmitSuppressiveShot(ARiverfrontUnit& Attacker, FVector2D TargetGround, const ARiverfrontUnit* TargetUnit,
    int32 SoldierIndex, double Now, int32 AudioVariation)
{
    const ERiverfrontSquadWeapon Weapon = Attacker.GetSoldierSpec(SoldierIndex).Weapon;
    const bool bAutomatic = Weapon == ERiverfrontSquadWeapon::M249SAW || Weapon == ERiverfrontSquadWeapon::PKM;
    const bool bCarbine = Weapon == ERiverfrontSquadWeapon::M4A1;
    const FVector Muzzle = Attacker.FireVisualAtPoint(SoldierIndex, TargetGround, Now);

    // Wide beaten-zone dispersion (5.5 m radius) raking across the enemy cover wall face, crest, and dirt apron!
    const FVector2D ShotDir2D = (TargetGround - Attacker.GetGroundPosition()).GetSafeNormal();
    const FVector2D Lateral2D(-ShotDir2D.Y, ShotDir2D.X);
    const double LatCm = FMath::FRandRange(-420.0, 420.0);
    const double DepthCm = FMath::FRandRange(-210.0, 260.0);
    const double GroundZ = Environment ? Environment->SurfaceZ(TargetGround) * 100.0 : Muzzle.Z - 110.0;
    // Bias suppressive impacts across wall height (35..112 cm) and surrounding ground (0..22 cm) so cover takes heavy spall & dust!
    const double TargetZCm = (FMath::FRand() < 0.62f)
        ? (GroundZ + FMath::FRandRange(35.0, 114.0))
        : (GroundZ + FMath::FRandRange(-6.0, 18.0));
    const FVector RawAim(
        TargetGround.X * 100.0 + ShotDir2D.X * DepthCm + Lateral2D.X * LatCm,
        TargetGround.Y * 100.0 + ShotDir2D.Y * DepthCm + Lateral2D.Y * LatCm,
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

    const ERiverfrontShotKind Kind = bAutomatic ? ERiverfrontShotKind::Automatic : ERiverfrontShotKind::Rifle;
    // Slightly higher tracer ratio (~34% auto, ~24% rifle) during intentional Suppressive Fire so the beaten zone reads clearly
    const float TracerChance = bAutomatic ? 0.36f : 0.24f;
    const bool bIsTracer = (FMath::FRand() < TracerChance);
    const double DistCm = FVector::Distance(Muzzle, Impact);
    const double TravelSec = FMath::Clamp(DistCm / 52000.0, 0.036, 0.082);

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

    if (BulletPuffSystem && FMath::FRand() < 0.65f)
    {
        BulletPuffSystem->SpawnMuzzleWisp(Muzzle, (Impact - Muzzle).GetSafeNormal());
    }
    if (bResolvedSurface)
    {
        PendingBulletImpacts.Add({SurfaceHit.WorldPos, SurfaceHit.Normal, SurfaceHit.Surface, Now + TravelSec, SurfaceHit.bCanPockmark});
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
        const float Pitch = FMath::FRandRange(0.97f, 1.03f);
        const float Volume = bPKM ? 0.58f : (bAutomatic ? 0.55f : (bOpforRifle ? 0.56f : 0.54f));
        UGameplayStatics::PlaySoundAtLocation(this, Sound, Muzzle, Volume, Pitch, 0.0f, WeaponAttenuation);
        if (bCaptureOrdnance || bCaptureProgressDemo || bCaptureCASQRFProof || IsCQCShowcaseCapture())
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
        // Mk 19 40 mm AGL graduated dispersion profile (tactical metres, 1 world unit = 2 tactical m):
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
    const FVector Impact(Ground.X * 100.0, Ground.Y * 100.0, Environment->SurfaceZ(Ground) * 100.0 + 4.0);

    if (bRPG)
    {
        // Flat, fast direct-fire RPG-7 trajectory: ray-trace against intact cover so rockets impact & damage walls instead of piercing through!
        FVector LaunchMuzzle = Muzzle;
        const double MinWallClearZ = Environment->SurfaceZ(FVector2D(Muzzle.X / 100.0, Muzzle.Y / 100.0)) * 100.0 + 138.0;
        LaunchMuzzle.Z = FMath::Max(LaunchMuzzle.Z, MinWallClearZ);
        FVector DirectImpact(Ground.X * 100.0, Ground.Y * 100.0, Environment->SurfaceZ(Ground) * 100.0 + 52.0);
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
        if (bCaptureOrdnance || bCaptureProgressDemo || bCaptureCASQRFProof || bCaptureGrenadeRPGProof)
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

    const FVector LandPos(LandGround.X * 100.0, LandGround.Y * 100.0, Environment->SurfaceZ(LandGround) * 100.0 + 7.0);
    const FVector RestPos(TargetGround.X * 100.0, TargetGround.Y * 100.0, Environment->SurfaceZ(TargetGround) * 100.0 + 7.0);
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
    const FVector& TargetPos, int32 SoldierIndex, ARiverfrontUnit* TargetUnit, double Now)
{
    if (!GetWorld())
    {
        return;
    }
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
    const FVector ImpactPos(Impact2D.X * 100.0, Impact2D.Y * 100.0, Environment->SurfaceZ(Impact2D) * 100.0 + 45.0);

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
            if (bCaptureCASQRFProof || bCaptureProgressDemo)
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
    const FVector ImpactPos(Impact2D.X * 100.0, Impact2D.Y * 100.0, Environment->SurfaceZ(Impact2D) * 100.0 + 18.0);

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
            if (bCaptureCASQRFProof || bCaptureProgressDemo)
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
            if (bCaptureCASQRFProof || bCaptureProgressDemo)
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

    const double VoiceClock = (IsCQCShowcaseCapture() || bCaptureEdgeCaseProof) ? CaptureTime : FPlatformTime::Seconds();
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
    if ((bCaptureOrdnance || bCaptureProgressDemo || bCaptureCASQRFProof || bCaptureGrenadeRPGProof || bCaptureTerrainProof || IsCQCShowcaseCapture()) && Sound)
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

    PendingGrenades.RemoveAll([this, Now](const FRiverfrontPendingGrenade& Grenade)
    {
        if (Now < Grenade.ArrivesAt)
        {
            return false;
        }
        const ARiverfrontUnit* Attacker = Grenade.Attacker.Get();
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
                Environment->AddBlastCrater(Impact2D, 1.85f);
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
                    if (bCaptureCASQRFProof || bCaptureProgressDemo)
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
            ImpactActor->SetStyle(Grenade.Kind == ERiverfrontShotKind::Mortar
                ? ERiverfrontImpactStyle::Mortar81mm : ERiverfrontImpactStyle::Grenade40mm);
            UGameplayStatics::FinishSpawningActor(ImpactActor, FTransform(Grenade.Impact));
        }
        ARiverfrontUnit* Target = Grenade.Target.Get();
        const FVector2D GroundImpact2D(Grenade.Impact.X / 100.0, Grenade.Impact.Y / 100.0);
        if (Grenade.Kind == ERiverfrontShotKind::Mortar)
        {
            USoundBase* Cue = PlaySpatialTake(MortarImpactSounds, LastMortarImpact, Grenade.Impact, 1.12f, WeaponAttenuation);
            if (Environment)
            {
                Environment->AddBlastCrater(GroundImpact2D, 3.40f);
            }
            TriggerCameraShake(Grenade.Impact, 1.05f);
            int32 Affected = 0;
            if (!bEncounterEnded)
            {
                for (ARiverfrontUnit* Unit : Units)
                {
                    if (Unit->IsAlive() && FVector::DistSquaredXY(Unit->GetActorLocation(), Grenade.Impact) <=
                        FMath::Square(RiverfrontMortarEffectRadius * 100.0))
                    {
                        ApplyCombatDamage(*Unit, Attacker, Grenade.Damage, true, ERiverfrontDamageClass::Explosive40mm);
                        ++Affected;
                    }
                }
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_IMPACT affected=%d time=%.3f cue=%s"), Affected, Now, *GetNameSafe(Cue));
            OnMortarImpact(Grenade.MortarMissionId, Grenade.Impact, Now);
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
                const double EffectiveDist = FMath::Min(CenterDist, SoldierDist + 0.75);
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
}

void ARiverfrontHUD::DrawShotEffects(const ARiverfrontController& Controller)
{
    const double Now = GetWorld()->GetTimeSeconds();
    for (const FRiverfrontShotEffect& Shot : Controller.GetShotEffects())
    {
        const double Age = Now - Shot.StartsAt;
        if (Age < 0.0)
        {
            continue;
        }

        const double Travel = Shot.TravelTime();
        const double Flight = Age / Travel;
        const double HitAge = Age - Travel;
        const bool bArmor = Shot.Kind == ERiverfrontShotKind::Armor;
        const bool bAutomatic = Shot.Kind == ERiverfrontShotKind::Automatic;
        const bool bArc = Shot.HasArc();
        const bool bMortar = Shot.Kind == ERiverfrontShotKind::Mortar;
        const bool bRPG = Shot.Kind == ERiverfrontShotKind::RPG;
        const bool bAT4 = Shot.Kind == ERiverfrontShotKind::AT4;
        const bool bHellfire = Shot.Kind == ERiverfrontShotKind::Hellfire;
        const bool bHydra = Shot.Kind == ERiverfrontShotKind::HydraRocket;
        const bool bMissile = bHellfire || bHydra;
        const bool bHandGrenade = Shot.Kind == ERiverfrontShotKind::HandGrenade;
        const bool bSmokeGrenade = Shot.Kind == ERiverfrontShotKind::SmokeGrenade;
        const bool bHandThrown = bHandGrenade || bSmokeGrenade;
        const double Scale = (bRPG || bAT4 || bMissile) ? (bHellfire ? 2.15 : 1.85) : (bArc ? 1.57 : (bArmor ? 1.0 : (bAutomatic ? 0.76 : 0.56)));
        FVector2D Muzzle, Impact;
        const bool bMuzzleVisible = Controller.ProjectWorldLocationToScreen(Shot.Muzzle, Muzzle);
        const bool bImpactVisible = Controller.ProjectWorldLocationToScreen(Shot.Impact, Impact);

        if (bRPG && Age < 0.16)
        {
            const FVector Dir = (Shot.Impact - Shot.Muzzle).GetSafeNormal2D();
            FVector2D Venturi;
            if (Controller.ProjectWorldLocationToScreen(Shot.Muzzle - Dir * 120.0, Venturi))
            {
                const double Flash = 1.0 - Age / 0.16;
                Glow(*Canvas, Venturi, 10.0 + 14.0 * (1.0 - Flash), FLinearColor(0.68f, 0.66f, 0.62f, 0.42f * Flash));
                Glow(*Canvas, Venturi, 5.0 + 9.0 * Flash, FLinearColor(1.0f, 0.62f, 0.18f, 0.80f * Flash));
            }
        }
        const double MuzzleLife = (bArmor || bArc) ? 0.080 : 0.048;
        if (!bHandThrown && !bAT4 && bMuzzleVisible && Age < MuzzleLife)
        {
            const double Flash = 1.0 - Age / MuzzleLife;
            const double MuzzleScale = (bArmor || bArc) ? Scale : (Scale * 0.72);
            Glow(*Canvas, Muzzle, (4.8 + 5.2 * Flash) * MuzzleScale, FLinearColor(1.0f, 0.64f, 0.24f, 0.26f * Flash));
            Glow(*Canvas, Muzzle, (1.6 + 2.4 * Flash) * MuzzleScale, FLinearColor(1.0f, 0.96f, 0.80f, 0.88f * Flash));
        }

        // Hellfire, Hydra-70, and 40 mm M203/Mk 19 grenades now render 100% in 3D via dedicated authored meshes
        // (SM_AGM114_Hellfire, SM_Hydra70_Rocket, SM_M406_40mm_Grenade, SM_M430_40mm_Grenade) with realistic
        // 3D volumetric trails — no flat 2D HUD tracer line overlay!
        const bool bGrenade40mm = Shot.Kind == ERiverfrontShotKind::Grenade;
        if (bArc && !bRPG && !bAT4 && !bMissile && !bGrenade40mm && Flight < 1.0)
        {
            FVector2D Previous = FVector2D::ZeroVector;
            bool bPreviousVisible = false;
            const double HorizCm = FVector::Dist2D(Shot.Muzzle, Shot.Impact);
            const double ArcHeight = bMortar ? 6800.0
                : (bSmokeGrenade ? (4.0 * FMath::Clamp(HorizCm * 0.21, 300.0, 820.0))
                : (bHandGrenade ? (4.0 * FMath::Clamp(HorizCm * 0.24, 340.0, 880.0)) : 2160.0));
            for (int32 Sample = 0; Sample <= 5; ++Sample)
            {
                const double Progress = FMath::Max(0.0, Flight - (5 - Sample) * (bHandThrown ? 0.032 : 0.039));
                const FVector OnArc = FMath::Lerp(Shot.Muzzle, Shot.Impact, Progress) + FVector(0, 0, ArcHeight * Progress * (1.0 - Progress));
                FVector2D Point;
                const bool bVisible = Controller.ProjectWorldLocationToScreen(OnArc, Point);
                if (bVisible)
                {
                    if (bPreviousVisible)
                    {
                        const FLinearColor TrailCol = bSmokeGrenade
                            ? FLinearColor(0.80f, 0.92f, 0.98f, 0.58f)
                            : (bHandGrenade ? FLinearColor(0.76f, 0.82f, 0.64f, 0.55f) : FLinearColor(0.79f, 0.77f, 0.62f));
                        DrawLine(Previous.X, Previous.Y, Point.X, Point.Y, TrailCol, bHandThrown ? 1.45f : 1.85f);
                    }
                    if (Sample == 5 && !bHandThrown)
                    {
                        Glow(*Canvas, Point, 3.2, FLinearColor(1.0f, 0.87f, 0.58f, 0.94f));
                    }
                    Previous = Point;
                }
                bPreviousVisible = bVisible;
            }
        }
        else if (!bArc && Shot.bIsTracer && bMuzzleVisible && bImpactVisible && Flight >= 0.0 && Flight < 1.14)
        {
            // Restrained, realistic short military tracer bolt (~12-16% of flight span, tapered faint tail -> crisp hot tip)
            // Point-blank CQC pistol shots (CustomTravel > 0.05) also flash brightly right at the muzzle on impact frame!
            const bool bPointBlankCQC = (Shot.CustomTravel > 0.05);
            const double BoltSpan = bPointBlankCQC ? 0.55 : (bArmor ? 0.25 : (bAutomatic ? 0.19 : 0.15));
            const double TipT = FMath::Clamp(bPointBlankCQC ? FMath::Max(Flight, 0.45) : Flight, 0.0, 1.0);
            const double TailT = FMath::Clamp(TipT - BoltSpan, 0.0, 1.0);
            const double MidT = FMath::Lerp(TailT, TipT, 0.58);
            const float FadeEnd = static_cast<float>(FMath::Clamp((1.14 - Flight) / 0.18, 0.0, 1.0));
            if (bPointBlankCQC && Flight < 0.48)
            {
                const float FlashFade = static_cast<float>(FMath::Clamp(1.0 - Flight / 0.48, 0.0, 1.0));
                Glow(*Canvas, Muzzle, 11.5 * FlashFade * Scale, FLinearColor(1.0f, 0.74f, 0.28f, 0.55f * FlashFade));
                Glow(*Canvas, Muzzle, 5.2 * FlashFade * Scale, FLinearColor(1.0f, 0.97f, 0.84f, 0.96f * FlashFade));
            }
            if (TipT > TailT + 0.005)
            {
                const FVector2D TailPt = FMath::Lerp(Muzzle, Impact, TailT);
                const FVector2D MidPt = FMath::Lerp(Muzzle, Impact, MidT);
                const FVector2D TipPt = FMath::Lerp(Muzzle, Impact, TipT);
                const FLinearColor TailCol = Shot.Side == ERiverfrontSide::Allied
                    ? FLinearColor(1.0f, 0.60f, 0.24f, (bPointBlankCQC ? 0.62f : 0.32f) * FadeEnd)
                    : FLinearColor(0.64f, 0.94f, 0.36f, 0.30f * FadeEnd);
                const FLinearColor HeadCol = Shot.Side == ERiverfrontSide::Allied
                    ? FLinearColor(1.0f, 0.92f, 0.66f, (bPointBlankCQC ? 0.98f : 0.90f) * FadeEnd)
                    : FLinearColor(0.86f, 1.0f, 0.64f, 0.86f * FadeEnd);
                const float BaseThick = bPointBlankCQC ? 2.25f : (bArmor ? 2.2f : (bAutomatic ? 1.55f : 1.30f));
                DrawLine(TailPt.X, TailPt.Y, MidPt.X, MidPt.Y, TailCol, BaseThick * 0.85f);
                DrawLine(MidPt.X, MidPt.Y, TipPt.X, TipPt.Y, HeadCol, BaseThick);
            }
        }

        // Heavy armored vehicle main-cannon impacts still show a brief shell hit flash;
        // rifle & MG impacts use 3D surface-matched dust puffs + pockmarks (NO hovering yellow 2D HUD orb!).
        if (bArmor && !bArc && bImpactVisible && HitAge >= 0.0)
        {
            const double Fade = FMath::Clamp(1.0 - HitAge / Shot.ImpactDuration(), 0.0, 1.0);
            const FVector2D Dust = Impact + FVector2D(3.5, -11.0) * (1.0 - Fade) * Scale;
            Glow(*Canvas, Dust, (4.0 + (1.0 - Fade) * 12.0) * Scale, FLinearColor(0.54f, 0.48f, 0.39f, Fade * 0.26f));
            Glow(*Canvas, Impact, (2.0 + Fade * 6.0) * Scale, FLinearColor(1.0f, 0.72f, 0.32f, Fade * Fade * 0.72f));
        }
    }

    // Draw subtle pulsing ground fuse/ignition ring + tag for live bouncing/rolling hand & smoke grenades
    // (Suppressed during HUD-free cinematic showcase capture so zero UI rings or labels appear!)
    if (!Controller.IsProgressDemoCapture() && !Controller.IsCQCShowcaseCapture() && !Controller.IsCASQRFProofCapture())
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
