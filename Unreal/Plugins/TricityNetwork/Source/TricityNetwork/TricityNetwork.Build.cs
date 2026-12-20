using UnrealBuildTool;

public class TricityNetwork : ModuleRules
{
	public TricityNetwork(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"NetCore",
			"OnlineSubsystem",
			"OnlineSubsystemUtils",
			"ReplicationGraph",
			"ChaosVehicles",
			"EnhancedInput",
			"InputCore",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"TricityCore",
			"TricityInventory",
			"TricityWeapons",
			"TricityAbilities",
			"TricityVehicleInteraction",
			"TricityMap",
			"TricityUI",
			"TricityPhone",
			"TricityAudio",
			"TricityRendering"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Json",
			"JsonUtilities",
			"HTTP"
		});

		if (Target.Type != TargetType.Server)
		{
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"Slate",
				"SlateCore"
			});
		}
	}
}
