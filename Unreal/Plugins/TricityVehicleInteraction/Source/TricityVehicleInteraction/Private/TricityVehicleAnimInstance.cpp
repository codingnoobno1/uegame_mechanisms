// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityVehicleAnimInstance.h"
#include "GameFramework/Actor.h"
#include "TricityVehicleInteractionComponent.h"
#include "TricityVehicleSeatProfile.h"

namespace
{
	const FName DoorId_FL(TEXT("FL"));
	const FName DoorId_FR(TEXT("FR"));
	const FName DoorId_RL(TEXT("RL"));
	const FName DoorId_RR(TEXT("RR"));
}

UTricityVehicleAnimInstance::UTricityVehicleAnimInstance(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

UTricityVehicleInteractionComponent* UTricityVehicleAnimInstance::ResolveInteractionComponent()
{
	if (CachedInteractionComp.IsValid())
	{
		return CachedInteractionComp.Get();
	}

	if (AActor* OwnerActor = GetOwningActor())
	{
		CachedInteractionComp = OwnerActor->FindComponentByClass<UTricityVehicleInteractionComponent>();
	}

	return CachedInteractionComp.Get();
}

void UTricityVehicleAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	UTricityVehicleInteractionComponent* InteractComp = ResolveInteractionComponent();
	if (!InteractComp)
	{
		return;
	}

	const UTricityVehicleSeatProfile* Profile = InteractComp->GetSeatProfile();
	if (Profile)
	{
		for (const FTricityDoorConfig& DoorCfg : Profile->Doors)
		{
			DoorAnglesById.Add(DoorCfg.DoorId, InteractComp->GetSignedDoorYawDeg(DoorCfg.DoorId));
		}
	}

	DoorAngle_FL = InteractComp->GetSignedDoorYawDeg(DoorId_FL);
	DoorAngle_FR = InteractComp->GetSignedDoorYawDeg(DoorId_FR);
	DoorAngle_RL = InteractComp->GetSignedDoorYawDeg(DoorId_RL);
	DoorAngle_RR = InteractComp->GetSignedDoorYawDeg(DoorId_RR);

	const float MaxVisualDeg = Profile ? Profile->MaxSteeringWheelVisualAngleDeg : 180.0f;
	const float TargetSteerDeg = FMath::Clamp(InteractComp->GetNormalizedSteeringInput(), -1.0f, 1.0f) * MaxVisualDeg;
	SteeringWheelAngleDeg = FMath::FInterpTo(SteeringWheelAngleDeg, TargetSteerDeg, DeltaSeconds, SteeringSmoothSpeed);

	bHasDriver = InteractComp->HasSeatedDriver();
}
