// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/WorldSettings.h"
#include "TricityVehicleInteractionComponent.h"
#include "TricityVehicleOccupantComponent.h"
#include "TricityVehicleSeatProfile.h"

namespace TricityVehicleTestHelpers
{
	struct FScopedTestWorld
	{
		UWorld* World = nullptr;

		FScopedTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			if (World && GEngine)
			{
				FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
				WorldContext.SetCurrentWorld(World);
				World->InitializeActorsForPlay(FURL());
				if (AWorldSettings* WS = World->GetWorldSettings())
				{
					WS->NotifyBeginPlay();
				}
				World->BeginPlay();
				World->bBegunPlay = true;
			}
		}

		~FScopedTestWorld()
		{
			if (World)
			{
				if (GEngine)
				{
					GEngine->DestroyWorldContext(World);
				}
				World->DestroyWorld(false);
				World = nullptr;
			}
		}

		void TickFrame(float DeltaSeconds)
		{
			++GFrameCounter;
			if (World)
			{
				World->Tick(LEVELTICK_All, DeltaSeconds);
			}
		}
	};

	APawn* SpawnTestVehicle(
		UWorld* World,
		const FVector& Location,
		ETricityDriveHandedness Handedness,
		UTricityVehicleInteractionComponent*& OutInteractComp)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		APawn* VehiclePawn = World->SpawnActor<APawn>(APawn::StaticClass(), Location, FRotator::ZeroRotator, SpawnParams);
		if (!VehiclePawn)
		{
			OutInteractComp = nullptr;
			return nullptr;
		}

		USceneComponent* RootComp = NewObject<USceneComponent>(VehiclePawn, TEXT("VehicleRoot"));
		VehiclePawn->SetRootComponent(RootComp);
		RootComp->SetWorldLocationAndRotation(Location, FRotator::ZeroRotator);
		RootComp->RegisterComponent();

		OutInteractComp = NewObject<UTricityVehicleInteractionComponent>(VehiclePawn, TEXT("TricityVehicleInteraction"));
		OutInteractComp->DefaultProfileHandedness = Handedness;
		OutInteractComp->RegisterComponent();
		OutInteractComp->EnsureInitialized();
		return VehiclePawn;
	}

	ACharacter* SpawnTestCharacter(
		UWorld* World,
		const FVector& Location,
		FName OptionalName,
		UTricityVehicleOccupantComponent*& OutOccupantComp)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParams.Name = OptionalName;
		ACharacter* Character = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), Location, FRotator::ZeroRotator, SpawnParams);
		if (!Character)
		{
			OutOccupantComp = nullptr;
			return nullptr;
		}

		if (UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
		{
			// Disable gravity in floorless headless test worlds so the capsule stays on the test plane.
			MoveComp->GravityScale = 0.0f;
		}

		OutOccupantComp = NewObject<UTricityVehicleOccupantComponent>(Character, TEXT("TricityVehicleOccupant"));
		OutOccupantComp->RegisterComponent();
		return Character;
	}
}

