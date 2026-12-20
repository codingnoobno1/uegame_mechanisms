using UnrealBuildTool;

public class TricitySignals : ModuleRules
{
    public TricitySignals(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "NetCore", "TricityMobility" });
    }
}
