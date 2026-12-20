using UnrealBuildTool;

public class GMADACityPopulation : ModuleRules
{
	public GMADACityPopulation(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GMADAWorldCore"
		});
	}
}
