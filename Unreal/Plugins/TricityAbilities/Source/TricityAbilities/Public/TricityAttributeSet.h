// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "TricityAttributeSet.generated.h"

#define TRICITY_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnTricityGasAttributeChanged, float, OldValue, float, NewValue, AActor*, EffectInstigator);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityGasOutOfHealth, AActor*, Victim, AActor*, Instigator);

/**
 * Pillar 2: Replicated GAS Attribute Set (Lyra ULyraHealthSet + ULyraCombatSet pattern).
 * Owns Health, Shield, Stamina, MoveSpeedMultiplier, and server-only meta-attributes IncomingDamage / IncomingHealing.
 * Automatically mirrors authoritative deltas to UTricityHealthComponent if present so HUD & elimination stay synchronized.
 */
UCLASS()
class TRICITYABILITIES_API UTricityAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UTricityAttributeSet();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	// ---- Replicated Gameplay Attributes ----
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Health, Category = "Tricity|GAS|Attributes")
	FGameplayAttributeData Health;
	TRICITY_ATTRIBUTE_ACCESSORS(UTricityAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxHealth, Category = "Tricity|GAS|Attributes")
	FGameplayAttributeData MaxHealth;
	TRICITY_ATTRIBUTE_ACCESSORS(UTricityAttributeSet, MaxHealth)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Shield, Category = "Tricity|GAS|Attributes")
	FGameplayAttributeData Shield;
	TRICITY_ATTRIBUTE_ACCESSORS(UTricityAttributeSet, Shield)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxShield, Category = "Tricity|GAS|Attributes")
	FGameplayAttributeData MaxShield;
	TRICITY_ATTRIBUTE_ACCESSORS(UTricityAttributeSet, MaxShield)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Stamina, Category = "Tricity|GAS|Attributes")
	FGameplayAttributeData Stamina;
	TRICITY_ATTRIBUTE_ACCESSORS(UTricityAttributeSet, Stamina)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxStamina, Category = "Tricity|GAS|Attributes")
	FGameplayAttributeData MaxStamina;
	TRICITY_ATTRIBUTE_ACCESSORS(UTricityAttributeSet, MaxStamina)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MoveSpeedMultiplier, Category = "Tricity|GAS|Attributes")
	FGameplayAttributeData MoveSpeedMultiplier;
	TRICITY_ATTRIBUTE_ACCESSORS(UTricityAttributeSet, MoveSpeedMultiplier)

	// ---- Server-Only Meta-Attributes (never replicated directly) ----
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|GAS|Meta")
	FGameplayAttributeData IncomingDamage;
	TRICITY_ATTRIBUTE_ACCESSORS(UTricityAttributeSet, IncomingDamage)

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|GAS|Meta")
	FGameplayAttributeData IncomingHealing;
	TRICITY_ATTRIBUTE_ACCESSORS(UTricityAttributeSet, IncomingHealing)

	UPROPERTY(BlueprintAssignable, Category = "Tricity|GAS|Events")
	FOnTricityGasAttributeChanged OnHealthAttributeChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|GAS|Events")
	FOnTricityGasAttributeChanged OnShieldAttributeChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|GAS|Events")
	FOnTricityGasAttributeChanged OnStaminaAttributeChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|GAS|Events")
	FOnTricityGasOutOfHealth OnOutOfHealth;

protected:
	UFUNCTION() void OnRep_Health(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_MaxHealth(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_Shield(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_MaxShield(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_Stamina(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_MaxStamina(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_MoveSpeedMultiplier(const FGameplayAttributeData& OldValue);

private:
	bool bOutOfHealthBroadcasted = false;
};
