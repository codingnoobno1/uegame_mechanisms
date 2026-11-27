// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityEquipmentAnimNotify.h"
#include "ALI_TricityCombat.h"
#include "TricityEquipmentManagerComponent.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"

FString UTricityEquipmentAnimNotify::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("TricityEquip_%d"), static_cast<int32>(NotifyEvent));
}

void UTricityEquipmentAnimNotify::Notify(
	USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	if (!MeshComp)
	{
		return;
	}

	if (UAnimInstance* AnimInst = MeshComp->GetAnimInstance())
	{
		if (AnimInst->Implements<UALI_TricityCombat>())
		{
			IALI_TricityCombat::Execute_OnEquipmentAnimNotify(AnimInst, NotifyEvent, EventTag);
		}
	}

	if (AActor* Owner = MeshComp->GetOwner())
	{
		if (UTricityEquipmentManagerComponent* Equip = Owner->FindComponentByClass<UTricityEquipmentManagerComponent>())
		{
			Equip->HandleEquipmentAnimNotifyTag(EventTag, static_cast<uint8>(NotifyEvent));
		}
	}
}
