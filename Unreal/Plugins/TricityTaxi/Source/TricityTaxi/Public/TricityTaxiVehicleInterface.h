#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TricityTaxiTypes.h"
#include "TricityTaxiVehicleInterface.generated.h"

UINTERFACE(BlueprintType)
class TRICITYTAXI_API UTricityTaxiVehicleInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * Vehicle integration seam. A vehicle plugin can implement this interface directly, or add
 * UTricityTaxiVehicleComponent to its vehicle actor for a ready-to-use velocity-based adapter.
 * Taxi missions never depend on Chaos Vehicles or a particular pawn base class.
 */
class TRICITYTAXI_API ITricityTaxiVehicleInterface
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Taxi|Vehicle")
	bool IsTaxiServiceAvailable() const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Taxi|Vehicle")
	float GetTaxiVehicleSpeedKmh() const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Taxi|Vehicle")
	void OnTaxiRouteUpdated(const FTricityTaxiRoute& Route);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Taxi|Vehicle")
	void OnTaxiPassengerStateChanged(bool bPassengerOnboard);
};

