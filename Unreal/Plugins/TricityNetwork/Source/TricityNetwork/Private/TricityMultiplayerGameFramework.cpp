#include "TricityMultiplayerGameFramework.h"
#include "TricityNetworkModule.h"
#include "TricityGameInstance.h"
#include "TricitySessionSubsystem.h"
#include "TricityMultiplayerCharacter.h"
#include "TricityNetworkedVehicleComponent.h"
#include "TricityInventoryComponent.h"
#include "TricityEquipmentManagerComponent.h"
#include "TricityHealthComponent.h"
#include "TricityVehicleInteractionComponent.h"
#include "TricityVehicleOccupantComponent.h"
#include "TricityVehicleBase.h"
#include "TricityPersistentVehicleRegistry.h"
#include "TricityUIManagerSubsystem.h"
#include "TricityMapDataSubsystem.h"
#include "TricityPhoneSubsystem.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/PlatformMemory.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Net/UnrealNetwork.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "WheeledVehiclePawn.h"

// ---------------- PlayerState ----------------
ATricityMultiplayerPlayerState::ATricityMultiplayerPlayerState()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	NetUpdateFrequency = 10.0f;
}

void ATricityMultiplayerPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATricityMultiplayerPlayerState, TricityPlayerId);
	DOREPLIFETIME(ATricityMultiplayerPlayerState, DisplayHandle);
	DOREPLIFETIME(ATricityMultiplayerPlayerState, PlayerLevel);
	DOREPLIFETIME(ATricityMultiplayerPlayerState, CurrencyINR);
	DOREPLIFETIME(ATricityMultiplayerPlayerState, ReputationPoints);
	DOREPLIFETIME(ATricityMultiplayerPlayerState, bIsDrivingVehicle);
	DOREPLIFETIME(ATricityMultiplayerPlayerState, ActiveWeaponLabel);
	DOREPLIFETIME(ATricityMultiplayerPlayerState, HealthNormalized);
}

// ---------------- GameState ----------------
ATricityMultiplayerGameState::ATricityMultiplayerGameState()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
}

void ATricityMultiplayerGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATricityMultiplayerGameState, SessionTitle);
	DOREPLIFETIME(ATricityMultiplayerGameState, ActiveRegionName);
	DOREPLIFETIME(ATricityMultiplayerGameState, ServerTickRateHz);
	DOREPLIFETIME(ATricityMultiplayerGameState, ServerFrameTimeMs);
	DOREPLIFETIME(ATricityMultiplayerGameState, ConnectedPlayerCount);
	DOREPLIFETIME(ATricityMultiplayerGameState, MaxPlayers);
	DOREPLIFETIME(ATricityMultiplayerGameState, ActiveReplicatedActorCount);
}

void ATricityMultiplayerGameState::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority()) return;

	DiagAccumSec += DeltaSeconds;
	DiagFrames++;
	if (DiagAccumSec >= 0.5f)
	{
		ServerTickRateHz = static_cast<float>(DiagFrames) / DiagAccumSec;
		ServerFrameTimeMs = (DiagAccumSec / FMath::Max(1, DiagFrames)) * 1000.0f;
		ConnectedPlayerCount = PlayerArray.Num();

		int32 RepCount = 0;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (It->GetIsReplicated()) RepCount++;
		}
		ActiveReplicatedActorCount = RepCount;

		// Keep PlayerState telemetry synchronized cleanly on authority
		for (APlayerState* BasePS : PlayerArray)
		{
			ATricityMultiplayerPlayerState* TPS = Cast<ATricityMultiplayerPlayerState>(BasePS);
			if (!TPS) continue;
			APawn* P = TPS->GetPawn();
			TPS->bIsDrivingVehicle = (Cast<AWheeledVehiclePawn>(P) != nullptr);
			if (ATricityMultiplayerCharacter* Char = Cast<ATricityMultiplayerCharacter>(P))
			{
				if (Char->EquipmentComponent) TPS->ActiveWeaponLabel = Char->EquipmentComponent->GetEquippedDisplayName();
				if (Char->HealthComponent) TPS->HealthNormalized = Char->HealthComponent->GetHealthNormalized();
			}
		}

		DiagAccumSec = 0.0f;
		DiagFrames = 0;
	}
}

// ---------------- PlayerController ----------------
ATricityMultiplayerPlayerController::ATricityMultiplayerPlayerController()
{
}

void ATricityMultiplayerPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalController() && !IsRunningDedicatedServer())
	{
		if (UTricityUIManagerSubsystem* UI = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr)
		{
			UI->SetGameplayContext(false, false);
			UI->SetLayerVisible(ETricityUILayer::GameplayHUD, true);
		}
		if (UTricityMapDataSubsystem* MapSys = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityMapDataSubsystem>() : nullptr)
		{
			MapSys->EnsureDefaultMapDataLoaded();
		}
	}
}

void ATricityMultiplayerPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (!InputComponent) return;

	// Standard bindings guaranteed to work cleanly out-of-the-box without requiring manual Blueprint IMC wiring
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionInteract);
	InputComponent->BindKey(EKeys::G, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionInteractPassenger);
	InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ATricityMultiplayerPlayerController::JumpPressed);
	InputComponent->BindKey(EKeys::SpaceBar, IE_Released, this, &ATricityMultiplayerPlayerController::JumpReleased);
	InputComponent->BindKey(EKeys::LeftShift, IE_Pressed, this, &ATricityMultiplayerPlayerController::SprintPressed);
	InputComponent->BindKey(EKeys::LeftShift, IE_Released, this, &ATricityMultiplayerPlayerController::SprintReleased);
	InputComponent->BindKey(EKeys::C, IE_Pressed, this, &ATricityMultiplayerPlayerController::CrouchPressed);
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionFireWeapon);
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionAimPressed);
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Released, this, &ATricityMultiplayerPlayerController::ActionAimReleased);
	InputComponent->BindKey(EKeys::R, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionReloadWeapon);
	InputComponent->BindKey(EKeys::One, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionEquipSlot1);
	InputComponent->BindKey(EKeys::Two, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionEquipSlot2);
	InputComponent->BindKey(EKeys::Three, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionEquipSlot3);
	InputComponent->BindKey(EKeys::I, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionToggleInventory);
	InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionToggleInventory);
	InputComponent->BindKey(EKeys::M, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionToggleMap);
	InputComponent->BindKey(EKeys::P, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionTogglePhone);
	InputComponent->BindKey(EKeys::F6, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionToggleMultiplayerOverlay);
	InputComponent->BindKey(EKeys::F10, IE_Pressed, this, &ATricityMultiplayerPlayerController::ActionTogglePauseMenu);
}

ATricityMultiplayerCharacter* ATricityMultiplayerPlayerController::GetOwnedTricityCharacter() const
{
	if (ATricityMultiplayerCharacter* Cur = Cast<ATricityMultiplayerCharacter>(GetPawn()))
	{
		return Cur;
	}
	return CachedTricityCharacter.Get();
}

void ATricityMultiplayerPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (ATricityMultiplayerCharacter* Cur = Cast<ATricityMultiplayerCharacter>(GetPawn()))
	{
		CachedTricityCharacter = Cur;
		// Smooth keyboard WASD + Mouse look when on foot and not in modal UI
		if (IsLocalController() && !bShowMouseCursor)
		{
			float Fwd = 0.0f, Right = 0.0f;
			if (IsInputKeyDown(EKeys::W)) Fwd += 1.0f;
			if (IsInputKeyDown(EKeys::S)) Fwd -= 1.0f;
			if (IsInputKeyDown(EKeys::D)) Right += 1.0f;
			if (IsInputKeyDown(EKeys::A)) Right -= 1.0f;
			if (!FMath::IsNearlyZero(Fwd)) MoveForward(Fwd);
			if (!FMath::IsNearlyZero(Right)) MoveRight(Right);

			float MouseDX = 0.0f, MouseDY = 0.0f;
			GetInputMouseDelta(MouseDX, MouseDY);
			if (!FMath::IsNearlyZero(MouseDX)) TurnYaw(MouseDX * 0.65f);
			if (!FMath::IsNearlyZero(MouseDY)) LookUpPitch(-MouseDY * 0.65f);
		}
	}
	UpdateVehicleUIContext();
}

void ATricityMultiplayerPlayerController::UpdateVehicleUIContext()
{
	if (!IsLocalController() || IsRunningDedicatedServer()) return;
	const bool bDrivingNow = (Cast<AWheeledVehiclePawn>(GetPawn()) != nullptr);
	if (bDrivingNow != bLastDrivingState)
	{
		bLastDrivingState = bDrivingNow;
		if (UTricityUIManagerSubsystem* UI = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr)
		{
			UI->SetGameplayContext(bDrivingNow, false);
		}
	}
}

