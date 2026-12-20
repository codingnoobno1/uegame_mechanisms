using UnrealBuildTool;

public class TricityHighwaysEditor : ModuleRules
{
	public TricityHighwaysEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"TricityHighways"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd",
			"Landscape",
			"LandscapeEditor",
			"Foliage",
			"AssetTools",
			"AssetRegistry",
			"Json",
			"JsonUtilities",
			"MeshDescription",
			"StaticMeshDescription"
		});
	}
}
