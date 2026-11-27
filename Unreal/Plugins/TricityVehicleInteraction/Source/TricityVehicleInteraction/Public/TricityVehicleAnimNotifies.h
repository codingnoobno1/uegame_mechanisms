// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TricityVehicleInteractionTypes.h"
#include "TricityVehicleAnimNotifies.generated.h"

/**
 * Triggers a synchronized vehicle door command (Open / Close / Latch) from a character entry or exit montage.
 */
UCLASS(meta = (DisplayName = "Tricity Vehicle Door"))
class TRICITYVEHICLEINTERACTION_API UAnimNotify_TricityVehicleDoor : public UAnimNotify
{
	GENERATED_BODY()

public:
	UAnimNotify_TricityVehicleDoor();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle")
	ETricityDoorCommand Command = ETricityDoorCommand::Open;

	/** Optional swing duration override in seconds (<= 0 uses the door profile default). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle")
	float DurationOverrideSec = -1.0f;

	virtual FString GetNotifyName_Implementation() const override;
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};

/**
 * Attaches the character to the vehicle seat socket (and hands over driver possession if Driver)
 * or detaches the character back into root-motion world space during exit.
 */
UCLASS(meta = (DisplayName = "Tricity Vehicle Seat Attach"))
class TRICITYVEHICLEINTERACTION_API UAnimNotify_TricitySeatAttach : public UAnimNotify
{
	GENERATED_BODY()

public:
	UAnimNotify_TricitySeatAttach();

	/** True = attach into seat; False = detach from seat for exit montage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle")
	bool bAttach = true;

	virtual FString GetNotifyName_Implementation() const override;
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};

/**
 * Signals engine ignition start / stop so Chaos handbrake / park mode releases on cue.
 */
UCLASS(meta = (DisplayName = "Tricity Vehicle Ignition"))
class TRICITYVEHICLEINTERACTION_API UAnimNotify_TricityVehicleIgnition : public UAnimNotify
{
	GENERATED_BODY()

public:
	UAnimNotify_TricityVehicleIgnition();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle")
	bool bStartEngine = true;

	virtual FString GetNotifyName_Implementation() const override;
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};

/**
 * Activates smooth world-space Hand IK targeting a vehicle door handle, steering wheel,
 * or gear shifter for the exact duration of the montage contact window.
 */
UCLASS(meta = (DisplayName = "Tricity Vehicle Hand IK"))
class TRICITYVEHICLEINTERACTION_API UAnimNotifyState_TricityVehicleHandIK : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UAnimNotifyState_TricityVehicleHandIK();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|IK")
	ETricityHandSlot HandSlot = ETricityHandSlot::Left;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|IK")
	ETricityHandIKTarget TargetType = ETricityHandIKTarget::ExteriorHandle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|IK", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BlendInSec = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|IK", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BlendOutSec = 0.15f;

	virtual FString GetNotifyName_Implementation() const override;
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};

/**
 * Marks the safe early-cancel window during approach/door opening where player movement input
 * or pressing Interact again can cleanly abort entry without stranding the character.
 */
UCLASS(meta = (DisplayName = "Tricity Vehicle Cancel Window"))
class TRICITYVEHICLEINTERACTION_API UAnimNotifyState_TricityCancelWindow : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UAnimNotifyState_TricityCancelWindow();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle")
	bool bAllowMoveCancel = true;

	virtual FString GetNotifyName_Implementation() const override;
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};
