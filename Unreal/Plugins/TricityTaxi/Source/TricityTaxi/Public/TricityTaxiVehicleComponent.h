#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TricityTaxiVehicleInterface.h"
#include "TricityTaxiVehicleComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTricityTaxiRouteEvent, const FTricityTaxiRoute&, Route);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTricityTaxiPassengerEvent, bool, bPassengerOnboard);

/**
 * Drop-in adapter for any vehicle actor. It reads speed from the actor's current velocity and
 * relays route/passenger events to Blueprint. Vehicle plugins may replace it with their own
 * interface implementation when they need custom speed sources or navigation behavior.
 */
UCLASS(ClassGroup=(Tricity), BlueprintType, Blueprintable, meta=(BlueprintSpawnableComponent))
class TRICITYTAXI_API UTricityTaxiVehicleComponent : public UActorComponent, public ITricityTaxiVehicleInterface
{
	GENERATED_BODY()

public:
	UTricityTaxiVehicleComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Taxi|Vehicle") bool bAvailableForTaxi = true;
	UPROPERTY(BlueprintAssignable, Category="Taxi|Vehicle") FTricityTaxiRouteEvent OnRouteUpdated;
	UPROPERTY(BlueprintAssignable, Category="Taxi|Vehicle") FTricityTaxiPassengerEvent OnPassengerStateChanged;

	virtual bool IsTaxiServiceAvailable_Implementation() const override;
	virtual float GetTaxiVehicleSpeedKmh_Implementation() const override;
	virtual void OnTaxiRouteUpdated_Implementation(const FTricityTaxiRoute& Route) override;
	virtual void OnTaxiPassengerStateChanged_Implementation(bool bPassengerOnboard) override;

	UFUNCTION(BlueprintPure, Category="Taxi|Vehicle") bool HasPassenger() const { return bPassengerOnboard; }

private:
	UPROPERTY(Transient) bool bPassengerOnboard = false;
};

