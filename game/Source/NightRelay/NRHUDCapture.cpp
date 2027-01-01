#include "NRGameMode.h"
#if !UE_BUILD_SHIPPING
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UnrealClient.h"

namespace {
    FString QADir() {
        const FString Fixed = TEXT("C:/Users/syumi/Documents/NightRelay/Logs/QA");
        if (IFileManager::Get().DirectoryExists(TEXT("C:/Users/syumi/Documents/NightRelay/Logs"))) {
            IFileManager::Get().MakeDirectory(*Fixed, true);
            return Fixed;
        }
        const FString Fallback = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"));
        IFileManager::Get().MakeDirectory(*Fallback, true);
        return Fallback;
    }

    void RequestQAShot(const FString& FileName) {
        const FString FullPath = FPaths::Combine(QADir(), FileName);
        FScreenshotRequest::RequestScreenshot(FullPath, true, false);
        UE_LOG(LogTemp, Display, TEXT("NightRelay QA UI screenshot requested: %s"), *FullPath);
    }

    // Opt-in UI visual inspection run:
    //   NightRelay.exe -NRUIShots
    // or in-game console:
    //   nr.CaptureUI
    void RunUIShots(UWorld* World) {
        if (!World || !World->IsGameWorld()) return;
        APlayerController* PC = World->GetFirstPlayerController();
        auto* Hud = PC ? Cast<ANRHUD>(PC->GetHUD()) : nullptr;
        auto* GM = World->GetAuthGameMode<ANRGameMode>();
        if (!Hud || !GM) return;

        const TWeakObjectPtr<UWorld> WeakWorld(World);
        const TWeakObjectPtr<ANRHUD> WeakHud(Hud);
        const TWeakObjectPtr<ANRGameMode> WeakGM(GM);
        const auto Step = MakeShared<int32>(0);
        const auto Timer = MakeShared<FTimerHandle>();
        const auto NextAt = MakeShared<double>(FPlatformTime::Seconds() + 0.8);

        World->GetTimerManager().SetTimer(*Timer, FTimerDelegate::CreateLambda([WeakWorld, WeakHud, WeakGM, Step, Timer, NextAt] {
            UWorld* W = WeakWorld.Get();
            ANRHUD* H = WeakHud.Get();
            ANRGameMode* G = WeakGM.Get();
            if (!W || !H || !G) return;
            const double Now = FPlatformTime::Seconds();
            if (Now < *NextAt) return;

            if (G->bStartupProfileMenu) {
                RequestQAShot(TEXT("01_startup.png"));
                W->GetTimerManager().ClearTimer(*Timer);
                return;
            }

            switch (*Step) {
                case 0:
                    if (H->IsPhoneOpen()) H->TogglePhone();
                    if (H->IsMenuOpen()) H->GameMenu();
                    RequestQAShot(TEXT("02_hud_foot.png"));
                    *NextAt = Now + 0.7;
                    break;
                case 1:
                    if (!H->IsPhoneOpen()) H->TogglePhone();
                    *NextAt = Now + 0.5;
                    break;
                case 2:
                    RequestQAShot(TEXT("03_phone_ui.png"));
                    *NextAt = Now + 0.5;
                    break;
                case 3:
                    if (H->IsPhoneOpen()) H->TogglePhone();
                    if (!H->IsMenuOpen()) H->GameMenu();
                    *NextAt = Now + 0.6;
                    break;
                case 4:
                    RequestQAShot(TEXT("04_settings_menu.png"));
                    *NextAt = Now + 0.5;
                    break;
                default:
                    if (H->IsMenuOpen()) H->GameMenu();
                    UE_LOG(LogTemp, Display, TEXT("NightRelay QA UI capture sequence finished in %s"), *QADir());
                    W->GetTimerManager().ClearTimer(*Timer);
                    return;
            }
            ++(*Step);
        }), 0.1f, true);
    }

    // Legacy unattended HUD capture command
    void CaptureHUD(UWorld* World) {
        if (!World || !World->IsGameWorld() || !FApp::IsUnattended()) return;
        APlayerController* PC = World->GetFirstPlayerController();
        auto* Hud = PC ? Cast<ANRHUD>(PC->GetHUD()) : nullptr;
        if (!Hud || Hud->IsMapOpen() || Hud->IsEquipmentOpen()) return;
        const TWeakObjectPtr<ANRHUD> WeakHud(Hud);
        const auto WeakWorld = TWeakObjectPtr<UWorld>(World);
        const auto RetryUntil = FPlatformTime::Seconds() + 105.;
        const auto Timer = MakeShared<FTimerHandle>();
        World->GetTimerManager().SetTimer(*Timer, FTimerDelegate::CreateLambda([WeakWorld, WeakHud, RetryUntil, Timer] {
            auto* W = WeakWorld.Get(); if (!W) return;
            auto* H = WeakHud.Get(); auto* PC = W->GetFirstPlayerController();
            const auto* G = W->GetAuthGameMode<ANRGameMode>();
            if (H && PC && PC->GetPawn() && G && !H->IsMapOpen() && !H->IsEquipmentOpen() && G->HasLocalBuildingGeometry(PC->GetPawn()->GetActorLocation())) {
                W->GetTimerManager().ClearTimer(*Timer);
                UE_LOG(LogTemp, Display, TEXT("NightRelay QA screenshot: local building geometry committed before capture"));
                FScreenshotRequest::RequestScreenshot(TEXT("NR_Play"), false, true);
            } else if (FPlatformTime::Seconds() > RetryUntil) {
                W->GetTimerManager().ClearTimer(*Timer);
                UE_LOG(LogTemp, Warning, TEXT("NightRelay QA screenshot skipped: no committed local building geometry"));
            }
        }), .075f, true);
    }

    FAutoConsoleCommandWithWorld HudCaptureCommand(
        TEXT("nr.HUDCapture"), TEXT("Capture gameplay after local buildings commit in an unattended Development run."),
        FConsoleCommandWithWorldDelegate::CreateStatic(&CaptureHUD));
    FAutoConsoleCommandWithWorld UICaptureCommand(
        TEXT("nr.CaptureUI"), TEXT("Capture startup, HUD, phone UI, and settings menu screenshots to Logs/QA."),
        FConsoleCommandWithWorldDelegate::CreateStatic(&RunUIShots));
}
#endif
