#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "WorldPartition/WorldPartitionStreamingSource.h"
#include "TricityRenderStreaming.generated.h"

UENUM(BlueprintType)
enum class ETricityRenderClass : uint8
{
	Hero,
	Building,
	Road,
	Vegetation,
	Prop,
	Background
};

USTRUCT(BlueprintType)
struct TRICITYRENDERING_API FTricityDistanceBand
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float MaxDrawDistanceM = 500.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float ShadowDistanceM = 180.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bCastFarShadows = false;
};

UCLASS(BlueprintType)
class TRICITYRENDERING_API UTricityRenderStreamingProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<ETricityRenderClass, FTricityDistanceBand> DistanceBands;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TSoftObjectPtr<UObject>> StartupAssets;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) int32 PsoFastBatchSize = 64;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) int32 PsoBackgroundBatchSize = 8;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1")) float FastWarmupSeconds = 4.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1")) float DistanceRefreshSeconds = 1.0f;
};

/** Adds deterministic distance/collision-independent render policy to every primitive on its owner. */
UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYRENDERING_API UTricityRenderDistanceComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UTricityRenderDistanceComponent();
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tricity|Rendering") ETricityRenderClass RenderClass = ETricityRenderClass::Prop;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tricity|Rendering", meta=(ClampMin="0.1")) float DistanceScale = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tricity|Rendering") bool bIncludeChildActors = false;
};

USTRUCT(BlueprintType)
struct TRICITYRENDERING_API FTricityStreamingStatus
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 ManagedActors = 0;
	UPROPERTY(BlueprintReadOnly) int32 ManagedPrimitives = 0;
	UPROPERTY(BlueprintReadOnly) int32 PendingAssets = 0;
	UPROPERTY(BlueprintReadOnly) int32 PsoPrecompilesRemaining = 0;
	UPROPERTY(BlueprintReadOnly) bool bFastPsoWarmup = false;
};

/**
 * Maximum Quality streaming policy (opt-in; enabled by the graphics menu through r.Tricity.MaxQuality=1).
 * Adds bounded extra World Partition streaming sources on top of the player's own source; never removes authored
 * grid ranges, never disables streaming and never forces the map resident. Under RAM/VRAM pressure it withdraws
 * distant residency first (transition ring -> near ring -> forward preload -> texture extras).
 */
