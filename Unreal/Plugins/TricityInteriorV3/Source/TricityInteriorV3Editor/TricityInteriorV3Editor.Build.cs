using UnrealBuildTool;

public class TricityInteriorV3Editor : ModuleRules
{
	public TricityInteriorV3Editor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "TricityInteriorV3" });
	}
}
