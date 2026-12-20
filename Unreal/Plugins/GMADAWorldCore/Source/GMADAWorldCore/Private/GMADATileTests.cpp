#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GMADADeveloperSettings.h"
#include "GMADAProjectedFrame.h"
#include "GMADATileLibrary.h"
#include "GMADATilePlan.h"
#include "GMADATileSubsystem.h"
#include "GMADAWorldSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace GMADATileTest
{
	const TCHAR* const Registry = TEXT("test-r1");

	FGMADAProjectedFrame WorldFrame()
	{
		FGMADAProjectedFrame Frame;
		Frame.OriginMetres = FVector3d(666636.2576, 3391188.3045, 0.0);
		return Frame;
	}

	FString Tile(const TCHAR* Id, int32 X, int32 Y, const TCHAR* Extra = TEXT(""))
	{
		return FString::Printf(
			TEXT("{\"tile_id\":\"%s\",\"ix\":%d,\"iy\":%d,\"content_revision\":1,\"content_class\":\"roads\",\"city_id\":\"MOH\",\"submap_id\":\"MOH-82A\",")
			TEXT("\"capabilities\":{\"terrain\":\"provided\",\"collision\":\"undeclared\",\"hlod\":\"none\"},\"look_profile\":null,")
			TEXT("\"measurement\":{\"status\":\"unmeasured\"}%s}"), Id, X, Y, Extra);
	}

	FString Connector(const TCHAR* Id, const TCHAR* A, const TCHAR* B, double East, double North, const TCHAR* Status = TEXT("unverified"), const TCHAR* Elevation = TEXT("null"))
	{
		return FString::Printf(
			TEXT("{\"connector_id\":\"%s\",\"kind\":\"road\",\"tile_a\":\"%s\",\"tile_b\":\"%s\",\"position_enu_m\":[%f,%f],\"elevation_m\":%s,")
			TEXT("\"heading_enu_deg\":90,\"lanes\":2,\"one_way\":false,\"road_class\":\"RC01\",\"road_name\":null,\"source\":{\"graph\":\"g\",\"edge_id\":1},\"status\":\"%s\"}"),
			Id, A, B, East, North, Elevation, Status);
	}

	FString Document(const FString& Tiles, const FString& Connectors = FString())
	{
		return FString::Printf(
			TEXT("{\"schema_version\":1,\"revision\":\"tiles-test\",\"registry_revision\":\"test-r1\",")
			TEXT("\"lattice\":{\"frame\":\"EPSG:32643\",\"origin_easting_m\":666636.2576,\"origin_northing_m\":3391188.3045,\"tile_m\":1008},")
			TEXT("\"tiles\":[%s],\"connectors\":[%s]}"), *Tiles, *Connectors);
	}

	bool Load(FGMADATileLibrary& Library, const FString& Json)
	{
		FString Error;
		return Library.LoadFromJsonString(Json, WorldFrame(), Registry, Error);
	}

	const FGMADATileIssue* FindIssue(const FGMADATileLibrary& Library, const TCHAR* Field)
	{
		return Library.GetIssues().FindByPredicate([Field](const FGMADATileIssue& Issue) { return Issue.Field == Field; });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADATileIdTest,
	"GMADA.WorldCore.Tiles.Id",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADATileIdTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("origin"), FGMADATileId::FromLocalMetres(0.0, 0.0).ToString(), FString(TEXT("MT_p000_p000")));
	TestEqual(TEXT("just west and south"), FGMADATileId::FromLocalMetres(-0.001, -0.001).ToString(), FString(TEXT("MT_m001_m001")));
	TestEqual(TEXT("a border belongs to the east and north tile"), FGMADATileId::FromLocalMetres(1008.0, 1008.0).ToString(), FString(TEXT("MT_p001_p001")));
	TestEqual(TEXT("just inside the first tile"), FGMADATileId::FromLocalMetres(1007.999, 1007.999).ToString(), FString(TEXT("MT_p000_p000")));
	TestEqual(TEXT("negative border"), FGMADATileId::FromLocalMetres(-1008.0, 0.0).ToString(), FString(TEXT("MT_m001_p000")));
	TestEqual(TEXT("past the negative border"), FGMADATileId::FromLocalMetres(-1008.001, 0.0).ToString(), FString(TEXT("MT_m002_p000")));

	for (int32 X = -5; X <= 5; ++X)
	{
		const FGMADATileId Id(X, -3 * X);
		FGMADATileId Parsed;
		TestTrue(FString::Printf(TEXT("%s survives the round trip"), *Id.ToString()), FGMADATileId::TryParse(Id.ToString(), Parsed) && Parsed == Id);
	}
	for (const TCHAR* Bad : { TEXT(""), TEXT("MT_p000"), TEXT("mt_p000_p000"), TEXT("MT_m000_p000"), TEXT("MT_p00a_p000"), TEXT("MT_x001_p000"), TEXT("MT-p001_p000"), TEXT("MT_p001_p0000") })
	{
		FGMADATileId Parsed(1, 1);
		TestFalse(FString::Printf(TEXT("'%s' is refused"), Bad), FGMADATileId::TryParse(Bad, Parsed));
		TestFalse(TEXT("a refused name leaves no tile"), Parsed.IsValid());
	}

	TestFalse(TEXT("off the lattice"), FGMADATileId::FromLocalMetres(1.0e9, 0.0).IsValid());
	TestFalse(TEXT("not a number"), FGMADATileId::FromLocalMetres(NAN, 0.0).IsValid());
	TestTrue(TEXT("edge neighbours"), FGMADATileId(-1, 0).IsNeighbourOf(FGMADATileId(0, 0)));
	TestFalse(TEXT("corner tiles are not neighbours"), FGMADATileId(-1, -1).IsNeighbourOf(FGMADATileId(0, 0)));
	TestFalse(TEXT("a tile is not its own neighbour"), FGMADATileId(0, 0).IsNeighbourOf(FGMADATileId(0, 0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADATileFrameTest,
	"GMADA.WorldCore.Tiles.Frame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADATileFrameTest::RunTest(const FString& Parameters)
{
	const FGMADAProjectedFrame Frame = GMADATileTest::WorldFrame();
	for (const FGMADATileId& Id : { FGMADATileId(0, 0), FGMADATileId(-1, 0), FGMADATileId(2, -3) })
	{
		const FBox2D Metres = Id.GetBoundsMetres();
		const FBox2D World = Id.GetBoundsWorldCm();
		const FVector3d SouthWest = Frame.ToWorldCm(Frame.OriginMetres + FVector3d(Metres.Min.X, Metres.Min.Y, 0.0));
		const FVector3d NorthEast = Frame.ToWorldCm(Frame.OriginMetres + FVector3d(Metres.Max.X, Metres.Max.Y, 0.0));
		const FString Name = Id.ToString();
		TestTrue(Name + TEXT(" west edge"), FMath::IsNearlyEqual(World.Min.X, SouthWest.X, 0.001));
		TestTrue(Name + TEXT(" east edge"), FMath::IsNearlyEqual(World.Max.X, NorthEast.X, 0.001));
		TestTrue(Name + TEXT(" south edge is the largest Y"), FMath::IsNearlyEqual(World.Max.Y, SouthWest.Y, 0.001));
		TestTrue(Name + TEXT(" north edge is the smallest Y"), FMath::IsNearlyEqual(World.Min.Y, NorthEast.Y, 0.001));
		TestTrue(Name + TEXT(" holds its own centre"), FGMADATileId::FromWorldCm(FVector(World.GetCenter(), 500.0)) == Id);
	}
	TestTrue(TEXT("a step north lowers Y"), FGMADATileId::FromWorldCm(FVector(0.0, -110000.0, 0.0)) == FGMADATileId(0, 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADATileOneBadTileTest,
	"GMADA.WorldCore.Tiles.OneBadTile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADATileOneBadTileTest::RunTest(const FString& Parameters)
{
	using namespace GMADATileTest;
	const FString Good = Tile(TEXT("MT_p000_p000"), 0, 0) + TEXT(",") + Tile(TEXT("MT_p001_p000"), 1, 0);
	for (const FString& Bad : { Tile(TEXT("nonsense"), 5, 5), Tile(TEXT("MT_p005_p005"), 5, 4), Tile(TEXT("MT_p000_p000"), 0, 0), FString(TEXT("7")), FString(TEXT("null")), FString(TEXT("{}")) })
	{
		FGMADATileLibrary Library;
		TestTrue(TEXT("the document still loads"), Load(Library, Document(Good + TEXT(",") + Bad)));
		TestEqual(TEXT("both good tiles load"), Library.GetTiles().Num(), 2);
		TestEqual(TEXT("one error"), Library.CountIssues(EGMADATileSeverity::Error), 1);
		TestEqual(TEXT("nothing else is reported"), Library.GetIssues().Num(), 1);
	}
	FGMADATileLibrary Library;
	TestFalse(TEXT("a document without a usable tile is refused"), Load(Library, Document(Tile(TEXT("nonsense"), 0, 0))));
	TestFalse(TEXT("and leaves nothing behind"), Library.IsLoaded());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADATileBadHeaderTest,
	"GMADA.WorldCore.Tiles.BadHeader",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADATileBadHeaderTest::RunTest(const FString& Parameters)
{
	using namespace GMADATileTest;
	const FString Good = Document(Tile(TEXT("MT_p000_p000"), 0, 0));
	FGMADATileLibrary Library;
	TestTrue(TEXT("the unchanged document loads"), Load(Library, Good));

	const TPair<const TCHAR*, const TCHAR*> Changes[] =
	{
		{ TEXT("\"schema_version\":1"), TEXT("\"schema_version\":2") },
		{ TEXT("\"schema_version\":1"), TEXT("\"schema_version\":\"1\"") },
		{ TEXT("\"tile_m\":1008"), TEXT("\"tile_m\":1000") },
		{ TEXT("\"registry_revision\":\"test-r1\""), TEXT("\"registry_revision\":\"test-r2\"") },
		{ TEXT("\"revision\":\"tiles-test\""), TEXT("\"revision\":\"\"") },
		{ TEXT("EPSG:32643"), TEXT("EPSG:4326") },
		{ TEXT("666636.2576"), TEXT("666000.0") },
		{ TEXT("\"tiles\":["), TEXT("\"tiles\":7,\"old\":[") }
	};
	for (const TPair<const TCHAR*, const TCHAR*>& Change : Changes)
	{
		const FString Changed = Good.Replace(Change.Key, Change.Value, ESearchCase::CaseSensitive);
		TestFalse(TEXT("the test changed the document"), Changed.Equals(Good, ESearchCase::CaseSensitive));
		FString Error;
		TestFalse(FString::Printf(TEXT("%s is refused"), Change.Value), Library.LoadFromJsonString(Changed, WorldFrame(), Registry, Error));
		TestFalse(TEXT("a reason is given"), Error.IsEmpty());
		TestFalse(TEXT("the library is empty"), Library.IsLoaded());
		TestEqual(TEXT("no tile is left"), Library.GetTiles().Num(), 0);
	}
	TestFalse(TEXT("broken JSON is refused"), Load(Library, TEXT("{\"schema_version\":1,")));
	FString Error;
	TestFalse(TEXT("a missing file is refused"), Library.LoadFromJsonFile(TEXT("Z:/no/such/file.json"), WorldFrame(), Registry, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADATileDefaultsTest,
	"GMADA.WorldCore.Tiles.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADATileDefaultsTest::RunTest(const FString& Parameters)
{
	using namespace GMADATileTest;
	FGMADATileLibrary Library;
	TestFalse(TEXT("an empty library answers"), Library.Find(FGMADATileId(0, 0)).bDeclared);
	TestTrue(TEXT("the document loads"), Load(Library, Document(Tile(TEXT("MT_p000_p000"), 0, 0))));

	for (const FGMADATileId& Id : { FGMADATileId(50, 50), FGMADATileId() })
	{
		const FGMADATileRecord& Unknown = Library.Find(Id);
		TestFalse(TEXT("an unknown tile is not declared"), Unknown.bDeclared);
		for (int32 Index = 0; Index < static_cast<int32>(EGMADATileFeature::Count); ++Index)
		{
			const EGMADATileFeature Feature = static_cast<EGMADATileFeature>(Index);
			TestTrue(FString::Printf(TEXT("%s uses the default"), LexToString(Feature)), Library.GetSupport(Id, Feature) == EGMADATileSupport::Undeclared);
		}
		TestTrue(TEXT("global look"), Unknown.LookProfile.IsNone());
		TestEqual(TEXT("default budget"), Unknown.BudgetClass, FName(TEXT("default")));
		TestTrue(TEXT("unmeasured"), Unknown.Measurement == EGMADATileMeasurement::Unmeasured);
		TestEqual(TEXT("no crossings"), Library.FindConnectors(Id).Num(), 0);
	}
	const FGMADATileId Known(0, 0);
	TestTrue(TEXT("a declared tile is declared"), Library.Find(Known).bDeclared);
	TestTrue(TEXT("provided is kept"), Library.GetSupport(Known, EGMADATileFeature::Terrain) == EGMADATileSupport::Provided);
	TestTrue(TEXT("none is kept"), Library.GetSupport(Known, EGMADATileFeature::Hlod) == EGMADATileSupport::Absent);
	TestTrue(TEXT("a feature the tile leaves out uses the default"), Library.GetSupport(Known, EGMADATileFeature::Audio) == EGMADATileSupport::Undeclared);
	TestTrue(TEXT("an out-of-range feature is safe"), Library.GetSupport(Known, EGMADATileFeature::Count) == EGMADATileSupport::Undeclared);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADATileTypesTest,
	"GMADA.WorldCore.Tiles.Types",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADATileTypesTest::RunTest(const FString& Parameters)
{
	using namespace GMADATileTest;
	struct FCase
	{
		const TCHAR* From;
		FString To;
		const TCHAR* Field;
	};
	const FCase Cases[] =
	{
		{ TEXT("\"content_revision\":1"), TEXT("\"content_revision\":\"1\""), TEXT("content_revision") },
		{ TEXT("\"content_revision\":1"), TEXT("\"content_revision\":1.5"), TEXT("content_revision") },
		{ TEXT("\"content_revision\":1,"), FString(), TEXT("content_revision") },
		{ TEXT("\"content_class\":\"roads\""), TEXT("\"content_class\":null"), TEXT("content_class") },
		{ TEXT("\"content_class\":\"roads\""), TEXT("\"content_class\":\"Roads\""), TEXT("content_class") },
		{ TEXT("\"terrain\":\"provided\""), TEXT("\"terrain\":true"), TEXT("capabilities.terrain") },
		{ TEXT("\"terrain\":\"provided\""), TEXT("\"lava\":\"provided\""), TEXT("capabilities.lava") },
		{ TEXT("\"look_profile\":null"), TEXT("\"look_profile\":[1]"), TEXT("look_profile") },
		{ TEXT("\"look_profile\":null"), FString::Printf(TEXT("\"look_profile\":\"%s\""), *FString::ChrN(5000, TEXT('x'))), TEXT("look_profile") },
		{ TEXT("\"look_profile\":null"), TEXT("\"corridor_ids\":[\"HWY\",3]"), TEXT("corridor_ids") },
		{ TEXT("\"look_profile\":null"), TEXT("\"surprise\":1"), TEXT("surprise") },
		{ TEXT("\"submap_id\":\"MOH-82A\""), TEXT("\"submap_id\":\"CHD-LAK\""), TEXT("submap_id") },
		{ TEXT("{\"status\":\"unmeasured\"}"), TEXT("4"), TEXT("measurement") },
		{ TEXT("{\"status\":\"unmeasured\"}"), TEXT("{\"status\":\"measured\"}"), TEXT("measurement") },
		{ TEXT("{\"status\":\"unmeasured\"}"), TEXT("{\"status\":\"failed\",\"gpu_ms\":-1}"), TEXT("gpu_ms") }
	};
	const FString Good = Document(Tile(TEXT("MT_p000_p000"), 0, 0));
	for (const FCase& Case : Cases)
	{
		const FString Changed = Good.Replace(Case.From, *Case.To, ESearchCase::CaseSensitive);
		TestFalse(TEXT("the test changed the document"), Changed.Equals(Good, ESearchCase::CaseSensitive));
		FGMADATileLibrary Library;
		const FString What = Case.To.Left(60);
		TestTrue(What + TEXT(": the tile still loads"), Load(Library, Changed) && Library.Find(FGMADATileId(0, 0)).bDeclared);
		TestEqual(What + TEXT(": one issue"), Library.GetIssues().Num(), 1);
		TestNotNull(*(What + TEXT(": the issue names the field")), FindIssue(Library, Case.Field));
		TestEqual(What + TEXT(": it is not an error"), Library.CountIssues(EGMADATileSeverity::Error), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADATileConnectorsTest,
	"GMADA.WorldCore.Tiles.Connectors",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADATileConnectorsTest::RunTest(const FString& Parameters)
{
	using namespace GMADATileTest;
	const TCHAR* const West = TEXT("MT_m001_p000");
	const TCHAR* const East = TEXT("MT_p000_p000");
	const TCHAR* const NorthEast = TEXT("MT_p000_p001");
	const FString Tiles = Tile(West, -1, 0) + TEXT(",") + Tile(East, 0, 0) + TEXT(",") + Tile(NorthEast, 0, 1);
	const FString Good = Connector(TEXT("CON_A"), West, East, 0.0, 33.91);

	FGMADATileLibrary Library;
	TestTrue(TEXT("the document loads"), Load(Library, Document(Tiles, Good + TEXT(",") + Connector(TEXT("CON_B"), East, NorthEast, 500.0, 1008.0))));
	TestEqual(TEXT("no issues"), Library.GetIssues().Num(), 0);
	TestEqual(TEXT("the shared tile has both crossings"), Library.FindConnectors(FGMADATileId(0, 0)).Num(), 2);
	const TArray<const FGMADATileConnector*> OfWest = Library.FindConnectors(FGMADATileId(-1, 0));
	if (TestEqual(TEXT("the west tile has one"), OfWest.Num(), 1))
	{
		TestEqual(TEXT("and it is the right one"), OfWest[0]->Id, FName(TEXT("CON_A")));
		TestFalse(TEXT("its height is unknown"), OfWest[0]->ElevationMetres.IsSet());
		TestEqual(TEXT("its lanes are kept"), OfWest[0]->Lanes, 2);
	}

	const TPair<const TCHAR*, FString> Refused[] =
	{
		{ TEXT("unknown tile"), Connector(TEXT("CON_X"), East, TEXT("MT_p001_p000"), 1008.0, 10.0) },
		{ TEXT("corner tiles"), Connector(TEXT("CON_X"), West, NorthEast, 0.0, 1008.0) },
		{ TEXT("position inside a tile"), Connector(TEXT("CON_X"), West, East, 12.0, 33.0) },
		{ TEXT("position beyond the border"), Connector(TEXT("CON_X"), West, East, 0.0, 1500.0) },
		{ TEXT("used name"), Connector(TEXT("CON_A"), West, East, 0.0, 90.0) },
		{ TEXT("not an object"), FString(TEXT("[]")) }
	};
	for (const TPair<const TCHAR*, FString>& Bad : Refused)
	{
		TestTrue(FString::Printf(TEXT("%s: the document still loads"), Bad.Key), Load(Library, Document(Tiles, Good + TEXT(",") + Bad.Value)));
		TestEqual(FString::Printf(TEXT("%s: only the good crossing is kept"), Bad.Key), Library.GetConnectors().Num(), 1);
		TestEqual(FString::Printf(TEXT("%s: one error"), Bad.Key), Library.CountIssues(EGMADATileSeverity::Error), 1);
	}

	TestTrue(TEXT("verified without a height loads"), Load(Library, Document(Tiles, Connector(TEXT("CON_V"), West, East, 0.0, 5.0, TEXT("verified")))));
	TestTrue(TEXT("but counts as unverified"), Library.GetConnectors().Num() == 1 && Library.GetConnectors()[0].Status == EGMADAConnectorStatus::Unverified);
	TestTrue(TEXT("verified with a height loads"), Load(Library, Document(Tiles, Connector(TEXT("CON_V"), West, East, 0.0, 5.0, TEXT("verified"), TEXT("12.5")))));
	TestTrue(TEXT("and stays verified"), Library.GetConnectors().Num() == 1 && Library.GetConnectors()[0].Status == EGMADAConnectorStatus::Verified);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADATilePilotDataTest,
	"GMADA.WorldCore.Tiles.PilotData",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADATilePilotDataTest::RunTest(const FString& Parameters)
{
	struct FPlace
	{
		const TCHAR* Name;
		double East;
		double North;
		const TCHAR* Tile;
		const TCHAR* Submap;
	};
	// Player starts and surveyed points, metres from the Amity gate.
	static const FPlace Places[] =
	{
		{ TEXT("Amity start"), -12.09, 3.41, TEXT("MT_m001_p000"), TEXT("MOH-82A") },
		{ TEXT("Sector 67"), -972.01, 4248.61, TEXT("MT_m001_p004"), TEXT("MOH-ARN") },
		{ TEXT("Mohali City Centre"), 1833.0, -492.0, TEXT("MT_p001_m001"), TEXT("MOH-AEF") },
		{ TEXT("Purv Marg"), 4321.0, 6549.0, TEXT("MT_p004_p006"), TEXT("CHD-IND") },
		{ TEXT("Sukhna start"), 6676.73, 11285.26, TEXT("MT_p006_p011"), TEXT("CHD-LAK") },
		{ TEXT("Chokhi Dhani start"), 15855.62, 13054.05, TEXT("MT_p015_p012"), TEXT("PKL-NH5") },
		{ TEXT("Kaushalya Dam start"), 16596.75, 15076.80, TEXT("MT_p016_p014"), TEXT("PNJ-DAM") }
	};

	int32 Checked = 0;
	for (const FGMADAMapProfileBinding& Binding : GetDefault<UGMADADeveloperSettings>()->MapProfiles)
	{
		if (Binding.TilesFile.IsEmpty())
		{
			continue;
		}
		++Checked;
		FGMADAProjectedFrame Frame;
		Frame.OriginMetres = FVector3d(Binding.OriginEastingMetres, Binding.OriginNorthingMetres, 0.0);
		Frame.UtmZone = Binding.UtmZone;
		FGMADATileLibrary Library;
		FString Error;
		if (!TestTrue(Binding.MapName + TEXT(" tile file loads"), Library.LoadFromJsonFile(FPaths::Combine(FPaths::ProjectDir(), Binding.TilesFile), Frame, Binding.ExpectedRevision, Error)))
		{
			AddError(Error);
			continue;
		}
		AddInfo(FString::Printf(TEXT("%s: %s, %d tiles, %d crossings"), *Binding.MapName, *Library.GetRevision(), Library.GetTiles().Num(), Library.GetConnectors().Num()));
		for (const FGMADATileIssue& Issue : Library.GetIssues())
		{
			AddError(Issue.ToString());
		}
		for (const FPlace& Place : Places)
		{
			const FGMADATileId Id = FGMADATileId::FromWorldCm(FVector(Place.East * 100.0, -Place.North * 100.0, 0.0));
			TestEqual(FString::Printf(TEXT("%s tile"), Place.Name), Id.ToString(), FString(Place.Tile));
			TestEqual(FString::Printf(TEXT("%s submap"), Place.Name), Library.Find(Id).SubmapId, FName(Place.Submap));
		}
		TestTrue(TEXT("Amity has crossings to the next tile"), Library.FindConnectors(FGMADATileId(-1, 0)).Num() > 0);
	}
	TestTrue(TEXT("at least one map names a tile file"), Checked > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADATilePlanTest,
	"GMADA.WorldCore.Tiles.Plan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADATilePlanTest::RunTest(const FString& Parameters)
{
	auto At = [](double East, double North) { return FVector(East * 100.0, -North * 100.0, 0.0); };
	auto Count = [](const TArray<FGMADAPlannedTile>& Plan, EGMADATileRole Role)
	{
		return Plan.FilterByPredicate([Role](const FGMADAPlannedTile& Tile) { return Tile.Role == Role; }).Num();
	};

	const TArray<FGMADAPlannedTile> Centre = FGMADATilePlan::Build(At(504.0, 504.0), FVector::ZeroVector, 1008.0, 20.0);
	TestEqual(TEXT("the full range from a tile centre touches nine tiles"), Centre.Num(), 9);
	if (Centre.Num() == 9)
	{
		TestTrue(TEXT("the player's tile is first"), Centre[0].Role == EGMADATileRole::Current && Centre[0].Id == FGMADATileId(0, 0));
		TestEqual(TEXT("three near tiles"), Count(Centre, EGMADATileRole::Near), 3);
		TestEqual(TEXT("five edge tiles"), Count(Centre, EGMADATileRole::Edge), 5);
		TestTrue(TEXT("near tiles share a side with it"), Centre[1].Id.IsNeighbourOf(Centre[0].Id));
	}

	const TArray<FGMADAPlannedTile> Corner = FGMADATilePlan::Build(At(900.0, 900.0), FVector::ZeroVector, 500.0, 20.0);
	TestEqual(TEXT("a short range near a corner needs four tiles"), Corner.Num(), 4);
	for (const FGMADATileId& Id : { FGMADATileId(0, 0), FGMADATileId(1, 0), FGMADATileId(0, 1), FGMADATileId(1, 1) })
	{
		TestTrue(Id.ToString() + TEXT(" is in the block of four"), Corner.ContainsByPredicate([&Id](const FGMADAPlannedTile& Tile) { return Tile.Id == Id; }));
	}

	const TArray<FGMADAPlannedTile> Border = FGMADATilePlan::Build(At(0.0, 504.0), FVector::ZeroVector, 100.0, 20.0);
	TestTrue(TEXT("on a border the player's own tile comes first"), Border.Num() == 2 && Border[0].Id == FGMADATileId(0, 0) && Border[1].Id == FGMADATileId(-1, 0));

	// 100 km/h north for 20 s reaches 556 m ahead, one tile past the circle.
	const TArray<FGMADAPlannedTile> Driving = FGMADATilePlan::Build(At(504.0, 700.0), FVector(0.0, -2778.0, 0.0), 200.0, 20.0);
	TestEqual(TEXT("one tile ahead"), Count(Driving, EGMADATileRole::Ahead), 1);
	TestTrue(TEXT("and it is the north one"), Driving.Num() > 0 && Driving.Last().Id == FGMADATileId(0, 1));

	TestEqual(TEXT("no plan for an impossible position"), FGMADATilePlan::Build(FVector(NAN, 0.0, 0.0), FVector::ZeroVector, 1008.0, 20.0).Num(), 0);
	TestEqual(TEXT("a broken range still gives the player's tile"), FGMADATilePlan::Build(At(504.0, 504.0), FVector(NAN, 0.0, 0.0), NAN, 20.0).Num(), 1);
	TestTrue(TEXT("a huge range and speed stay bounded"), FGMADATilePlan::Build(At(504.0, 504.0), FVector(1.0e9, 0.0, 0.0), 1.0e9, 20.0).Num() <= 25);

	FGMADATileRangePolicy Policy;
	TestEqual(TEXT("high keeps the map's range"), Policy.GetScale(2, false), 1.0);
	TestEqual(TEXT("cinematic counts as epic"), Policy.GetScale(4, false), Policy.GetScale(3, false));
	TestEqual(TEXT("a negative level counts as low"), Policy.GetScale(-1, false), Policy.GetScale(0, false));
	for (int32 Level = 0; Level < FGMADATileRangePolicy::Levels; ++Level)
	{
		TestTrue(TEXT("pressure never loads more"), Policy.GetScale(Level, true) <= Policy.GetScale(Level, false));
		TestTrue(TEXT("pressure keeps the floor"), Policy.GetScale(Level, true) >= FGMADATileRangePolicy::MinScale);
		TestTrue(TEXT("a higher setting never loads less"), Level == 0 || Policy.GetScale(Level, false) >= Policy.GetScale(Level - 1, false));
	}
	Policy.ScaleByQuality[0] = -5.0;
	Policy.ScaleByQuality[1] = 40.0;
	Policy.ScaleByQuality[2] = NAN;
	TestEqual(TEXT("a negative tuning value is clamped"), Policy.GetScale(0, false), FGMADATileRangePolicy::MinScale);
	TestEqual(TEXT("a large tuning value is clamped"), Policy.GetScale(1, false), 1.0);
	TestEqual(TEXT("a broken tuning value keeps the map's range"), Policy.GetScale(2, false), 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADATileSubsystemTest,
	"GMADA.WorldCore.Tiles.Subsystem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADATileSubsystemTest::RunTest(const FString& Parameters)
{
	const FGMADAMapProfileBinding* Binding = GetDefault<UGMADADeveloperSettings>()->MapProfiles.FindByPredicate(
		[](const FGMADAMapProfileBinding& Candidate) { return !Candidate.TilesFile.IsEmpty(); });
	if (!TestNotNull(TEXT("a map names a tile file"), Binding))
	{
		return false;
	}

	// An empty world with the map's name is enough to resolve its binding; the real map is never loaded.
	UPackage* Package = CreatePackage(*(TEXT("/Temp/GMADATileTest/") + Binding->MapName));
	Package->SetFlags(RF_Transient);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, FName(*Binding->MapName), Package);
	UGMADAWorldSubsystem* WorldCore = World->GetSubsystem<UGMADAWorldSubsystem>();
	UGMADATileSubsystem* Tiles = World->GetSubsystem<UGMADATileSubsystem>();
	IConsoleVariable* Enable = IConsoleManager::Get().FindConsoleVariable(TEXT("gmada.Tiles.Enable"));
	if (TestNotNull(TEXT("world core"), WorldCore) && TestNotNull(TEXT("tile subsystem"), Tiles) && TestNotNull(TEXT("switch"), Enable))
	{
		const FVector AmityStart(-1209.0, -341.0, 100.0);
		TestFalse(TEXT("idle before the pilot"), Tiles->IsActive());
		TestFalse(TEXT("no tile while idle"), Tiles->TileAt(AmityStart).IsValid());

		FName Status;
		TestTrue(TEXT("the pilot starts"), WorldCore->BeginPilot(Status));
		TestEqual(TEXT("tiles load with it"), Tiles->GetStatus(), FName(TEXT("GMADA-TILES-REPORT")));
		const FGMADATileId Amity = Tiles->TileAt(AmityStart);
		TestEqual(TEXT("Amity tile"), Amity.ToString(), FString(TEXT("MT_m001_p000")));
		TestEqual(TEXT("Amity submap"), Tiles->Find(Amity).SubmapId, FName(TEXT("MOH-82A")));
		TestTrue(TEXT("terrain is declared"), Tiles->Capability(Amity, EGMADATileFeature::Terrain) == EGMADATileSupport::Provided);
		TestFalse(TEXT("collision is never claimed"), Tiles->Capability(Amity, EGMADATileFeature::Collision) == EGMADATileSupport::Provided);
		FStringOutputDevice Output;
		Tiles->DumpStatus(Output, TEXT("MT_m001_p000"));
		TestTrue(TEXT("gmada.Tiles names the submap"), Output.Contains(TEXT("MOH-82A")));
		Tiles->DumpStatus(Output, TEXT("nonsense"));

		IConsoleVariable* Scaling = IConsoleManager::Get().FindConsoleVariable(TEXT("gmada.Tiles.ScaleLoading"));
		IConsoleVariable* Override = IConsoleManager::Get().FindConsoleVariable(TEXT("gmada.Tiles.RangeScale"));
		APlayerController* Player = World->SpawnActor<APlayerController>();
		if (TestNotNull(TEXT("player"), Player) && TestNotNull(TEXT("scaling switch"), Scaling) && TestNotNull(TEXT("scale override"), Override))
		{
			// A world that never began play does not register controllers by itself.
			World->AddController(Player);
			const int32 ScalingBefore = Scaling->GetInt();
			const float OverrideBefore = Override->GetFloat();
			Scaling->Set(0, ECVF_SetByCode);
			Tiles->Tick(0.3f);
			TestTrue(TEXT("the plan is ready after one sample"), Tiles->GetPlan().Num() > 0);
			TestEqual(TEXT("loading is untouched by default"), Player->StreamingSourceShapes.Num(), 0);

			Override->Set(0.6f, ECVF_SetByCode);
			Scaling->Set(1, ECVF_SetByCode);
			Tiles->Tick(0.3f);
			TestTrue(TEXT("loading is scaled on request"), Tiles->IsScalingLoading() && Player->StreamingSourceShapes.Num() == 1
				&& Player->StreamingSourceShapes[0].bUseGridLoadingRange && FMath::IsNearlyEqual(Player->StreamingSourceShapes[0].LoadingRangeScale, 0.6f));
			Scaling->Set(0, ECVF_SetByCode);
			Tiles->Tick(0.3f);
			TestEqual(TEXT("switching off restores it"), Player->StreamingSourceShapes.Num(), 0);

			Player->StreamingSourceShapes.AddDefaulted();
			Scaling->Set(1, ECVF_SetByCode);
			Tiles->Tick(0.3f);
			TestTrue(TEXT("another system's shapes are kept"), !Tiles->IsScalingLoading() && Player->StreamingSourceShapes.Num() == 1
				&& Player->StreamingSourceShapes[0].LoadingRangeScale == 1.f);

			Player->StreamingSourceShapes.Reset();
			Tiles->Tick(0.3f);
			TestTrue(TEXT("scaled again"), Tiles->IsScalingLoading());
			WorldCore->EndPilot();
			TestEqual(TEXT("ending the pilot restores it"), Player->StreamingSourceShapes.Num(), 0);
			Scaling->Set(ScalingBefore, ECVF_SetByCode);
			Override->Set(OverrideBefore, ECVF_SetByCode);
		}

		WorldCore->EndPilot();
		TestFalse(TEXT("tiles unload with the pilot"), Tiles->IsActive());

		const int32 Before = Enable->GetInt();
		Enable->Set(0, ECVF_SetByCode);
		TestTrue(TEXT("the pilot starts without tiles"), WorldCore->BeginPilot(Status));
		TestEqual(TEXT("tiles stay off"), Tiles->GetStatus(), FName(TEXT("GMADA-TILES-DISABLED")));
		TestFalse(TEXT("an unknown world still answers"), Tiles->Find(Amity).bDeclared);
		WorldCore->EndPilot();
		Enable->Set(Before, ECVF_SetByCode);
	}
	World->DestroyWorld(false);
	return true;
}

#endif
