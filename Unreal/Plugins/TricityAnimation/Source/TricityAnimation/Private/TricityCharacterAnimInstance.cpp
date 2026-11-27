// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityCharacterAnimInstance.h"
#include "TricityEquipmentManagerComponent.h"
#include "TricityVehicleInteractionComponent.h"
#include "TricityVehicleOccupantComponent.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UTricityCharacterAnimInstance::UTricityCharacterAnimInstance()
{
}

void UTricityCharacterAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	APawn* Pawn = TryGetPawnOwner();
	if (ACharacter* Char = Cast<ACharacter>(Pawn))
	{
		CachedCharacter = Char;
		CachedMovement = Char->GetCharacterMovement();
		CachedEquipment = Char->FindComponentByClass<UTricityEquipmentManagerComponent>();
		CachedVehicleOccupant = Char->FindComponentByClass<UTricityVehicleOccupantComponent>();
	}
}

void UTricityCharacterAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (DeltaSeconds <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	ACharacter* Char = CachedCharacter.Get();
	if (!Char)
	{
		Char = Cast<ACharacter>(TryGetPawnOwner());
		CachedCharacter = Char;
		if (Char)
		{
			CachedMovement = Char->GetCharacterMovement();
			CachedEquipment = Char->FindComponentByClass<UTricityEquipmentManagerComponent>();
			CachedVehicleOccupant = Char->FindComponentByClass<UTricityVehicleOccupantComponent>();
		}
	}
	if (!Char)
	{
		return;
	}

	// Decay additive channels cleanly every tick
	AdditiveRecoilAlpha = FMath::FInterpTo(AdditiveRecoilAlpha, 0.0f, DeltaSeconds, 14.0f);
	AdditiveHitReactAlpha = FMath::FInterpTo(AdditiveHitReactAlpha, 0.0f, DeltaSeconds, 7.5f);

	UpdateVehiclePoseBridge(Char, DeltaSeconds);
	UpdateLocomotionAndTurnInPlace(Char, CachedMovement.Get(), DeltaSeconds);
	UpdateCombatAndWeaponIK(Char, DeltaSeconds);
	UpdateGroundFootIK(Char, DeltaSeconds);
}

