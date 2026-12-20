// Tricity PG Factory: proximity-streamed building interiors and instanced static props.
//
// ATricityBuildingInterior  loads a building's interior level IN PLACE (same world, same geographical position; no OpenLevel,
//                           no teleport) as a level instance at the actor's transform (= building origin from the aperture
//                           contract; the interior level is authored in building-local coordinates, so the origin is applied once).
//                           V3 (PG_Streaming_V3 doc 08): explicit state machine Unloaded -> Requested -> Loading -> GeometryLoaded
//                           -> CollisionReady -> Ready -> Occupied/Retained -> UnloadRequested -> Unloading -> Unloaded (Failed on
//                           error), versioned policy (preload/unload distance, hold, velocity prediction), occupancy + mission
//                           retain, entrance barrier until collision is ready, window-proxy hand-off, multiplayer-aware demand.
//                           Distant roads therefore never hold interior content in memory. Works in plain and WP worlds.
// ATricityPropInstancer     draws repeated static meshes as HISM instances (one component per mesh),
//                           with per-batch cull distances. Used for interior furniture and for the
//                           repeated-building scalability scenes. Components are rebuilt from the
//                           serialized batch list (editor: OnConstruction, game: BeginPlay), never saved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricityBuildingInterior.generated.h"

class ULevelStreamingDynamic;
class UStaticMesh;
class UHierarchicalInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UBoxComponent;
class APawn;

UENUM(BlueprintType)
enum class ETricityInteriorState : uint8
{
	Unloaded, Requested, Loading, GeometryLoaded, CollisionReady, Ready, Occupied, Retained, UnloadRequested, Unloading, Failed
};

/** Versioned interior streaming policy (mirrors registry/streaming/interior_policy_v<n>.json; values are benchmark starting points). */
USTRUCT(BlueprintType)
struct FTricityInteriorStreamingPolicy
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior") FString PolicyVersion = TEXT("1.0.0");
	/** Request the interior when a demand point is within this distance of the focus (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior") float PreloadDistanceCm = 3500.f;
	/** Unload only beyond this distance (hysteresis: must be > PreloadDistanceCm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior") float UnloadDistanceCm = 7000.f;
	/** Seconds a not-occupied interior stays Retained beyond UnloadDistance before unloading. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior") float UnloadDelaySeconds = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior") bool bEntryRequiresCollisionReady = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior") bool bRetainWhileOccupied = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior") bool bRetainForActiveMission = true;
	/** Predict the demand point VelocityLookaheadSeconds ahead (vehicle approach). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior") bool bUseVelocityPrediction = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior") float VelocityLookaheadSeconds = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior") float MaxLookaheadCm = 12000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior") bool bEnableWindowProxy = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior") bool bDisableProxyWhenInteriorReady = true;
	/** Give up and report Failed if not Ready after this many seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior") float LoadTimeoutSeconds = 20.f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTricityInteriorStateChanged, ETricityInteriorState, OldState, ETricityInteriorState, NewState);

UCLASS()
class AMITYHORROR_API ATricityBuildingInterior : public AActor
{
	GENERATED_BODY()

public:
	ATricityBuildingInterior();

	/** Interior level, authored in building-local coordinates (building origin = this actor). */
	UPROPERTY(EditAnywhere, Category = "Tricity|Interior")
	TSoftObjectPtr<UWorld> InteriorLevel;

	/** Stable building identity (WorldCompiler building ID); used in logs, saves and mission retain requests. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior")
	FString BuildingId;

	/** Legacy radii (cm). Used only when bUseLegacyRadii is true (existing maps keep their behaviour until rebuilt). */
	UPROPERTY(EditAnywhere, Category = "Tricity|Interior")
	float LoadRadius = 4500.f;

	UPROPERTY(EditAnywhere, Category = "Tricity|Interior")
	float UnloadRadius = 6000.f;

	UPROPERTY(EditAnywhere, Category = "Tricity|Interior")
	bool bUseLegacyRadii = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Interior")
	FTricityInteriorStreamingPolicy Policy;

	/** Building centre, actor space (cm). */
	UPROPERTY(EditAnywhere, Category = "Tricity|Interior")
	FVector FocusPoint = FVector::ZeroVector;

	/** Occupancy volume in actor space (usable boundary of all floors, from the aperture contract). Empty = no occupancy test. */
	UPROPERTY(EditAnywhere, Category = "Tricity|Interior")
	FBox OccupancyBoundsLocal = FBox(ForceInit);

	/** Entrance barrier (actor space): blocks pawns at the entrance until the interior is Ready. Zero extent = no barrier. */
	UPROPERTY(EditAnywhere, Category = "Tricity|Interior")
	FTransform EntranceBarrierLocal;

	UPROPERTY(EditAnywhere, Category = "Tricity|Interior")
	FVector EntranceBarrierExtent = FVector::ZeroVector;

	/** Exterior window-proxy actors (unloaded-interior representation) hidden while the real interior is Ready. */
	UPROPERTY(EditAnywhere, Category = "Tricity|Interior")
	TArray<TSoftObjectPtr<AActor>> WindowProxyActors;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Interior")
	FTricityInteriorStateChanged OnStateChanged;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UFUNCTION(BlueprintPure, Category = "Tricity|Interior")
	bool IsInteriorLoaded() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Interior")
	ETricityInteriorState GetState() const { return State; }

	/** True when a pawn may enter (Ready/Occupied/Retained). */
	UFUNCTION(BlueprintPure, Category = "Tricity|Interior")
	bool IsEntrySafe() const;

	/** Missions / interactions keep the interior loaded while any retain request is active (e.g. "mission_horror_01"). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Interior")
	void AddRetainRequest(FName RequestId);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Interior")
	void RemoveRetainRequest(FName RequestId);

	/** Explicit request (entrance interaction, teleport target): load now regardless of distance. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Interior")
	void RequestInteriorNow();

	/** Authoritative occupant registration (used by portal transfers; keeps interior Occupied immediately without polling lag). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Interior")
	void RegisterAuthoritativeOccupant(APawn* Pawn);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Interior")
	void UnregisterAuthoritativeOccupant(APawn* Pawn);

	UFUNCTION(BlueprintPure, Category = "Tricity|Interior")
	int32 GetAuthoritativeOccupantCount() const;
	TArray<APawn*> GetAuthoritativeOccupants() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Interior")
	bool HasAuthoritativeOccupant(const APawn* Pawn) const;

	/** Removes destroyed/invalid pawn pointers from AuthoritativeOccupants. Returns number pruned. */
	int32 PruneStaleAuthoritativeOccupants();

	/** Test/cleanup helper: cancels an in-progress load or starts unload immediately if unoccupied and unretained. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Interior")
	bool CancelLoadOrRequestUnload();

	static const TCHAR* GetStateName(ETricityInteriorState InState);

	bool IsInteriorRequested() const { return Streaming != nullptr; }
	float GetLastCameraDistance() const { return LastDistance; }
	int32 GetLoadCount() const { return LoadCount; }
	int32 GetUnloadCount() const { return UnloadCount; }
	int32 GetInterruptedLoadCount() const { return InterruptedLoadCount; }
	/** Seconds from Requested to GeometryLoaded / CollisionReady / Ready for the last load (-1 if not reached). */
	float GetLastGeometrySeconds() const { return LastGeometryS; }
	float GetLastCollisionSeconds() const { return LastCollisionS; }
	float GetLastReadySeconds() const { return LastReadyS; }
	float GetLastUnloadSeconds() const { return LastUnloadS; }

