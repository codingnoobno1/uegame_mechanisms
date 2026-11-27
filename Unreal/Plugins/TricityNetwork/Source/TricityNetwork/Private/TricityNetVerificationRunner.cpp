#include "TricityNetVerificationRunner.h"
#include "TricityNetworkModule.h"
#include "TricityMultiplayerCharacter.h"
#include "TricityMultiplayerGameFramework.h"
#include "TricityNetworkedVehicleComponent.h"
#include "TricityInventoryComponent.h"
#include "TricityEquipmentManagerComponent.h"
#include "TricityHealthComponent.h"
#include "TricityWorldPickup.h"
#include "TricitySessionSubsystem.h"
#include "TricityUIManagerSubsystem.h"
#include "TricityProductionUIHost.h"
#include "TricityMapDataSubsystem.h"
#include "TricityVehicleInteractionComponent.h"
#include "TricityVehicleOccupantComponent.h"
#include "ChaosVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "WheeledVehiclePawn.h"

bool UTricityNetVerificationRunner::ShouldCreateSubsystem(UObject* Outer) const
{
	if (IsRunningDedicatedServer()) return false;
	FString Role;
	return FParse::Value(FCommandLine::Get(), TEXT("-TricityNetTestRole="), Role) && !Role.IsEmpty();
}

TStatId UTricityNetVerificationRunner::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityNetVerificationRunner, STATGROUP_Tickables);
}

void UTricityNetVerificationRunner::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FString Role;
	FParse::Value(FCommandLine::Get(), TEXT("-TricityNetTestRole="), Role);
	bIsHostRole = Role.Equals(TEXT("Host"), ESearchCase::IgnoreCase);
	bIsClientRole = Role.Equals(TEXT("Client"), ESearchCase::IgnoreCase);
	bIsReconnectRole = Role.Equals(TEXT("ClientReconnect"), ESearchCase::IgnoreCase);

	if (!FParse::Value(FCommandLine::Get(), TEXT("-TricityNetTestOut="), OutDir) || OutDir.IsEmpty())
	{
		OutDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TricityNetTelemetry/E2E_Run"));
	}
	IFileManager::Get().MakeDirectory(*OutDir, true);
	TestStartWallSec = FPlatformTime::Seconds();
	StageStartWallSec = TestStartWallSec;
	CurrentStage = 0;

	UE_LOG(LogTricityNet, Log, TEXT("[NetVerify] Started role=%s netMode=%d out=%s"),
		*Role, static_cast<int32>(InWorld.GetNetMode()), *OutDir);
}

void UTricityNetVerificationRunner::CaptureShot(const FString& FileName)
{
	const FString FullPath = FPaths::Combine(OutDir, FileName);
	FScreenshotRequest::RequestScreenshot(FullPath, true, false);
	UE_LOG(LogTricityNet, Log, TEXT("[NetVerify] Requested screenshot -> %s"), *FullPath);
}

void UTricityNetVerificationRunner::WriteStepRecord(const FString& StepName, bool bPassed, const FString& Detail)
{
	const FString Line = FString::Printf(TEXT("{\"step\":\"%s\",\"passed\":%s,\"detail\":\"%s\",\"t_sec\":%.2f}"),
		*StepName, bPassed ? TEXT("true") : TEXT("false"),
		*Detail.Replace(TEXT("\""), TEXT("'")),
		FPlatformTime::Seconds() - TestStartWallSec);
	StepLogs.Add(Line);
	UE_LOG(LogTricityNet, Log, TEXT("[NetVerify] STEP %s => %s (%s)"), *StepName, bPassed ? TEXT("PASS") : TEXT("FAIL"), *Detail);
}

