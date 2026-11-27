// Copyright Amity Horror / Tricity Project. All Rights Reserved.

using UnrealBuildTool;

public class TricityAnimation : ModuleRules
{
	public TricityAnimation(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameplayTags",
			"AnimGraphRuntime",
			"MotionWarping",
			"TricityVehicleInteraction",
			"TricityWeapons"
		});
	}
}