void UTricityCharacterAnimInstance::UpdateLocomotionAndTurnInPlace(
	ACharacter* Char, UCharacterMovementComponent* MoveComp, float DeltaSeconds)
{
	const FVector Vel = Char->GetVelocity();
	const FVector Vel2D(Vel.X, Vel.Y, 0.0f);
	GroundSpeedCmPerSec = static_cast<float>(Vel2D.Size());
	bIsMoving = (!bIsInVehicleOrTransition) && (GroundSpeedCmPerSec > 3.5f);

	const float MaxWalk = MoveComp ? FMath::Max(1.0f, MoveComp->MaxWalkSpeed) : 500.0f;
	NormalizedSpeed01 = FMath::Clamp(GroundSpeedCmPerSec / MaxWalk, 0.0f, 1.0f);
	bIsCrouching = MoveComp ? MoveComp->IsCrouching() : Char->bIsCrouched;
	bIsFalling = MoveComp ? MoveComp->IsFalling() : false;
	bIsJumping = bIsFalling && (Vel.Z > 80.0f);
	bIsSprinting = (!bIsCrouching && !bIsFalling && GroundSpeedCmPerSec > 460.0f);

	// Strafe direction angle (-180..+180 deg) relative to actor forward
	if (bIsMoving)
	{
		const FRotator VelRot = Vel2D.ToOrientationRotator();
		StrafeDirectionDeg = FMath::FindDeltaAngleDegrees(Char->GetActorRotation().Yaw, VelRot.Yaw);
	}
	else
	{
		StrafeDirectionDeg = FMath::FInterpTo(StrafeDirectionDeg, 0.0f, DeltaSeconds, 10.0f);
	}

	// Turn-in-place yaw accumulator while stationary on foot
	const float CurYaw = Char->GetActorRotation().Yaw;
	if (!bHasLastYaw)
	{
		LastActorYawDeg = CurYaw;
		bHasLastYaw = true;
	}
	const float DeltaYaw = FMath::FindDeltaAngleDegrees(LastActorYawDeg, CurYaw);
	LastActorYawDeg = CurYaw;

	if (!bIsMoving && !bIsInVehicleOrTransition && !bIsFalling)
	{
		RootYawOffsetDeg = FMath::Clamp(RootYawOffsetDeg - DeltaYaw, -90.0f, 90.0f);
		if (FMath::Abs(RootYawOffsetDeg) > 52.0f)
		{
			bIsTurningInPlace = true;
			TurnInPlaceDirection = (RootYawOffsetDeg > 0.0f) ? -1 : 1;
		}
		if (bIsTurningInPlace)
		{
			RootYawOffsetDeg = FMath::FInterpTo(RootYawOffsetDeg, 0.0f, DeltaSeconds, 7.5f);
			if (FMath::Abs(RootYawOffsetDeg) < 6.0f)
			{
				bIsTurningInPlace = false;
				TurnInPlaceDirection = 0;
			}
		}
	}
	else
	{
		RootYawOffsetDeg = FMath::FInterpTo(RootYawOffsetDeg, 0.0f, DeltaSeconds, 12.0f);
		bIsTurningInPlace = false;
		TurnInPlaceDirection = 0;
	}

	// Aim Offset (ControlRotation vs ActorRotation)
	const FRotator AimDelta = (Char->GetBaseAimRotation() - Char->GetActorRotation()).GetNormalized();
	AimYawDeg = FMath::Clamp(AimDelta.Yaw, -90.0f, 90.0f);
	AimPitchDeg = FMath::Clamp(AimDelta.Pitch, -75.0f, 75.0f);

	// Resolve primary action enum for telemetry & state-machine binding
	if (bIsSeatedInVehicle)
	{
		CurrentPrimaryAction = ETricityAnimActionType::SeatedVehicle;
	}
	else if (bIsJumping || bIsFalling)
	{
		CurrentPrimaryAction = ETricityAnimActionType::Jump;
	}
	else if (bIsCrouching)
	{
		CurrentPrimaryAction = ETricityAnimActionType::Crouch;
	}
	else if (bIsSprinting)
	{
		CurrentPrimaryAction = ETricityAnimActionType::Sprint;
	}
	else if (bIsMoving && FMath::Abs(StrafeDirectionDeg) > 45.0f)
	{
		CurrentPrimaryAction = ETricityAnimActionType::Strafe;
	}
	else if (GroundSpeedCmPerSec > 260.0f)
	{
		CurrentPrimaryAction = ETricityAnimActionType::Run;
	}
	else if (bIsMoving)
	{
		CurrentPrimaryAction = ETricityAnimActionType::Walk;
	}
	else if (bIsTurningInPlace)
	{
		CurrentPrimaryAction = ETricityAnimActionType::TurnInPlace;
	}
	else
	{
		CurrentPrimaryAction = ETricityAnimActionType::Idle;
	}
}

