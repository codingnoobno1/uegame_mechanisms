#include "GMADADensityModel.h"
#include "GMADAProfileLibrary.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace GMADADensityTest
{
	const TCHAR* Profiles = TEXT(R"json({
		"schema_version": 1,
		"revision": "density-test-r1",
		"categories": {
			"limits": { "default": { "numbers": { "min_scale": 0.1, "max_scale": 2.0 } } },
			"landuse": {
				"base": { "numbers": { "pedestrians": 1.0, "traffic": 1.0 } },
				"residential": { "numbers": { "pedestrians": 0.8, "traffic": 0.6 } },
				"commercial": { "numbers": { "pedestrians": 1.6, "traffic": 1.4 }, "curves": { "pedestrians_by_hour": [0.5, 1.5] } },
				"vegetation": { "numbers": { "pedestrians": 0.5, "traffic": 0.2 } }
			},
			"role": {
				"sector": { "strings": { "landuse": "residential" } },
				"corridor": { "numbers": { "pedestrians": 0.4, "traffic": 3.0 } },
				"parcel": { "strings": { "landuse": "base" } }
			},
			"environment": {
				"busy_city": { "numbers": { "pedestrians": 1.5 } }
			},
			"sector": {
				"_park": { "strings": { "landuse": "vegetation", "zone_tag": "lakeside" }, "numbers": { "pedestrians": 1.2 } },
				"LAKE": { "extends": "_park" },
				"TRAFFIC-ONLY": { "numbers": { "traffic": 0.5 } }
			}
		}
	})json");

	FGMADASectorDescriptor Descriptor(const TCHAR* Id, EGMADASectorRole Role)
	{
		FGMADASectorDescriptor Sector;
		Sector.Id = Id;
		Sector.Role = Role;
		return Sector;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADADensityModelTest,
	"GMADA.CityPopulation.DensityModel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADADensityModelTest::RunTest(const FString& Parameters)
{
	using namespace GMADADensityTest;
	FGMADAProfileLibrary Library;
	FString Error;
	if (!TestTrue(TEXT("profiles load"), Library.LoadFromJsonString(Profiles, Error)))
	{
		AddError(Error);
		return false;
	}

	const FGMADASectorDescriptor Sector = Descriptor(TEXT("S"), EGMADASectorRole::Sector);
	FGMADADensitySample Sample = FGMADADensityModel::Evaluate(&Sector, nullptr, Library, 12.0);
	TestTrue(TEXT("role fallback is valid"), Sample.bValid);
	TestEqual(TEXT("role names its land use"), Sample.Pedestrians, 0.8f, 1e-4f);
	TestEqual(TEXT("role land-use traffic"), Sample.Traffic, 0.6f, 1e-4f);
	TestEqual(TEXT("role basis"), Sample.Basis, FName(TEXT("role")));
	TestEqual(TEXT("unstated channel stays neutral"), Sample.Parked, 1.0f, 1e-4f);
	TestTrue(TEXT("no zone unless stated"), Sample.ZoneTag.IsNone());

	const FGMADASectorDescriptor Corridor = Descriptor(TEXT("C"), EGMADASectorRole::Corridor);
	Sample = FGMADADensityModel::Evaluate(&Corridor, nullptr, Library, 12.0);
	TestEqual(TEXT("corridor pedestrians"), Sample.Pedestrians, 0.4f, 1e-4f);
	TestEqual(TEXT("limits clamp traffic"), Sample.Traffic, 2.0f, 1e-4f);

	FGMADASectorDescriptor Mixed = Descriptor(TEXT("M"), EGMADASectorRole::Sector);
	Mixed.Density.Residential = 0.5f;
	Mixed.Density.Commercial = 0.25f;
	Sample = FGMADADensityModel::Evaluate(&Mixed, nullptr, Library, 12.0);
	TestEqual(TEXT("blend basis"), Sample.Basis, FName(TEXT("landuse")));
	TestEqual(TEXT("blend weights stated shares, base takes the rest"), Sample.Pedestrians, 1.05f, 1e-4f);
	TestEqual(TEXT("blend traffic"), Sample.Traffic, 0.9f, 1e-4f);
	Sample = FGMADADensityModel::Evaluate(&Mixed, nullptr, Library, 18.0);
	TestEqual(TEXT("hourly curve of one share moves the blend"), Sample.Pedestrians, 1.25f, 1e-4f);
	Sample = FGMADADensityModel::Evaluate(&Mixed, nullptr, Library, 6.0);
	TestEqual(TEXT("morning blend"), Sample.Pedestrians, 0.85f, 1e-4f);

	const FGMADASectorDescriptor Lake = Descriptor(TEXT("LAKE"), EGMADASectorRole::Parcel);
	Sample = FGMADADensityModel::Evaluate(&Sector, &Lake, Library, 12.0);
	TestEqual(TEXT("parcel override wins"), Sample.Basis, FName(TEXT("override")));
	TestEqual(TEXT("override source"), Sample.SourceId, FName(TEXT("LAKE")));
	TestEqual(TEXT("override number"), Sample.Pedestrians, 1.2f, 1e-4f);
	TestEqual(TEXT("override takes the rest from its land use"), Sample.Traffic, 0.2f, 1e-4f);
	TestEqual(TEXT("override zone tag"), Sample.ZoneTag, FName(TEXT("lakeside")));
	TestEqual(TEXT("area and parcel reported"), Sample.AreaId, FName(TEXT("S")));

	const FGMADASectorDescriptor Plain = Descriptor(TEXT("P1"), EGMADASectorRole::Parcel);
	Sample = FGMADADensityModel::Evaluate(&Mixed, &Plain, Library, 12.0);
	TestEqual(TEXT("area land use beats a bare parcel role"), Sample.SourceId, FName(TEXT("M")));
	TestEqual(TEXT("area blend applies inside the parcel"), Sample.Pedestrians, 1.05f, 1e-4f);

	const FGMADASectorDescriptor TrafficOnly = Descriptor(TEXT("TRAFFIC-ONLY"), EGMADASectorRole::Sector);
	Sample = FGMADADensityModel::Evaluate(&TrafficOnly, nullptr, Library, 12.0);
	TestEqual(TEXT("partial override traffic"), Sample.Traffic, 0.5f, 1e-4f);
	TestEqual(TEXT("partial override falls back per channel"), Sample.Pedestrians, 0.8f, 1e-4f);

	FGMADASectorDescriptor Busy = Sector;
	Busy.EnvironmentProfile = TEXT("busy_city");
	Sample = FGMADADensityModel::Evaluate(&Busy, nullptr, Library, 12.0);
	TestEqual(TEXT("environment multiplies"), Sample.Pedestrians, 1.2f, 1e-4f);
	TestEqual(TEXT("environment leaves unstated channels"), Sample.Traffic, 0.6f, 1e-4f);

	TestFalse(TEXT("no descriptors is invalid"), FGMADADensityModel::Evaluate(nullptr, nullptr, Library, 12.0).bValid);
	const FGMADAProfileLibrary EmptyLibrary{};
	TestFalse(TEXT("no profiles is invalid"), FGMADADensityModel::Evaluate(&Sector, nullptr, EmptyLibrary, 12.0).bValid);
	return true;
}

#endif
