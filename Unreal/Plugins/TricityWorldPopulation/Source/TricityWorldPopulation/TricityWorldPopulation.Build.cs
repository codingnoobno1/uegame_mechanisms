using UnrealBuildTool;
public class TricityWorldPopulation : ModuleRules
{
    public TricityWorldPopulation(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "AIModule", "NavigationSystem", "TricityCityLife", "TricityAudio", "UMG", "Slate", "SlateCore", "TricityMap", "GMADAWorldCore" });
    }
}
