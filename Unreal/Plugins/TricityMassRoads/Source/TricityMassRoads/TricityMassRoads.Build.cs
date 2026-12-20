using UnrealBuildTool;

public class TricityMassRoads : ModuleRules
{
	public TricityMassRoads(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"ZoneGraph",
			"MassTraffic",
			"TricityMap"
		});
	}
}
