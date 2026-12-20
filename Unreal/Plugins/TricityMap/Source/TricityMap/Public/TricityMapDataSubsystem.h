#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityMapDataSubsystem.generated.h"

UENUM(BlueprintType)
enum class ETricityNavMode : uint8 { Vehicle, Walking };

UENUM(BlueprintType)
enum class ETricityRouteStatus : uint8 { Ok, OutsidePlayableArea, DisconnectedRegions, NoNearbyRoad };

UENUM(BlueprintType)
enum class ETricityGpsTurnDirection : uint8
{
	ContinueStraight,
	TurnLeft,
	TurnRight,
	SlightLeft,
	SlightRight,
	EnterRoundabout,
	ArriveParking
};

USTRUCT(BlueprintType)
struct TRICITYMAP_API FTricityNavRouteSegment
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FVector2D StartEnuM = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadOnly) FVector2D EndEnuM = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadOnly) float LengthM = 0.0f;
	UPROPERTY(BlueprintReadOnly) float SpeedMps = 12.5f;
	UPROPERTY(BlueprintReadOnly) int32 LaneCount = 2;
	UPROPERTY(BlueprintReadOnly) int32 RecommendedLaneIndex = 0; // 0 = leftmost Indian LHT travel lane
	UPROPERTY(BlueprintReadOnly) bool bRoundabout = false;
	UPROPERTY(BlueprintReadOnly) FString RoadName;
	UPROPERTY(BlueprintReadOnly) FString RoadClass;
	UPROPERTY(BlueprintReadOnly) TArray<FString> CollisionCells252m;
};

USTRUCT(BlueprintType)
struct TRICITYMAP_API FTricityNavRouteResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) ETricityRouteStatus Status = ETricityRouteStatus::NoNearbyRoad;
	UPROPERTY(BlueprintReadOnly) float TotalDistanceM = 0.0f;
	UPROPERTY(BlueprintReadOnly) float EstimatedTravelTimeSec = 0.0f;
	UPROPERTY(BlueprintReadOnly) TArray<FVector2D> WaypointsEnuM;
	UPROPERTY(BlueprintReadOnly) TArray<FTricityNavRouteSegment> LaneSegments;
};

USTRUCT(BlueprintType)
struct TRICITYMAP_API FTricityDestinationInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FName DestId;
	UPROPERTY(BlueprintReadOnly) FString DisplayName;
	UPROPERTY(BlueprintReadOnly) FString Category;
	UPROPERTY(BlueprintReadOnly) FVector2D PositionEnuM = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadOnly) TArray<FVector2D> ParkingBaysEnuM;
	UPROPERTY(BlueprintReadOnly) FString ApproachHint;
};

USTRUCT(BlueprintType)
struct TRICITYMAP_API FTricityNextJunctionGuidance
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) ETricityGpsTurnDirection TurnDirection = ETricityGpsTurnDirection::ContinueStraight;
	UPROPERTY(BlueprintReadOnly) float DistanceToJunctionM = 0.0f;
	UPROPERTY(BlueprintReadOnly) FString InstructionText;
	UPROPERTY(BlueprintReadOnly) FString NextRoadName;
	UPROPERTY(BlueprintReadOnly) FString RecommendedLaneText;
};

USTRUCT(BlueprintType)
struct TRICITYMAP_API FTricityGpsLiveState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) bool bRouteActive = false;
	UPROPERTY(BlueprintReadOnly) FName ActiveDestinationId;
	UPROPERTY(BlueprintReadOnly) FString ActiveDestinationName;
	UPROPERTY(BlueprintReadOnly) FString CurrentRoadName;
	UPROPERTY(BlueprintReadOnly) FString CurrentRoadClass;
	UPROPERTY(BlueprintReadOnly) float TotalRouteDistanceM = 0.0f;
	UPROPERTY(BlueprintReadOnly) float RemainingDistanceM = 0.0f;
	UPROPERTY(BlueprintReadOnly) float EstimatedTravelTimeSec = 0.0f;
	UPROPERTY(BlueprintReadOnly) float RouteProgress01 = 0.0f;
	UPROPERTY(BlueprintReadOnly) float OffRouteDistanceM = 0.0f;
	UPROPERTY(BlueprintReadOnly) bool bIsOffRoute = false;
	UPROPERTY(BlueprintReadOnly) int32 RecalculationCount = 0;
	UPROPERTY(BlueprintReadOnly) bool bInParkingApproachZone = false;
	UPROPERTY(BlueprintReadOnly) FVector2D NearestParkingBayEnuM = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadOnly) FString ParkingGuidanceText;
	UPROPERTY(BlueprintReadOnly) FTricityNextJunctionGuidance NextJunction;
	UPROPERTY(BlueprintReadOnly) FVector PredictedStreamingFocusWorldCm = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly) TArray<FString> PredictedCollisionCells252m;
};

