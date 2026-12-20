#pragma once

#include "CoreMinimal.h"
#include "GMADATypes.generated.h"

/** Evidence labels from the regional runtime plan. */
UENUM()
enum class EGMADAEvidenceStatus : uint8
{
	Verified,
	Inferred,
	Proposed,
	Unsupported,
	NotTested,
	RequiresBenchmark,
	RequiresEngineChange
};

/** Sector residency states from the World Partition lifecycle. */
UENUM()
enum class EGMADASectorState : uint8
{
	Unregistered,
	Registered,
	MetadataReady,
	Requested,
	Preloading,
	AssetsReady,
	Loaded,
	Activating,
	Active,
	ReducedDetail,
	HLODRepresentation,
	CoolingDown,
	Unloading,
	Failed,
	RetryScheduled
};

UENUM()
enum class EGMADAApplyMode : uint8
{
	Live,
	Recreate,
	Restart,
	Cook,
	Unsupported
};

UENUM()
enum class EGMADASectorRole : uint8
{
	Administrative,
	ProposedDevelopment,
	ExistingDevelopment,
	Sector,
	LandUse,
	Corridor,
	GameZone,
	Subsector,
	Parcel
};

UENUM()
enum class EGMADAAdjacencyKind : uint8
{
	Touch,
	Overlap,
	Drivable,
	Pedestrian
};

UENUM()
enum class EGMADAAdjacencyDirection : uint8
{
	Forward,
	Both
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADAGeoCoordinate
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	double Longitude = 0.0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	double Latitude = 0.0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	double HeightMetres = 0.0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bHasHeight = false;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName Datum;
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADAGeographicBounds
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	double MinLongitude = 0.0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	double MinLatitude = 0.0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	double MaxLongitude = 0.0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	double MaxLatitude = 0.0;
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADAGeoRing
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	TArray<FGMADAGeoCoordinate> Points;
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADAGeoPolygon
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FGMADAGeoRing Outer;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	TArray<FGMADAGeoRing> Holes;
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADAGeoTransform
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FGMADAGeoCoordinate Origin;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName Crs;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	double CentimetresPerMetre = 100.0;
};

/** Closed ring in projected metres (X easting, Y northing); first point repeated last. */
USTRUCT()
struct GMADAWORLDCORE_API FGMADAProjectedRing
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	TArray<FVector2D> Points;
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADAProjectedPolygon
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FGMADAProjectedRing Outer;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	TArray<FGMADAProjectedRing> Holes;
};

/** Land-use shares in [0, 1]. A negative value means the source does not state it. */
USTRUCT()
struct GMADAWORLDCORE_API FGMADADensityFraction
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float Residential = -1.f;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float Commercial = -1.f;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float Industrial = -1.f;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float Vegetation = -1.f;
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADASectorDescriptor
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName Id;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FString OfficialName;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName AuthorityId;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName PlanningAreaId;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	EGMADASectorRole Role = EGMADASectorRole::Sector;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	EGMADAEvidenceStatus Evidence = EGMADAEvidenceStatus::Proposed;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FGMADAGeographicBounds Bounds;

	/** Empty for label-only sectors; those never resolve a location. */
	UPROPERTY(EditAnywhere, Category = "GMADA")
	TArray<FGMADAProjectedPolygon> Polygons;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FVector2D ProjectedMin = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FVector2D ProjectedMax = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FVector2D ProjectedCentroid = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bHasCentroid = false;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	double AreaSquareMetres = 0.0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 GameplayPriority = 0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	TArray<FName> Neighbors;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	TArray<FString> Landmarks;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	TArray<FName> SourceIds;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FGMADADensityFraction Density;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName StreamProfile;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName EnvironmentProfile;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName AudioProfile;
};

/** Where the local player stands: the most specific area (sector, land use or corridor) and parcel. */
USTRUCT()
struct GMADAWORLDCORE_API FGMADAPlayerLocation
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, Category = "GMADA")
	FName AreaId;

	UPROPERTY(VisibleAnywhere, Category = "GMADA")
	FName ParcelId;

	bool operator==(const FGMADAPlayerLocation& Other) const { return AreaId == Other.AreaId && ParcelId == Other.ParcelId; }
	bool operator!=(const FGMADAPlayerLocation& Other) const { return !(*this == Other); }
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADASectorAdjacencyEdge
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName FromId;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName ToId;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	EGMADAAdjacencyKind Kind = EGMADAAdjacencyKind::Touch;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	EGMADAAdjacencyDirection Direction = EGMADAAdjacencyDirection::Forward;
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADASectorAdjacencyGraph
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FString RegistryRevision;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	TArray<FGMADASectorAdjacencyEdge> Edges;
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADAWeatherState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bValid = false;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 Tick = 0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 Seed = 0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FString AlgorithmVersion;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float TemperatureC = 0.f;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float Humidity01 = 0.f;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float RainMillimetresPerHour = 0.f;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float Wetness01 = 0.f;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float PuddleMillimetres = 0.f;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float WindMetresPerSecond = 0.f;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float Dust01 = 0.f;
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADAAssetRequest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName Key;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName OwnerId;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	double DeadlineSeconds = 0.0;
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADAAssetResidencyRecord
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName Key;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 LeaseCount = 0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	EGMADASectorState Status = EGMADASectorState::Unregistered;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bReady = false;
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADAStreamingPriority
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	EGMADASectorState Safety = EGMADASectorState::Unregistered;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float ArrivalCost = 0.f;
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADAHardwareCapabilities
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bAvailable = false;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FString Device;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FString Rhi;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FString Platform;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bNanite = false;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bLumenSoftware = false;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bLumenHardware = false;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bRayTracingInitialized = false;
};

USTRUCT()
struct GMADAWORLDCORE_API FGMADATraversalQuery
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bExpectedHit = false;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FVector FloorNormal = FVector::UpVector;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float ClearanceCentimetres = 0.f;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bAdmitted = false;
};
