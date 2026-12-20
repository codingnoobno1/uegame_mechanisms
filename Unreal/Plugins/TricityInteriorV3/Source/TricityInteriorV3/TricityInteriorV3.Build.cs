using UnrealBuildTool;

public class TricityInteriorV3 : ModuleRules
{
	public TricityInteriorV3(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DeveloperSettings"
		});
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Json",
			"RHI",
			"GMADAWorldCore",
			"TricityWorldRuntime"
		});
	}
}
