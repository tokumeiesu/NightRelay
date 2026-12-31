using UnrealBuildTool;
public class NightRelayTarget : TargetRules {
    public NightRelayTarget(TargetInfo Target) : base(Target) {
        Type = TargetType.Game;
        // Match the selected engine shared target defaults; do not hardcode a UE minor version.
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        ExtraModuleNames.Add("NightRelay");
    }
}