void ATricityMultiplayerPlayerController::MoveForward(float Value)
{
	if (APawn* P = GetPawn())
	{
		const FRotator YawRot(0.0f, GetControlRotation().Yaw, 0.0f);
		P->AddMovementInput(FRotationMatrix(YawRot).GetUnitAxis(EAxis::X), Value);
	}
}

void ATricityMultiplayerPlayerController::MoveRight(float Value)
{
	if (APawn* P = GetPawn())
	{
		const FRotator YawRot(0.0f, GetControlRotation().Yaw, 0.0f);
		P->AddMovementInput(FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y), Value);
	}
}

void ATricityMultiplayerPlayerController::TurnYaw(float Value) { AddYawInput(Value); }
void ATricityMultiplayerPlayerController::LookUpPitch(float Value) { AddPitchInput(Value); }
void ATricityMultiplayerPlayerController::JumpPressed() { if (ACharacter* C = Cast<ACharacter>(GetPawn())) C->Jump(); }
void ATricityMultiplayerPlayerController::JumpReleased() { if (ACharacter* C = Cast<ACharacter>(GetPawn())) C->StopJumping(); }
void ATricityMultiplayerPlayerController::SprintPressed() { if (auto* C = Cast<ATricityMultiplayerCharacter>(GetPawn())) C->RequestSetSprinting(true); }
void ATricityMultiplayerPlayerController::SprintReleased() { if (auto* C = Cast<ATricityMultiplayerCharacter>(GetPawn())) C->RequestSetSprinting(false); }
void ATricityMultiplayerPlayerController::CrouchPressed() { if (auto* C = Cast<ATricityMultiplayerCharacter>(GetPawn())) C->ToggleCrouch(); }

void ATricityMultiplayerPlayerController::ActionInteract()
{
	if (Cast<AWheeledVehiclePawn>(GetPawn()) != nullptr)
	{
		Server_RequestExitPossessedVehicle();
		return;
	}
	if (ATricityMultiplayerCharacter* Char = Cast<ATricityMultiplayerCharacter>(GetPawn()))
	{
		Char->RequestInteractNearest(false);
	}
}

void ATricityMultiplayerPlayerController::ActionInteractPassenger()
{
	if (ATricityMultiplayerCharacter* Char = Cast<ATricityMultiplayerCharacter>(GetPawn()))
	{
		Char->RequestInteractNearest(true);
	}
}

void ATricityMultiplayerPlayerController::Server_RequestExitPossessedVehicle_Implementation()
{
	if (!HasAuthority()) return;
	if (AWheeledVehiclePawn* Veh = Cast<AWheeledVehiclePawn>(GetPawn()))
	{
		if (UTricityVehicleInteractionComponent* Interact = Veh->FindComponentByClass<UTricityVehicleInteractionComponent>())
		{
			if (ACharacter* DriverChar = Interact->GetSeatOccupant(0))
			{
				if (UTricityVehicleOccupantComponent* Occ = DriverChar->FindComponentByClass<UTricityVehicleOccupantComponent>())
				{
					ETricityVehicleEntryRejectReason Reject = ETricityVehicleEntryRejectReason::None;
					Occ->TryExitVehicle(false, Reject);
				}
			}
		}
	}
}

void ATricityMultiplayerPlayerController::ActionFireWeapon()
{
	if (bShowMouseCursor) return;
	if (ATricityMultiplayerCharacter* Char = Cast<ATricityMultiplayerCharacter>(GetPawn()))
	{
		if (Char->EquipmentComponent)
		{
			FVector ViewLoc; FRotator ViewRot;
			GetPlayerViewPoint(ViewLoc, ViewRot);
			if (Char->EquipmentComponent->IsRangedWeaponReady() && Char->EquipmentComponent->GetMagAmmo() > 0 && !Char->EquipmentComponent->IsReloading())
			{
				Char->EquipmentComponent->NotifyLocalShotFired();
				Char->ApplyLocalFireRecoil();
			}
			Char->EquipmentComponent->Server_RequestFire(ViewLoc, ViewRot.Vector());
		}
	}
}

void ATricityMultiplayerPlayerController::ActionAimPressed()
{
	if (bShowMouseCursor) return;
	if (ATricityMultiplayerCharacter* Char = Cast<ATricityMultiplayerCharacter>(GetPawn()))
	{
		Char->RequestSetAiming(true);
	}
}

void ATricityMultiplayerPlayerController::ActionAimReleased()
{
	if (ATricityMultiplayerCharacter* Char = Cast<ATricityMultiplayerCharacter>(GetPawn()))
	{
		Char->RequestSetAiming(false);
	}
}

