using UnrealBuildTool;

public class TricityMap : ModuleRules
{
	public TricityMap(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "TricityCore", "TricityUI" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Json", "JsonUtilities", "GMADAWorldCore" });
		if (Target.Type != TargetType.Server)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		}
	}
}
