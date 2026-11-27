using UnrealBuildTool;

public class TricityUI : ModuleRules
{
	public TricityUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"TricityCore",
			"TricityRendering"
		});

		if (Target.Type != TargetType.Server)
		{
			PublicDependencyModuleNames.AddRange(new string[]
			{
				"UMG",
				"Slate",
				"SlateCore",
				"InputCore"
			});
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"MoviePlayer",
				"ImageWrapper",
				"RenderCore"
			});
		}
	}
}
