#pragma once

#include "CoreMinimal.h"
#include "Engine/StreamableManager.h"
#include "GMADAStreamingTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityCorridorPackage.h"
#include "TricityHighwaysSettings.h"
#include "TricityHighwaySpatialQuery.h"
#include "TricityHighwayTypes.h"
#include "TricityHighwayCorridorSubsystem.generated.h"

class ATricityHighwayCorridorManager;
class UStaticMeshComponent;
class UHierarchicalInstancedStaticMeshComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FTricityCorridorRegisteredDelegate, FName /*CorridorId*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTricityCorridorCollisionReadyDelegate, FName /*CorridorId*/, FName /*ChunkId*/);

/**
 * Production runtime owner for independent highway corridors (D-H1 Option A, D-H4).
 *
 * - Supports multiple independently registered UTricityCorridorPackage assets in one world.
 * - Dynamic speed-aware & direction-aware residency across RLOD0-RLOD4.
 * - Collision-first asynchronous loading (FStreamableManager) and zero-churn component pooling.
 * - Multiple streaming sources (local player, remote multiplayer pawns, cameras, test probes).
 * - Integrates with GMADAWorldCore (provider + coordinated sector leases), TricityWorldRuntime
 *   (collision readiness queries), TricityMap (shared GPS graph), and TricityMassRoads (ZoneGraph traffic).
 * - Runtime profiling stats, console debug overlays, and JSON telemetry export for automated drive tests.
 */
