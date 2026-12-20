using UnrealBuildTool;

public class TricitySaveLoad : ModuleRules
{
	public TricitySaveLoad(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "Json" });
		PrivateDependencyModuleNames.AddRange(new string[] { "JsonUtilities", "ImageWrapper", "Slate", "SlateCore" });
	}
}
