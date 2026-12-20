#pragma once

#include "CoreMinimal.h"

class ULevel;

/**
 * Lighting rules for unit levels (doc 01 §10): the world's sun, sky, fog, clouds and global post stay the only ones.
 * Find reports; Sanitize also switches the offenders off at runtime (a fail-safe, not a fix: the template must be fixed).
 */
struct TRICITYINTERIORV3_API FTricityLevelSanitizer
{
	struct FReport
	{
		TArray<FString> Forbidden;
		int32 IndoorExposureZones = 0;
		int32 Actors = 0;
	};

	static FReport Find(const ULevel* Level);
	/** Returns how many components/volumes were switched off. */
	static int32 Sanitize(ULevel* Level, const FString& Label);

	static constexpr const TCHAR* IndoorExposureTag = TEXT("TricityIndoorExposure");
};
