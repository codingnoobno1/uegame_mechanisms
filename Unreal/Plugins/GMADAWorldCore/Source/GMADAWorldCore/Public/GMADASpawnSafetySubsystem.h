#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GMADASpawnSafetySubsystem.generated.h"

class AActor;
class AVolume;
class UPrimitiveComponent;

/** Shared runtime safety queries for data-driven spawners. Water volumes are broad phase only;
 *  a tagged water surface must also cover the point and sit above its support point. */
UCLASS()
class GMADAWORLDCORE_API UGMADASpawnSafetySubsystem final : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** True only when a tagged water surface geometrically covers the XY and is at least the
	 * requested depth above the support point. Coordinates are Unreal centimetres. */
	bool IsPointBelowTaggedWaterSurface(const FVector& SupportPoint, float MinimumWaterDepthCm = 10.0f) const;

private:
	void CacheActor(AActor* Actor);
	void HandleActorComponentsRegistered(AActor* Actor);

	TArray<TWeakObjectPtr<AVolume>> WaterVolumes;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> WaterSurfaces;
	FDelegateHandle ComponentsRegisteredHandle;
};
