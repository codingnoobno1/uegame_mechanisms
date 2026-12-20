using UnrealBuildTool;

public class TricityHighways : ModuleRules
{
	public TricityHighways(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DeveloperSettings",
			"GMADAWorldCore",
			"TricityWorldRuntime",
			"TricityMap",
			"TricityMassRoads"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"PhysicsCore",
			"Json",
			"JsonUtilities",
			"RenderCore"
		});
	}
}
