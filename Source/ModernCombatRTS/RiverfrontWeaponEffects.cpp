#include "RiverfrontWeaponEffects.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RiverfrontGame.h"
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
    {TEXT("SW_AutomaticRollShort"), 2},
    {TEXT("SW_AutomaticRoll"), 3},
    {TEXT("SW_AutomaticRollLong"), 4},
};
constexpr double MinimumAutomaticBurstInterval = 1.75;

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
    for (int32 Take = 1; Take <= 3; ++Take)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/SW_M4Shot%02d.SW_M4Shot%02d"), Take, Take);
        if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path))
        {
            CarbineFireSounds.Add(Sound);
        }
    }
    ArmorFireSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverfront/Audio/SW_ArmorFire.SW_ArmorFire"));
    for (const FAutomaticRoll& Roll : AutomaticRolls)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/%s.%s"), Roll.Name, Roll.Name);
        AutomaticFireSounds.Add(LoadObject<USoundBase>(nullptr, *Path));
    }
    GrenadeLaunchSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverfront/Audio/SW_GrenadeLaunch.SW_GrenadeLaunch"));
    MountedGrenadeLaunchSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverfront/Audio/SW_MK19Launch.SW_MK19Launch"));
    GrenadeImpactSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Riverfront/Audio/SW_GrenadeImpact.SW_GrenadeImpact"));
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
    Settings.AttenuationShapeExtents = FVector(13500.0, 0, 0);
    Settings.FalloffDistance = 32000.0f;
}

