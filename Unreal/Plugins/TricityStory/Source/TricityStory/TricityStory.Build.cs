using UnrealBuildTool;

public class TricityStory : ModuleRules
{
	public TricityStory(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Json", "TricitySaveLoad" });
		PrivateDependencyModuleNames.AddRange(new string[] { "ApplicationCore", "ImageWrapper", "InputCore", "Slate", "SlateCore", "TricityMap" });
	}
}
