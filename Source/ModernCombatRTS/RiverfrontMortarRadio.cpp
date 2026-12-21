#include "RiverfrontGame.h"

#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "RiverfrontUnit.h"
#include "Sound/SoundBase.h"

namespace
{
struct FMortarRadioTake
{
    const TCHAR* Speaker;
    EMortarRadioEvent Event;
    const TCHAR* Asset;
    const TCHAR* Line;
};

const FMortarRadioTake Takes[] = {
#include "RiverfrontMortarRadioLines.inl"
};

constexpr double ChannelGap = .13;
}

void ARiverfrontController::ConfigureNonSpatialRadioSound(USoundBase* Sound)
{
    if (!Sound)
    {
        return;
    }
    // Tactical / air-asset headset radio MUST NEVER attenuate with distance or get voice-stolen by combat SFX.
    Sound->Priority = 100.0f;
    Sound->bBypassVolumeScaleForPriority = true;
    Sound->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
    Sound->AttenuationSettings = nullptr;
}

bool ARiverfrontController::PlayTacticalRadio2D(USoundBase* Sound, float Volume)
{
    if (!Sound)
    {
        return false;
    }
    ConfigureNonSpatialRadioSound(Sound);
    if (UAudioComponent* Comp = UGameplayStatics::CreateSound2D(
            this, Sound, Volume, 1.0f, 0.0f, nullptr, /*bPersistAcrossLevelTransition=*/false, /*bAutoDestroy=*/true))
    {
        Comp->bAllowSpatialization = false;
        Comp->bOverrideAttenuation = false;
        Comp->bIsUISound = true;
        Comp->SetUISound(true);
        Comp->Priority = 100.0f;
        Comp->Play(0.0f);
        return true;
    }
    // Headless / fallback path
    UGameplayStatics::PlaySound2D(this, Sound, Volume, 1.0f, 0.0f, nullptr, nullptr, true);
    return false;
}

void ARiverfrontController::LoadMortarRadio()
{
    MortarRadioSounds.Reserve(UE_ARRAY_COUNT(Takes));
    for (const FMortarRadioTake& Take : Takes)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/MortarRadio/%s.%s"), Take.Asset, Take.Asset);
        USoundBase* Loaded = LoadObject<USoundBase>(nullptr, *Path);
        ConfigureNonSpatialRadioSound(Loaded);
        MortarRadioSounds.Add(Loaded);
    }
}

double ARiverfrontController::QueueMortarRadio(EMortarRadioEvent Event, const ARiverfrontUnit* Speaker, double Now)
{
    const FString Identity = Speaker ? Speaker->GetCallsign() : TEXT("Section");
    const FName Group(*FString::Printf(TEXT("%s_%d"), *Identity, static_cast<int32>(Event)));
    const int32* Previous = LastMortarRadioTake.Find(Group);
    TArray<int32, TInlineAllocator<4>> Choices;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Takes); ++Index)
    {
        if (Takes[Index].Event == Event && Identity.Equals(Takes[Index].Speaker, ESearchCase::IgnoreCase) &&
            (!Previous || *Previous != Index))
        {
            Choices.Add(Index);
        }
    }
    if (Choices.IsEmpty())
    {
        return FMath::Max(Now, MortarRadioTail);
    }
    const int32 Index = Choices[FMath::RandHelper(Choices.Num())];
    LastMortarRadioTake.Add(Group, Index);
    const USoundBase* Sound = MortarRadioSounds[Index];
    const double Duration = Sound ? Sound->GetDuration() : 1.5;
    const double At = FMath::Max(Now, MortarRadioTail);
    MortarRadioQueue.Add({Index, At, Duration});
    // Let the other voice pick up and answer after release of the handset.
    MortarRadioTail = At + Duration + FMath::FRandRange(.28f, .62f);
    return MortarRadioTail;
}

