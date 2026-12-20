#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "TricityMultiplayerGameFramework.generated.h"

class ATricityMultiplayerCharacter;

UCLASS()
class TRICITYNETWORK_API ATricityMultiplayerPlayerState : public APlayerState
{
	GENERATED_BODY()
public:
	ATricityMultiplayerPlayerState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Player") FString TricityPlayerId;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Player") FString DisplayHandle;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Player") int32 PlayerLevel = 24;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Player") int32 CurrencyINR = 1254230;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Player") int32 ReputationPoints = 2340;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Player") bool bIsDrivingVehicle = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Player") FString ActiveWeaponLabel = TEXT("Unarmed");
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Player") float HealthNormalized = 1.0f;
};

UCLASS()
class TRICITYNETWORK_API ATricityMultiplayerGameState : public AGameStateBase
{
	GENERATED_BODY()
public:
	ATricityMultiplayerGameState();
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Session") FString SessionTitle = TEXT("Tricity Sector 82A LAN");
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Session") FString ActiveRegionName = TEXT("Sector 82A, Mohali");
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Diagnostics") float ServerTickRateHz = 30.0f;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Diagnostics") float ServerFrameTimeMs = 16.6f;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Diagnostics") int32 ConnectedPlayerCount = 0;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Diagnostics") int32 MaxPlayers = 8;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Diagnostics") int32 ActiveReplicatedActorCount = 0;

private:
	float DiagAccumSec = 0.0f;
	int32 DiagFrames = 0;
};

UCLASS()
class TRICITYNETWORK_API ATricityMultiplayerPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	ATricityMultiplayerPlayerController();
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

	// ---- Local Gameplay & UI Actions ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionInteract();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionInteractPassenger();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionFireWeapon();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionAimPressed();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionAimReleased();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionReloadWeapon();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionEquipSlot1();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionEquipSlot2();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionEquipSlot3();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionToggleInventory();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionToggleMap();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionTogglePhone();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionToggleMultiplayerOverlay();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Input") void ActionTogglePauseMenu();

	// ---- Server RPCs for Remote Vehicle Exit when possessing Chaos Pawn ----
	UFUNCTION(Server, Reliable) void Server_RequestExitPossessedVehicle();

	// ---- Automated Verification & Developer Console Exec Commands ----
	UFUNCTION(Exec) void TricityHostLAN(const FString& MapPath = TEXT("/Game/Tricity_UT/Simulation/Tricity_NetworkLab"));
	UFUNCTION(Exec) void TricityJoinIP(const FString& Address = TEXT("127.0.0.1:7777"));
	UFUNCTION(Exec) void TricityFindLAN();
	UFUNCTION(Exec) void TricityDisconnect();
	UFUNCTION(Exec) void TricityReconnect();
	UFUNCTION(Exec) void TricityInteract();
	UFUNCTION(Exec) void TricityEquip(const FString& WeaponId);
	UFUNCTION(Exec) void TricityFire();
	UFUNCTION(Exec) void TricityAim(bool bEnable = true);
	UFUNCTION(Exec) void TricityReload();
	UFUNCTION(Exec) void TricityTransferToNearestPlayer(const FString& ItemId, int32 Quantity = 1);
	UFUNCTION(Exec) void TricityOpenUI(const FString& LayerName);
	UFUNCTION(Exec) void TricityDumpTelemetry(const FString& OutJsonPath = TEXT(""));
	UFUNCTION(Exec) void TricitySelectDest(const FString& DestId = TEXT("DEST_SUKHNA_PARKING"));
	UFUNCTION(Exec) void TricityCycleVehicleCam();
	UFUNCTION(Exec) void TricityToggleHeadlights();
	UFUNCTION(Exec) void TricitySetIndicator(int32 Mode = 1);
	UFUNCTION(Exec) void TricityHolster();
	UFUNCTION(Exec) void TricityWeaponWheel();
	UFUNCTION(Exec) void TricityEnterInteriorHandoff(const FString& BuildingId = TEXT("EXP_PG_001"));
	UFUNCTION(Exec) void TricityExitInteriorHandoff(const FString& BuildingId = TEXT("EXP_PG_001"));

	UFUNCTION(Server, Reliable) void Server_TransferItemToNearestPlayer(FName ItemId, int32 Quantity, const FString& TxNonce);
	UFUNCTION(Server, Reliable) void Server_SaveMyStateNow();

	UFUNCTION(BlueprintPure, Category = "Tricity|Character")
	ATricityMultiplayerCharacter* GetOwnedTricityCharacter() const;

private:
	void MoveForward(float Value);
	void MoveRight(float Value);
	void TurnYaw(float Value);
	void LookUpPitch(float Value);
	void JumpPressed();
	void JumpReleased();
	void SprintPressed();
	void SprintReleased();
	void CrouchPressed();
	void UpdateVehicleUIContext();

	TWeakObjectPtr<ATricityMultiplayerCharacter> CachedTricityCharacter;
	bool bLastDrivingState = false;
};

UCLASS()
class TRICITYNETWORK_API ATricityMultiplayerGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	ATricityMultiplayerGameMode();
	virtual void BeginPlay() override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Server")
	void SaveAllConnectedPlayers();

private:
	int32 NextSpawnRotationIndex = 0;
	int32 NextAssignedPlayerOrdinal = 1;
	void EnsureNetworkLabVehiclesBound();
};
