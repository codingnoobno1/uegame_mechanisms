#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityTrafficTypes.h"
#include "TricityTrafficSimulationSubsystem.generated.h"

class UTricityTrafficAgentComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTricityTrafficAgentEvent, int32, AgentId, AActor*, Actor);

UCLASS(BlueprintType)
class TRICITYTRAFFICSIMULATION_API UTricityTrafficSimulationSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") FTricityTrafficDensitySettings DensitySettings;
    UPROPERTY(BlueprintAssignable, Category="Traffic") FTricityTrafficAgentEvent OnAgentRegistered;
    UPROPERTY(BlueprintAssignable, Category="Traffic") FTricityTrafficAgentEvent OnAgentUnregistered;

    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickable() const override;

    UFUNCTION(BlueprintCallable, Category="Traffic") int32 RegisterAgent(UTricityTrafficAgentComponent* Agent);
    UFUNCTION(BlueprintCallable, Category="Traffic") void UnregisterAgent(UTricityTrafficAgentComponent* Agent);
    UFUNCTION(BlueprintCallable, Category="Traffic") void SetSimulationFocus(AActor* FocusActor);
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Traffic") int32 GetActiveAgentCount() const;
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Traffic") TArray<FTricityTrafficAgentSnapshot> GetLaneAgents(FName LaneId) const;
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Traffic") bool GetLaneMetrics(FName LaneId, FTricityLaneTrafficMetrics& OutMetrics) const;
    UFUNCTION(BlueprintCallable, Category="Traffic") void SetTrafficEnabled(bool bEnabled);
    UFUNCTION(BlueprintPure, Category="Traffic") bool IsTrafficEnabled() const { return bTrafficEnabled; }
    UFUNCTION(BlueprintCallable, Category="Traffic") void ConfigureDensitySettings(const FTricityTrafficDensitySettings& NewSettings);
    UFUNCTION(BlueprintPure, Category="Traffic") FTricityTrafficDensitySettings GetDensitySettings() const { return DensitySettings; }
    UFUNCTION(BlueprintCallable, Category="Traffic") void RebuildOccupancyNow();

protected:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
    {
        return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
    }

private:
    UPROPERTY(Transient) TArray<TObjectPtr<UTricityTrafficAgentComponent>> Agents;
    UPROPERTY(Transient) TWeakObjectPtr<AActor> SimulationFocus;
    TMap<FName, TArray<FTricityTrafficAgentSnapshot>> LaneOccupancy;
    TMap<FName, FTricityLaneTrafficMetrics> LaneMetrics;
    int32 NextAgentId = 1;
    int32 StepCursor = 0;
    float AccumulatedSeconds = 0.0f;
    bool bTrafficEnabled = true;

    void RunFixedStep(float StepSeconds);
    void CompactAgents();
    void UpdateDetailTiers();
    void BuildMetrics();
};
