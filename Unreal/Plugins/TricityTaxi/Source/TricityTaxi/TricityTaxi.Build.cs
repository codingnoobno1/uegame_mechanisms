using UnrealBuildTool;

public class TricityTaxi : ModuleRules
{
	public TricityTaxi(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[]
		{
			"Core", "CoreUObject", "Engine", "TricityMobility"
		});
	}
}