void ARiverfrontController::TickMortarRadio(double Now)
{
    if (Now >= MortarRadioUntil)
    {
        MortarRadioCaption.Reset();
    }
    if (MortarRadioQueue.IsEmpty() || Now < MortarRadioQueue[0].At || Now < MortarRadioUntil)
    {
        return;
    }
    const FRiverfrontQueuedRadio Line = MortarRadioQueue[0];
    MortarRadioQueue.RemoveAt(0);
    const FMortarRadioTake& Take = Takes[Line.TakeIndex];
    const FString Speaker = FString(Take.Speaker).Equals(TEXT("Section")) ? TEXT("MORTAR ONE") : FString(Take.Speaker).ToUpper();
    MortarRadioCaption = FString::Printf(TEXT("%s: %s"), *Speaker, Take.Line);
    MortarRadioUntil = Now + Line.Duration;
    if (USoundBase* Sound = MortarRadioSounds[Line.TakeIndex])
    {
        PlayTacticalRadio2D(Sound, 0.90f);
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_RADIO cue=%s time=%.3f"), Take.Asset, Now);
    if (bCaptureMortarRadio && (Take.Event == EMortarRadioEvent::Adjust || Take.Event == EMortarRadioEvent::Keep))
    {
        Capture(FString::Printf(TEXT("mortar-radio-observation-%d"), CaptureStage));
    }
}

void ARiverfrontController::ClearQueuedMortarRadio(double Now)
{
    MortarRadioQueue.Reset();
    MortarRadioTail = FMath::Max(Now, MortarRadioUntil + ChannelGap);
}

namespace
{
struct FApacheRadioSpec
{
    const TCHAR* Asset;
    const TCHAR* Line;
};

constexpr FApacheRadioSpec ApacheRadioSpecs[] = {
    {TEXT("SW_AR_OnStation"),      TEXT("This is Viper-1 on station.")},
    {TEXT("SW_AR_TargetsSpotted"), TEXT("Viper-1, targets spotted.")},
    {TEXT("SW_AR_Technical"),      TEXT("Viper-1, enemy technical spotted. Engaging.")},
    {TEXT("SW_AR_Infantry"),       TEXT("Viper-1, enemy infantry in the open. Engaging.")},
    {TEXT("SW_AR_Armor"),          TEXT("Viper-1, enemy armor spotted. Engaging.")},
    {TEXT("SW_AR_HitStabilizers"), TEXT("Viper-1, we're hit! Stabilizers are damaged. Returning to base.")},
    {TEXT("SW_AR_HitHydraulics"),  TEXT("Viper-1, we're hit! Hydraulic pressure is dropping. Returning to base.")},
    {TEXT("SW_AR_OutOfAmmo"),      TEXT("Viper-1, that's all folks. We're out of ammo. Returning to base.")},
    {TEXT("SW_AR_LowFuel"),        TEXT("Viper-1, running low on fuel. Returning to base.")},
    {TEXT("SW_AR_KillboxClear"),   TEXT("Viper-1, killbox is clear. Climbing out and returning to base.")},
};
static_assert(UE_ARRAY_COUNT(ApacheRadioSpecs) == static_cast<int32>(EApacheRadioEvent::Count), "ApacheRadioSpecs mismatch");
}

void ARiverfrontController::LoadApacheRadio()
{
    ApacheRadioSounds.Reset();
    ApacheRadioSounds.Reserve(UE_ARRAY_COUNT(ApacheRadioSpecs));
    for (const FApacheRadioSpec& Spec : ApacheRadioSpecs)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/ApacheRadio/%s.%s"), Spec.Asset, Spec.Asset);
        USoundBase* Loaded = LoadObject<USoundBase>(nullptr, *Path);
        ConfigureNonSpatialRadioSound(Loaded);
        ApacheRadioSounds.Add(Loaded);
    }
}

