// Copyright Epic Games, Inc. All Rights Reserved.
// Tricity corridor lighting calibration panel (2026-12-01): the LIGHTING tab body of the existing start/pause menu.
// All values are read from and written to UTricityEnvironmentSubsystem (the sole light writer); the panel never
// touches lights or quality settings itself.

#pragma once

#include "CoreMinimal.h"

class SWidget;
class UWorld;

namespace TricityLightingPanel
{
	struct FHost
	{
		TFunction<void()> RequestRebuild;
		TFunction<void(const FString&)> SetStatus;
		/** true = unpause the world while the panel is open (auto exposure adapts with world time only). */
		TFunction<void(bool)> SetWorldLive;
		bool bWorldLive = false;
	};

	TSharedRef<SWidget> Build(UWorld* World, const FHost& Host);
	/** DAYLIGHT tab: Baseline / Preview A / Preview B / Reset and physical-daylight art direction (2026-12-01). */
	TSharedRef<SWidget> BuildDaylight(UWorld* World, const FHost& Host);
}
