// Pure-logic tests (no world): run with -ExecCmds="Automation RunTests TricityInteriorV3" (needs the user's OK, doc 01 §11 R1).

#include "Misc/AutomationTest.h"
#include "TricityBuildingConfig.h"
#include "TricityFloorPolicy.h"
#include "TricityInteriorV3Types.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace TricityInteriorV3Tests
{
	constexpr EAutomationTestFlags::Type Flags = static_cast<EAutomationTestFlags::Type>(EAutomationTestFlags::ApplicationContextMask | EAutomationTestFlags::EngineFilter);

	const TCHAR* PilotJson = TEXT(R"JSON(
{
  "schema": "tricity-building-config-v1",
  "buildingId": "TEST_TOWER",
  "revision": 1,
  "interiorMode": "Hybrid",
  "shellKind": "ProxyFill",
  "world": { "locationCm": [1000, 2000, 300], "yawDeg": 90 },
  "floors": 4,
  "floorHeightCm": 320,
  "groundFloorZCm": 0,
  "footprintLocalCm": { "min": [-1500, -1500, 0], "max": [1500, 1500, 1400] },
  "templates": [
    {
      "templateId": "APT_A",
      "revision": 2,
      "level": "/Game/Test/L_APT_A.L_APT_A",
      "boundsLocalCm": { "min": [0, 0, 0], "max": [1200, 900, 300] },
      "entryPointLocalCm": [200, 200, 0],
      "openings": [
        { "openingId": "BAL", "type": "Balcony", "centerLocalCm": [600, 1050, 150], "extentCm": [500, 150, 150] },
        { "openingId": "DOOR", "type": "Entrance", "centerLocalCm": [100, 450, 150], "extentCm": [60, 90, 120] }
      ]
    }
  ],
  "units": [
    { "slotId": "A", "templateId": "APT_A", "firstFloor": 1, "lastFloor": 3, "locationLocalCm": [-1300, -1300, 0], "yawDeg": 0 },
    { "slotId": "B", "templateId": "APT_A", "firstFloor": 1, "lastFloor": 3, "locationLocalCm": [100, -1300, 0], "yawDeg": 0 }
  ],
  "streaming": { "maxPreparedUnits": 3, "nearbyDetailedFloors": 1, "prepareRadiusCm": 3000 }
}
)JSON");

	bool ParsePilot(FTricityBuildingSpec& Spec, TMap<FName, FTricityUnitTemplateSpec>& Templates, FTricityConfigIssues& Issues)
	{
		const bool bOk = FTricityBuildingConfigIO::ParseBuilding(PilotJson, Spec, Issues);
		FTricityBuildingConfigIO::MergeTemplates(Spec, {}, Templates);
		return bOk;
	}
}

