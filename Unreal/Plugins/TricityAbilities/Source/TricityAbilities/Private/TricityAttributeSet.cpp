// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityAttributeSet.h"
#include "TricityGameplayTags.h"
#include "TricityHealthComponent.h"
#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"

UTricityAttributeSet::UTricityAttributeSet()
{
	InitMaxHealth(100.0f);
	InitHealth(100.0f);
	InitMaxShield(50.0f);
	InitShield(0.0f);
	InitMaxStamina(100.0f);
	InitStamina(100.0f);
	InitMoveSpeedMultiplier(1.0f);
	InitIncomingDamage(0.0f);
	InitIncomingHealing(0.0f);
}

void UTricityAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION_NOTIFY(UTricityAttributeSet, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTricityAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTricityAttributeSet, Shield, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTricityAttributeSet, MaxShield, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTricityAttributeSet, Stamina, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTricityAttributeSet, MaxStamina, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTricityAttributeSet, MoveSpeedMultiplier, COND_None, REPNOTIFY_Always);
}

void UTricityAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);

	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxHealth());
	}
	else if (Attribute == GetShieldAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxShield());
	}
	else if (Attribute == GetStaminaAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxStamina());
	}
	else if (Attribute == GetMoveSpeedMultiplierAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.25f, 2.5f);
	}
}

void UTricityAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	AActor* TargetActor = Data.Target.GetAvatarActor();
	AActor* InstigatorActor = Data.EffectSpec.GetEffectContext().GetOriginalInstigator();

	if (Data.EvaluatedData.Attribute == GetIncomingDamageAttribute())
	{
		const float DamageApplied = GetIncomingDamage();
		SetIncomingDamage(0.0f);

		if (DamageApplied > 0.0f)
		{
			const float OldHealth = GetHealth();
			const float NewHealth = FMath::Clamp(OldHealth - DamageApplied, 0.0f, GetMaxHealth());
			SetHealth(NewHealth);
			OnHealthAttributeChanged.Broadcast(OldHealth, NewHealth, InstigatorActor);

			// Keep UTricityHealthComponent synchronized if attached to the same Pawn (zero overlap, single source of truth)
			if (UTricityHealthComponent* HealthComp = UTricityHealthComponent::FindHealthComponent(TargetActor))
			{
				if (!HealthComp->IsDeadOrDying())
				{
					HealthComp->ServerApplyDamage(DamageApplied, InstigatorActor, TEXT("GAS"));
				}
			}

			// Fire cosmetic combat damage cue on target ASC
			if (UAbilitySystemComponent* TargetASC = GetOwningAbilitySystemComponent())
			{
				FGameplayCueParameters CueParams;
				CueParams.RawMagnitude = DamageApplied;
				CueParams.Instigator = InstigatorActor;
				CueParams.EffectContext = Data.EffectSpec.GetEffectContext();
				TargetASC->ExecuteGameplayCue(TricityGameplayTags::GameplayCue_Combat_Damage, CueParams);
			}

			if (NewHealth <= 0.0f && !bOutOfHealthBroadcasted)
			{
				bOutOfHealthBroadcasted = true;
				if (UAbilitySystemComponent* TargetASC = GetOwningAbilitySystemComponent())
				{
					TargetASC->AddLooseGameplayTag(TricityGameplayTags::Status_Death_Dying);
				}
				OnOutOfHealth.Broadcast(TargetActor, InstigatorActor);
			}
		}
	}
	else if (Data.EvaluatedData.Attribute == GetIncomingHealingAttribute())
	{
		const float HealApplied = GetIncomingHealing();
		SetIncomingHealing(0.0f);

		if (HealApplied > 0.0f)
		{
			const float OldHealth = GetHealth();
			const float NewHealth = FMath::Clamp(OldHealth + HealApplied, 0.0f, GetMaxHealth());
			SetHealth(NewHealth);
			if (NewHealth > 0.0f)
			{
				bOutOfHealthBroadcasted = false;
			}
			OnHealthAttributeChanged.Broadcast(OldHealth, NewHealth, InstigatorActor);

			if (UTricityHealthComponent* HealthComp = UTricityHealthComponent::FindHealthComponent(TargetActor))
			{
				HealthComp->ServerHeal(HealApplied);
			}

			if (UAbilitySystemComponent* TargetASC = GetOwningAbilitySystemComponent())
			{
				FGameplayCueParameters CueParams;
				CueParams.RawMagnitude = HealApplied;
				CueParams.Instigator = InstigatorActor;
				TargetASC->ExecuteGameplayCue(TricityGameplayTags::GameplayCue_Combat_Heal, CueParams);
			}
		}
	}
	else if (Data.EvaluatedData.Attribute == GetShieldAttribute())
	{
		const float Clamped = FMath::Clamp(GetShield(), 0.0f, GetMaxShield());
		SetShield(Clamped);
		OnShieldAttributeChanged.Broadcast(Clamped, Clamped, InstigatorActor);
	}
	else if (Data.EvaluatedData.Attribute == GetStaminaAttribute())
	{
		const float Clamped = FMath::Clamp(GetStamina(), 0.0f, GetMaxStamina());
		SetStamina(Clamped);
		OnStaminaAttributeChanged.Broadcast(Clamped, Clamped, InstigatorActor);
	}
}

void UTricityAttributeSet::OnRep_Health(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTricityAttributeSet, Health, OldValue);
	OnHealthAttributeChanged.Broadcast(OldValue.GetCurrentValue(), Health.GetCurrentValue(), nullptr);
}

void UTricityAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTricityAttributeSet, MaxHealth, OldValue);
}

void UTricityAttributeSet::OnRep_Shield(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTricityAttributeSet, Shield, OldValue);
	OnShieldAttributeChanged.Broadcast(OldValue.GetCurrentValue(), Shield.GetCurrentValue(), nullptr);
}

void UTricityAttributeSet::OnRep_MaxShield(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTricityAttributeSet, MaxShield, OldValue);
}

void UTricityAttributeSet::OnRep_Stamina(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTricityAttributeSet, Stamina, OldValue);
	OnStaminaAttributeChanged.Broadcast(OldValue.GetCurrentValue(), Stamina.GetCurrentValue(), nullptr);
}

void UTricityAttributeSet::OnRep_MaxStamina(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTricityAttributeSet, MaxStamina, OldValue);
}

void UTricityAttributeSet::OnRep_MoveSpeedMultiplier(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTricityAttributeSet, MoveSpeedMultiplier, OldValue);
}
