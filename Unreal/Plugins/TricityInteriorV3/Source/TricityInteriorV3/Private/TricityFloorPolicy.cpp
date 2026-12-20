#include "TricityFloorPolicy.h"

#include "HAL/PlatformMemory.h"
#include "DynamicRHI.h"
#include "RHIStats.h"

bool FTricityInteriorBudget::Observe(const FSample& Sample)
{
	Last = Sample;
	const bool bAbove = Sample.bExternalPressure
		|| Sample.UsedPhysicalFraction >= RamPressureFraction
		|| (TextureSoftCapMB > 0.f && Sample.TextureMB >= TextureSoftCapMB);
	if (bAbove)
	{
		++Above;
		Below = 0;
	}
	else
	{
		++Below;
		Above = 0;
	}
	if (!bPressure && Above >= EnterWindows)
	{
		bPressure = true;
		return true;
	}
	if (bPressure && Below >= ExitWindows)
	{
		bPressure = false;
		return true;
	}
	return false;
}

FTricityInteriorBudget::FSample FTricityInteriorBudget::SampleNow(bool bExternalPressure)
{
	FSample Sample;
	Sample.bExternalPressure = bExternalPressure;
	const FPlatformMemoryStats Stats = FPlatformMemory::GetStats();
	if (Stats.TotalPhysical > 0)
	{
		Sample.UsedPhysicalFraction = 1.0 - double(Stats.AvailablePhysical) / double(Stats.TotalPhysical);
	}
	if (GDynamicRHI)
	{
		PRAGMA_DISABLE_DEPRECATION_WARNINGS
		FTextureMemoryStats Tex;
		RHIGetTextureMemoryStats(Tex);
		Sample.TextureMB = double(Tex.StreamingMemorySize + Tex.NonStreamingMemorySize) / (1024.0 * 1024.0);
		PRAGMA_ENABLE_DEPRECATION_WARNINGS
	}
	return Sample;
}

float FTricityFloorPolicy::DistanceToBox(const FBox& Box, const FVector& Point)
{
	if (!Box.IsValid)
	{
		return TNumericLimits<float>::Max();
	}
	return FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(Point));
}

FTricityFloorPolicyResult FTricityFloorPolicy::Select(const FTricityResolvedBuilding& Building, const FTricityFloorPolicyInput& Input)
{
	FTricityFloorPolicyResult Result;
	const FTricityBuildingSpec& Spec = Building.Spec;
	if (!Spec.FootprintLocalCm.IsValid)
	{
		return Result;
	}
	Result.bInsideFootprint = Spec.FootprintLocalCm.ExpandBy(Spec.Streaming.FootprintMarginCm).IsInsideOrOn(Input.ViewerInBuilding);
	Result.CurrentFloor = FTricityFloorMath::FloorAtWithHysteresis(Spec, Input.ViewerInBuilding.Z, Input.PreviousFloor, Input.HysteresisCm);
	if (!Result.bInsideFootprint || !Spec.Features.bFloorStreaming || Result.CurrentFloor < 0)
	{
		return Result;
	}
	const int32 Budget = Input.bUnderPressure ? 0 : FMath::Min(Input.MaxPrepared, Spec.Streaming.MaxPreparedUnits);
	if (Budget <= 0)
	{
		return Result;
	}
	struct FCandidate { FName UnitId; float Distance; int32 FloorDelta; };
	TArray<FCandidate> Candidates;
	for (const FTricityResolvedUnit& Unit : Building.Units)
	{
		const int32 Delta = FMath::Abs(Unit.Floor - Result.CurrentFloor);
		if (Delta > Input.NearbyFloors || Input.ActiveUnits.Contains(Unit.UnitId))
		{
			continue;
		}
		const float Distance = DistanceToBox(Unit.BoundsInBuilding, Input.ViewerInBuilding);
		if (Distance > Spec.Streaming.PrepareRadiusCm)
		{
			continue;
		}
		Candidates.Add({ Unit.UnitId, Distance, Delta });
	}
	// Same floor first, then nearest; ties by id so the order is stable between ticks.
	Candidates.Sort([](const FCandidate& A, const FCandidate& B)
	{
		if (A.FloorDelta != B.FloorDelta) { return A.FloorDelta < B.FloorDelta; }
		if (!FMath::IsNearlyEqual(A.Distance, B.Distance, 1.f)) { return A.Distance < B.Distance; }
		return A.UnitId.LexicalLess(B.UnitId);
	});
	for (int32 i = 0; i < Candidates.Num() && Result.Prepared.Num() < Budget; ++i)
	{
		Result.Prepared.Add(Candidates[i].UnitId);
	}
	return Result;
}
