#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Sound/SoundBase.h"
#include "TricityAudioCatalog.generated.h"

UENUM(BlueprintType)
enum class ETricityAudioBus : uint8
{
	Master, SFX, Ambience, Vehicles, Dialogue, VoiceChat, Music, UI, Horror
};

UENUM(BlueprintType)
enum class ETricityAudioEvent : uint8
{
	MenuHover, MenuClick, MenuBack, MenuConfirmPlay, MenuTabSwitch, MenuError,
	MenuAmbienceLoop, LoadingLoop, LoadingProgressTick, LoadingComplete,
	WindLightLoop, WindStormLoop, RainLightLoop, RainHeavyMonsoonLoop,
	ThunderClose, ThunderDistant, NightCricketsLoop,
	VehicleStarter, VehicleEngineIdleLoop, VehicleEngineMidLoop, VehicleEngineHighLoop,
	VehicleShutoff, VehicleHornIndianDualTone, VehicleHornDoubleBeep,
	VehicleDoorOpen, VehicleDoorClose, VehicleTyreScreechLoop,
	WoodDoorOpen, WoodDoorClose, MetalGateOpen, MetalGateClose, LockedDoorRattle,
	HorrorStingerLow
};

USTRUCT(BlueprintType)
struct TRICITYAUDIO_API FTricityAudioEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) ETricityAudioEvent Event = ETricityAudioEvent::MenuClick;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftObjectPtr<USoundBase> Sound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) ETricityAudioBus Bus = ETricityAudioBus::SFX;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bLoop = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bSpatial = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0")) float Volume = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.01")) float Pitch = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.0")) float MaxDistanceM = 50.0f;
};

UCLASS(BlueprintType)
class TRICITYAUDIO_API UTricityAudioCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName CatalogId = TEXT("TricitySFXPackV1");
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FTricityAudioEntry> Entries;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;
	UFUNCTION(BlueprintCallable, BlueprintPure) bool FindEntry(ETricityAudioEvent Event, FTricityAudioEntry& OutEntry) const;
	UFUNCTION(BlueprintCallable, BlueprintPure) TArray<FString> ValidateCatalog() const;
};
