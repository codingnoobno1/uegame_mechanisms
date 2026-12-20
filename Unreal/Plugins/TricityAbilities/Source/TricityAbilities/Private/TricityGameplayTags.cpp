// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityGameplayTags.h"

namespace TricityGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Status_Death_Dying, "Status.Death.Dying", "Character entered 2-stage death startup.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Status_Death_Dead, "Status.Death.Dead", "Character completed death lifecycle.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Status_DamageImmune, "Status.DamageImmune", "Target ignores incoming damage in UTricityDamageExecution.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Status_Burning, "Status.Burning", "Target is taking periodic burn damage-over-time.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Aiming, "State.Aiming", "Character is aiming down sights (Blaster ADS bridge).");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Sprinting, "State.Sprinting", "Character is actively sprinting.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Reloading, "State.Reloading", "Character is actively reloading weapon.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Stunned, "State.Stunned", "Character cannot activate combat or movement abilities.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Action_Sprint, "Ability.Action.Sprint", "Toggle/hold sprint ability with stamina drain.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Action_Heal, "Ability.Action.Heal", "Instant or medkit heal ability.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Action_ShieldRecharge, "Ability.Action.ShieldRecharge", "Periodic shield recharge ability.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Action_Dash, "Ability.Action.Dash", "Client-predicted tactical dash ability.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Weapon_Fire, "Ability.Weapon.Fire", "GAS-gated fire bridge delegating gunfeel to Blaster UTricityEquipmentManagerComponent.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cooldown_Action_Dash, "Cooldown.Action.Dash", "Cooldown tag for tactical dash.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cooldown_Action_Heal, "Cooldown.Action.Heal", "Cooldown tag for heal ability.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_Damage, "SetByCaller.Damage", "Raw incoming base damage magnitude.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_DamageMultiplier, "SetByCaller.DamageMultiplier", "Optional damage multiplier (headshot/falloff/armor).");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_Heal, "SetByCaller.Heal", "Instant or periodic healing magnitude.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_ShieldRestore, "SetByCaller.ShieldRestore", "Shield restore magnitude.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_StaminaCost, "SetByCaller.StaminaCost", "Positive stamina drain magnitude.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Combat_Damage, "GameplayCue.Combat.Damage", "Cosmetic feedback on damage taken.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Combat_Heal, "GameplayCue.Combat.Heal", "Cosmetic feedback on healing received.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Combat_ShieldBreak, "GameplayCue.Combat.ShieldBreak", "Cosmetic feedback when shield depletes to zero.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Weapon_Fire, "GameplayCue.Weapon.Fire", "Cosmetic cue broadcast alongside weapon fire.");
}
