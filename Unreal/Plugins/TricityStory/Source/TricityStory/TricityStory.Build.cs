using UnrealBuildTool;

public class TricityStory : ModuleRules
{
	public TricityStory(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Json", "GameplayAbilities", "GameplayTags", "TricitySaveLoad", "TricityWeapons", "TricityAbilities", "TricityVehicleInteraction" });
		PrivateDependencyModuleNames.AddRange(new string[] { "ApplicationCore", "ImageWrapper", "InputCore", "Slate", "SlateCore", "TricityMap" });
	}
}
