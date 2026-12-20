using UnrealBuildTool;

public class TricityTrafficBehavior : ModuleRules
{
    public TricityTrafficBehavior(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "GameplayTags",
            "TricityMobility", "TricitySignals", "TricityTrafficSimulation",
            "TricityVehicleModding", "ChaosVehicles"
        });
    }
}