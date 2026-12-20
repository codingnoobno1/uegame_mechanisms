using UnrealBuildTool;

public class TricityTrafficSimulation : ModuleRules
{
    public TricityTrafficSimulation(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "GameplayTags",
            "TricityMobility", "TricitySignals", "TricityVehicleModding", "ChaosVehicles", "GMADAWorldCore"
        });
    }
}
