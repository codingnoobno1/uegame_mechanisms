#pragma once

#include "CoreMinimal.h"
#include "GMADATypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "GMADAWeatherSubsystem.generated.h"

/** Front ledger. SampleAt fails closed and does not invent a forecast. */
UCLASS()
class GMADAWORLDCORE_API UGMADAWeatherSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	bool AdvanceFronts(float DeltaSeconds);
	bool SampleAt(const FVector& PositionCm, FGMADAWeatherState& OutState) const;
};
