// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagContainer.h"
#include "TricityAnimationTypes.h"
#include "TricityEquipmentAnimNotify.generated.h"

/**
 * Synchronized AnimNotify bridging Equip, Holster, Reload, Pickup, Fire, and HitReaction
 * montage frames to UTricityEquipmentManagerComponent & IALI_TricityCombat via GameplayTags.
 */
UCLASS(meta = (DisplayName = "Tricity Equipment Anim Notify"))
class TRICITYANIMATION_API UTricityEquipmentAnimNotify : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|AnimNotify")
	ETricityEquipmentNotifyEvent NotifyEvent = ETricityEquipmentNotifyEvent::EquipAttach;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|AnimNotify")
	FGameplayTag EventTag;

	virtual FString GetNotifyName_Implementation() const override;
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};
