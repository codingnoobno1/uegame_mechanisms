#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"
#include "TricityHighwayTypes.generated.h"

/** Five distance-based highway representation tiers matching RoadArchitecture doc 16. */
UENUM(BlueprintType)
enum class ETricityRoadLOD : uint8
{
	RLOD0 = 0 UMETA(DisplayName = "RLOD0 (0-180m Full Detail)"),
	RLOD1 = 1 UMETA(DisplayName = "RLOD1 (180-500m Simplified)"),
	RLOD2 = 2 UMETA(DisplayName = "RLOD2 (500-1500m Coarse Ribbon)"),
	RLOD3 = 3 UMETA(DisplayName = "RLOD3 (1.5-5km District Corridor)"),
	RLOD4 = 4 UMETA(DisplayName = "RLOD4 (>5km Horizon Silhouette)"),
	None  = 255 UMETA(DisplayName = "None / Unloaded")
};

/** Runtime residency lifecycle state of one highway chunk. Collision ALWAYS precedes visuals. */
UENUM(BlueprintType)
enum class ETricityHighwayChunkState : uint8
{
	Unloaded,
	LoadingCollision,
	CollisionReady,
	LoadingVisual,
	Active,
	CoolingDown
};

/** Structural role of a carriageway or chunk inside a complete highway corridor package. */
UENUM(BlueprintType)
enum class ETricityHighwayPartKind : uint8
{
	MainCarriageway,
	ServiceRoad,
	FlyoverDeck,
	RampSlip,
	BridgeSpan,
	JunctionPad,
	HorizonRibbon
};

/** Junction typology recorded inside a corridor package. */
UENUM(BlueprintType)
enum class ETricityHighwayJunctionType : uint8
{
	GradeSeparatedInterchange,
	Roundabout,
	TJunction,
	AccessSlip,
	CorridorSplice
};

/** Variable cross-section band descriptor per chainage interval. */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityCrossSectionBand
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|CrossSection")
	FName BandId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|CrossSection")
	FName CarriagewayId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|CrossSection")
	float StartChainageM = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|CrossSection")
	float EndChainageM = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|CrossSection")
	int32 LaneCount = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|CrossSection")
	float LaneWidthM = 3.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|CrossSection")
	float ShoulderWidthM = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|CrossSection")
	float MedianWidthM = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|CrossSection")
	float CrossSlopePct = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|CrossSection")
	bool bHasServiceRoad = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|CrossSection")
	bool bHasCrashBarrier = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|CrossSection")
	bool bElevatedStructure = false;
};

/** Sampled centerline station along one directed carriageway/ramp/service track. */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityCarriagewayStation
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	float ChainageM = 0.0f;

	/** Unreal world coordinates in cm (X=East, Y=South, Z=Up). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	FVector PositionWorldCm = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	FVector Tangent = FVector::ForwardVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	float SpeedLimitKph = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	float HalfWidthM = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	bool bIsBridge = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	bool bIsFlyover = false;
};

/** Directed track inside a corridor package (main NB/SB, service road, ramp, flyover). */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityCarriagewayTrack
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	FName CarriagewayId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	ETricityHighwayPartKind PartKind = ETricityHighwayPartKind::MainCarriageway;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	bool bOneWay = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	bool bDrivable = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	int32 LaneCount = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	float SpeedLimitKph = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	float LengthM = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	FBox Bounds = FBox(ForceInit);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Track")
	TArray<FTricityCarriagewayStation> Stations;
};

/** Junction metadata linking carriageways, ramps, and corridor ownership. */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityHighwayJunctionRecord
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Junction")
	FName JunctionId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Junction")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Junction")
	ETricityHighwayJunctionType JunctionType = ETricityHighwayJunctionType::TJunction;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Junction")
	FVector CenterWorldCm = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Junction")
	float RadiusCm = 6000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Junction")
	FName OwnerCorridorId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Junction")
	TArray<FName> ConnectedCarriageways;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Junction")
	TArray<FName> RelatedChunkIds;
};

/** Bridge / flyover span record with parapet & pier flags (G3 compliance). */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityBridgeSpanRecord
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Bridge")
	FName BridgeId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Bridge")
	FName CarriagewayId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Bridge")
	float StartChainageM = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Bridge")
	float EndChainageM = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Bridge")
	float DeckLengthM = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Bridge")
	float ClearanceM = 5.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Bridge")
	bool bHasParapets = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Bridge")
	bool bHasPiers = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Bridge")
	FBox Bounds = FBox(ForceInit);
};

