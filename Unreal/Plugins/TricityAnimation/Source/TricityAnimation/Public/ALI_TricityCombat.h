// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "GameplayTagContainer.h"
#include "TricityAnimationTypes.h"
#include "ALI_TricityCombat.generated.h"

/**
 * Linked Animation Layer contract (ALI_TricityCombat) decoupling base locomotion
 * from weapon-specific combat overlays, Aim Offsets, and seated vehicle layers.
 */
UINTERFACE(BlueprintType, Blueprintable)
class TRICITYANIMATION_API UALI_TricityCombat : public UInterface
{
	GENERATED_BODY()
};

class TRICITYANIMATION_API IALI_TricityCombat
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Tricity|AnimLayer")
	void OnCombatLayerActivated(ETricityCombatAnimLayer NewLayer, FGameplayTag WeaponStateTag);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Tricity|AnimLayer")
	void OnTriggerCombatAction(ETricityAnimActionType ActionType, float PlayRate);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Tricity|AnimLayer")
	void OnEquipmentAnimNotify(ETricityEquipmentNotifyEvent NotifyEvent, FGameplayTag EventTag);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Tricity|AnimLayer")
	ETricityCombatAnimLayer GetActiveCombatLayer() const;
};
