#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TricityTrafficTypes.generated.h"

UENUM(BlueprintType)
enum class ETricityTrafficAgentState : uint8
{
    Disabled,
    Spawning,
    Cruising,
    Following,
    ApproachingJunction,
    WaitingAtSignal,
    Yielding,
    ChangingLane,
    Parking,
    Parked,
    Recovering,
    Despawning
};

UENUM(BlueprintType)
enum class ETricityTrafficVehicleClass : uint8
{
    TwoWheeler,
    AutoRickshaw,
    Hatchback,
    Sedan,
    SUV,
    Van,
    Bus,
    LightCommercial,
    HeavyGoods,
    Emergency
};

UENUM(BlueprintType)
enum class ETricityTrafficDetailTier : uint8
{
    Full,
    Reduced,
    Kinematic,
    Dormant
};

USTRUCT(BlueprintType)
struct TRICITYTRAFFICSIMULATION_API FTricityTrafficControlCommand
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) float Throttle01 = 0.0f;
    UPROPERTY(BlueprintReadOnly) float Brake01 = 0.0f;
    UPROPERTY(BlueprintReadOnly) float Steering = 0.0f;
    UPROPERTY(BlueprintReadOnly) float TargetSpeedKmh = 0.0f;
    UPROPERTY(BlueprintReadOnly) bool bHandbrake = false;
    UPROPERTY(BlueprintReadOnly) bool bHorn = false;
};

USTRUCT(BlueprintType)
struct TRICITYTRAFFICSIMULATION_API FTricityTrafficRouteProgress
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) TArray<FName> LaneIds;
    UPROPERTY(BlueprintReadOnly) int32 LaneIndex = 0;
    UPROPERTY(BlueprintReadOnly) float DistanceAlongLaneM = 0.0f;
    UPROPERTY(BlueprintReadOnly) float LaneLengthM = 0.0f;
    UPROPERTY(BlueprintReadOnly) bool bRouteComplete = false;
};

USTRUCT(BlueprintType)
struct TRICITYTRAFFICSIMULATION_API FTricityTrafficAgentSnapshot
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) int32 AgentId = INDEX_NONE;
    UPROPERTY(BlueprintReadOnly) FName CurrentLaneId;
    UPROPERTY(BlueprintReadOnly) float DistanceAlongLaneM = 0.0f;
    UPROPERTY(BlueprintReadOnly) float SpeedKmh = 0.0f;
    UPROPERTY(BlueprintReadOnly) float LengthM = 4.5f;
    UPROPERTY(BlueprintReadOnly) ETricityTrafficAgentState State = ETricityTrafficAgentState::Disabled;
    UPROPERTY(BlueprintReadOnly) ETricityTrafficDetailTier DetailTier = ETricityTrafficDetailTier::Full;
    UPROPERTY(BlueprintReadOnly) TObjectPtr<AActor> Actor = nullptr;
};

USTRUCT(BlueprintType)
struct TRICITYTRAFFICSIMULATION_API FTricityLaneTrafficMetrics
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) FName LaneId;
    UPROPERTY(BlueprintReadOnly) int32 VehicleCount = 0;
    UPROPERTY(BlueprintReadOnly) float MeanSpeedKmh = 0.0f;
    UPROPERTY(BlueprintReadOnly) float Occupancy01 = 0.0f;
    UPROPERTY(BlueprintReadOnly) float QueueLengthM = 0.0f;
};

USTRUCT(BlueprintType)
struct TRICITYTRAFFICSIMULATION_API FTricityTrafficDensitySettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) int32 MaximumActiveVehicles = 120;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) int32 MaximumFullDetailVehicles = 24;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) int32 MaximumReducedDetailVehicles = 48;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1")) float FullDetailRadiusM = 120.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1")) float ReducedDetailRadiusM = 300.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1")) float DespawnRadiusM = 650.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.02")) float SimulationStepSeconds = 0.1f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1")) int32 MaximumAgentsPerStep = 48;
};
