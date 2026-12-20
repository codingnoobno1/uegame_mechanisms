#pragma once

#include "CoreMinimal.h"

/**
 * Projected metres (EPSG:326xx easting, northing, height) to Unreal centimetres around a frame origin.
 * Unreal axes: X east, Y south, Z up.
 */
struct GMADAWORLDCORE_API FGMADAProjectedFrame
{
	FVector3d OriginMetres = FVector3d::Zero();
	int32 UtmZone = 43;
	bool bNorthernHemisphere = true;

	FVector3d ToWorldCm(const FVector3d& ProjectedMetres) const;
	FVector3d ToProjectedMetres(const FVector3d& WorldCm) const;

	bool IsValid() const;

	/** WGS84 to UTM (Krueger series). False outside +-80 latitude or more than 9 degrees from the zone meridian. */
	static bool GeodeticToUtm(double LatitudeDeg, double LongitudeDeg, int32 Zone, bool bNorth, double& OutEasting, double& OutNorthing);
	static bool UtmToGeodetic(double Easting, double Northing, int32 Zone, bool bNorth, double& OutLatitudeDeg, double& OutLongitudeDeg);
};
