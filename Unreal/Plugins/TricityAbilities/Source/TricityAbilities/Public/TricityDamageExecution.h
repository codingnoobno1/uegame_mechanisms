// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "TricityDamageExecution.generated.h"

/**
 * Pillar 7: Execution Calculation (Lyra ULyraDamageExecution pattern).
 * Reads SetByCaller.Damage & optional SetByCaller.DamageMultiplier (headshot/falloff/armor),
 * respects Status.DamageImmune, absorbs Shield first, and routes remaining damage to IncomingDamage.
 */
UCLASS()
class TRICITYABILITIES_API UTricityDamageExecution : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	UTricityDamageExecution();

	virtual void Execute_Implementation(
		const FGameplayEffectCustomExecutionParameters& ExecutionParams,
		FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};
