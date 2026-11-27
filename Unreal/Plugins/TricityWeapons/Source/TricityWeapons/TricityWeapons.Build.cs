using UnrealBuildTool;

public class TricityWeapons : ModuleRules
{
	public TricityWeapons(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "GameplayTags", "TricityCore", "TricityInventory" });
		PrivateDependencyModuleNames.AddRange(new string[] {  });
	}
}