void ATricityMultiplayerPlayerController::ActionReloadWeapon()
{
	if (ATricityMultiplayerCharacter* Char = Cast<ATricityMultiplayerCharacter>(GetPawn()))
	{
		if (Char->EquipmentComponent)
		{
			Char->EquipmentComponent->Server_RequestReload();
		}
	}
}

void ATricityMultiplayerPlayerController::ActionEquipSlot1()
{
	if (ATricityMultiplayerCharacter* Char = Cast<ATricityMultiplayerCharacter>(GetPawn()))
	{
		if (Char->EquipmentComponent) Char->EquipmentComponent->Server_EquipWeaponById(TEXT("wep.vektor_p9"));
	}
}

void ATricityMultiplayerPlayerController::ActionEquipSlot2()
{
	if (ATricityMultiplayerCharacter* Char = Cast<ATricityMultiplayerCharacter>(GetPawn()))
	{
		if (Char->EquipmentComponent) Char->EquipmentComponent->Server_EquipWeaponById(TEXT("wep.tactical_machete"));
	}
}

void ATricityMultiplayerPlayerController::ActionEquipSlot3()
{
	if (ATricityMultiplayerCharacter* Char = Cast<ATricityMultiplayerCharacter>(GetPawn()))
	{
		if (Char->EquipmentComponent) Char->EquipmentComponent->Server_EquipWeaponById(TEXT("wep.tricity_carbine"));
	}
}

static void ToggleTricityUILayerWithFocus(APlayerController* PC, ETricityUILayer Layer)
{
	if (!PC || !PC->GetGameInstance()) return;
	UTricityUIManagerSubsystem* UI = PC->GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>();
	if (!UI) return;
	const bool bNewVis = !UI->IsLayerVisible(Layer);
	// Close competing full-screen / modal overlays cleanly
	if (bNewVis && Layer != ETricityUILayer::GameplayHUD)
	{
		UI->SetLayerVisible(ETricityUILayer::InventoryOverlay, false);
		UI->SetLayerVisible(ETricityUILayer::FullScreenMap, false);
		UI->SetLayerVisible(ETricityUILayer::PhoneOverlay, false);
		UI->SetLayerVisible(ETricityUILayer::PauseMenu, false);
	}
	UI->SetLayerVisible(Layer, bNewVis);
	PC->bShowMouseCursor = bNewVis;
	if (bNewVis)
	{
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}
	else
	{
		PC->SetInputMode(FInputModeGameOnly());
	}
}

void ATricityMultiplayerPlayerController::ActionToggleInventory() { ToggleTricityUILayerWithFocus(this, ETricityUILayer::InventoryOverlay); }
void ATricityMultiplayerPlayerController::ActionToggleMap() { ToggleTricityUILayerWithFocus(this, ETricityUILayer::FullScreenMap); }
void ATricityMultiplayerPlayerController::ActionTogglePhone() { ToggleTricityUILayerWithFocus(this, ETricityUILayer::PhoneOverlay); }
void ATricityMultiplayerPlayerController::ActionTogglePauseMenu() { ToggleTricityUILayerWithFocus(this, ETricityUILayer::PauseMenu); }
void ATricityMultiplayerPlayerController::ActionToggleMultiplayerOverlay() { ToggleTricityUILayerWithFocus(this, ETricityUILayer::ModalDialog); }

// ---- Exec Console Commands ----
void ATricityMultiplayerPlayerController::TricityHostLAN(const FString& MapPath)
{
	if (auto* Sess = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricitySessionSubsystem>() : nullptr)
		Sess->HostLANSession(MapPath);
}

void ATricityMultiplayerPlayerController::TricityJoinIP(const FString& Address)
{
	if (auto* Sess = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricitySessionSubsystem>() : nullptr)
		Sess->JoinDirectIP(Address);
}

void ATricityMultiplayerPlayerController::TricityFindLAN()
{
	if (auto* Sess = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricitySessionSubsystem>() : nullptr)
		Sess->FindLANSessions();
}

void ATricityMultiplayerPlayerController::TricityDisconnect()
{
	Server_SaveMyStateNow();
	if (auto* Sess = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricitySessionSubsystem>() : nullptr)
		Sess->DisconnectSession();
}

void ATricityMultiplayerPlayerController::TricityReconnect()
{
	if (auto* Sess = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricitySessionSubsystem>() : nullptr)
		Sess->ReconnectLastSession();
}

void ATricityMultiplayerPlayerController::TricityInteract() { ActionInteract(); }

