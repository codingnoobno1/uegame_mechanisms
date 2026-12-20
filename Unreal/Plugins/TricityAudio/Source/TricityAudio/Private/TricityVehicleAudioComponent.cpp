#include "TricityVehicleAudioComponent.h"
#include "TricityAudioManagerSubsystem.h"
#include "Components/AudioComponent.h"

UTricityVehicleAudioComponent::UTricityVehicleAudioComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 1.0f / 30.0f;
}

void UTricityVehicleAudioComponent::BeginPlay()
{
	Super::BeginPlay();
	SetComponentTickEnabled(false);
}

void UTricityVehicleAudioComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	StopLayers(0.0f);
	Super::EndPlay(Reason);
}

UAudioComponent* UTricityVehicleAudioComponent::SpawnLayer(ETricityAudioEvent Event)
{
	UWorld* World = GetWorld();
	UTricityAudioManagerSubsystem* Audio = World ? World->GetSubsystem<UTricityAudioManagerSubsystem>() : nullptr;
	return Audio ? Audio->StartPersistentEvent(GetLayerHandle(Event), Event, GetOwner()->GetRootComponent(), NAME_None, 0.2f) : nullptr;
}

FName UTricityVehicleAudioComponent::GetLayerHandle(ETricityAudioEvent Event) const
{
	return FName(*FString::Printf(TEXT("Vehicle.%d.%d"), GetUniqueID(), static_cast<int32>(Event)));
}

void UTricityVehicleAudioComponent::StartEngine()
{
	if (bEngineRunning) return;
	if (UTricityAudioManagerSubsystem* Audio = GetWorld()->GetSubsystem<UTricityAudioManagerSubsystem>())
		Audio->PlayEventAtLocation(ETricityAudioEvent::VehicleStarter, GetOwner()->GetActorLocation(), GetOwner()->GetActorRotation());
	IdleLayer = SpawnLayer(ETricityAudioEvent::VehicleEngineIdleLoop);
	MidLayer = SpawnLayer(ETricityAudioEvent::VehicleEngineMidLoop);
	HighLayer = SpawnLayer(ETricityAudioEvent::VehicleEngineHighLoop);
	SlipLayer = SpawnLayer(ETricityAudioEvent::VehicleTyreScreechLoop);
	for (UAudioComponent* Layer : { IdleLayer.Get(), MidLayer.Get(), HighLayer.Get(), SlipLayer.Get() }) if (Layer) Layer->SetVolumeMultiplier(0.0f);
	bEngineRunning = true;
	SmoothedRpm = IdleRpm;
	SetComponentTickEnabled(true);
}

void UTricityVehicleAudioComponent::StopEngine()
{
	if (!bEngineRunning) return;
	bEngineRunning = false;
	StopLayers(0.25f);
	SetComponentTickEnabled(false);
	if (UTricityAudioManagerSubsystem* Audio = GetWorld()->GetSubsystem<UTricityAudioManagerSubsystem>())
		Audio->PlayEventAtLocation(ETricityAudioEvent::VehicleShutoff, GetOwner()->GetActorLocation(), GetOwner()->GetActorRotation());
}

void UTricityVehicleAudioComponent::StopLayers(float Fade)
{
	if (UWorld* World = GetWorld())
	{
		if (UTricityAudioManagerSubsystem* Audio = World->GetSubsystem<UTricityAudioManagerSubsystem>())
		{
			Audio->StopPersistentEvent(GetLayerHandle(ETricityAudioEvent::VehicleEngineIdleLoop), Fade);
			Audio->StopPersistentEvent(GetLayerHandle(ETricityAudioEvent::VehicleEngineMidLoop), Fade);
			Audio->StopPersistentEvent(GetLayerHandle(ETricityAudioEvent::VehicleEngineHighLoop), Fade);
			Audio->StopPersistentEvent(GetLayerHandle(ETricityAudioEvent::VehicleTyreScreechLoop), Fade);
		}
	}
	for (UAudioComponent* Layer : { IdleLayer.Get(), MidLayer.Get(), HighLayer.Get(), SlipLayer.Get() })
		if (Layer && Fade <= 0.0f) Layer->Stop();
	IdleLayer = nullptr; MidLayer = nullptr; HighLayer = nullptr; SlipLayer = nullptr;
}

void UTricityVehicleAudioComponent::SetTelemetry(float Rpm, float Throttle, float Speed, float Slip)
{
	TargetRpm = FMath::Clamp(Rpm, 0.0f, RedlineRpm);
	TargetThrottle = FMath::Clamp(Throttle, 0.0f, 1.0f);
	TargetSlip = FMath::Clamp(Slip, 0.0f, 1.0f);
}

void UTricityVehicleAudioComponent::TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* Fn)
{
	Super::TickComponent(Dt, TickType, Fn);
	if (!bEngineRunning) return;
	SmoothedRpm = FMath::FInterpTo(SmoothedRpm, FMath::Max(IdleRpm, TargetRpm), Dt, 1.0f / FMath::Max(0.01f, SmoothingSeconds));
	const float N = FMath::Clamp((SmoothedRpm - IdleRpm) / FMath::Max(1.0f, RedlineRpm - IdleRpm), 0.0f, 1.0f);
	const float Idle = FMath::Clamp(1.0f - N * 2.2f, 0.0f, 1.0f);
	const float Mid = 1.0f - FMath::Clamp(FMath::Abs(N - 0.5f) * 2.0f, 0.0f, 1.0f);
	const float High = FMath::Clamp((N - 0.42f) / 0.58f, 0.0f, 1.0f);
	const float Cabin = bInteriorView ? 0.6f : 1.0f;
	if (IdleLayer) { IdleLayer->SetVolumeMultiplier(Idle * Cabin); IdleLayer->SetPitchMultiplier(FMath::Lerp(0.9f, 1.15f, N)); }
	if (MidLayer) { MidLayer->SetVolumeMultiplier(Mid * FMath::Lerp(0.65f, 1.0f, TargetThrottle) * Cabin); MidLayer->SetPitchMultiplier(FMath::Lerp(0.75f, 1.25f, N)); }
	if (HighLayer) { HighLayer->SetVolumeMultiplier(High * FMath::Lerp(0.55f, 1.0f, TargetThrottle) * Cabin); HighLayer->SetPitchMultiplier(FMath::Lerp(0.8f, 1.2f, N)); }
	if (SlipLayer) SlipLayer->SetVolumeMultiplier(FMath::Clamp((TargetSlip - 0.15f) / 0.85f, 0.0f, 1.0f));
}

void UTricityVehicleAudioComponent::PlayHorn(bool bDouble)
{
	if (UTricityAudioManagerSubsystem* Audio = GetWorld()->GetSubsystem<UTricityAudioManagerSubsystem>())
		Audio->PlayEventAtLocation(bDouble ? ETricityAudioEvent::VehicleHornDoubleBeep : ETricityAudioEvent::VehicleHornIndianDualTone, GetOwner()->GetActorLocation(), GetOwner()->GetActorRotation());
}

void UTricityVehicleAudioComponent::PlayDoor(bool bOpening)
{
	if (UTricityAudioManagerSubsystem* Audio = GetWorld()->GetSubsystem<UTricityAudioManagerSubsystem>())
		Audio->PlayEventAtLocation(bOpening ? ETricityAudioEvent::VehicleDoorOpen : ETricityAudioEvent::VehicleDoorClose, GetOwner()->GetActorLocation(), GetOwner()->GetActorRotation());
}
