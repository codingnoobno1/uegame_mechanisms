using UnrealBuildTool;

public class TricityAudio : ModuleRules
{
	public TricityAudio(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "PhysicsCore", "AudioMixer", "TricityCore" });
		PrivateDependencyModuleNames.AddRange(new string[] {  });
	}
}
