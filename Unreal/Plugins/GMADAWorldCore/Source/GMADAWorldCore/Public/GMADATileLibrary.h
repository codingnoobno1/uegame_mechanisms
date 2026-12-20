#pragma once

#include "CoreMinimal.h"
#include "GMADAProjectedFrame.h"

/** What a tile may supply. Names in the tile document are the lower-case enumerators. */
enum class EGMADATileFeature : uint8
{
	Terrain,
	/** Declaring collision is not proof of a floor; ask UTricityWorldReadinessSubsystem before placing anything. */
	Collision,
	Roads,
	Traffic,
	Pedestrians,
	Navigation,
	Interiors,
	Hlod,
	Lighting,
	Audio,
	Missions,
	Count
};

/** Undeclared means "use the project default"; Absent means the tile deliberately has none. */
enum class EGMADATileSupport : uint8
{
	Undeclared,
	Provided,
	Absent
};

enum class EGMADATileClass : uint8
{
	Undeclared,
	TerrainOnly,
	Roads,
	Partial,
	Full
};

enum class EGMADATileMeasurement : uint8
{
	Unmeasured,
	Measured,
	Failed
};

enum class EGMADAConnectorKind : uint8
{
	Road,
	Pedestrian,
	Corridor,
	Portal
};

enum class EGMADAConnectorStatus : uint8
{
	Unverified,
	Verified,
	Blocked
};

enum class EGMADATileSeverity : uint8
{
	Info,
	Warning,
	Error
};

GMADAWORLDCORE_API const TCHAR* LexToString(EGMADATileFeature Value);
GMADAWORLDCORE_API const TCHAR* LexToString(EGMADATileSupport Value);
GMADAWORLDCORE_API const TCHAR* LexToString(EGMADATileClass Value);
GMADAWORLDCORE_API const TCHAR* LexToString(EGMADATileMeasurement Value);
GMADAWORLDCORE_API const TCHAR* LexToString(EGMADAConnectorStatus Value);
GMADAWORLDCORE_API const TCHAR* LexToString(EGMADATileSeverity Value);

/**
 * Index of one 1,008 m tile on the lattice around the world origin: X counts east, Y counts north.
 * Text form MT_m001_p000. A point on a border belongs to the tile east or north of it.
 */
struct GMADAWORLDCORE_API FGMADATileId
{
	static constexpr double SizeMetres = 1008.0;
	/** The text form holds three digits. */
	static constexpr int32 MaxIndex = 999;

	int32 X = MAX_int32;
	int32 Y = MAX_int32;

	FGMADATileId() = default;
	FGMADATileId(int32 InX, int32 InY) : X(InX), Y(InY) {}

	bool IsValid() const;
	FString ToString() const;
	/** Accepts only the canonical text, so MT_m000_p000 is refused. */
	static bool TryParse(const FString& Text, FGMADATileId& OutId);

	/** Metres east and north of the world origin. Invalid for non-finite input or outside the lattice. */
	static FGMADATileId FromLocalMetres(double East, double North);
	/** Unreal centimetres: X east, Y south. */
	static FGMADATileId FromWorldCm(const FVector& PositionCm);

	/** South-west corner and north-east corner, metres east and north of the origin. */
	FBox2D GetBoundsMetres() const;
	/** The same square in Unreal centimetres; Y is flipped, so Min.Y is the north edge. */
	FBox2D GetBoundsWorldCm() const;

	/** The tiles share an edge. Corners do not count. */
	bool IsNeighbourOf(const FGMADATileId& Other) const;

	bool operator==(const FGMADATileId& Other) const { return X == Other.X && Y == Other.Y; }
	bool operator!=(const FGMADATileId& Other) const { return !(*this == Other); }
	friend uint32 GetTypeHash(const FGMADATileId& Id) { return HashCombine(::GetTypeHash(Id.X), ::GetTypeHash(Id.Y)); }
};

