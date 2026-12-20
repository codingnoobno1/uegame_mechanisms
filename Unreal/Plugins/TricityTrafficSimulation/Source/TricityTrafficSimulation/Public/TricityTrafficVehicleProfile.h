#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TricityTrafficTypes.h"
#include "TricityTrafficVehicleProfile.generated.h"

class UTricityVehicleDefinition;

UCLASS(BlueprintType)
class TRICITYTRAFFICSIMULATION_API UTricityTrafficVehicleProfile : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Identity") FName ProfileId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Vehicle") ETricityTrafficVehicleClass VehicleClass = ETricityTrafficVehicleClass::Hatchback;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Vehicle") TSoftObjectPtr<UTricityVehicleDefinition> VehicleDefinition;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Vehicle") TSoftClassPtr<AActor> ActorClass;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dimensions", meta=(ClampMin="0.5")) float LengthM = 4.2f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dimensions", meta=(ClampMin="0.5")) float WidthM = 1.8f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dynamics", meta=(ClampMin="0.1")) float MaximumAccelerationMps2 = 2.6f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dynamics", meta=(ClampMin="0.1")) float ComfortableBrakingMps2 = 3.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dynamics", meta=(ClampMin="0.1")) float EmergencyBrakingMps2 = 7.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior", meta=(ClampMin="0.1")) float MinimumGapM = 2.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior", meta=(ClampMin="0.1")) float DesiredTimeHeadwaySeconds = 1.4f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior", meta=(ClampMin="0.5", ClampMax="1.5")) float SpeedLimitMultiplier = 0.95f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior", meta=(ClampMin="0", ClampMax="1")) float Courtesy01 = 0.65f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior", meta=(ClampMin="0", ClampMax="1")) float LaneChangeAggression01 = 0.35f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior") FGameplayTagContainer AllowedLaneTags;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Spawning", meta=(ClampMin="0")) float SpawnWeight = 1.0f;

    virtual FPrimaryAssetId GetPrimaryAssetId() const override;
    UFUNCTION(BlueprintCallable, BlueprintPure) TArray<FString> ValidateProfile() const;
};
