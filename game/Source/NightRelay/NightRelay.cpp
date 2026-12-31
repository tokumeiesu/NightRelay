#include "Modules/ModuleManager.h"
#include "Misc/CoreDelegates.h"
#include "NRNetworkClient.h"
#include "NRRuntimePaths.h"

class FNightRelayModule final: public FDefaultGameModuleImpl {
    FDelegateHandle Shutdown;
public:
    void StartupModule() override {
        NRRuntimePaths::Initialize();
        Shutdown=FCoreDelegates::OnEnginePreExit.AddStatic(&NRNetwork::Stop);
    }
    void ShutdownModule() override {
        FCoreDelegates::OnEnginePreExit.Remove(Shutdown);
        NRNetwork::Stop();
    }
};
IMPLEMENT_PRIMARY_GAME_MODULE(FNightRelayModule, NightRelay, "NightRelay");
