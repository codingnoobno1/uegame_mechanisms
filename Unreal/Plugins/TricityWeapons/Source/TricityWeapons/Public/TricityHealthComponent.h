#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TricityHealthComponent.generated.h"

/** Lyra-inspired 2-stage death lifecycle so animation/ragdoll and respawn cleanly separate without GAS overhead. */
UENUM(BlueprintType)
enum class ETricityDeathState : uint8
{
	NotDead = 0,
	DeathStarted,
	DeathFinished
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnTricityHealthChanged, float, NewHealth, float, MaxHealth, AActor*, DamageCauser);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnTricityShieldChanged, float, NewShield, float, MaxShield, AActor*, DamageCauser);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityEliminated, AActor*, Victim, AActor*, Eliminator);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTricityDeathEvent, AActor*, OwningActor);

/**
 * Lightweight server-authoritative health & shield component modeled after Lyra's ULyraHealthComponent
 * without requiring the full Gameplay Ability System (GAS).
 */
UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYWEAPONS_API UTricityHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTricityHealthComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	static UTricityHealthComponent* FindHealthComponent(const AActor* Actor);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Health")
	float ServerApplyDamage(float RawDamage, AActor* InstigatorActor, const FString& WeaponName = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Tricity|Health")
	float ServerHeal(float HealAmount);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Health")
	float ServerRestoreShield(float ShieldAmount);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Health")
	void ServerSetDamageImmunity(bool bImmune);

	/** Lyra-style kill-Z / self-destruct entry point (bypasses shield and triggers DeathStarted immediately). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Health")
	void ServerDamageSelfDestruct(bool bFellOutOfWorld = false);

	/** Completes the 2-stage death transition (e.g. after death montage or timer) so Pawn teardown can run cleanly. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Health")
	void ServerFinishDeath();

	UFUNCTION(BlueprintCallable, Category = "Tricity|Health")
	void ServerResetHealth();

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	float GetHealth() const { return Health; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	float GetMaxHealth() const { return MaxHealth; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	float GetHealthNormalized() const { return MaxHealth > 0.0f ? FMath::Clamp(Health / MaxHealth, 0.0f, 1.0f) : 0.0f; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	float GetShield() const { return Shield; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	float GetMaxShield() const { return MaxShield; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	float GetShieldNormalized() const { return MaxShield > 0.0f ? FMath::Clamp(Shield / MaxShield, 0.0f, 1.0f) : 0.0f; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	ETricityDeathState GetDeathState() const { return DeathState; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	bool IsDeadOrDying() const { return DeathState > ETricityDeathState::NotDead; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	bool IsEliminated() const { return bEliminated || IsDeadOrDying(); }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	bool IsDamageImmune() const { return bDamageImmune; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	FString GetLastDamageSource() const { return LastDamageSource; }

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Health")
	FOnTricityHealthChanged OnHealthChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Health")
	FOnTricityShieldChanged OnShieldChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Health")
	FOnTricityEliminated OnEliminated;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Health")
	FOnTricityDeathEvent OnDeathStarted;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Health")
	FOnTricityDeathEvent OnDeathFinished;

private:
	void StartDeathInternal(AActor* InstigatorActor);

	UPROPERTY(EditDefaultsOnly, Replicated, Category = "Tricity|Health")
	float MaxHealth = 100.0f;

	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = 100.0f;

	UPROPERTY(EditDefaultsOnly, Replicated, Category = "Tricity|Health")
	float MaxShield = 50.0f;

	UPROPERTY(ReplicatedUsing = OnRep_Shield)
	float Shield = 0.0f;

	UPROPERTY(ReplicatedUsing = OnRep_DeathState)
	ETricityDeathState DeathState = ETricityDeathState::NotDead;

	UPROPERTY(ReplicatedUsing = OnRep_Eliminated)
	bool bEliminated = false;

	UPROPERTY(Replicated)
	bool bDamageImmune = false;

	UPROPERTY(Replicated)
	FString LastDamageSource;

	UFUNCTION() void OnRep_Health();
	UFUNCTION() void OnRep_Shield();
	UFUNCTION() void OnRep_DeathState(ETricityDeathState OldDeathState);
	UFUNCTION() void OnRep_Eliminated();
};
