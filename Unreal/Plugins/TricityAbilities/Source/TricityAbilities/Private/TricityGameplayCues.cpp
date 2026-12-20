// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityGameplayCues.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

bool UGameplayCueNotify_TricityCombat::OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	if (!MyTarget || MyTarget->IsNetMode(NM_DedicatedServer))
	{
		return false;
	}

	const FVector Location = Parameters.Location.IsNearlyZero() ? MyTarget->GetActorLocation() : FVector(Parameters.Location);
	if (!CueSoundAsset.IsNull())
	{
		if (USoundBase* Sound = CueSoundAsset.LoadSynchronous())
		{
			UGameplayStatics::PlaySoundAtLocation(MyTarget, Sound, Location, VolumeMultiplier);
		}
	}
	return true;
}
