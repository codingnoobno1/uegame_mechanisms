#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityFarFieldSubsystem.generated.h"

class UInstancedStaticMeshComponent;
class UTricityFarFieldData;
struct FStreamableHandle;

/** Transient owner of the far-field components. Not placed in maps and not spatially loaded. */
UCLASS(NotPlaceable, Transient)
class TRICITYFARFIELD_API ATricityFarFieldActor : public AActor
{
	GENERATED_BODY()

public:
	ATricityFarFieldActor();
};

enum class ETricityFarFieldState : uint8
{
	/** Real building not active: proxy shown. */
	Far,
	/** Real building active, waiting ConfirmSeconds before hiding the proxy. */
	Confirming,
	/** Real building active: proxy hidden. */
	Detail,
};

/**
 * Draws baked far stand-ins (UTricityFarFieldData) for every building of the current map, and hides each one
 * while the World Partition cells holding the real building are Activated. No per-building settings: the cut
 * distance comes from each group's bounds and one screen-size rule.
 * Design: design/GMADA_RegionalRuntime/47_FAR_FIELD_AND_AUTO_REPRESENTATION.md
 */
UCLASS()
class TRICITYFARFIELD_API UTricityFarFieldSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bReady; }
	virtual bool IsTickableInEditor() const override { return false; }

	bool IsReady() const { return bReady; }
	FName GetStatus() const { return Status; }

	/** True when a far proxy is currently drawn over part of Box. For loading policies that want to trim a grid safely. */
	bool IsCovered(const FBox& Box) const;

	void DumpStats(FOutputDevice& Ar) const;

	/** Re-applies cut distances and visibility after a console variable changed. */
	void RefreshAll();

private:
	struct FGroupRuntime
	{
		int32 DataIndex = INDEX_NONE;
		ETricityFarFieldState State = ETricityFarFieldState::Far;
		double ConfirmStartSeconds = 0.0;
		bool bHasCells = true;
		bool bVisible = true;
		float CutDistanceCm = 0.f;
		TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Components;
	};

	void HandleDataLoaded();
	void HandleMeshesLoaded();
	void BuildComponents();
	bool IsDetailActive(const FGroupRuntime& Group, bool& bOutHasCells) const;
	void ApplyVisibility(FGroupRuntime& Group, bool bForce);
	float ComputeCutDistanceCm(const FBox& Bounds) const;
	void Shutdown();

	UPROPERTY(Transient)
	TObjectPtr<UTricityFarFieldData> Data;

	UPROPERTY(Transient)
	TObjectPtr<ATricityFarFieldActor> Host;

	TArray<FGroupRuntime> Groups;
	TSharedPtr<FStreamableHandle> DataHandle;
	TSharedPtr<FStreamableHandle> MeshHandle;
	int32 Cursor = 0;
	int32 DroppedMeshSets = 0;
	int32 DrawnInstances = 0;
	int32 DrawnBoxes = 0;
	int32 DistinctMeshes = 0;
	bool bReady = false;
	FName Status = TEXT("TFF-IDLE");
};