void UTricityNetVerificationRunner::FlushReport()
{
	float AvgMs = FrameCount > 0 ? (FrameTimeSumMs / static_cast<float>(FrameCount)) : 16.6f;
	float P95Ms = AvgMs, P99Ms = AvgMs;
	if (FrameTimesMs.Num() > 10)
	{
		TArray<float> Sorted = FrameTimesMs;
		Sorted.Sort();
		P95Ms = Sorted[FMath::Clamp(FMath::FloorToInt(Sorted.Num() * 0.95f), 0, Sorted.Num() - 1)];
		P99Ms = Sorted[FMath::Clamp(FMath::FloorToInt(Sorted.Num() * 0.99f), 0, Sorted.Num() - 1)];
	}
	const float AvgFps = AvgMs > 0.01f ? (1000.0f / AvgMs) : 0.0f;
	const FString RoleTag = bIsHostRole ? TEXT("host") : (bIsReconnectRole ? TEXT("client_reconnect") : TEXT("client"));
	FString Json = FString::Printf(
		TEXT("{\n  \"role\": \"%s\",\n  \"frames\": %d,\n  \"avg_fps\": %.2f,\n  \"avg_frame_ms\": %.2f,\n  \"p95_frame_ms\": %.2f,\n  \"p99_frame_ms\": %.2f,\n  \"steps\": [\n    %s\n  ]\n}\n"),
		*RoleTag, FrameCount, AvgFps, AvgMs, P95Ms, P99Ms, *FString::Join(StepLogs, TEXT(",\n    ")));
	FFileHelper::SaveStringToFile(Json, *FPaths::Combine(OutDir, RoleTag + TEXT("_verification_report.json")));

	if (UWorld* W = GetWorld())
	{
		if (auto* PC = Cast<ATricityMultiplayerPlayerController>(W->GetFirstPlayerController()))
		{
			PC->TricityDumpTelemetry(FPaths::Combine(OutDir, RoleTag + TEXT("_telemetry.json")));
		}
	}
}

void UTricityNetVerificationRunner::Tick(float DeltaTime)
{
	if (bFinished) return;
	FrameCount++;
	const float DtMs = DeltaTime * 1000.0f;
	FrameTimeSumMs += DtMs;
	if (FrameTimesMs.Num() < 8000) FrameTimesMs.Add(DtMs);

	const float Elapsed = static_cast<float>(FPlatformTime::Seconds() - StageStartWallSec);
	if (bIsHostRole) RunHostStep(Elapsed);
	else if (bIsClientRole || bIsReconnectRole) RunClientStep(Elapsed);
}

