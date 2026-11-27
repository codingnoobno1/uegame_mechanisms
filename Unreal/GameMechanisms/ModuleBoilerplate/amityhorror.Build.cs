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
			"TricityMap"       // M3.6 GPS route & guidance integration inside existing AmityMinimap (zero competing map system)
		});

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"UnrealEd",
				"LandscapeEditor",
				"AssetRegistry"
			});
		}

		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicSystemLibraries.Add("dxgi.lib");
		}
	}
}
