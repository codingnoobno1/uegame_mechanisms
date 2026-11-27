#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityAudioManagerSubsystem.generated.h"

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

UCLASS()
class TRICITYAUDIO_API UTricityAudioManagerSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio")
	void PlayFootstepAtLocation(FVector WorldLoc, ETricityAudioSurface Surface, float SpeedNorm01, bool bWetGround);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio")
	void SetActiveAmbientZone(ETricityAmbientZone Zone, bool bIsInterior);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio")
	void UpdateVehicleAudioTelemetry(float EngineRpm, float SpeedKmh, float WheelSlip01, bool bCabinInteriorView);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio")
	void SetSubmixVolume(FName ChannelName, float Volume01);

private:
	ETricityAmbientZone CurrentZone = ETricityAmbientZone::Sector82A;
	bool bInteriorAcoustics = false;
	TMap<FName, float> ChannelVolumes;
	TMap<ETricityAudioSurface, int32> LastFootstepVariantIdx;
};
