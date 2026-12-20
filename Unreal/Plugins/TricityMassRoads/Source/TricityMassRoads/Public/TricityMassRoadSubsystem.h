#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "TricityMassRoadSubsystem.generated.h"

class AZoneGraphData;

/** Builds one ZoneGraph from the loaded Tricity vehicle roads so Mass Traffic has lanes. */
UCLASS()
class TRICITYMASSROADS_API UTricityMassRoadSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Rebuild ZoneGraph lanes when highway corridor packages register or unregister dynamically. */
	void RequestRebuildLanes();
	int32 GetLaneCount() const { return LaneCount; }

private:
	void BuildLanes();
	void DestroyRoadGraph();

	UPROPERTY()
	TObjectPtr<AZoneGraphData> RoadGraph;

	FDelegateHandle NavGraphChangedHandle;
	FTimerHandle RetryTimer;
	int32 LaneCount = 0;
	int32 BuildAttempts = 0;
};