void ARiverfrontController::PlayVolleyEffects(ARiverfrontUnit& Attacker, ARiverfrontUnit& Target, double Now)
{
    if (Attacker.IsVehicle())
    {
        EmitShot(Attacker, Target, 0, Now);
        return;
    }

    const int32 OpeningSoldier = Attacker.GetTeamLeader(FMath::RandBool() ? ERiverfrontTeam::Alpha : ERiverfrontTeam::Bravo);
    const uint32 OrderRevision = Attacker.GetOrderRevision();
    PendingShots.Add({&Attacker, &Target, Now + FMath::FRandRange(0.23f, 0.30f), OrderRevision, OpeningSoldier});
    TArray<int32, TInlineAllocator<RiverfrontSquadSize>> FiringOrder;
    for (int32 Index = 0; Index < Attacker.GetSoldierCount(); ++Index)
    {
        if (Index != OpeningSoldier && Attacker.GetSoldierSpec(Index).Weapon != ERiverfrontSquadWeapon::RPG)
        {
            FiringOrder.Add(Index);
        }
    }
    double ShotTime = Now + FMath::FRandRange(0.35f, 0.54f);
    while (!FiringOrder.IsEmpty())
    {
        const int32 Next = FMath::RandRange(0, FiringOrder.Num() - 1);
        const int32 SoldierIndex = FiringOrder[Next];
        FiringOrder.RemoveAtSwap(Next, EAllowShrinking::No);
        const FRiverfrontSoldierSpec& Soldier = Attacker.GetSoldierSpec(SoldierIndex);
        const ERiverfrontSquadWeapon Weapon = Soldier.Weapon;
        if (Weapon == ERiverfrontSquadWeapon::M249SAW || Weapon == ERiverfrontSquadWeapon::PKM)
        {
            // Put a single, alternating gunner in each volley at a steadier point in the mix.
            if (Weapon == ERiverfrontSquadWeapon::PKM || Soldier.Team == Attacker.GetNextAutomaticTeam())
            {
                const double BurstTime = FMath::Max(Now + FMath::FRandRange(0.68f, 1.03f), Attacker.GetNextAutomaticBurstAt());
                const int32 Variation = FMath::RandHelper(UE_ARRAY_COUNT(AutomaticRolls));
                PendingShots.Add({&Attacker, &Target, BurstTime, OrderRevision, SoldierIndex, Variation});
                for (int32 Pulse = 1; Pulse < AutomaticRolls[Variation].Pulses; ++Pulse)
                {
                    PendingShots.Add({&Attacker, &Target, BurstTime + Pulse * RiverfrontAutomaticBeat, OrderRevision, SoldierIndex, INDEX_NONE});
                }
            }
        }
        else if (Weapon == ERiverfrontSquadWeapon::M4A1)
        {
            // Give the carbine shots room to read individually in the squad mix.
            const double CarbineTime = ShotTime + FMath::FRandRange(0.0f, 0.35f);
            PendingShots.Add({&Attacker, &Target, CarbineTime, OrderRevision, SoldierIndex});
            if (FMath::FRand() < 0.26f)
            {
                PendingShots.Add({&Attacker, &Target, CarbineTime + FMath::FRandRange(0.22f, 0.38f), OrderRevision, SoldierIndex});
            }
        }
        else
        {
            PendingShots.Add({&Attacker, &Target, ShotTime, OrderRevision, SoldierIndex});
            if (FMath::FRand() < 0.18f)
            {
                PendingShots.Add({&Attacker, &Target, ShotTime + FMath::FRandRange(0.17f, 0.43f), OrderRevision, SoldierIndex});
            }
        }
        ShotTime += FMath::FRandRange(0.045f, 0.17f);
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

void ARiverfrontController::UpdateCombatPresentation(double Now)
{
    PendingShots.RemoveAll([this, Now](const FRiverfrontPendingShot& Shot)
    {
        ARiverfrontUnit* Attacker = Shot.Attacker.Get();
        ARiverfrontUnit* Target = Shot.Target.Get();
        if (!Attacker || !Target || !Attacker->IsAlive() || !Target->IsAlive() || Attacker->GetOrderRevision() != Shot.OrderRevision)
        {
            return true;
        }
        if (Now < Shot.At)
        {
            return false;
        }
        if (Attacker->CanDirectFire(*Target) && !Attacker->IsMoving())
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
    if (!Speaker || !Speaker->IsAlive() || Now < NextVoiceLineAt)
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
    const bool bArmor = Attacker.IsVehicle();
    const ERiverfrontSquadWeapon Weapon = bArmor ? ERiverfrontSquadWeapon::M4A1 : Attacker.GetSoldierSpec(SoldierIndex).Weapon;
    const bool bAutomatic = Weapon == ERiverfrontSquadWeapon::M249SAW || Weapon == ERiverfrontSquadWeapon::PKM;
    const bool bCarbine = !bArmor && Weapon == ERiverfrontSquadWeapon::M4A1;
    const FVector Impact = Target.GetActorLocation() + FVector(0, 0, Target.IsVehicle() ? 130 : 115)
        + (bArmor ? FVector::ZeroVector : FVector(FMath::FRandRange(-140.0f, 140.0f), FMath::FRandRange(-140.0f, 140.0f), -24.0));
    const FVector Muzzle = Attacker.FireVisual(SoldierIndex, Target, Now);
    const ERiverfrontShotKind Kind = bArmor ? ERiverfrontShotKind::Armor
        : (bAutomatic ? ERiverfrontShotKind::Automatic : ERiverfrontShotKind::Rifle);
    ShotEffects.Add({Muzzle, Impact, Now, Attacker.GetSide(), Kind});

    if (AudioVariation == INDEX_NONE)
    {
        return;
    }
    USoundBase* Sound = bArmor ? ArmorFireSound.Get() : RifleFireSound.Get();
    if (bAutomatic && AutomaticFireSounds.IsValidIndex(AudioVariation))
    {
        Sound = AutomaticFireSounds[AudioVariation];
    }
    else if (bCarbine && !CarbineFireSounds.IsEmpty())
    {
        Sound = CarbineFireSounds[FMath::RandHelper(CarbineFireSounds.Num())];
    }
    if (Sound)
    {
        const float Pitch = (bAutomatic || bCarbine) ? 1.0f : FMath::FRandRange(0.93f, 1.07f);
        const float Volume = bArmor ? 0.59f : (bAutomatic ? 0.22f : (bCarbine ? 0.27f : 0.20f));
        UGameplayStatics::PlaySoundAtLocation(this, Sound, Muzzle, Volume, Pitch, 0.0f, WeaponAttenuation);
        if (bAutomatic)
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

void ARiverfrontController::LaunchGrenade(ARiverfrontUnit& Attacker, ARiverfrontUnit& Target, int32 SoldierIndex, double Now, int32 Damage)
{
    const bool bMounted = Attacker.IsHumvee();
    const FVector Muzzle = Attacker.FireVisual(SoldierIndex, Target, Now, true);
    const FVector Impact = Target.GetActorLocation() + FVector(0, 0, 20.0);
    ShotEffects.Add({Muzzle, Impact, Now, Attacker.GetSide(), ERiverfrontShotKind::Grenade});
    PendingGrenades.Add({&Attacker, &Target, Impact, Now + RiverfrontGrenadeFlight, Damage});
    USoundBase* LaunchSound = bMounted ? MountedGrenadeLaunchSound.Get() : GrenadeLaunchSound.Get();
    if (LaunchSound)
    {
        const float Pitch = bMounted ? FMath::FRandRange(0.97f, 1.03f) : 1.0f;
        UGameplayStatics::PlaySoundAtLocation(this, LaunchSound, Muzzle, bMounted ? 0.49f : 0.57f, Pitch, 0.0f, WeaponAttenuation);
    }
    const TCHAR* Team = bMounted ? TEXT("MOUNT") :
        (Attacker.GetSoldierSpec(SoldierIndex).Team == ERiverfrontTeam::Alpha ? TEXT("ALPHA") : TEXT("BRAVO"));
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_GRENADE_LAUNCH squad=%s team=%s target=%s time=%.3f"),
        *Attacker.GetCallsign(), Team, *Target.GetCallsign(), Now);
}

void ARiverfrontController::ResolveGrenadeImpacts(double Now)
{
    PendingGrenades.RemoveAll([this, Now](const FRiverfrontPendingGrenade& Grenade)
    {
        if (Now < Grenade.ArrivesAt)
        {
            return false;
        }
        const ARiverfrontUnit* Attacker = Grenade.Attacker.Get();
        if (GrenadeImpactSound)
        {
            const float Volume = Attacker && Attacker->IsHumvee() ? 0.38f : 0.54f;
            UGameplayStatics::PlaySoundAtLocation(this, GrenadeImpactSound, Grenade.Impact, Volume, 1.0f, 0.0f, WeaponAttenuation);
        }
        ARiverfrontUnit* Target = Grenade.Target.Get();
        const bool bHit = !bEncounterEnded && Target && Target->IsAlive() &&
            FVector::DistSquaredXY(Target->GetActorLocation(), Grenade.Impact) <= FMath::Square(260.0);
        if (bHit)
        {
            ApplyCombatDamage(*Target, Attacker, Grenade.Damage);
        }
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_GRENADE_IMPACT hit=%d time=%.3f attacker=%s target_hp=%d"),
            bHit, Now, Attacker ? *Attacker->GetCallsign() : TEXT("UNKNOWN"), Target ? Target->GetCombat().Health : 0);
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
        const bool bGrenade = Shot.Kind == ERiverfrontShotKind::Grenade;
        const double Scale = bGrenade ? 1.57 : (bArmor ? 1.0 : (bAutomatic ? 0.76 : 0.56));
        FVector2D Muzzle, Impact;
        const bool bMuzzleVisible = Controller.ProjectWorldLocationToScreen(Shot.Muzzle, Muzzle);
        const bool bImpactVisible = Controller.ProjectWorldLocationToScreen(Shot.Impact, Impact);

        if (bMuzzleVisible && Age < 0.080)
        {
            const double Flash = 1.0 - Age / 0.080;
            Glow(*Canvas, Muzzle, (6.0 + 7.0 * Flash) * Scale, FLinearColor(1.0f, 0.59f, 0.19f, 0.28f * Flash));
            Glow(*Canvas, Muzzle, (2.0 + 3.0 * Flash) * Scale, FLinearColor(1.0f, 0.95f, 0.75f, Flash));
        }

        if (bGrenade && Flight < 1.0)
        {
            FVector2D Previous = FVector2D::ZeroVector;
            bool bPreviousVisible = false;
            for (int32 Sample = 0; Sample <= 5; ++Sample)
            {
                const double Progress = FMath::Max(0.0, Flight - (5 - Sample) * 0.039);
                const FVector OnArc = FMath::Lerp(Shot.Muzzle, Shot.Impact, Progress) + FVector(0, 0, 2160.0 * Progress * (1.0 - Progress));
                FVector2D Point;
                const bool bVisible = Controller.ProjectWorldLocationToScreen(OnArc, Point);
                if (bVisible)
                {
                    if (bPreviousVisible)
                    {
                        DrawLine(Previous.X, Previous.Y, Point.X, Point.Y, FLinearColor(0.79f, 0.77f, 0.62f), 1.85f);
                    }
                    if (Sample == 5)
                    {
                        Glow(*Canvas, Point, 3.2, FLinearColor(1.0f, 0.87f, 0.58f, 0.94f));
                    }
                    Previous = Point;
                }
                bPreviousVisible = bVisible;
            }
        }
        else if (!bGrenade && bMuzzleVisible && bImpactVisible && Flight < 1.38)
        {
            const FVector2D Tip = FMath::Lerp(Muzzle, Impact, FMath::Min(Flight + 0.32, 1.0));
            const FVector2D Tail = FMath::Lerp(Muzzle, Impact, FMath::Clamp(Flight - 0.44, 0.0, 1.0));
            const FLinearColor Streak = Shot.Side == ERiverfrontSide::Allied
                ? FLinearColor(1.0f, 0.80f, 0.46f) : FLinearColor(1.0f, 0.43f, 0.28f);
            DrawLine(Tail.X, Tail.Y, Tip.X, Tip.Y, Streak, bArmor ? 2.4f : (bAutomatic ? 1.67f : 1.45f));
        }

        if (bImpactVisible && HitAge >= 0.0)
        {
            const double Fade = FMath::Clamp(1.0 - HitAge / Shot.ImpactDuration(), 0.0, 1.0);
            const FVector2D Dust = Impact + FVector2D(3.5, -11.0) * (1.0 - Fade) * Scale;
            Glow(*Canvas, Dust, (4.0 + (1.0 - Fade) * 12.0) * Scale, FLinearColor(0.54f, 0.48f, 0.39f, Fade * 0.20f));
            Glow(*Canvas, Impact, (2.0 + Fade * 6.0) * Scale, FLinearColor(1.0f, 0.80f, 0.42f, Fade * Fade * 0.72f));

            if (HitAge < 0.16)
            {
                const float SparkScale = HitAge * (bArmor || bGrenade ? 103.0 : 61.0);
                for (const FVector2D& Direction : {FVector2D(-0.91, -0.28), FVector2D(-0.31, -1.0),
                    FVector2D(0.35, -0.76), FVector2D(0.92, -0.37)})
                {
                    const FVector2D Tip = Impact + Direction * (2.0 + SparkScale);
                    Glow(*Canvas, Tip, 1.5 * (1.0 - HitAge / 0.16), FLinearColor(1.0f, 0.88f, 0.67f, Fade));
                }
            }
        }
    }
}
