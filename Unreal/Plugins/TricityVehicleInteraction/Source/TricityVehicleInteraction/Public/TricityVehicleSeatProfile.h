// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TricityVehicleInteractionTypes.h"
#include "TricityVehicleSeatProfile.generated.h"

class UMirrorDataTable;

/**
 * Reusable per-vehicle-class seat, door, socket, and animation configuration.
 * Supports Indian Right-Hand Drive (RHD), Left-Hand Drive (LHD), 2-door coupes,
 * 4-door sedans/SUVs, and future Tricity vehicles with zero C++ branching.
 */
UCLASS(BlueprintType)
class TRICITYVEHICLEINTERACTION_API UTricityVehicleSeatProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UTricityVehicleSeatProfile();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Profile")
	ETricityDriveHandedness Handedness = ETricityDriveHandedness::RightHandDrive;

	/** UE 5.3.2 UMirrorDataTable used for mirroring character entry/exit montages between LHD and Indian RHD without negative-scale vehicle mirroring. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Profile")
	TSoftObjectPtr<UMirrorDataTable> CharacterMirrorDataTable;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Steering")
	FName PedalAccelBoneName = TEXT("pedal_accel");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Steering")
	FName PedalBrakeBoneName = TEXT("pedal_brake");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Steering")
	FName SteeringWheelBoneName = TEXT("steering_wheel");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Steering")
	FName SteeringHandLeftSocket = TEXT("SteeringHand_L");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Steering")
	FName SteeringHandRightSocket = TEXT("SteeringHand_R");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Steering")
	FName GearShifterSocket = TEXT("GearShifter");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Steering")
	FTransform FallbackSteeringCenterLocal = FTransform(FRotator(0.0, 0.0, 0.0), FVector(32.0, 42.0, 82.0));

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Steering")
	float SteeringWheelRadiusCm = 17.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Steering")
	float MaxSteeringWheelVisualAngleDeg = 180.0f;

	/** Clamps hand IK anchor angle on the rim to prevent forearm crossing/inversion. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Steering")
	float MaxSteeringHandIKAngleDeg = 110.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Limits")
	float MaxInteractDistanceCm = 320.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Limits")
	float DirectWarpThresholdCm = 115.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Limits")
	float MaxEntrySpeedCmPerSec = 180.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Limits")
	float MaxSafeExitSpeedCmPerSec = 250.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Limits")
	float IgnitionDrivingDelaySec = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Limits")
	float TransitionWatchdogTimeoutSec = 4.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Doors")
	TArray<FTricityDoorConfig> Doors;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Seats")
	TArray<FTricitySeatDefinition> Seats;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Profile")
	int32 FindSeatIndexById(FName SeatId) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Profile")
	int32 FindDoorIndexById(FName DoorId) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Profile")
	int32 FindDriverSeatIndex() const;

	/** Builds a transient default Indian RHD 2-seat profile calibrated to SportsCar_Pawn bounds. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Profile")
	static UTricityVehicleSeatProfile* CreateDefaultRHDProfile(UObject* Outer = nullptr);

	/** Builds a 4-door Indian RHD Hero Sedan profile calibrated to SKM_TricityHeroSedan_RHD & City Sample sedans. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Profile")
	static UTricityVehicleSeatProfile* CreateDefaultHeroSedanRHDProfile(UObject* Outer = nullptr);

	/** Builds a transient default LHD 2-seat profile (City Sample default layout). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Profile")
	static UTricityVehicleSeatProfile* CreateDefaultLHDProfile(UObject* Outer = nullptr);
};
