#include "RiverfrontGame.h"

#include "Engine/World.h"
#include "Kismet/KismetSystemLibrary.h"
#include "RiverfrontUnit.h"

void ARiverfrontController::RunSupportUnitsCapture()
{
    const auto* Air = Units.FindByPredicate([](const ARiverfrontUnit* Unit) { return Unit->IsApache(); });
    const auto* Gun = Units.FindByPredicate([](const ARiverfrontUnit* Unit) { return Unit->IsDShK(); });
    if (!Air || !Gun)
    {
        return;
    }
    ARiverfrontUnit* Apache = Air->Get();
    ARiverfrontUnit* DShK = Gun->Get();
    if (CaptureStage == 0)
    {
        Selected = Apache;
        FocusSelected();
        Zoom = .13;
        CameraYawOffset = 25;
        UpdateCamera(0, true);
        CaptureStage = 1;
    }
    else if (CaptureStage == 1 && CaptureTime >= 2)
    {
        Capture(TEXT("apache-ingame-hover"));
        CaptureStage = 2;
    }
    else if (CaptureStage == 2 && CaptureTime >= 2.5)
    {
        Selected = DShK;
        FocusSelected();
        Zoom = .027;
        CameraYawOffset = 15;
        UpdateCamera(0, true);
        CaptureStage = 3;
    }
    else if (CaptureStage == 3 && CaptureTime >= 4)
    {
        Capture(TEXT("dshk-ingame-crew"));
        CaptureStage = 4;
    }
    else if (CaptureStage == 4 && CaptureTime >= 4.5)
    {
        // Bring only the reviewed pair into contact; both use regular orders and damage.
        Selected = Apache;
        Apache->OrderMove({-2, -12});
        Focus = {-2, -12};
        Zoom = .32;
        bLowAngle = false;
        UpdateCamera(0, true);
        CaptureStage = 5;
    }
    else if (CaptureStage == 5 && !Apache->IsMoving())
    {
        Apache->OrderAttack(*DShK);
        DShK->OrderAttack(*Apache);
        CaptureStage = 6;
    }
    else if (CaptureStage == 6 && ShotEffects.ContainsByPredicate([](const FRiverfrontShotEffect& Shot)
        { return Shot.Side == ERiverfrontSide::Opfor; }))
    {
        Capture(TEXT("apache-dshk-engagement"));
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SUPPORT_PROOF apache_hp=%d dshk_hp=%d"),
            Apache->GetCombat().Health, DShK->GetCombat().Health);
        CaptureStage = 7;
    }
    else if (CaptureStage == 7)
    {
        Selected = DShK;
        FocusSelected();
        Zoom = .025;
        UpdateCamera(0, true);
        CaptureStage = 8;
    }
    else if (CaptureStage == 8 && CaptureTime >= 9.5)
    {
        Capture(TEXT("dshk-ingame-elevated-fire"));
        CaptureStage = 9;
    }
    else if (CaptureStage == 9 && CaptureTime >= 10.1)
    {
        Selected = Apache;
        FocusSelected();
        Zoom = .105;
        UpdateCamera(0, true);
        CaptureStage = 10;
    }
    else if (CaptureStage == 10 && CaptureTime >= 11.5)
    {
        Capture(TEXT("apache-ingame-chain-gun"));
        CaptureStage = 11;
    }
    else if (CaptureStage == 11 && CaptureTime >= 12)
    {
        Apache->OrderMove({-55,-25});
        CaptureStage = 12;
    }
    else if (CaptureStage == 12 && !Apache->IsMoving())
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_SUPPORT_RETREAT apache_alive=%d position=(%.1f,%.1f)"),
            Apache->IsAlive(), Apache->GetGroundPosition().X, Apache->GetGroundPosition().Y);
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        CaptureStage = 13;
    }
    if (CaptureTime > 35)
    {
        UE_LOG(LogTemp, Error, TEXT("RIVERFRONT_SUPPORT_PROOF_TIMEOUT stage=%d"), CaptureStage);
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
    }
}