USTRUCT(BlueprintType)
struct TRICITYMAP_API FTricityMapRegionInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FName RegionId;
	UPROPERTY(BlueprintReadOnly) FString DisplayName;
	UPROPERTY(BlueprintReadOnly) bool bPlayable = false;
	UPROPERTY(BlueprintReadOnly) FVector2D BoundsMinEnuM = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadOnly) FVector2D BoundsMaxEnuM = FVector2D::ZeroVector;
};

USTRUCT(BlueprintType)
struct TRICITYMAP_API FTricityMapTileInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 ZoomLevel = 0;
	UPROPERTY(BlueprintReadOnly) FName TileId;
	UPROPERTY(BlueprintReadOnly) FString RelativeFile;
	UPROPERTY(BlueprintReadOnly) FString FullDiskPath;
	UPROPERTY(BlueprintReadOnly) FVector2D BoundsMinEnuM = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadOnly) FVector2D BoundsMaxEnuM = FVector2D::ZeroVector;
};

USTRUCT(BlueprintType)
struct TRICITYMAP_API FTricityMapPoiInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FName PoiId;
	UPROPERTY(BlueprintReadOnly) FString DisplayName;
	UPROPERTY(BlueprintReadOnly) FString Category;
	UPROPERTY(BlueprintReadOnly) FVector2D PositionEnuM = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadOnly) bool bPlayable = false;
};

/** Runtime graph overlay contributed by an independent highway corridor package (TricityHighways). */
struct TRICITYMAP_API FTricityNavOverlayNode
{
	int32 LocalId = 0;
	FVector2D PositionEnuM = FVector2D::ZeroVector;
	bool bSpliceToExisting = false;
};

struct TRICITYMAP_API FTricityNavOverlayEdge
{
	int32 FromLocalId = 0;
	int32 ToLocalId = 0;
	float LengthM = 0.0f;
	float SpeedKph = 60.0f;
	int32 Lanes = 2;
	bool bOneWay = true;
	bool bRoundabout = false;
	FString RoadName;
	FString RoadClass;
};

struct TRICITYMAP_API FTricityCorridorGraphOverlay
{
	FName OverlayId = NAME_None;
	FString DisplayName;
	bool bExtendPlayableBounds = false;
	FVector2D PlayableBoundsMinEnuM = FVector2D::ZeroVector;
	FVector2D PlayableBoundsMaxEnuM = FVector2D::ZeroVector;
	TArray<FTricityNavOverlayNode> Nodes;
	TArray<FTricityNavOverlayEdge> Edges;
	TArray<FTricityDestinationInfo> Destinations;
};

DECLARE_MULTICAST_DELEGATE(FTricityNavGraphChangedDelegate);

