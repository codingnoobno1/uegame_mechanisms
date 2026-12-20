#include "TricityLevelSanitizer.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/Level.h"
#include "Engine/PostProcessVolume.h"
#include "GameFramework/Actor.h"
#include "TricityInteriorV3Types.h"

namespace
{
	const FName ExposureTagName(FTricityLevelSanitizer::IndoorExposureTag);

	bool IsForbiddenComponent(const UActorComponent* C)
	{
		return C && (C->IsA<UDirectionalLightComponent>() || C->IsA<USkyLightComponent>() || C->IsA<USkyAtmosphereComponent>()
			|| C->IsA<UExponentialHeightFogComponent>() || C->IsA<UVolumetricCloudComponent>());
	}

	template <typename FVisitor>
	void Visit(const ULevel* Level, FVisitor&& Visitor)
	{
		if (!Level)
		{
			return;
		}
		for (AActor* Actor : Level->Actors)
		{
			if (IsValid(Actor))
			{
				Visitor(Actor);
			}
		}
	}
}

FTricityLevelSanitizer::FReport FTricityLevelSanitizer::Find(const ULevel* Level)
{
	FReport Report;
	Visit(Level, [&Report](AActor* Actor)
	{
		++Report.Actors;
		if (Actor->Tags.Contains(ExposureTagName))
		{
			++Report.IndoorExposureZones;
		}
		if (const APostProcessVolume* PPV = Cast<APostProcessVolume>(Actor))
		{
			if (PPV->bUnbound && PPV->bEnabled)
			{
				Report.Forbidden.Add(FString::Printf(TEXT("%s: unbound PostProcessVolume"), *Actor->GetName()));
			}
		}
		TInlineComponentArray<UActorComponent*> Components(Actor);
		for (const UActorComponent* C : Components)
		{
			if (IsForbiddenComponent(C))
			{
				Report.Forbidden.Add(FString::Printf(TEXT("%s: %s"), *Actor->GetName(), *C->GetClass()->GetName()));
			}
		}
	});
	return Report;
}

int32 FTricityLevelSanitizer::Sanitize(ULevel* Level, const FString& Label)
{
	int32 Count = 0;
	Visit(Level, [&Count, &Label](AActor* Actor)
	{
		if (APostProcessVolume* PPV = Cast<APostProcessVolume>(Actor))
		{
			if (PPV->bUnbound && PPV->bEnabled)
			{
				PPV->bEnabled = false;
				++Count;
				UE_LOG(LogTricityInteriorV3, Warning, TEXT("[TIV3] %s: disabled unbound post-process volume %s (fix the template)"), *Label, *Actor->GetName());
			}
		}
		TInlineComponentArray<UActorComponent*> Components(Actor);
		for (UActorComponent* C : Components)
		{
			if (IsForbiddenComponent(C))
			{
				if (USceneComponent* Scene = Cast<USceneComponent>(C))
				{
					Scene->SetVisibility(false);
				}
				++Count;
				UE_LOG(LogTricityInteriorV3, Warning, TEXT("[TIV3] %s: switched off %s on %s (fix the template)"), *Label, *C->GetClass()->GetName(), *Actor->GetName());
			}
		}
	});
	return Count;
}
