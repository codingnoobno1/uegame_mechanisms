#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityMobilityTypes.h"
#include "TricityMobilitySubsystem.generated.h"

class UTricityRoadGraphAsset;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTricityMobilityGraphChanged, FName, GraphId);

UCLASS()
class TRICITYMOBILITY_API UTricityMobilitySubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintAssignable) FTricityMobilityGraphChanged OnGraphRegistered;

    UFUNCTION(BlueprintCallable, Category="Tricity|Mobility") bool RegisterGraph(UTricityRoadGraphAsset* Graph, bool bReplaceExisting = false);
    UFUNCTION(BlueprintCallable, Category="Tricity|Mobility") bool UnregisterGraph(FName GraphId);
    UFUNCTION(BlueprintPure, Category="Tricity|Mobility") bool FindLane(FName LaneId, FTricityLaneRecord& OutLane) const;
    UFUNCTION(BlueprintPure, Category="Tricity|Mobility") bool FindNearestLane(const FVector& WorldLocationCm, ETricityLaneUse RequiredUse, float MaxDistanceM, FTricityLaneRecord& OutLane, float& OutDistanceM) const;
    UFUNCTION(BlueprintCallable, Category="Tricity|Mobility") FTricityRoute FindRoute(FName StartLaneId, FName GoalLaneId, ETricityLaneUse RequiredUse, int32 MaxVisitedLanes = 10000) const;

private:
    UPROPERTY(Transient) TMap<FName, TObjectPtr<UTricityRoadGraphAsset>> Graphs;
    TMap<FName, FTricityLaneRecord> LaneIndex;
    void RebuildIndex();
};
