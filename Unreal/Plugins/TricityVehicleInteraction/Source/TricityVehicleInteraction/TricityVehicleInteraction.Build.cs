// Copyright Amity Horror / Tricity Project. All Rights Reserved.

using UnrealBuildTool;

public class TricityVehicleInteraction : ModuleRules
{
	public TricityVehicleInteraction(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"ChaosVehicles",
			"MotionWarping",
			"EnhancedInput",
			"NetCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"AnimGraphRuntime",
			"GameplayTags"
		});
	}
}
