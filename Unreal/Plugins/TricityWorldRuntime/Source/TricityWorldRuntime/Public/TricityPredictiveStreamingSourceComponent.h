#pragma once

#include "CoreMinimal.h"
#include "Components/WorldPartitionStreamingSourceComponent.h"
#include "TricityPredictiveStreamingSourceComponent.generated.h"

/**
 * Forward-looking World Partition source for a player-controlled pawn.
 * Configure TargetGrids explicitly; an empty list disables this supplemental source
 * so it cannot accidentally prefetch every grid in a large world.
 */
UCLASS(ClassGroup = (Tricity), meta = (BlueprintSpawnableComponent))
class TRICITYWORLDRUNTIME_API UTricityPredictiveStreamingSourceComponent : public UWorldPartitionStreamingSourceComponent
{
	GENERATED_BODY()

public:
	UTricityPredictiveStreamingSourceComponent();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Lead distance is velocity-derived and clamped to MaxLeadDistanceM. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Streaming", meta = (ClampMin = "0.0", ClampMax = "12.0"))
	float LookAheadSeconds = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Streaming", meta = (ClampMin = "0.0", ClampMax = "1000.0"))
	float MaxLeadDistanceM = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Streaming", meta = (ClampMin = "1.0", ClampMax = "1000.0"))
	float LookAheadRadiusM = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Streaming", meta = (ClampMin = "30.0", ClampMax = "360.0"))
	float ForwardSectorAngleDegrees = 120.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Streaming", meta = (ClampMin = "0.0", ClampMax = "20.0"))
	float MinimumSpeedMps = 1.5f;

private:
	void DisableSupplementalSource();

	bool bHadActiveDemand = false;
	FVector PreviousFlatForward = FVector::ZeroVector;
};
