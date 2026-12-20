#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TricitySignalTypes.generated.h"

UENUM(BlueprintType)
enum class ETricitySignalAspect : uint8
{
    Dark,
    Red,
    RedAmber,
    Amber,
    Green,
    FlashingAmber,
    Walk,
    FlashingDontWalk,
    DontWalk
};

UENUM(BlueprintType)
enum class ETricitySignalDemand : uint8
{
    None,
    Vehicle,
    Pedestrian,
    Emergency
};

USTRUCT(BlueprintType)
struct TRICITYSIGNALS_API FTricitySignalGroupState
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName GroupId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) ETricitySignalAspect Aspect = ETricitySignalAspect::Red;
};

USTRUCT(BlueprintType)
struct TRICITYSIGNALS_API FTricitySignalPhase
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName PhaseId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1.0")) float MinimumDurationSeconds = 8.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1.0")) float MaximumDurationSeconds = 30.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FTricitySignalGroupState> GroupStates;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> ServedIncomingLaneIds;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bMayExtendForDemand = true;
};

USTRUCT(BlueprintType)
struct TRICITYSIGNALS_API FTricitySignalPlanIssue
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) FName Code;
    UPROPERTY(BlueprintReadOnly) FString Message;
    UPROPERTY(BlueprintReadOnly) bool bError = true;
};

USTRUCT(BlueprintType)
struct TRICITYSIGNALS_API FTricitySignalRuntimeState
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) FName PhaseId;
    UPROPERTY(BlueprintReadOnly) int32 PhaseIndex = INDEX_NONE;
    UPROPERTY(BlueprintReadOnly) float PhaseStartedServerTime = 0.0f;
    UPROPERTY(BlueprintReadOnly) TArray<FTricitySignalGroupState> GroupStates;
};