private:
	void SetState(ETricityInteriorState NewState);
	void UpdateTickCadence();
	void StartLoad();
	void StartUnload();
	bool ComputeDemand(float& OutNearestCm, bool& bOutOccupied);
	bool IsCollisionReady() const;
	void ApplyBarrier(bool bBlock);
	void ApplyWindowProxies(bool bInteriorVisible);

	UPROPERTY(Transient)
	TObjectPtr<ULevelStreamingDynamic> Streaming;

	UPROPERTY(Transient)
	TObjectPtr<UBoxComponent> Barrier;

	ETricityInteriorState State = ETricityInteriorState::Unloaded;
	TSet<FName> RetainRequests;
	TSet<TWeakObjectPtr<APawn>> AuthoritativeOccupants;
	bool bExplicitRequest = false;
	double RequestTime = 0.0;
	double UnloadRequestTime = 0.0;
	double OutOfRangeSince = -1.0;
	float LastDistance = -1.f;
	int32 LoadCount = 0;
	int32 UnloadCount = 0;
	int32 InterruptedLoadCount = 0;
	float LastGeometryS = -1.f;
	float LastCollisionS = -1.f;
	float LastReadyS = -1.f;
	float LastUnloadS = -1.f;
};

USTRUCT(BlueprintType)
struct FTricityPropBatch
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Tricity|Props")
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, Category = "Tricity|Props")
	TArray<FTransform> Instances;

	/** 0 = never culled. cm. */
	UPROPERTY(EditAnywhere, Category = "Tricity|Props")
	int32 CullStart = 0;

	UPROPERTY(EditAnywhere, Category = "Tricity|Props")
	int32 CullEnd = 0;

	UPROPERTY(EditAnywhere, Category = "Tricity|Props")
	bool bCollision = true;

	UPROPERTY(EditAnywhere, Category = "Tricity|Props")
	bool bCastShadow = true;
};

UCLASS()
class AMITYHORROR_API ATricityPropInstancer : public AActor
{
	GENERATED_BODY()

public:
	ATricityPropInstancer();

	UPROPERTY(EditAnywhere, Category = "Tricity|Props")
	TArray<FTricityPropBatch> Batches;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	int32 GetInstanceTotal() const;

private:
	void Rebuild();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Built;
};