// ============================================================================
// Test 1: RHD / LHD Profiles, Quinn Offset & Steering Hand IK Clamp
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricityVehicleSeatProfileTest,
	"Tricity.VehicleInteraction.SeatProfileRHDAndLHD",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTricityVehicleSeatProfileTest::RunTest(const FString& Parameters)
{
	UTricityVehicleSeatProfile* RHD = UTricityVehicleSeatProfile::CreateDefaultRHDProfile();
	UTricityVehicleSeatProfile* LHD = UTricityVehicleSeatProfile::CreateDefaultLHDProfile();

	TestNotNull(TEXT("RHD profile created"), RHD);
	TestNotNull(TEXT("LHD profile created"), LHD);
	if (!RHD || !LHD)
	{
		return false;
	}

	TestEqual(TEXT("RHD handedness"), RHD->Handedness, ETricityDriveHandedness::RightHandDrive);
	TestEqual(TEXT("RHD Driver index"), RHD->FindDriverSeatIndex(), 0);
	TestEqual(TEXT("RHD Driver SeatId is FR"), RHD->Seats[0].SeatId, FName(TEXT("FR")));
	TestEqual(TEXT("RHD Driver Side is Right (+Y)"), RHD->Seats[0].Side, ETricityVehicleSide::Right);
	TestTrue(TEXT("RHD Driver mirrors LHD source montages"), RHD->Seats[0].bMirrorMontages);
	TestTrue(TEXT("RHD Steering center on +Y"), RHD->FallbackSteeringCenterLocal.GetLocation().Y > 0.0);

	TestEqual(TEXT("LHD handedness"), LHD->Handedness, ETricityDriveHandedness::LeftHandDrive);
	TestEqual(TEXT("LHD Driver index"), LHD->FindDriverSeatIndex(), 0);
	TestEqual(TEXT("LHD Driver SeatId is FL"), LHD->Seats[0].SeatId, FName(TEXT("FL")));
	TestEqual(TEXT("LHD Driver Side is Left (-Y)"), LHD->Seats[0].Side, ETricityVehicleSide::Left);
	TestFalse(TEXT("LHD Driver does not mirror LHD source montages"), LHD->Seats[0].bMirrorMontages);
	TestTrue(TEXT("LHD Steering center on -Y"), LHD->FallbackSteeringCenterLocal.GetLocation().Y < 0.0);

	// Verify Quinn seat offset and steering wheel rim IK clamping in a live world.
	TricityVehicleTestHelpers::FScopedTestWorld TestEnv;
	TestNotNull(TEXT("Test world created"), TestEnv.World);
	if (!TestEnv.World)
	{
		return false;
	}

	UTricityVehicleInteractionComponent* VehicleComp = nullptr;
	APawn* VehiclePawn = TricityVehicleTestHelpers::SpawnTestVehicle(
		TestEnv.World, FVector::ZeroVector, ETricityDriveHandedness::RightHandDrive, VehicleComp);
	TestNotNull(TEXT("Vehicle spawned"), VehiclePawn);
	TestNotNull(TEXT("Interaction component registered"), VehicleComp);
	if (!VehicleComp)
	{
		return false;
	}

	UTricityVehicleOccupantComponent* MannyOcc = nullptr;
	UTricityVehicleOccupantComponent* QuinnOcc = nullptr;
	ACharacter* Manny = TricityVehicleTestHelpers::SpawnTestCharacter(TestEnv.World, FVector(0.0, 200.0, 90.0), TEXT("TestMannyChar"), MannyOcc);
	ACharacter* Quinn = TricityVehicleTestHelpers::SpawnTestCharacter(TestEnv.World, FVector(0.0, 260.0, 90.0), TEXT("TestQuinnChar"), QuinnOcc);

	const FTransform MannySeat = VehicleComp->GetSeatWorldTransform(0, Manny);
	const FTransform QuinnSeat = VehicleComp->GetSeatWorldTransform(0, Quinn);
	const FVector SeatDelta = QuinnSeat.GetLocation() - MannySeat.GetLocation();
	TestTrue(TEXT("Quinn receives configured seat bolster offset"), SeatDelta.Equals(RHD->Seats[0].QuinnSeatOffsetCm, 0.1f));

	// Steering hand IK should clamp rotation at +-110 deg even at full +-1.0 input (visual 180 deg).
	VehicleComp->bUseDebugSteeringOverride = true;
	VehicleComp->DebugSteeringOverride = 1.0f;
	const FTransform LeftHandFullRight = VehicleComp->GetSteeringHandWorldTransform(true);
	const float RollDeg = FMath::Abs(LeftHandFullRight.Rotator().Roll);
	TestTrue(TEXT("Steering hand IK roll clamped to <= 110.5 deg"), RollDeg <= 110.5f && RollDeg >= 109.0f);

	return true;
}

