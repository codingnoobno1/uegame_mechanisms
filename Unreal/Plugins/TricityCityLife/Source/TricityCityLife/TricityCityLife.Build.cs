using UnrealBuildTool;

public class TricityCityLife : ModuleRules
{
    public TricityCityLife(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "AIModule", "NavigationSystem", "Json", "JsonUtilities",
            "GameplayTags", "TricityCore", "TricityAudio", "TricityMobility"
        });
    }
}
