#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TricitySignalTypes.h"
#include "TricitySignalPlan.generated.h"

UCLASS(BlueprintType)
class TRICITYSIGNALS_API UTricitySignalPlan : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Identity") FName PlanId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Identity") FName JunctionId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Plan") TArray<FTricitySignalPhase> Phases;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Safety", meta=(ClampMin="0.0")) float AmberSeconds = 3.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Safety", meta=(ClampMin="0.0")) float AllRedSeconds = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Plan") bool bLoop = true;

    virtual FPrimaryAssetId GetPrimaryAssetId() const override;

    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Signals") TArray<FTricitySignalPlanIssue> ValidatePlan() const;
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Signals") bool FindGroupAspect(int32 PhaseIndex, FName GroupId, ETricitySignalAspect& OutAspect) const;
};
