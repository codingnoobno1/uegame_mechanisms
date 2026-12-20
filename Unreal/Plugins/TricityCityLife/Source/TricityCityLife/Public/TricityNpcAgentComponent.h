#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TricityCityLifeTypes.h"
#include "TricityNpcAgentComponent.generated.h"

class UTricityNpcProfile;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTricityNpcActionChanged, ETricityNpcAction, PreviousAction, ETricityNpcAction, NewAction);

UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYCITYLIFE_API UTricityNpcAgentComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UTricityNpcAgentComponent();

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="City Life") TObjectPtr<UTricityNpcProfile> Profile;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="City Life") bool bAutoRegister = true;
    UPROPERTY(BlueprintReadOnly, Category="City Life") FTricityNpcIdentity Identity;
    UPROPERTY(BlueprintReadOnly, Category="City Life") ETricityNpcLifeState LifeState = ETricityNpcLifeState::Inactive;
    UPROPERTY(BlueprintReadOnly, Category="City Life") ETricityNpcAction CurrentAction = ETricityNpcAction::Idle;
    UPROPERTY(BlueprintReadOnly, Category="City Life") TArray<FTricityNpcNeedValue> Needs;
    UPROPERTY(BlueprintReadOnly, Category="City Life") FGameplayTagContainer RuntimeTags;
    UPROPERTY(BlueprintAssignable, Category="City Life") FTricityNpcActionChanged OnActionChanged;

    UFUNCTION(BlueprintCallable, Category="City Life") bool InitializeFromProfile(UTricityNpcProfile* NewProfile, int32 Seed);
    UFUNCTION(BlueprintCallable, Category="City Life") void ActivateNpc();
    UFUNCTION(BlueprintCallable, Category="City Life") void DeactivateNpc();
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="City Life") float GetNeed(ETricityNpcNeed Need) const;
    UFUNCTION(BlueprintCallable, Category="City Life") void ModifyNeed(ETricityNpcNeed Need, float Delta);
    UFUNCTION(BlueprintCallable, Category="City Life") void SetAction(ETricityNpcAction NewAction);
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="City Life") bool CanPerformAction(ETricityNpcAction Action) const;

    void SimulateLifeStep(float GameHoursDelta, float CurrentHour);

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    TMap<ETricityNpcAction, float> CooldownUntilHour;
    ETricityNpcAction SelectScheduledAction(float CurrentHour) const;
    ETricityNpcAction SelectUtilityAction(float CurrentHour) const;
    void GenerateIdentity(int32 Seed);
};
