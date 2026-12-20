#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TricityMobilityTypes.h"
#include "TricityRoadGraphAsset.generated.h"

UCLASS(BlueprintType)
class TRICITYMOBILITY_API UTricityRoadGraphAsset : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName GraphId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 SchemaVersion = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString SourceHash;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FTricityLaneRecord> Lanes;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FTricityJunctionRecord> Junctions;

    virtual FPrimaryAssetId GetPrimaryAssetId() const override;
    UFUNCTION(BlueprintCallable, Category="Tricity|Mobility") TArray<FTricityMobilityIssue> ValidateGraph() const;
};
