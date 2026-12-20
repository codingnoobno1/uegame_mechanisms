#include "TricityFeatureRegistry.h"
#include "TricityPredictiveDemand.h"
#include "TricityResidencyPolicy.h"
#include "TricityResidencyTracker.h"
#include "TricityWorldReadinessSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	FTricityResidencyObservation ProvenFloor(bool bGameplay, bool bVisible)
	{
		FTricityResidencyObservation Observation;
		Observation.bLayerPresent = true;
		Observation.bLayerLoaded = true;
		Observation.bCellsActivated = true;
		Observation.bAssetPresent = true;
		Observation.bCollisionProven = true;
		Observation.bGameplayChecksPassed = bGameplay;
		Observation.bVisuallyRepresented = bVisible;
		return Observation;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTricityResidencyFailClosedTest, "Tricity.WorldRuntime.MissingDependenciesFailClosed", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityResidencyFailClosedTest::RunTest(const FString& Parameters)
{
	const FName FeatureId(TEXT("MOH-SEC82A-ROAD-TEST"));
	FTricityResidencyTracker Tracker;
	const uint64 Generation = Tracker.GetLiveGeneration();
	TestTrue(TEXT("Request accepted"), Tracker.Request(FeatureId, FName(TEXT("test-build")), 0.0, 30.0f, 3));

	FTricityResidencyObservation MissingLayer;
	MissingLayer.bAssetPresent = true;
	Tracker.ApplyObservation(FeatureId, MissingLayer, 0.1, Generation);
	TestEqual(TEXT("Missing layer stays requested"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::Requested);
	TestEqual(TEXT("Missing layer diagnostic"), Tracker.GetDiagnostic(FeatureId).ToString(), TricityWorldDiag::MissingLayer().ToString());
	TestFalse(TEXT("Missing layer does not admit traversal"), Tracker.IsTraversalAdmitted(FeatureId));

	FTricityResidencyObservation MissingCells;
	MissingCells.bLayerPresent = true;
	MissingCells.bLayerLoaded = true;
	MissingCells.bAssetPresent = true;
	Tracker.ApplyObservation(FeatureId, MissingCells, 0.2, Generation);
	TestEqual(TEXT("Missing cells are layer-loaded only"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::LayerLoaded);
	TestFalse(TEXT("Missing cells do not admit traversal"), Tracker.IsTraversalAdmitted(FeatureId));

	FTricityResidencyObservation VisualOnly = ProvenFloor(true, true);
	VisualOnly.bCollisionUsesVisualProxy = true;
	Tracker.ApplyObservation(FeatureId, VisualOnly, 0.3, Generation);
	TestEqual(TEXT("Visual proxy stays at cells"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::CellsActivated);
	TestEqual(TEXT("Proxy diagnostic"), Tracker.GetDiagnostic(FeatureId).ToString(), TricityWorldDiag::ProxyCollision().ToString());
	TestFalse(TEXT("Visual proxy does not admit traversal"), Tracker.IsTraversalAdmitted(FeatureId));
	TestFalse(TEXT("Visual proxy does not admit gameplay"), Tracker.IsGameplayAdmitted(FeatureId));

	FTricityResidencyObservation MissingAsset = ProvenFloor(true, true);
	MissingAsset.bAssetPresent = false;
	Tracker.ApplyObservation(FeatureId, MissingAsset, 0.4, Generation);
	TestEqual(TEXT("Missing asset holds"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::SafeHold);
	TestFalse(TEXT("Missing asset does not admit"), Tracker.IsGameplayAdmitted(FeatureId));
	Tracker.ApplyObservation(FeatureId, ProvenFloor(true, true), 0.5, Generation);
	TestEqual(TEXT("Missing asset stays held until a new request"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::SafeHold);

	const FTricityResidencyObservation NoProbe = MakeTricityObservationFromReadiness(ETricityReadinessFailure::None, false, false);
	TestTrue(TEXT("Cells can be ready without a probe"), NoProbe.bCellsActivated);
	TestFalse(TEXT("No probe does not prove collision"), NoProbe.bCollisionProven);
	const FTricityResidencyObservation ProbeFailed = MakeTricityObservationFromReadiness(ETricityReadinessFailure::CollisionProbeFailed, true, false);
	TestTrue(TEXT("Failed probe still saw cells"), ProbeFailed.bCellsActivated);
	TestFalse(TEXT("Failed probe is not collision"), ProbeFailed.bCollisionProven);
	const FTricityResidencyObservation MissingLayerMapped = MakeTricityObservationFromReadiness(ETricityReadinessFailure::MissingDataLayer, true, false);
	TestFalse(TEXT("Missing data layer stays closed"), MissingLayerMapped.bLayerPresent);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTricityResidencyLifecycleTest, "Tricity.WorldRuntime.TimeoutCancelAndRecovery", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityResidencyLifecycleTest::RunTest(const FString& Parameters)
{
	const FName FeatureId(TEXT("MOH-SEC82A-ROAD-LIFE"));
	FTricityResidencyTracker Tracker;
	const uint64 Generation = Tracker.GetLiveGeneration();
	TestTrue(TEXT("Request accepted"), Tracker.Request(FeatureId, FName(TEXT("test-build")), 0.0, 5.0f, 2));

	FTricityResidencyObservation Waiting;
	Waiting.bAssetPresent = true;
	Tracker.ApplyObservation(FeatureId, Waiting, 1.0, Generation);
	TestEqual(TEXT("Inside the window stays requested"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::Requested);
	TestEqual(TEXT("First try"), Tracker.GetAttempt(FeatureId), 0);

	TestTrue(TEXT("Timeout retries"), Tracker.ApplyObservation(FeatureId, Waiting, 6.0, Generation));
	TestEqual(TEXT("Retry diagnostic"), Tracker.GetDiagnostic(FeatureId).ToString(), TricityWorldDiag::TimeoutRetry().ToString());
	TestEqual(TEXT("Second try"), Tracker.GetAttempt(FeatureId), 1);
	TestFalse(TEXT("Retry does not release yet"), Tracker.IsDemandReleased(FeatureId));

	TestTrue(TEXT("Exhausted timeout holds"), Tracker.ApplyObservation(FeatureId, Waiting, 12.0, Generation));
	TestEqual(TEXT("Hold phase"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::SafeHold);
	TestEqual(TEXT("Hold diagnostic"), Tracker.GetDiagnostic(FeatureId).ToString(), TricityWorldDiag::TimeoutHold().ToString());
	TestTrue(TEXT("Exhausted timeout releases demand"), Tracker.IsDemandReleased(FeatureId));
	Tracker.ApplyObservation(FeatureId, ProvenFloor(true, false), 12.1, Generation);
	TestEqual(TEXT("Hold waits for a new request"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::SafeHold);

	TestTrue(TEXT("New request after hold"), Tracker.Request(FeatureId, FName(TEXT("test-build")), 20.0, 30.0f, 2));
	Tracker.ApplyObservation(FeatureId, ProvenFloor(false, true), 20.1, Generation);
	TestEqual(TEXT("Collision without gameplay stays collision-ready"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::CollisionReady);
	TestTrue(TEXT("Traversal admitted"), Tracker.IsTraversalAdmitted(FeatureId));
	TestFalse(TEXT("Gameplay still closed"), Tracker.IsGameplayAdmitted(FeatureId));
	TestFalse(TEXT("Early visual flag does not mark visible"), Tracker.Find(FeatureId)->bVisible);

	Tracker.ApplyObservation(FeatureId, ProvenFloor(true, true), 20.2, Generation);
	TestEqual(TEXT("Shown after gameplay"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::Visible);
	TestTrue(TEXT("Gameplay admitted"), Tracker.IsGameplayAdmitted(FeatureId));

	FTricityResidencyObservation Lost = ProvenFloor(true, true);
	Lost.bCollisionProven = false;
	Tracker.ApplyObservation(FeatureId, Lost, 21.0, Generation);
	TestEqual(TEXT("Lost floor holds"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::SafeHold);
	TestFalse(TEXT("Lost floor is not admitted"), Tracker.IsTraversalAdmitted(FeatureId));
	Tracker.ApplyObservation(FeatureId, ProvenFloor(true, false), 21.2, Generation);
	TestEqual(TEXT("Recoverable hold returns when the floor is proven"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::GameplayReady);

	TestTrue(TEXT("Cancel"), Tracker.Cancel(FeatureId));
	TestEqual(TEXT("Cancelled"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::Cancelled);
	TestTrue(TEXT("Cancel releases demand"), Tracker.IsDemandReleased(FeatureId));
	Tracker.ApplyObservation(FeatureId, ProvenFloor(true, true), 22.0, Generation);
	TestEqual(TEXT("Cancelled stays cancelled"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::Cancelled);

	const uint64 StaleGeneration = Tracker.GetLiveGeneration();
	TestTrue(TEXT("Request for stale callback"), Tracker.Request(FeatureId, FName(TEXT("test-build")), 30.0, 30.0f, 2));
	Tracker.InvalidateCallbacks();
	TestFalse(TEXT("Stale callback rejected"), Tracker.ApplyObservation(FeatureId, ProvenFloor(true, true), 30.1, StaleGeneration));
	TestEqual(TEXT("Stale callback does not admit"), (int32)Tracker.GetPhase(FeatureId), (int32)ETricityResidencyPhase::Requested);
	TestTrue(TEXT("Live callback accepted"), Tracker.ApplyObservation(FeatureId, ProvenFloor(true, false), 30.2, Tracker.GetLiveGeneration()));
	TestTrue(TEXT("Live callback admits gameplay"), Tracker.IsGameplayAdmitted(FeatureId));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTricityFeatureRegistryTest, "Tricity.WorldRuntime.RegistryIsolationAndIdentity", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityFeatureRegistryTest::RunTest(const FString& Parameters)
{
	FTricityFeatureRegistry First;
	FTricityFeatureRegistry Second;
	FName Rejection = NAME_None;

	FTricityFeatureRecord Record;
	Record.FeatureId = FName(TEXT("MOH-SEC82A-ROAD-1229286550"));
	Record.Kind = ETricityFeatureKind::Road;
	Record.OwnerId = FName(TEXT("roads"));
	TestTrue(TEXT("Stable id registers"), First.Register(Record, Rejection));

	FTricityFeatureRecord Resolved;
	TestTrue(TEXT("Owning registry resolves it"), First.Resolve(Record.FeatureId, Resolved));
	TestFalse(TEXT("Other registry does not see it"), Second.Resolve(Record.FeatureId, Resolved));
	TestFalse(TEXT("Duplicate rejected"), First.Register(Record, Rejection));
	TestEqual(TEXT("Duplicate diagnostic"), Rejection.ToString(), TricityWorldDiag::IdDuplicate().ToString());

	auto Rejects = [this](FTricityFeatureRegistry& Registry, const TCHAR* Id, const FName& Expected)
	{
		FTricityFeatureRecord Bad;
		Bad.FeatureId = FName(Id);
		Bad.Kind = ETricityFeatureKind::Sector;
		FName Reason = NAME_None;
		TestFalse(FString::Printf(TEXT("Rejected %s"), Id), Registry.Register(Bad, Reason));
		TestEqual(FString::Printf(TEXT("Reason %s"), Id), Reason.ToString(), Expected.ToString());
	};
	Rejects(First, TEXT("12"), TricityWorldDiag::IdCell());
	Rejects(First, TEXT("Cell_12"), TricityWorldDiag::IdCell());
	Rejects(First, TEXT("MainGrid"), TricityWorldDiag::IdCell());
	Rejects(First, TEXT("BP_House_C"), TricityWorldDiag::IdLabel());
	Rejects(First, TEXT("SM_Wall_UAID_123"), TricityWorldDiag::IdLabel());
	Rejects(First, TEXT("/Game/Tricity_UT/Maps/Master"), TricityWorldDiag::IdLabel());

	FName EmptyReason = NAME_None;
	TestFalse(TEXT("Empty id rejected"), FTricityFeatureRegistry::IsAcceptableId(NAME_None, EmptyReason));
	TestEqual(TEXT("Empty diagnostic"), EmptyReason.ToString(), TricityWorldDiag::IdEmpty().ToString());
	TestEqual(TEXT("Only the valid record is stored"), First.Num(), 1);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTricityPredictiveUTurnTest, "Tricity.WorldRuntime.PredictiveUTurnReleasesDemand", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityPredictiveUTurnTest::RunTest(const FString& Parameters)
{
	FTricityPredictiveDemandInput Forward;
	Forward.bHasTargetGrids = true;
	Forward.Velocity = FVector(1000.0f, 0.0f, 0.0f);
	const FTricityPredictiveDemandResult Active = EvaluateTricityPredictiveDemand(Forward);
	TestTrue(TEXT("Forward demand active"), Active.bActive);
	TestFalse(TEXT("First demand is not a release"), Active.bReleasedObsolete);
	TestEqual(TEXT("Lead uses speed and lookahead"), Active.LeadCm, 4000.0f);

	FTricityPredictiveDemandInput Reverse = Forward;
	Reverse.bHadActiveDemand = true;
	Reverse.PreviousForward = Active.Forward;
	Reverse.Velocity = FVector(-1000.0f, 0.0f, 0.0f);
	const FTricityPredictiveDemandResult Released = EvaluateTricityPredictiveDemand(Reverse);
	TestFalse(TEXT("U-turn does not keep the old demand"), Released.bActive);
	TestTrue(TEXT("U-turn releases the obsolete demand"), Released.bReleasedObsolete);

	FTricityPredictiveDemandInput Slow = Forward;
	Slow.bHadActiveDemand = true;
	Slow.PreviousForward = Active.Forward;
	Slow.Velocity = FVector(50.0f, 0.0f, 0.0f);
	const FTricityPredictiveDemandResult Stopped = EvaluateTricityPredictiveDemand(Slow);
	TestFalse(TEXT("Below the speed floor is inactive"), Stopped.bActive);
	TestTrue(TEXT("Stopping releases the demand"), Stopped.bReleasedObsolete);

	FTricityPredictiveDemandInput NoGrids = Forward;
	NoGrids.bHasTargetGrids = false;
	NoGrids.bHadActiveDemand = true;
	const FTricityPredictiveDemandResult Ungridded = EvaluateTricityPredictiveDemand(NoGrids);
	TestFalse(TEXT("Missing target grids stay inactive"), Ungridded.bActive);
	TestTrue(TEXT("Missing target grids release the demand"), Ungridded.bReleasedObsolete);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTricityFloorHitTest, "Tricity.WorldRuntime.FloorHitRejectsProxyAndLandscape", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityFloorHitTest::RunTest(const FString& Parameters)
{
	FTricityCollisionProbe Probe;
	Probe.bRejectLandscape = true;
	Probe.bRejectVisualProxy = true;
	Probe.MaxDropCm = 430.0f;
	Probe.MaxSlopeDegrees = 25.0f;
	Probe.RequiredActorTag = FName(TEXT("MOH-SEC82A-ROAD-1229286550"));

	const FTricityFloorClassification Road = ClassifyTricityFloorHit(Probe, true, false, false, true, true, 90.0f, 4.0f);
	TestTrue(TEXT("Tagged road within grade is a floor"), Road.bAccept);

	const FTricityFloorClassification Landscape = ClassifyTricityFloorHit(Probe, true, true, false, true, true, 90.0f, 2.0f);
	TestFalse(TEXT("Landscape under the sample is not a floor"), Landscape.bAccept);
	TestEqual(TEXT("Landscape stays a collision failure"), (int32)Landscape.Failure, (int32)ETricityReadinessFailure::CollisionProbeFailed);

	const FTricityFloorClassification Proxy = ClassifyTricityFloorHit(Probe, true, false, true, true, true, 90.0f, 2.0f);
	TestFalse(TEXT("HLOD proxy is not a floor"), Proxy.bAccept);
	TestEqual(TEXT("Proxy has its own failure"), (int32)Proxy.Failure, (int32)ETricityReadinessFailure::VisualProxyHit);

	const FTricityFloorClassification Steep = ClassifyTricityFloorHit(Probe, true, false, false, true, true, 90.0f, 40.0f);
	TestFalse(TEXT("Steep grade is not a road"), Steep.bAccept);

	const FTricityFloorClassification Far = ClassifyTricityFloorHit(Probe, true, false, false, true, true, 900.0f, 2.0f);
	TestFalse(TEXT("A hit far below the sample is not the deck"), Far.bAccept);

	const FTricityFloorClassification Untagged = ClassifyTricityFloorHit(Probe, true, false, false, false, true, 90.0f, 2.0f);
	TestFalse(TEXT("Missing road tag is not the registered floor"), Untagged.bAccept);

	FTricityCollisionProbe Bare;
	const FTricityFloorClassification NoIdentity = ClassifyTricityFloorHit(Bare, true, false, false, true, true, 10.0f, 0.0f);
	TestFalse(TEXT("A probe with no floor rule fails closed"), NoIdentity.bAccept);

	const FTricityResidencyObservation ProxyObservation = MakeTricityObservationFromReadiness(ETricityReadinessFailure::VisualProxyHit, true, false);
	TestTrue(TEXT("Proxy hit still saw the cells"), ProxyObservation.bCellsActivated);
	TestTrue(TEXT("Proxy hit is marked visual"), ProxyObservation.bCollisionUsesVisualProxy);
	TestFalse(TEXT("Proxy hit does not prove collision"), ProxyObservation.bCollisionProven);

	return true;
}

#endif
