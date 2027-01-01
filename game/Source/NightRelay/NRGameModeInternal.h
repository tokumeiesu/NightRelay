#pragma once
#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/Paths.h"

class ANRGameMode;
class APlayerController;

namespace NRGameModeInternal {
inline FString WorldDir() {
    const FString Env = FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR"));
    if (!Env.IsEmpty()) return Env;
    static FString CachedFallback;
    static bool bResolved = false;
    if (bResolved) return CachedFallback;
    bResolved = true;
    const TCHAR* RelativeCandidates[] = {
        TEXT("../../../../../../Data/World"),
        TEXT("../../../../../Data/World"),
        TEXT("../../../../Data/World"),
        TEXT("../../../Data/World"),
        TEXT("../../Data/World")
    };
    TArray<FString> Candidates;
    for (const TCHAR* Rel : RelativeCandidates) {
        Candidates.Add(FPaths::ConvertRelativePathToFull(FPaths::LaunchDir(), Rel));
        Candidates.Add(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Rel));
    }
    auto& FM = IFileManager::Get();
    for (const FString& Cand : Candidates) {
        if (FM.FileExists(*FPaths::Combine(Cand, TEXT("region.json")))) {
            CachedFallback = Cand;
            UE_LOG(LogTemp, Display, TEXT("NightRelay WorldDir fallback (region.json): %s"), *CachedFallback);
            return CachedFallback;
        }
    }
    for (const FString& Cand : Candidates) {
        if (FM.DirectoryExists(*Cand)) {
            CachedFallback = Cand;
            UE_LOG(LogTemp, Display, TEXT("NightRelay WorldDir fallback (directory): %s"), *CachedFallback);
            return CachedFallback;
        }
    }
    CachedFallback = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("World"));
    UE_LOG(LogTemp, Warning, TEXT("NightRelay WorldDir env unset and no Data/World found; using %s"), *CachedFallback);
    return CachedFallback;
}
inline FString LivingDir() {
    static FString Cached;
    if (!Cached.IsEmpty() && IFileManager::Get().DirectoryExists(*FPaths::Combine(Cached, TEXT("people")))) return Cached;
    auto& FM = IFileManager::Get();
    TArray<FString> Candidates;
    Candidates.Add(FPaths::Combine(WorldDir(), TEXT("living-479")));
    const FString Launch = FPaths::ConvertRelativePathToFull(FPaths::LaunchDir());
    Candidates.Add(FPaths::Combine(Launch, TEXT("Data/World/living-479")));
    Candidates.Add(FPaths::ConvertRelativePathToFull(FPaths::Combine(Launch, TEXT("../Data/World/living-479"))));
    Candidates.Add(FPaths::ConvertRelativePathToFull(FPaths::Combine(Launch, TEXT("../../Data/World/living-479"))));
    Candidates.Add(FPaths::ConvertRelativePathToFull(FPaths::Combine(Launch, TEXT("../../../Data/World/living-479"))));
    const FString LocalApp = FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
    if (!LocalApp.IsEmpty()) Candidates.Add(FPaths::Combine(LocalApp, TEXT("NightRelay/Game/Data/World/living-479")));
    for (const FString& C : Candidates) {
        if (FM.DirectoryExists(*FPaths::Combine(C, TEXT("people")))) {
            Cached = C;
            UE_LOG(LogTemp, Display, TEXT("NightRelay LivingDir resolved: %s"), *Cached);
            return Cached;
        }
    }
    Cached = FPaths::Combine(WorldDir(), TEXT("living-479"));
    UE_LOG(LogTemp, Warning, TEXT("NightRelay LivingDir missing people/; fallback=%s"), *Cached);
    return Cached;
}
}

namespace NRStartup {
bool HasActiveMenu();
bool EditLook(ANRGameMode* Game,int32 Slot,bool NewPlayer);
bool IsLoading();
void Tick(ANRGameMode* Game);
void Remove();
void RestoreGameInput(APlayerController* PC);
}
