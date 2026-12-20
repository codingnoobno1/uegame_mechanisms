#pragma once

#include "CoreMinimal.h"
#include "GMADATypes.h"

/** One polygon-aware region's contribution around a boundary. Distance is positive inside the region. */
struct GMADAWORLDCORE_API FGMADASpatialInfluence
{
	FName Id;
	double SignedBoundaryDistanceMetres = 0.0;
	float Weight = 0.0f;
};

/**
 * Immutable sector lookup in projected metres (X easting, Y northing).
 * An unbuilt index answers nothing. Results are ordered most specific first:
 * parcel, game zone, subsector, sector, land use, corridor, administrative; then priority, then smaller area.
 */
class GMADAWORLDCORE_API FGMADASpatialIndex
{
public:
	/** False, and the index stays empty, when no descriptor carries a usable polygon. */
	bool Build(const TArray<FGMADASectorDescriptor>& Sectors, double CellMetres = 500.0);

	bool IsReady() const { return bReady; }
	int32 Num() const { return Entries.Num(); }

	TArray<FName> QueryPoint(const FVector3d& ProjectedMetres) const;
	/**
	 * Returns regions whose polygon boundary is within BlendDistanceMetres of the point,
	 * with a smooth 0..1 weight across the boundary. Supports polygon holes and multipolygons.
	 * Results are deterministic: strongest weight first, then the same specificity/priority/area
	 * ordering used by QueryPoint. This is a data query; callers decide how to compose profiles.
	 */
	TArray<FGMADASpatialInfluence> QueryInfluences(const FVector3d& ProjectedMetres, double BlendDistanceMetres) const;
	bool Nearest(const FVector3d& ProjectedMetres, FName& OutId, double& OutDistanceMetres) const;
	TArray<FName> QueryRoute(const TArray<FVector3d>& ProjectedMetres) const;

	static bool PolygonContains(const FGMADAProjectedPolygon& Polygon, const FVector2D& Point);

private:
	struct FEntry
	{
		FName Id;
		int32 RoleRank = 0;
		int32 Priority = 0;
		double Area = 0.0;
		FBox2D Box;
		TArray<FGMADAProjectedPolygon> Polygons;
	};

	bool Contains(const FEntry& Entry, const FVector2D& Point) const;
	FIntPoint CellOf(const FVector2D& Point) const;

	TArray<FEntry> Entries;
	TMap<FIntPoint, TArray<int32>> Cells;
	double Cell = 500.0;
	bool bReady = false;
};
