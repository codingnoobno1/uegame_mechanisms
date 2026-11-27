#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "TricityInventoryComponent.h"
#include "TricityEquipmentManagerComponent.h"
#include "TricityHealthComponent.h"
#include "TricityMapDataSubsystem.h"
#include "TricityPhoneSubsystem.h"
#include "TricityVehicleInteractionComponent.h"
#include "TricityVehicleSeatProfile.h"
#include "TricityPersistentVehicleRegistry.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTricityInventoryAuthorityTest, "Tricity.Inventory.AuthorityAndAntiDupe", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTricityInventoryAuthorityTest::RunTest(const FString& Parameters)
{
	UTricityInventoryComponent* InvA = NewObject<UTricityInventoryComponent>();
	UTricityInventoryComponent* InvB = NewObject<UTricityInventoryComponent>();
	InvA->RegisterDefaultTricityCatalog();
	InvB->RegisterDefaultTricityCatalog();

	// Invalid item & negative qty rejected
	TestFalse(TEXT("Invalid item rejected"), InvA->AddItem(TEXT("item.invalid.bogus"), 1));
	TestFalse(TEXT("Negative qty rejected"), InvA->AddItem(TEXT("item.drink.water_bottle"), -2));

	// Anti-duplication transaction nonce enforced
	TestTrue(TEXT("Add water x4 succeeds"), InvA->AddItem(TEXT("item.drink.water_bottle"), 4, TEXT("nonce-001")));
	TestFalse(TEXT("Duplicate nonce rejected"), InvA->AddItem(TEXT("item.drink.water_bottle"), 4, TEXT("nonce-001")));
	TestEqual(TEXT("Water count stays 4"), InvA->GetItemCount(TEXT("item.drink.water_bottle")), 4);

	// Split & Transfer & Save/Reload roundtrip
	const int64 WaterUid = InvA->GetReplicatedItems()[0].InstanceUid;
	TestTrue(TEXT("Split stack x2 succeeds"), InvA->SplitStack(WaterUid, 2));
	TestEqual(TEXT("Two water slots after split"), InvA->GetUsedSlots(), 2);

	TestTrue(TEXT("Transfer x2 to InvB succeeds"), InvA->TransferItemTo(WaterUid, 2, InvB, TEXT("xfer-001")));
	TestFalse(TEXT("Replay transfer nonce rejected"), InvA->TransferItemTo(WaterUid, 1, InvB, TEXT("xfer-001")));
	TestEqual(TEXT("InvA has 2"), InvA->GetItemCount(TEXT("item.drink.water_bottle")), 2);
	TestEqual(TEXT("InvB has 2"), InvB->GetItemCount(TEXT("item.drink.water_bottle")), 2);

	TArray<FTricitySavedInventorySlot> Snapshot;
	InvA->ExportSaveData(Snapshot);
	UTricityInventoryComponent* Reloaded = NewObject<UTricityInventoryComponent>();
	TestTrue(TEXT("ImportSaveData succeeds"), Reloaded->ImportSaveData(Snapshot));
	TestEqual(TEXT("Reloaded count matches"), Reloaded->GetItemCount(TEXT("item.drink.water_bottle")), 2);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTricityWeaponsAuthorityTest, "Tricity.Weapons.AuthorityAmmoAndDamage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTricityWeaponsAuthorityTest::RunTest(const FString& Parameters)
{
	UTricityInventoryComponent* Inv = NewObject<UTricityInventoryComponent>();
	Inv->AddItem(TEXT("item.ammo.9mm_abstract"), 10, TEXT("wep-test-ammo"));

	UTricityEquipmentManagerComponent* Equip = NewObject<UTricityEquipmentManagerComponent>();
	TestTrue(TEXT("Equip Vektor P9"), Equip->EquipWeaponById(TEXT("wep.vektor_p9")));
	TestEqual(TEXT("Initial mag 12"), Equip->GetMagAmmo(), 12);

	TestTrue(TEXT("First shot succeeds"), Equip->TryFireGameplayEvent());
	TestEqual(TEXT("Mag decremented to 11"), Equip->GetMagAmmo(), 11);

	// Reload deducts 1 round from inventory reserve!
	TestTrue(TEXT("Reload succeeds"), Equip->TryReloadFromInventory(Inv));
	TestEqual(TEXT("Reserve ammo deducted from 10 to 9"), Inv->GetItemCount(TEXT("item.ammo.9mm_abstract")), 9);

	// Melee weapon equip & Health damage check
	TestTrue(TEXT("Equip Tactical Machete"), Equip->EquipWeaponById(TEXT("wep.tactical_machete")));
	UTricityHealthComponent* TargetHealth = NewObject<UTricityHealthComponent>();
	TestEqual(TEXT("Target starts at 100 HP"), TargetHealth->GetHealth(), 100.0f);
	const float Dealt = TargetHealth->ServerApplyDamage(35.0f, nullptr, TEXT("Tactical Machete"));
	TestEqual(TEXT("Dealt 35 damage"), Dealt, 35.0f);
	TestEqual(TEXT("Target now at 65 HP"), TargetHealth->GetHealth(), 65.0f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTricityMapCorridorTest, "Tricity.Map.RealTileGraphAndCorridorGuard", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTricityMapCorridorTest::RunTest(const FString& Parameters)
{
	UGameInstance* DummyGI = NewObject<UGameInstance>();
	UTricityMapDataSubsystem* MapSys = NewObject<UTricityMapDataSubsystem>(DummyGI);
	const FString TilesDir = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Tricity_UT/UI/MapTiles"));
	TestTrue(TEXT("Loaded real WorldCompiler MapTiles"), MapSys->LoadCompiledMapData(TilesDir));
	TestTrue(TEXT("Graph has >= 6000 nodes"), MapSys->GetNodeCount() >= 6000);
	TestTrue(TEXT("Amity University ENU(0,0) playable"), MapSys->IsPointInPlayableArea(FVector2D(0.0, 0.0)));
	TestTrue(TEXT("Sukhna Lake ENU(7369,11230) playable"), MapSys->IsPointInPlayableArea(FVector2D(7369.52, 11230.07)));
	TestFalse(TEXT("Uncompiled corridor ENU(3000,5000) rejected"), MapSys->IsPointInPlayableArea(FVector2D(3000.0, 5000.0)));

	// Valid route between two verified connected road nodes inside Sector 82A
	const FTricityNavRouteResult Route82A = MapSys->ComputeRoute(FVector2D(-533.13, 666.64), FVector2D(-719.10, 834.38), ETricityNavMode::Vehicle);
	TestEqual(TEXT("Sector 82A route OK"), Route82A.Status, ETricityRouteStatus::Ok);
	TestTrue(TEXT("Route has waypoints"), Route82A.WaypointsEnuM.Num() >= 2);

	// Disconnected Amity -> Sukhna road corridor must NOT fake a route
	const FTricityNavRouteResult CrossRoute = MapSys->ComputeRoute(FVector2D(-533.13, 666.64), FVector2D(7154.22, 10289.31), ETricityNavMode::Vehicle);
	TestEqual(TEXT("Amity->Sukhna reports DisconnectedRegions"), CrossRoute.Status, ETricityRouteStatus::DisconnectedRegions);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTricityPhoneHandoffTest, "Tricity.Phone.CallLifecycleAndHandoffRollback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTricityPhoneHandoffTest::RunTest(const FString& Parameters)
{
	UGameInstance* DummyGI = NewObject<UGameInstance>();
	UTricityPhoneSubsystem* Phone = NewObject<UTricityPhoneSubsystem>(DummyGI);
	const FString CallId = Phone->StartOutgoingCall(TEXT("@raghav_chd"));
	TestFalse(TEXT("CallId created"), CallId.IsEmpty());
	TestEqual(TEXT("Call connected"), Phone->GetActiveCallState(), ETricityCallLifecycleState::Connected);
	TestTrue(TEXT("Begin handoff"), Phone->RequestDeviceHandoff(TEXT("android_companion"), TEXT("tok_123")));
	TestFalse(TEXT("Failed handoff returns false and rolls back"), Phone->CompleteDeviceHandoff(TEXT("tok_123"), false));
	TestEqual(TEXT("PC endpoint preserved on rollback"), Phone->GetActiveEndpoint(), FString(TEXT("pc_game")));
	TestTrue(TEXT("End call succeeds"), Phone->RejectOrEndCall());
	TestEqual(TEXT("Call state Ended"), Phone->GetActiveCallState(), ETricityCallLifecycleState::Ended);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTricityM36GpsCorridorTest, "Tricity.GPS.CorridorRoutingOffRouteAndPredictiveStreaming", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTricityM36GpsCorridorTest::RunTest(const FString& Parameters)
{
	UGameInstance* DummyGI = NewObject<UGameInstance>();
	UTricityMapDataSubsystem* MapSys = NewObject<UTricityMapDataSubsystem>(DummyGI);
	const FString GraphPath = FPaths::Combine(
		FPaths::ProjectDir(),
		TEXT("WorldCompiler/WorldData/Compiled_v3_corridor/corridor_82a_sukhna/corridor_nav_graph_v3.json"));
	TestTrue(TEXT("Loaded compiled M3.6 corridor nav graph"), MapSys->LoadCorridorNavGraph(GraphPath));
	TestTrue(TEXT("Corridor graph loaded flag set"), MapSys->IsCorridorGraphLoaded());
	TestTrue(TEXT("Corridor has >= 1000 nodes"), MapSys->GetNodeCount() >= 1000);
	TestTrue(TEXT("Destinations populated"), MapSys->GetDestinations().Num() >= 4);

	// Select Sukhna Lake Parking from Amity Sector 82A origin (0, 0)
	const FVector AmityOriginCm = UTricityMapDataSubsystem::EnuMToUnrealWorldCm(FVector2D(-12.09, 3.41), 0.0f);
	TestTrue(TEXT("Select DEST_SUKHNA_PARKING route OK"), MapSys->SelectDestinationById(TEXT("DEST_SUKHNA_PARKING"), AmityOriginCm, ETricityNavMode::Vehicle));
	const FTricityGpsLiveState GpsStart = MapSys->GetGpsLiveState();
	TestTrue(TEXT("GPS route active"), GpsStart.bRouteActive);
	TestTrue(TEXT("Remaining distance > 14 km"), GpsStart.RemainingDistanceM > 14000.0f);
	TestTrue(TEXT("ETA > 300 s"), GpsStart.EstimatedTravelTimeSec > 300.0f);
	TestFalse(TEXT("Next junction guidance populated"), GpsStart.NextJunction.InstructionText.IsEmpty());
	TestTrue(TEXT("Predictive 252m collision cells populated"), GpsStart.PredictedCollisionCells252m.Num() >= 2);

	// Off-route detection & automatic recalculation check (offset 120 m East off route)
	const FVector OffRouteCm = UTricityMapDataSubsystem::EnuMToUnrealWorldCm(FVector2D(180.0, 40.0), 0.0f);
	const FTricityGpsLiveState GpsOff = MapSys->UpdateGpsTelemetry(OffRouteCm, FVector(1500.0, 0.0, 0.0), ETricityNavMode::Vehicle);
	TestTrue(TEXT("Off-route distance measured > 38 m"), GpsOff.OffRouteDistanceM > 38.0f);
	TestTrue(TEXT("Auto-recalculation triggered"), GpsOff.RecalculationCount >= 1);

	// Destination parking guidance within 250 m of Sukhna Lake Parking
	const FVector NearSukhnaCm = UTricityMapDataSubsystem::EnuMToUnrealWorldCm(FVector2D(6665.0, 11270.0), 0.0f);
	const FTricityGpsLiveState GpsPark = MapSys->UpdateGpsTelemetry(NearSukhnaCm, FVector(400.0, 0.0, 0.0), ETricityNavMode::Vehicle);
	TestTrue(TEXT("Parking approach zone detected near Sukhna"), GpsPark.bInParkingApproachZone);
	TestFalse(TEXT("Parking guidance banner populated"), GpsPark.ParkingGuidanceText.IsEmpty());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTricityG1EquipmentWheelAndPersistenceTest, "Tricity.G1.EquipmentHolsterPersistenceAndWheel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTricityG1EquipmentWheelAndPersistenceTest::RunTest(const FString& Parameters)
{
	UTricityEquipmentManagerComponent* Equip = NewObject<UTricityEquipmentManagerComponent>();
	Equip->RegisterDefaultFictionalWeapons();

	FTricityWeaponSpec P9Spec;
	TestTrue(TEXT("Vektor P9 spec found"), Equip->GetWeaponSpec(TEXT("wep.vektor_p9"), P9Spec));
	TestFalse(TEXT("Weapon uses skeletal mesh (no cube placeholder)"), P9Spec.WeaponSkeletalMesh.IsNull());
	TestTrue(TEXT("Skeletal mesh path is legal SK_FPGun"), P9Spec.WeaponSkeletalMesh.ToSoftObjectPath().ToString().Contains(TEXT("SK_FPGun")));

	TestTrue(TEXT("Wheel select index 1 equips Vektor P9"), Equip->SelectWeaponWheelIndex(1));
	TestEqual(TEXT("Equipped Vektor P9"), Equip->GetEquippedWeaponId(), FName(TEXT("wep.vektor_p9")));
	TestTrue(TEXT("Fire while unholstered succeeds"), Equip->TryFireGameplayEvent());
	TestEqual(TEXT("Mag ammo decremented to 11"), Equip->GetMagAmmo(), 11);

	// Holster blocks firing and preserves weapon state
	TestTrue(TEXT("Holster succeeds"), Equip->SetHolstered(true));
	TestTrue(TEXT("IsHolstered true"), Equip->IsHolstered());
	TestFalse(TEXT("Firing blocked while holstered"), Equip->TryFireGameplayEvent());

	// Export/Import persistence roundtrip (survives vehicle possession & interior transition)
	const FTricityEquipmentPersistenceRecord Saved = Equip->ExportPersistenceState();
	UTricityEquipmentManagerComponent* Restored = NewObject<UTricityEquipmentManagerComponent>();
	Restored->ImportPersistenceState(Saved);
	TestEqual(TEXT("Restored weapon ID matches"), Restored->GetEquippedWeaponId(), FName(TEXT("wep.vektor_p9")));
	TestEqual(TEXT("Restored magazine ammo matches 11"), Restored->GetMagAmmo(), 11);
	TestTrue(TEXT("Restored holstered state preserved"), Restored->IsHolstered());

	// Slot switch to Unarmed
	TestTrue(TEXT("SwitchToSlot Unarmed succeeds"), Restored->SwitchToSlot(ETricityEquipmentSlot::Unarmed));
	TestTrue(TEXT("Unarmed clears EquippedWeaponId"), Restored->GetEquippedWeaponId().IsNone());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTricityG2RhdSeatConflictAndInteriorTest, "Tricity.G2.RHDHeroVehicleSeatsConflictAndInteriorRetention", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTricityG2RhdSeatConflictAndInteriorTest::RunTest(const FString& Parameters)
{
	UTricityVehicleSeatProfile* Profile = UTricityVehicleSeatProfile::CreateDefaultHeroSedanRHDProfile();
	TestNotNull(TEXT("RHD Hero Sedan 4-door profile created"), Profile);
	TestEqual(TEXT("Indian RHD handedness enforced"), Profile->Handedness, ETricityDriveHandedness::RightHandDrive);
	TestEqual(TEXT("4 doors configured"), Profile->Doors.Num(), 4);
	TestEqual(TEXT("4 seats configured"), Profile->Seats.Num(), 4);
	TestEqual(TEXT("Seat 0 is FR Driver (+Y right)"), Profile->Seats[0].SeatId, FName(TEXT("FR")));
	TestEqual(TEXT("Seat 0 role is Driver"), Profile->Seats[0].Role, ETricitySeatRole::Driver);
	TestEqual(TEXT("Seat 1 is FL Front Passenger (-Y left)"), Profile->Seats[1].SeatId, FName(TEXT("FL")));

	// Authoritative two-player seat reservation conflict test inside a clean headless test UWorld
	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false);
	TestNotNull(TEXT("Headless test UWorld created"), TestWorld);
	if (TestWorld)
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		APawn* VehPawn = TestWorld->SpawnActor<APawn>(APawn::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);
		USceneComponent* VRoot = NewObject<USceneComponent>(VehPawn, TEXT("VRoot"));
		VehPawn->SetRootComponent(VRoot);
		VRoot->SetWorldLocation(FVector::ZeroVector);
		VRoot->RegisterComponent();

		UTricityVehicleInteractionComponent* VehComp = NewObject<UTricityVehicleInteractionComponent>(VehPawn, TEXT("VehInteract"));
		VehComp->RegisterComponent();
		VehComp->SetSeatProfile(Profile);

		ACharacter* PlayerA = TestWorld->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector(12.0f, 145.0f, 0.0f), FRotator::ZeroRotator, SP);
		ACharacter* PlayerB = TestWorld->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector(12.0f, -145.0f, 0.0f), FRotator::ZeroRotator, SP);
		ACharacter* PlayerC = TestWorld->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector(-75.0f, 145.0f, 0.0f), FRotator::ZeroRotator, SP);
		ACharacter* PlayerD = TestWorld->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector(-75.0f, -145.0f, 0.0f), FRotator::ZeroRotator, SP);
		ACharacter* PlayerE = TestWorld->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector(12.0f, 155.0f, 0.0f), FRotator::ZeroRotator, SP);

		int32 SeatA = INDEX_NONE, SeatB = INDEX_NONE, SeatC = INDEX_NONE, SeatD = INDEX_NONE, SeatE = INDEX_NONE;
		bool bShuffleA = false, bShuffleB = false, bShuffleC = false, bShuffleD = false, bShuffleE = false;
		ETricityVehicleEntryRejectReason RejectA = ETricityVehicleEntryRejectReason::None;
		ETricityVehicleEntryRejectReason RejectB = ETricityVehicleEntryRejectReason::None;
		ETricityVehicleEntryRejectReason RejectC = ETricityVehicleEntryRejectReason::None;
		ETricityVehicleEntryRejectReason RejectD = ETricityVehicleEntryRejectReason::None;
		ETricityVehicleEntryRejectReason RejectE = ETricityVehicleEntryRejectReason::None;

		TestTrue(TEXT("PlayerA reserves Driver seat 0"), VehComp->ServerTryReserveSeat(PlayerA, 0, false, SeatA, bShuffleA, RejectA));
		TestEqual(TEXT("PlayerA got Driver seat 0"), SeatA, 0);

		// PlayerA double-entry must be rejected
		int32 DupSeat = INDEX_NONE;
		bool bDupShuffle = false;
		ETricityVehicleEntryRejectReason DupReject = ETricityVehicleEntryRejectReason::None;
		TestFalse(TEXT("PlayerA double-entry rejected"), VehComp->ServerTryReserveSeat(PlayerA, 0, false, DupSeat, bDupShuffle, DupReject));
		TestEqual(TEXT("Double-entry reject reason is AlreadyInVehicle"), DupReject, ETricityVehicleEntryRejectReason::AlreadyInVehicle);

		// PlayerB requesting the SAME occupied Driver seat 0 is atomically resolved to an open passenger seat (never colliding with Seat 0!)
		TestTrue(TEXT("PlayerB conflict on Driver seat 0 auto-resolved to passenger seat"), VehComp->ServerTryReserveSeat(PlayerB, 0, false, SeatB, bShuffleB, RejectB));
		TestNotEqual(TEXT("PlayerB never collides with occupied Driver seat 0"), SeatB, 0);

		// Fill remaining 2 rear seats of the 4-door RHD Hero Sedan
		TestTrue(TEXT("PlayerC reserves 3rd seat"), VehComp->ServerTryReserveSeat(PlayerC, INDEX_NONE, true, SeatC, bShuffleC, RejectC));
		TestTrue(TEXT("PlayerD reserves 4th seat"), VehComp->ServerTryReserveSeat(PlayerD, INDEX_NONE, true, SeatD, bShuffleD, RejectD));

		// 5th player requesting entry when all 4 seats are occupied MUST be rejected!
		TestFalse(TEXT("PlayerE rejected when 4-seat Hero Sedan is full"), VehComp->ServerTryReserveSeat(PlayerE, 0, false, SeatE, bShuffleE, RejectE));
		TestEqual(TEXT("Full vehicle reject reason is AlreadyOccupied"), RejectE, ETricityVehicleEntryRejectReason::AlreadyOccupied);

		// Clean release on disconnect
		TestTrue(TEXT("PlayerA release seat"), VehComp->ServerReleaseSeat(SeatA, PlayerA));
		TestTrue(TEXT("PlayerB release seat"), VehComp->ServerReleaseSeat(SeatB, PlayerB));
		TestTrue(TEXT("PlayerC release seat"), VehComp->ServerReleaseSeat(SeatC, PlayerC));
		TestTrue(TEXT("PlayerD release seat"), VehComp->ServerReleaseSeat(SeatD, PlayerD));
		TestFalse(TEXT("Vehicle empty after release"), VehComp->HasAnyOccupants());

		TestWorld->DestroyWorld(false);
	}

	// Claude MODE A / MODE B Persistent Vehicle Registry test (zero duplication, zero destruction)
	UTricityPersistentVehicleRegistrySubsystem* Reg = NewObject<UTricityPersistentVehicleRegistrySubsystem>();
	AActor* FakeVeh = NewObject<AActor>();
	const FGuid Id1 = Reg->RegisterVehicleActor(FakeVeh, TEXT("VEH_HERO_RHD_01"), TEXT("plr_arjun"));
	const FGuid Id2 = Reg->RegisterVehicleActor(FakeVeh, TEXT("VEH_HERO_RHD_01"), TEXT("plr_arjun"));
	TestTrue(TEXT("PersistentVehicleId valid"), Id1.IsValid());
	TestEqual(TEXT("Re-registering same actor returns identical ID (zero duplication)"), Id1, Id2);

	FTricityInteriorPlayerHandoff Handoff;
	Handoff.PlayerId = TEXT("plr_arjun");
	Handoff.BuildingId = TEXT("EXP_PG_001");
	Handoff.EntranceId = TEXT("EXP_PG_001/ENT_EXT");
	Handoff.ParkedVehicleId = Id1;
	Handoff.EquippedWeaponId = TEXT("wep.vektor_p9");
	TestTrue(TEXT("Interior entry retains parked vehicle"), Reg->NotifyPlayerEnteredBuildingInterior(Handoff));
	TestEqual(TEXT("Retained exterior vehicle count = 1"), Reg->GetRetainedExteriorVehicleCount(), 1);

	FTricityPersistentVehicleRecord Rec;
	TestTrue(TEXT("Record queryable by persistent ID"), Reg->FindVehicleRecordById(Id1, Rec));
	TestTrue(TEXT("Exterior streaming retained while inside building"), Rec.bExteriorStreamingRetained);
	TestEqual(TEXT("AssociatedBuildingId matches EXP_PG_001"), Rec.AssociatedBuildingId, FString(TEXT("EXP_PG_001")));

	TestTrue(TEXT("Interior exit releases retention cleanly"), Reg->NotifyPlayerExitedBuildingInterior(TEXT("plr_arjun"), TEXT("EXP_PG_001")));
	TestEqual(TEXT("Retained exterior vehicle count = 0 after exit"), Reg->GetRetainedExteriorVehicleCount(), 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
