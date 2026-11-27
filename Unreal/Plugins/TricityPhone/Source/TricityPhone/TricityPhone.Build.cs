using UnrealBuildTool;

public class TricityPhone : ModuleRules
{
	public TricityPhone(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "HTTP", "WebSockets", "Json", "TricityCore", "TricityUI" });
		PrivateDependencyModuleNames.AddRange(new string[] {  });
	}
}
