#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TricityVehicleInteractionTypes.h"
#include "TricityNetworkedVehicleComponent.generated.h"

class ACharacter;
class AWheeledVehiclePawn;
class UTricityVehicleInteractionComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnTricityVehicleStateChanged, FName, VehicleNetId, float, HealthNormalized, const FString&, DriverId);

/**
 * Authoritative multiplayer wrapper attached alongside UTricityVehicleInteractionComponent
 * on existing Chaos AWheeledVehiclePawn / SportsCar_Pawn actors without replacing Chaos physics.
 * Provides: VehicleNetId, authoritative driver-seat exclusivity guard, damage & repair-kit integration,
 * flip recovery, disconnect-while-driving safe handbrake + seat release, and persistence hooks.
 */
UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYNETWORK_API UTricityNetworkedVehicleComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTricityNetworkedVehicleComponent();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Ensures both UTricityVehicleInteractionComponent and UTricityNetworkedVehicleComponent exist on a Chaos vehicle. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	static UTricityNetworkedVehicleComponent* EnsureAttachedToVehicle(AWheeledVehiclePawn* VehiclePawn, FName InVehicleNetId = TEXT("veh_sports_01"));

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	UTricityVehicleInteractionComponent* GetInteractionComponent() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	AWheeledVehiclePawn* GetVehiclePawn() const;

	/** Authoritative driver-only reservation check: returns false & AlreadyOccupied if another player owns driver seat 0. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	bool ServerRequestDriverEntry(ACharacter* Requester, ETricityVehicleEntryRejectReason& OutRejectReason);

	/** Authoritative passenger entry check (seat 1+). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	bool ServerRequestPassengerEntry(ACharacter* Requester, ETricityVehicleEntryRejectReason& OutRejectReason);

	/** Safe disconnect handler: halts vehicle, engages Chaos handbrake, releases driver seat cleanly. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	void ServerHandleOccupantDisconnected(ACharacter* DisconnectedChar);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	float ServerApplyVehicleDamage(float DamageAmount);

	/** Consumes 1 item.vehicle.repair_kit from Repairer's inventory to restore vehicle durability. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	bool ServerRepairVehicle(ACharacter* Repairer);

	/** Recovers a flipped/stuck vehicle cleanly upright on authority. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	bool ServerRecoverVehicle();

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle") FName GetVehicleNetId() const { return VehicleNetId; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle") float GetVehicleHealth() const { return VehicleHealth; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle") float GetVehicleHealthNormalized() const { return MaxVehicleHealth > 0.0f ? VehicleHealth / MaxVehicleHealth : 0.0f; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle") FString GetCurrentDriverPlayerId() const { return CurrentDriverPlayerId; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle") bool IsDriverSeatOccupied() const;
	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle") float GetSpeedKmh() const;
	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle") int32 GetCurrentGear() const;
	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle") int32 GetOccupiedSeatCount() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Tricity|Vehicle")
	FName VehicleNetId = TEXT("veh_sports_01");

	UPROPERTY(EditDefaultsOnly, Replicated, Category = "Tricity|Vehicle")
	float MaxVehicleHealth = 100.0f;

	UPROPERTY(ReplicatedUsing = OnRep_VehicleState, BlueprintReadOnly, Category = "Tricity|Vehicle")
	float VehicleHealth = 100.0f;

	UPROPERTY(ReplicatedUsing = OnRep_VehicleState, BlueprintReadOnly, Category = "Tricity|Vehicle")
	FString CurrentDriverPlayerId;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Vehicle")
	float FuelNormalized = 0.88f;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Vehicle")
	FOnTricityVehicleStateChanged OnVehicleStateChanged;

private:
	UFUNCTION() void OnRep_VehicleState();
	UFUNCTION() void HandleSeatOccupancyChanged(int32 SeatIndex, ACharacter* Occupant, ETricitySeatPhase Phase);
};
