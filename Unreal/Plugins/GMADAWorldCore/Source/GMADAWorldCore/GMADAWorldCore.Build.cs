using UnrealBuildTool;

public class GMADAWorldCore : ModuleRules
{
	public GMADAWorldCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"PhysicsCore",
			"DeveloperSettings"
		});
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Json"
		});
	}
}
