#pragma once

#include "GMADAPopulationPlanner.h"
#include "GMADAPopulationProfile.h"
#include "Subsystems/WorldSubsystem.h"
#include "GMADAPopulationSubsystem.generated.h"

class UGMADAWorldSubsystem;

/**
 * Per-world owner for a future crowd.
 * Maintain never spawns, teleports, or touches TricityWorldPopulation.
 */
UCLASS()
class GMADACITYPOPULATION_API UGMADAPopulationSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	bool Maintain(
		const UGMADAPopulationProfile* Profile,
		FName ZoneId,
		const FGMADAPopulationFocus& Focus,
		int32 ActiveAmbient,
		int32 ActiveScenario,
		FGMADAPopulationAdmission& OutAdmission);
};