struct GMADAWORLDCORE_API FGMADATileRecord
{
	FGMADATileId Id;
	/** False only for the shared default that stands in for an unknown or refused tile. */
	bool bDeclared = false;
	int32 ContentRevision = 0;
	EGMADATileClass ContentClass = EGMADATileClass::Undeclared;
	FName CityId;
	FName SubmapId;
	EGMADATileSupport Support[static_cast<int32>(EGMADATileFeature::Count)] = {};
	/** None means the global look. */
	FName LookProfile;
	TArray<FName> CorridorIds;
	TArray<FName> BuildingIds;
	FName BudgetClass = TEXT("default");

	EGMADATileMeasurement Measurement = EGMADATileMeasurement::Unmeasured;
	FString MeasuredBuildId;
	TOptional<double> RamDeltaMiB;
	TOptional<double> VramDeltaMiB;
	TOptional<double> ReadyP99Seconds;
	TOptional<double> GpuMs;
	FString MeasurementReport;

	EGMADATileSupport GetSupport(EGMADATileFeature Feature) const;
};

/** One crossing between two neighbouring tiles, shared by both. */
struct GMADAWORLDCORE_API FGMADATileConnector
{
	FName Id;
	EGMADAConnectorKind Kind = EGMADAConnectorKind::Road;
	EGMADAConnectorStatus Status = EGMADAConnectorStatus::Unverified;
	FGMADATileId TileA;
	FGMADATileId TileB;
	/** Metres east and north of the origin. */
	FVector2D PositionMetres = FVector2D::ZeroVector;
	TOptional<double> ElevationMetres;
	double HeadingDegrees = 0.0;
	int32 Lanes = 0;
	bool bOneWay = false;
	FName RoadClass;
	FString RoadName;
};

struct GMADAWORLDCORE_API FGMADATileIssue
{
	EGMADATileSeverity Severity = EGMADATileSeverity::Warning;
	/** Tile or connector the issue belongs to. */
	FString Subject;
	FString Field;
	FString Reason;

	FString ToString() const;
};

/**
 * Tile descriptions for one world (schema: tile-contract.schema.json, design chapter 42).
 *
 * A bad header refuses the whole document. A bad tile or connector is refused alone, and a bad field falls back to
 * its default; each leaves one issue. Nothing here streams content, and a refused tile still exists in the map.
 */
class GMADAWORLDCORE_API FGMADATileLibrary
{
public:
	/** False refuses the document and leaves the library empty. */
	bool LoadFromJsonString(const FString& Json, const FGMADAProjectedFrame& Frame, const FString& ExpectedRegistryRevision, FString& OutError);
	bool LoadFromJsonFile(const FString& Path, const FGMADAProjectedFrame& Frame, const FString& ExpectedRegistryRevision, FString& OutError);
	void Reset();

	bool IsLoaded() const { return !Revision.IsEmpty(); }
	const FString& GetRevision() const { return Revision; }
	const TArray<FGMADATileRecord>& GetTiles() const { return Tiles; }
	const TArray<FGMADATileConnector>& GetConnectors() const { return Connectors; }
	const TArray<FGMADATileIssue>& GetIssues() const { return Issues; }
	int32 CountIssues(EGMADATileSeverity Severity) const;

	/** Never fails: an unknown tile returns the default record, whose bDeclared is false. */
	const FGMADATileRecord& Find(const FGMADATileId& Id) const;
	EGMADATileSupport GetSupport(const FGMADATileId& Id, EGMADATileFeature Feature) const;
	/** Crossings that touch this tile. Pointers stay valid until the library changes. */
	TArray<const FGMADATileConnector*> FindConnectors(const FGMADATileId& Id) const;

private:
	FString Revision;
	TArray<FGMADATileRecord> Tiles;
	TArray<FGMADATileConnector> Connectors;
	TArray<FGMADATileIssue> Issues;
	TMap<FGMADATileId, int32> TileIndexById;
	TMultiMap<FGMADATileId, int32> ConnectorIndexByTile;
};
