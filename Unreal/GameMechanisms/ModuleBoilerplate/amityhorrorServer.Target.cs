// Copyright Tricity Project. All Rights Reserved.
// Dedicated Server build target for UE 5.3.2.
// NOTE: Packaging a dedicated server executable requires a source-built UE 5.3.2 engine
// (the Launcher installation has HAS_PREBUILT_SERVER=False).

using UnrealBuildTool;
using System.Collections.Generic;

[SupportedPlatforms(UnrealPlatformClass.Server)]
public class amityhorrorServerTarget : TargetRules
{
	public amityhorrorServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.V4;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_3;
		bUsesSteam = false;
		bUseLoggingInShipping = true;
		ExtraModuleNames.Add("amityhorror");
	}
}