void UTricityCharacterAnimInstance::UpdateCombatAndWeaponIK(ACharacter* Char, float DeltaSeconds)
{
	UTricityEquipmentManagerComponent* Equip = CachedEquipment.Get();
	if (!Equip)
	{
		return;
	}

	const ETricityWeaponAnimState WState = Equip->GetAnimState();
	bIsAiming = (WState == ETricityWeaponAnimState::Aiming || WState == ETricityWeaponAnimState::Firing);
	bIsReloading = Equip->IsReloading() || (WState == ETricityWeaponAnimState::Reloading);
	bIsWeaponHolstered = Equip->GetEquippedWeaponId().IsNone() || (WState == ETricityWeaponAnimState::Unarmed);

	if (bIsSeatedInVehicle)
	{
		ActiveCombatLayer = (CachedVehicleOccupant.IsValid() && CachedVehicleOccupant->GetActiveSeatIndex() == 0)
			? ETricityCombatAnimLayer::SeatedDriver
			: ETricityCombatAnimLayer::SeatedPassenger;
	}
	else if (bIsWeaponHolstered)
	{
		ActiveCombatLayer = ETricityCombatAnimLayer::Unarmed;
	}
	else
	{
		switch (Equip->GetActiveCategory())
		{
		case ETricityWeaponCategory::HandheldRanged: ActiveCombatLayer = ETricityCombatAnimLayer::HandheldRanged; break;
		case ETricityWeaponCategory::LongRange:      ActiveCombatLayer = ETricityCombatAnimLayer::LongRange; break;
		case ETricityWeaponCategory::Melee:          ActiveCombatLayer = ETricityCombatAnimLayer::Melee; break;
		default:                                     ActiveCombatLayer = ETricityCombatAnimLayer::Tool; break;
		}
	}

	if (!bIsInVehicleOrTransition)
	{
		if (bIsReloading)
		{
			CurrentPrimaryAction = ETricityAnimActionType::Reload;
		}
		else if (WState == ETricityWeaponAnimState::Firing)
		{
			CurrentPrimaryAction = ETricityAnimActionType::FictionalFire;
		}
		else if (bIsAiming)
		{
			CurrentPrimaryAction = ETricityAnimActionType::Aim;
		}
		else if (AdditiveHitReactAlpha > 0.25f)
		{
			CurrentPrimaryAction = ETricityAnimActionType::HitReaction;
		}

		// On-foot weapon Left-Hand IK (guard grip on skeletal weapon socket when armed & not reloading)
		const float TargetLH = (!bIsWeaponHolstered && !bIsReloading &&
			(ActiveCombatLayer == ETricityCombatAnimLayer::HandheldRanged || ActiveCombatLayer == ETricityCombatAnimLayer::LongRange))
			? 1.0f : 0.0f;
		LeftHandIKAlpha = FMath::FInterpTo(LeftHandIKAlpha, TargetLH, DeltaSeconds, 12.0f);
		RightHandIKAlpha = FMath::FInterpTo(RightHandIKAlpha, 0.0f, DeltaSeconds, 12.0f);
	}
}

void UTricityCharacterAnimInstance::UpdateVehiclePoseBridge(ACharacter* Char, float DeltaSeconds)
{
	UTricityVehicleOccupantComponent* Occ = CachedVehicleOccupant.Get();
	if (!Occ)
	{
		bIsInVehicleOrTransition = false;
		bIsSeatedInVehicle = false;
		return;
	}

	bIsInVehicleOrTransition = Occ->IsInVehicleOrTransition();
	bIsSeatedInVehicle = Occ->IsSeatedInVehicle();
	bMirrorActiveVehicleMontage = Occ->GetActiveMontageMirrored();

	const FTricityVehicleHandIKState& VIK = Occ->GetHandIKState();
	if (bIsInVehicleOrTransition)
	{
		LeftHandIKAlpha = VIK.LeftHandIKAlpha;
		LeftHandIKTransformWorld = VIK.LeftHandTargetWorld;
		RightHandIKAlpha = VIK.RightHandIKAlpha;
		RightHandIKTransformWorld = VIK.RightHandTargetWorld;
		SteeringNormalized = VIK.SteeringNormalized;
		LateralGSpineRollDeg = VIK.LateralGSpineRollDeg;
		HeadLookIntoTurnYawDeg = VIK.HeadLookIntoTurnYawDeg;

		// Compute longitudinal acceleration/braking spine pitch lean + pedal foot IK alpha
		float TargetPitchDeg = 0.0f;
		float TargetRightPedal = 0.0f;
		float TargetLeftPedal = 0.0f;
		if (UTricityVehicleInteractionComponent* Veh = Occ->GetActiveVehicle())
		{
			if (const AActor* VehActor = Veh->GetOwner())
			{
				const FVector Vel = VehActor->GetVelocity();
				const FVector Accel = (Vel - LastVehicleVelCmPerSec) / FMath::Max(0.001f, DeltaSeconds);
				LastVehicleVelCmPerSec = Vel;
				const float FwdAccelMps2 = static_cast<float>(FVector::DotProduct(Accel, VehActor->GetActorForwardVector()) * 0.01);
				// Accelerating tilts driver slightly back (-pitch), braking tilts driver slightly forward (+pitch)
				TargetPitchDeg = FMath::Clamp(-FwdAccelMps2 * 0.85f, -7.5f, 8.5f);
				if (VIK.bUseSteeringWheelIK)
				{
					TargetRightPedal = 1.0f; // Right foot on RHD accelerator / brake pedal
					TargetLeftPedal = (Veh->GetCurrentGear() > 0) ? 0.35f : 0.75f; // Left foot footrest / clutch
				}
			}
		}
		AccelBrakeSpinePitchDeg = FMath::FInterpTo(AccelBrakeSpinePitchDeg, TargetPitchDeg, DeltaSeconds, 6.5f);
		RightFootPedalAlpha = FMath::FInterpTo(RightFootPedalAlpha, TargetRightPedal, DeltaSeconds, 8.0f);
		LeftFootPedalAlpha = FMath::FInterpTo(LeftFootPedalAlpha, TargetLeftPedal, DeltaSeconds, 8.0f);
	}
	else
	{
		SteeringNormalized = 0.0f;
		LateralGSpineRollDeg = FMath::FInterpTo(LateralGSpineRollDeg, 0.0f, DeltaSeconds, 8.0f);
		AccelBrakeSpinePitchDeg = FMath::FInterpTo(AccelBrakeSpinePitchDeg, 0.0f, DeltaSeconds, 8.0f);
		HeadLookIntoTurnYawDeg = FMath::FInterpTo(HeadLookIntoTurnYawDeg, 0.0f, DeltaSeconds, 8.0f);
		RightFootPedalAlpha = 0.0f;
		LeftFootPedalAlpha = 0.0f;
	}
}

