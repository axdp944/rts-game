#include "RiverfrontGame.h"

#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "RiverfrontUnit.h"
#include "Sound/SoundBase.h"

namespace
{
struct FMortarRadioTake
{
    int32 MissionIndex; // 0..9 for mission-specific cues, -1 for shared Shot/Splash/Cancel
    int32 VoiceSlot;    // 0..1 locked persona slot (Observer: O1/O4; FDC: F6/O5)
    const TCHAR* Callsign;
    EMortarRadioEvent Event;
    const TCHAR* Asset;
    const TCHAR* Line;
};

const FMortarRadioTake Takes[] = {
#include "RiverfrontMortarRadioLines.inl"
    {-1, 0, TEXT("REDLEG"), EMortarRadioEvent::RedlegCopyHE, TEXT("SW_Arty_Redleg_CopyHE"), TEXT("Redleg, copy. HE, fire for effect.")},
    {-1, 0, TEXT("STEEL RAIN"), EMortarRadioEvent::SteelRainCopyHE, TEXT("SW_Arty_SteelRain_CopyHE"), TEXT("Steel Rain, copy. HE, fire for effect.")},
    {-1, 0, TEXT("REDLEG"), EMortarRadioEvent::RedlegFFE, TEXT("SW_Arty_Redleg_FFE"), TEXT("Redleg, copy. Fire for effect, shot, out.")},
    {-1, 0, TEXT("STEEL RAIN"), EMortarRadioEvent::SteelRainFFE, TEXT("SW_Arty_SteelRain_FFE"), TEXT("Steel Rain, copy. Fire for effect, shot, out.")},
    {-1, 0, TEXT("REDLEG"), EMortarRadioEvent::RedlegAdjust, TEXT("SW_Arty_Redleg_Adjust"), TEXT("Redleg, copy correction. Adjusting fire, shot, out.")},
    {-1, 0, TEXT("STEEL RAIN"), EMortarRadioEvent::SteelRainAdjust, TEXT("SW_Arty_SteelRain_Adjust"), TEXT("Steel Rain, copy correction. Adjusting fire, shot, out.")},
    {-1, 0, TEXT("FDC"), EMortarRadioEvent::CannotComply, TEXT("SW_Arty_CannotComply"), TEXT("Cannot comply.")},
};

constexpr double ChannelGap = 0.14;

bool IsSharedMortarRadioEvent(EMortarRadioEvent Event)
{
    return Event == EMortarRadioEvent::FdcShot
        || Event == EMortarRadioEvent::ObsShot
        || Event == EMortarRadioEvent::FdcSplash
        || Event == EMortarRadioEvent::ObsSplash
        || Event == EMortarRadioEvent::Cancel
        || Event == EMortarRadioEvent::RedlegCopyHE
        || Event == EMortarRadioEvent::SteelRainCopyHE
        || Event == EMortarRadioEvent::RedlegFFE
        || Event == EMortarRadioEvent::SteelRainFFE
        || Event == EMortarRadioEvent::RedlegAdjust
        || Event == EMortarRadioEvent::SteelRainAdjust
        || Event == EMortarRadioEvent::CannotComply;
}

int32 ResolveMissionVoiceSlot(int32 DialogueIndex, bool bObserver)
{
    const EMortarRadioEvent Anchor = bObserver ? EMortarRadioEvent::ObsID : EMortarRadioEvent::FdcID;
    for (const FMortarRadioTake& Take : Takes)
    {
        if (Take.MissionIndex == DialogueIndex && Take.Event == Anchor)
        {
            return Take.VoiceSlot;
        }
    }
    return 0;
}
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
    MortarRadioSounds.Reset();
    MortarRadioSounds.Reserve(UE_ARRAY_COUNT(Takes));
    for (const FMortarRadioTake& Take : Takes)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/MortarRadio/%s.%s"), Take.Asset, Take.Asset);
        USoundBase* Loaded = LoadObject<USoundBase>(nullptr, *Path);
        ConfigureNonSpatialRadioSound(Loaded);
        MortarRadioSounds.Add(Loaded);
    }
}

int32 ARiverfrontController::SelectNextMortarDialogue()
{
    TArray<int32, TInlineAllocator<RiverfrontMortarDialogueCount>> Choices;
    for (int32 Index = 0; Index < RiverfrontMortarDialogueCount; ++Index)
    {
        if (Index != LastMortarDialogue)
        {
            Choices.Add(Index);
        }
    }
    const int32 Picked = Choices.IsEmpty() ? 0 : Choices[FMath::RandHelper(Choices.Num())];
    LastMortarDialogue = Picked;
    return Picked;
}

