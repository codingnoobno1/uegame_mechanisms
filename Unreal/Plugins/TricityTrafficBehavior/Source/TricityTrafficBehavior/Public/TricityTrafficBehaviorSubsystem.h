#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityTrafficBehaviorTypes.h"
#include "TricityTrafficBehaviorSubsystem.generated.h"

class UTricityTrafficVehicleProfile;
class UTricityTrafficAgentComponent;
class UTricityTrafficBehaviorComponent;
class ATricityTrafficBehaviorDirector;
class ATricityJunctionTrafficController;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTricityTrafficEphemeralEvent, int32, EphemeralId, AActor*, Vehicle);

UCLASS()
class TRICITYTRAFFICBEHAVIOR_API UTricityTrafficBehaviorSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") FTricityTrafficBehaviorZoneSettings ZoneSettings;
    UPROPERTY(BlueprintAssignable, Category="Traffic") FTricityTrafficEphemeralEvent OnEphemeralSpawned;
    UPROPERTY(BlueprintAssignable, Category="Traffic") FTricityTrafficEphemeralEvent OnEphemeralDespawned;

    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickable() const override;

protected:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
    {
        return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
    }

public:
    UFUNCTION(BlueprintCallable, Category="Traffic") void SetBehaviorEnabled(bool bEnabled);
    UFUNCTION(BlueprintPure, Category="Traffic") bool IsBehaviorEnabled() const { return bBehaviorEnabled; }
    UFUNCTION(BlueprintCallable, Category="Traffic") void ConfigureBehaviorZones(const FTricityTrafficBehaviorZoneSettings& NewSettings);
    UFUNCTION(BlueprintCallable, Category="Traffic") void SetVehicleProfiles(const TArray<UTricityTrafficVehicleProfile*>& Profiles);
    UFUNCTION(BlueprintCallable, Category="Traffic") void SetDefaultDestinationLaneId(FName LaneId);
    UFUNCTION(BlueprintCallable, Category="Traffic") void SetSimulationFocusActor(AActor* FocusActor);
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Traffic") int32 GetActiveEphemeralCount() const;
    UFUNCTION(BlueprintCallable, Category="Traffic") bool PinVehicle(AActor* Vehicle);
    UFUNCTION(BlueprintCallable, Category="Traffic") bool UnpinVehicle(AActor* Vehicle);
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Traffic") TArray<FTricityTrafficEphemeralVehicleRecord> GetTrackedVehicles() const;
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Traffic") bool IsEphemeralActor(AActor* Vehicle) const;

    void RegisterViewComponent(UTricityTrafficBehaviorComponent* Component);
    void RegisterDirector(ATricityTrafficBehaviorDirector* Director);
    void UnregisterDirector(ATricityTrafficBehaviorDirector* Director);

private:
    struct FInternalRecord
    {
        int32 EphemeralId = INDEX_NONE;
        TWeakObjectPtr<AActor> Vehicle;
        TWeakObjectPtr<UTricityTrafficAgentComponent> Agent;
        float SpawnWorldTime = 0.0f;
        float LastSeenWorldTime = 0.0f;
        bool bPinned = false;
    };

    UPROPERTY(Transient) TArray<TObjectPtr<UTricityTrafficVehicleProfile>> VehicleProfiles;
    UPROPERTY(Transient) TWeakObjectPtr<AActor> SimulationFocus;
    UPROPERTY(Transient) TWeakObjectPtr<UTricityTrafficBehaviorComponent> ViewComponent;
    UPROPERTY(Transient) TWeakObjectPtr<ATricityTrafficBehaviorDirector> ActiveDirector;

    TArray<FInternalRecord> Records;
    TMap<TObjectPtr<AActor>, int32> VehicleToEphemeralId;
    TMap<FName, TWeakObjectPtr<ATricityJunctionTrafficController>> LaneSignalControllers;
    TMap<UClass*, TArray<TObjectPtr<AActor>>> VehiclePool;

    FName DefaultDestinationLaneId;
    int32 NextEphemeralId = 1;
    float SpawnAccumulator = 0.0f;
    bool bBehaviorEnabled = true;
    bool bSignalIndexBuilt = false;

    float GetWorldTimeSeconds() const;
    AActor* ResolveFocusActor() const;
    void RebuildSignalIndex();
    void UpdateRetentionAndView(float WorldTime);
    void ProcessDespawns(float WorldTime);
    void TryMaintainPopulation(float DeltaTime);
    bool TrySpawnEphemeralVehicle();
    UTricityTrafficVehicleProfile* SelectProfile() const;
    bool IsLaneSpawnClear(FName LaneId, float DistanceAlongLaneM, float ClearanceM) const;
    AActor* AcquirePooledVehicle(UTricityTrafficVehicleProfile* Profile, const FTransform& Transform);
    void ReleasePooledVehicle(AActor* Vehicle);
    void BindSignalController(UTricityTrafficAgentComponent* Agent, FName IncomingLaneId);
    void ApplyBehaviorToAgent(UTricityTrafficAgentComponent* Agent) const;
    int32 FindRecordIndexByVehicle(AActor* Vehicle) const;
};