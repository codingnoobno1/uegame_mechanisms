#pragma once
#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "GameplayTagContainer.h"
#include "TricityEquipmentManagerComponent.h"
#include "TricityVehicleInteractionTypes.h"
#include "TricityMultiplayerCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UAbilitySystemComponent;
class UTricityAbilitySystemComponent;
class UTricityInventoryComponent;
class UTricityEquipmentManagerComponent;
class UTricityHealthComponent;
class UTricityVehicleOccupantComponent;
class AWheeledVehiclePawn;

/**
 * Authoritative Tricity networked character using native UCharacterMovementComponent
 * (walk, run, jump, crouch, client prediction, server correction, remote smoothing) +
 * integrated Lyra-patterned GAS (UTricityAbilitySystemComponent), Inventory, Equipment,
 * Health, Interaction, and TricityVehicleInteraction occupant.
 */
UCLASS()
class TRICITYNETWORK_API ATricityMultiplayerCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ATricityMultiplayerCharacter();
	virtual void BeginPlay() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_PlayerState() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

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

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|GAS")
	TObjectPtr<UTricityAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Vehicle")
	TObjectPtr<UTricityVehicleOccupantComponent> VehicleOccupantComponent;

	// ---- Lyra GAS Ability Triggers (cleanly separated from Blaster gunfeel) ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|GAS")
	bool TryActivateTricityAbilityByTag(FGameplayTag AbilityTag);

	UFUNCTION(BlueprintCallable, Category = "Tricity|GAS")
	bool TriggerGasHeal();

	UFUNCTION(BlueprintCallable, Category = "Tricity|GAS")
	bool TriggerGasDash();

	UFUNCTION(BlueprintCallable, Category = "Tricity|GAS")
	bool TriggerGasShieldRecharge();

	// ---- Movement & Sprint ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|Movement")
	void RequestSetSprinting(bool bNewSprinting);

	UFUNCTION(Server, Reliable)
	void Server_SetSprinting(bool bNewSprinting);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Movement")
	void ToggleCrouch();

	// ---- Blaster-Style Aiming, ADS Zoom, Recoil & Crosshair Queries ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|Combat")
	void RequestSetAiming(bool bNewAiming);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Combat")
	void ApplyLocalFireRecoil();

	UFUNCTION(BlueprintPure, Category = "Tricity|Combat")
	bool IsAiming() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Combat")
	float GetAimOffsetPitch() const { return CachedAimOffsetPitch; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Combat")
	FTricityCrosshairState GetCurrentCrosshairState() const;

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
	void UpdateAdsCameraAndAiming(float DeltaSeconds);
	void UpdateLocalCrosshairTargetCheck(float DeltaSeconds);

	float DefaultCameraFOV = 90.0f;
	float DefaultArmLength = 340.0f;
	float AdsArmLength = 210.0f;
	FVector DefaultSocketOffset = FVector(0.0f, 45.0f, 65.0f);
	FVector AdsSocketOffset = FVector(0.0f, 62.0f, 68.0f);
	float CachedAimOffsetPitch = 0.0f;
	float CrosshairTraceAccumSec = 0.0f;
	bool bCrosshairOverDamageable = false;
};
