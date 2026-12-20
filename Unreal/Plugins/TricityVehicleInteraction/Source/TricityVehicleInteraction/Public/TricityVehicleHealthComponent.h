// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TricityVehicleHealthComponent.generated.h"

class UPrimitiveComponent;

UENUM(BlueprintType)
enum class ETricityVehicleDamageStage : uint8
{
	Pristine = 0,
	LightSmoke,
	HeavySmoke,
	EngineFire,
	Destroyed
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnTricityVehicleHealthChanged, float, NewHealth, float, MaxHealth, AActor*, DamageCauser);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityVehicleDamageStageChanged, ETricityVehicleDamageStage, OldStage, ETricityVehicleDamageStage, NewStage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityVehicleTireBlown, int32, WheelIndex, uint8, BlownTireMask);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityVehicleDestroyed, AActor*, DestroyedVehicle, AActor*, KillerActor);

/**
 * Server-authoritative vehicle durability, armor tier, high-speed collision damage,
 * tire blowout bitmask (FL/FR/RL/RR), and smoke/engine-fire state machine for Chaos Vehicles.
 */
UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYVEHICLEINTERACTION_API UTricityVehicleHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTricityVehicleHealthComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Health")
	static UTricityVehicleHealthComponent* FindVehicleHealthComponent(const AActor* Actor);

	/** Applies weapon, explosive, or collision damage on authority (respecting ArmorDamageMultiplier unless ignored). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Health")
	float ServerApplyVehicleDamage(float RawDamage, AActor* InstigatorActor, bool bIgnoreArmor = false);

	/** Sets vehicle armor tier (0 = stock 1.0x, 1 = 0.75x, 2 = 0.55x, 3 = military 0.40x). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Health")
	void ServerSetArmorTier(int32 NewArmorTier);

	/** Punctures wheel [0=FL, 1=FR, 2=RL, 3=RR] (for spike strips & tire shots). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Health")
	bool ServerBlowTire(int32 WheelIndex);

	/** Restores vehicle health, extinguishes engine fire, and repairs all blown tires (garages & checkpoint resets). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Health")
	void ServerRepairVehicle();

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Health")
	float GetHealth() const { return Health; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Health")
	float GetMaxHealth() const { return MaxHealth; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Health")
	float GetHealthNormalized() const { return MaxHealth > 0.0f ? FMath::Clamp(Health / MaxHealth, 0.0f, 1.0f) : 0.0f; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Health")
	ETricityVehicleDamageStage GetDamageStage() const { return DamageStage; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Health")
	bool IsDestroyed() const { return DamageStage == ETricityVehicleDamageStage::Destroyed; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Health")
	int32 GetArmorTier() const { return ArmorTier; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Health")
	bool IsTireBlown(int32 WheelIndex) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Health")
	int32 GetBlownTireCount() const;

	/** Minimum relative impact speed (cm/s) before collision damage triggers (default ~32 km/h to ignore small curbs). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tricity|Vehicle|Collision")
	float MinImpactSpeedCmPerSec = 900.0f;

	/** Damage scaled per m/s above MinImpactSpeedCmPerSec. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tricity|Vehicle|Collision")
	float ImpactDamagePerMps = 8.5f;

	/** Minimum seconds between collision hits so scraping a guardrail does not drain health every physics substep. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tricity|Vehicle|Collision")
	float ImpactCooldownSec = 0.35f;

	/** Periodic fire burn damage per second once Health drops into EngineFire stage (< 15%). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tricity|Vehicle|Fire")
	float EngineFireDrainPerSec = 18.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tricity|Vehicle|Collision")
	bool bBindOwnerCollisionAutomatically = true;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Vehicle|Events")
	FOnTricityVehicleHealthChanged OnHealthChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Vehicle|Events")
	FOnTricityVehicleDamageStageChanged OnDamageStageChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Vehicle|Events")
	FOnTricityVehicleTireBlown OnTireBlown;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Vehicle|Events")
	FOnTricityVehicleDestroyed OnVehicleDestroyed;

protected:
	UFUNCTION()
	void HandleOwnerHit(
		UPrimitiveComponent* HitComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		FVector NormalImpulse,
		const FHitResult& Hit);

private:
	ETricityVehicleDamageStage ComputeStageForHealth(float InHealth) const;
	void RefreshDamageStage(AActor* InstigatorActor);
	float GetArmorMultiplier() const;

	UPROPERTY(EditDefaultsOnly, Replicated, Category = "Tricity|Vehicle|Health")
	float MaxHealth = 1000.0f;

	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = 1000.0f;

	UPROPERTY(Replicated)
	int32 ArmorTier = 0;

	UPROPERTY(ReplicatedUsing = OnRep_DamageStage)
	ETricityVehicleDamageStage DamageStage = ETricityVehicleDamageStage::Pristine;

	UPROPERTY(ReplicatedUsing = OnRep_BlownTireMask)
	uint8 BlownTireMask = 0;

	double LastImpactTimeSec = -10.0;

	UFUNCTION() void OnRep_Health();
	UFUNCTION() void OnRep_DamageStage(ETricityVehicleDamageStage OldStage);
	UFUNCTION() void OnRep_BlownTireMask(uint8 OldMask);
};