void ATricityMultiplayerPlayerController::TricityEquip(const FString& WeaponId)
{
	if (ATricityMultiplayerCharacter* Char = GetOwnedTricityCharacter())
	{
		if (Char->EquipmentComponent) Char->EquipmentComponent->Server_EquipWeaponById(FName(*WeaponId));
	}
}

void ATricityMultiplayerPlayerController::TricityFire()
{
	if (ATricityMultiplayerCharacter* Char = GetOwnedTricityCharacter())
	{
		if (Char->EquipmentComponent)
		{
			const FVector Origin = Char->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f);
			Char->EquipmentComponent->Server_RequestFire(Origin, Char->GetActorForwardVector());
		}
	}
}

void ATricityMultiplayerPlayerController::TricityAim(bool bEnable)
{
	if (ATricityMultiplayerCharacter* Char = GetOwnedTricityCharacter())
	{
		Char->RequestSetAiming(bEnable);
	}
}

void ATricityMultiplayerPlayerController::TricityReload() { ActionReloadWeapon(); }

void ATricityMultiplayerPlayerController::TricityTransferToNearestPlayer(const FString& ItemId, int32 Quantity)
{
	Server_TransferItemToNearestPlayer(FName(*ItemId), Quantity, FGuid::NewGuid().ToString(EGuidFormats::Digits));
}

void ATricityMultiplayerPlayerController::Server_TransferItemToNearestPlayer_Implementation(FName ItemId, int32 Quantity, const FString& TxNonce)
{
	ATricityMultiplayerCharacter* SrcChar = GetOwnedTricityCharacter();
	if (!HasAuthority() || !SrcChar || !SrcChar->InventoryComponent || Quantity <= 0) return;

	ATricityMultiplayerCharacter* NearestPeer = nullptr;
	float BestDist = 600.0f;
	for (TActorIterator<ATricityMultiplayerCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == SrcChar) continue;
		const float D = FVector::Dist(SrcChar->GetActorLocation(), It->GetActorLocation());
		if (D < BestDist) { BestDist = D; NearestPeer = *It; }
	}
	if (!NearestPeer || !NearestPeer->InventoryComponent) return;

	for (const auto& Entry : SrcChar->InventoryComponent->GetReplicatedItems())
	{
		if (Entry.ItemId == ItemId && Entry.Quantity >= Quantity)
		{
			SrcChar->InventoryComponent->TransferItemTo(Entry.InstanceUid, Quantity, NearestPeer->InventoryComponent, TxNonce);
			break;
		}
	}
}

void ATricityMultiplayerPlayerController::Server_SaveMyStateNow_Implementation()
{
	if (!HasAuthority()) return;
	ATricityMultiplayerPlayerState* TPS = GetPlayerState<ATricityMultiplayerPlayerState>();
	ATricityMultiplayerCharacter* Char = GetOwnedTricityCharacter();
	if (TPS && Char && GetGameInstance())
	{
		if (UTricityPersistenceSubsystem* Persist = GetGameInstance()->GetSubsystem<UTricityPersistenceSubsystem>())
		{
			Persist->SavePlayerInventoryNow(TPS->TricityPlayerId, TPS->DisplayHandle, Char->InventoryComponent, Char->GetActorLocation(), Char->GetActorRotation().Yaw);
		}
	}
}

void ATricityMultiplayerPlayerController::TricityOpenUI(const FString& LayerName)
{
	if (LayerName.Equals(TEXT("Inventory"), ESearchCase::IgnoreCase)) ActionToggleInventory();
	else if (LayerName.Equals(TEXT("Map"), ESearchCase::IgnoreCase)) ActionToggleMap();
	else if (LayerName.Equals(TEXT("Phone"), ESearchCase::IgnoreCase)) ActionTogglePhone();
	else if (LayerName.Equals(TEXT("Menu"), ESearchCase::IgnoreCase)) ActionTogglePauseMenu();
	else if (LayerName.Equals(TEXT("Multiplayer"), ESearchCase::IgnoreCase)) ActionToggleMultiplayerOverlay();
}

