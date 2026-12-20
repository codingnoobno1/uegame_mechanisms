#include "GMADAProjectedFrame.h"
#include "GMADASectorRegistry.h"
#include "GMADASpatialIndex.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace GMADATest
{
	const FVector3d AmityOrigin(666636.2576, 3391188.3045, 0.0);

	FGMADAProjectedFrame Frame()
	{
		FGMADAProjectedFrame F;
		F.OriginMetres = AmityOrigin;
		return F;
	}

	FString RectSector(const TCHAR* Id, const TCHAR* Role, const TCHAR* Status, double E0, double N0, double Width, double Height)
	{
		return FString::Printf(
			TEXT("{\"id\":\"%s\",\"official_name\":\"%s\",\"authority_id\":\"GMADA\",\"planning_area_id\":\"LPA\",\"role\":\"%s\",")
			TEXT("\"status\":\"%s\",\"source_ids\":[\"src\"],\"neighbors\":[],\"landmarks\":[],\"gameplay_priority\":10,\"area_m2\":%f,")
			TEXT("\"geometry\":{\"type\":\"Polygon\",\"coordinates\":[[[%f,%f],[%f,%f],[%f,%f],[%f,%f],[%f,%f]]]}}"),
			Id, Id, Role, Status, Width * Height,
			E0, N0, E0 + Width, N0, E0 + Width, N0 + Height, E0, N0 + Height, E0, N0);
	}

	FString Square(const TCHAR* Id, const TCHAR* Role, const TCHAR* Status, double E0, double N0, double Size)
	{
		return RectSector(Id, Role, Status, E0, N0, Size, Size);
	}

	FString Document(const FString& Sectors, const TCHAR* FrameName = TEXT("EPSG:32643"))
	{
		return FString::Printf(
			TEXT("{\"schema_version\":1,\"frame\":\"%s\",\"revision\":\"test-r1\",")
			TEXT("\"sources\":[{\"id\":\"src\",\"publisher\":\"test\",\"artifact\":\"x\",\"sha256\":\"%s\"}],\"sectors\":[%s]}"),
			FrameName, *FString::ChrN(64, TEXT('a')), *Sectors);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADASkeletonContractsTest,
	"GMADA.WorldCore.SkeletonContracts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADASkeletonContractsTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	FGMADAProjectedFrame Frame;
	Frame.OriginMetres = FVector3d(100.0, 200.0, 10.0);
	const FVector3d World = Frame.ToWorldCm(FVector3d(101.0, 202.0, 13.0));
	TestTrue(TEXT("east centimetres"), FMath::IsNearlyEqual(World.X, 100.0));
	TestTrue(TEXT("south centimetres"), FMath::IsNearlyEqual(World.Y, -200.0));
	TestTrue(TEXT("up centimetres"), FMath::IsNearlyEqual(World.Z, 300.0));
	TestTrue(TEXT("projected round trip"), Frame.ToProjectedMetres(World).Equals(FVector3d(101.0, 202.0, 13.0), 1e-9));

	const FGMADASpatialIndex Index;
	TestEqual(TEXT("empty point query"), Index.QueryPoint(FVector3d::Zero()).Num(), 0);
	FName NearestId;
	double Distance = 1.0;
	TestFalse(TEXT("empty nearest"), Index.Nearest(FVector3d::Zero(), NearestId, Distance));

	UGMADASectorRegistry* Registry = NewObject<UGMADASectorRegistry>();
	FGMADASectorDescriptor Sector;
	Sector.Id = TEXT("sector_test");
	Registry->Sectors.Add(Sector);
	FGMADASectorDescriptor Resolved;
	TestFalse(TEXT("empty revision"), Registry->ResolveSector(Sector.Id, Resolved));

	Registry->Revision = TEXT("unverified");
	Registry->Sectors.Add(Sector);
	TestFalse(TEXT("duplicate id"), Registry->ResolveSector(Sector.Id, Resolved));

	Registry->Sectors.SetNum(1);
	TestTrue(TEXT("unique id"), Registry->ResolveSector(Sector.Id, Resolved));
	TestEqual(TEXT("resolved id"), Resolved.Id, Sector.Id);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADAUtmTest,
	"GMADA.WorldCore.UtmZone43",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADAUtmTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	double E = 0.0, N = 0.0;
	TestTrue(TEXT("forward"), FGMADAProjectedFrame::GeodeticToUtm(30.641744, 76.738906, 43, true, E, N));
	TestTrue(TEXT("Amity easting"), FMath::IsNearlyEqual(E, GMADATest::AmityOrigin.X, 0.001));
	TestTrue(TEXT("Amity northing"), FMath::IsNearlyEqual(N, GMADATest::AmityOrigin.Y, 0.001));

	double Lat = 0.0, Lon = 0.0;
	TestTrue(TEXT("inverse"), FGMADAProjectedFrame::UtmToGeodetic(E, N, 43, true, Lat, Lon));
	TestTrue(TEXT("latitude round trip"), FMath::IsNearlyEqual(Lat, 30.641744, 1e-7));
	TestTrue(TEXT("longitude round trip"), FMath::IsNearlyEqual(Lon, 76.738906, 1e-7));

	TestTrue(TEXT("Sector 67 node"), FGMADAProjectedFrame::GeodeticToUtm(30.6801999, 76.729449, 43, true, E, N));
	TestTrue(TEXT("Sector 67 east offset"), FMath::IsNearlyEqual(E - GMADATest::AmityOrigin.X, -972.01, 0.01));
	TestTrue(TEXT("Sector 67 north offset"), FMath::IsNearlyEqual(N - GMADATest::AmityOrigin.Y, 4248.61, 0.01));

	TestFalse(TEXT("outside the zone"), FGMADAProjectedFrame::GeodeticToUtm(30.0, 100.0, 43, true, E, N));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADARegistryLoadTest,
	"GMADA.WorldCore.RegistryLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADARegistryLoadTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace GMADATest;
	const double E0 = AmityOrigin.X, N0 = AmityOrigin.Y;
	const FString Area = Square(TEXT("SEC-A"), TEXT("sector"), TEXT("INFERRED"), E0 - 500.0, N0 - 500.0, 1000.0);
	const FString Parcel = Square(TEXT("PAR-A"), TEXT("parcel"), TEXT("VERIFIED"), E0 - 50.0, N0 - 50.0, 100.0);
	const FString Road = RectSector(TEXT("COR-A"), TEXT("corridor"), TEXT("INFERRED"), E0 - 800.0, N0 - 20.0, 1600.0, 40.0);

	UGMADASectorRegistry* Registry = NewObject<UGMADASectorRegistry>();
	FString Error;
	TestTrue(TEXT("valid document loads"), Registry->LoadFromJsonString(Document(Area + TEXT(",") + Parcel + TEXT(",") + Road), Frame(), Error));
	TestEqual(TEXT("revision"), Registry->GetRevision(), FString(TEXT("test-r1")));
	TestEqual(TEXT("sector count"), Registry->Sectors.Num(), 3);
	TestFalse(TEXT("content hash"), Registry->GetContentHash().IsEmpty());

	FGMADASpatialIndex Index;
	TestTrue(TEXT("index builds"), Index.Build(Registry->Sectors));
	const TArray<FName> AtOrigin = Index.QueryPoint(AmityOrigin);
	TestEqual(TEXT("three hits at origin"), AtOrigin.Num(), 3);
	if (AtOrigin.Num() == 3)
	{
		TestEqual(TEXT("parcel first"), AtOrigin[0], FName(TEXT("PAR-A")));
		TestEqual(TEXT("sector before corridor"), AtOrigin[1], FName(TEXT("SEC-A")));
	}
	TestEqual(TEXT("corridor only far east"), Index.QueryPoint(AmityOrigin + FVector3d(700.0, 0.0, 0.0)).Num(), 1);
	TestEqual(TEXT("nothing far north"), Index.QueryPoint(AmityOrigin + FVector3d(0.0, 900.0, 0.0)).Num(), 0);
	FName Near;
	double Dist = 0.0;
	TestTrue(TEXT("nearest outside"), Index.Nearest(AmityOrigin + FVector3d(0.0, 600.0, 0.0), Near, Dist));
	TestEqual(TEXT("nearest is the sector"), Near, FName(TEXT("SEC-A")));
	TestTrue(TEXT("nearest distance"), FMath::IsNearlyEqual(Dist, 100.0, 0.01));

	TestFalse(TEXT("wrong frame refused"), Registry->LoadFromJsonString(Document(Area, TEXT("EPSG:4326")), Frame(), Error));
	TestTrue(TEXT("refusal clears revision"), Registry->GetRevision().IsEmpty());
	TestEqual(TEXT("refusal clears sectors"), Registry->Sectors.Num(), 0);
	TestFalse(TEXT("duplicate ids refused"), Registry->LoadFromJsonString(Document(Area + TEXT(",") + Area), Frame(), Error));

	const FString Degrees = Square(TEXT("SEC-DEG"), TEXT("sector"), TEXT("INFERRED"), 76.7, 30.6, 0.01);
	TestFalse(TEXT("degree coordinates refused"), Registry->LoadFromJsonString(Document(Degrees), Frame(), Error));

	FString Unknown = Area;
	Unknown.ReplaceInline(TEXT("[\"src\"]"), TEXT("[\"nope\"]"));
	TestFalse(TEXT("unknown source refused"), Registry->LoadFromJsonString(Document(Unknown), Frame(), Error));

	const FString VerifiedNoGeometry = TEXT("{\"id\":\"V\",\"official_name\":\"V\",\"authority_id\":\"G\",\"planning_area_id\":\"L\",")
		TEXT("\"role\":\"sector\",\"status\":\"VERIFIED\",\"source_ids\":[\"src\"],\"geometry\":null}");
	TestFalse(TEXT("verified without geometry refused"), Registry->LoadFromJsonString(Document(VerifiedNoGeometry), Frame(), Error));
	return true;
}

#endif
