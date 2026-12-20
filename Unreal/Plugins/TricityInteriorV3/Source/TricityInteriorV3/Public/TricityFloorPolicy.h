#pragma once

#include "CoreMinimal.h"
#include "TricityInteriorV3Types.h"

/** Memory pressure with hysteresis: RAM fraction, texture memory and GMADA's own pressure flag. */
struct TRICITYINTERIORV3_API FTricityInteriorBudget
{
	struct FSample
	{
		double UsedPhysicalFraction = 0.0;
		double TextureMB = 0.0;
		bool bExternalPressure = false;
	};

	float RamPressureFraction = 0.85f;
	float TextureSoftCapMB = 6500.f;
	int32 EnterWindows = 2;
	int32 ExitWindows = 3;

	/** Returns true when the pressure state flips. */
	bool Observe(const FSample& Sample);
	bool IsUnderPressure() const { return bPressure; }
	const FSample& GetLast() const { return Last; }

	/** Reads platform RAM and RHI texture memory now (game thread). */
	static FSample SampleNow(bool bExternalPressure);

private:
	FSample Last;
	bool bPressure = false;
	int32 Above = 0;
	int32 Below = 0;
};

struct TRICITYINTERIORV3_API FTricityFloorPolicyInput
{
	/** Viewer in the building frame (cm). */
	FVector ViewerInBuilding = FVector::ZeroVector;
	int32 PreviousFloor = -1;
	int32 MaxPrepared = 3;
	int32 NearbyFloors = 2;
	float HysteresisCm = 60.f;
	bool bUnderPressure = false;
	/** Units that already have an Active hold (they count against nothing but are skipped here). */
	TSet<FName> ActiveUnits;
};

struct TRICITYINTERIORV3_API FTricityFloorPolicyResult
{
	int32 CurrentFloor = -1;
	bool bInsideFootprint = false;
	/** Units to hold as Prepared, nearest first. */
	TArray<FName> Prepared;
};

/** Which units of one building to prepare around a viewer (doc 01 §7). Pure; unit tested. */
struct TRICITYINTERIORV3_API FTricityFloorPolicy
{
	static FTricityFloorPolicyResult Select(const FTricityResolvedBuilding& Building, const FTricityFloorPolicyInput& Input);
	/** Distance from a point to a box (0 inside). */
	static float DistanceToBox(const FBox& Box, const FVector& Point);
};
