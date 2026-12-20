#include "GMADAPolicies.h"
#include "GMADAPredictiveStreamingComponent.h"
#include "GMADAProfileLibrary.h"
#include "GMADAStreamingTypes.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace GMADAStreamingTest
{
	const TCHAR* ValidProfiles = TEXT(R"json({
		"schema_version": 1,
		"revision": "profiles-test-r1",
		"registry_revision": "test-r1",
		"description": "test document",
		"categories": {
			"stream": {
				"base": { "numbers": { "entry_radius_m": 200, "max_focus_points": 2 }, "strings": { "target_grids": "A,B" }, "tags": ["road"] },
				"wide": { "extends": "base", "numbers": { "entry_radius_m": 320 }, "description": "child" },
				"wider": { "extends": "wide", "strings": { "target_grids": "A,B,C" } }
			},
			"landuse": {
				"flat": { "curves": { "traffic_by_hour": [0.0, 1.0] } }
			}
		}
	})json");

	double PathLength(const TArray<FVector>& Path)
	{
		double Length = 0.0;
		for (int32 Index = 0; Index + 1 < Path.Num(); ++Index)
		{
			Length += FVector::Dist2D(Path[Index], Path[Index + 1]);
		}
		return Length;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADAProfileLibraryTest,
	"GMADA.WorldCore.ProfileLibrary",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADAProfileLibraryTest::RunTest(const FString& Parameters)
{
	using namespace GMADAStreamingTest;
	FGMADAProfileLibrary Library;
	FString Error;
	TestTrue(TEXT("valid document loads"), Library.LoadFromJsonString(ValidProfiles, Error));
	TestEqual(TEXT("revision"), Library.GetRevision(), FString(TEXT("profiles-test-r1")));
	TestEqual(TEXT("registry revision"), Library.GetRegistryRevision(), FString(TEXT("test-r1")));
	TestEqual(TEXT("profile count"), Library.Num(), 4);
	TestEqual(TEXT("child replaces a parent number"), Library.GetNumber(TEXT("stream"), TEXT("wide"), TEXT("entry_radius_m"), 0.0), 320.0);
	TestEqual(TEXT("child inherits a parent number"), Library.GetNumber(TEXT("stream"), TEXT("wide"), TEXT("max_focus_points"), 0.0), 2.0);
	TestEqual(TEXT("grandchild inherits through the chain"), Library.GetNumber(TEXT("stream"), TEXT("wider"), TEXT("entry_radius_m"), 0.0), 320.0);
	TestEqual(TEXT("grandchild replaces a string"), Library.GetString(TEXT("stream"), TEXT("wider"), TEXT("target_grids"), FString()), FString(TEXT("A,B,C")));
	TestEqual(TEXT("parent stays as written"), Library.GetString(TEXT("stream"), TEXT("base"), TEXT("target_grids"), FString()), FString(TEXT("A,B")));
	const FGMADAProfile* Wide = Library.Find(TEXT("stream"), TEXT("wide"));
	TestTrue(TEXT("tags are inherited"), Wide && Wide->Tags.Contains(FName(TEXT("road"))));
	TestEqual(TEXT("missing key returns the default"), Library.GetNumber(TEXT("stream"), TEXT("base"), TEXT("nope"), 7.0), 7.0);
	TestNull(TEXT("missing category"), Library.Find(TEXT("weather"), TEXT("base")));

	const TArray<double>* Curve = Library.FindCurve(TEXT("landuse"), TEXT("flat"), TEXT("traffic_by_hour"));
	TestNotNull(TEXT("curve found"), Curve);
	if (Curve)
	{
		TestEqual(TEXT("first sample at 06:00"), FGMADAProfileLibrary::SampleDailyCurve(*Curve, 6.0), 0.0, 1e-9);
		TestEqual(TEXT("second sample at 18:00"), FGMADAProfileLibrary::SampleDailyCurve(*Curve, 18.0), 1.0, 1e-9);
		TestEqual(TEXT("linear between samples"), FGMADAProfileLibrary::SampleDailyCurve(*Curve, 12.0), 0.5, 1e-9);
		TestEqual(TEXT("wraps at midnight"), FGMADAProfileLibrary::SampleDailyCurve(*Curve, 0.0), 0.5, 1e-9);
		TestEqual(TEXT("negative hours wrap"), FGMADAProfileLibrary::SampleDailyCurve(*Curve, -6.0), 1.0, 1e-9);
	}
	TestEqual(TEXT("empty curve returns the default"), FGMADAProfileLibrary::SampleDailyCurve(TArray<double>(), 3.0, 0.75), 0.75);

	struct FCase
	{
		const TCHAR* Name;
		const TCHAR* Json;
	};
	const FCase Broken[] = {
		{ TEXT("unknown root field"), TEXT(R"({"schema_version":1,"revision":"r","categories":{"a":{"p":{}}},"extra":1})") },
		{ TEXT("missing revision"), TEXT(R"({"schema_version":1,"categories":{"a":{"p":{}}}})") },
		{ TEXT("wrong schema version"), TEXT(R"({"schema_version":2,"revision":"r","categories":{"a":{"p":{}}}})") },
		{ TEXT("no categories"), TEXT(R"({"schema_version":1,"revision":"r","categories":{}})") },
		{ TEXT("unknown profile field"), TEXT(R"({"schema_version":1,"revision":"r","categories":{"a":{"p":{"colour":"red"}}}})") },
		{ TEXT("number written as a string"), TEXT(R"({"schema_version":1,"revision":"r","categories":{"a":{"p":{"numbers":{"x":"1"}}}}})") },
		{ TEXT("missing parent"), TEXT(R"({"schema_version":1,"revision":"r","categories":{"a":{"p":{"extends":"q"}}}})") },
		{ TEXT("inheritance cycle"), TEXT(R"({"schema_version":1,"revision":"r","categories":{"a":{"p":{"extends":"q"},"q":{"extends":"p"}}}})") },
		{ TEXT("empty curve"), TEXT(R"({"schema_version":1,"revision":"r","categories":{"a":{"p":{"curves":{"c":[]}}}}})") },
		{ TEXT("not JSON"), TEXT("{ schema_version: 1") },
	};
	for (const FCase& Case : Broken)
	{
		FGMADAProfileLibrary Library2;
		Library2.LoadFromJsonString(ValidProfiles, Error);
		TestFalse(Case.Name, Library2.LoadFromJsonString(Case.Json, Error));
		TestFalse(FString::Printf(TEXT("%s empties the library"), Case.Name), Library2.IsLoaded());
		TestEqual(FString::Printf(TEXT("%s leaves no profiles"), Case.Name), Library2.Num(), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADAStreamingBudgetTest,
	"GMADA.WorldCore.StreamingBudget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADAStreamingBudgetTest::RunTest(const FString& Parameters)
{
	FGMADAStreamingBudgetManager Budget;
	Budget.MaxSlots = 2;
	TestTrue(TEXT("first slot"), Budget.Reserve(TEXT("a"), 0));
	TestTrue(TEXT("second slot"), Budget.Reserve(TEXT("b"), 0));
	TestTrue(TEXT("re-reserving is idempotent"), Budget.Reserve(TEXT("a"), 0));
	TestFalse(TEXT("slots spent"), Budget.Reserve(TEXT("c"), 0));
	TestEqual(TEXT("two held"), Budget.NumReserved(), 2);
	Budget.Return(TEXT("a"));
	TestTrue(TEXT("returned slot is reusable"), Budget.Reserve(TEXT("c"), 0));
	Budget.ReturnAll();
	TestEqual(TEXT("all returned"), Budget.NumReserved(), 0);

	Budget.MaxBytes = 100;
	TestTrue(TEXT("bytes within cap"), Budget.Reserve(TEXT("x"), 60));
	TestFalse(TEXT("bytes over cap"), Budget.Reserve(TEXT("y"), 50));
	TestTrue(TEXT("a holder may resize within the cap"), Budget.Reserve(TEXT("x"), 90));
	TestEqual(TEXT("resized bytes"), Budget.ReservedBytes(), int64(90));
	Budget.ReturnAll();
	Budget.MaxBytes = 0;

	TestTrue(TEXT("reserve before pressure"), Budget.Reserve(TEXT("a"), 0));
	TestFalse(TEXT("one window above is not pressure"), Budget.Observe(0.90));
	TestFalse(TEXT("a dip resets the count"), Budget.Observe(0.80));
	TestFalse(TEXT("first window above again"), Budget.Observe(0.90));
	TestTrue(TEXT("two windows above enter pressure"), Budget.Observe(0.95));
	TestTrue(TEXT("under pressure"), Budget.IsUnderPressure());
	TestEqual(TEXT("entering pressure drops reservations"), Budget.NumReserved(), 0);
	TestFalse(TEXT("refused under pressure"), Budget.Reserve(TEXT("a"), 0));
	TestFalse(TEXT("between thresholds holds pressure"), Budget.Observe(0.75));
	TestFalse(TEXT("first window below"), Budget.Observe(0.60));
	TestFalse(TEXT("second window below"), Budget.Observe(0.60));
	TestTrue(TEXT("third window below clears pressure"), Budget.Observe(0.60));
	TestFalse(TEXT("pressure cleared"), Budget.IsUnderPressure());
	TestTrue(TEXT("accepted again"), Budget.Reserve(TEXT("a"), 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADADemandLedgerTest,
	"GMADA.WorldCore.DemandLedger",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADADemandLedgerTest::RunTest(const FString& Parameters)
{
	FGMADADemandLedger Ledger;
	FName Status;

	FGMADADemandRequest Empty;
	Empty.DemandId = TEXT("empty");
	TestFalse(TEXT("no sectors refused"), Ledger.Upsert(Empty, Status));
	TestEqual(TEXT("empty status"), Status, FName(TEXT("GMADA-DEMAND-EMPTY")));
	FGMADADemandRequest NoId;
	NoId.SectorIds = { TEXT("S1") };
	TestFalse(TEXT("no id refused"), Ledger.Upsert(NoId, Status));
	TestEqual(TEXT("no id status"), Status, FName(TEXT("GMADA-DEMAND-NO-ID")));
	FGMADADemandRequest BadSector;
	BadSector.DemandId = TEXT("bad");
	BadSector.SectorIds = { TEXT("S1"), NAME_None };
	TestFalse(TEXT("None sector refused"), Ledger.Upsert(BadSector, Status));
	TestEqual(TEXT("bad sector status"), Status, FName(TEXT("GMADA-DEMAND-BAD-SECTOR")));
	TestEqual(TEXT("refusals store nothing"), Ledger.Num(), 0);

	FGMADADemandRequest Speculative;
	Speculative.DemandId = TEXT("spec");
	Speculative.ConsumerId = TEXT("car");
	Speculative.Class = EGMADADemandClass::Speculative;
	Speculative.SectorIds = { TEXT("S1"), TEXT("S2"), TEXT("S1") };
	Speculative.FocusCm.Add(TEXT("S1"), FVector(100.0, 0.0, 0.0));
	Speculative.FocusCm.Add(TEXT("S9"), FVector(1.0, 2.0, 3.0));
	Speculative.DeadlineSeconds = 20.0;
	TestTrue(TEXT("speculative accepted"), Ledger.Upsert(Speculative, Status));
	TestEqual(TEXT("accepted status"), Status, FName(TEXT("GMADA-DEMAND-ACCEPTED")));
	const FGMADADemandRequest* Stored = Ledger.Find(TEXT("spec"));
	TestTrue(TEXT("duplicate sector ids collapse"), Stored && Stored->SectorIds.Num() == 2);
	TestTrue(TEXT("focus for a sector outside the demand is dropped"), Stored && !Stored->FocusCm.Contains(TEXT("S9")));

	FGMADADemandRequest Navigation;
	Navigation.DemandId = TEXT("nav");
	Navigation.ConsumerId = TEXT("car");
	Navigation.Class = EGMADADemandClass::Navigation;
	Navigation.SectorIds = { TEXT("S2") };
	Navigation.FocusCm.Add(TEXT("S2"), FVector(5000.0, 0.0, 0.0));
	Navigation.DeadlineSeconds = 10.0;
	FGMADADemandRequest Hard;
	Hard.DemandId = TEXT("hard");
	Hard.ConsumerId = TEXT("mission");
	Hard.Class = EGMADADemandClass::Hard;
	Hard.SectorIds = { TEXT("S2") };
	Hard.FocusCm.Add(TEXT("S2"), FVector(5300.0, 0.0, 0.0));
	TestTrue(TEXT("navigation accepted"), Ledger.Upsert(Navigation, Status));
	TestTrue(TEXT("hard accepted"), Ledger.Upsert(Hard, Status));

	TMap<FName, FGMADASectorDemand> Sectors;
	Ledger.Aggregate(TSet<FName>(), Sectors);
	TestEqual(TEXT("one record per sector"), Sectors.Num(), 2);
	const FGMADASectorDemand* S1 = Sectors.Find(TEXT("S1"));
	const FGMADASectorDemand* S2 = Sectors.Find(TEXT("S2"));
	TestTrue(TEXT("speculative sector wants loaded cells"), S1 && S1->Level == EGMADADemandLevel::Loaded && S1->StrongestClass == EGMADADemandClass::Speculative);
	TestTrue(TEXT("speculative deadline kept"), S1 && FMath::IsNearlyEqual(S1->EarliestDeadlineSeconds, 20.0));
	TestTrue(TEXT("hard demand activates the shared sector"), S2 && S2->Level == EGMADADemandLevel::Activated && S2->StrongestClass == EGMADADemandClass::Hard);
	TestTrue(TEXT("earliest positive deadline wins"), S2 && FMath::IsNearlyEqual(S2->EarliestDeadlineSeconds, 10.0));
	TestTrue(TEXT("all three demands recorded"), S2 && S2->DemandIds.Num() == 3);
	TestTrue(TEXT("focus within 10 m merges, strongest class first"), S2 && S2->FocusCm.Num() == 1 && FMath::IsNearlyEqual(S2->FocusCm[0].X, 5300.0));

	Ledger.Aggregate(TSet<FName>({ FName(TEXT("hard")) }), Sectors);
	const FGMADASectorDemand* Deferred = Sectors.Find(TEXT("S2"));
	TestTrue(TEXT("deferring the hard demand drops the sector to navigation"), Deferred && Deferred->Level == EGMADADemandLevel::Loaded && Deferred->StrongestClass == EGMADADemandClass::Navigation);

	TestTrue(TEXT("loaded and activated cells admit speculation"), FGMADADemandLedger::IsAdmitted(Speculative,
		[](FName Id) { return Id == TEXT("S1") ? EGMADAProviderReadiness::Loaded : EGMADAProviderReadiness::Activated; }));
	TestFalse(TEXT("hard demand needs activated cells"), FGMADADemandLedger::IsAdmitted(Hard,
		[](FName) { return EGMADAProviderReadiness::Loaded; }));
	TestFalse(TEXT("no content never admits"), FGMADADemandLedger::IsAdmitted(Speculative,
		[](FName Id) { return Id == TEXT("S2") ? EGMADAProviderReadiness::NoContent : EGMADAProviderReadiness::Loaded; }));
	TestFalse(TEXT("an unprovided sector never admits"), FGMADADemandLedger::IsAdmitted(Speculative,
		[](FName) { return EGMADAProviderReadiness::Unsupported; }));

	FGMADADemandRequest Moved = Speculative;
	Moved.SectorIds = { TEXT("S3") };
	Moved.FocusCm.Reset();
	TestTrue(TEXT("re-acquire replaces"), Ledger.Upsert(Moved, Status));
	const FGMADADemandRequest* Replaced = Ledger.Find(TEXT("spec"));
	TestTrue(TEXT("replaced, not merged"), Replaced && Replaced->SectorIds.Num() == 1 && Replaced->SectorIds[0] == TEXT("S3"));

	TestEqual(TEXT("consumer release"), Ledger.ReleaseConsumer(TEXT("car")), 2);
	TestEqual(TEXT("other consumers keep theirs"), Ledger.Num(), 1);
	TestTrue(TEXT("release by id"), Ledger.Release(TEXT("hard")));
	TestFalse(TEXT("second release is a no-op"), Ledger.Release(TEXT("hard")));
	TestEqual(TEXT("ledger empty"), Ledger.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADAPredictionTest,
	"GMADA.WorldCore.Prediction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADAPredictionTest::RunTest(const FString& Parameters)
{
	using namespace GMADAStreamingTest;
	const FGMADAPredictionSettings Settings;
	TestEqual(TEXT("25 m/s looks 115 m ahead"), GMADALookaheadMetres(Settings, 25.0), 115.0, 1e-6);
	TestEqual(TEXT("standing still keeps the base"), GMADALookaheadMetres(Settings, 0.0), 40.0, 1e-6);
	TestEqual(TEXT("negative speed keeps the base"), GMADALookaheadMetres(Settings, -5.0), 40.0, 1e-6);
	TestEqual(TEXT("capped"), GMADALookaheadMetres(Settings, 1000.0), 900.0, 1e-6);

	FGMADAPredictionInput Input;
	Input.VelocityCmPerSecond = FVector(2500.0, 0.0, 0.0);
	FGMADAPredictionResult Result = EvaluateGMADAPrediction(Settings, Input);
	TestTrue(TEXT("moving"), Result.bMoving);
	TestEqual(TEXT("speed"), Result.SpeedMetresPerSecond, 25.0, 1e-6);
	TestEqual(TEXT("look-ahead"), Result.LookaheadMetres, 115.0, 1e-6);
	TestTrue(TEXT("arc sampled"), Result.KinematicPathCm.Num() >= 2);
	TestEqual(TEXT("straight arc spans the look-ahead"), PathLength(Result.KinematicPathCm), 11500.0, 1.0);
	TestEqual(TEXT("no straight branch while not turning"), Result.StraightPathCm.Num(), 0);
	TestFalse(TEXT("no U-turn without history"), Result.bUTurn);

	Input.YawRateDegPerSecond = 30.0;
	Result = EvaluateGMADAPrediction(Settings, Input);
	TestEqual(TEXT("straight branch while turning"), Result.StraightPathCm.Num(), 2);
	TestTrue(TEXT("arc bends"), Result.KinematicPathCm.Num() >= 2 && FMath::Abs(Result.KinematicPathCm.Last().Y) > 100.0);
	if (Result.KinematicPathCm.Num() >= 2)
	{
		const FVector LastStep = (Result.KinematicPathCm.Last() - Result.KinematicPathCm[Result.KinematicPathCm.Num() - 2]).GetSafeNormal2D();
		TestTrue(TEXT("arc heading stays within the cap"), FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(LastStep.X, -1.0, 1.0))) <= Settings.MaxArcDegrees + 0.5);
	}
	TestEqual(TEXT("arc keeps its length while turning"), PathLength(Result.KinematicPathCm), 11500.0, 1.0);

	Input.YawRateDegPerSecond = 0.0;
	Input.PreviousForward = FVector(-1.0, 0.0, 0.0);
	TestTrue(TEXT("reversing is a U-turn"), EvaluateGMADAPrediction(Settings, Input).bUTurn);
	Input.PreviousForward = FVector(0.0, 1.0, 0.0);
	TestFalse(TEXT("a right angle is not a U-turn"), EvaluateGMADAPrediction(Settings, Input).bUTurn);
	Input.PreviousForward = FVector(1.0, 0.0, 0.0);
	TestFalse(TEXT("same heading is not a U-turn"), EvaluateGMADAPrediction(Settings, Input).bUTurn);

	Input.VelocityCmPerSecond = FVector(100.0, 0.0, 0.0);
	Input.PreviousForward = FVector(-1.0, 0.0, 0.0);
	Result = EvaluateGMADAPrediction(Settings, Input);
	TestFalse(TEXT("walking pace is below the minimum"), Result.bMoving);
	TestEqual(TEXT("no arc when slow"), Result.KinematicPathCm.Num(), 0);
	TestFalse(TEXT("no U-turn when slow"), Result.bUTurn);

	Input.VelocityCmPerSecond = FVector(2500.0, 0.0, 0.0);
	Input.PreviousForward = FVector::ZeroVector;
	Input.RouteCm = { FVector(-10000.0, 1000.0, 0.0), FVector(50000.0, 1000.0, 0.0) };
	Result = EvaluateGMADAPrediction(Settings, Input);
	TestTrue(TEXT("10 m from the route is on it"), Result.bOnRoute);
	TestEqual(TEXT("route offset"), Result.RouteOffsetMetres, 10.0, 1e-3);
	TestTrue(TEXT("route clipped from the closest point"), Result.RoutePathCm.Num() >= 2 && FMath::IsNearlyEqual(Result.RoutePathCm[0].X, 0.0, 1.0));
	TestEqual(TEXT("route clipped to the look-ahead"), PathLength(Result.RoutePathCm), 11500.0, 1.0);

	Input.RouteCm = { FVector(0.0, 1000.0, 0.0), FVector(5000.0, 1000.0, 0.0), FVector(5000.0, 50000.0, 0.0) };
	Result = EvaluateGMADAPrediction(Settings, Input);
	TestTrue(TEXT("route follows its corner"), Result.RoutePathCm.Num() >= 3
		&& FMath::IsNearlyEqual(Result.RoutePathCm.Last().X, 5000.0, 1.0) && FMath::IsNearlyEqual(Result.RoutePathCm.Last().Y, 7500.0, 1.0));

	Input.RouteCm = { FVector(0.0, 1000.0, 0.0), FVector(3000.0, 1000.0, 0.0) };
	TestEqual(TEXT("a short route ends where it ends"), PathLength(EvaluateGMADAPrediction(Settings, Input).RoutePathCm), 3000.0, 1.0);

	Input.RouteCm = { FVector(-10000.0, 10000.0, 0.0), FVector(50000.0, 10000.0, 0.0) };
	Result = EvaluateGMADAPrediction(Settings, Input);
	TestFalse(TEXT("100 m away is off route"), Result.bOnRoute);
	TestEqual(TEXT("no route branch off route"), Result.RoutePathCm.Num(), 0);
	return true;
}

#endif
