using UnrealBuildTool;

public class TricityRendering : ModuleRules
{
	public TricityRendering(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "TricityCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Json", "JsonUtilities", "RHI", "RenderCore" });
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicSystemLibraries.Add("dxgi.lib"); // Maximum Quality: per-process VRAM usage/budget (IDXGIAdapter3::QueryVideoMemoryInfo)
		}
	}
}
