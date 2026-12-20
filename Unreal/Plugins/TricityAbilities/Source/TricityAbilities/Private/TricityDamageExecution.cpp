// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityDamageExecution.h"
#include "TricityAttributeSet.h"
#include "TricityGameplayTags.h"
#include "AbilitySystemComponent.h"

namespace
{
struct FTricityDamageStatics
{
	DECLARE_ATTRIBUTE_CAPTUREDEF(Shield);

	FTricityDamageStatics()
	{
		DEFINE_ATTRIBUTE_CAPTUREDEF(UTricityAttributeSet, Shield, Target, false);
	}
};

const FTricityDamageStatics& GetDamageStatics()
{
	static FTricityDamageStatics Statics;
	return Statics;
}
} // namespace

UTricityDamageExecution::UTricityDamageExecution()
{
	RelevantAttributesToCapture.Add(GetDamageStatics().ShieldDef);
}

void UTricityDamageExecution::Execute_Implementation(
	const FGameplayEffectCustomExecutionParameters& ExecutionParams,
	FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
	const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();
	const FGameplayTagContainer* SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
	const FGameplayTagContainer* TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();

	// Immunity check via GAS Gameplay Tag
	if (TargetTags && TargetTags->HasTag(TricityGameplayTags::Status_DamageImmune))
	{
		return;
	}

	FAggregatorEvaluateParameters EvalParams;
	EvalParams.SourceTags = SourceTags;
	EvalParams.TargetTags = TargetTags;

	float BaseDamage = FMath::Max(0.0f, Spec.GetSetByCallerMagnitude(TricityGameplayTags::SetByCaller_Damage, false, 0.0f));
	float Multiplier = Spec.GetSetByCallerMagnitude(TricityGameplayTags::SetByCaller_DamageMultiplier, false, 1.0f);
	if (Multiplier <= 0.0f)
	{
		Multiplier = 1.0f;
	}

	float TotalDamage = BaseDamage * Multiplier;
	if (TotalDamage <= 0.0f)
	{
		return;
	}

	float TargetShield = 0.0f;
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(GetDamageStatics().ShieldDef, EvalParams, TargetShield);
	TargetShield = FMath::Max(0.0f, TargetShield);

	float ShieldAbsorbed = 0.0f;
	if (TargetShield > 0.0f)
	{
		ShieldAbsorbed = FMath::Min(TargetShield, TotalDamage);
		TotalDamage -= ShieldAbsorbed;
		OutExecutionOutput.AddOutputModifier(
			FGameplayModifierEvaluatedData(UTricityAttributeSet::GetShieldAttribute(), EGameplayModOp::Additive, -ShieldAbsorbed));

		if (ShieldAbsorbed >= TargetShield)
		{
			if (UAbilitySystemComponent* TargetASC = ExecutionParams.GetTargetAbilitySystemComponent())
			{
				FGameplayCueParameters BreakParams;
				BreakParams.RawMagnitude = ShieldAbsorbed;
				BreakParams.EffectContext = Spec.GetEffectContext();
				TargetASC->ExecuteGameplayCue(TricityGameplayTags::GameplayCue_Combat_ShieldBreak, BreakParams);
			}
		}
	}

	if (TotalDamage > 0.0f)
	{
		OutExecutionOutput.AddOutputModifier(
			FGameplayModifierEvaluatedData(UTricityAttributeSet::GetIncomingDamageAttribute(), EGameplayModOp::Additive, TotalDamage));
	}
}
