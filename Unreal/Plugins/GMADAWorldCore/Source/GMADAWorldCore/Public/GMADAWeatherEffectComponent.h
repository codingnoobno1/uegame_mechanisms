#pragma once

#include "Components/ActorComponent.h"
#include "GMADATypes.h"
#include "GMADAWeatherEffectComponent.generated.h"

/** Presentation hook for the existing environment director. It spawns nothing. */
UCLASS(ClassGroup = (GMADA), meta = (BlueprintSpawnableComponent))
class GMADAWORLDCORE_API UGMADAWeatherEffectComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	void ApplyWeatherSample(const FGMADAWeatherState& Sample);
};
