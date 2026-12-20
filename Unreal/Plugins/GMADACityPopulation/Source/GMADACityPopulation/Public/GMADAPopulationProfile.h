#pragma once

#include "Engine/DataAsset.h"
#include "GMADAPopulationTypes.h"
#include "GMADAPopulationProfile.generated.h"

/** Authored schedules and scenario points. An empty asset admits nobody. */
UCLASS()
class GMADACITYPOPULATION_API UGMADAPopulationProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "GMADA")
	TArray<FGMADAPopulationSchedule> Schedules;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	TArray<FGMADAScenarioPoint> ScenarioPoints;

	bool HasSchedules() const { return Schedules.Num() > 0; }
};
