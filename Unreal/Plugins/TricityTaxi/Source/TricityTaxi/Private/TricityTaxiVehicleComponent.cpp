#include "TricityTaxiVehicleComponent.h"

#include "GameFramework/Actor.h"
#include "Components/PrimitiveComponent.h"

UTricityTaxiVehicleComponent::UTricityTaxiVehicleComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UTricityTaxiVehicleComponent::IsTaxiServiceAvailable_Implementation() const
{
	return bAvailableForTaxi && IsValid(GetOwner());
}

float UTricityTaxiVehicleComponent::GetTaxiVehicleSpeedKmh_Implementation() const
{
	const AActor* Owner = GetOwner();
	if (!IsValid(Owner)) return 0.0f;
	return Owner->GetVelocity().Size() * 0.036f; // cm/s -> km/h
}

void UTricityTaxiVehicleComponent::OnTaxiRouteUpdated_Implementation(const FTricityTaxiRoute& Route)
{
	OnRouteUpdated.Broadcast(Route);
}

void UTricityTaxiVehicleComponent::OnTaxiPassengerStateChanged_Implementation(bool bNewPassengerOnboard)
{
	if (bPassengerOnboard == bNewPassengerOnboard) return;
	bPassengerOnboard = bNewPassengerOnboard;
	OnPassengerStateChanged.Broadcast(bPassengerOnboard);
}
