// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TricityAnimationTypes.generated.h"

class UAnimMontage;
class UAnimSequence;
class UBlendSpace;
class UAimOffsetBlendSpace;
class UMirrorDataTable;
class USkeleton;

/** All 16 required Track G1 initial character animation states/actions. */
UENUM(BlueprintType)
enum class ETricityAnimActionType : uint8
{
	Idle          UMETA(DisplayName = "Idle"),
	Walk          UMETA(DisplayName = "Walking"),
	Run           UMETA(DisplayName = "Running"),
	Sprint        UMETA(DisplayName = "Sprinting"),
	Crouch        UMETA(DisplayName = "Crouching"),
	Jump          UMETA(DisplayName = "Jumping"),
	Strafe        UMETA(DisplayName = "Strafing"),
	TurnInPlace   UMETA(DisplayName = "Turning In Place"),
	ItemPickup    UMETA(DisplayName = "Item Pickup"),
	Equip         UMETA(DisplayName = "Equip"),
	Holster       UMETA(DisplayName = "Holster"),
	Aim           UMETA(DisplayName = "Aim"),
	FictionalFire UMETA(DisplayName = "Fictional Shooting"),
	Reload        UMETA(DisplayName = "Reload"),
	HitReaction   UMETA(DisplayName = "Hit Reaction"),
	SeatedVehicle UMETA(DisplayName = "Seated Vehicle")
};

UENUM(BlueprintType)
enum class ETricityCombatAnimLayer : uint8
{
	Unarmed,
	HandheldRanged,
	LongRange,
	Melee,
	Tool,
	SeatedDriver,
	SeatedPassenger
};

UENUM(BlueprintType)
enum class ETricityEquipmentNotifyEvent : uint8
{
	EquipAttach,
	HolsterAttach,
	ReloadMagOut,
	ReloadMagIn,
	ReloadComplete,
	PickupGrab,
	FireImpulse,
	HitReactionRecover
};

USTRUCT(BlueprintType)
struct TRICITYANIMATION_API FTricityFootIKState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|FootIK")
	float FootIKAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|FootIK")
	float LeftFootOffsetZ = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|FootIK")
	float RightFootOffsetZ = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|FootIK")
	float PelvisOffsetZ = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|FootIK")
	FRotator LeftFootRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|FootIK")
	FRotator RightFootRotation = FRotator::ZeroRotator;
};

/**
 * Data-driven combat & locomotion animation asset profile (zero hardcoded paths in Character C++).
 * Explicitly tracks target Skeleton & MirrorDataTable so UE4/Lyra/Mixamo assets are validated before binding.
 */
UCLASS(BlueprintType)
class TRICITYANIMATION_API UTricityCombatMontageSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Anim|Skeleton")
	TSoftObjectPtr<USkeleton> TargetSkeleton;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Anim|Skeleton")
	TSoftObjectPtr<UMirrorDataTable> MirrorDataTable;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Anim|Locomotion")
	TSoftObjectPtr<UBlendSpace> LocomotionBlendSpace;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Anim|Locomotion")
	TSoftObjectPtr<UBlendSpace> CrouchStrafeBlendSpace;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Anim|Aim")
	TSoftObjectPtr<UAimOffsetBlendSpace> AimOffsetSpace;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Anim|Sequences")
	TMap<ETricityAnimActionType, TSoftObjectPtr<UAnimSequence>> ActionSequences;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Anim|Montages")
	TMap<ETricityAnimActionType, TSoftObjectPtr<UAnimMontage>> ActionMontages;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Anim|Tags")
	FGameplayTag LinkedLayerTag;
};
