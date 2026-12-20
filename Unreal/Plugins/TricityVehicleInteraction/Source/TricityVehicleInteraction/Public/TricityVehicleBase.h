// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WheeledVehiclePawn.h"
#include "TricityPersistentVehicleRegistry.h"
#include "TricityVehicleInteractionTypes.h"
#include "TricityVehicleBase.generated.h"

class UAudioComponent;
class UCameraComponent;
class UMaterialInstanceDynamic;
class USoundBase;
class USpotLightComponent;
class USpringArmComponent;
class UTricityVehicleInteractionComponent;
class UWorldPartitionStreamingSourceComponent;

UENUM(BlueprintType)
enum class ETricityVehicleCameraMode : uint8
{
	ChaseThirdPerson     UMETA(DisplayName = "3P Chase Camera"),
	NearThirdPerson      UMETA(DisplayName = "Near Vehicle Camera"),
	FirstPersonCockpit   UMETA(DisplayName = "1P RHD Cockpit Camera"),
	ParkingTopDown       UMETA(DisplayName = "Parking Camera")
};

USTRUCT(BlueprintType)
struct TRICITYVEHICLEINTERACTION_API FTricityVehicleHudTelemetry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) float SpeedKph = 0.0f;
	UPROPERTY(BlueprintReadOnly) int32 Gear = 0;
	UPROPERTY(BlueprintReadOnly) float EngineRpm = 800.0f;
	UPROPERTY(BlueprintReadOnly) float MaxEngineRpm = 7000.0f;
	UPROPERTY(BlueprintReadOnly) float FuelNormalized = 1.0f;
	UPROPERTY(BlueprintReadOnly) float HealthNormalized = 1.0f;
	UPROPERTY(BlueprintReadOnly) bool bEngineRunning = false;
	UPROPERTY(BlueprintReadOnly) bool bBrakeLightsOn = false;
	UPROPERTY(BlueprintReadOnly) bool bIndicatorBlinkPhase = false;
	UPROPERTY(BlueprintReadOnly) ETricityHeadlightMode HeadlightMode = ETricityHeadlightMode::Off;
	UPROPERTY(BlueprintReadOnly) ETricityIndicatorMode IndicatorMode = ETricityIndicatorMode::Off;
	UPROPERTY(BlueprintReadOnly) ETricityVehicleCameraMode CameraMode = ETricityVehicleCameraMode::ChaseThirdPerson;
	UPROPERTY(BlueprintReadOnly) float WetTractionMultiplier = 1.0f;
};

/**
 * Reusable Indian Right-Hand-Drive (RHD) Chaos Hero Vehicle base class (Track G2).
 * Preserves SportsCar_Pawn untouched while providing:
 *  - Authoritative UTricityVehicleInteractionComponent (RHD driver FR + passenger FL/RR/RL seats & 4 hinged doors)
 *  - Persistent Vehicle Identity & World Partition exterior retention (Claude MODE A/B interior compatible)
 *  - 4 anti-clip cameras (Chase 3P, Near 3P, 1P RHD Cockpit, Parking)
 *  - Replicated Headlights (real spotlights), Brake Lights, Indicators (1.8 Hz), Fuel, Health & Destruction eject
 *  - Procedural wheel/suspension/steering/audio drivers + Road Solver V3 wet-road traction modulation
 */
UCLASS(Blueprintable)
class TRICITYVEHICLEINTERACTION_API ATricityVehicleBase : public AWheeledVehiclePawn
{
	GENERATED_BODY()

public:
	ATricityVehicleBase();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle")
	TObjectPtr<UTricityVehicleInteractionComponent> VehicleInteractionComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Streaming")
	TObjectPtr<UWorldPartitionStreamingSourceComponent> ExteriorRetentionStreamingSource;

	// ---- 4 Driving Cameras (Anti-Clip Configured) ----
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Camera")
	TObjectPtr<USpringArmComponent> ChaseSpringArm;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Camera")
	TObjectPtr<UCameraComponent> ChaseCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Camera")
	TObjectPtr<UCameraComponent> CockpitCameraRHD;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Camera")
	TObjectPtr<USpringArmComponent> ParkingSpringArm;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Camera")
	TObjectPtr<UCameraComponent> ParkingCamera;

