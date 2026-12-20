#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricityTrafficSpawner.generated.h"

class UTricityTrafficVehicleProfile;
class UTricityTrafficAgentComponent;

USTRUCT(BlueprintType)
struct TRICITYTRAFFICSIMULATION_API FTricityTrafficSpawnPoint
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FTransform Transform;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName EntryLaneId;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName DestinationLaneId;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float MinimumClearanceM = 12.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bEnabled = true;
};

UCLASS(BlueprintType)
class TRICITYTRAFFICSIMULATION_API ATricityTrafficSpawner : public AActor
{
    GENERATED_BODY()

public:
    ATricityTrafficSpawner();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") TArray<TObjectPtr<UTricityTrafficVehicleProfile>> Profiles;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") TArray<FTricityTrafficSpawnPoint> SpawnPoints;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic", meta=(ClampMin="0.1")) float SpawnIntervalSeconds = 2.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic", meta=(ClampMin="0")) int32 LocalVehicleLimit = 40;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") bool bAutoStart = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") bool bRecycleCompletedRoutes = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic|Rules") bool bFollowLeader = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic|Rules") bool bRespectSignals = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic|Rules", meta=(ClampMin="0.1", ClampMax="1.5")) float RuntimeSpeedLimitMultiplier = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic|Rules", meta=(ClampMin="0.25", ClampMax="3.0")) float RuntimeHeadwayMultiplier = 1.0f;

    UFUNCTION(BlueprintCallable, Category="Traffic") void StartSpawning();
    UFUNCTION(BlueprintCallable, Category="Traffic") void StopSpawning();
    UFUNCTION(BlueprintCallable, Category="Traffic|Runtime") void ConfigureRuntimeSpawning(bool bEnabled, float NewSpawnIntervalSeconds, int32 NewLocalVehicleLimit);
    UFUNCTION(BlueprintCallable, Category="Traffic|Runtime") void ConfigureRuntimeBehavior(bool bInFollowLeader, bool bInRespectSignals, float SpeedLimitMultiplier, float HeadwayMultiplier);
    UFUNCTION(BlueprintCallable, Category="Traffic") AActor* TrySpawnOne();
    UFUNCTION(BlueprintCallable, Category="Traffic") void ReturnVehicleToPool(AActor* Vehicle);
    UFUNCTION(BlueprintPure, Category="Traffic") int32 GetActiveVehicleCount() const { return ActiveVehicles.Num(); }
    UFUNCTION(BlueprintPure, Category="Traffic|Runtime") bool IsRuntimeSpawningEnabled() const { return bRuntimeSpawningEnabled; }

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    UPROPERTY(Transient) TArray<TObjectPtr<AActor>> ActiveVehicles;
    TMap<UClass*, TArray<TObjectPtr<AActor>>> Pool;
    FTimerHandle SpawnTimer;
    bool bRuntimeSpawningEnabled = false;

    void HandleSpawnTimer();
    UTricityTrafficVehicleProfile* SelectProfile() const;
    bool IsSpawnPointClear(const FTricityTrafficSpawnPoint& Point) const;
    AActor* AcquireVehicle(UTricityTrafficVehicleProfile* Profile, const FTransform& Transform);
};