void UTricityCharacterAnimInstance::UpdateGroundFootIK(ACharacter* Char, float DeltaSeconds)
{
	if (!bEnableGroundFootIK || bIsInVehicleOrTransition || bIsFalling)
	{
		FootIK.FootIKAlpha = FMath::FInterpTo(FootIK.FootIKAlpha, 0.0f, DeltaSeconds, 12.0f);
		FootIK.LeftFootOffsetZ = FMath::FInterpTo(FootIK.LeftFootOffsetZ, 0.0f, DeltaSeconds, 12.0f);
		FootIK.RightFootOffsetZ = FMath::FInterpTo(FootIK.RightFootOffsetZ, 0.0f, DeltaSeconds, 12.0f);
		FootIK.PelvisOffsetZ = FMath::FInterpTo(FootIK.PelvisOffsetZ, 0.0f, DeltaSeconds, 12.0f);
		return;
	}

	UWorld* World = Char->GetWorld();
	USkeletalMeshComponent* Mesh = Char->GetMesh();
	if (!World || !Mesh)
	{
		return;
	}

	auto TraceFoot = [&](FName BoneName, float& OutOffsetZ, FRotator& OutRot) -> bool
	{
		if (Mesh->GetBoneIndex(BoneName) == INDEX_NONE)
		{
			return false;
		}
		const FVector FootLoc = Mesh->GetBoneLocation(BoneName);
		const FVector Start(FootLoc.X, FootLoc.Y, Char->GetActorLocation().Z);
		const FVector End = Start - FVector(0.0, 0.0, 95.0 + FootIKTraceDistanceCm);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(TricityFootIK), false, Char);
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
		{
			const float CapsuleBottomZ = Char->GetActorLocation().Z - 88.0f;
			OutOffsetZ = FMath::Clamp(static_cast<float>(Hit.ImpactPoint.Z - CapsuleBottomZ), -28.0f, 24.0f);
			const float Roll = FMath::RadiansToDegrees(FMath::Atan2(Hit.ImpactNormal.Y, Hit.ImpactNormal.Z));
			const float Pitch = -FMath::RadiansToDegrees(FMath::Atan2(Hit.ImpactNormal.X, Hit.ImpactNormal.Z));
			OutRot = FRotator(FMath::Clamp(Pitch, -25.0f, 25.0f), 0.0f, FMath::Clamp(Roll, -25.0f, 25.0f));
			return true;
		}
		return false;
	};

	float TargetL = 0.0f, TargetR = 0.0f;
	FRotator RotL = FRotator::ZeroRotator, RotR = FRotator::ZeroRotator;
	const bool bHitL = TraceFoot(TEXT("foot_l"), TargetL, RotL);
	const bool bHitR = TraceFoot(TEXT("foot_r"), TargetR, RotR);
	const float TargetAlpha = (bHitL || bHitR) ? 1.0f : 0.0f;
	const float TargetPelvis = FMath::Min(TargetL, TargetR);

	FootIK.FootIKAlpha = FMath::FInterpTo(FootIK.FootIKAlpha, TargetAlpha, DeltaSeconds, 12.0f);
	FootIK.LeftFootOffsetZ = FMath::FInterpTo(FootIK.LeftFootOffsetZ, TargetL - TargetPelvis, DeltaSeconds, 14.0f);
	FootIK.RightFootOffsetZ = FMath::FInterpTo(FootIK.RightFootOffsetZ, TargetR - TargetPelvis, DeltaSeconds, 14.0f);
	FootIK.PelvisOffsetZ = FMath::FInterpTo(FootIK.PelvisOffsetZ, TargetPelvis, DeltaSeconds, 12.0f);
	FootIK.LeftFootRotation = FMath::RInterpTo(FootIK.LeftFootRotation, RotL, DeltaSeconds, 12.0f);
	FootIK.RightFootRotation = FMath::RInterpTo(FootIK.RightFootRotation, RotR, DeltaSeconds, 12.0f);
}

