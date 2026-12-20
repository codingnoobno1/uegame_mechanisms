using UnrealBuildTool;

public class TricityVehicleModding : ModuleRules
{
    public TricityVehicleModding(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "GameplayTags", "ChaosVehicles",
            "TricityCore", "TricityVehicleInteraction"
        });
        PrivateDependencyModuleNames.AddRange(new[] { "Json", "JsonUtilities" });
    }
}
