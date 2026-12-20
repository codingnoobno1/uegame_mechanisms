#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricityHighwayTypes.h"
#include "TricityHighwayCorridorManager.generated.h"

class UStaticMeshComponent;
class UHierarchicalInstancedStaticMeshComponent;
class UStaticMesh;

/**
 * Transient runtime manager actor spawned by UTricityHighwayCorridorSubsystem (one per registered corridor package).
 * Never saved into any World Partition map. Owns pre-warmed/growable pools of Collision StaticMeshComponents,
 * Visual StaticMeshComponents, and HISM components to prevent runtime NewObject/GC hitching at highway speed.
 */
UCLASS(NotPlaceable, Transient)
class TRICITYHIGHWAYS_API ATricityHighwayCorridorManager : public AActor
{
	GENERATED_BODY()

public:
	ATricityHighwayCorridorManager();

	void InitializePools(FName InCorridorId, int32 CollisionPrewarm, int32 VisualPrewarm, int32 HismPrewarm);

	/** Acquire a pooled invisible BlockAll collision component positioned at WorldOriginCm with Mesh assigned. */
	UStaticMeshComponent* AcquireCollisionComponent(UStaticMesh* Mesh, const FVector& WorldOriginCm, FName ChunkTag);
	void ReleaseCollisionComponent(UStaticMeshComponent* Comp);

	/** Acquire a pooled NoCollision visual component positioned at WorldOriginCm with Mesh assigned. */
	UStaticMeshComponent* AcquireVisualComponent(UStaticMesh* Mesh, const FVector& WorldOriginCm, FName ChunkTag);
	void ReleaseVisualComponent(UStaticMeshComponent* Comp);

	/** Acquire a pooled HISM component configured for a roadside infrastructure batch. */
	UHierarchicalInstancedStaticMeshComponent* AcquireHismComponent(const FTricityHismPropBatch& Batch, UStaticMesh* LoadedMesh);
	void ReleaseHismComponent(UHierarchicalInstancedStaticMeshComponent* Comp);

	/** Release every currently active pooled component back to free lists. */
	void ReleaseAllActive();

	FName GetCorridorId() const { return CorridorId; }

	int32 GetCollisionInUseCount() const { return CollisionInUse.Num(); }
	int32 GetCollisionFreeCount() const { return CollisionFree.Num(); }
	int32 GetVisualInUseCount() const { return VisualInUse.Num(); }
	int32 GetVisualFreeCount() const { return VisualFree.Num(); }
	int32 GetHismInUseCount() const { return HismInUse.Num(); }
	int32 GetHismFreeCount() const { return HismFree.Num(); }
	int32 GetActiveHismInstanceCount() const;
	int64 GetTotalPoolReuses() const { return TotalPoolReuses; }
	int64 GetTotalPoolAllocations() const { return TotalPoolAllocations; }

private:
	UStaticMeshComponent* CreatePooledStaticMeshComponent(bool bCollisionOnly);
	UHierarchicalInstancedStaticMeshComponent* CreatePooledHismComponent();

	UPROPERTY(Transient)
	FName CorridorId = NAME_None;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> CollisionFree;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> CollisionInUse;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> VisualFree;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> VisualInUse;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> HismFree;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> HismInUse;

	int64 TotalPoolReuses = 0;
	int64 TotalPoolAllocations = 0;
	int32 NextComponentSerial = 0;
};