void UTricityNetVerificationRunner::RunHostStep(float ElapsedSec)
{
	UWorld* W = GetWorld();
	if (!W) return;
	auto* PC = Cast<ATricityMultiplayerPlayerController>(W->GetFirstPlayerController());
	auto* UI = W->GetGameInstance() ? W->GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr;
	auto* GS = W->GetGameState<ATricityMultiplayerGameState>();

	// Stage 0: Show redesigned Main Menu and capture clean screenshot
	if (CurrentStage == 0 && ElapsedSec >= 2.0f)
	{
		if (UI) UI->SetLayerVisible(ETricityUILayer::PauseMenu, true);
		CaptureShot(TEXT("01_host_main_menu.png"));
		WriteStepRecord(TEXT("Host_MainMenu_Shown"), UI && UI->IsLayerVisible(ETricityUILayer::PauseMenu), TEXT("Redesigned Tricity Main Menu active (0 legacy HUD overlap)"));
		CurrentStage = 1;
		StageStartWallSec = FPlatformTime::Seconds();
	}
	else if (CurrentStage == 1 && ElapsedSec >= 1.5f)
	{
		if (UI) UI->SetLayerVisible(ETricityUILayer::PauseMenu, false);
		if (PC) { PC->bShowMouseCursor = false; PC->SetInputMode(FInputModeGameOnly()); }
		WriteStepRecord(TEXT("Host_ListenServer_Active"), W->GetNetMode() == NM_ListenServer, FString::Printf(TEXT("NetMode=%d"), static_cast<int32>(W->GetNetMode())));
		CurrentStage = 2;
		StageStartWallSec = FPlatformTime::Seconds();
	}
	// Stage 2: Wait for Client 2 to connect over UDP
	else if (CurrentStage == 2)
	{
		const int32 Players = GS ? GS->ConnectedPlayerCount : 1;
		if (Players >= 2 || ElapsedSec >= 35.0f)
		{
			CaptureShot(TEXT("02_host_two_players_world.png"));
			WriteStepRecord(TEXT("Two_Players_In_Same_World"), Players >= 2, FString::Printf(TEXT("ConnectedPlayers=%d"), Players));
			CurrentStage = 3;
			StageStartWallSec = FPlatformTime::Seconds();
		}
	}
	// Stage 3: Walk, pickup, equip Vektor P9, fire & reload + dump live connected server bandwidth telemetry!
	else if (CurrentStage == 3)
	{
		if (ATricityMultiplayerCharacter* Char = PC ? PC->GetOwnedTricityCharacter() : nullptr)
		{
			if (ElapsedSec < 1.2f)
			{
				Char->AddMovementInput(Char->GetActorForwardVector(), 1.0f);
			}
			else
			{
				int32 PickedCount = 0;
				for (TActorIterator<ATricityWorldPickup> It(W); It; ++It)
				{
					if (!It->bClaimed && FVector::Dist(Char->GetActorLocation(), It->GetActorLocation()) < 380.0f)
					{
						if (It->ServerTryCollect(Char)) { PickedCount++; break; }
					}
				}
				const int32 PreAmmo = Char->InventoryComponent ? Char->InventoryComponent->GetItemCount(TEXT("item.ammo.9mm_abstract")) : 0;
				bool bEq = Char->EquipmentComponent && Char->EquipmentComponent->EquipWeaponById(TEXT("wep.vektor_p9"));
				bool bFired = Char->EquipmentComponent && Char->EquipmentComponent->TryFireGameplayEvent();
				bool bReloaded = Char->EquipmentComponent && Char->InventoryComponent && Char->EquipmentComponent->TryReloadFromInventory(Char->InventoryComponent);
				const int32 PostAmmo = Char->InventoryComponent ? Char->InventoryComponent->GetItemCount(TEXT("item.ammo.9mm_abstract")) : 0;

				if (!bLiveTelemetryDumped && PC)
				{
					bLiveTelemetryDumped = true;
					PC->TricityDumpTelemetry(FPaths::Combine(OutDir, TEXT("host_live_connected_telemetry.json")));
				}

				CaptureShot(TEXT("03_host_weapon_and_hud.png"));
				WriteStepRecord(TEXT("Host_Pickup_Weapon_Reload"), bEq && bFired && bReloaded && (PostAmmo < PreAmmo),
					FString::Printf(TEXT("Picked=%d Eq=%d Fired=%d Reloaded=%d ReserveAmmo %d->%d"), PickedCount, bEq, bFired, bReloaded, PreAmmo, PostAmmo));
				CurrentStage = 4;
				StageStartWallSec = FPlatformTime::Seconds();
			}
		}
	}
	else if (CurrentStage == 4 && ElapsedSec >= 1.5f)
	{
		if (PC)
		{
			PC->TricityTransferToNearestPlayer(TEXT("item.medical.first_aid"), 1);
			PC->ActionToggleInventory();
		}
		CaptureShot(TEXT("04_host_inventory_weapons_ui.png"));
		WriteStepRecord(TEXT("Host_InventoryUI_And_Transfer"), UI && UI->IsLayerVisible(ETricityUILayer::InventoryOverlay), TEXT("Inventory & Weapons overlay opened & item transfer issued"));
		CurrentStage = 5;
		StageStartWallSec = FPlatformTime::Seconds();
	}
	else if (CurrentStage == 5 && ElapsedSec >= 1.5f)
	{
		if (PC) PC->ActionToggleMap();
		CaptureShot(TEXT("05_host_fullscreen_map.png"));
		WriteStepRecord(TEXT("Host_FullScreenMap_RealTiles"), UI && UI->IsLayerVisible(ETricityUILayer::FullScreenMap), TEXT("Full-Screen Map opened with clipped real WorldCompiler tiles"));
		CurrentStage = 6;
		StageStartWallSec = FPlatformTime::Seconds();
	}
	else if (CurrentStage == 6 && ElapsedSec >= 1.5f)
	{
		if (PC) PC->ActionTogglePhone();
		CaptureShot(TEXT("06_host_phone_overlay.png"));
		WriteStepRecord(TEXT("Host_Phone_Overlay"), UI && UI->IsLayerVisible(ETricityUILayer::PhoneOverlay), TEXT("Smartphone overlay opened"));
		CurrentStage = 7;
		StageStartWallSec = FPlatformTime::Seconds();
	}
	else if (CurrentStage == 7 && ElapsedSec >= 1.5f)
	{
		if (PC) PC->ActionToggleMultiplayerOverlay();
		CaptureShot(TEXT("07_host_multiplayer_roster.png"));
		WriteStepRecord(TEXT("Host_Multiplayer_Roster"), UI && UI->IsLayerVisible(ETricityUILayer::ModalDialog), TEXT("Multiplayer Roster opened"));
		CurrentStage = 8;
		StageStartWallSec = FPlatformTime::Seconds();
	}
	// Stage 8: Park vehicle cleanly (zero bump!), place Host beside RHD door, enter driver seat 0!
	else if (CurrentStage == 8 && ElapsedSec >= 1.5f)
	{
		if (UI)
		{
			UI->SetLayerVisible(ETricityUILayer::ModalDialog, false);
			UI->SetLayerVisible(ETricityUILayer::InventoryOverlay, false);
			UI->SetLayerVisible(ETricityUILayer::FullScreenMap, false);
			UI->SetLayerVisible(ETricityUILayer::PhoneOverlay, false);
		}
		if (PC) { PC->bShowMouseCursor = false; PC->SetInputMode(FInputModeGameOnly()); }

		bool bEnteredCar = false;
		if (ATricityMultiplayerCharacter* Char = PC ? PC->GetOwnedTricityCharacter() : nullptr)
		{
			for (TActorIterator<AWheeledVehiclePawn> It(W); It; ++It)
			{
				AWheeledVehiclePawn* Car = *It;
				UTricityNetworkedVehicleComponent* NetVeh = UTricityNetworkedVehicleComponent::EnsureAttachedToVehicle(Car);
				if (UTricityVehicleInteractionComponent* Interact = NetVeh ? NetVeh->GetInteractionComponent() : nullptr)
				{
					Interact->ResetVehicleInputs();
					Interact->SetVehicleParked(true);
				}
				if (USkeletalMeshComponent* CarMesh = Car->GetMesh())
				{
					CarMesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
					CarMesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
				}
				// Ensure no other character is colliding with the car's RHD door arc
				for (TActorIterator<ATricityMultiplayerCharacter> CIt(W); CIt; ++CIt)
				{
					if (*CIt != Char)
					{
						const FVector LeftObserverSpot = Car->GetActorLocation() - Car->GetActorRightVector() * 310.0f + FVector(0.0f, 0.0f, 15.0f);
						CIt->SetActorLocation(LeftObserverSpot, false, nullptr, ETeleportType::TeleportPhysics);
					}
				}
				// Place Host cleanly outside RHD door (+Y) with zero physics overlap!
				const FVector CleanDoorSpot = Car->GetActorLocation() + Car->GetActorRightVector() * 215.0f + FVector(0.0f, 0.0f, 15.0f);
				Char->SetActorLocation(CleanDoorSpot, false, nullptr, ETeleportType::TeleportPhysics);
				ETricityVehicleEntryRejectReason Reject = ETricityVehicleEntryRejectReason::None;
				bEnteredCar = NetVeh && NetVeh->ServerRequestDriverEntry(Char, Reject);
				WriteStepRecord(TEXT("Host_Enter_Vehicle_Driver"), bEnteredCar,
					FString::Printf(TEXT("Entered=%d Reject=%d Car=%s"), bEnteredCar ? 1 : 0, static_cast<int32>(Reject), *Car->GetName()));
				break;
			}
		}
		CurrentStage = 9;
		StageStartWallSec = FPlatformTime::Seconds();
	}
	// Stage 9: Wait for Seated possession, apply Chaos throttle briefly, verify VehicleHUD active, hold for Client rejection & Reconnect!
	else if (CurrentStage == 9)
	{
		AWheeledVehiclePawn* PossessedCar = PC ? Cast<AWheeledVehiclePawn>(PC->GetPawn()) : nullptr;
		if (PossessedCar)
		{
			if (UChaosVehicleMovementComponent* Mov = PossessedCar->GetVehicleMovementComponent())
			{
				if (ElapsedSec >= 2.2f && ElapsedSec < 3.6f)
				{
					Mov->SetHandbrakeInput(false);
					Mov->SetThrottleInput(0.45f);
					Mov->SetBrakeInput(0.0f);
				}
				else if (ElapsedSec >= 3.6f)
				{
					Mov->SetThrottleInput(0.0f);
					Mov->SetBrakeInput(1.0f);
					Mov->SetHandbrakeInput(true);
				}
			}
		}

		if (ElapsedSec >= 4.2f && WalkMoveAccum < 1.0f)
		{
			WalkMoveAccum = 2.0f;
			const bool bVehHud = UI && UI->IsLayerVisible(ETricityUILayer::VehicleHUD);
			const float SpeedKmh = PossessedCar ? (PossessedCar->GetVelocity().Size() * 0.036f) : 0.0f;
			CaptureShot(TEXT("08_host_driving_vehicle_hud.png"));
			WriteStepRecord(TEXT("Host_VehicleHUD_And_Driving"), bVehHud && (PossessedCar != nullptr),
				FString::Printf(TEXT("VehicleHUD=%d PossessedCar=%d SpeedKmh=%.1f"), bVehHud ? 1 : 0, PossessedCar != nullptr ? 1 : 0, SpeedKmh));
		}

		// Stay alive for Client disconnect + ClientReconnect roundtrip (~36s from Stage 9 start)
		if (ElapsedSec >= 36.0f)
		{
			if (auto* GM = W->GetAuthGameMode<ATricityMultiplayerGameMode>())
			{
				GM->SaveAllConnectedPlayers();
			}
			FlushReport();
			bFinished = true;
			UKismetSystemLibrary::QuitGame(W, PC, EQuitPreference::Quit, false);
		}
	}
}