// ============================================================================
// Test 2: Full Entry -> Door Swing -> Seated Driving IK -> Exit Lifecycle
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricityVehicleLifecycleTest,
	"Tricity.VehicleInteraction.StateMachineEntryDriveExit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTricityVehicleLifecycleTest::RunTest(const FString& Parameters)
{
	TricityVehicleTestHelpers::FScopedTestWorld TestEnv;
	TestNotNull(TEXT("Test world created"), TestEnv.World);
	if (!TestEnv.World)
	{
		return false;
	}

	UTricityVehicleInteractionComponent* VehicleComp = nullptr;
	APawn* VehiclePawn = TricityVehicleTestHelpers::SpawnTestVehicle(
		TestEnv.World, FVector(0.0, 0.0, 0.0), ETricityDriveHandedness::RightHandDrive, VehicleComp);

	UTricityVehicleOccupantComponent* OccupantComp = nullptr;
	ACharacter* DriverChar = TricityVehicleTestHelpers::SpawnTestCharacter(
		TestEnv.World, FVector(-5.0, 235.0, 88.0), TEXT("DriverManny"), OccupantComp);

	if (!VehiclePawn || !VehicleComp || !DriverChar || !OccupantComp)
	{
		AddError(TEXT("Failed to spawn test vehicle or character."));
		return false;
	}

	ETricityVehicleEntryRejectReason Reject = ETricityVehicleEntryRejectReason::None;
	const bool bStartedEntry = OccupantComp->TryEnterVehicle(VehicleComp, false, Reject);
	TestTrue(TEXT("Entry request accepted"), bStartedEntry);
	TestEqual(TEXT("Reject reason is None"), Reject, ETricityVehicleEntryRejectReason::None);
	TestEqual(TEXT("Initial entry state is ApproachingDoor (no instant teleport)"),
		OccupantComp->GetInteractionState(), ETricityVehicleInteractState::ApproachingDoor);
	TestEqual(TEXT("Assigned seat is RHD Driver Seat 0"), OccupantComp->GetActiveSeatIndex(), 0);
	TestEqual(TEXT("Vehicle seat 0 phase is ReservedApproaching"),
		VehicleComp->GetSeatPhase(0), ETricitySeatPhase::ReservedApproaching);

	// Step simulation smoothly at 50 Hz until Seated + Ignition Running.
	bool bSawOpeningDoor = false;
	bool bSawEnteringSeat = false;
	bool bSawClosingDoor = false;
	float MaxEntryDoorAngleDeg = 0.0f;

	constexpr float Dt = 0.02f;
	for (int32 Step = 0; Step < 220; ++Step)
	{
		TestEnv.TickFrame(Dt);

		const ETricityVehicleInteractState State = OccupantComp->GetInteractionState();
		bSawOpeningDoor |= (State == ETricityVehicleInteractState::OpeningDoor);
		bSawEnteringSeat |= (State == ETricityVehicleInteractState::EnteringSeat);
		bSawClosingDoor |= (State == ETricityVehicleInteractState::ClosingDoor);
		MaxEntryDoorAngleDeg = FMath::Max(MaxEntryDoorAngleDeg, VehicleComp->GetDoorOpenAngleDeg(TEXT("FR")));

		if (State == ETricityVehicleInteractState::Seated && VehicleComp->IsEngineRunning() && OccupantComp->GetHandIKState().LeftHandIKAlpha > 0.95f)
		{
			break;
		}
	}

	TestTrue(TEXT("Visited OpeningDoor state"), bSawOpeningDoor);
	TestTrue(TEXT("Visited EnteringSeat state"), bSawEnteringSeat);
	TestTrue(TEXT("Visited ClosingDoor state"), bSawClosingDoor);
	TestTrue(TEXT("FR door opened past 45 deg during entry"), MaxEntryDoorAngleDeg > 45.0f);
	TestEqual(TEXT("Driver reached Seated state"), OccupantComp->GetInteractionState(), ETricityVehicleInteractState::Seated);
	TestTrue(TEXT("FR door closed back near 0 deg once seated"), VehicleComp->GetDoorOpenAngleDeg(TEXT("FR")) <= 3.0f);
	TestTrue(TEXT("Engine ignition started after delay"), VehicleComp->IsEngineRunning());
	TestEqual(TEXT("Character attached to vehicle pawn"), DriverChar->GetAttachParentActor(), static_cast<AActor*>(VehiclePawn));
	TestEqual(TEXT("Character movement disabled while seated"), DriverChar->GetCharacterMovement()->MovementMode.GetValue(), MOVE_None);
	TestEqual(TEXT("Character capsule collision disabled while seated"), DriverChar->GetCapsuleComponent()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);

	const FTricityVehicleHandIKState& SeatedIK = OccupantComp->GetHandIKState();
	TestTrue(TEXT("Ground Foot IK disabled while seated"), SeatedIK.bDisableGroundFootIK);
	TestTrue(TEXT("Steering Wheel IK active for Driver"), SeatedIK.bUseSteeringWheelIK);
	TestTrue(TEXT("Left hand IK blended onto steering wheel"), SeatedIK.LeftHandIKAlpha > 0.9f);
	TestTrue(TEXT("Right hand IK blended onto steering wheel"), SeatedIK.RightHandIKAlpha > 0.9f);

	// Now trigger normal vehicle exit and verify full return to OnFoot.
	const bool bStartedExit = OccupantComp->TryExitVehicle(false, Reject);
	TestTrue(TEXT("Exit request accepted"), bStartedExit);
	TestEqual(TEXT("Exit begins with OpeningDoorForExit"),
		OccupantComp->GetInteractionState(), ETricityVehicleInteractState::OpeningDoorForExit);

	bool bSawExitingSeat = false;
	float MaxExitDoorAngleDeg = 0.0f;
	for (int32 Step = 0; Step < 180; ++Step)
	{
		TestEnv.TickFrame(Dt);

		const ETricityVehicleInteractState State = OccupantComp->GetInteractionState();
		bSawExitingSeat |= (State == ETricityVehicleInteractState::ExitingSeat);
		MaxExitDoorAngleDeg = FMath::Max(MaxExitDoorAngleDeg, VehicleComp->GetDoorOpenAngleDeg(TEXT("FR")));

		if (State == ETricityVehicleInteractState::OnFoot)
		{
			break;
		}
	}

	TestTrue(TEXT("Visited ExitingSeat state"), bSawExitingSeat);
	TestTrue(TEXT("FR door opened past 45 deg during exit"), MaxExitDoorAngleDeg > 45.0f);
	TestEqual(TEXT("Returned cleanly to OnFoot state"), OccupantComp->GetInteractionState(), ETricityVehicleInteractState::OnFoot);
	TestTrue(TEXT("FR door closed after exit"), VehicleComp->GetDoorOpenAngleDeg(TEXT("FR")) <= 3.0f);
	TestNull(TEXT("Character detached from vehicle"), DriverChar->GetAttachParentActor());
	TestEqual(TEXT("Movement mode restored to MOVE_Walking"), DriverChar->GetCharacterMovement()->MovementMode.GetValue(), MOVE_Walking);
	TestEqual(TEXT("Capsule collision restored to QueryAndPhysics"), DriverChar->GetCapsuleComponent()->GetCollisionEnabled(), ECollisionEnabled::QueryAndPhysics);
	TestTrue(TEXT("Driver seat released back to Empty"), VehicleComp->IsSeatAvailable(0));
	TestFalse(TEXT("Engine turned off after driver exited"), VehicleComp->IsEngineRunning());

	return true;
}

