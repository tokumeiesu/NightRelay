using UnrealBuildTool;
public class NRRepairCompute : ModuleRules {
 public NRRepairCompute(ReadOnlyTargetRules Target) : base(Target) {
  PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;
  PublicDependencyModuleNames.AddRange(new string[]{"Core"});
  PrivateDependencyModuleNames.AddRange(new string[]{"CoreUObject","Engine","RHI","RenderCore","Projects"});
 }
}
