using UnrealBuildTool;
public class NightRelayEditorTarget : TargetRules {
    public NightRelayEditorTarget(TargetInfo Target) : base(Target) {
        Type = TargetType.Editor;
        // Match the selected engine shared target defaults; do not hardcode a UE minor version.
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        ExtraModuleNames.Add("NightRelay");
    }
}
