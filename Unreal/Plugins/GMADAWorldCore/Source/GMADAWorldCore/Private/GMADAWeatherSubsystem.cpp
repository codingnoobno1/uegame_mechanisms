#include "GMADAWeatherSubsystem.h"

#include "Engine/World.h"

bool UGMADAWeatherSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

bool UGMADAWeatherSubsystem::AdvanceFronts(float DeltaSeconds)
{
	(void)DeltaSeconds;
	return false;
}

bool UGMADAWeatherSubsystem::SampleAt(const FVector& PositionCm, FGMADAWeatherState& OutState) const
{
	(void)PositionCm;
	OutState = FGMADAWeatherState();
	return false;
}
