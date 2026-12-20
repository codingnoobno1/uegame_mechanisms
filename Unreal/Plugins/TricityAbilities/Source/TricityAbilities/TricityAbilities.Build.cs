using UnrealBuildTool;

public class TricityAbilities : ModuleRules
{
	public TricityAbilities(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"NetCore",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"TricityCore",
			"TricityWeapons"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
		});
	}
}