void ATricityMultiplayerPlayerController::TricityDumpTelemetry(const FString& OutJsonPath)
{
	UWorld* W = GetWorld();
	if (!W) return;
	TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("timestamp_utc"), FDateTime::UtcNow().ToIso8601());
	Root->SetStringField(TEXT("net_mode"), W->GetNetMode() == NM_ListenServer ? TEXT("ListenServer") : (W->GetNetMode() == NM_Client ? TEXT("Client") : (W->GetNetMode() == NM_DedicatedServer ? TEXT("DedicatedServer") : TEXT("Standalone"))));
	Root->SetStringField(TEXT("map"), W->GetMapName());

	const FPlatformMemoryStats Mem = FPlatformMemory::GetStats();
	Root->SetNumberField(TEXT("ram_used_mb"), static_cast<double>(Mem.UsedPhysical) / (1024.0 * 1024.0));

	if (ATricityMultiplayerGameState* GS = W->GetGameState<ATricityMultiplayerGameState>())
	{
		Root->SetNumberField(TEXT("connected_players"), GS->ConnectedPlayerCount);
		Root->SetNumberField(TEXT("server_tick_hz"), GS->ServerTickRateHz);
		Root->SetNumberField(TEXT("server_frame_ms"), GS->ServerFrameTimeMs);
		Root->SetNumberField(TEXT("replicated_actors"), GS->ActiveReplicatedActorCount);
	}
	if (UNetDriver* ND = W->GetNetDriver())
	{
		Root->SetNumberField(TEXT("in_bytes_per_sec"), ND->InBytesPerSecond);
		Root->SetNumberField(TEXT("out_bytes_per_sec"), ND->OutBytesPerSecond);
		Root->SetNumberField(TEXT("client_connections"), ND->ClientConnections.Num());
	}
	if (ATricityMultiplayerPlayerState* PS = GetPlayerState<ATricityMultiplayerPlayerState>())
	{
		Root->SetStringField(TEXT("local_player_id"), PS->TricityPlayerId);
		Root->SetNumberField(TEXT("ping_ms"), PS->GetPingInMilliseconds());
		Root->SetBoolField(TEXT("is_driving"), PS->bIsDrivingVehicle);
	}
	if (ATricityMultiplayerCharacter* Char = GetOwnedTricityCharacter())
	{
		Root->SetStringField(TEXT("char_loc_cm"), Char->GetActorLocation().ToCompactString());
		Root->SetNumberField(TEXT("inv_slots"), Char->InventoryComponent ? Char->InventoryComponent->GetUsedSlots() : 0);
		Root->SetStringField(TEXT("equipped_weapon"), Char->EquipmentComponent ? Char->EquipmentComponent->GetEquippedDisplayName() : TEXT("None"));
		Root->SetNumberField(TEXT("mag_ammo"), Char->EquipmentComponent ? Char->EquipmentComponent->GetMagAmmo() : 0);
		Root->SetNumberField(TEXT("health"), Char->HealthComponent ? Char->HealthComponent->GetHealth() : 0.0f);
		Root->SetNumberField(TEXT("last_vehicle_reject"), static_cast<int32>(Char->GetLastVehicleRejectReason()));
	}

	FString OutStr;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutStr);
	FJsonSerializer::Serialize(Root.ToSharedRef(), Writer);

	const FString TargetFile = OutJsonPath.IsEmpty()
		? FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TricityNetTelemetry"), FString::Printf(TEXT("telemetry_%s.json"), *FDateTime::UtcNow().ToString(TEXT("%Y%m%d_%H%M%S"))))
		: OutJsonPath;
	FFileHelper::SaveStringToFile(OutStr, *TargetFile);
	UE_LOG(LogTricityNet, Log, TEXT("TRICITY_TELEMETRY_DUMP %s -> %s"), *TargetFile, *OutStr);
}

void ATricityMultiplayerPlayerController::TricitySelectDest(const FString& DestId)
{
	if (UTricityMapDataSubsystem* MapSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityMapDataSubsystem>() : nullptr)
	{
		const FVector Loc = GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector;
		const bool bOk = MapSub->SelectDestinationById(FName(*DestId), Loc, ETricityNavMode::Vehicle);
		UE_LOG(LogTricityNet, Log, TEXT("TricitySelectDest(%s) -> %s (RemM=%.1f)"),
			*DestId, bOk ? TEXT("OK") : TEXT("FAIL"), MapSub->GetGpsLiveState().RemainingDistanceM);
	}
}

void ATricityMultiplayerPlayerController::TricityCycleVehicleCam()
{
	if (ATricityVehicleBase* Hero = Cast<ATricityVehicleBase>(GetPawn()))
	{
		Hero->CycleCameraMode();
	}
}

void ATricityMultiplayerPlayerController::TricityToggleHeadlights()
{
	if (ATricityVehicleBase* Hero = Cast<ATricityVehicleBase>(GetPawn()))
	{
		Hero->CycleHeadlightMode();
	}
}