/** Single shared geographical data, lane-aware data-only road graph & GPS subsystem consumed by Minimap, Driving HUD & Full-Screen Map. */
UCLASS()
class TRICITYMAP_API UTricityMapDataSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Map")
	bool LoadCompiledMapData(const FString& MapTilesRootDir);

	/** Phase M3.6: Loads compact data-only corridor lane-aware road graph JSON (no USplineComponent actors). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|GPS")
	bool LoadCorridorNavGraph(const FString& NavGraphJsonPath);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Map")
	bool EnsureDefaultMapDataLoaded();

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	bool IsMapDataLoaded() const { return bDataLoaded; }

	UFUNCTION(BlueprintPure, Category = "Tricity|GPS")
	bool IsCorridorGraphLoaded() const { return bCorridorGraphLoaded; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	bool IsPointInPlayableArea(FVector2D EnuM) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	FString GetRegionNameAtEnu(FVector2D EnuM) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	FString GetCorridorNoticeText() const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Map")
	FTricityNavRouteResult ComputeRoute(FVector2D StartEnuM, FVector2D GoalEnuM, ETricityNavMode Mode) const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Map")
	bool SetCustomWaypoint(FVector2D GoalEnuM);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Map")
	void ClearCustomWaypoint();

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	bool HasCustomWaypoint() const { return bHasWaypoint; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	FVector2D GetCustomWaypointEnuM() const { return CustomWaypointEnuM; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	const FTricityNavRouteResult& GetActiveRoute() const { return ActiveRoute; }

	UFUNCTION(BlueprintCallable, Category = "Tricity|Map")
	FTricityNavRouteResult UpdateActiveRouteFrom(FVector2D StartEnuM, ETricityNavMode Mode);

	// ---- Phase M3.6 GPS Destination, Live Guidance, Off-Route Recalc & Predictive Streaming ----

	UFUNCTION(BlueprintPure, Category = "Tricity|GPS")
	const TArray<FTricityDestinationInfo>& GetDestinations() const { return Destinations; }

	UFUNCTION(BlueprintCallable, Category = "Tricity|GPS")
	bool SelectDestinationById(FName DestId, FVector CurrentWorldLocCm, ETricityNavMode Mode = ETricityNavMode::Vehicle);

	/** Updates remaining distance, ETA, next junction guidance, off-route auto-recalc, parking guidance & predictive 252 m collision cells. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|GPS")
	FTricityGpsLiveState UpdateGpsTelemetry(FVector CurrentWorldLocCm, FVector VelocityCmPerSec, ETricityNavMode Mode = ETricityNavMode::Vehicle);

	UFUNCTION(BlueprintPure, Category = "Tricity|GPS")
	const FTricityGpsLiveState& GetGpsLiveState() const { return LiveGpsState; }

	UFUNCTION(BlueprintPure, Category = "Tricity|GPS")
	TArray<FString> GetPredictedCollisionCellsAhead(FVector CurrentWorldLocCm, FVector VelocityCmPerSec, float LookaheadSec = 6.0f) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	const TArray<FTricityMapRegionInfo>& GetPlayableRegions() const { return Regions; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	const TArray<FTricityMapTileInfo>& GetTileManifest() const { return Tiles; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	const TArray<FTricityMapPoiInfo>& GetPois() const { return Pois; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	int32 GetNodeCount() const { return Nodes.Num(); }

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	int32 GetEdgeCount() const { return TotalPlayableEdges; }
	/** Directed, vehicle-allowed road segments near a world position; does not alter GPS guidance. */
	TArray<FTricityNavRouteSegment> GetNearbyVehicleRoads(const FVector& FocusCm, float RadiusM) const;

	/** Register or replace a runtime highway corridor overlay (nodes, edges, destinations, playable bounds). */
	int32 RegisterCorridorOverlay(const FTricityCorridorGraphOverlay& Overlay);

	/** Remove a previously registered runtime highway corridor overlay and rebuild the active graph cleanly. */
	bool UnregisterCorridorOverlay(FName OverlayId);

	/** Fired whenever base graph or highway overlays change so Mass Traffic and UI can refresh. */
	FTricityNavGraphChangedDelegate OnNavGraphChanged;

	/** Convert Unreal World cm (X=East, Y=South, Z=Up) <-> Tricity ENU metres (X=East, Y=North). */
	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	static FVector2D UnrealWorldCmToEnuM(const FVector& WorldLocCm) { return FVector2D(WorldLocCm.X * 0.01, -WorldLocCm.Y * 0.01); }

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	static FVector EnuMToUnrealWorldCm(const FVector2D& EnuM, float ZCm = 0.0f) { return FVector(EnuM.X * 100.0, -EnuM.Y * 100.0, ZCm); }

private:
	struct FGraphNode { int32 Id; double X; double Y; };
	struct FGraphEdge
	{
		int32 V;
		float DistM;
		float SpeedMps;
		bool bVehOk;
		bool bWalkOk;
		int32 Lanes = 2;
		bool bRoundabout = false;
		FString RoadName;
		FString RoadClass;
		TArray<FString> CollisionCells;
	};

	static FString ComputeCell252Id(double EnuX, double EnuY);
	static ETricityGpsTurnDirection ClassifyTurnAngleDeg(float SignedDeltaDeg, bool bNextRoundabout);
	void SnapshotBaseGraph();
	void RebuildMergedGraph();

	TArray<FTricityMapRegionInfo> Regions;
	TArray<FTricityMapRegionInfo> BaseRegions;
	TArray<FTricityMapTileInfo> Tiles;
	TArray<FTricityMapPoiInfo> Pois;
	TArray<FTricityDestinationInfo> Destinations;
	TArray<FTricityDestinationInfo> BaseDestinations;
	TArray<FGraphNode> Nodes;
	TArray<FGraphNode> BaseNodes;
	TMap<int32, int32> NodeIndexById;
	TMap<int32, TArray<FGraphEdge>> Adj;
	TMap<int32, TArray<FGraphEdge>> BaseAdj;
	TMap<FName, FTricityCorridorGraphOverlay> CorridorOverlays;
	int32 TotalPlayableEdges = 0;
	bool bDataLoaded = false;
	bool bCorridorGraphLoaded = false;
	bool bDefaultLoadAttempted = false;
	FString LoadedRootDir;

	bool bHasWaypoint = false;
	FVector2D CustomWaypointEnuM = FVector2D::ZeroVector;
	FName ActiveDestinationId = NAME_None;
	FString ActiveDestinationName;
	FTricityNavRouteResult ActiveRoute;
	FTricityGpsLiveState LiveGpsState;
	float OffRouteThresholdM = 38.0f;
	float ParkingGuidanceRadiusM = 250.0f;
	double LastRecalcWallSec = -10.0;
	/** Route segment the player was last snapped to (-1 = none): GPS snapping searches forward from here so self-looping routes do not jump. */
	int32 LastBestSegIdx = -1;
};
