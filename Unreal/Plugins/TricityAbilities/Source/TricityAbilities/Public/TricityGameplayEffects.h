// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "TricityGameplayEffects.generated.h"

/** Pillar 3: Instant Damage GameplayEffect routed through UTricityDamageExecution (SetByCaller.Damage). */
UCLASS()
class TRICITYABILITIES_API UGE_TricityDamage : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UGE_TricityDamage();
};

/** Pillar 3: Instant Heal GameplayEffect (SetByCaller.Heal -> IncomingHealing meta-attribute). */
UCLASS()
class TRICITYABILITIES_API UGE_TricityHeal : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UGE_TricityHeal();
};

/** Pillar 3: Periodic Shield Regeneration GameplayEffect (5s duration, 0.5s period, +5 shield/tick). */
UCLASS()
class TRICITYABILITIES_API UGE_TricityShieldRegen : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UGE_TricityShieldRegen();
};

/** Pillar 3: Periodic Burn Damage-Over-Time GameplayEffect (4s duration, 1s period, Status.Burning tag). */
UCLASS()
class TRICITYABILITIES_API UGE_TricityBurnDoT : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UGE_TricityBurnDoT();
};

/** Pillar 3: Instant Stamina Cost GameplayEffect (SetByCaller.StaminaCost subtracted from Stamina). */
UCLASS()
class TRICITYABILITIES_API UGE_TricityStaminaCost : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UGE_TricityStaminaCost();
};

/** Pillar 3: Duration Damage Immunity GameplayEffect (3s spawn protection granting Status.DamageImmune). */
UCLASS()
class TRICITYABILITIES_API UGE_TricityDamageImmunity : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UGE_TricityDamageImmunity();
};

/** Pillar 3: Dash Cooldown GameplayEffect (2.5s granting Cooldown.Action.Dash). */
UCLASS()
class TRICITYABILITIES_API UGE_TricityCooldown_Dash : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UGE_TricityCooldown_Dash();
};

/** Pillar 3: Heal Cooldown GameplayEffect (4.0s granting Cooldown.Action.Heal). */
UCLASS()
class TRICITYABILITIES_API UGE_TricityCooldown_Heal : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UGE_TricityCooldown_Heal();
};
