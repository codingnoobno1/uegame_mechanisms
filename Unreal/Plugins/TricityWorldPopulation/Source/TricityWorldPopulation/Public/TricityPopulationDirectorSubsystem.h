#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityPopulationDensity.h"
#include "TricityPopulationDirectorSubsystem.generated.h"
class ATricityAmbientNpc; class ATricityAmbientCar; class UTricityWorldPopulationSettings;

/** Where the player is, which decides who may speak. */
enum class ETricityCrowdZone : uint8 { Road, Campus, SukhnaLake };

UCLASS()
class TRICITYWORLDPOPULATION_API UTricityPopulationDirectorSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    UFUNCTION(BlueprintCallable) void RebuildPopulation();
    /** Updates only ambient cars, preserving pedestrians and casualty state. */
    UFUNCTION(BlueprintCallable) void RebuildTrafficPopulation();
    UFUNCTION(BlueprintPure) int32 GetAmbientCarCount() const;
    /** A pedestrian was killed: they are not replaced until the population is rebuilt. */
    void NotifyCasualty(ATricityAmbientNpc* Npc);
    /**
     * Scales the crowd and traffic budgets by place. The highest-priority provider with a valid sample wins.
     * Budgets rise at most 50% over the density setting, never above an explicit traffic limit.
     */
    void RegisterDensityProvider(FName ProviderId, int32 Priority, FTricityPopulationDensityQuery Query);
    void UnregisterDensityProvider(FName ProviderId);
    /** The sample used for the current budgets, taken at the player. */
    const FTricityPopulationDensitySample& GetCurrentDensity() const { return CurrentDensity; }
protected:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
    {
        return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
    }
private:
    UPROPERTY() TArray<TObjectPtr<AActor>> SpawnedActors; FTimerHandle StartupTimer;
    UPROPERTY() TArray<TObjectPtr<ATricityAmbientNpc>> Npcs; FTimerHandle CrowdTimer; FTimerHandle VoiceTimer;
    FTimerHandle TrafficTimer;
    int32 TrafficSeed = 0;
    int32 LastTrafficCount = -1;
    int32 NextNpcSeed = 0; int32 NavSpawns = 0; int32 GroundSpawns = 0; int32 Casualties = 0; bool bLoggedCrowd = false;
    float NextCampusLineTime = 0.f; float NextVendorCallTime = 0.f; int32 CampusLine = 0; int32 VendorLine = 0;
    int32 StartupAttempts = 0;
    void TryBuildPopulation();
    /** bKeepPlayerCars leaves cars the player has sat in, so a rebuild does not strip the body off the car being driven. */
    void ClearPopulation(bool bKeepPlayerCars);
    /** Place people on sidewalks of nearby roads. People who fall far behind are removed, not moved back to the player. */
    void MaintainCrowd();
    void MaintainTraffic();
    void DirectVoices();
    ETricityCrowdZone ZoneAt(const FVector& Location) const;
    APawn* PlayerPawn() const;

    struct FDensityProvider { FName Id; int32 Priority = 0; FTricityPopulationDensityQuery Query; };
    TArray<FDensityProvider> DensityProviders;
    FTricityPopulationDensitySample CurrentDensity;
    FTricityPopulationDensitySample QueryDensity(const FVector& Location) const;
    void UpdateDensity(const FVector& Origin);
    int32 ScaledNpcBudget(const UTricityWorldPopulationSettings& Settings) const;
    int32 ScaledTrafficBudget(const UTricityWorldPopulationSettings& Settings) const;
};
