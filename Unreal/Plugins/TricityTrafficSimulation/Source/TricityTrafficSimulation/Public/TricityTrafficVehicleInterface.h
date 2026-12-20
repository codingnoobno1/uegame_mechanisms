#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TricityTrafficTypes.h"
#include "TricityTrafficVehicleInterface.generated.h"

UINTERFACE(BlueprintType)
class TRICITYTRAFFICSIMULATION_API UTricityTrafficVehicleInterface : public UInterface
{
    GENERATED_BODY()
};

class TRICITYTRAFFICSIMULATION_API ITricityTrafficVehicleInterface
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Traffic Vehicle") void ApplyTrafficControl(const FTricityTrafficControlCommand& Command);
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Traffic Vehicle") float GetTrafficSpeedKmh() const;
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Traffic Vehicle") void SetTrafficDetailTier(ETricityTrafficDetailTier Tier);
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Traffic Vehicle") void PrepareForTrafficPool(bool bEnteringPool);
};