/** One HISM roadside infrastructure batch attached to a chunk (lamps, barriers, signs, piers, trees). */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityHismPropBatch
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Props")
	FName LayerName = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Props")
	TSoftObjectPtr<UStaticMesh> StaticMesh;

	/** Coarsest RLOD at which this HISM batch remains active (e.g. RLOD0 for signs, RLOD1 for lamps/barriers). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Props")
	ETricityRoadLOD MaxActiveRLOD = ETricityRoadLOD::RLOD0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Props")
	int32 StartCullDistanceCm = 25000;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Props")
	int32 EndCullDistanceCm = 45000;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Props")
	bool bEnableCollision = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Props")
	bool bCastShadow = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Props")
	TArray<FTransform> WorldTransforms;
};

/**
 * One streamable chunk inside a corridor package.
 * Base 100 m chunks carry CollisionMesh + RLOD0/RLOD1 visuals + HISM batches.
 * Merged macro chunks carry RLOD2 (500 m), RLOD3 (2 km), or RLOD4 (horizon ribbon) with no collision.
 */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityCorridorChunkRecord
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	FName ChunkId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	FName CarriagewayId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	ETricityHighwayPartKind PartKind = ETricityHighwayPartKind::MainCarriageway;

	/**
	 * Tier role of this chunk record:
	 *   RLOD0 -> 100 m gameplay chunk (owns CollisionMesh + RLOD0/RLOD1 visuals + HISM batches)
	 *   RLOD2 -> 500 m merged mid-range ribbon (visual only)
	 *   RLOD3 -> 2,000 m merged district corridor ribbon (visual only)
	 *   RLOD4 -> Full-corridor horizon silhouette ribbon (visual only)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	ETricityRoadLOD ChunkTier = ETricityRoadLOD::RLOD0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	float StartChainageM = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	float EndChainageM = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	FVector WorldOriginCm = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	FVector ForwardTangent = FVector::ForwardVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	FBox Bounds = FBox(ForceInit);

	/** Dedicated decoupled ComplexAsSimple collision mesh (only populated on RLOD0 gameplay chunks). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	TSoftObjectPtr<UStaticMesh> CollisionMesh;

	/** RLOD0 full detail visual mesh (0-180 m). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	TSoftObjectPtr<UStaticMesh> VisualMeshRLOD0;

	/** RLOD1 simplified visual mesh (180-500 m). Falls back to RLOD0 if unset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	TSoftObjectPtr<UStaticMesh> VisualMeshRLOD1;

	/** RLOD2/3/4 merged distance ribbon mesh (used when ChunkTier is RLOD2, RLOD3, or RLOD4). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	TSoftObjectPtr<UStaticMesh> MergedDistanceVisualMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	TArray<FTricityHismPropBatch> HismBatches;

	/** Optional GMADA sector IDs overlapped by this chunk for coordinated demand leases. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Chunk")
	TArray<FName> OverlappedGmadSectors;

	bool HasCollision() const { return !CollisionMesh.IsNull(); }
};

/** Navigation / traffic graph node in ENU metres (single source of truth for GPS + Mass Traffic). */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityHighwayNavNode
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	int32 LocalNodeId = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	FVector2D PositionEnuM = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	float ElevationM = 0.0f;

	/** Optional splice tag matching an external road graph node within 20 m. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	bool bSpliceToExistingGraph = false;
};

/** Directed navigation / traffic graph edge baked into a corridor package. */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityHighwayNavEdge
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	int32 FromLocalNodeId = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	int32 ToLocalNodeId = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	float LengthM = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	float SpeedKph = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	int32 LaneCount = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	bool bOneWay = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	bool bRoundabout = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	FString RoadName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	FString RoadClass;
};

/** Destination record exposed to TricityMap GPS when this corridor package is active. */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityHighwayDestination
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	FName DestId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	FString Category;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	FVector2D PositionEnuM = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	TArray<FVector2D> ParkingBaysEnuM;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Nav")
	FString ApproachHint;
};

/** One streaming source (local player, multiplayer remote pawn, camera, or test probe). */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityHighwayStreamingSource
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Streaming")
	FName SourceId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Streaming")
	FVector WorldLocationCm = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Streaming")
	FVector VelocityCmPerSec = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Streaming")
	FVector ForwardDir = FVector::ForwardVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Streaming")
	bool bRequireCollision = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highway|Streaming")
	float PriorityWeight = 1.0f;
};

/** Per-chunk desired demand computed by the pure spatial solver (deterministic & unit-testable). */
struct TRICITYHIGHWAYS_API FTricityChunkDemand
{
	bool bNeedCollision = false;
	bool bLockCollision = false;
	ETricityRoadLOD DesiredVisualRLOD = ETricityRoadLOD::None;
	float MinDistanceM = TNumericLimits<float>::Max();
	float PriorityScore = 0.0f;
};

/** Live runtime telemetry & profiling snapshot for debug overlays and automated drive reports. */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityCorridorMetrics
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 ActivePackages = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 TotalChunksRegistered = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 StreamingSources = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 CollisionReadyChunks = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 CollisionLoadingChunks = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 VisualActiveRLOD0 = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 VisualActiveRLOD1 = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 VisualActiveRLOD2 = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 VisualActiveRLOD3 = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 VisualActiveRLOD4 = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 ActiveHismComponents = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 ActiveHismInstances = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 PoolCollisionInUse = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 PoolCollisionFree = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 PoolVisualInUse = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 PoolVisualFree = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 PoolHismInUse = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 PoolHismFree = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int64 TotalPoolReuses = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int64 TotalPoolAllocations = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int64 AsyncLoadsStarted = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int64 AsyncLoadsCompleted = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 InFlightAsyncLoads = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 NavEdgesInjected = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	int32 CollisionNotReadyWarnings = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	float MinCollisionLeadAheadM = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	double LastTickUs = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	double AvgTickUs = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Highway|Metrics")
	double PeakTickUs = 0.0;
};
