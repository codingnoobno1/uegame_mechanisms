// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "RootMotionModifier.h"
#include "RootMotionModifier_TricityVehicleWarp.generated.h"

class UMotionWarpingComponent;
class USceneComponent;

/**
 * Vehicle-specific Motion Warping modifier modeled after Epic City Sample's SimpleWarp
 * with curb/suspension-safe Z lerping, zero-duration guards, and proper mesh-space
 * translation conversion for Manny/Quinn (-90 deg mesh yaw).
 */
UCLASS(meta = (DisplayName = "Tricity Vehicle Warp"))
class TRICITYVEHICLEINTERACTION_API URootMotionModifier_TricityVehicleWarp : public URootMotionModifier_Warp
{
	GENERATED_BODY()

public:
	URootMotionModifier_TricityVehicleWarp(const FObjectInitializer& ObjectInitializer);

	/** Ignore horizontal XY warping (useful for vertical-only seat drop windows). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Config", meta = (EditCondition = "bWarpTranslation"))
	bool bIgnoreXYAxes = false;

	/**
	 * When the authored animation has less than this much Z root displacement (cm),
	 * linearly interpolate Z across the warp window instead of scaling near-zero root motion.
	 * Prevents curb / suspension height mismatches from clipping or stalling entry.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Config", meta = (EditCondition = "bWarpTranslation && !bIgnoreZAxis"))
	float WarpZTolerance = 1.0f;

	/** Directly lerp translation toward the warp target across the window even if animation root motion is zero. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Config")
	bool bLerpTranslation = false;

	/** Strip yaw contribution from warped rotation when only pitch/roll alignment is desired. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Config", meta = (EditCondition = "bWarpRotation"))
	bool bIgnoreYaw = false;

	virtual void OnTargetTransformChanged() override;
	virtual FTransform ProcessRootMotion(const FTransform& InRootMotion, float DeltaSeconds) override;

	/**
	 * Registers or updates a warp target bound to a vehicle socket (following suspension movement
	 * when the socket exists) or falling back to a component-local transform when sockets are absent.
	 */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|MotionWarping")
	static void UpdateVehicleWarpTarget(
		UMotionWarpingComponent* MotionWarpingComp,
		FName TargetName,
		const USceneComponent* VehicleMesh,
		FName SocketName,
		const FTransform& FallbackLocalTransform,
		bool bFollowComponent = true);

protected:
	UPROPERTY(Transient)
	FTransform CachedRootMotion = FTransform::Identity;
};