using namespace TricityInteriorV3Tests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTIV3MappingRoundTrip, "TricityInteriorV3.Mapping.RoundTrip", Flags)
bool FTIV3MappingRoundTrip::RunTest(const FString&)
{
	const FTransform Remote(FRotator(0.f, 0.f, 0.f), FVector(0.f, 200000.f, 0.f));
	const FTransform Physical(FRotator(0.f, 143.f, 0.f), FVector(26059.f, -66510.f, 4160.f));
	const FTransform Pose(FRotator(0.f, 20.f, 0.f), FVector(824.f, 200700.f, 96.f));

	const FTransform Mapped = FTricitySpatialMapping::MapPose(Pose, Remote, Physical);
	const FTransform Back = FTricitySpatialMapping::MapPose(Mapped, Physical, Remote);
	TestTrue(TEXT("position round trip"), Back.GetLocation().Equals(Pose.GetLocation(), 0.01));
	TestTrue(TEXT("rotation round trip"), Back.GetRotation().Equals(Pose.GetRotation(), 1e-4));

	// Local position is preserved: the pawn stands at the same spot of the unit.
	TestTrue(TEXT("same local point"), Remote.InverseTransformPosition(Pose.GetLocation()).Equals(Physical.InverseTransformPosition(Mapped.GetLocation()), 0.01));
	TestTrue(TEXT("MapPosition = MapPose"), FTricitySpatialMapping::MapPosition(Pose.GetLocation(), Remote, Physical).Equals(Mapped.GetLocation(), 0.01));

	// Velocity and control yaw turn by the frame delta (143 deg); vertical speed is kept.
	const FVector V = FTricitySpatialMapping::MapDirection(FVector(300.f, 0.f, -50.f), Remote, Physical);
	TestTrue(TEXT("speed kept"), FMath::IsNearlyEqual(V.Size(), FVector(300.f, 0.f, -50.f).Size(), 0.01));
	TestTrue(TEXT("vertical kept"), FMath::IsNearlyEqual(V.Z, -50.f, 0.01));
	const FRotator C = FTricitySpatialMapping::MapRotation(FRotator(-15.f, 10.f, 0.f), Remote, Physical);
	TestTrue(TEXT("control yaw +143"), FMath::IsNearlyEqual(FRotator::NormalizeAxis(C.Yaw), FRotator::NormalizeAxis(153.f), 0.01));
	TestTrue(TEXT("control pitch kept"), FMath::IsNearlyEqual(C.Pitch, -15.f, 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTIV3MappingValidate, "TricityInteriorV3.Mapping.Validate", Flags)
bool FTIV3MappingValidate::RunTest(const FString&)
{
	const FTransform A(FRotator(0.f, 30.f, 0.f), FVector(1.f, 2.f, 3.f));
	const FName T(TEXT("APT_A"));
	TestTrue(TEXT("valid"), FTricitySpatialMapping::Validate(A, FTransform::Identity, T, T, 1, 1).bValid);
	TestFalse(TEXT("template mismatch"), FTricitySpatialMapping::Validate(A, A, T, FName(TEXT("APT_B")), 1, 1).bValid);
	TestFalse(TEXT("revision mismatch"), FTricitySpatialMapping::Validate(A, A, T, T, 1, 2).bValid);
	FTransform Scaled = A;
	Scaled.SetScale3D(FVector(1.01f, 1.f, 1.f));
	TestFalse(TEXT("non-unit scale"), FTricitySpatialMapping::Validate(A, Scaled, T, T, 1, 1).bValid);
	FTransform Mirrored = A;
	Mirrored.SetScale3D(FVector(-1.f, 1.f, 1.f));
	TestFalse(TEXT("mirrored"), FTricitySpatialMapping::Validate(A, Mirrored, T, T, 1, 1).bValid);
	const FTransform Tilted(FRotator(5.f, 0.f, 0.f), FVector::ZeroVector);
	TestFalse(TEXT("pitched"), FTricitySpatialMapping::Validate(A, Tilted, T, T, 1, 1).bValid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTIV3FloorMath, "TricityInteriorV3.FloorMath", Flags)
bool FTIV3FloorMath::RunTest(const FString&)
{
	FTricityBuildingSpec Spec;
	Spec.Floors = 24;
	Spec.FloorHeightCm = 320.f;
	TestEqual(TEXT("z 0"), FTricityFloorMath::FloorAt(Spec, 0.f), 0);
	TestEqual(TEXT("z 319"), FTricityFloorMath::FloorAt(Spec, 319.f), 0);
	TestEqual(TEXT("z 320"), FTricityFloorMath::FloorAt(Spec, 320.f), 1);
	TestEqual(TEXT("roof clamps"), FTricityFloorMath::FloorAt(Spec, 99999.f), 23);
	TestEqual(TEXT("deep below"), FTricityFloorMath::FloorAt(Spec, -500.f), -1);
	TestEqual(TEXT("hysteresis keeps"), FTricityFloorMath::FloorAtWithHysteresis(Spec, 330.f, 0, 60.f), 0);
	TestEqual(TEXT("hysteresis leaves"), FTricityFloorMath::FloorAtWithHysteresis(Spec, 400.f, 0, 60.f), 1);

	FTricityFloorOverride Lobby;
	Lobby.Floor = 1;
	Lobby.ZCm = 500.f; // double-height lobby
	Spec.FloorZOverrides.Add(Lobby);
	TestEqual(TEXT("override base"), FTricityFloorMath::FloorBaseZ(Spec, 1), 500.f);
	TestEqual(TEXT("lobby still floor 0"), FTricityFloorMath::FloorAt(Spec, 450.f), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTIV3Ledger, "TricityInteriorV3.HoldLedger", Flags)
bool FTIV3Ledger::RunTest(const FString&)
{
	FTricityHoldLedger L;
	const FName K(TEXT("B/U/P"));
	TestTrue(TEXT("first add"), L.Add(K, TEXT("occ")));
	TestFalse(TEXT("second add"), L.Add(K, TEXT("xfer")));
	TestFalse(TEXT("still held"), L.Remove(K, TEXT("occ")));
	TestTrue(TEXT("held"), L.IsHeld(K));
	TestEqual(TEXT("reason sweep frees"), L.RemoveReason(TEXT("xfer")), 1);
	TestFalse(TEXT("free"), L.IsHeld(K));
	TestFalse(TEXT("unknown remove"), L.Remove(K, TEXT("x")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTIV3StateTable, "TricityInteriorV3.StateTable", Flags)
bool FTIV3StateTable::RunTest(const FString&)
{
	using S = ETricityTransitionState;
	using TricityInteriorV3::IsTransitionAllowed;
	TestTrue(TEXT("remote -> preparing"), IsTransitionAllowed(S::RemoteInterior, S::Preparing));
	TestTrue(TEXT("preparing -> awaiting"), IsTransitionAllowed(S::Preparing, S::AwaitingDestination));
	TestTrue(TEXT("awaiting -> validating"), IsTransitionAllowed(S::AwaitingDestination, S::Validating));
	TestTrue(TEXT("validating -> transferring"), IsTransitionAllowed(S::Validating, S::Transferring));
	TestTrue(TEXT("transferring -> physical"), IsTransitionAllowed(S::Transferring, S::PhysicalInterior));
	TestTrue(TEXT("cancel -> remote"), IsTransitionAllowed(S::AwaitingDestination, S::RemoteInterior));
	TestTrue(TEXT("balcony -> airborne"), IsTransitionAllowed(S::Balcony, S::Airborne));
	TestTrue(TEXT("airborne -> exterior"), IsTransitionAllowed(S::Airborne, S::Exterior));
	TestFalse(TEXT("remote -> balcony never"), IsTransitionAllowed(S::RemoteInterior, S::Balcony));
	TestFalse(TEXT("remote -> airborne never"), IsTransitionAllowed(S::RemoteInterior, S::Airborne));
	TestFalse(TEXT("no recovery inside the atomic transfer"), IsTransitionAllowed(S::Transferring, S::Recovering));
	TestFalse(TEXT("no skipping validation"), IsTransitionAllowed(S::AwaitingDestination, S::Transferring));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTIV3ConfigParse, "TricityInteriorV3.Config.Parse", Flags)
bool FTIV3ConfigParse::RunTest(const FString&)
{
	FTricityBuildingSpec Spec;
	TMap<FName, FTricityUnitTemplateSpec> Templates;
	FTricityConfigIssues Issues;
	TestTrue(TEXT("parses"), ParsePilot(Spec, Templates, Issues));
	FTricityBuildingConfigIO::Validate(Spec, Templates, Issues);
	TestEqual(TEXT("no errors"), Issues.Errors.Num(), 0);
	if (Issues.HasErrors()) { AddInfo(Issues.ToString()); }
	TestEqual(TEXT("floors"), Spec.Floors, 4);
	TestTrue(TEXT("placement"), Spec.bHasWorldPlacement);
	TestEqual(TEXT("template revision"), Templates.FindChecked(TEXT("APT_A")).Revision, 2);
	TestEqual(TEXT("openings"), Templates.FindChecked(TEXT("APT_A")).Openings.Num(), 2);

	TArray<FTricityResolvedUnit> Units;
	const FTransform World(FRotator(0.f, 90.f, 0.f), FVector(1000.f, 2000.f, 300.f));
	FTricityBuildingConfigIO::ResolveUnits(Spec, Templates, World, Units);
	TestEqual(TEXT("2 slots x 3 floors"), Units.Num(), 6);
	TestTrue(TEXT("unit id"), Units[0].UnitId == FName(TEXT("A_F01")));
	TestTrue(TEXT("floor 1 at 320 cm"), FMath::IsNearlyEqual(Units[0].InBuilding.GetLocation().Z, 320.f, 0.01f));
	TestTrue(TEXT("world z = 300 + 320"), FMath::IsNearlyEqual(Units[0].PhysicalWorld.GetLocation().Z, 620.f, 0.01f));

	// A Closed shell cannot host Mode C.
	FTricityBuildingSpec Closed = Spec;
	Closed.ShellKind = ETricityShellKind::Closed;
	FTricityConfigIssues ClosedIssues;
	FTricityBuildingConfigIO::Validate(Closed, Templates, ClosedIssues);
	TestTrue(TEXT("closed shell refused"), ClosedIssues.HasErrors());

	// Two units in the same place on one floor overlap.
	FTricityBuildingSpec Overlap = Spec;
	Overlap.Units[1].LocationLocalCm = Overlap.Units[0].LocationLocalCm + FVector(100.f, 0.f, 0.f);
	FTricityConfigIssues OverlapIssues;
	FTricityBuildingConfigIO::Validate(Overlap, Templates, OverlapIssues);
	TestTrue(TEXT("overlap refused"), OverlapIssues.HasErrors());

	FTricityBuildingSpec Bad;
	FTricityConfigIssues BadIssues;
	TestFalse(TEXT("wrong schema refused"), FTricityBuildingConfigIO::ParseBuilding(TEXT("{\"schema\":\"x\"}"), Bad, BadIssues));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTIV3FloorPolicy, "TricityInteriorV3.FloorPolicy", Flags)
bool FTIV3FloorPolicy::RunTest(const FString&)
{
	FTricityResolvedBuilding Building;
	FTricityConfigIssues Issues;
	ParsePilot(Building.Spec, Building.Templates, Issues);
	FTricityBuildingConfigIO::ResolveUnits(Building.Spec, Building.Templates, FTransform::Identity, Building.Units);

	FTricityFloorPolicyInput Input;
	Input.ViewerInBuilding = FVector(-700.f, -900.f, 2 * 320.f + 100.f); // inside unit A on floor 2
	Input.MaxPrepared = 3;
	Input.NearbyFloors = 1;
	FTricityFloorPolicyResult R = FTricityFloorPolicy::Select(Building, Input);
	TestTrue(TEXT("inside footprint"), R.bInsideFootprint);
	TestEqual(TEXT("floor 2"), R.CurrentFloor, 2);
	TestTrue(TEXT("nearest first"), R.Prepared.Num() > 0 && R.Prepared[0] == FName(TEXT("A_F02")));
	TestTrue(TEXT("budget"), R.Prepared.Num() <= 3);

	Input.ActiveUnits.Add(TEXT("A_F02"));
	R = FTricityFloorPolicy::Select(Building, Input);
	TestFalse(TEXT("active unit not double-counted"), R.Prepared.Contains(FName(TEXT("A_F02"))));

	Input.bUnderPressure = true;
	TestEqual(TEXT("pressure drops prepared"), FTricityFloorPolicy::Select(Building, Input).Prepared.Num(), 0);

	Input.bUnderPressure = false;
	Input.ViewerInBuilding = FVector(50000.f, 0.f, 0.f);
	R = FTricityFloorPolicy::Select(Building, Input);
	TestFalse(TEXT("street viewer outside"), R.bInsideFootprint);
	TestEqual(TEXT("nothing prepared from the street"), R.Prepared.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTIV3Openings, "TricityInteriorV3.Openings", Flags)
bool FTIV3Openings::RunTest(const FString&)
{
	FTricityOpeningSpec O;
	O.Type = ETricityOpeningType::Balcony;
	O.CenterLocalCm = FVector(100.f, 0.f, 0.f);
	O.ExtentCm = FVector(200.f, 50.f, 100.f);
	O.YawDeg = 90.f;
	TestTrue(TEXT("rotated box contains"), TricityInteriorV3::IsInsideOpening(O, FVector(100.f, 180.f, 0.f)));
	TestFalse(TEXT("rotated box excludes"), TricityInteriorV3::IsInsideOpening(O, FVector(280.f, 0.f, 0.f)));
	TestTrue(TEXT("balcony is exterior"), TricityInteriorV3::IsTraversableExterior(O));
	O.Type = ETricityOpeningType::OpenableWindow;
	TestFalse(TEXT("window not traversable by default"), TricityInteriorV3::IsTraversableExterior(O));
	TestTrue(TEXT("lift door is a seam"), TricityInteriorV3::IsSeam(ETricityOpeningType::LiftDoor));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTIV3FallMath, "TricityInteriorV3.FallMath", Flags)
bool FTIV3FallMath::RunTest(const FString&)
{
	const float T = FTricityFallMath::TimeToFall(10000.f, 0.f, -980.f);
	TestTrue(TEXT("100 m from rest ~4.52 s"), FMath::IsNearlyEqual(T, 4.518f, 0.01f));
	FVector Centre;
	float Radius = 0.f;
	FTricityFallMath::LandingReservation(FVector(0.f, 0.f, 10000.f), FVector(600.f, 0.f, 0.f), 0.f, -980.f, 6000.f, Centre, Radius);
	TestTrue(TEXT("centre halfway along drift"), FMath::IsNearlyEqual(Centre.X, 600.f * T * 0.5f, 1.f));
	TestTrue(TEXT("radius covers both ends"), Radius >= 6000.f + 600.f * T * 0.5f);
	return true;
}

#endif
