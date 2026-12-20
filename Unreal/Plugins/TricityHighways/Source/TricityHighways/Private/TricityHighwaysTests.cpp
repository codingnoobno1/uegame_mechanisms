#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "TricityCorridorPackage.h"
#include "TricityHighwaySpatialQuery.h"
#include "TricityHighwaysSettings.h"
#include "TricityHighwayTypes.h"
#include "TricityMapDataSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace TricityHighwayTestUtil
{
	/** Build a deterministic 6 km synthetic corridor package with RLOD0/1 (100 m), RLOD2 (500 m), RLOD3 (2 km) & RLOD4 (horizon). */
	UTricityCorridorPackage* MakeSyntheticCorridor(FName CorridorId, float LengthM = 6000.0f)
	{
		UTricityCorridorPackage* Pkg = NewObject<UTricityCorridorPackage>(GetTransientPackage());
		Pkg->CorridorId = CorridorId;
		Pkg->DisplayName = CorridorId.ToString();
		Pkg->PackageVersion = TEXT("test-v1");
		Pkg->bExtendPlayableBounds = true;
		Pkg->PlayableBoundsMinEnuM = FVector2D(-500.0, -500.0);
		Pkg->PlayableBoundsMaxEnuM = FVector2D(LengthM + 500.0, 500.0);

		FTricityCarriagewayTrack Track;
		Track.CarriagewayId = FName(TEXT("CW_NB"));
		Track.DisplayName = TEXT("Main NB");
		Track.PartKind = ETricityHighwayPartKind::MainCarriageway;
		Track.bOneWay = true;
		Track.bDrivable = true;
		Track.LaneCount = 2;
		Track.SpeedLimitKph = 100.0f;
		Track.LengthM = LengthM;
		Track.Bounds = FBox(FVector(0.0, -1500.0, -200.0), FVector(LengthM * 100.0, 1500.0, 600.0));
		for (float s = 0.0f; s <= LengthM + 0.1f; s += 50.0f)
		{
			FTricityCarriagewayStation St;
			St.ChainageM = FMath::Min(s, LengthM);
			St.PositionWorldCm = FVector(St.ChainageM * 100.0, 0.0, 0.0);
			St.Tangent = FVector(1.0, 0.0, 0.0);
			St.SpeedLimitKph = 100.0f;
			St.HalfWidthM = 6.0f;
			Track.Stations.Add(St);
		}
		Pkg->Carriageways.Add(Track);

		const FSoftObjectPath DummyCol(TEXT("/Engine/BasicShapes/Cube.Cube"));
		const FSoftObjectPath DummyVis(TEXT("/Engine/BasicShapes/Plane.Plane"));

		// 100 m gameplay chunks (RLOD0/1 + Collision)
		for (float s = 0.0f; s < LengthM; s += 100.0f)
		{
			FTricityCorridorChunkRecord C;
			C.ChunkId = FName(*FString::Printf(TEXT("%s_C%03d"), *CorridorId.ToString(), FMath::RoundToInt(s / 100.0f)));
			C.CarriagewayId = Track.CarriagewayId;
			C.PartKind = ETricityHighwayPartKind::MainCarriageway;
			C.ChunkTier = ETricityRoadLOD::RLOD0;
			C.StartChainageM = s;
			C.EndChainageM = FMath::Min(s + 100.0f, LengthM);
			C.WorldOriginCm = FVector(s * 100.0, 0.0, 0.0);
			C.ForwardTangent = FVector(1.0, 0.0, 0.0);
			C.Bounds = FBox(FVector(s * 100.0, -1200.0, -100.0), FVector(C.EndChainageM * 100.0, 1200.0, 300.0));
			C.CollisionMesh = TSoftObjectPtr<UStaticMesh>(DummyCol);
			C.VisualMeshRLOD0 = TSoftObjectPtr<UStaticMesh>(DummyVis);
			C.VisualMeshRLOD1 = TSoftObjectPtr<UStaticMesh>(DummyVis);
			Pkg->Chunks.Add(C);
		}

		// 500 m merged RLOD2 chunks
		for (float s = 0.0f; s < LengthM; s += 500.0f)
		{
			FTricityCorridorChunkRecord C;
			C.ChunkId = FName(*FString::Printf(TEXT("%s_R2_%02d"), *CorridorId.ToString(), FMath::RoundToInt(s / 500.0f)));
			C.CarriagewayId = Track.CarriagewayId;
			C.ChunkTier = ETricityRoadLOD::RLOD2;
			C.StartChainageM = s;
			C.EndChainageM = FMath::Min(s + 500.0f, LengthM);
			C.WorldOriginCm = FVector(s * 100.0, 0.0, 0.0);
			C.Bounds = FBox(FVector(s * 100.0, -1200.0, -100.0), FVector(C.EndChainageM * 100.0, 1200.0, 300.0));
			C.MergedDistanceVisualMesh = TSoftObjectPtr<UStaticMesh>(DummyVis);
			Pkg->Chunks.Add(C);
		}

		// 2000 m merged RLOD3 chunks
		for (float s = 0.0f; s < LengthM; s += 2000.0f)
		{
			FTricityCorridorChunkRecord C;
			C.ChunkId = FName(*FString::Printf(TEXT("%s_R3_%02d"), *CorridorId.ToString(), FMath::RoundToInt(s / 2000.0f)));
			C.CarriagewayId = Track.CarriagewayId;
			C.ChunkTier = ETricityRoadLOD::RLOD3;
			C.StartChainageM = s;
			C.EndChainageM = FMath::Min(s + 2000.0f, LengthM);
			C.WorldOriginCm = FVector(s * 100.0, 0.0, 0.0);
			C.Bounds = FBox(FVector(s * 100.0, -1200.0, -100.0), FVector(C.EndChainageM * 100.0, 1200.0, 300.0));
			C.MergedDistanceVisualMesh = TSoftObjectPtr<UStaticMesh>(DummyVis);
			Pkg->Chunks.Add(C);
		}

		// Full corridor RLOD4 horizon ribbon
		{
			FTricityCorridorChunkRecord C;
			C.ChunkId = FName(*FString::Printf(TEXT("%s_R4_HORIZON"), *CorridorId.ToString()));
			C.CarriagewayId = Track.CarriagewayId;
			C.PartKind = ETricityHighwayPartKind::HorizonRibbon;
			C.ChunkTier = ETricityRoadLOD::RLOD4;
			C.StartChainageM = 0.0f;
			C.EndChainageM = LengthM;
			C.WorldOriginCm = FVector::ZeroVector;
			C.Bounds = FBox(FVector(0.0, -1200.0, -100.0), FVector(LengthM * 100.0, 1200.0, 300.0));
			C.MergedDistanceVisualMesh = TSoftObjectPtr<UStaticMesh>(DummyVis);
			Pkg->Chunks.Add(C);
		}

		Pkg->CorridorBounds = Track.Bounds;
		return Pkg;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricityHighwayPackageValidationTest,
	"Tricity.Highways.PackageValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityHighwayPackageValidationTest::RunTest(const FString& Parameters)
{
	UTricityCorridorPackage* Good = TricityHighwayTestUtil::MakeSyntheticCorridor(FName(TEXT("HWY_TEST_GOOD")), 1000.0f);
	TArray<FString> Errors;
	TestTrue(TEXT("Valid synthetic corridor passes validation"), Good->ValidatePackage(Errors));
	TestEqual(TEXT("Zero validation errors"), Errors.Num(), 0);

	// Missing collision on gameplay RLOD0 chunk must fail validation
	Good->Chunks[0].CollisionMesh.Reset();
	TestFalse(TEXT("Missing collision mesh fails validation"), Good->ValidatePackage(Errors));
	TestTrue(TEXT("Error message mentions CollisionMesh"), Errors.Num() > 0 && Errors[0].Contains(TEXT("CollisionMesh")));

	// Duplicate chunk ID must fail validation
	UTricityCorridorPackage* Dup = TricityHighwayTestUtil::MakeSyntheticCorridor(FName(TEXT("HWY_TEST_DUP")), 400.0f);
	Dup->Chunks[1].ChunkId = Dup->Chunks[0].ChunkId;
	TestFalse(TEXT("Duplicate chunk id fails validation"), Dup->ValidatePackage(Errors));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricityHighwaySpeedDirectionResidencyTest,
	"Tricity.Highways.SpeedAndDirectionResidency",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityHighwaySpeedDirectionResidencyTest::RunTest(const FString& Parameters)
{
	UTricityCorridorPackage* Pkg = TricityHighwayTestUtil::MakeSyntheticCorridor(FName(TEXT("HWY_TEST_SPEED")), 6000.0f);
	FTricityHighwayStreamingPolicy Policy;
	Policy.CollisionMinAheadM = 300.0f;
	Policy.CollisionLookaheadSeconds = 8.0f;
	Policy.CollisionMaxAheadM = 1000.0f;
	Policy.CollisionBehindM = 150.0f;
	Policy.HysteresisMarginM = 35.0f;

	// Stationary source at s = 1000 m
	FTricityHighwayStreamingSource SlowSrc;
	SlowSrc.SourceId = FName(TEXT("P0"));
	SlowSrc.WorldLocationCm = FVector(100000.0, 0.0, 0.0);
	SlowSrc.VelocityCmPerSec = FVector::ZeroVector;
	SlowSrc.ForwardDir = FVector(1.0, 0.0, 0.0);

	TArray<ETricityRoadLOD> Prev;
	Prev.Init(ETricityRoadLOD::None, Pkg->Chunks.Num());
	TArray<FTricityChunkDemand> SlowDemands;
	FTricityHighwaySpatialQuery::EvaluatePackageDemand(*Pkg, { SlowSrc }, Policy, Prev, -1, SlowDemands);

	// Fast source at s = 1000 m moving +X at 120 km/h (33.33 m/s -> 300 + 8*33.33 = 566.6 m ahead!)
	FTricityHighwayStreamingSource FastSrc = SlowSrc;
	FastSrc.VelocityCmPerSec = FVector(3333.3, 0.0, 0.0);
	TArray<FTricityChunkDemand> FastDemands;
	FTricityHighwaySpatialQuery::EvaluatePackageDemand(*Pkg, { FastSrc }, Policy, Prev, -1, FastDemands);

	// Chunk at s = 1400..1500 (400..500 m ahead): NOT collision-needed when stationary (300 m), NEEDED when fast (566 m)!
	const int32 AheadIdx = 14;
	TestFalse(TEXT("Chunk 400-500m ahead not collision-requested at 0 km/h"), SlowDemands[AheadIdx].bNeedCollision);
	TestTrue(TEXT("Chunk 400-500m ahead IS collision-requested at 120 km/h"), FastDemands[AheadIdx].bNeedCollision);

	// Chunk at s = 500..600 (400..500 m behind): NOT collision-requested when moving forward!
	const int32 BehindIdx = 5;
	TestFalse(TEXT("Chunk 400-500m behind not collision-requested when moving forward"), FastDemands[BehindIdx].bNeedCollision);

	// Reverse direction (-X at 120 km/h): now BehindIdx (s=500..600) IS ahead in travel direction and requested!
	FTricityHighwayStreamingSource RevSrc = FastSrc;
	RevSrc.VelocityCmPerSec = FVector(-3333.3, 0.0, 0.0);
	RevSrc.ForwardDir = FVector(-1.0, 0.0, 0.0);
	TArray<FTricityChunkDemand> RevDemands;
	FTricityHighwaySpatialQuery::EvaluatePackageDemand(*Pkg, { RevSrc }, Policy, Prev, -1, RevDemands);
	TestTrue(TEXT("Direction-aware reverse travel requests collision at s=500-600"), RevDemands[BehindIdx].bNeedCollision);
	TestFalse(TEXT("Direction-aware reverse travel drops forward chunk s=1400-1500"), RevDemands[AheadIdx].bNeedCollision);

	// RLOD0..RLOD3 tiers present across distance bands + hysteresis check
	TestEqual(TEXT("Chunk at source is RLOD0"), (int32)SlowDemands[10].DesiredVisualRLOD, (int32)ETricityRoadLOD::RLOD0);
	TestEqual(TEXT("Chunk 350m away is RLOD1"), (int32)SlowDemands[13].DesiredVisualRLOD, (int32)ETricityRoadLOD::RLOD1);

	const ETricityRoadLOD WithoutHyst = FTricityHighwaySpatialQuery::SelectRLODForDistance(Policy.RLOD0MaxDistanceM + 15.0f, ETricityRoadLOD::None, Policy);
	const ETricityRoadLOD WithHyst = FTricityHighwaySpatialQuery::SelectRLODForDistance(Policy.RLOD0MaxDistanceM + 15.0f, ETricityRoadLOD::RLOD0, Policy);
	TestEqual(TEXT("Without hysteresis demotes to RLOD1"), (int32)WithoutHyst, (int32)ETricityRoadLOD::RLOD1);
	TestEqual(TEXT("With hysteresis holds RLOD0 within margin"), (int32)WithHyst, (int32)ETricityRoadLOD::RLOD0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricityHighwayMultiSourceUnionTest,
	"Tricity.Highways.MultiSourceMultiplayerUnion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityHighwayMultiSourceUnionTest::RunTest(const FString& Parameters)
{
	UTricityCorridorPackage* Pkg = TricityHighwayTestUtil::MakeSyntheticCorridor(FName(TEXT("HWY_TEST_MP")), 6000.0f);
	FTricityHighwayStreamingPolicy Policy;

	FTricityHighwayStreamingSource PlayerA;
	PlayerA.SourceId = FName(TEXT("PlayerA"));
	PlayerA.WorldLocationCm = FVector(50000.0, 0.0, 0.0); // s = 500 m
	PlayerA.VelocityCmPerSec = FVector(2000.0, 0.0, 0.0);

	FTricityHighwayStreamingSource PlayerB;
	PlayerB.SourceId = FName(TEXT("PlayerB"));
	PlayerB.WorldLocationCm = FVector(520000.0, 0.0, 0.0); // s = 5200 m
	PlayerB.VelocityCmPerSec = FVector(-2000.0, 0.0, 0.0);

	TArray<ETricityRoadLOD> Prev;
	Prev.Init(ETricityRoadLOD::None, Pkg->Chunks.Num());
	TArray<FTricityChunkDemand> Demands;
	FTricityHighwaySpatialQuery::EvaluatePackageDemand(*Pkg, { PlayerA, PlayerB }, Policy, Prev, -1, Demands);

	// Both players' local chunks must be collision-locked and RLOD0 simultaneously!
	TestTrue(TEXT("PlayerA chunk collision locked"), Demands[5].bNeedCollision && Demands[5].bLockCollision);
	TestEqual(TEXT("PlayerA chunk RLOD0"), (int32)Demands[5].DesiredVisualRLOD, (int32)ETricityRoadLOD::RLOD0);
	TestTrue(TEXT("PlayerB chunk collision locked"), Demands[52].bNeedCollision && Demands[52].bLockCollision);
	TestEqual(TEXT("PlayerB chunk RLOD0"), (int32)Demands[52].DesiredVisualRLOD, (int32)ETricityRoadLOD::RLOD0);
	// Midpoint s=2800m far from both players should NOT have collision loaded
	TestFalse(TEXT("Midpoint chunk 2.3km from both players has no collision demand"), Demands[28].bNeedCollision);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricityHighwaySharedNavOverlayTest,
	"Tricity.Highways.SharedNavGraphOverlay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityHighwaySharedNavOverlayTest::RunTest(const FString& Parameters)
{
	UGameInstance* GI = NewObject<UGameInstance>(GetTransientPackage());
	UTricityMapDataSubsystem* Map = NewObject<UTricityMapDataSubsystem>(GI);

	// Register Corridor 1 (0..1000 m)
	FTricityCorridorGraphOverlay Ov1;
	Ov1.OverlayId = FName(TEXT("HWY_TEST_A"));
	Ov1.DisplayName = TEXT("Test Corridor A");
	Ov1.bExtendPlayableBounds = true;
	Ov1.PlayableBoundsMinEnuM = FVector2D(-50.0, -50.0);
	Ov1.PlayableBoundsMaxEnuM = FVector2D(1050.0, 50.0);
	Ov1.Nodes.Add({ 1, FVector2D(0.0, 0.0), false });
	Ov1.Nodes.Add({ 2, FVector2D(500.0, 0.0), false });
	Ov1.Nodes.Add({ 3, FVector2D(1000.0, 0.0), false });
	Ov1.Edges.Add({ 1, 2, 500.0f, 80.0f, 2, true, false, TEXT("NH5 Test"), TEXT("RC_NH_DIVIDED") });
	Ov1.Edges.Add({ 2, 3, 500.0f, 80.0f, 2, true, false, TEXT("NH5 Test"), TEXT("RC_NH_DIVIDED") });
	TestTrue(TEXT("Corridor A adds edges"), Map->RegisterCorridorOverlay(Ov1) >= 2);

	// Register Corridor 2 (1010..2000 m) with splice=true at x=1010 (within 45 m of Corridor A node 3 at x=1000!)
	FTricityCorridorGraphOverlay Ov2;
	Ov2.OverlayId = FName(TEXT("HWY_TEST_B"));
	Ov2.DisplayName = TEXT("Test Corridor B");
	Ov2.bExtendPlayableBounds = true;
	Ov2.PlayableBoundsMinEnuM = FVector2D(950.0, -50.0);
	Ov2.PlayableBoundsMaxEnuM = FVector2D(2050.0, 50.0);
	Ov2.Nodes.Add({ 1, FVector2D(1010.0, 0.0), true });
	Ov2.Nodes.Add({ 2, FVector2D(2000.0, 0.0), false });
	Ov2.Edges.Add({ 1, 2, 990.0f, 80.0f, 2, true, false, TEXT("R01 Link"), TEXT("RC_HWY_LINK") });
	TestTrue(TEXT("Corridor B adds edges + splice"), Map->RegisterCorridorOverlay(Ov2) >= 2);

	// Verify continuous end-to-end GPS route across BOTH independently registered corridor packages!
	const FTricityNavRouteResult Route = Map->ComputeRoute(FVector2D(5.0, 0.0), FVector2D(1995.0, 0.0), ETricityNavMode::Vehicle);
	TestEqual(TEXT("Cross-corridor route succeeds"), (int32)Route.Status, (int32)ETricityRouteStatus::Ok);
	TestTrue(TEXT("Route distance spans both corridors (~2000 m)"), Route.TotalDistanceM > 1900.0f && Route.TotalDistanceM < 2100.0f);

	// Unregister Corridor B -> route must cleanly disconnect (zero orphaned edges!)
	TestTrue(TEXT("Unregister Corridor B succeeds"), Map->UnregisterCorridorOverlay(FName(TEXT("HWY_TEST_B"))));
	TestEqual(TEXT("Remaining edges match Corridor A only"), Map->GetEdgeCount(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricityHighwayRLOD0To4AndHorizonTest,
	"Tricity.Highways.RLOD0To4AndHorizonRibbon",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityHighwayRLOD0To4AndHorizonTest::RunTest(const FString& Parameters)
{
	UTricityCorridorPackage* Pkg = TricityHighwayTestUtil::MakeSyntheticCorridor(FName(TEXT("HWY_TEST_RLOD")), 10000.0f);
	FTricityHighwayStreamingPolicy Policy;

	// Place source at s = 50 m (stationary)
	FTricityHighwayStreamingSource Src;
	Src.SourceId = FName(TEXT("Obs0"));
	Src.WorldLocationCm = FVector(5000.0, 0.0, 0.0);
	Src.ForwardDir = FVector(1.0, 0.0, 0.0);

	TArray<ETricityRoadLOD> Prev;
	Prev.Init(ETricityRoadLOD::None, Pkg->Chunks.Num());
	TArray<FTricityChunkDemand> Demands;
	FTricityHighwaySpatialQuery::EvaluatePackageDemand(*Pkg, { Src }, Policy, Prev, -1, Demands);

	bool bSawR0 = false, bSawR1 = false, bSawR2 = false, bSawR3 = false, bSawR4 = false;
	for (int32 i = 0; i < Pkg->Chunks.Num(); ++i)
	{
		switch (Demands[i].DesiredVisualRLOD)
		{
		case ETricityRoadLOD::RLOD0: bSawR0 = true; break;
		case ETricityRoadLOD::RLOD1: bSawR1 = true; break;
		case ETricityRoadLOD::RLOD2: bSawR2 = true; break;
		case ETricityRoadLOD::RLOD3: bSawR3 = true; break;
		case ETricityRoadLOD::RLOD4: bSawR4 = true; break;
		default: break;
		}
	}
	TestTrue(TEXT("RLOD0 active near source (0-220m)"), bSawR0);
	TestTrue(TEXT("RLOD1 active mid-near (220-550m)"), bSawR1);
	TestTrue(TEXT("RLOD2 500m merged active (550-1600m)"), bSawR2);
	TestTrue(TEXT("RLOD3 2km district ribbon active (1.6-5.5km)"), bSawR3);
	// Move source 6.5 km away from corridor -> RLOD4 horizon silhouette must keep highway visible past 5.5 km!
	Src.WorldLocationCm = FVector(-650000.0, 0.0, 0.0);
	FTricityHighwaySpatialQuery::EvaluatePackageDemand(*Pkg, { Src }, Policy, Prev, -1, Demands);
	for (int32 i = 0; i < Pkg->Chunks.Num(); ++i)
	{
		if (Demands[i].DesiredVisualRLOD == ETricityRoadLOD::RLOD4)
		{
			bSawR4 = true;
		}
	}
	TestTrue(TEXT("RLOD4 horizon ribbon active at 6.5km (>1km WP cutoff!)"), bSawR4);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