	// ---- Real Replicated Lighting & Engine Audio ----
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Lights")
	TObjectPtr<USpotLightComponent> HeadlightLeft;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Lights")
	TObjectPtr<USpotLightComponent> HeadlightRight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle|Audio")
	TObjectPtr<UAudioComponent> EngineAudioComp;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Vehicle|Audio")
	TObjectPtr<USoundBase> DoorOpenSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Vehicle|Audio")
	TObjectPtr<USoundBase> DoorCloseSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Vehicle|Audio")
	TObjectPtr<USoundBase> EngineIdleLoopSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Vehicle|Audio")
	TObjectPtr<USoundBase> EngineStarterSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Vehicle|Audio")
	TObjectPtr<USoundBase> EngineShutoffSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Identity")
	FName PreferredVehicleTagId = TEXT("VEH_HERO_RHD_SEDAN");

	// ---- Runtime Controls & Server RPCs ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Camera")
	void SetCameraMode(ETricityVehicleCameraMode NewMode);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Camera")
	void CycleCameraMode();

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Lights")
	void CycleHeadlightMode();

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Lights")
	void SetHeadlightMode(ETricityHeadlightMode NewMode);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Lights")
	void SetIndicatorMode(ETricityIndicatorMode NewMode);

	UFUNCTION(Server, Reliable) void Server_SetHeadlightMode(ETricityHeadlightMode NewMode);
	UFUNCTION(Server, Reliable) void Server_SetIndicatorMode(ETricityIndicatorMode NewMode);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|State")
	void ApplyVehicleDamage(float DamageAmount);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Traction")
	void ApplyRoadWetnessTraction(float Wetness01);

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|HUD")
	FTricityVehicleHudTelemetry GetVehicleHudTelemetry() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Identity")
	FGuid GetPersistentVehicleId() const { return PersistentVehicleId; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|State")
	bool IsVehicleDestroyed() const { return bIsDestroyed; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Camera")
	ETricityVehicleCameraMode GetCameraMode() const { return ActiveCameraMode; }

protected:
	void ApplyCameraProfile();
	void ApplyLightingVisuals();
	void UpdateEngineAudioAndTraction(float DeltaSeconds);
	void HandleVehicleDestruction();
	UFUNCTION() void HandleDoorAudioStateChanged(FName DoorId, ETricityDoorState NewState);
	UFUNCTION() void HandleIgnitionAudioChanged(bool bEngineRunning);

	void InputThrottle(float Value);
	void InputBrakeReverse(float Value);
	void InputSteer(float Value);
	void InputHandbrakePressed();
	void InputHandbrakeReleased();
	void InputLookYaw(float Value);
	void InputLookPitch(float Value);

	UPROPERTY(ReplicatedUsing = OnRep_Lights)
	ETricityHeadlightMode HeadlightMode = ETricityHeadlightMode::Off;

	UPROPERTY(ReplicatedUsing = OnRep_Lights)
	ETricityIndicatorMode IndicatorMode = ETricityIndicatorMode::Off;

	UPROPERTY(Replicated)
	bool bBrakeLightsOn = false;

	UPROPERTY(Replicated)
	float FuelNormalized = 1.0f;

	UPROPERTY(Replicated)
	float VehicleHealthNormalized = 1.0f;

	UPROPERTY(ReplicatedUsing = OnRep_Destroyed)
	bool bIsDestroyed = false;

	UPROPERTY(Transient)
	ETricityVehicleCameraMode ActiveCameraMode = ETricityVehicleCameraMode::ChaseThirdPerson;

	UPROPERTY(Transient)
	FGuid PersistentVehicleId;

	UPROPERTY(Transient)
	float WetTractionMultiplier = 1.0f;

	UPROPERTY(Transient)
	float IndicatorBlinkAccumSec = 0.0f;

	UPROPERTY(Transient)
	bool bIndicatorBlinkOn = false;

	UPROPERTY(Transient)
	float RegistrySyncAccumSec = 0.0f;

	UFUNCTION() void OnRep_Lights();
	UFUNCTION() void OnRep_Destroyed();
};
