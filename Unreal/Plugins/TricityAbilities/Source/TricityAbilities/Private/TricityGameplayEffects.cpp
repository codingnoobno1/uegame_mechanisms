// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityGameplayEffects.h"
#include "TricityAttributeSet.h"
#include "TricityDamageExecution.h"
#include "TricityGameplayTags.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"

namespace
{
void AddGrantedTargetTag(UGameplayEffect* Effect, const FGameplayTag& Tag)
{
	if (!Effect || !Tag.IsValid())
	{
		return;
	}
	UTargetTagsGameplayEffectComponent& TagComp = Effect->FindOrAddComponent<UTargetTagsGameplayEffectComponent>();
	FInheritedTagContainer Mods = TagComp.GetConfiguredTargetTagChanges();
	Mods.Added.AddTag(Tag);
	TagComp.SetAndApplyTargetTagChanges(Mods);
}
} // namespace

UGE_TricityDamage::UGE_TricityDamage()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayEffectExecutionDefinition ExecDef;
	ExecDef.CalculationClass = UTricityDamageExecution::StaticClass();
	Executions.Add(ExecDef);
}

UGE_TricityHeal::UGE_TricityHeal()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayModifierInfo Mod;
	Mod.Attribute = UTricityAttributeSet::GetIncomingHealingAttribute();
	Mod.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Sbc;
	Sbc.DataTag = TricityGameplayTags::SetByCaller_Heal;
	Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(Sbc);
	Modifiers.Add(Mod);
}

UGE_TricityShieldRegen::UGE_TricityShieldRegen()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(5.0f));
	Period = FScalableFloat(0.5f);
	bExecutePeriodicEffectOnApplication = true;

	FGameplayModifierInfo Mod;
	Mod.Attribute = UTricityAttributeSet::GetShieldAttribute();
	Mod.ModifierOp = EGameplayModOp::Additive;
	Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(5.0f));
	Modifiers.Add(Mod);
}

UGE_TricityBurnDoT::UGE_TricityBurnDoT()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(4.0f));
	Period = FScalableFloat(1.0f);
	bExecutePeriodicEffectOnApplication = false;

	FGameplayModifierInfo Mod;
	Mod.Attribute = UTricityAttributeSet::GetIncomingDamageAttribute();
	Mod.ModifierOp = EGameplayModOp::Additive;
	Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(6.0f));
	Modifiers.Add(Mod);

	AddGrantedTargetTag(this, TricityGameplayTags::Status_Burning);
}

UGE_TricityStaminaCost::UGE_TricityStaminaCost()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayModifierInfo Mod;
	Mod.Attribute = UTricityAttributeSet::GetStaminaAttribute();
	Mod.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Sbc;
	Sbc.DataTag = TricityGameplayTags::SetByCaller_StaminaCost;
	Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(Sbc);
	Modifiers.Add(Mod);
}

UGE_TricityDamageImmunity::UGE_TricityDamageImmunity()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(3.0f));
	AddGrantedTargetTag(this, TricityGameplayTags::Status_DamageImmune);
}

UGE_TricityCooldown_Dash::UGE_TricityCooldown_Dash()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(2.5f));
	AddGrantedTargetTag(this, TricityGameplayTags::Cooldown_Action_Dash);
}

UGE_TricityCooldown_Heal::UGE_TricityCooldown_Heal()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(4.0f));
	AddGrantedTargetTag(this, TricityGameplayTags::Cooldown_Action_Heal);
}
