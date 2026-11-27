// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityVehicleAnimNotifies.h"
#include "Components/SkeletalMeshComponent.h"
#include "TricityVehicleOccupantComponent.h"

namespace
{
	UTricityVehicleOccupantComponent* ResolveOccupantComponent(USkeletalMeshComponent* MeshComp)
	{
		if (!MeshComp)
		{
			return nullptr;
		}
		if (AActor* Owner = MeshComp->GetOwner())
		{
			return Owner->FindComponentByClass<UTricityVehicleOccupantComponent>();
		}
		return nullptr;
	}
}

// ============================================================================
// UAnimNotify_TricityVehicleDoor
// ============================================================================

UAnimNotify_TricityVehicleDoor::UAnimNotify_TricityVehicleDoor()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(64, 196, 255, 255);
#endif
}

FString UAnimNotify_TricityVehicleDoor::GetNotifyName_Implementation() const
{
	switch (Command)
	{
	case ETricityDoorCommand::Open:  return TEXT("TricityDoor: Open");
	case ETricityDoorCommand::Close: return TEXT("TricityDoor: Close");
	case ETricityDoorCommand::Latch: return TEXT("TricityDoor: Latch");
	default:                         return TEXT("TricityDoor");
	}
}

void UAnimNotify_TricityVehicleDoor::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	if (UTricityVehicleOccupantComponent* OccupantComp = ResolveOccupantComponent(MeshComp))
	{
		OccupantComp->HandleNotifyDoorCommand(Command, DurationOverrideSec);
	}
}

// ============================================================================
// UAnimNotify_TricitySeatAttach
// ============================================================================

UAnimNotify_TricitySeatAttach::UAnimNotify_TricitySeatAttach()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(96, 230, 128, 255);
#endif
}

FString UAnimNotify_TricitySeatAttach::GetNotifyName_Implementation() const
{
	return bAttach ? TEXT("TricitySeat: Attach") : TEXT("TricitySeat: Detach");
}

void UAnimNotify_TricitySeatAttach::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	if (UTricityVehicleOccupantComponent* OccupantComp = ResolveOccupantComponent(MeshComp))
	{
		OccupantComp->HandleNotifySeatAttach(bAttach);
	}
}

// ============================================================================
// UAnimNotify_TricityVehicleIgnition
// ============================================================================

UAnimNotify_TricityVehicleIgnition::UAnimNotify_TricityVehicleIgnition()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(255, 196, 64, 255);
#endif
}

FString UAnimNotify_TricityVehicleIgnition::GetNotifyName_Implementation() const
{
	return bStartEngine ? TEXT("TricityIgnition: Start") : TEXT("TricityIgnition: Stop");
}

void UAnimNotify_TricityVehicleIgnition::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	if (UTricityVehicleOccupantComponent* OccupantComp = ResolveOccupantComponent(MeshComp))
	{
		OccupantComp->HandleNotifyIgnition(bStartEngine);
	}
}

// ============================================================================
// UAnimNotifyState_TricityVehicleHandIK
// ============================================================================

UAnimNotifyState_TricityVehicleHandIK::UAnimNotifyState_TricityVehicleHandIK()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(255, 120, 210, 255);
#endif
}

FString UAnimNotifyState_TricityVehicleHandIK::GetNotifyName_Implementation() const
{
	return TEXT("TricityVehicleHandIK");
}

void UAnimNotifyState_TricityVehicleHandIK::NotifyBegin(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	float TotalDuration,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	if (UTricityVehicleOccupantComponent* OccupantComp = ResolveOccupantComponent(MeshComp))
	{
		OccupantComp->HandleNotifyHandIKBegin(HandSlot, TargetType, BlendInSec, BlendOutSec);
	}
}

void UAnimNotifyState_TricityVehicleHandIK::NotifyEnd(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	if (UTricityVehicleOccupantComponent* OccupantComp = ResolveOccupantComponent(MeshComp))
	{
		OccupantComp->HandleNotifyHandIKEnd(HandSlot, TargetType, BlendOutSec);
	}
}

// ============================================================================
// UAnimNotifyState_TricityCancelWindow
// ============================================================================

UAnimNotifyState_TricityCancelWindow::UAnimNotifyState_TricityCancelWindow()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(255, 160, 80, 255);
#endif
}

FString UAnimNotifyState_TricityCancelWindow::GetNotifyName_Implementation() const
{
	return TEXT("TricityCancelWindow");
}

void UAnimNotifyState_TricityCancelWindow::NotifyBegin(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	float TotalDuration,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	if (UTricityVehicleOccupantComponent* OccupantComp = ResolveOccupantComponent(MeshComp))
	{
		OccupantComp->HandleNotifyCancelWindowChanged(true, bAllowMoveCancel);
	}
}

void UAnimNotifyState_TricityCancelWindow::NotifyEnd(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	if (UTricityVehicleOccupantComponent* OccupantComp = ResolveOccupantComponent(MeshComp))
	{
		OccupantComp->HandleNotifyCancelWindowChanged(false, false);
	}
}