void ATricityMultiplayerPlayerController::TricitySetIndicator(int32 Mode)
{
	if (ATricityVehicleBase* Hero = Cast<ATricityVehicleBase>(GetPawn()))
	{
		Hero->SetIndicatorMode(static_cast<ETricityIndicatorMode>(FMath::Clamp(Mode, 0, 3)));
	}
}

void ATricityMultiplayerPlayerController::TricityHolster()
{
	if (ATricityMultiplayerCharacter* Char = GetOwnedTricityCharacter())
	{
		if (Char->EquipmentComponent)
		{
			Char->EquipmentComponent->ToggleHolster();
		}
	}
}

void ATricityMultiplayerPlayerController::TricityWeaponWheel()
{
	if (UTricityUIManagerSubsystem* UI = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr)
	{
		const bool bNow = !UI->IsLayerVisible(ETricityUILayer::InteractionPrompt);
		UI->SetLayerVisible(ETricityUILayer::InteractionPrompt, bNow);
	}
}

void ATricityMultiplayerPlayerController::TricityEnterInteriorHandoff(const FString& BuildingId)
{
	if (UWorld* W = GetWorld())
	{
		if (UTricityPersistentVehicleRegistrySubsystem* Reg = W->GetSubsystem<UTricityPersistentVehicleRegistrySubsystem>())
		{
			FTricityInteriorPlayerHandoff H;
			if (ATricityMultiplayerPlayerState* TPS = GetPlayerState<ATricityMultiplayerPlayerState>())
			{
				H.PlayerId = TPS->TricityPlayerId;
			}
			H.BuildingId = BuildingId;
			H.EntranceId = BuildingId + TEXT("/ENT_EXT");
			if (ATricityMultiplayerCharacter* Char = GetOwnedTricityCharacter())
			{
				if (Char->EquipmentComponent)
				{
					H.EquippedWeaponId = Char->EquipmentComponent->GetEquippedWeaponId();
					H.bWeaponHolstered = Char->EquipmentComponent->IsHolstered();
				}
			}
			const bool bRetained = Reg->NotifyPlayerEnteredBuildingInterior(H);
			UE_LOG(LogTricityNet, Log, TEXT("TricityEnterInteriorHandoff(%s) -> VehicleRetained=%d"), *BuildingId, bRetained ? 1 : 0);
		}
	}
}

void ATricityMultiplayerPlayerController::TricityExitInteriorHandoff(const FString& BuildingId)
{
	if (UWorld* W = GetWorld())
	{
		if (UTricityPersistentVehicleRegistrySubsystem* Reg = W->GetSubsystem<UTricityPersistentVehicleRegistrySubsystem>())
		{
			FString Pid;
			if (ATricityMultiplayerPlayerState* TPS = GetPlayerState<ATricityMultiplayerPlayerState>())
			{
				Pid = TPS->TricityPlayerId;
			}
			Reg->NotifyPlayerExitedBuildingInterior(Pid, BuildingId);
		}
	}
}

// ---------------- GameMode ----------------
ATricityMultiplayerGameMode::ATricityMultiplayerGameMode()
{
	DefaultPawnClass = ATricityMultiplayerCharacter::StaticClass();
	PlayerControllerClass = ATricityMultiplayerPlayerController::StaticClass();
	PlayerStateClass = ATricityMultiplayerPlayerState::StaticClass();
	GameStateClass = ATricityMultiplayerGameState::StaticClass();
}

void ATricityMultiplayerGameMode::BeginPlay()
{
	Super::BeginPlay();
	EnsureNetworkLabVehiclesBound();
}

void ATricityMultiplayerGameMode::EnsureNetworkLabVehiclesBound()
{
	int32 Ord = 1;
	for (TActorIterator<AWheeledVehiclePawn> It(GetWorld()); It; ++It)
	{
		UTricityNetworkedVehicleComponent::EnsureAttachedToVehicle(*It, FName(*FString::Printf(TEXT("veh_sports_%02d"), Ord++)));
	}
}

AActor* ATricityMultiplayerGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	TArray<APlayerStart*> Starts;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		Starts.Add(*It);
	}
	if (Starts.Num() > 0)
	{
		APlayerStart* Chosen = Starts[NextSpawnRotationIndex % Starts.Num()];
		NextSpawnRotationIndex++;
		return Chosen;
	}
	return Super::ChoosePlayerStart_Implementation(Player);
}

void ATricityMultiplayerGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (!NewPlayer) return;

	FString RequestedId;
	FParse::Value(FCommandLine::Get(), TEXT("-TricityPlayerId="), RequestedId);
	const int32 Ord = NextAssignedPlayerOrdinal++;
	const FString AssignedId = (!RequestedId.IsEmpty() && Ord == 1)
		? RequestedId
		: FString::Printf(TEXT("plr_tricity_%02d"), Ord);

	if (ATricityMultiplayerPlayerState* TPS = NewPlayer->GetPlayerState<ATricityMultiplayerPlayerState>())
	{
		TPS->TricityPlayerId = AssignedId;
		TPS->DisplayHandle = (Ord == 1) ? TEXT("Player_Arjun98") : FString::Printf(TEXT("Player_Kabir%02d"), Ord);
		TPS->SetPlayerName(TPS->DisplayHandle);
	}

	if (ATricityMultiplayerCharacter* Char = Cast<ATricityMultiplayerCharacter>(NewPlayer->GetPawn()))
	{
		bool bRestored = false;
		if (UTricityPersistenceSubsystem* Persist = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityPersistenceSubsystem>() : nullptr)
		{
			FTricityPlayerPersistenceRecord Rec;
			if (Persist->RestorePlayerInventory(AssignedId, Char->InventoryComponent, Rec))
			{
				bRestored = true;
			}
		}
		if (!bRestored)
		{
			Char->GrantStarterLoadoutIfEmpty();
		}
	}

	UE_LOG(LogTricityNet, Log, TEXT("ATricityMultiplayerGameMode::PostLogin -> %s (TotalPlayers=%d)"),
		*AssignedId, GetNumPlayers());
}

void ATricityMultiplayerGameMode::Logout(AController* Exiting)
{
	if (APlayerController* PC = Cast<APlayerController>(Exiting))
	{
		ATricityMultiplayerPlayerState* TPS = PC->GetPlayerState<ATricityMultiplayerPlayerState>();
		ATricityMultiplayerCharacter* Char = Cast<ATricityMultiplayerCharacter>(PC->GetPawn());
		if (!Char)
		{
			if (ATricityMultiplayerPlayerController* TPC = Cast<ATricityMultiplayerPlayerController>(PC))
			{
				Char = TPC->GetOwnedTricityCharacter();
			}
		}

		// Safely stop & release any Chaos vehicle occupied by the disconnecting player!
		if (Char)
		{
			for (TActorIterator<AWheeledVehiclePawn> It(GetWorld()); It; ++It)
			{
				if (UTricityNetworkedVehicleComponent* NetVeh = It->FindComponentByClass<UTricityNetworkedVehicleComponent>())
				{
					NetVeh->ServerHandleOccupantDisconnected(Char);
				}
				if (UTricityVehicleInteractionComponent* VehInteract = It->FindComponentByClass<UTricityVehicleInteractionComponent>())
				{
					const int32 SeatIdx = VehInteract->FindSeatIndexForCharacter(Char);
					if (SeatIdx != INDEX_NONE)
					{
						VehInteract->ServerReleaseSeat(SeatIdx, Char);
					}
				}
			}
			if (Char->VehicleOccupantComponent && Char->VehicleOccupantComponent->IsInVehicleOrTransition())
			{
				Char->VehicleOccupantComponent->ForceAbortAndRestoreOnFoot();
			}
			// Persist authoritative inventory & state snapshot cleanly on disconnect
			if (TPS && GetGameInstance())
			{
				if (UTricityPersistenceSubsystem* Persist = GetGameInstance()->GetSubsystem<UTricityPersistenceSubsystem>())
				{
					Persist->SavePlayerInventoryNow(TPS->TricityPlayerId, TPS->DisplayHandle, Char->InventoryComponent, Char->GetActorLocation(), Char->GetActorRotation().Yaw);
				}
			}
		}
	}
	Super::Logout(Exiting);
}

void ATricityMultiplayerGameMode::SaveAllConnectedPlayers()
{
	if (!GetGameInstance()) return;
	UTricityPersistenceSubsystem* Persist = GetGameInstance()->GetSubsystem<UTricityPersistenceSubsystem>();
	if (!Persist) return;

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (ATricityMultiplayerPlayerController* TPC = Cast<ATricityMultiplayerPlayerController>(It->Get()))
		{
			ATricityMultiplayerPlayerState* TPS = TPC->GetPlayerState<ATricityMultiplayerPlayerState>();
			ATricityMultiplayerCharacter* Char = TPC->GetOwnedTricityCharacter();
			if (TPS && Char)
			{
				Persist->SavePlayerInventoryNow(TPS->TricityPlayerId, TPS->DisplayHandle, Char->InventoryComponent, Char->GetActorLocation(), Char->GetActorRotation().Yaw);
			}
		}
	}
}
