using UnrealBuildTool;

public class GMADAEditor : ModuleRules
{
	public GMADAEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GMADAWorldCore",
			"GMADACityPopulation"
		});
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd"
		});
	}
}
