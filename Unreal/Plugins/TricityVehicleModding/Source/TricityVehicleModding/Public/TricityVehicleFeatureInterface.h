#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TricityVehicleFeatureInterface.generated.h"

class UTricityVehicleDefinition;

UINTERFACE(BlueprintType)
class TRICITYVEHICLEMODDING_API UTricityVehicleFeatureInterface : public UInterface
{
    GENERATED_BODY()
};

class TRICITYVEHICLEMODDING_API ITricityVehicleFeatureInterface
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Tricity|Vehicle|Feature")
    void ConfigureVehicleFeature(UTricityVehicleDefinition* Definition);
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Tricity|Vehicle|Feature")
    void SetVehicleFeatureEnabled(bool bEnabled);
};
