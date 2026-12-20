#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TricityMobilityTypes.generated.h"

UENUM(BlueprintType)
enum class ETricityLaneUse : uint8
{
    GeneralTraffic, Bus, Service, Parking, Bicycle, Pedestrian, Emergency, Restricted
};

UENUM(BlueprintType)
enum class ETricityTurnType : uint8
{
    Straight, Left, Right, UTurn, Merge, Diverge, Roundabout
};

USTRUCT(BlueprintType)
struct TRICITYMOBILITY_API FTricityLaneLink
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName TargetLaneId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) ETricityTurnType Turn = ETricityTurnType::Straight;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float CostSeconds = 0.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bSignalControlled = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SignalGroupId;
};

USTRUCT(BlueprintType)
struct TRICITYMOBILITY_API FTricityLaneRecord
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName LaneId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName RoadSegmentId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) ETricityLaneUse Use = ETricityLaneUse::GeneralTraffic;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FVector> CenterlineCm;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FTricityLaneLink> Successors;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.5")) float WidthM = 3.25f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float SpeedLimitKmh = 40.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bLeftHandTraffic = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bMotorVehiclesAllowed = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bRoundaboutCirculatory = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FGameplayTagContainer Restrictions;
};

USTRUCT(BlueprintType)
struct TRICITYMOBILITY_API FTricityJunctionRecord
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName JunctionId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector LocationCm = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> IncomingLaneIds;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> OutgoingLaneIds;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bSignalized = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bRoundabout = false;
};

USTRUCT(BlueprintType)
struct TRICITYMOBILITY_API FTricityRoute
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) TArray<FName> LaneIds;
    UPROPERTY(BlueprintReadOnly) float EstimatedSeconds = 0.0f;
    UPROPERTY(BlueprintReadOnly) bool bFound = false;
};

USTRUCT(BlueprintType)
struct TRICITYMOBILITY_API FTricityMobilityIssue
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FName Code;
    UPROPERTY(BlueprintReadOnly) FString Subject;
    UPROPERTY(BlueprintReadOnly) FString Message;
    UPROPERTY(BlueprintReadOnly) bool bError = true;
};
