#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricitySignalTypes.h"
#include "TricityJunctionTrafficController.generated.h"

class UTricitySignalPlan;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTricitySignalStateChanged, const FTricitySignalRuntimeState&, State);

UCLASS(BlueprintType)
class TRICITYSIGNALS_API ATricityJunctionTrafficController : public AActor
{
    GENERATED_BODY()

public:
    ATricityJunctionTrafficController();

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Signals") TObjectPtr<UTricitySignalPlan> SignalPlan;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Signals") bool bStartAutomatically = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Signals") bool bUseDemandExtensions = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Signals") bool bFailSafeAllRed = true;
    UPROPERTY(BlueprintAssignable, Category="Signals") FTricitySignalStateChanged OnSignalStateChanged;

    UFUNCTION(BlueprintCallable, Category="Signals", BlueprintAuthorityOnly) bool StartController();
    UFUNCTION(BlueprintCallable, Category="Signals", BlueprintAuthorityOnly) void StopController();
    UFUNCTION(BlueprintCallable, Category="Signals", BlueprintAuthorityOnly) void RequestDemand(FName GroupId, ETricitySignalDemand Demand);
    UFUNCTION(BlueprintCallable, Category="Signals", BlueprintAuthorityOnly) void SetEmergencyAllRed(bool bEnabled);
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Signals") ETricitySignalAspect GetGroupAspect(FName GroupId) const;
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Signals") bool IsLaneProceedAllowed(FName IncomingLaneId) const;
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Signals") float GetPhaseElapsedSeconds() const;
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Signals") const FTricitySignalRuntimeState& GetRuntimeState() const { return RuntimeState; }

protected:
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    UPROPERTY(ReplicatedUsing=OnRep_RuntimeState) FTricitySignalRuntimeState RuntimeState;
    UPROPERTY(ReplicatedUsing=OnRep_EmergencyAllRed) bool bEmergencyAllRed = false;
    UPROPERTY() TMap<FName, ETricitySignalDemand> PendingDemand;
    FTimerHandle PhaseTimer;
    int32 PendingPhaseIndex = INDEX_NONE;

    UFUNCTION() void OnRep_RuntimeState();
    UFUNCTION() void OnRep_EmergencyAllRed();
    void EnterPhase(int32 PhaseIndex);
    void EvaluatePhaseEnd();
    void BeginClearance(int32 NextPhaseIndex);
    void EnterAllRed();
    void FinishClearance();
    void BroadcastState();
    bool CurrentPhaseHasDemand() const;
};
