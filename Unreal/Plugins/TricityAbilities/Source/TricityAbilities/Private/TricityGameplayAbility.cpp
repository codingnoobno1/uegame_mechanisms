// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityGameplayAbility.h"
#include "TricityAttributeSet.h"
#include "TricityEquipmentManagerComponent.h"
#include "TricityGameplayEffects.h"
#include "TricityGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"

UTricityGameplayAbility::UTricityGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	ActivationBlockedTags.AddTag(TricityGameplayTags::Status_Death_Dying);
	ActivationBlockedTags.AddTag(TricityGameplayTags::Status_Death_Dead);
	ActivationBlockedTags.AddTag(TricityGameplayTags::State_Stunned);
}

// ---------------------------------------------------------------------------
// UGA_TricitySprint
// ---------------------------------------------------------------------------
UGA_TricitySprint::UGA_TricitySprint()
{
	AbilityTags.AddTag(TricityGameplayTags::Ability_Action_Sprint);
	ActivationOwnedTags.AddTag(TricityGameplayTags::State_Sprinting);
	ActivationBlockedTags.AddTag(TricityGameplayTags::State_Aiming);
	StartupInputTag = TricityGameplayTags::Ability_Action_Sprint;
}

void UGA_TricitySprint::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (ActivationStaminaCost > 0.0f)
		{
			FGameplayEffectSpecHandle CostSpec = MakeOutgoingGameplayEffectSpec(UGE_TricityStaminaCost::StaticClass(), GetAbilityLevel());
			if (CostSpec.IsValid())
			{
				CostSpec.Data->SetSetByCallerMagnitude(TricityGameplayTags::SetByCaller_StaminaCost, -ActivationStaminaCost);
				ASC->ApplyGameplayEffectSpecToSelf(*CostSpec.Data.Get());
			}
		}
	}

	if (ACharacter* Char = Cast<ACharacter>(GetAvatarActorFromActorInfo()))
	{
		if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
		{
			Move->MaxWalkSpeed = SprintSpeedCmPerSec;
		}
	}
}

void UGA_TricitySprint::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (ACharacter* Char = Cast<ACharacter>(GetAvatarActorFromActorInfo()))
	{
		if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
		{
			Move->MaxWalkSpeed = WalkSpeedCmPerSec;
		}
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ---------------------------------------------------------------------------
// UGA_TricityHeal
// ---------------------------------------------------------------------------
UGA_TricityHeal::UGA_TricityHeal()
{
	AbilityTags.AddTag(TricityGameplayTags::Ability_Action_Heal);
	StartupInputTag = TricityGameplayTags::Ability_Action_Heal;
	CooldownGameplayEffectClass = UGE_TricityCooldown_Heal::StaticClass();
}

void UGA_TricityHeal::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(UGE_TricityHeal::StaticClass(), GetAbilityLevel());
		if (Spec.IsValid())
		{
			Spec.Data->SetSetByCallerMagnitude(TricityGameplayTags::SetByCaller_Heal, HealAmount);
			ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ---------------------------------------------------------------------------
// UGA_TricityShieldRecharge
// ---------------------------------------------------------------------------
UGA_TricityShieldRecharge::UGA_TricityShieldRecharge()
{
	AbilityTags.AddTag(TricityGameplayTags::Ability_Action_ShieldRecharge);
	StartupInputTag = TricityGameplayTags::Ability_Action_ShieldRecharge;
}

void UGA_TricityShieldRecharge::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(UGE_TricityShieldRegen::StaticClass(), GetAbilityLevel());
		if (Spec.IsValid())
		{
			ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ---------------------------------------------------------------------------
// UGA_TricityDash
// ---------------------------------------------------------------------------
UGA_TricityDash::UGA_TricityDash()
{
	AbilityTags.AddTag(TricityGameplayTags::Ability_Action_Dash);
	StartupInputTag = TricityGameplayTags::Ability_Action_Dash;
	CooldownGameplayEffectClass = UGE_TricityCooldown_Dash::StaticClass();
}

void UGA_TricityDash::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!ASC)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// Verify sufficient stamina before committing cooldown
	const float CurrentStamina = ASC->GetNumericAttribute(UTricityAttributeSet::GetStaminaAttribute());
	if (CurrentStamina < DashStaminaCost || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	FGameplayEffectSpecHandle CostSpec = MakeOutgoingGameplayEffectSpec(UGE_TricityStaminaCost::StaticClass(), GetAbilityLevel());
	if (CostSpec.IsValid())
	{
		CostSpec.Data->SetSetByCallerMagnitude(TricityGameplayTags::SetByCaller_StaminaCost, -DashStaminaCost);
		ASC->ApplyGameplayEffectSpecToSelf(*CostSpec.Data.Get());
	}

	if (ACharacter* Char = Cast<ACharacter>(GetAvatarActorFromActorInfo()))
	{
		FVector DashDir = Char->GetLastMovementInputVector();
		if (DashDir.IsNearlyZero())
		{
			DashDir = Char->GetActorForwardVector();
		}
		DashDir.Z = 0.0f;
		DashDir.Normalize();
		Char->LaunchCharacter(DashDir * DashImpulseSpeed + FVector(0.0f, 0.0f, 120.0f), true, false);
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ---------------------------------------------------------------------------
// UGA_TricityBlasterFire (Clean GAS -> Blaster Bridge, Zero Overlap)
// ---------------------------------------------------------------------------
UGA_TricityBlasterFire::UGA_TricityBlasterFire()
{
	AbilityTags.AddTag(TricityGameplayTags::Ability_Weapon_Fire);
	StartupInputTag = TricityGameplayTags::Ability_Weapon_Fire;
	ActivationBlockedTags.AddTag(TricityGameplayTags::State_Reloading);
}

void UGA_TricityBlasterFire::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AActor* Avatar = GetAvatarActorFromActorInfo();
	if (UTricityEquipmentManagerComponent* Equip = Avatar ? Avatar->FindComponentByClass<UTricityEquipmentManagerComponent>() : nullptr)
	{
		FVector ViewLoc = Avatar->GetActorLocation() + FVector(0.0f, 0.0f, 64.0f);
		FRotator ViewRot = Avatar->GetActorRotation();
		if (const APawn* Pawn = Cast<APawn>(Avatar))
		{
			if (const AController* Ctrl = Pawn->GetController())
			{
				Ctrl->GetPlayerViewPoint(ViewLoc, ViewRot);
			}
		}

		// Delegate actual ballistic projectile / hitscan / ammo authority strictly to Blaster equipment manager
		if (HasAuthority(&ActivationInfo))
		{
			AActor* HitActor = nullptr;
			float DamageDealt = 0.0f;
			Equip->TryFireAuthoritative(ViewLoc, ViewRot.Vector(), HitActor, DamageDealt);
		}
		else
		{
			Equip->NotifyLocalShotFired();
			Equip->Server_RequestFire(ViewLoc, ViewRot.Vector());
		}

		if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
		{
			FGameplayCueParameters CueParams;
			CueParams.Location = ViewLoc;
			CueParams.Normal = ViewRot.Vector();
			ASC->ExecuteGameplayCue(TricityGameplayTags::GameplayCue_Weapon_Fire, CueParams);
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}