void UTricityCharacterAnimInstance::TriggerAdditiveRecoil(float Strength)
{
	AdditiveRecoilAlpha = FMath::Clamp(Strength, 0.0f, 1.0f);
}

void UTricityCharacterAnimInstance::TriggerAdditiveHitReaction(float FromDirectionDeg, float Strength)
{
	HitReactionDirectionDeg = FromDirectionDeg;
	AdditiveHitReactAlpha = FMath::Clamp(Strength, 0.0f, 1.0f);
	PlayActionMontage(ETricityAnimActionType::HitReaction, 1.0f);
}

bool UTricityCharacterAnimInstance::PlayActionMontage(ETricityAnimActionType ActionType, float PlayRate)
{
	CurrentPrimaryAction = ActionType;
	if (!ActiveMontageSet)
	{
		return false;
	}
	if (const TSoftObjectPtr<UAnimMontage>* MontagePtr = ActiveMontageSet->ActionMontages.Find(ActionType))
	{
		if (UAnimMontage* Montage = MontagePtr->LoadSynchronous())
		{
			return Montage_Play(Montage, FMath::Max(0.1f, PlayRate)) > 0.0f;
		}
	}
	return false;
}

void UTricityCharacterAnimInstance::OnCombatLayerActivated_Implementation(ETricityCombatAnimLayer NewLayer, FGameplayTag WeaponStateTag)
{
	ActiveCombatLayer = NewLayer;
	ActiveWeaponStateTag = WeaponStateTag;
}

void UTricityCharacterAnimInstance::OnTriggerCombatAction_Implementation(ETricityAnimActionType ActionType, float PlayRate)
{
	if (ActionType == ETricityAnimActionType::FictionalFire)
	{
		TriggerAdditiveRecoil(1.0f);
	}
	PlayActionMontage(ActionType, PlayRate);
}

void UTricityCharacterAnimInstance::OnEquipmentAnimNotify_Implementation(ETricityEquipmentNotifyEvent NotifyEvent, FGameplayTag EventTag)
{
	if (EventTag.IsValid())
	{
		ActiveWeaponStateTag = EventTag;
	}
	if (NotifyEvent == ETricityEquipmentNotifyEvent::FireImpulse)
	{
		TriggerAdditiveRecoil(1.0f);
	}
	else if (NotifyEvent == ETricityEquipmentNotifyEvent::HitReactionRecover)
	{
		AdditiveHitReactAlpha = 0.0f;
	}
}