void ARiverfrontController::QueueApacheRadio(EApacheRadioEvent Event, double Now)
{
    const int32 Idx = static_cast<int32>(Event);
    if (Idx < 0 || Idx >= UE_ARRAY_COUNT(ApacheRadioSpecs))
    {
        return;
    }
    const bool bUrgentRTB = (Event == EApacheRadioEvent::HitStabilizers
        || Event == EApacheRadioEvent::HitHydraulics
        || Event == EApacheRadioEvent::OutOfAmmo
        || Event == EApacheRadioEvent::LowFuel
        || Event == EApacheRadioEvent::KillboxClear);
    if (bUrgentRTB)
    {
        // Drop any stale queued spotting callouts so emergency / RTB radio plays promptly!
        ApacheRadioQueue.Reset();
        ApacheRadioTail = FMath::Max(Now, ApacheRadioUntil);
    }
    else
    {
        // Keep target-spotting callouts fresh: replace older unplayed spotting items when rolling in on a new specific target!
        const bool bSpecificTarget = (Event == EApacheRadioEvent::Technical
            || Event == EApacheRadioEvent::Infantry
            || Event == EApacheRadioEvent::Armor);
        if (bSpecificTarget)
        {
            ApacheRadioQueue.RemoveAll([](const FRiverfrontQueuedApacheRadio& Q)
            {
                return Q.Event == EApacheRadioEvent::TargetsSpotted
                    || Q.Event == EApacheRadioEvent::Technical
                    || Q.Event == EApacheRadioEvent::Infantry
                    || Q.Event == EApacheRadioEvent::Armor;
            });
            ApacheRadioTail = ApacheRadioQueue.IsEmpty()
                ? FMath::Max(Now, ApacheRadioUntil)
                : (ApacheRadioQueue.Last().At + ApacheRadioQueue.Last().Duration + 0.22);
        }
        else if (!ApacheRadioQueue.IsEmpty() && ApacheRadioQueue.Last().Event == Event)
        {
            return;
        }
    }
    const USoundBase* Sound = ApacheRadioSounds.IsValidIndex(Idx) ? ApacheRadioSounds[Idx].Get() : nullptr;
    const double Duration = (Sound && Sound->GetDuration() > 0.1f) ? static_cast<double>(Sound->GetDuration()) : 2.0;
    const double At = FMath::Max(Now, ApacheRadioTail);
    ApacheRadioQueue.Add({Event, At, Duration});
    ApacheRadioTail = At + Duration + 0.22;
}

void ARiverfrontController::TickApacheRadio(double Now)
{
    if (Now >= ApacheRadioUntil)
    {
        ApacheRadioCaption.Reset();
    }
    if (ApacheRadioQueue.IsEmpty() || Now < ApacheRadioQueue[0].At || Now < ApacheRadioUntil)
    {
        return;
    }
    const FRiverfrontQueuedApacheRadio Item = ApacheRadioQueue[0];
    ApacheRadioQueue.RemoveAt(0);
    const int32 Idx = static_cast<int32>(Item.Event);
    if (Idx < 0 || Idx >= UE_ARRAY_COUNT(ApacheRadioSpecs))
    {
        return;
    }
    const FApacheRadioSpec& Spec = ApacheRadioSpecs[Idx];
    ApacheRadioCaption = FString::Printf(TEXT("UHF // %s"), Spec.Line);
    ApacheRadioUntil = Now + Item.Duration + 0.18;
    USoundBase* Sound = ApacheRadioSounds.IsValidIndex(Idx) ? ApacheRadioSounds[Idx].Get() : nullptr;
    bool bPlayed = false;
    if (Sound)
    {
        bPlayed = PlayTacticalRadio2D(Sound, 1.0f);
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_APACHE_RADIO cue=%s time=%.3f loaded=%d played=%d spatial=0 priority=%.0f line=\"%s\""),
        Spec.Asset, Now, Sound != nullptr ? 1 : 0, bPlayed ? 1 : 0, Sound ? Sound->Priority : 0.0f, Spec.Line);
    if (bCaptureCASQRFProof || bCaptureProgressDemo)
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=1.00 pitch=1.00"),
            FrameIndex, CaptureTime, Spec.Asset);
    }
}