USTRUCT(BlueprintType)
struct TRICITYRENDERING_API FTricityMaxQualityPolicy
{
	GENERATED_BODY()
	/** Ring around the viewer (all grids) kept Activated; only adds where it exceeds a grid's authored range. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float NearDetailRangeM = 600.f;
	/** Ring around the viewer for TransitionGrids only (no foliage), kept Loaded (resident, not yet visible). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float TransitionRangeM = 1100.f;
	/** Beyond this the world is represented by built HLOD only (reported; HLOD visibility itself is engine-driven). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float HlodRangeM = 3000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> TransitionGrids = { TEXT("TerrainRoadGrid"), TEXT("BuildingMainGrid"), TEXT("MainGrid") };
	/** Forward preload: sector of SectorAngleDeg, radius NearDetailRangeM + speed * LookaheadS (clamped), state Loaded. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float LookaheadS = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float MaxLookaheadM = 900.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1", ClampMax="360")) float SectorAngleDeg = 110.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float MinPreloadSpeedMps = 4.f;
	/** A one-frame jump larger than this is a teleport/fast travel: velocity is reset instead of extrapolated. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1")) float TeleportJumpM = 150.f;
	/** Pressure ratio = max(process RAM / RAM budget, process VRAM / VRAM budget). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float PressureEnter = 0.95f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float PressureExit = 0.85f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float EnterHoldS = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float ExitHoldS = 4.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float MinDwellS = 3.0f;
	/** Bounded async: concurrent WP cell loads (engine default 4) at pressure 0 and at pressure >= 2. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1", ClampMax="8")) int32 MaxLoadingCells = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1", ClampMax="8")) int32 MaxLoadingCellsUnderPressure = 2;
	/** Texture streaming extras while at pressure 0 (restored to the captured values when disabled). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float TextureBoost = 1.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 FramesForFullUpdate = 3;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 MaxTempMemoryAllowedMb = 128;
};

USTRUCT(BlueprintType)
struct TRICITYRENDERING_API FTricityMaxQualityStatus
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) bool bEnabled = false;
	UPROPERTY(BlueprintReadOnly) bool bWorldPartition = false;
	UPROPERTY(BlueprintReadOnly) int32 PressureLevel = 0;
	UPROPERTY(BlueprintReadOnly) float PressureRatio = 0.f;
	UPROPERTY(BlueprintReadOnly) float ProcessRamMb = 0.f;
	UPROPERTY(BlueprintReadOnly) float AvailableRamMb = 0.f;
	UPROPERTY(BlueprintReadOnly) float RamBudgetMb = 0.f;
	UPROPERTY(BlueprintReadOnly) float VramUsageMb = 0.f;
	UPROPERTY(BlueprintReadOnly) float VramBudgetMb = 0.f;
	UPROPERTY(BlueprintReadOnly) float TexturePoolUsedMb = 0.f;
	UPROPERTY(BlueprintReadOnly) float TexturePoolSizeMb = 0.f;
	UPROPERTY(BlueprintReadOnly) float SpeedMps = 0.f;
	UPROPERTY(BlueprintReadOnly) float PreloadRadiusM = 0.f;
	UPROPERTY(BlueprintReadOnly) int32 CellsLoaded = 0;
	UPROPERTY(BlueprintReadOnly) int32 CellsActivated = 0;
	UPROPERTY(BlueprintReadOnly) int32 HlodActors = 0;
	UPROPERTY(BlueprintReadOnly) int32 HlodActorsVisible = 0;
	UPROPERTY(BlueprintReadOnly) float GpuMs = 0.f;
	UPROPERTY(BlueprintReadOnly) int32 Hitches50ms = 0;
};

/** PSO warm-up, async soft-asset preload and distance-band application. Does not own graphics quality CVars. */
UCLASS()
class TRICITYRENDERING_API UTricityRenderStreamingSubsystem : public UGameInstanceSubsystem, public FTickableGameObject, public IWorldPartitionStreamingSourceProvider
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return !IsTemplate() && !IsRunningDedicatedServer(); }

	UFUNCTION(BlueprintCallable, Category="Tricity|Rendering") void ApplyProfile(UTricityRenderStreamingProfile* NewProfile);
	UFUNCTION(BlueprintCallable, Category="Tricity|Rendering") void RefreshDistancePolicies();
	UFUNCTION(BlueprintPure, Category="Tricity|Rendering") FTricityStreamingStatus GetStatus() const { return Status; }

	UFUNCTION(BlueprintCallable, Category="Tricity|Rendering") void SetMaxQualityPolicy(const FTricityMaxQualityPolicy& InPolicy) { MaxQualityPolicy = InPolicy; }
	UFUNCTION(BlueprintPure, Category="Tricity|Rendering") FTricityMaxQualityStatus GetMaxQualityStatus() const { return MQ; }
	/** One machine-readable "[TricityMQ] {json}" log line: memory, cells per grid, HLOD, GPU time, watched texture mips. */
	void DumpMaxQuality(const FString& TextureFilter);

	//~ IWorldPartitionStreamingSourceProvider
	virtual bool GetStreamingSources(TArray<FWorldPartitionStreamingSource>& OutSources) const override;

private:
	void TickMaxQuality(float DeltaTime);
	void SetMaxQualityActive(bool bActive);
	void SampleMemory();
	void UpdatePressure(float DeltaTime);
	void ApplyPressureKnobs();
	void UpdateSources(UWorld* World, float DeltaTime);
	void RegisterWithWorld(UWorld* World);
	void UnregisterFromWorld();

	FTricityMaxQualityPolicy MaxQualityPolicy;
	FTricityMaxQualityStatus MQ;
	TArray<FWorldPartitionStreamingSource> MQSources;
	TWeakObjectPtr<UWorld> MQRegisteredWorld;
	TMap<FString, FString> SavedCVars;
	FVector LastViewLocation = FVector::ZeroVector;
	FVector SmoothedVelocity = FVector::ZeroVector;
	bool bHaveLastView = false;
	bool bMQActive = false;
	int32 AppliedKnobLevel = -1;
	float AboveS = 0.f, BelowS = 0.f, DwellS = 0.f, SampleAccum = 0.f, LogAccum = 0.f;
	int32 HitchesSinceLog = 0;

private:
	void BeginAssetPreload();
	void BeginPsoWarmup();
	void EndFastPsoWarmup();
	TObjectPtr<UTricityRenderStreamingProfile> Profile;
	TSharedPtr<struct FStreamableHandle> PreloadHandle;
	FTricityStreamingStatus Status;
	float WarmupRemaining = 0.0f;
	float RefreshRemaining = 0.0f;
};
