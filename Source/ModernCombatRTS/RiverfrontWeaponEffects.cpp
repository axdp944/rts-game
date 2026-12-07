#include "RiverfrontWeaponEffects.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RiverfrontEnvironment.h"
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
    for (int32 Pair = 1; Pair <= 6; ++Pair)
    {
        const FString Call = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_SquadCall%02d.SW_SquadCall%02d"), Pair, Pair);
        const FString Reply = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_SquadReply%02d.SW_SquadReply%02d"), Pair, Pair);
        USoundBase* CallSound = LoadObject<USoundBase>(nullptr, *Call);
        USoundBase* ReplySound = LoadObject<USoundBase>(nullptr, *Reply);
        if (CallSound && ReplySound)
        {
            SquadVoiceCalls.Add(CallSound);
            SquadVoiceReplies.Add(ReplySound);
        }
    }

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

    if (Now >= NextChatterAt && !SquadVoiceCalls.IsEmpty())
    {
        SpeakingSquad = &Attacker;
        const int32 PairCount = SquadVoiceCalls.Num();
        VoicePair = VoicePair == INDEX_NONE ? FMath::RandRange(0, PairCount - 1)
            : (VoicePair + FMath::RandRange(1, FMath::Max(1, PairCount - 1))) % PairCount;
        bVoiceReply = false;
        NextVoiceLineAt = Now + FMath::FRandRange(0.55f, 0.95f);
        NextChatterAt = Now + FMath::FRandRange(6.0f, 8.8f);
    }
}

