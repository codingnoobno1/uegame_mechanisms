// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityAbilitySystemComponent.h"
#include "TricityAttributeSet.h"
#include "TricityGameplayAbility.h"
#include "TricityGameplayEffects.h"
#include "TricityGameplayTags.h"

void FTricityAbilitySetGrantedHandles::TakeFromAbilitySystem(UAbilitySystemComponent* ASC)
{
	if (!ASC || !ASC->IsOwnerActorAuthoritative())
	{
		return;
	}
	for (const FGameplayAbilitySpecHandle& Handle : AbilitySpecHandles)
	{
		if (Handle.IsValid())
		{
			ASC->ClearAbility(Handle);
		}
	}
	for (const FActiveGameplayEffectHandle& Handle : ActiveEffectHandles)
	{
		if (Handle.IsValid())
		{
			ASC->RemoveActiveGameplayEffect(Handle);
		}
	}
	AbilitySpecHandles.Reset();
	ActiveEffectHandles.Reset();
}

UTricityAbilitySystemComponent::UTricityAbilitySystemComponent()
{
	SetIsReplicatedByDefault(true);
	SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
}

void UTricityAbilitySystemComponent::InitializeTricityGAS(AActor* InOwnerActor, AActor* InAvatarActor, bool bGrantDefaultAbilities)
{
	if (!InOwnerActor || !InAvatarActor)
	{
		return;
	}

	InitAbilityActorInfo(InOwnerActor, InAvatarActor);

	if (!DefaultAttributes)
	{
		DefaultAttributes = NewObject<UTricityAttributeSet>(InOwnerActor);
		if (DefaultAttributes)
		{
			AddAttributeSetSubobject(DefaultAttributes.Get());
		}
	}

	if (bGrantDefaultAbilities && !bDefaultAbilitiesGranted && IsOwnerActorAuthoritative())
	{
		bDefaultAbilitiesGranted = true;
		const TArray<TSubclassOf<UGameplayAbility>> Defaults = {
			UGA_TricitySprint::StaticClass(),
			UGA_TricityHeal::StaticClass(),
			UGA_TricityShieldRecharge::StaticClass(),
			UGA_TricityDash::StaticClass(),
			UGA_TricityBlasterFire::StaticClass()
		};
		for (const TSubclassOf<UGameplayAbility>& AbilityClass : Defaults)
		{
			if (AbilityClass)
			{
				GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, InAvatarActor));
			}
		}
	}
}

FTricityAbilitySetGrantedHandles UTricityAbilitySystemComponent::GiveAbilitySet(const UTricityAbilitySet* AbilitySet, UObject* SourceObject)
{
	FTricityAbilitySetGrantedHandles OutHandles;
	if (!AbilitySet || !IsOwnerActorAuthoritative())
	{
		return OutHandles;
	}

	for (const TSubclassOf<UAttributeSet>& SetClass : AbilitySet->AttributeSets)
	{
		if (SetClass)
		{
			if (UAttributeSet* NewSet = NewObject<UAttributeSet>(GetOwner(), SetClass))
			{
				AddAttributeSetSubobject(NewSet);
			}
		}
	}

	for (const TSubclassOf<UGameplayAbility>& AbilityClass : AbilitySet->GrantedAbilities)
	{
		if (AbilityClass)
		{
			FGameplayAbilitySpec Spec(AbilityClass, 1, INDEX_NONE, SourceObject ? SourceObject : GetAvatarActor());
			OutHandles.AbilitySpecHandles.Add(GiveAbility(Spec));
		}
	}

	for (const TSubclassOf<UGameplayEffect>& EffectClass : AbilitySet->StartupEffects)
	{
		if (EffectClass)
		{
			FGameplayEffectContextHandle Ctx = MakeEffectContext();
			Ctx.AddSourceObject(SourceObject ? SourceObject : GetAvatarActor());
			FGameplayEffectSpecHandle Spec = MakeOutgoingSpec(EffectClass, 1.0f, Ctx);
			if (Spec.IsValid())
			{
				OutHandles.ActiveEffectHandles.Add(ApplyGameplayEffectSpecToSelf(*Spec.Data.Get()));
			}
		}
	}

	return OutHandles;
}

