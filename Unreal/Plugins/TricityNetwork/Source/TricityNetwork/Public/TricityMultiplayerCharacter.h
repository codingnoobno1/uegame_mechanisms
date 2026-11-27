#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TricityVehicleInteractionTypes.h"
#include "TricityMultiplayerCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UTricityInventoryComponent;
class UTricityEquipmentManagerComponent;
class UTricityHealthComponent;
class UTricityVehicleOccupantComponent;
class AWheeledVehiclePawn;

/**
 * Authoritative Tricity networked character using native UCharacterMovementComponent
 * (walk, run, jump, crouch, client prediction, server correction, remote smoothing) +
 * integrated Inventory, Equipment, Health, Interaction, and TricityVehicleInteraction occupant.
 */
UCLASS()
class TRICITYNETWORK_API ATricityMultiplayerCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ATricityMultiplayerCharacter();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Camera")
	TObjectPtr<UCameraComponent> FollowCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Inventory")
	TObjectPtr<UTricityInventoryComponent> InventoryComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Weapons")
	TObjectPtr<UTricityEquipmentManagerComponent> EquipmentComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Health")
	TObjectPtr<UTricityHealthComponent> HealthComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle")
	TObjectPtr<UTricityVehicleOccupantComponent> VehicleOccupantComponent;

	// ---- Movement & Sprint ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|Movement")
	void RequestSetSprinting(bool bNewSprinting);

	UFUNCTION(Server, Reliable)
	void Server_SetSprinting(bool bNewSprinting);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Movement")
	void ToggleCrouch();

	// ---- Authoritative World Interaction (Pickups, Vehicles, Interactables) ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|Interact")
	void RequestInteractNearest(bool bPreferPassengerSeat = false);

	UFUNCTION(Server, Reliable)
	void Server_RequestInteractActor(AActor* TargetActor, bool bPreferPassengerSeat);

	UFUNCTION(Server, Reliable)
	void Server_RequestExitActiveVehicle(bool bAllowHighSpeed);

	UFUNCTION(BlueprintPure, Category = "Tricity|Interact")
	AActor* FindBestInteractableActor(float MaxRangeCm = 360.0f) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Interact")
	FString GetCurrentInteractPrompt() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	ETricityVehicleEntryRejectReason GetLastVehicleRejectReason() const { return LastVehicleRejectReason; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Movement")
	bool IsSprinting() const { return bIsSprinting; }

	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory")
	void GrantStarterLoadoutIfEmpty();

private:
	UPROPERTY(ReplicatedUsing = OnRep_Sprinting)
	bool bIsSprinting = false;

	UPROPERTY(Replicated)
	ETricityVehicleEntryRejectReason LastVehicleRejectReason = ETricityVehicleEntryRejectReason::None;

	UFUNCTION() void OnRep_Sprinting();
	UFUNCTION() void HandleItemConsumed(FName ItemId, float HealAmount, int32 RemainingQty);
	UFUNCTION() void HandleEliminated(AActor* Victim, AActor* Eliminator);
	void ApplyMovementSpeedForSprint();
};
