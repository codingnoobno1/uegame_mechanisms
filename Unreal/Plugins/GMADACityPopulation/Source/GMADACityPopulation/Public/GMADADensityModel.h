#pragma once

#include "CoreMinimal.h"
#include "GMADATypes.h"

class FGMADAProfileLibrary;

/** Population scales for one place and hour. 1.0 is the existing spawner's base budget. */
struct GMADACITYPOPULATION_API FGMADADensitySample
{
	bool bValid = false;
	FName AreaId;
	FName ParcelId;
	/** Descriptor whose own data decided the scales; the most specific descriptor when only fallbacks applied. */
	FName SourceId;
	/** Spawner hint such as campus, lakeside or road. None unless a profile states one. */
	FName ZoneTag;
	/** override, landuse, role or base. */
	FName Basis;
	float Pedestrians = 1.f;
	float Traffic = 1.f;
	float Parked = 1.f;
};

/**
 * Turns registry land use into population scales, all tuning from the profile library.
 *
 * Each channel (pedestrians, traffic, parked) takes its number and its hourly curve independently from the first source that
 * states them: sector/<parcel id>, the parcel's land-use blend, sector/<area id>, the area's land-use blend, role/<parcel role>,
 * role/<area role>, landuse/base. A land-use blend weights landuse/<residential|commercial|industrial|vegetation> by the stated
 * shares and gives the unstated remainder to landuse/base. A sector or role profile may name a land-use profile with the string
 * "landuse". The environment/<environment profile> multipliers follow, then the limits/default clamp.
 */
class GMADACITYPOPULATION_API FGMADADensityModel
{
public:
	/** Invalid when the library is empty or both descriptors are null. */
	static FGMADADensitySample Evaluate(
		const FGMADASectorDescriptor* Area,
		const FGMADASectorDescriptor* Parcel,
		const FGMADAProfileLibrary& Profiles,
		double Hour);

	static FName RoleProfileName(EGMADASectorRole Role);
};
