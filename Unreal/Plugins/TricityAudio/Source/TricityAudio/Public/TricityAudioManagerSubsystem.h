#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityAudioCatalog.h"
#include "TricityAudioManagerSubsystem.generated.h"

class UAudioComponent;
class USceneComponent;
class USoundClass;
class USoundMix;

UENUM(BlueprintType)
enum class ETricityAudioSurface : uint8
{
	Asphalt, Concrete, Tiles, Grass, Soil, Mud, Gravel, Wood, Metal, ShallowWater
};

UENUM(BlueprintType)
enum class ETricityAmbientZone : uint8
{
	Sector82A, Chandigarh, SukhnaLake, ShivalikForest, HorrorInterior
};

UENUM(BlueprintType)
enum class ETricityAudioChannel : uint8
{
	Master, Music, SFX, Voice, Ambience, Vehicle, UI
};

USTRUCT(BlueprintType)
struct TRICITYAUDIO_API FTricityAudioSettings
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bMuted = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1")) float Master = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1")) float Music = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1")) float SFX = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1")) float Voice = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1")) float Ambience = 0.9f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1")) float Vehicle = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1")) float UI = 0.9f;
};

UCLASS(BlueprintType)
class TRICITYAUDIO_API UTricityAudioRoutingProfile : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftObjectPtr<USoundMix> SettingsMix;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<ETricityAudioChannel, TSoftObjectPtr<USoundClass>> ChannelClasses;
};

UCLASS()
class TRICITYAUDIO_API UTricityAudioManagerSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio")
	void PlayFootstepAtLocation(FVector WorldLoc, ETricityAudioSurface Surface, float SpeedNorm01, bool bWetGround);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio")
	void SetActiveAmbientZone(ETricityAmbientZone Zone, bool bIsInterior);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio")
	void UpdateVehicleAudioTelemetry(float EngineRpm, float SpeedKmh, float WheelSlip01, bool bCabinInteriorView);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio")
	void SetSubmixVolume(FName ChannelName, float Volume01);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio|Settings")
	void SetRoutingProfile(UTricityAudioRoutingProfile* NewProfile);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio|Settings")
	void SetChannelVolume(ETricityAudioChannel Channel, float Volume01, bool bSave = true);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio|Settings")
	void SetMuted(bool bNewMuted, bool bSave = true);

	UFUNCTION(BlueprintPure, Category = "Tricity|Audio|Settings")
	FTricityAudioSettings GetAudioSettings() const { return Settings; }

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio|Settings")
	void ResetAudioSettings(bool bSave = true);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio|Catalog")
	void SetAudioCatalog(UTricityAudioCatalog* NewCatalog);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio|Catalog")
	void PlayEventAtLocation(ETricityAudioEvent Event, FVector WorldLoc, FRotator WorldRot = FRotator::ZeroRotator);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio|Catalog")
	UAudioComponent* StartPersistentEvent(FName HandleName, ETricityAudioEvent Event, USceneComponent* AttachTo, FName SocketName = NAME_None, float FadeInDuration = 0.2f);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio|Catalog")
	void StopPersistentEvent(FName HandleName, float FadeOutDuration = 0.2f);

private:
	void ApplyAudioSettings();
	void LoadAudioSettings();
	void SaveAudioSettings() const;
	float& GetChannelValue(ETricityAudioChannel Channel);
	ETricityAmbientZone CurrentZone = ETricityAmbientZone::Sector82A;
	bool bInteriorAcoustics = false;
	UPROPERTY(Transient) TObjectPtr<UTricityAudioRoutingProfile> RoutingProfile;
	UPROPERTY(Transient) TObjectPtr<UTricityAudioCatalog> ActiveCatalog;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UAudioComponent>> PersistentHandles;
	FTricityAudioSettings Settings;
	TMap<FName, float> ChannelVolumes;
	TMap<ETricityAudioSurface, int32> LastFootstepVariantIdx;
};