double ARiverfrontController::QueueMortarRadioEvent(EMortarRadioEvent Event, int32 DialogueIndex, double Now, bool bRedlegCallsign)
{
    const int32 SafeDialogue = FMath::Clamp(DialogueIndex, 0, RiverfrontMortarDialogueCount - 1);
    const bool bShared = IsSharedMortarRadioEvent(Event);
    const bool bObserverShared = (Event == EMortarRadioEvent::ObsShot || Event == EMortarRadioEvent::ObsSplash);
    const bool bSingleSlot = (Event == EMortarRadioEvent::RedlegCopyHE
        || Event == EMortarRadioEvent::SteelRainCopyHE
        || Event == EMortarRadioEvent::RedlegFFE
        || Event == EMortarRadioEvent::SteelRainFFE
        || Event == EMortarRadioEvent::RedlegAdjust
        || Event == EMortarRadioEvent::SteelRainAdjust
        || Event == EMortarRadioEvent::CannotComply);
    const int32 WantedVoiceSlot = bSingleSlot ? 0 : (bShared ? ResolveMissionVoiceSlot(SafeDialogue, bObserverShared) : INDEX_NONE);

    int32 MatchedIndex = INDEX_NONE;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Takes); ++Index)
    {
        const FMortarRadioTake& Take = Takes[Index];
        if (Take.Event != Event)
        {
            continue;
        }
        if (bShared ? (Take.MissionIndex == -1 && Take.VoiceSlot == WantedVoiceSlot)
                    : (Take.MissionIndex == SafeDialogue))
        {
            MatchedIndex = Index;
            break;
        }
    }
    if (MatchedIndex == INDEX_NONE)
    {
        return FMath::Max(Now, MortarRadioTail);
    }

    const USoundBase* Sound = MortarRadioSounds.IsValidIndex(MatchedIndex) ? MortarRadioSounds[MatchedIndex].Get() : nullptr;
    const double Duration = (Sound && Sound->GetDuration() > 0.1f) ? static_cast<double>(Sound->GetDuration()) : 1.6;
    const double At = FMath::Max(Now, MortarRadioTail);
    MortarRadioQueue.Add({MatchedIndex, At, Duration, bRedlegCallsign});
    // Crisp PTT release -> readback handoff gap between JTAC and FDC.
    MortarRadioTail = At + Duration + FMath::FRandRange(0.22f, 0.36f);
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
    const TCHAR* SpeakerLabel = (Line.bRedlegCallsign && FCString::Strcmp(Take.Callsign, TEXT("STEEL RAIN")) == 0)
        ? TEXT("REDLEG") : Take.Callsign;
    MortarRadioCaption = FString::Printf(TEXT("%s: %s"), SpeakerLabel, Take.Line);
    MortarRadioUntil = Now + Line.Duration;
    if (USoundBase* Sound = MortarRadioSounds.IsValidIndex(Line.TakeIndex) ? MortarRadioSounds[Line.TakeIndex].Get() : nullptr)
    {
        PlayTacticalRadio2D(Sound, 0.94f);
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_MORTAR_RADIO cue=%s time=%.3f line=\"%s: %s\""),
        Take.Asset, Now, SpeakerLabel, Take.Line);
    if (bCaptureMortarRadio && Take.Event == EMortarRadioEvent::ObsAdjust)
    {
        Capture(FString::Printf(TEXT("mortar-radio-observation-%d"), CaptureStage));
    }
}

void ARiverfrontController::ClearQueuedMortarRadio(double Now, TOptional<bool> OnlyRedleg)
{
    if (OnlyRedleg.IsSet())
    {
        const bool bTargetRedleg = OnlyRedleg.GetValue();
        MortarRadioQueue.RemoveAll([bTargetRedleg](const FRiverfrontQueuedRadio& Item)
        {
            return Item.bRedlegCallsign == bTargetRedleg;
        });
        MortarRadioTail = MortarRadioQueue.IsEmpty()
            ? FMath::Max(Now, MortarRadioUntil + ChannelGap)
            : (MortarRadioQueue.Last().At + MortarRadioQueue.Last().Duration + ChannelGap);
        return;
    }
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
    if (IsAudioSyncCapture())
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_AUDIO_SYNC frame=%d t=%.3f cue=%s vol=1.00 pitch=1.00"),
            FrameIndex, CaptureTime, Spec.Asset);
    }
}
