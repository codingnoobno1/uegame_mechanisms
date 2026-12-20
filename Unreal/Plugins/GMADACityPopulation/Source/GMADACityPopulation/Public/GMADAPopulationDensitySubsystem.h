#pragma once

#include "GMADADensityModel.h"
#include "Subsystems/WorldSubsystem.h"
#include "GMADAPopulationDensitySubsystem.generated.h"

/** Registry-driven population scales at a world position. Spawns nothing; spawners decide how to use the scales. */
UCLASS()
class GMADACITYPOPULATION_API UGMADAPopulationDensitySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	/** False with an invalid sample while the pilot is inactive, the profiles are missing, or the point is outside every sector. */
	bool SampleAt(const FVector& PositionCm, double Hour, FGMADADensitySample& OutSample) const;
};
