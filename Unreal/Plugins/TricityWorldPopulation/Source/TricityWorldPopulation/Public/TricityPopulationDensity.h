#pragma once

#include "CoreMinimal.h"

/** What a density provider says about one place. Scales multiply the player's density setting. */
struct FTricityPopulationDensitySample
{
	bool bValid = false;
	float PedestrianScale = 1.f;
	float TrafficScale = 1.f;
	/** campus, lakeside or road. None keeps the built-in position rule. */
	FName ZoneTag;
	/** Shown in logs. */
	FName AreaId;
};

DECLARE_DELEGATE_RetVal_OneParam(FTricityPopulationDensitySample, FTricityPopulationDensityQuery, const FVector& /*PositionCm*/);
