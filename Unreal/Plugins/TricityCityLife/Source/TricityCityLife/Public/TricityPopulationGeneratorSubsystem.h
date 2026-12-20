#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityPopulationTypes.h"
#include "TricityPopulationGeneratorSubsystem.generated.h"

USTRUCT()
struct FTricityWeightedName
{
    GENERATED_BODY()
    UPROPERTY() FName Name;
    UPROPERTY() float Weight = 1.0f;
};

USTRUCT()
struct FTricityWeightedList
{
    GENERATED_BODY()
    UPROPERTY() TArray<FTricityWeightedName> Options;
};

USTRUCT()
struct FTricityPopulationDataset
{
    GENERATED_BODY()
    UPROPERTY() FString Schema;
    UPROPERTY() FString DatasetId;
    UPROPERTY() FString SourceCitation;
    UPROPERTY() FString ReviewDate;
    UPROPERTY() TArray<FTricityWeightedName> RegionalBackgrounds;
    UPROPERTY() TArray<FTricityWeightedName> FaithPresentations;
    UPROPERTY() TMap<FString, FTricityWeightedList> LanguagesByRegion;
    UPROPERTY() TArray<FTricityWeightedName> VoiceTones;
    UPROPERTY() TArray<FTricityWeightedName> PersonalityTraits;
};

UCLASS(BlueprintType)
class TRICITYCITYLIFE_API UTricityPopulationGeneratorSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintReadOnly, Category="Population") ETricityPopulationDensity Density = ETricityPopulationDensity::Moderate;
    UPROPERTY(BlueprintReadOnly, Category="Population") FString LoadedDatasetId;

    UFUNCTION(BlueprintCallable, Category="Population") bool LoadDatasetFromProjectConfig(FString RelativeFilename = TEXT("TricityPopulationProfiles.json"));
    UFUNCTION(BlueprintCallable, Category="Population") void SetDensity(ETricityPopulationDensity NewDensity);
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Population") FTricityPopulationBudget GetBudget() const;
    UFUNCTION(BlueprintCallable, Category="Population") FTricityGeneratedPerson GeneratePerson(ETricityNpcArchetype Archetype, int32 Seed, FName InstitutionId = NAME_None, FName HomeDistrictId = NAME_None) const;
    UFUNCTION(BlueprintCallable, Category="Population") FTricityPopulationCohort GenerateCohort(FName CohortId, ETricityNpcArchetype Archetype, int32 IndividualCount, int64 StatisticalCount, int32 Seed, FName InstitutionId = NAME_None);
    UFUNCTION(BlueprintCallable, Category="Population") void GenerateUniversityPopulation(FName UniversityId, int32 StudentCount, int32 Seed, TArray<FTricityGeneratedPerson>& OutStudents);
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Population") bool ValidateIndependenceRules(TArray<FString>& OutIssues) const;

private:
    UPROPERTY() FTricityPopulationDataset Dataset;
    TArray<FTricityPopulationCohort> Cohorts;

    FName PickWeighted(const TArray<FTricityWeightedName>& Options, FRandomStream& Random, FName Fallback) const;
    template<typename TEnum> TEnum ParseEnum(FName Name, TEnum Fallback) const;
    TArray<ETricityLanguage> GenerateLanguages(ETricityRegionalBackground Region, FRandomStream& Random) const;
    void GenerateIndependentTraits(FTricityGeneratedPerson& Person, FRandomStream& Random) const;
};
