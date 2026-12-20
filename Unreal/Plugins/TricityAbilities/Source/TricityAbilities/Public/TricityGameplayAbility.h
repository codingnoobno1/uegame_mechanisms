// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "TricityGameplayAbility.generated.h"

/**
 * Pillar 1: Base Gameplay Ability (Lyra ULyraGameplayAbility pattern).
 * Automatically blocks activation while Status.Death.Dying, Status.Death.Dead, or State.Stunned are present,
 * and configures LocalPredicted net execution for zero-lag multiplayer feel.
 */
UCLASS(Abstract, Blueprintable)
class TRICITYABILITIES_API UTricityGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UTricityGameplayAbility();

	/** Optional input tag bound to this ability (e.g., Ability.Action.Dash). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|GAS|Ability")
	FGameplayTag StartupInputTag;
};

/** Predicted Sprint ability (adds State.Sprinting, cancels cleanly if aiming, boosts walk speed, restores on end). */
UCLASS(Blueprintable)
class TRICITYABILITIES_API UGA_TricitySprint : public UTricityGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_TricitySprint();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|GAS|Sprint")
	float SprintSpeedCmPerSec = 680.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|GAS|Sprint")
	float WalkSpeedCmPerSec = 420.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|GAS|Sprint")
	float ActivationStaminaCost = 5.0f;

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;
};

/** Medkit / Instant Heal ability applying UGE_TricityHeal (SetByCaller.Heal) with cooldown. */
UCLASS(Blueprintable)
class TRICITYABILITIES_API UGA_TricityHeal : public UTricityGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_TricityHeal();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|GAS|Heal")
	float HealAmount = 35.0f;

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
};

/** Periodic Shield Recharge ability applying UGE_TricityShieldRegen. */
UCLASS(Blueprintable)
class TRICITYABILITIES_API UGA_TricityShieldRecharge : public UTricityGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_TricityShieldRecharge();

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
};

/** Client-predicted tactical dash using LaunchCharacter + Stamina cost + Cooldown.Action.Dash. */
UCLASS(Blueprintable)
class TRICITYABILITIES_API UGA_TricityDash : public UTricityGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_TricityDash();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|GAS|Dash")
	float DashImpulseSpeed = 1050.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|GAS|Dash")
	float DashStaminaCost = 20.0f;

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
};

/**
 * Clean Blaster Bridge Ability (ZERO overlap):
 * Enforces GAS blocking tags (death/stun) and dispatches GameplayCue.Weapon.Fire,
 * while delegating ballistic projectiles, ADS zoom, recoil, ammo & Slate crosshair strictly to
 * Blaster's UTricityEquipmentManagerComponent.
 */
UCLASS(Blueprintable)
class TRICITYABILITIES_API UGA_TricityBlasterFire : public UTricityGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_TricityBlasterFire();

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
};
