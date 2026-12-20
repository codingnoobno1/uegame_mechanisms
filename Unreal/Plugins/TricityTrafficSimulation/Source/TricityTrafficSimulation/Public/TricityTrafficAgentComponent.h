#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TricityTrafficTypes.h"
#include "TricityTrafficAgentComponent.generated.h"

class UTricityTrafficVehicleProfile;
class ATricityJunctionTrafficController;

UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYTRAFFICSIMULATION_API UTricityTrafficAgentComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UTricityTrafficAgentComponent();

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Traffic") TObjectPtr<UTricityTrafficVehicleProfile> Profile;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") bool bAutoRegister = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") bool bAllowLaneChanges = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") bool bAllowParking = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic|Rules") bool bFollowLeader = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic|Rules") bool bRespectSignals = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic|Rules", meta=(ClampMin="0.1", ClampMax="1.5")) float RuntimeSpeedLimitMultiplier = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic|Rules", meta=(ClampMin="0.25", ClampMax="3.0")) float RuntimeHeadwayMultiplier = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") TObjectPtr<ATricityJunctionTrafficController> SignalController;
    UPROPERTY(BlueprintReadOnly, Category="Traffic") ETricityTrafficAgentState State = ETricityTrafficAgentState::Disabled;
    UPROPERTY(BlueprintReadOnly, Category="Traffic") ETricityTrafficDetailTier DetailTier = ETricityTrafficDetailTier::Full;
    UPROPERTY(BlueprintReadOnly, Category="Traffic") FTricityTrafficRouteProgress RouteProgress;
    UPROPERTY(BlueprintReadOnly, Category="Traffic") FTricityTrafficControlCommand LastCommand;

    UFUNCTION(BlueprintCallable, Category="Traffic") bool SetRoute(const TArray<FName>& LaneIds, float InitialDistanceAlongLaneM = 0.0f);
    UFUNCTION(BlueprintCallable, Category="Traffic") void ClearRoute();
    UFUNCTION(BlueprintCallable, Category="Traffic") void ActivateAgent();
    UFUNCTION(BlueprintCallable, Category="Traffic") void DeactivateAgent();
    UFUNCTION(BlueprintCallable, Category="Traffic|Rules") void ConfigureBehavior(bool bInFollowLeader, bool bInRespectSignals, float SpeedLimitMultiplier, float HeadwayMultiplier);
    UFUNCTION(BlueprintCallable, Category="Traffic") void SetTrafficPaused(bool bPaused);
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Traffic") FName GetCurrentLaneId() const;
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Traffic") int32 GetTrafficAgentId() const { return AgentId; }
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Traffic") float GetObservedSpeedKmh() const;

    void SimulateTrafficStep(float DeltaSeconds, const FTricityTrafficAgentSnapshot* Leader, float DistanceToLeaderM);
    void SetTrafficAgentId(int32 NewId) { AgentId = NewId; }
    void SetDetailTier(ETricityTrafficDetailTier NewTier);
    void AdvanceRoute(float DistanceM);

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    int32 AgentId = INDEX_NONE;
    float EstimatedSpeedKmh = 0.0f;
    float StoppedSeconds = 0.0f;
    bool bRuntimePaused = false;

    void ApplyCommand(const FTricityTrafficControlCommand& Command);
    float ComputeDesiredAcceleration(const FTricityTrafficAgentSnapshot* Leader, float GapM, float SpeedLimitKmh) const;
};
