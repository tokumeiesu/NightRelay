using UnrealBuildTool;
public class NRMassTraffic : ModuleRules {
    public NRMassTraffic(ReadOnlyTargetRules Target) : base(Target) {
        PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[]{"Core","CoreUObject","Engine","MassEntity"});
        // FMassEntityHandle is part of this plugin's public ticket type.
        if (Target.Version.MajorVersion > 5 || (Target.Version.MajorVersion == 5 && Target.Version.MinorVersion >= 8))
            PublicDependencyModuleNames.Add("MassCore");
        PrivateDependencyModuleNames.AddRange(new string[]{"Json"});
    }
}
