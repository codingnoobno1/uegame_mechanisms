#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TricityCityLifeTypes.h"
#include "TricityNpcProfile.generated.h"

UCLASS(BlueprintType)
class TRICITYCITYLIFE_API UTricityNpcProfile : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Identity") FName ProfileId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Identity") ETricityNpcArchetype Archetype = ETricityNpcArchetype::OfficeWorker;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Identity") TArray<ETricityAgeBand> AllowedAgeBands;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Identity") FGameplayTagContainer TraitTags;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Population", meta=(ClampMin="0")) float PopulationWeight = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Population") FTricityDemographicWeights Demographics;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior") TArray<FTricityNpcScheduleEntry> WeeklySchedule;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Behavior") TArray<FTricityNpcUtilityBehavior> Behaviors;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Needs") TArray<FTricityNpcNeedValue> InitialNeeds;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue") TArray<FName> DialogueSets;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue") TArray<FName> VoiceSets;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual") TArray<TSoftClassPtr<AActor>> CharacterClasses;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Safety") bool bAllowsIllegalBehavior = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Safety") bool bAllowsAdultBehavior = false;

    virtual FPrimaryAssetId GetPrimaryAssetId() const override;
    UFUNCTION(BlueprintCallable, BlueprintPure) TArray<FString> ValidateProfile() const;
    UFUNCTION(BlueprintCallable, BlueprintPure) bool IsMinorProfile() const;
};