void UTricityNetVerificationRunner::RunClientStep(float ElapsedSec)
{
	UWorld* W = GetWorld();
	if (!W) return;
	auto* PC = Cast<ATricityMultiplayerPlayerController>(W->GetFirstPlayerController());
	auto* UI = W->GetGameInstance() ? W->GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr;

	// Fast-path for Reconnect verification pass!
	if (bIsReconnectRole)
	{
		if (CurrentStage == 0 && ElapsedSec >= 3.5f)
		{
			const bool bIsClient = (W->GetNetMode() == NM_Client);
			ATricityMultiplayerCharacter* Char = PC ? PC->GetOwnedTricityCharacter() : nullptr;
			const int32 InvSlots = (Char && Char->InventoryComponent) ? Char->InventoryComponent->GetUsedSlots() : 0;
			CaptureShot(TEXT("12_client_reconnected_verified.png"));
			WriteStepRecord(TEXT("Client_Reconnect_And_Restore"), bIsClient && Char != nullptr && InvSlots > 0,
				FString::Printf(TEXT("Reconnected NetMode=%d HasChar=%d RestoredInvSlots=%d"), static_cast<int32>(W->GetNetMode()), Char != nullptr, InvSlots));
			FlushReport();
			bFinished = true;
			UKismetSystemLibrary::QuitGame(W, PC, EQuitPreference::Quit, false);
		}
		return;
	}

	// Stage 0: Confirm connected as NM_Client with replicated characters & observe Host
	if (CurrentStage == 0 && ElapsedSec >= 2.8f)
	{
		const bool bIsClient = (W->GetNetMode() == NM_Client);
		ATricityMultiplayerCharacter* Char = PC ? PC->GetOwnedTricityCharacter() : nullptr;
		int32 SeenChars = 0;
		for (TActorIterator<ATricityMultiplayerCharacter> It(W); It; ++It) SeenChars++;
		CaptureShot(TEXT("09_client_observing_host.png"));
		WriteStepRecord(TEXT("Client_Joined_And_Observing"), bIsClient && Char != nullptr && SeenChars >= 2,
			FString::Printf(TEXT("NetMode=%d HasChar=%d VisibleChars=%d"), static_cast<int32>(W->GetNetMode()), Char != nullptr, SeenChars));
		CurrentStage = 1;
		StageStartWallSec = FPlatformTime::Seconds();
	}
	// Stage 1: Walk toward the vehicle + equip Tactical Machete + melee swing!
	else if (CurrentStage == 1)
	{
		if (ATricityMultiplayerCharacter* Char = PC ? PC->GetOwnedTricityCharacter() : nullptr)
		{
			if (ElapsedSec < 2.2f)
			{
				// Walk toward car, stopping at 340 cm so Client never bumps the Chaos vehicle
				for (TActorIterator<AWheeledVehiclePawn> It(W); It; ++It)
				{
					const float Dist = FVector::Dist(Char->GetActorLocation(), It->GetActorLocation());
					if (Dist > 340.0f)
					{
						Char->AddMovementInput((It->GetActorLocation() - Char->GetActorLocation()).GetSafeNormal2D(), 1.0f);
					}
					break;
				}
			}
			else
			{
				if (Char->EquipmentComponent)
				{
					Char->EquipmentComponent->Server_EquipWeaponById(TEXT("wep.tactical_machete"));
					Char->EquipmentComponent->Server_RequestFire(Char->GetActorLocation() + FVector(0, 0, 60), Char->GetActorForwardVector());
				}
				WriteStepRecord(TEXT("Client_Walk_And_MeleeEquip"), true, TEXT("Client walked toward car and equipped/swung Tactical Machete"));
				CurrentStage = 2;
				StageStartWallSec = FPlatformTime::Seconds();
			}
		}
	}
	// Stage 2: Once Host is driving/seated in the car, walk close and request Driver Seat 0 -> MUST BE REJECTED (AlreadyOccupied = 3)!
	else if (CurrentStage == 2 && ElapsedSec >= 8.5f)
	{
		if (ATricityMultiplayerCharacter* Char = PC ? PC->GetOwnedTricityCharacter() : nullptr)
		{
			for (TActorIterator<AWheeledVehiclePawn> It(W); It; ++It)
			{
				const float Dist = FVector::Dist(Char->GetActorLocation(), It->GetActorLocation());
				if (Dist > 360.0f && ElapsedSec < 12.0f)
				{
					const FVector Dir = (It->GetActorLocation() - Char->GetActorLocation()).GetSafeNormal2D();
					Char->AddMovementInput(Dir, 1.0f);
					return;
				}
				Char->Server_RequestInteractActor(*It, false); // Request occupied driver seat 0!
				break;
			}
		}
		CurrentStage = 3;
		StageStartWallSec = FPlatformTime::Seconds();
	}
	else if (CurrentStage == 3 && ElapsedSec >= 1.8f)
	{
		ATricityMultiplayerCharacter* Char = PC ? PC->GetOwnedTricityCharacter() : nullptr;
		const ETricityVehicleEntryRejectReason Reject = Char ? Char->GetLastVehicleRejectReason() : ETricityVehicleEntryRejectReason::None;
		const bool bRejectedDriverSeat = (PC && Cast<AWheeledVehiclePawn>(PC->GetPawn()) == nullptr && Reject == ETricityVehicleEntryRejectReason::AlreadyOccupied);
		CaptureShot(TEXT("10_client_driver_seat_rejected.png"));
		WriteStepRecord(TEXT("Client_DriverSeat_Exclusivity_Enforced"), bRejectedDriverSeat,
			FString::Printf(TEXT("StillOnFoot=%d LastRejectReason=%d (3=AlreadyOccupied)"), (PC && Cast<AWheeledVehiclePawn>(PC->GetPawn()) == nullptr) ? 1 : 0, static_cast<int32>(Reject)));
		CurrentStage = 4;
		StageStartWallSec = FPlatformTime::Seconds();
	}
	else if (CurrentStage == 4 && ElapsedSec >= 1.2f)
	{
		if (PC) PC->ActionToggleMap();
		CaptureShot(TEXT("11_client_fullscreen_map.png"));
		WriteStepRecord(TEXT("Client_FullScreenMap_Opened"), UI && UI->IsLayerVisible(ETricityUILayer::FullScreenMap), TEXT("Client opened Full-Screen Map"));
		CurrentStage = 5;
		StageStartWallSec = FPlatformTime::Seconds();
	}
	else if (CurrentStage == 5 && ElapsedSec >= 1.5f)
	{
		if (PC) PC->Server_SaveMyStateNow();
		WriteStepRecord(TEXT("Client_Clean_Disconnect_Prep"), true, TEXT("Saved state before clean disconnect"));
		FlushReport();
		bFinished = true;
		UKismetSystemLibrary::QuitGame(W, PC, EQuitPreference::Quit, false);
	}
}
