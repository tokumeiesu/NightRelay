#pragma once
#include "CoreMinimal.h"

// The connection screen can always open. Shipping an offline project should
// not add a dependency on the EOS binaries, require an account, or collect data.
namespace NRNetwork {
struct FState {
    bool Built=false,Ready=false,SignedIn=false,Busy=false,SessionInterface=false;
    FString Status;
};
FState State();
void ReadProfile();
void Account();
bool UnlockAchievement(FName Id);
bool ShowOverlay();
FString PlatformName();
void Stop();
}
