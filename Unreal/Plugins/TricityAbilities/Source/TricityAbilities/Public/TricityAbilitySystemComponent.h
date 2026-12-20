// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "Engine/DataAsset.h"
#include "TricityAbilitySystemComponent.generated.h"

class UAttributeSet;
class UGameplayAbility;
class UGameplayEffect;
class UTricityAttributeSet;

/** Lyra-pattern DataAsset bundling abilities, passive effects, and attribute sets granted to a Pawn or Role (e.g. Bank Thief / Protector). */
UCLASS(BlueprintType)
class TRICITYABILITIES_API UTricityAbilitySet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|GAS|AbilitySet")
	TArray<TSubclassOf<UGameplayAbility>> GrantedAbilities;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|GAS|AbilitySet")
	TArray<TSubclassOf<UGameplayEffect>> StartupEffects;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|GAS|AbilitySet")
	TArray<TSubclassOf<UAttributeSet>> AttributeSets;
};

/** Handles returned when granting a UTricityAbilitySet so it can be revoked cleanly on role switch or respawn. */
USTRUCT(BlueprintType)
struct TRICITYABILITIES_API FTricityAbilitySetGrantedHandles
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FGameplayAbilitySpecHandle> AbilitySpecHandles;

	UPROPERTY()
	TArray<FActiveGameplayEffectHandle> ActiveEffectHandles;

	void TakeFromAbilitySystem(UAbilitySystemComponent* ASC);
};

/**
 * Pillar 6: Client-Predicted Ability System Component (Lyra ULyraAbilitySystemComponent pattern).
 * Uses Mixed replication mode for players (full gameplay effects to owning client, minimal cues/tags to simulated proxies).
 * Designed to attach cleanly alongside Blaster's UTricityEquipmentManagerComponent with zero overlap.
 */
UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYABILITIES_API UTricityAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UTricityAbilitySystemComponent();

	/** Initializes actor info, attaches UTricityAttributeSet, and grants default Tricity abilities on server authority. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|GAS")
	void InitializeTricityGAS(AActor* InOwnerActor, AActor* InAvatarActor, bool bGrantDefaultAbilities = true);

	/** Grants a Lyra-style UTricityAbilitySet DataAsset (abilities + startup effects + attribute sets). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|GAS")
	FTricityAbilitySetGrantedHandles GiveAbilitySet(const UTricityAbilitySet* AbilitySet, UObject* SourceObject = nullptr);

	/** Activates any granted ability matching the provided GameplayTag (e.g., Ability.Action.Heal, Ability.Action.Dash). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|GAS")
	bool TryActivateAbilityByTag(FGameplayTag AbilityTag, bool bAllowRemoteActivation = true);

	/** Applies damage through UGE_TricityDamage + UTricityDamageExecution (shield absorption + immunity + headshot multiplier). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|GAS|Combat")
	bool ServerApplyGasDamage(UTricityAbilitySystemComponent* TargetASC, float BaseDamage, float DamageMultiplier = 1.0f);

	/** Applies instant healing through UGE_TricityHeal. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|GAS|Combat")
	bool ServerApplyGasHeal(float HealAmount);

	/** Applies periodic shield regen (UGE_TricityShieldRegen). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|GAS|Combat")
	bool ServerApplyGasShieldRegen();

	/** Applies periodic burn damage-over-time (UGE_TricityBurnDoT). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|GAS|Combat")
	bool ServerApplyGasBurnDoT(UTricityAbilitySystemComponent* TargetASC);

	/** Applies temporary spawn/damage immunity (UGE_TricityDamageImmunity). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|GAS|Combat")
	bool ServerApplySpawnImmunity();

	UFUNCTION(BlueprintPure, Category = "Tricity|GAS")
	const UTricityAttributeSet* GetTricityAttributes() const { return DefaultAttributes; }

private:
	UPROPERTY(Transient)
	TObjectPtr<UTricityAttributeSet> DefaultAttributes = nullptr;

	bool bDefaultAbilitiesGranted = false;
};
