using UnrealBuildTool;

public class TricityInventory : ModuleRules
{
	public TricityInventory(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "GameplayTags", "NetCore", "TricityCore" });
		PrivateDependencyModuleNames.AddRange(new string[] {  });
	}
}