// ============================================================================
// Test 3: Multiplayer Seat Race Prevention & Moving-Vehicle Speed Abort
// ============================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTricityVehicleSeatRaceAndSpeedTest,
	"Tricity.VehicleInteraction.SeatRaceAndSpeedGate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTricityVehicleSeatRaceAndSpeedTest::RunTest(const FString& Parameters)
{
	TricityVehicleTestHelpers::FScopedTestWorld TestEnv;
	TestNotNull(TEXT("Test world created"), TestEnv.World);
	if (!TestEnv.World)
	{
		return false;
	}

	UTricityVehicleInteractionComponent* VehicleComp = nullptr;
	APawn* VehiclePawn = TricityVehicleTestHelpers::SpawnTestVehicle(
		TestEnv.World, FVector::ZeroVector, ETricityDriveHandedness::RightHandDrive, VehicleComp);

	UTricityVehicleOccupantComponent* OccA = nullptr;
	UTricityVehicleOccupantComponent* OccB = nullptr;
	UTricityVehicleOccupantComponent* OccC = nullptr;
	ACharacter* CharA = TricityVehicleTestHelpers::SpawnTestCharacter(TestEnv.World, FVector(-5.0, 220.0, 88.0), TEXT("PlayerA"), OccA);
	ACharacter* CharB = TricityVehicleTestHelpers::SpawnTestCharacter(TestEnv.World, FVector(-5.0, 230.0, 88.0), TEXT("PlayerB"), OccB);
	ACharacter* CharC = TricityVehicleTestHelpers::SpawnTestCharacter(TestEnv.World, FVector(-5.0, -220.0, 88.0), TEXT("PlayerC"), OccC);

	if (!VehiclePawn || !VehicleComp || !CharA || !CharB || !CharC || !OccA || !OccB || !OccC)
	{
		AddError(TEXT("Failed to spawn test actors."));
		return false;
	}

	ETricityVehicleEntryRejectReason Reject = ETricityVehicleEntryRejectReason::None;

	// Player A atomically claims Driver Seat 0.
	TestTrue(TEXT("Player A enters Driver seat"), OccA->TryEnterVehicle(VehicleComp, false, Reject));
	TestEqual(TEXT("Player A assigned Seat 0 (Driver)"), OccA->GetActiveSeatIndex(), 0);

	// Player B tries simultaneously: must NOT steal Seat 0, must receive Passenger Seat 1.
	TestTrue(TEXT("Player B enters Passenger seat"), OccB->TryEnterVehicle(VehicleComp, false, Reject));
	TestEqual(TEXT("Player B assigned Seat 1 (Passenger)"), OccB->GetActiveSeatIndex(), 1);
	TestEqual(TEXT("Seat 0 occupant remains Player A"), VehicleComp->GetSeatOccupant(0), CharA);
	TestEqual(TEXT("Seat 1 occupant is Player B"), VehicleComp->GetSeatOccupant(1), CharB);

	// Player C tries on a full 2-seat vehicle: must fail with AlreadyOccupied.
	TestFalse(TEXT("Player C rejected on full vehicle"), OccC->TryEnterVehicle(VehicleComp, false, Reject));
	TestEqual(TEXT("Reject reason is AlreadyOccupied"), Reject, ETricityVehicleEntryRejectReason::AlreadyOccupied);

	// Release A and B cleanly and verify seats free up.
	OccA->ForceAbortAndRestoreOnFoot();
	OccB->ForceAbortAndRestoreOnFoot();
	TestTrue(TEXT("Seat 0 empty after abort"), VehicleComp->IsSeatAvailable(0));
	TestTrue(TEXT("Seat 1 empty after abort"), VehicleComp->IsSeatAvailable(1));

	// Vehicle moving faster than MaxEntrySpeedCmPerSec (180 cm/s) rejects new entry.
	VehicleComp->DebugSpeedOverrideCmPerSec = 400.0f;
	TestFalse(TEXT("Entry rejected when vehicle moving 400 cm/s"), OccC->TryEnterVehicle(VehicleComp, false, Reject));
	TestEqual(TEXT("Reject reason is MovingTooFast"), Reject, ETricityVehicleEntryRejectReason::MovingTooFast);

	// Vehicle starts stationary, Player C begins approach, then vehicle accelerates away -> clean abort.
	VehicleComp->DebugSpeedOverrideCmPerSec = 0.0f;
	TestTrue(TEXT("Player C begins approaching stopped vehicle"), OccC->TryEnterVehicle(VehicleComp, false, Reject));
	TestEqual(TEXT("Player C is ApproachingDoor"), OccC->GetInteractionState(), ETricityVehicleInteractState::ApproachingDoor);

	VehicleComp->DebugSpeedOverrideCmPerSec = 350.0f;
	TestEnv.TickFrame(0.02f);

	TestEqual(TEXT("Player C cleanly aborted to OnFoot when vehicle accelerated"),
		OccC->GetInteractionState(), ETricityVehicleInteractState::OnFoot);
	TestTrue(TEXT("Seat 0 released after speed abort"), VehicleComp->IsSeatAvailable(0));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
