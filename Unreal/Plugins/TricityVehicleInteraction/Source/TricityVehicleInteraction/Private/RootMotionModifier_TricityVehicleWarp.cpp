// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "RootMotionModifier_TricityVehicleWarp.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Character.h"
#include "MotionWarpingComponent.h"

URootMotionModifier_TricityVehicleWarp::URootMotionModifier_TricityVehicleWarp(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bIgnoreZAxis = false;
}

void URootMotionModifier_TricityVehicleWarp::OnTargetTransformChanged()
{
	if (const ACharacter* CharacterOwner = GetCharacterOwner())
	{
		ActualStartTime = PreviousPosition;
		StartTransform = CharacterOwner->GetActorTransform();
		if (const UAnimSequenceBase* Anim = Animation.Get())
		{
			CachedRootMotion = UMotionWarpingUtilities::ExtractRootMotionFromAnimation(Anim, StartTime, EndTime);
		}
		else
		{
			CachedRootMotion = FTransform::Identity;
		}
	}
}

FTransform URootMotionModifier_TricityVehicleWarp::ProcessRootMotion(const FTransform& InRootMotion, float DeltaSeconds)
{
	const ACharacter* CharacterOwner = GetCharacterOwner();
	const UAnimSequenceBase* Anim = Animation.Get();
	if (!CharacterOwner || !Anim)
	{
		return InRootMotion;
	}

	const FTransform CharacterTransform = CharacterOwner->GetActorTransform();
	const FTransform MeshRelativeTransform(CharacterOwner->GetBaseRotationOffset(), CharacterOwner->GetBaseTranslationOffset());
	const FTransform MeshWorldTransform = MeshRelativeTransform * CharacterTransform;

	FTransform FinalRootMotion = InRootMotion;
	const FTransform RootMotionTotal = UMotionWarpingUtilities::ExtractRootMotionFromAnimation(Anim, PreviousPosition, EndTime);

	if (bLerpTranslation)
	{
		const FVector StartLocation = StartTransform.GetLocation();
		const FVector CurrentLocation = CharacterTransform.GetLocation();
		const FVector TargetLocation = GetTargetLocation();

		const float WindowDuration = FMath::Max(EndTime - StartTime, KINDA_SMALL_NUMBER);
		const float Alpha = FMath::Clamp((FMath::Min(CurrentPosition, EndTime) - StartTime) / WindowDuration, 0.0f, 1.0f);
		const FVector TargetLocThisFrame = FMath::Lerp(StartLocation, TargetLocation, Alpha);
		const FVector WorldDelta = TargetLocThisFrame - CurrentLocation;
		const FVector LocalDelta = MeshWorldTransform.InverseTransformVectorNoScale(WorldDelta);

		FinalRootMotion.SetTranslation(LocalDelta);
	}
	else if (bWarpTranslation)
	{
		FVector DeltaTranslation = InRootMotion.GetTranslation();

		const FTransform RootMotionDelta = UMotionWarpingUtilities::ExtractRootMotionFromAnimation(
			Anim, PreviousPosition, FMath::Min(CurrentPosition, EndTime));

		if (!bIgnoreXYAxes)
		{
			const float HorizontalDelta = RootMotionDelta.GetTranslation().Size2D();
			const float HorizontalTarget = FVector::Dist2D(CharacterTransform.GetLocation(), GetTargetLocation());
			const float HorizontalOriginal = RootMotionTotal.GetTranslation().Size2D();

			if (!FMath::IsNearlyZero(HorizontalOriginal, KINDA_SMALL_NUMBER))
			{
				const float HorizontalTranslationWarped = (HorizontalDelta * HorizontalTarget) / HorizontalOriginal;
				const FVector LocalDir2D = MeshWorldTransform.InverseTransformPositionNoScale(GetTargetLocation()).GetSafeNormal2D();
				DeltaTranslation.X = LocalDir2D.X * HorizontalTranslationWarped;
				DeltaTranslation.Y = LocalDir2D.Y * HorizontalTranslationWarped;
			}
			else
			{
				// Graceful fallback if the clip window has no XY root motion.
				const float WindowDuration = FMath::Max(EndTime - ActualStartTime, KINDA_SMALL_NUMBER);
				const float Alpha = FMath::Clamp((FMath::Min(CurrentPosition, EndTime) - ActualStartTime) / WindowDuration, 0.0f, 1.0f);
				const FVector TargetLocThisFrame = FMath::Lerp(StartTransform.GetLocation(), GetTargetLocation(), Alpha);
				const FVector LocalDelta = MeshWorldTransform.InverseTransformVectorNoScale(TargetLocThisFrame - CharacterTransform.GetLocation());
				DeltaTranslation.X = LocalDelta.X;
				DeltaTranslation.Y = LocalDelta.Y;
			}
		}

		if (!bIgnoreZAxis)
		{
			const float CachedZ = static_cast<float>(CachedRootMotion.GetTranslation().Z);
			if (WarpZTolerance < 0.0f || !FMath::IsNearlyZero(CachedZ, WarpZTolerance))
			{
				const float VerticalDelta = static_cast<float>(RootMotionDelta.GetTranslation().Z);
				const float VerticalTarget = static_cast<float>(GetTargetLocation().Z - CharacterTransform.GetLocation().Z);
				const float VerticalOriginal = static_cast<float>(RootMotionTotal.GetTranslation().Z);
				const float VerticalTranslationWarped = !FMath::IsNearlyZero(VerticalOriginal, KINDA_SMALL_NUMBER)
					? ((VerticalDelta * VerticalTarget) / VerticalOriginal)
					: 0.0f;
				DeltaTranslation.Z = VerticalTranslationWarped;
			}
			else
			{
				const float WindowDuration = FMath::Max(EndTime - ActualStartTime, KINDA_SMALL_NUMBER);
				const float Alpha = FMath::Clamp((FMath::Min(CurrentPosition, EndTime) - ActualStartTime) / WindowDuration, 0.0f, 1.0f);
				const double TargetZThisFrame = FMath::Lerp(StartTransform.GetLocation().Z, GetTargetLocation().Z, static_cast<double>(Alpha));
				DeltaTranslation.Z = TargetZThisFrame - CharacterTransform.GetLocation().Z;
			}
		}
		else
		{
			DeltaTranslation.Z = InRootMotion.GetTranslation().Z;
		}

		FinalRootMotion.SetTranslation(DeltaTranslation);
	}

	if (bWarpRotation)
	{
		FQuat WarpedRotation = WarpRotation(InRootMotion, RootMotionTotal, DeltaSeconds);

		if (bIgnoreYaw)
		{
			const float TwistAngle = WarpedRotation.Inverse().GetTwistAngle(FVector::UpVector);
			WarpedRotation = WarpedRotation * FQuat(FVector::UpVector, TwistAngle);
		}

		FinalRootMotion.SetRotation(WarpedRotation);
	}

	return FinalRootMotion;
}

void URootMotionModifier_TricityVehicleWarp::UpdateVehicleWarpTarget(
	UMotionWarpingComponent* MotionWarpingComp,
	FName TargetName,
	const USceneComponent* VehicleMesh,
	FName SocketName,
	const FTransform& FallbackLocalTransform,
	bool bFollowComponent)
{
	if (!MotionWarpingComp || TargetName.IsNone() || !VehicleMesh)
	{
		return;
	}

	if (!SocketName.IsNone() && VehicleMesh->DoesSocketExist(SocketName))
	{
		MotionWarpingComp->AddOrUpdateWarpTargetFromComponent(TargetName, VehicleMesh, SocketName, bFollowComponent);
	}
	else
	{
		const FTransform WorldTarget = FallbackLocalTransform * VehicleMesh->GetComponentTransform();
		MotionWarpingComp->AddOrUpdateWarpTargetFromTransform(TargetName, WorldTarget);
	}
}
