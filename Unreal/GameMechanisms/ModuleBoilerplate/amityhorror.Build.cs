// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class amityhorror : ModuleRules
{
	public amityhorror(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore" });

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
			"SlateCore",
			"RHI",
			"RenderCore",
			"Json",
			"JsonUtilities",
			"ChaosVehicles",   // Tricity vehicle-lab drive test & wet traction controller
			"EnhancedInput",
			"Niagara",         // Tricity camera-local rain & vehicle tyre spray
			"PhysicsCore",
			"Landscape",
			"EngineSettings",  // TricityStartMap: -TricityStartMap= override (works in Shipping)
			"TricityUI",       // AmityStartMenu hides the TricityUI gameplay/vehicle HUD layers while the menu is open
			"TricityMap",      // M3.6 GPS route & guidance integration inside existing AmityMinimap (zero competing map system)
			"TricitySaveLoad", // save/load slots, restore veil, notices
			"TricityStory",    // story mode, comic viewer, chapter objectives
			"TricityWorldPopulation",
			"TricityTrafficSimulation", // Live runtime road-traffic controls in AmityStartMenu
			"TricityWorldRuntime", // spatial, fail-closed World Partition readiness contract
			"TricityHighways",     // independent production highway corridor streaming, RLOD & telemetry
			"GMADAWorldCore",      // sector registry lookup for the minimap title and sector banner
			"GMADACityPopulation", // land-use density composed into the population director
			"TricityAccountCommerce" // native first-party SSO/store client; provider/merchant secrets stay server-side
		});

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"UnrealEd",
				"LandscapeEditor",
				"Foliage",       // Editor landscape height updates preserve foliage/collision state
				"AssetRegistry"
			});
		}

		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicSystemLibraries.Add("dxgi.lib");
		}
	}
}
