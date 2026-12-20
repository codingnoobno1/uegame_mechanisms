#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GMADAWeatherProfile.generated.h"

/** Adapter over an existing weather preset. The skeleton has no preset binding. */
UCLASS()
class GMADAWORLDCORE_API UGMADAWeatherProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	bool GetTransition(FName& OutProfileId) const;
};
