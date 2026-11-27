using UnrealBuildTool;

public class TricityRendering : ModuleRules
{
	public TricityRendering(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "TricityCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Json", "JsonUtilities", "RHI", "RenderCore" });
	}
}
