#pragma once

#include "GMADAPopulationTypes.h"

/**
 * Pure admission for one zone slot.
 * Scenario points must be ahead of travel and outside the near radius.
 * Ambient walkers are a demand only: this planner has no sidewalk graph, so it marks them unplaced.
 * Driving and parked caps are carried on the result and are never admitted here.
 */
class GMADACITYPOPULATION_API FGMADAPopulationPlanner
{
public:
	static constexpr float NearCullCm = 600.f;
	static constexpr float ForwardSpeedCm = 150.f;

	static bool TryAdmit(
		FName ZoneId,
		const TArray<FGMADAPopulationSchedule>& Schedules,
		const TArray<FGMADAScenarioPoint>& Points,
		const FGMADAPopulationFocus& Focus,
		int32 ActiveAmbient,
		int32 ActiveScenario,
		FRandomStream& Random,
		FGMADAPopulationAdmission& Out);

	static void CollectDefects(
		const TArray<FGMADAPopulationSchedule>& Schedules,
		const TArray<FGMADAScenarioPoint>& Points,
		TArray<FName>& OutDefects);

	static bool HourOpen(int32 Hour, int32 HourStart, int32 HourEnd);
};