int32 ARiverfrontController::PlaySuppressiveVolley(ARiverfrontUnit& Attacker, FVector2D TargetGround, ARiverfrontUnit* TargetUnit, double Now)
{
    const uint32 OrderRevision = Attacker.GetOrderRevision();
    TArray<int32, TInlineAllocator<RiverfrontSquadSize>> Riflemen;
    TArray<int32, TInlineAllocator<RiverfrontSquadSize>> AutoGunners;
    for (int32 Index = 0; Index < Attacker.GetSoldierCount(); ++Index)
    {
        const FRiverfrontSoldierSpec& Spec = Attacker.GetSoldierSpec(Index);
        if (Attacker.IsSoldierDown(Index) || Attacker.IsSoldierMedicBusy(Index) || Attacker.IsSoldierBusyThrowing(Index, Now)
            || Attacker.IsSoldierBusyAT4(Index, Now)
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
            const bool bCanFireSup = Attacker->IsSuppressingFire(Now)
                && !Attacker->IsSoldierDown(Shot.SoldierIndex)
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
        const bool bCanFireNow = !Attacker->IsSoldierDown(Shot.SoldierIndex)
            && !Attacker->IsSoldierMedicBusy(Shot.SoldierIndex)
            && !Attacker->IsSoldierBusyThrowing(Shot.SoldierIndex, Now)
            && !Attacker->IsSoldierBusyAT4(Shot.SoldierIndex, Now)
            && (!Attacker->IsInfantry() || Attacker->CanSoldierFireAt(Shot.SoldierIndex, *Target))
            && (!Attacker->IsMoving()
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
    if (!Speaker || !Speaker->IsAlive() || Now < NextVoiceLineAt || Now < MortarRadioTail)
    {
        return;
    }
    USoundBase* Voice = bVoiceReply ? SquadVoiceReplies[VoicePair].Get() : SquadVoiceCalls[VoicePair].Get();
    const int32 Leader = Speaker->GetTeamLeader(bVoiceReply ? ERiverfrontTeam::Bravo : ERiverfrontTeam::Alpha);
    UGameplayStatics::PlaySoundAtLocation(this, Voice, Speaker->SpeakerPosition(Leader), 0.95f, 1.0f, 0.0f, WeaponAttenuation);
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SQUAD_VOICE squad=%s speaker=%s cue=%s"),
        *Speaker->GetCallsign(), bVoiceReply ? TEXT("BRAVO") : TEXT("ALPHA"), *Voice->GetName());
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
    const FVector Muzzle = Attacker.FireVisual(SoldierIndex, Target, Now);

    // Scatter rifle/MG impacts naturally across enemy cover faces, wall crests, and ground around cover (NEVER floating in mid-air!)
    FVector RawAim = Target.CombatAimPoint();
    if (!bArmor)
    {
        const FVector2D ShotDir2D = (Target.GetGroundPosition() - Attacker.GetGroundPosition()).GetSafeNormal();
        const FVector2D Lateral2D(-ShotDir2D.Y, ShotDir2D.X);
        const bool bTargetCovered = Environment && Environment->IsInDirectionalCover(Target.GetGroundPosition(), Attacker.GetGroundPosition());
        double StanceSpread = 1.0;
        if (Attacker.IsOpforInfantry())
        {
            const ERiverfrontFireStance FireStance = Attacker.GetSoldierFireStance(SoldierIndex);
            if (FireStance == ERiverfrontFireStance::OverheadBlindFire) StanceSpread = 1.75;
            else if (FireStance == ERiverfrontFireStance::HipFire) StanceSpread = 1.35;
        }
        const double LatSpread = FMath::FRandRange(-240.0, 240.0) * StanceSpread;
        const double DepthSpread = (bTargetCovered ? FMath::FRandRange(-120.0, 140.0) : FMath::FRandRange(-160.0, 200.0)) * StanceSpread;
        // Aim at chest/wall-face height (45-108 cm) or down into the dirt around their boots so bullets physically strike cover & ground!
        const double HeightOffset = (FMath::FRand() < 0.42f) ? FMath::FRandRange(-96.0, -45.0) : FMath::FRandRange(-36.0, 16.0);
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
        if (bCaptureOrdnance || bCaptureProgressDemo)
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
        if (bCaptureOrdnance || bCaptureProgressDemo)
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
        bAimNearTarget = bCaptureRPG || (FMath::FRand() < 0.85f);
        Offset = bAimNearTarget ? FMath::FRandRange(30.0f, 165.0f) : FMath::FRandRange(300.0f, 760.0f);
    }
    else if (bMounted)
    {
        // Mk 19 40 mm AGL dispersion profile (tactical metres):
        //   <= 1000 m: high precision point-target fire
        //   1000..1500 m: widening dispersion (harder to hit point targets)
        //   1500..2000 m: wide area suppression
        if (TacticalDistM <= 1000.0)
        {
            Offset = FMath::FRandRange(35.0f, 165.0f);
        }
        else if (TacticalDistM <= 1500.0)
        {
            const float T = static_cast<float>((TacticalDistM - 1000.0) / 500.0);
            Offset = FMath::FRandRange(FMath::Lerp(60.0f, 240.0f, T), FMath::Lerp(190.0f, 760.0f, T));
        }
        else
        {
            const float T = FMath::Clamp(static_cast<float>((TacticalDistM - 1500.0) / 500.0), 0.0f, 1.0f);
            Offset = FMath::FRandRange(FMath::Lerp(320.0f, 650.0f, T), FMath::Lerp(880.0f, 1650.0f, T));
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
    const FVector2D Ground = Target.GetGroundPosition() + (Offset / 100.0) * FVector2D(FMath::Cos(Angle), FMath::Sin(Angle));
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
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_RPG_LAUNCH squad=%s target=%s time=%.3f flight=%.3f near=%d x=%.2f y=%.2f"),
            *Attacker.GetCallsign(), *Target.GetCallsign(), Now, FlightTime, bAimNearTarget, Ground.X, Ground.Y);
        return;
    }

    ShotEffects.Add({Muzzle, Impact, Now, Attacker.GetSide(), ERiverfrontShotKind::Grenade});
    PendingGrenades.Add({&Attacker, &Target, Impact, Now + RiverfrontGrenadeFlight, Damage});
    USoundBase* LaunchSound = bMounted ? MountedGrenadeLaunchSound.Get() : GrenadeLaunchSound.Get();
    if (LaunchSound)
    {
        const float Pitch = bMounted ? FMath::FRandRange(0.97f, 1.03f) : 1.0f;
        const float LaunchVol = bMounted ? 0.62f : 0.66f;
        UGameplayStatics::PlaySoundAtLocation(this, LaunchSound, Muzzle, LaunchVol, Pitch, 0.0f, WeaponAttenuation);
        if (bCaptureOrdnance || bCaptureProgressDemo)
        {
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=%.2f pitch=%.2f"),
                FrameIndex, CaptureTime, *LaunchSound->GetName(), LaunchVol, Pitch);
        }
    }
    const TCHAR* Team = bMounted ? TEXT("MOUNT") :
        (Attacker.GetSoldierSpec(SoldierIndex).Team == ERiverfrontTeam::Alpha ? TEXT("ALPHA") : TEXT("BRAVO"));
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_GRENADE_LAUNCH squad=%s team=%s target=%s time=%.3f near=%d x=%.2f y=%.2f"),
        *Attacker.GetCallsign(), Team, *Target.GetCallsign(), Now, bAimNearTarget, Ground.X, Ground.Y);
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

    // Subtle vocal callout for Allied throws when squad voice channel is quiet
    if (Attacker.GetSide() == ERiverfrontSide::Allied && !SquadVoiceCalls.IsEmpty() && !SpeakingSquad.IsValid() && Now >= MortarRadioTail)
    {
        USoundBase* Callout = SquadVoiceCalls[FMath::RandHelper(SquadVoiceCalls.Num())];
        if (Callout)
        {
            UGameplayStatics::PlaySoundAtLocation(this, Callout, ReleasePos, 0.85f, 1.04f, 0.0f, WeaponAttenuation);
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
    if ((bCaptureOrdnance || bCaptureProgressDemo) && Sound)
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
        const bool bHandGrenade = Shot.Kind == ERiverfrontShotKind::HandGrenade;
        const bool bSmokeGrenade = Shot.Kind == ERiverfrontShotKind::SmokeGrenade;
        const bool bHandThrown = bHandGrenade || bSmokeGrenade;
        const double Scale = (bRPG || bAT4) ? 1.85 : (bArc ? 1.57 : (bArmor ? 1.0 : (bAutomatic ? 0.76 : 0.56)));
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

        if (bArc && !bRPG && !bAT4 && Flight < 1.0)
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
        else if (!bArc && Shot.bIsTracer && bMuzzleVisible && bImpactVisible && Flight > 0.04 && Flight < 1.14)
        {
            // Restrained, realistic short military tracer bolt (~12-16% of flight span, tapered faint tail -> crisp hot tip)
            // NATO 5.56/7.62 M856 warm orange-red vs OPFOR 5.45/7.62 green-amber tracer!
            const double BoltSpan = bArmor ? 0.25 : (bAutomatic ? 0.19 : 0.15);
            const double TipT = FMath::Clamp(Flight, 0.0, 1.0);
            const double TailT = FMath::Clamp(Flight - BoltSpan, 0.0, 1.0);
            const double MidT = FMath::Lerp(TailT, TipT, 0.58);
            if (TipT > TailT + 0.005)
            {
                const FVector2D TailPt = FMath::Lerp(Muzzle, Impact, TailT);
                const FVector2D MidPt = FMath::Lerp(Muzzle, Impact, MidT);
                const FVector2D TipPt = FMath::Lerp(Muzzle, Impact, TipT);
                const float FadeEnd = static_cast<float>(FMath::Clamp((1.14 - Flight) / 0.18, 0.0, 1.0));
                const FLinearColor TailCol = Shot.Side == ERiverfrontSide::Allied
                    ? FLinearColor(1.0f, 0.60f, 0.24f, 0.32f * FadeEnd)
                    : FLinearColor(0.64f, 0.94f, 0.36f, 0.30f * FadeEnd);
                const FLinearColor HeadCol = Shot.Side == ERiverfrontSide::Allied
                    ? FLinearColor(1.0f, 0.88f, 0.58f, 0.90f * FadeEnd)
                    : FLinearColor(0.86f, 1.0f, 0.64f, 0.86f * FadeEnd);
                const float BaseThick = bArmor ? 2.2f : (bAutomatic ? 1.55f : 1.30f);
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
    if (!Controller.IsProgressDemoCapture())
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
