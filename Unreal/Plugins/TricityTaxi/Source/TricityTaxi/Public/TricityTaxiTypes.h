#pragma once

#include "CoreMinimal.h"
#include "TricityMobilityTypes.h"
#include "TricityTaxiTypes.generated.h"

UENUM(BlueprintType)
enum class ETricityTaxiMissionState : uint8
{
	Idle,
	DrivingToPickup,
	ReadyForPickup,
	DrivingToDestination,
	ReadyForDropoff,
	Completed,
	Cancelled,
	Failed
};

USTRUCT(BlueprintType)
struct TRICITYTAXI_API FTricityTaxiRoute
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Taxi|Route") TArray<FName> LaneIds;
	UPROPERTY(BlueprintReadOnly, Category="Taxi|Route") TArray<FVector> WaypointsCm;
	UPROPERTY(BlueprintReadOnly, Category="Taxi|Route") float DistanceMetres = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category="Taxi|Route") float EstimatedSeconds = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category="Taxi|Route") bool bFound = false;
};

USTRUCT(BlueprintType)
struct TRICITYTAXI_API FTricityTaxiMissionSnapshot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Taxi|Mission") FGuid MissionId;
	UPROPERTY(BlueprintReadOnly, Category="Taxi|Mission") ETricityTaxiMissionState State = ETricityTaxiMissionState::Idle;
	UPROPERTY(BlueprintReadOnly, Category="Taxi|Mission") FText PickupName;
	UPROPERTY(BlueprintReadOnly, Category="Taxi|Mission") FText DestinationName;
	UPROPERTY(BlueprintReadOnly, Category="Taxi|Mission") float RouteDistanceMetres = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category="Taxi|Mission") float ElapsedSeconds = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category="Taxi|Mission") float EstimatedFare = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category="Taxi|Mission") float FinalFare = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category="Taxi|Mission") FString ResultCode;
};

USTRUCT(BlueprintType)
struct TRICITYTAXI_API FTricityTaxiFareSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Taxi|Fare", meta=(ClampMin="0")) float BaseFare = 40.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Taxi|Fare", meta=(ClampMin="0")) float FarePerKilometre = 18.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Taxi|Fare", meta=(ClampMin="0")) float FarePerMinute = 2.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Taxi|Fare", meta=(ClampMin="0")) float MinimumFare = 50.0f;
};

