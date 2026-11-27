// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "VehicleAnimationInstance.h"
#include "TricityVehicleAnimInstance.generated.h"

class UTricityVehicleInteractionComponent;

/**
 * Vehicle AnimInstance subclassing Chaos UVehicleAnimationInstance so wheel spin,
 * steering knuckles, and suspension continue untouched while exposing live signed
 * door hinge angles and steering wheel rotation from UTricityVehicleInteractionComponent.
 */
UCLASS(Blueprintable)
class TRICITYVEHICLEINTERACTION_API UTricityVehicleAnimInstance : public UVehicleAnimationInstance
{
	GENERATED_BODY()

public:
	UTricityVehicleAnimInstance(const FObjectInitializer& ObjectInitializer);

	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** Signed door hinge yaw angles (deg) for direct Modify Bone nodes in ABP_TricityVehicle. */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Anim")
	float DoorAngle_FL = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Anim")
	float DoorAngle_FR = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Anim")
	float DoorAngle_RL = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Anim")
	float DoorAngle_RR = 0.0f;

	/** General map of DoorId -> signed Yaw angle (deg) for custom multi-door vehicles. */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Anim")
	TMap<FName, float> DoorAnglesById;

	/** Smoothed steering wheel visual rotation in degrees (-MaxSteeringWheelVisualAngleDeg .. +Max). */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Anim")
	float SteeringWheelAngleDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Anim")
	bool bHasDriver = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Anim")
	float SteeringSmoothSpeed = 12.0f;

protected:
	UPROPERTY(Transient)
	TWeakObjectPtr<UTricityVehicleInteractionComponent> CachedInteractionComp;

	UTricityVehicleInteractionComponent* ResolveInteractionComponent();
};
