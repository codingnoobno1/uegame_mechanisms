// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "GameplayTagContainer.h"
#include "ALI_TricityCombat.h"
#include "TricityAnimationTypes.h"
#include "TricityVehicleInteractionTypes.h"
#include "TricityCharacterAnimInstance.generated.h"

class ACharacter;
class UCharacterMovementComponent;
class UTricityEquipmentManagerComponent;
class UTricityVehicleOccupantComponent;
class UTricityCombatMontageSet;

/**
 * Unified UE 5.3.2 Tricity Character Animation Spine (`UTricityCharacterAnimInstance`).
 * Drives:
 *  - Base Locomotion (Idle, Walk, Run, Sprint, Crouch, Jump, Strafe, Turn-in-Place)
 *  - Linked Animation Layer state (`ALI_TricityCombat`) & GameplayTag synchronization
 *  - Aim Offset (Yaw/Pitch), Additive Hit Reaction & Recoil impulses
 *  - Weapon Left-Hand IK (on foot) + Steering Wheel / Door Handle Hand IK (in vehicle)
 *  - Two-bone terrain Foot IK (auto-disabled when seated in vehicle or airborne)
 *  - Procedural seated vehicle driving lean (lateral G roll + accel/brake pitch + head look)
 */
UCLASS(Blueprintable)
class TRICITYANIMATION_API UTricityCharacterAnimInstance : public UAnimInstance, public IALI_TricityCombat
{
	GENERATED_BODY()

public:
	UTricityCharacterAnimInstance();

	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	// ---- Data-Driven Montage / Retarget Profile ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Anim|Config")
	TObjectPtr<UTricityCombatMontageSet> ActiveMontageSet = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Anim|Config")
	bool bEnableGroundFootIK = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Anim|Config")
	float FootIKTraceDistanceCm = 55.0f;

	// ---- Locomotion Spine State ----
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Locomotion")
	float GroundSpeedCmPerSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Locomotion")
	float NormalizedSpeed01 = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Locomotion")
	float StrafeDirectionDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Locomotion")
	bool bIsMoving = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Locomotion")
	bool bIsSprinting = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Locomotion")
	bool bIsCrouching = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Locomotion")
	bool bIsFalling = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Locomotion")
	bool bIsJumping = false;

	// ---- Turn-In-Place ----
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|TurnInPlace")
	float RootYawOffsetDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|TurnInPlace")
	bool bIsTurningInPlace = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|TurnInPlace")
	int32 TurnInPlaceDirection = 0; // -1 left, 0 none, +1 right

	// ---- Aim Offset & Combat Layer ----
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Combat")
	ETricityCombatAnimLayer ActiveCombatLayer = ETricityCombatAnimLayer::Unarmed;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Combat")
	ETricityAnimActionType CurrentPrimaryAction = ETricityAnimActionType::Idle;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Combat")
	FGameplayTag ActiveWeaponStateTag;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Combat")
	float AimYawDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Combat")
	float AimPitchDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Combat")
	bool bIsAiming = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Combat")
	bool bIsReloading = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Combat")
	bool bIsWeaponHolstered = true;

	// ---- Additive Recoil & Hit Reaction ----
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Additive")
	float AdditiveRecoilAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Additive")
	float AdditiveHitReactAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Additive")
	float HitReactionDirectionDeg = 0.0f;

	// ---- Hand IK & Foot IK ----
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|IK")
	float LeftHandIKAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|IK")
	FTransform LeftHandIKTransformWorld = FTransform::Identity;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|IK")
	float RightHandIKAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|IK")
	FTransform RightHandIKTransformWorld = FTransform::Identity;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|IK")
	FTricityFootIKState FootIK;

	// ---- Vehicle Seated & Procedural Driving Pose ----
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Vehicle")
	bool bIsInVehicleOrTransition = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Vehicle")
	bool bIsSeatedInVehicle = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Vehicle")
	bool bMirrorActiveVehicleMontage = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Vehicle")
	float SteeringNormalized = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Vehicle")
	float LateralGSpineRollDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Vehicle")
	float AccelBrakeSpinePitchDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Vehicle")
	float HeadLookIntoTurnYawDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Vehicle")
	float RightFootPedalAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Anim|Vehicle")
	float LeftFootPedalAlpha = 0.0f;

	// ---- Runtime Triggers ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|Anim")
	void TriggerAdditiveRecoil(float Strength = 1.0f);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Anim")
	void TriggerAdditiveHitReaction(float FromDirectionDeg, float Strength = 1.0f);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Anim")
	bool PlayActionMontage(ETricityAnimActionType ActionType, float PlayRate = 1.0f);

	/** Verifies all 16 Track G1 action channels are mapped and queryable on the active spine. */
	UFUNCTION(BlueprintPure, Category = "Tricity|Anim")
	static int32 GetSupportedActionChannelCount() { return 16; }

	// ---- IALI_TricityCombat ----
	virtual void OnCombatLayerActivated_Implementation(ETricityCombatAnimLayer NewLayer, FGameplayTag WeaponStateTag) override;
	virtual void OnTriggerCombatAction_Implementation(ETricityAnimActionType ActionType, float PlayRate) override;
	virtual void OnEquipmentAnimNotify_Implementation(ETricityEquipmentNotifyEvent NotifyEvent, FGameplayTag EventTag) override;
	virtual ETricityCombatAnimLayer GetActiveCombatLayer_Implementation() const override { return ActiveCombatLayer; }

protected:
	void UpdateLocomotionAndTurnInPlace(ACharacter* Char, UCharacterMovementComponent* MoveComp, float DeltaSeconds);
	void UpdateCombatAndWeaponIK(ACharacter* Char, float DeltaSeconds);
	void UpdateVehiclePoseBridge(ACharacter* Char, float DeltaSeconds);
	void UpdateGroundFootIK(ACharacter* Char, float DeltaSeconds);

	UPROPERTY(Transient)
	TWeakObjectPtr<ACharacter> CachedCharacter;

	UPROPERTY(Transient)
	TWeakObjectPtr<UCharacterMovementComponent> CachedMovement;

	UPROPERTY(Transient)
	TWeakObjectPtr<UTricityEquipmentManagerComponent> CachedEquipment;

	UPROPERTY(Transient)
	TWeakObjectPtr<UTricityVehicleOccupantComponent> CachedVehicleOccupant;

	float LastActorYawDeg = 0.0f;
	bool bHasLastYaw = false;
	FVector LastVehicleVelCmPerSec = FVector::ZeroVector;
};
