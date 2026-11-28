#include "RiverfrontGame.h"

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

void ARiverfrontController::LoadMortarRadio()
{
    MortarRadioSounds.Reserve(UE_ARRAY_COUNT(Takes));
    for (const FMortarRadioTake& Take : Takes)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Audio/MortarRadio/%s.%s"), Take.Asset, Take.Asset);
        MortarRadioSounds.Add(LoadObject<USoundBase>(nullptr, *Path));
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
        UGameplayStatics::PlaySound2D(this, Sound, .84f);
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