UCLASS()
class TRICITYHIGHWAYS_API UTricityHighwayCorridorSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableInEditor() const override { return false; }

	// ---- Multi-Package Registration API ----

	/** Register and activate a highway corridor package independently of map actors. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Highways")
	bool RegisterCorridorPackage(UTricityCorridorPackage* Package);

	/** Load a corridor package by soft path and register it. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Highways")
	bool RegisterCorridorPackageByPath(const FSoftObjectPath& PackagePath);

	/** Unregister a corridor package, releasing all pooled components, async handles, and nav edges. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Highways")
	bool UnregisterCorridorPackage(FName CorridorId);

	UFUNCTION(BlueprintPure, Category = "Tricity|Highways")
	bool HasCorridorPackage(FName CorridorId) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Highways")
	TArray<FName> GetRegisteredCorridorIds() const;

	// ---- Multi-Source Streaming API (Future Multiplayer & Test Probes) ----

	UFUNCTION(BlueprintCallable, Category = "Tricity|Highways|Streaming")
	void UpsertStreamingSource(const FTricityHighwayStreamingSource& Source);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Highways|Streaming")
	void RemoveStreamingSource(FName SourceId);

	UFUNCTION(BlueprintPure, Category = "Tricity|Highways|Streaming")
	int32 GetCustomStreamingSourceCount() const { return CustomSources.Num(); }

	// ---- Collision-First Readiness & WorldRuntime Integration ----

	/** True when the corridor chunk covering WorldLocationCm has an active Chaos collision component ready. */
	UFUNCTION(BlueprintPure, Category = "Tricity|Highways|Readiness")
	bool IsCorridorCollisionReadyAt(const FVector& WorldLocationCm, FName& OutCorridorId, FName& OutChunkId) const;

	/**
	 * True when every corridor chunk along the predicted braking/travel path ahead of WorldLocationCm
	 * has active collision ready (returns true if the point is not on any registered corridor).
	 */
	UFUNCTION(BlueprintPure, Category = "Tricity|Highways|Readiness")
	bool IsPathCollisionReadyAhead(const FVector& WorldLocationCm, const FVector& VelocityCmPerSec, float LookaheadM = 120.0f) const;

	/** Force an immediate synchronous evaluation step (used by automation tests & teleport readiness). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Highways|Streaming")
	void ForceEvaluateNow();

	/** Override streaming policy at runtime (e.g. from automated stress tests). */
	void SetStreamingPolicyOverride(const FTricityHighwayStreamingPolicy& InPolicy) { Policy = InPolicy; }
	const FTricityHighwayStreamingPolicy& GetStreamingPolicy() const { return Policy; }

	// ---- Diagnostics, Profiling & Console Helpers ----

	UFUNCTION(BlueprintPure, Category = "Tricity|Highways|Metrics")
	FTricityCorridorMetrics GetMetrics() const { return Metrics; }

	/** Serialize full metrics and active corridor state to JSON (for TricityDriveTest & automated reports). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Highways|Metrics")
	FString ExportMetricsJsonString() const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Highways|Metrics")
	bool WriteMetricsJsonFile(const FString& FilePath) const;

	void DumpStatus(FOutputDevice& Ar) const;

	// GMADA provider hook callbacks (invoked by internal FGMADAHighwayProvider)
	bool HandlesGmadSector(FName SectorId) const;
	EGMADAProviderReadiness QueryGmadSectorReadiness(FName SectorId) const;

	FTricityCorridorRegisteredDelegate OnCorridorRegistered;
	FTricityCorridorRegisteredDelegate OnCorridorUnregistered;
	FTricityCorridorCollisionReadyDelegate OnChunkCollisionReady;

private:
	struct FActiveHismRuntime
	{
		int32 BatchIndex = INDEX_NONE;
		TSharedPtr<FStreamableHandle> LoadHandle;
		TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Component = nullptr;
		bool bLoading = false;
	};

	struct FChunkRuntime
	{
		ETricityHighwayChunkState State = ETricityHighwayChunkState::Unloaded;
		ETricityRoadLOD ActiveVisualRLOD = ETricityRoadLOD::None;
		ETricityRoadLOD LoadingVisualRLOD = ETricityRoadLOD::None;
		double CooldownExpireSec = 0.0;

		TSharedPtr<FStreamableHandle> CollisionLoadHandle;
		TSharedPtr<FStreamableHandle> VisualLoadHandle;
		TObjectPtr<UStaticMeshComponent> CollisionComp = nullptr;
		TObjectPtr<UStaticMeshComponent> VisualComp = nullptr;
		TArray<FActiveHismRuntime> ActiveHisms;
	};

	struct FCorridorRuntime
	{
		FName CorridorId = NAME_None;
		TObjectPtr<UTricityCorridorPackage> Package = nullptr;
		TObjectPtr<ATricityHighwayCorridorManager> Manager = nullptr;
		TArray<FChunkRuntime> ChunkStates;
		TArray<ETricityRoadLOD> PrevVisualRLODs;
		TArray<FTricityChunkDemand> LastDemands;
		TArray<FTricitySourceCorridorProjection> LastProjections;
		TSet<FName> CoveredGmadSectors;
		int32 InjectedNavEdges = 0;
	};

	struct FPendingLoadRequest
	{
		FName CorridorId;
		int32 ChunkIndex = INDEX_NONE;
		bool bIsCollision = false;
		ETricityRoadLOD TargetRLOD = ETricityRoadLOD::None;
		int32 HismBatchIndex = INDEX_NONE;
		float Priority = 0.0f;
	};

	void AutoRegisterMapCorridors();
	void RegisterWithGmad();
	void UnregisterFromGmad();
	void SyncGmadSectorLeases();
	void InjectCorridorNavAndTraffic(FCorridorRuntime& Corridor);
	void RemoveCorridorNavAndTraffic(FCorridorRuntime& Corridor);
	void GatherStreamingSources(TArray<FTricityHighwayStreamingSource>& OutSources) const;
	void EvaluateAllCorridors(double NowSec);
	void ProcessChunkDemands(FCorridorRuntime& Corridor, double NowSec, TArray<FPendingLoadRequest>& OutLoadQueue);
	void DispatchLoadQueue(TArray<FPendingLoadRequest>& LoadQueue);
	void OnCollisionAssetLoaded(FName CorridorId, int32 ChunkIndex);
	void OnVisualAssetLoaded(FName CorridorId, int32 ChunkIndex, ETricityRoadLOD LoadedRLOD);
	void OnHismAssetLoaded(FName CorridorId, int32 ChunkIndex, int32 BatchIndex);
	void ReleaseChunkVisualAndHisms(FCorridorRuntime& Corridor, FChunkRuntime& Runtime);
	void ReleaseChunkCollision(FCorridorRuntime& Corridor, FChunkRuntime& Runtime);
	void ReleaseChunkHisms(FCorridorRuntime& Corridor, FChunkRuntime& Runtime);
	void UpdateMetricsAndDebug(double TickUs);
	void DrawDebugOverlay() const;
	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();

	static TSoftObjectPtr<UStaticMesh> ResolveVisualMeshForRLOD(const FTricityCorridorChunkRecord& Chunk, ETricityRoadLOD RLOD);

	FStreamableManager StreamableManager;
	FTricityHighwayStreamingPolicy Policy;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTricityCorridorPackage>> KeepAlivePackages;

	TMap<FName, FCorridorRuntime> Corridors;
	TMap<FName, FTricityHighwayStreamingSource> CustomSources;
	TArray<FTricityHighwayStreamingSource> LastGatheredSources;

	TSharedPtr<IGMADASectorStreamingProvider> GmadProvider;
	bool bGmadProviderRegistered = false;
	FDelegateHandle GmadPilotHandle;
	TSet<FName> ActiveGmadLeaseSectors;

	FTricityCorridorMetrics Metrics;
	float EvalAccumulator = 0.0f;
	double TotalTickUsAccum = 0.0;
	int64 TickSampleCount = 0;
	int32 InFlightLoads = 0;
	bool bWorldBegun = false;

	TArray<IConsoleObject*> ConsoleCommands;
};

