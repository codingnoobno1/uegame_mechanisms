#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TricitySaveLoadSettings.generated.h"

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Tricity Save & Load"))
class TRICITYSAVELOAD_API UTricitySaveLoadSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/** Folder under Saved/SaveGames. */
	UPROPERTY(Config, EditAnywhere, Category = "Slots")
	FString SaveFolderName = TEXT("Tricity");

	UPROPERTY(Config, EditAnywhere, Category = "Slots", meta = (ClampMin = "1", ClampMax = "50"))
	int32 ManualSlotCount = 10;

	UPROPERTY(Config, EditAnywhere, Category = "Slots", meta = (ClampMin = "1", ClampMax = "10"))
	int32 AutoSlotCount = 3;

	/** Minutes of play between autosaves once a session has started. 0 turns the timer off (rest and checkpoints still save). */
	UPROPERTY(Config, EditAnywhere, Category = "Autosave", meta = (ClampMin = "0"))
	float AutosaveIntervalMinutes = 10.f;

	/** A restore phase that runs longer than this is abandoned and the game carries on. */
	UPROPERTY(Config, EditAnywhere, Category = "Restore", meta = (ClampMin = "5"))
	float RestorePhaseTimeoutSeconds = 30.f;

	UPROPERTY(Config, EditAnywhere, Category = "Restore", meta = (ClampMin = "0"))
	float VeilFadeOutSeconds = 0.8f;

	UPROPERTY(Config, EditAnywhere, Category = "Thumbnail")
	bool bCaptureThumbnails = true;

	UPROPERTY(Config, EditAnywhere, Category = "Thumbnail")
	FIntPoint ThumbnailSize = FIntPoint(320, 180);
};