bool UTricityAbilitySystemComponent::TryActivateAbilityByTag(FGameplayTag AbilityTag, bool bAllowRemoteActivation)
{
	if (!AbilityTag.IsValid())
	{
		return false;
	}
	FGameplayTagContainer Container;
	Container.AddTag(AbilityTag);
	return TryActivateAbilitiesByTag(Container, bAllowRemoteActivation);
}

bool UTricityAbilitySystemComponent::ServerApplyGasDamage(UTricityAbilitySystemComponent* TargetASC, float BaseDamage, float DamageMultiplier)
{
	if (!IsOwnerActorAuthoritative() || !TargetASC || BaseDamage <= 0.0f)
	{
		return false;
	}

	FGameplayEffectContextHandle Ctx = MakeEffectContext();
	Ctx.AddInstigator(GetOwnerActor(), GetAvatarActor());
	FGameplayEffectSpecHandle Spec = MakeOutgoingSpec(UGE_TricityDamage::StaticClass(), 1.0f, Ctx);
	if (!Spec.IsValid())
	{
		return false;
	}

	Spec.Data->SetSetByCallerMagnitude(TricityGameplayTags::SetByCaller_Damage, BaseDamage);
	Spec.Data->SetSetByCallerMagnitude(TricityGameplayTags::SetByCaller_DamageMultiplier, FMath::Max(0.0f, DamageMultiplier));
	return ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC).IsValid();
}

bool UTricityAbilitySystemComponent::ServerApplyGasHeal(float HealAmount)
{
	if (!IsOwnerActorAuthoritative() || HealAmount <= 0.0f)
	{
		return false;
	}
	FGameplayEffectContextHandle Ctx = MakeEffectContext();
	FGameplayEffectSpecHandle Spec = MakeOutgoingSpec(UGE_TricityHeal::StaticClass(), 1.0f, Ctx);
	if (!Spec.IsValid())
	{
		return false;
	}
	Spec.Data->SetSetByCallerMagnitude(TricityGameplayTags::SetByCaller_Heal, HealAmount);
	return ApplyGameplayEffectSpecToSelf(*Spec.Data.Get()).IsValid();
}

bool UTricityAbilitySystemComponent::ServerApplyGasShieldRegen()
{
	if (!IsOwnerActorAuthoritative())
	{
		return false;
	}
	FGameplayEffectContextHandle Ctx = MakeEffectContext();
	FGameplayEffectSpecHandle Spec = MakeOutgoingSpec(UGE_TricityShieldRegen::StaticClass(), 1.0f, Ctx);
	return Spec.IsValid() && ApplyGameplayEffectSpecToSelf(*Spec.Data.Get()).IsValid();
}

bool UTricityAbilitySystemComponent::ServerApplyGasBurnDoT(UTricityAbilitySystemComponent* TargetASC)
{
	if (!IsOwnerActorAuthoritative() || !TargetASC)
	{
		return false;
	}
	FGameplayEffectContextHandle Ctx = MakeEffectContext();
	FGameplayEffectSpecHandle Spec = MakeOutgoingSpec(UGE_TricityBurnDoT::StaticClass(), 1.0f, Ctx);
	return Spec.IsValid() && ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC).IsValid();
}

bool UTricityAbilitySystemComponent::ServerApplySpawnImmunity()
{
	if (!IsOwnerActorAuthoritative())
	{
		return false;
	}
	FGameplayEffectContextHandle Ctx = MakeEffectContext();
	FGameplayEffectSpecHandle Spec = MakeOutgoingSpec(UGE_TricityDamageImmunity::StaticClass(), 1.0f, Ctx);
	return Spec.IsValid() && ApplyGameplayEffectSpecToSelf(*Spec.Data.Get()).IsValid();
}
