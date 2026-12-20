#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "TricityTaxiStopComponent.generated.h"

/** Add to any map actor to mark a passenger pickup/dropoff point. Place it on a legal curb pull-in. */
UCLASS(ClassGroup=(Tricity), BlueprintType, Blueprintable, meta=(BlueprintSpawnableComponent))
class TRICITYTAXI_API UTricityTaxiStopComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Taxi|Stop") FName StopId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Taxi|Stop") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Taxi|Stop", meta=(ClampMin="1")) float ArrivalRadiusMetres = 8.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Taxi|Stop", meta=(ClampMin="0")) float MaximumArrivalSpeedKmh = 5.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Taxi|Stop") bool bCanPickup = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Taxi|Stop") bool bCanDropoff = true;

	UFUNCTION(BlueprintPure, Category="Taxi|Stop") FText GetResolvedDisplayName() const;
};

