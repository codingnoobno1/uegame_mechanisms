#include "GMADASpawnSafetySubsystem.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Volume.h"

namespace
{
	const FName WaterVolumeTag(TEXT("TricityWaterVolume"));
	const FName WaterSurfaceTag(TEXT("RealismWater"));
	constexpr float WaterTraceHalfHeightCm = 10000.0f;
}

void UGMADASpawnSafetySubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	for (TActorIterator<AActor> It(&InWorld); It; ++It)
	{
		CacheActor(*It);
	}

	// Also catches actors whose components register later as streamed levels become available.
	ComponentsRegisteredHandle = InWorld.AddOnPostRegisterAllActorComponentsHandler(
		FOnPostRegisterAllActorComponents::FDelegate::CreateUObject(this, &UGMADASpawnSafetySubsystem::HandleActorComponentsRegistered));
}

void UGMADASpawnSafetySubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld(); World && ComponentsRegisteredHandle.IsValid())
	{
		World->RemoveOnPostRegisterAllActorComponentsHandler(ComponentsRegisteredHandle);
	}
	ComponentsRegisteredHandle.Reset();
	WaterVolumes.Reset();
	WaterSurfaces.Reset();
	Super::Deinitialize();
}

void UGMADASpawnSafetySubsystem::CacheActor(AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return;
	}

	if (Actor->ActorHasTag(WaterVolumeTag))
	{
		if (AVolume* Volume = Cast<AVolume>(Actor))
		{
			WaterVolumes.AddUnique(Volume);
		}
	}

	if (!Actor->ActorHasTag(WaterSurfaceTag))
	{
		return;
	}

	TArray<UPrimitiveComponent*> Components;
	Actor->GetComponents<UPrimitiveComponent>(Components);
	for (UPrimitiveComponent* Component : Components)
	{
		if (IsValid(Component) && Component->IsQueryCollisionEnabled())
		{
			WaterSurfaces.AddUnique(Component);
		}
	}
}

void UGMADASpawnSafetySubsystem::HandleActorComponentsRegistered(AActor* Actor)
{
	CacheActor(Actor);
}

bool UGMADASpawnSafetySubsystem::IsPointBelowTaggedWaterSurface(const FVector& SupportPoint, float MinimumWaterDepthCm) const
{
	bool bInsideWaterBroadPhase = false;
	for (const TWeakObjectPtr<AVolume>& WeakVolume : WaterVolumes)
	{
		const AVolume* Volume = WeakVolume.Get();
		if (!IsValid(Volume))
		{
			continue;
		}

		const FBoxSphereBounds& Bounds = Volume->GetBounds();
		if (FMath::Abs(SupportPoint.X - Bounds.Origin.X) <= Bounds.BoxExtent.X &&
			FMath::Abs(SupportPoint.Y - Bounds.Origin.Y) <= Bounds.BoxExtent.Y)
		{
			bInsideWaterBroadPhase = true;
			break;
		}
	}
	if (!bInsideWaterBroadPhase)
	{
		return false;
	}

	const FVector TraceStart = SupportPoint + FVector(0.0f, 0.0f, WaterTraceHalfHeightCm);
	const FVector TraceEnd = SupportPoint - FVector(0.0f, 0.0f, WaterTraceHalfHeightCm);
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(GMADASpawnWaterCheck), true);
	const float RequiredDepth = FMath::Max(0.0f, MinimumWaterDepthCm);

	for (const TWeakObjectPtr<UPrimitiveComponent>& WeakSurface : WaterSurfaces)
	{
		UPrimitiveComponent* Surface = WeakSurface.Get();
		if (!IsValid(Surface) || !Surface->IsRegistered() || !Surface->IsQueryCollisionEnabled())
		{
			continue;
		}

		const FBoxSphereBounds& Bounds = Surface->Bounds;
		if (FMath::Abs(SupportPoint.X - Bounds.Origin.X) > Bounds.BoxExtent.X ||
			FMath::Abs(SupportPoint.Y - Bounds.Origin.Y) > Bounds.BoxExtent.Y)
		{
			continue;
		}

		FHitResult WaterHit;
		if (Surface->LineTraceComponent(WaterHit, TraceStart, TraceEnd, QueryParams) &&
			WaterHit.ImpactPoint.Z >= SupportPoint.Z + RequiredDepth)
		{
			return true;
		}
	}

	return false;
}
