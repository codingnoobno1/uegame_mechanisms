// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayCueNotify_Static.h"
#include "TricityGameplayCues.generated.h"

class USoundBase;

/**
 * Pillar 5: Gameplay Cue Notify (Lyra cosmetic fan-out pattern).
 * Plays lightweight optional audio/VFX cues decoupled from authoritative server combat state.
 */
UCLASS(Blueprintable)
class TRICITYABILITIES_API UGameplayCueNotify_TricityCombat : public UGameplayCueNotify_Static
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|GAS|Cue")
	TSoftObjectPtr<USoundBase> CueSoundAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|GAS|Cue")
	float VolumeMultiplier = 0.7f;

	virtual bool OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;
};
