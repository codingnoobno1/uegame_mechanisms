#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityVehicleRegistrySubsystem.generated.h"

class UTricityVehicleDefinition;
class AActor;
class APawn;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTricityVehicleRegistryChanged, FName, VehicleId);

UCLASS()
class TRICITYVEHICLEMODDING_API UTricityVehicleRegistrySubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    UPROPERTY(BlueprintAssignable, Category="Tricity|Vehicle|Modding") FTricityVehicleRegistryChanged OnVehicleRegistered;
    UPROPERTY(BlueprintAssignable, Category="Tricity|Vehicle|Modding") FTricityVehicleRegistryChanged OnVehicleUnregistered;

    UFUNCTION(BlueprintCallable, Category="Tricity|Vehicle|Modding") bool RegisterVehicle(UTricityVehicleDefinition* Definition, bool bReplaceExisting = false);
    UFUNCTION(BlueprintCallable, Category="Tricity|Vehicle|Modding") bool UnregisterVehicle(FName VehicleId);
    UFUNCTION(BlueprintPure, Category="Tricity|Vehicle|Modding") UTricityVehicleDefinition* FindVehicle(FName VehicleId) const;
    UFUNCTION(BlueprintPure, Category="Tricity|Vehicle|Modding") TArray<FName> GetRegisteredVehicleIds() const;
    UFUNCTION(BlueprintCallable, Category="Tricity|Vehicle|Modding") void DiscoverPrimaryAssets();
    UFUNCTION(BlueprintCallable, Category="Tricity|Vehicle|Modding", meta=(WorldContext="WorldContextObject"))
    APawn* SpawnVehicle(const UObject* WorldContextObject, FName VehicleId, const FTransform& Transform, AActor* Owner);

private:
    UPROPERTY(Transient) TMap<FName, TObjectPtr<UTricityVehicleDefinition>> Definitions;
};
