using UnrealBuildTool;
using System.IO;
public class NightRelay : ModuleRules {
    public NightRelay(ReadOnlyTargetRules Target) : base(Target) {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "Json", "ProceduralMeshComponent", "ImageWrapper", "PhysicsCore" });
        PrivateDependencyModuleNames.AddRange(new string[] { "UMG", "Slate", "SlateCore", "GeometryCore", "RenderCore", "RHI", "AssetRegistry", "MeshDescription", "StaticMeshDescription" });
        bool WithEOS = File.Exists(Path.Combine(ModuleDirectory, "EnableEOS.buildflag"));
        PrivateDefinitions.Add("NR_WITH_EOS=" + (WithEOS ? "1" : "0"));
        if (WithEOS) PrivateDependencyModuleNames.AddRange(new string[] { "OnlineSubsystem", "OnlineSubsystemEOS", "CoreOnline", "OnlineBase" });
        bool WithSteam = File.Exists(Path.Combine(ModuleDirectory, "EnableSteam.buildflag"));
        PrivateDefinitions.Add("NR_WITH_STEAM=" + (WithSteam ? "1" : "0"));
        if (WithSteam) PrivateDependencyModuleNames.AddRange(new string[] { "OnlineSubsystem", "OnlineSubsystemSteam", "CoreOnline", "OnlineBase" });
        bool WithMass = File.Exists(Path.Combine(ModuleDirectory, "EnableMass.buildflag"));
        PrivateDefinitions.Add("NR_WITH_MASS=" + (WithMass ? "1" : "0"));
        if (WithMass) PrivateDependencyModuleNames.Add("NRMassTraffic");
        bool WithChaos = File.Exists(Path.Combine(ModuleDirectory, "EnableChaos.buildflag"));
        PrivateDefinitions.Add("NR_WITH_CHAOS=" + (WithChaos ? "1" : "0"));
        if (WithChaos) PrivateDependencyModuleNames.Add("ChaosVehicles");
        bool WithRDG = File.Exists(Path.Combine(ModuleDirectory, "EnableRDG.buildflag"));
        PrivateDefinitions.Add("NR_WITH_RDG=" + (WithRDG ? "1" : "0"));
        if (WithRDG) PrivateDependencyModuleNames.Add("NRRepairCompute");
        bool WithCesium = File.Exists(Path.Combine(ModuleDirectory, "EnableCesium.buildflag"));
        PrivateDefinitions.Add("NR_WITH_CESIUM=" + (WithCesium ? "1" : "0"));
        if (WithCesium) PrivateDependencyModuleNames.AddRange(new string[] { "CesiumRuntime" });
    }
}
