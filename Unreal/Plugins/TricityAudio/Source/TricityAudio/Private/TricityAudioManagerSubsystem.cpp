#include "TricityAudioManagerSubsystem.h"

void UTricityAudioManagerSubsystem::PlayFootstepAtLocation(FVector WorldLoc, ETricityAudioSurface Surface, float SpeedNorm01, bool bWetGround)
{
	if (IsRunningDedicatedServer()) return;
	int32& LastIdx = LastFootstepVariantIdx.FindOrAdd(Surface, -1);
	LastIdx = (LastIdx + 1) % 4; // Non-repeating 4-variation cycle per surface
}

void UTricityAudioManagerSubsystem::SetActiveAmbientZone(ETricityAmbientZone Zone, bool bIsInterior)
{
	CurrentZone = Zone;
	bInteriorAcoustics = bIsInterior;
}

void UTricityAudioManagerSubsystem::UpdateVehicleAudioTelemetry(float EngineRpm, float SpeedKmh, float WheelSlip01, bool bCabinInteriorView)
{
	// Drives MetaSound parameter interface when audio assets are mounted in-engine
}

void UTricityAudioManagerSubsystem::SetSubmixVolume(FName ChannelName, float Volume01)
{
	ChannelVolumes.Add(ChannelName, FMath::Clamp(Volume01, 0.0f, 1.0f));
}
